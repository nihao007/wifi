#include <ln_compiler.h>
#include <osal.h>
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"
#include "serial_async.h"
#include "smartbot.h"
#include "audio_buffer.h"
#include "audio_def.h"
#include "server.h"

#define SMARTBOT_UART_PORT              (SER_PORT_UART1)
#define SMARTBOT_UART_BAUDRATE          (115200)
#define SMARTBOT_FRAME_SIZE_MAX         (256)
#define SMARTBOT_FRAME_WAIT_MS_MAX      (500)

#define SMARTBOT_FRAME_SIZE(size)       (sizeof(sbot_frame_t) + smartbot_be2le_u16(size))
#define SMARTBOT_VERIFY(expr, ret)      do { if (!(expr)) return ret; } while (0)

#define SMARTBOT_FRAME_HEAD             (0x55aa)
#define SMARTBOT_FRAME_CMD              (0x92)
#define SMARTBOT_FRAME_VER_REQ          (0x00)
#define SMARTBOT_FRAME_VER_RESP         (0x03)

typedef struct smartbot_frame
{
    uint16_t    head;
    uint8_t     version;
    uint8_t     cmd;
    uint16_t    length;
    uint8_t     data[0];
}
__PACKED__ sbot_frame_t;

typedef uint8_t sbot_chksum_t;

typedef enum smartbot_state
{
    SBOT_STATE_INIT,
    SBOT_STATE_READY,
    SBOT_STATE_PLAY_LOCAL,
}
sbot_state_t;

typedef enum smartbot_command
{
    SBOT_CMD_VERSION_QUERY          = 0x01,
    SBOT_CMD_SET_MIC_CONFIG         = 0x02,
    SBOT_CMD_SET_SPK_CONFIG         = 0x03,
    SBOT_CMD_SET_WAKEUP_PIN         = 0x04,
    SBOT_CMD_GET_MIC_DATA           = 0x05,
    SBOT_CMD_SET_SPK_DATA           = 0x06,
    SBOT_CMD_SET_OFFLINE_CONFIG     = 0x07,
    SBOT_CMD_GET_OFFLINE_WAKEUP     = 0x08,
    SBOT_CMD_GET_TIME_OUT           = 0x09,
}
sbot_cmd_t;

typedef enum smartbot_offline_command
{
    SBOT_OFFLINE_SUBCMD_MIC         = 0x01,
    SBOT_OFFLINE_SUBCMD_WAKEUP      = 0x03,
    SBOT_OFFLINE_SUBCMD_VAD         = 0x04,
    SBOT_OFFLINE_SUBCMD_WAKE_NOTIFY = 0x05,
    SBOT_OFFLINE_SUBCMD_RESET_TMO   = 0x06,
    SBOT_OFFLINE_SUBCMD_SET_KWS_TMO = 0x07,
}
sbot_offline_subcmd_t;

typedef enum smartbot_event
{
    SBOT_EVENT_FRAME_ACK_RX         = 0x01 << 0,
    SBOT_EVENT_FRAME_MIC_RX         = 0x01 << 1,
    SBOT_EVENT_FRAME_WAKEUP_RX      = 0x01 << 2,
    SBOT_EVENT_AUDIO_PLAY_START     = 0x01 << 3,
    SBOT_EVENT_AUDIO_PLAY_STREAM    = 0x01 << 4,
    SBOT_EVENT_AUDIO_PLAY_STOP      = 0x01 << 5,
    SBOT_EVENT_AUDIO_PLAY_LOCAL     = 0x01 << 6,
    SBOT_EVENT_EXTERNAL_WAKEUP      = 0x01 << 7,
    SBOT_EVENT_ALL                  = 0xFF,
}
sbot_event_t;

typedef struct smartbot_message
{
    uint8_t *data;
    uint16_t size;
}
sbot_msg_t;

typedef struct smartbot_audio
{
    uint8_t     local_playing;
    uint8_t     net_playing;
    uint8_t    *end;
    uint8_t    *curr;
    uint16_t    framesize;
}
sbot_audio_t;

static OS_Thread_t task_sbot;
static OS_Thread_t task_serial;
static OS_Queue_t  q_event, q_frame_ack, q_frame_mic, q_frame_wakeup, q_serial;

static sbot_audio_t sbot_audio;

static inline uint32_t smartbot_le2be_u32(uint32_t le)
{
    return ((le & 0xFF) << 24) | ((le & 0xFF00) << 8) | ((le >> 16) & 0xFF) | ((le >> 24));
}

static inline uint16_t smartbot_le2be_u16(uint16_t le)
{
    return ((le & 0xFF) << 8) | ((le >> 8));
}

static inline uint16_t smartbot_be2le_u16(uint16_t be)
{
    return smartbot_le2be_u16(be);
}

static uint8_t smartbot_protocol_calc_checksum(sbot_frame_t *frame)
{
    uint8_t *data;
    uint8_t checksum = 0;

    LN_ASSERT(NULL != frame);

    data = (uint8_t *)frame;

    for (int i = 0; i < SMARTBOT_FRAME_SIZE(frame->length); ++i)
    {
        checksum += data[i];
    }

    return checksum;
}

static int smartbot_protocol_update_checksum(sbot_frame_t *frame, uint8_t checksum)
{
    LN_ASSERT(NULL != frame);

    *(frame->data + smartbot_be2le_u16(frame->length)) = checksum;

    return 0;
}

static int smartbot_protocol_alloc(uint8_t *data, uint16_t size, sbot_frame_t **frame)
{
    sbot_frame_t *ret_frame;
    uint8_t checksum;
    int total_size = sizeof(sbot_frame_t) + size + sizeof(sbot_chksum_t);

    LN_ASSERT(NULL != frame);

    ret_frame = (sbot_frame_t *)OS_Malloc(total_size);
    *frame = ret_frame;

    if (NULL == ret_frame)
    {
        total_size = 0;
        goto __EXIT;
    }

    ret_frame->head     = smartbot_le2be_u16(SMARTBOT_FRAME_HEAD);
    ret_frame->version  = SMARTBOT_FRAME_VER_REQ;
    ret_frame->cmd      = SMARTBOT_FRAME_CMD,
    ret_frame->length   = smartbot_le2be_u16(size);

    if (NULL != data)
    {
        memcpy(ret_frame->data, data, size);
        checksum = smartbot_protocol_calc_checksum(ret_frame);
        smartbot_protocol_update_checksum(ret_frame, checksum);
    }

__EXIT:
    return total_size;
}

static sbot_frame_t *smartbot_protocol_process(uint8_t ch)
{
    typedef enum smartbot_protocol_process_state
    {
        PROTO_STATE_HEAD1,
        PROTO_STATE_HEAD2,
        PROTO_STATE_VERSION,
        PROTO_STATE_CMD,
        PROTO_STATE_LEN_HIGH,
        PROTO_STATE_LEN_LOW,
        PROTO_STATE_DATA,
        PROTO_STATE_CHECKSUM,
    }
    sbot_protocol_state_t;

    static sbot_protocol_state_t state;
    static uint8_t sbot_frame_buf[SMARTBOT_FRAME_SIZE_MAX] = {0};
    static uint8_t sbot_frame_idx = 0, sbot_frame_len = 0, sbot_frame_cnt = 0;

    switch (state)
    {
        case PROTO_STATE_HEAD1:
        {
            if ((SMARTBOT_FRAME_HEAD >> 8) == ch)
            {
                state = PROTO_STATE_HEAD2;
                sbot_frame_idx = 0;
                sbot_frame_len = sbot_frame_cnt = 0;
                sbot_frame_buf[sbot_frame_idx++] = ch;
            }
            break;
        }

        case PROTO_STATE_HEAD2:
        {
            if ((SMARTBOT_FRAME_HEAD & 0xFF) == ch)
            {
                state = PROTO_STATE_VERSION;
                sbot_frame_buf[sbot_frame_idx++] = ch;
            }
            else
            {
                state = PROTO_STATE_HEAD1;
                LOG(LOG_LVL_ERROR, "[SBOT] SmartBot head2 failed [%02X], drop the frame\r\n", ch);
            }
            break;
        }

        case PROTO_STATE_VERSION:
        {
            state = PROTO_STATE_CMD;
            sbot_frame_buf[sbot_frame_idx++] = ch;
            break;
        }

        case PROTO_STATE_CMD:
        {
            state = PROTO_STATE_LEN_HIGH;
            sbot_frame_buf[sbot_frame_idx++] = ch;
            break;
        }

        case PROTO_STATE_LEN_HIGH:
        {
            state = PROTO_STATE_LEN_LOW;
            sbot_frame_buf[sbot_frame_idx++] = ch;
            sbot_frame_len = ch << 8;
            break;
        }

        case PROTO_STATE_LEN_LOW:
        {
            sbot_frame_buf[sbot_frame_idx++] = ch;
            sbot_frame_len += ch;

            if (sbot_frame_len == 0)
            {
                state = PROTO_STATE_CHECKSUM;
            }
            else if (sbot_frame_len + sizeof(sbot_frame_t) > SMARTBOT_FRAME_SIZE_MAX)
            {
                state = PROTO_STATE_HEAD1;
                LOG(LOG_LVL_ERROR, "[SBOT] SmartBot length overflowed [%d], drop the frame\r\n", sbot_frame_len);
            }
            else
            {
                state = PROTO_STATE_DATA;
            }
            break;
        }

        case PROTO_STATE_DATA:
        {
            sbot_frame_buf[sbot_frame_idx++] = ch;
            sbot_frame_cnt++;

            if (sbot_frame_cnt == sbot_frame_len)
            {
                state = PROTO_STATE_CHECKSUM;
            }
            break;
        }

        case PROTO_STATE_CHECKSUM:
        {
            uint8_t checksum = smartbot_protocol_calc_checksum((sbot_frame_t *)sbot_frame_buf);
            sbot_frame_buf[sbot_frame_idx++] = ch;
            state = PROTO_STATE_HEAD1;
            // if (0)//checksum != ch)
            if (checksum != ch)
            {
                LOG(LOG_LVL_ERROR, "[SBOT] SmartBot checksum failed [%02X:%02X], drop the frame\r\n", ch, checksum);
                for (int i = 0; i <= SMARTBOT_FRAME_SIZE(((sbot_frame_t *)sbot_frame_buf)->length); ++i)
                {
                    LOG(LOG_LVL_ERROR, "%02X ", sbot_frame_buf[i]);
                }
                LOG(LOG_LVL_ERROR, "\r\n");
            }
            else
            {
                sbot_frame_t *ret_frame = (sbot_frame_t *)(sbot_frame_buf);
                // LOG(LOG_LVL_INFO, "[SBOT] SmartBot frame {CMD:%02X SUBCMD:%02X Data:%02X} parsed\r\n", ret_frame->cmd, ret_frame->data[0], ret_frame->data[1]);
                return ret_frame;
            }
            break;
        }

        default:
            break;
    }

    return NULL;
}

static inline int smartbot_protocol_check_response(sbot_frame_t *request, sbot_frame_t *response)
{
    LN_ASSERT(NULL != request);
    LN_ASSERT(NULL != response);

    SMARTBOT_VERIFY(response->head    == smartbot_be2le_u16(SMARTBOT_FRAME_HEAD), -1);
    SMARTBOT_VERIFY(response->version == SMARTBOT_FRAME_VER_RESP, -2);
    SMARTBOT_VERIFY(response->cmd     == SMARTBOT_FRAME_CMD, -3);

    return 0;
}

static void serial_rx_callback(uint8_t *data, uint16_t size)
{
    sbot_msg_t message =
    {
        .data = data,
        .size = size,
    };
    OS_QueueSend(&q_serial, (const void *)&message, 0);
}

static int smartbot_event_send(uint32_t event_mask, OS_Time_t timeout)
{
    OS_Status status = OS_OK;

    status = OS_QueueSend(&q_event, (const void *)&event_mask, timeout);
    if (OS_OK != status)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot event send failed, [err = %d]\r\n", status);
    }

    return status;
}

static int smartbot_event_wait(uint32_t event_mask, uint32_t *event_recv, OS_Time_t timeout)
{
    static uint32_t event_map;
    OS_Status status = OS_OK;
    int ret = OS_E_TIMEOUT;
    uint32_t event_mask_recv = 0;
    uint32_t event_mask_want = event_mask;

    while (1)
    {
        if (event_mask_want & event_map)
        {
            if (event_recv)
            {
                *event_recv = (event_mask_want & event_map);
            }
            event_map &= (~event_mask_want);
            ret = OS_OK;
            // LOG (LOG_LVL_INFO, "[SBOT-WAT] SmartBot event wait success, event_mask_want: %02X, event_map: %02X, event_mask: %02X\r\n", event_mask_want, event_map, *event_recv);
            break;
        }

        status = OS_QueueReceive(&q_event, (void *)&event_mask_recv, timeout);
        if (OS_OK != status)
        {
            break;
        }
        event_map |= event_mask_recv;
    }

    return ret;
}

static int smartbot_frame_dispatch(sbot_cmd_t cmd, sbot_msg_t *message)
{
    OS_Status status = OS_OK;
    OS_Queue_t *q_dest = NULL;
    uint32_t act_event = 0;

    switch (cmd)
    {
        case SBOT_CMD_GET_MIC_DATA:
        {
            // LOG(LOG_LVL_INFO, "Dispatch to mic %02X, queue_num:%d\r\n", cmd, OS_QueueMessagesWaiting(&q_frame_mic));
            q_dest = &q_frame_mic;
            act_event = SBOT_EVENT_FRAME_MIC_RX;

            break;
        }

        case SBOT_CMD_GET_OFFLINE_WAKEUP:
        {
            // LOG(LOG_LVL_INFO, "Dispatch to wakeup %02X\r\n", cmd);
            q_dest = &q_frame_wakeup;
            act_event = SBOT_EVENT_FRAME_WAKEUP_RX;
            break;
        }
        case SBOT_CMD_GET_TIME_OUT:
            LOG(LOG_LVL_INFO, "[SBOT] Dispatch to timeout %02X\r\n", cmd);
            return -1;

        default:
        {
            // LOG(LOG_LVL_INFO, "Dispatch to ack %02X\r\n", cmd);
            q_dest = &q_frame_ack;
            act_event = SBOT_EVENT_FRAME_ACK_RX;
            break;
        }
    }

    OS_QueueSend(q_dest, (const void *)message, 0);
    smartbot_event_send(act_event, 0);

    return 0;
}

static void serial_task_entry(void *arg)
{
    OS_Status status;
    uint16_t len;
    sbot_msg_t message;
    sbot_frame_t *frame;

    while (1)
    {
        status = OS_QueueReceive(&q_serial, (void *)&message, OS_WAIT_FOREVER);
        if (OS_OK != status)
        {
            continue;
        }

        for (int i = 0; i < message.size; ++i)
        {
            uint8_t ch = message.data[i];

            frame = smartbot_protocol_process(ch);
            if (NULL == frame)
            {
                continue;
            }

            sbot_msg_t message = {0};
            message.size = sizeof(sbot_frame_t) + smartbot_be2le_u16(frame->length);
            message.data = OS_Malloc(message.size);
            if (NULL == message.data)
            {
                LOG(LOG_LVL_ERROR, "[SBOT] SmartBot frame malloc failed\r\n");
                continue;
            }

            memcpy(message.data, frame, message.size);
            // LOG(LOG_LVL_INFO, "Frame: %04X %02X %02X\r\n", frame->head, frame->version, frame->cmd);
            if (smartbot_frame_dispatch(frame->data[0], &message))
            {
                OS_Free(message.data);
            }
        }
    }

    OS_ThreadDelete(&task_serial);
}

static int smartbot_echo(uint8_t *data, uint16_t size)
{
    sbot_frame_t *req;
    int total_size = 0;
    int ret;

    total_size = smartbot_protocol_alloc(data, size, &req);

    if (NULL == req || 0 >= total_size)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot request failed [no memory]\r\n");
        return OS_E_NOMEM;
    }

    ret = uart_sync_write((uint8_t *)req, total_size);
    OS_Free(req);

    return ret;
}

static sbot_frame_t *smartbot_talk(uint8_t *data, uint16_t size)
{
    OS_Status status;
    sbot_msg_t message;
    sbot_frame_t *req = NULL;
    sbot_frame_t *rsp = NULL;
    int total_size = 0;

    total_size = smartbot_protocol_alloc(data, size, &req);

    if (NULL == req || 0 >= total_size)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot request failed [no memory]\r\n");
        return OS_E_NOMEM;
    }

    uart_sync_write((uint8_t *)req, total_size);

    status = smartbot_event_wait(SBOT_EVENT_FRAME_ACK_RX, NULL, SMARTBOT_FRAME_WAIT_MS_MAX);
    if (OS_OK != status)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot talk event wait failed [err = %d]\r\n", status);
        goto __EXIT;
    }

    status = OS_QueueReceive(&q_frame_ack, (void *)&message, 0);
    if (OS_OK != status)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot talk read failed [err = %d]\r\n", status);
        goto __EXIT;
    }

    rsp = (sbot_frame_t *)message.data;

    int errcode = 0;
    if (errcode = smartbot_protocol_check_response(req, rsp))
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot serial frame checkfailed %d\r\n", errcode);
        goto __EXIT;
    }
    // if (rsp->data[0] == 0x6) {
    //     for (int i = 1; i<6; i++) {
    //         LOG(LOG_LVL_INFO, "%x, ", rsp->data[i]);
    //     }
    //     LOG(LOG_LVL_INFO, "\r\n");
    // }

    OS_Free(req);

    return rsp;

__EXIT:
    OS_Free(req);
    if (rsp)
    {
        OS_Free(rsp);
    }

    return NULL;
}

static int smartbot_get_version(void)
{
    sbot_frame_t *rsp = NULL;
    int status = 0;
    struct smartbot_version_query
    {
        uint8_t     cmd;
    }
    __PACKED__ req_data =
    {
        .cmd = SBOT_CMD_VERSION_QUERY,
    };

    rsp = smartbot_talk((uint8_t *)&req_data, sizeof(req_data));
    if (NULL == rsp)
    {
        return -1;
    }

    struct smartbot_version_query_resp
    {
        uint8_t cmd;
        uint8_t report_flag;
        uint8_t version[17];
    }
    __PACKED__ *rsp_data = (struct smartbot_mic_config_resp *)(rsp->data);

    LOG(LOG_LVL_INFO, "[SBOT] subcmd: %02X report flag: %d\r\n", rsp_data->cmd, rsp_data->report_flag);

    status = (rsp_data->cmd == req_data.cmd);

    struct smartbot_version_confirm
    {
        uint8_t     cmd;
        uint8_t     setcode;
    }
    __PACKED__ cfm_data =
    {
        .cmd        = SBOT_CMD_VERSION_QUERY,
        .setcode    = (status) ? 0x00 : 0x01,
    };

    smartbot_echo((uint8_t *)&cfm_data, sizeof(cfm_data));

    OS_Free(rsp);

    return (status ? 0 : -1);
}

static int smartbot_set_mic(void)
{
    sbot_frame_t *rsp = NULL;
    struct smartbot_mic_config
    {
        uint8_t     cmd;
        uint32_t    sample_rate;
        uint8_t     bit;
        uint8_t     channels;
        uint8_t     volume;
        uint8_t     format;
        uint32_t    max_recv_len;
    }
    __PACKED__ req_data =
    {
        .cmd            = SBOT_CMD_SET_MIC_CONFIG,
        .sample_rate    = smartbot_le2be_u32(16000),
        .bit            = 16,
        .channels       = 1,
        .volume         = 80,
        .format         = 2,
        .max_recv_len   = smartbot_le2be_u32(1024),
    };

    rsp = smartbot_talk((uint8_t *)&req_data, sizeof(req_data));
    if (NULL == rsp)
    {
        return -1;
    }

    struct smartbot_mic_config_resp
    {
        uint8_t cmd;
        uint8_t retcode;
    }
    __PACKED__ *rsp_data = (struct smartbot_mic_config_resp *)(rsp->data);

    return (((rsp_data->cmd == req_data.cmd) && (rsp_data->retcode == 0x00)) ? 0 : -1);
}

static int smartbot_set_spk(void)
{
    sbot_frame_t *rsp = NULL;
    int ret = 0;
    struct smartbot_spk_config
    {
        uint8_t     cmd;
        uint32_t    sample_rate;
        uint8_t     bit;
        uint8_t     volume;
        uint8_t     format;
        uint32_t    max_send_len;
    }
    __PACKED__ req_data =
    {
        .cmd            = SBOT_CMD_SET_SPK_CONFIG,
        .sample_rate    = smartbot_le2be_u32(16000),
        .bit            = 16,
        .volume         = 100,
        .format         = 2,
        .max_send_len   = smartbot_le2be_u32(520),
    };

    rsp = smartbot_talk((uint8_t *)&req_data, sizeof(req_data));
    if (NULL == rsp)
    {
        return -1;
    }

    struct smartbot_spk_config_resp
    {
        uint8_t     cmd;
        uint8_t     retcode;
        uint32_t    max_send_len;
    }
    __PACKED__ *rsp_data = (struct smartbot_spk_config_resp *)(rsp->data);

    ret = (((rsp_data->cmd == req_data.cmd) && (rsp_data->retcode == 0x00)) ? 0 : -1);
    OS_Free(rsp);

    return ret;
}

static int smartbot_set_offline_config(sbot_offline_subcmd_t subcmd, uint8_t on)
{
    sbot_frame_t *rsp = NULL;
    int ret = 0;
    struct smartbot_offline_mic_config
    {
        uint8_t     cmd;
        uint8_t     subcmd;
        uint8_t     on;
    }
    __PACKED__ req_data =
    {
        .cmd            = SBOT_CMD_SET_OFFLINE_CONFIG,
        .subcmd         = subcmd,
        .on             = on,
    };

    rsp = smartbot_talk((uint8_t *)&req_data, sizeof(req_data));
    if (NULL == rsp)
    {
        return -1;
    }

    struct smartbot_offline_mic_config_resp
    {
        uint8_t     cmd;
        uint8_t     subcmd;
        uint8_t     retcode;
    }
    __PACKED__ *rsp_data = (struct smartbot_offline_mic_config_resp *)(rsp->data);

    ret = (((rsp_data->cmd == req_data.cmd) && (rsp_data->subcmd == req_data.subcmd) && (rsp_data->retcode == 0x00)) ? 0 : -1);
    OS_Free(rsp);

    return ret;
}

static int smartbot_set_spk_data(uint8_t pkt_indi, uint8_t *data, uint16_t size)
{
    sbot_frame_t *rsp = NULL;
    int ret = 0;
    static int pkt_cnt = 0;
    struct smartbot_spk_data
    {
        uint8_t     cmd;
        uint8_t     indicator;
        uint32_t    pkt_cnt;
        uint8_t     data[0];
    }
    __PACKED__;
    int frame_size = sizeof(struct smartbot_spk_data) + size;
    struct smartbot_spk_data *req_data = OS_Malloc(frame_size);

    if (NULL == req_data)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot malloc spk data frame error\r\n");
        return -1;
    }


    if (pkt_indi == SBOT_PKT_INDI_START) {
        pkt_cnt = 0;
    }

    req_data->cmd = SBOT_CMD_SET_SPK_DATA;
    req_data->indicator = pkt_indi;
    req_data->pkt_cnt = smartbot_le2be_u32(pkt_cnt);
    if (size)
    {
        memcpy(req_data->data, data, size);
    }

    static int total_ms = 0;
    static int avg_ms   = 0;
    static int last_ms  = 0;
    int cur_ms  = OS_GetTicks();
    int delt_ms = cur_ms - last_ms;
    if (pkt_cnt == 1) {
        total_ms = 0;
        avg_ms   = 0;
        last_ms  = cur_ms;
        delt_ms  = 0;
    } else if (pkt_cnt > 1) {
        total_ms    = total_ms + (cur_ms - last_ms);
        avg_ms      = total_ms / (pkt_cnt - 1);
        if (avg_ms > 40) {
            LOG(LOG_LVL_INFO, "[SBOT] Frame:%d, ind:%d, total:%d ms, Δt:%d ms, avg:%d ms\r\n", pkt_cnt, req_data->indicator, total_ms, delt_ms, avg_ms);
        }
        last_ms = cur_ms;
    }
    // LOG(LOG_LVL_INFO, "f:%d\n", pkt_cnt);

    // LOG(LOG_LVL_INFO, "[SBOT] SmartBot set spk data {cmd:%02X} {indicator:%02X} {pkt_cnt:%d} {size:%d}\r\n",
    //     req_data->cmd, req_data->indicator, pkt_cnt, size);

    rsp = smartbot_talk((uint8_t *)req_data, frame_size);
    if (NULL == rsp)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot set spk data failed [no response]\r\n");
        goto __EXIT;
    }

    struct smartbot_spk_data_resp
    {
        uint8_t     cmd;
        uint8_t     retcode;
    }
    __PACKED__ *rsp_data = (struct smartbot_spk_data_resp *)(rsp->data);

    if ((rsp_data->cmd == req_data->cmd) && (rsp_data->retcode == 0x00))
    {
        ret = 0;
        pkt_cnt++;
    }
    else
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot set spk data failed {cmd:%02X} {retcode:%02X}\r\n", rsp_data->cmd, rsp_data->retcode);
        ret = -1;
    }

__EXIT:
    OS_Free(req_data);
    if (rsp)
    {
        OS_Free(rsp);
    }

    return ret;
}

int smartbot_audio_play_local(sbot_audio_res_t res)
{
    if (sbot_audio.local_playing) return -1;

    int playlocal = 1;

    switch (res)
    {
        case SBOT_AUDIO_RES_WAKEUP:
        {
            sbot_audio.curr = audio_res_wakeup.base;
            sbot_audio.end = audio_res_wakeup.end;
            sbot_audio.framesize = audio_res_wakeup.framesize;
            break;
        }

        case SBOT_AUDIO_RES_BATLOW:
        {
            sbot_audio.curr = audio_res_batlow.base;
            sbot_audio.end = audio_res_batlow.end;
            sbot_audio.framesize = audio_res_batlow.framesize;
            break;
        }

        case SBOT_AUDIO_RES_CONNECTED:
        {
            sbot_audio.curr = audio_res_connected.base;
            sbot_audio.end = audio_res_connected.end;
            sbot_audio.framesize = audio_res_connected.framesize;
            break;
        }

        case SBOT_AUDIO_RES_NETCFGFAILED:
        {
            sbot_audio.curr = audio_res_netcfgfailed.base;
            sbot_audio.end = audio_res_netcfgfailed.end;
            sbot_audio.framesize = audio_res_netcfgfailed.framesize;
            break;
        }

        case SBOT_AUDIO_RES_NETCFG:
        {
            sbot_audio.curr = audio_res_netcfg.base;
            sbot_audio.end = audio_res_netcfg.end;
            sbot_audio.framesize = audio_res_netcfg.framesize;
            break;
        }

        case SBOT_AUDIO_RES_NETCFGDONE:
        {
            sbot_audio.curr = audio_res_netcfgdone.base;
            sbot_audio.end = audio_res_netcfgdone.end;
            sbot_audio.framesize = audio_res_netcfgdone.framesize;
            break;
        }

        default:
        {
            playlocal = 0;
            break;
        }
    }

    sbot_audio.local_playing = playlocal;

    LOG(LOG_LVL_INFO, "[SBOT] SmartBot set local audio, {res:%d} {enable:%d}\r\n", res, sbot_audio.local_playing);

    smartbot_event_send(SBOT_EVENT_AUDIO_PLAY_LOCAL, 0);

    return 0;
}

static int smartbot_receive_wakeup(void)
{
    sbot_frame_t *frame = NULL;
    OS_Status status;
    sbot_msg_t message;
    uint8_t subcmd;

    while (OS_QueueMessagesWaiting(&q_frame_wakeup)) { // 可能不需要
        status = OS_QueueReceive(&q_frame_wakeup, (void *)&message, 0);
        if (OS_OK != status)
        {
            LOG(LOG_LVL_ERROR, "[SBOT] SmartBot receive read failed [err = %d]\r\n", status);
            return -1;
        }

        frame = (sbot_frame_t *)message.data;

        if (NULL == frame || 0 == smartbot_be2le_u16(frame->length))
        {
            goto __EXIT;
        }

        subcmd = frame->data[0];
        if (subcmd != SBOT_CMD_GET_OFFLINE_WAKEUP)
        {
            goto __EXIT;
        }

        struct smartbot_wakeup_confirm
        {
            uint8_t     cmd;
            uint8_t     setcode;
        }
        __PACKED__ cfm_data =
        {
            .cmd        = SBOT_CMD_GET_OFFLINE_WAKEUP,
            .setcode    = 0x00,
        };

        LOG(LOG_LVL_INFO, "[SBOT] ============================== wake up detected ==============================\r\n");
        smartbot_echo((uint8_t *)&cfm_data, sizeof(cfm_data));
        smartbot_audio_play_local(SBOT_AUDIO_RES_WAKEUP);
        server_connect_network();
    }
__EXIT:
    if (frame)
    {
        OS_Free(frame);
    }

    return 0;
}

static int smartbot_receive_micdata(void)
{
    sbot_frame_t *frame = NULL;
    OS_Status status;
    int ret = 0;
    sbot_msg_t message;
    uint8_t subcmd;

    while (OS_QueueMessagesWaiting(&q_frame_mic)) {
        status = OS_QueueReceive(&q_frame_mic, (void *)&message, 0);
        if (OS_OK != status)
        {
            LOG(LOG_LVL_ERROR, "[SBOT] SmartBot receive read failed [err = %d]\r\n", status);
            return -1;
        }

        frame = (sbot_frame_t *)message.data;
        if (NULL == frame || 0 == smartbot_be2le_u16(frame->length))
        {
            ret = -1;
            goto __EXIT;
        }

        // if (frame->cmd == SMARTBOT_FRAME_CMD && frame->data[0] == 0x5)
        // {
        //     LOG(LOG_LVL_INFO, "[SBOT_MIC] frame_length:%d, cmd:%2X, ind:%02X, data:%02X\r\n", smartbot_be2le_u16(frame->length), frame->cmd, frame->data[0], frame->data[1]);
        // }

        subcmd = frame->data[0];
        if (subcmd != SBOT_CMD_GET_MIC_DATA)
        {
            ret = -1;
            goto __EXIT;
        }

        struct smartbot_wakeup_confirm
        {
            uint8_t     cmd;
            uint8_t     indicator;
            uint8_t     data[0];
        }
        __PACKED__ *mic_data = (struct smartbot_wakeup_confirm *)&(frame->data[0]);

        if (mic_data->indicator == SBOT_PKT_INDI_START)
        {
            server_upload_audio(SERVER_LISTEN_START, NULL, 0);
        }
        else if (mic_data->indicator == SBOT_PKT_INDI_STOP)
        {
            // smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_RESET_TMO, 0x01);
            server_upload_audio(SERVER_LISTEN_STOP, NULL, 0);
        }
        else
        {
            server_upload_audio(SERVER_LISTEN_MID, mic_data->data, smartbot_be2le_u16(frame->length) - sizeof(struct smartbot_wakeup_confirm));
        }
    }

__EXIT:
    if (frame)
    {
        OS_Free(frame);
    }

    return ret;
}

int smartbot_audio_play_stream(sbot_pkt_indi_t indicator)
{
    switch (indicator)
    {
        case SBOT_PKT_INDI_START:
            smartbot_event_send(SBOT_EVENT_AUDIO_PLAY_START, 0);
            break;

        case SBOT_PKT_INDI_STOP:
            smartbot_event_send(SBOT_EVENT_AUDIO_PLAY_STOP, 0);
            break;

        case SBOT_PKT_INDI_MID:
            smartbot_event_send(SBOT_EVENT_AUDIO_PLAY_STREAM, 0);
            break;

        default:
            break;
    }
}

static void smartbot_task_entry(void *arg)
{
    (void *)(arg);

    OS_Status status;
    sbot_state_t state = SBOT_STATE_INIT;
    uint32_t event;

    LOG(LOG_LVL_INFO, "[SBOT] smartbot_task_entry start\r\n");

    while (1)
    {
        switch (state)
        {
            case SBOT_STATE_INIT:
            {
                OS_MsDelay(500);
                if (smartbot_get_version()) break;
                if (smartbot_set_mic()) break;
                if (smartbot_set_spk()) break;
                if (smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_MIC, 0x00)) break;
                if (smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_WAKEUP, 0x01)) break;
                if (smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_VAD, 160)) break;
                state = SBOT_STATE_READY;
                break;
            }

            case SBOT_STATE_READY:
            {
                status = smartbot_event_wait(SBOT_EVENT_ALL, &event, OS_WAIT_FOREVER);
                if (OS_OK != status)
                {
                    break;
                }
                // LOG(LOG_LVL_INFO, "[SBOT] SmartBot event: %02X\r\n", event);

                if (event & SBOT_EVENT_FRAME_WAKEUP_RX)
                {
                    smartbot_receive_wakeup();
                }

                if (event & SBOT_EVENT_FRAME_MIC_RX)
                {
                    // LOG(LOG_LVL_INFO, "[SBOT] SmartBot event: SBOT_EVENT_FRAME_MIC_RX\r\n");
                    smartbot_receive_micdata();
                }

                if (event & SBOT_EVENT_AUDIO_PLAY_START)
                {
                    smartbot_set_spk_data(SBOT_PKT_INDI_START, NULL, 0);
                    LOG(LOG_LVL_INFO, "[SBOT] SmartBot event[%x]: start\r\n", event);
                    sbot_audio.net_playing = 1;
                }

                if (event & SBOT_EVENT_AUDIO_PLAY_STOP)
                {
                    if (!audio_buffer_is_empty()) {
                        audio_buffer_clear();
                    }
                    smartbot_set_spk_data(SBOT_PKT_INDI_STOP, NULL, 0);
                    LOG(LOG_LVL_INFO, "[SBOT] SmartBot event[%x]: stop\r\n", event);
                    sbot_audio.net_playing = 0;
                }

                if (event & SBOT_EVENT_EXTERNAL_WAKEUP)
                {
                    struct smartbot_external_wakeup
                    {
                        uint8_t     cmd;
                        uint8_t     subcmd;
                        uint8_t     data;
                    }
                    __PACKED__ notify_data =
                    {
                        .cmd        = SBOT_CMD_SET_OFFLINE_CONFIG,
                        .subcmd     = SBOT_OFFLINE_SUBCMD_WAKE_NOTIFY,
                        .data    = 0x01,
                    };

                    LOG(LOG_LVL_INFO, "[SBOT] ============================== wake up external ==============================\r\n");
                    smartbot_echo((uint8_t *)&notify_data, sizeof(notify_data));
                    smartbot_audio_play_local(SBOT_AUDIO_RES_WAKEUP);
                }

                if (event & SBOT_EVENT_AUDIO_PLAY_STREAM)
                {
                    uint16_t size = 0;
                    uint8_t *data = NULL;
                    
                    data = audio_buffer_peek(&size);
                    if (NULL != data)
                    {
                        if (sbot_audio.net_playing == 0) {
                            LOG(LOG_LVL_INFO, "[SBOT] ######## SmartBot event[%x]: resume to play stream ########\r\n", event);
                            smartbot_set_spk_data(SBOT_PKT_INDI_START, NULL, 0);
                            sbot_audio.net_playing = 1;
                        }

                        int ret = 0;
                        ret = smartbot_set_spk_data(SBOT_PKT_INDI_MID, data, size);
                        // LOG(LOG_LVL_INFO, "[SBOT] SmartBot play stream data: %p %d\r\n", data, size);
                        if (!ret)
                        {
                            audio_buffer_dequeue();
                        }
                        else
                        {
                            OS_MsDelay(40);
                        }
                    }

                    if (!audio_buffer_is_empty())
                    {
                        smartbot_event_send(SBOT_EVENT_AUDIO_PLAY_STREAM, 0);
                    }
                }

                if (event & SBOT_EVENT_AUDIO_PLAY_LOCAL)
                {
                    state = SBOT_STATE_PLAY_LOCAL;
                }
                break;
            }

            case SBOT_STATE_PLAY_LOCAL:
            {
                int ret = 0;
                smartbot_set_spk_data(SBOT_PKT_INDI_START, NULL, 0);
                OS_MsDelay(10);
                while (sbot_audio.curr + sbot_audio.framesize <= sbot_audio.end)
                {
                    ret = smartbot_set_spk_data(SBOT_PKT_INDI_MID, sbot_audio.curr, sbot_audio.framesize);
                    if (!ret)
                    {
                        sbot_audio.curr += sbot_audio.framesize;
                    }
                    else
                    {
                        OS_MsDelay(40);
                    }
                }
                sbot_audio.local_playing = 0;

                //
                if (audio_buffer_is_empty()) smartbot_set_spk_data(SBOT_PKT_INDI_STOP, NULL, 0);

                state = SBOT_STATE_READY;
                break;
            }

            default:
            {
                break;
            }
        }
    }

    OS_ThreadDelete(&task_sbot);
}

int smartbot_init(void)
{
    uart_aysnc_init(serial_rx_callback);

    LN_ASSERT(OS_OK == OS_QueueCreate(&q_event, 16*2, sizeof(uint32_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_serial, 8, sizeof(sbot_msg_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_ack, 8*2, sizeof(sbot_msg_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_mic, 8*2, sizeof(sbot_msg_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_wakeup, 2*2, sizeof(sbot_msg_t)));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_sbot
                , "task_sbot"
                , smartbot_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 4*1024)
    );

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_serial
                , "task_serial"
                , serial_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 4*1024)
    );

    LOG(LOG_LVL_INFO, "[SBOT] smartbot_init done\r\n");

    return 0;
}

int smartbot_external_wakeup(void)
{
    return smartbot_event_send(SBOT_EVENT_EXTERNAL_WAKEUP, 0);
}
