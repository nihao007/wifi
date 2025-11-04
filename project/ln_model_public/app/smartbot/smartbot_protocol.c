#include "utils/ringbuffer/ringbuffer.h"
#include "setting.h"
#include "configuration.h"
#include "smartbot.h"
#include "smartbot_def.h"
#include "smartbot_cmd.h"
#include "smartbot_protocol.h"

#define LOG_TAG     "[SBOTPROTO]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include "utils/debug/ulog/ulog.h"

#define SBOT_FRAME_HEAD             (0xAA55)
#define SBOT_FRAME_CMD              (0x92)
#define SBOT_FRAME_VER_REQ          (0x00)
#define SBOT_FRAME_VER_RESP         (0x03)

#define SBOT_RESEND_INTERVAL_MS     (80)
#define SBOT_FCIO_INTERVAL_MS       (10)
#define SBOT_TIMEOUT_INTERVAL_MS    (500)

#define SBOT_FRAME_SIZE_MAX         (96)
#define SBOT_FRAME_SIZE(size)       (sizeof(sbot_frame_t) + size)
#define SBOT_VERIFY(expr, ret)      do { if (!(expr)) return ret; } while (0)

#define DEFARG(name, defval)        ((#name[0]) ? (name + 0) : defval)

#define SBOT_FRAME_FLAG_NONE         (0x00)
#define SBOT_FRAME_FLAG_URGENT       (0x01 << 1)
#define SBOT_FRAME_FLAG_FC_ACK       (0x01 << 2)
#define SBOT_FRAME_FLAG_FC_IO        (0x01 << 3)

#ifndef MIN
    #define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

typedef enum sbot_subcmd
{
    SBOT_SUBCMD_VERSION_QUERY          = 0x01,
    SBOT_SUBCMD_SET_MIC_CONFIG         = 0x02,
    SBOT_SUBCMD_SET_SPK_CONFIG         = 0x03,
    SBOT_SUBCMD_SET_WAKEUP_PIN         = 0x04,
    SBOT_SUBCMD_GET_MIC_DATA           = 0x05,
    SBOT_SUBCMD_SET_SPK_DATA           = 0x06,
    SBOT_SUBCMD_SET_OFFLINE_CONFIG     = 0x07,
    SBOT_SUBCMD_GET_OFFLINE_WAKEUP     = 0x08,
    SBOT_SUBCMD_GET_TIME_OUT           = 0x09,
    SBOT_SUBCMD_EVENT_NOTIFY           = 0x0F,
}
sbot_subcmd_t;

typedef enum smartbot_subcmd_offline
{
    SBOT_SUBCMD_OFFLINE_MIC                 = 0x01,
    SBOT_SUBCMD_OFFLINE_WAKEUP              = 0x03,
    SBOT_SUBCMD_OFFLINE_VAD                 = 0x04,
    SBOT_SUBCMD_OFFLINE_WAKE_NOTIFY         = 0x05,
    SBOT_SUBCMD_OFFLINE_RESET_TMO           = 0x06,
    SBOT_SUBCMD_OFFLINE_SET_KWS_TMO         = 0x07,
    SBOT_SUBCMD_OFFLINE_SET_PICKUP_PERIOD   = 0x08,
    SBOT_SUBCMD_OFFLINE_VAD_SENSITIVITY     = 0x09,
}
sbot_subcmd_offline_t;

typedef enum sbot_spk_indicator
{
    SBOT_SPK_INDI_START = 0,
    SBOT_SPK_INDI_MID   = 1,
    SBOT_SPK_INDI_STOP  = 2,
}
sbot_spk_indi_t;

typedef enum sbot_notify_event
{
    SBOT_NOTIFY_EVENT_SPEAK_START           = 0x01,
    SBOT_NOTIFY_EVENT_SPEAK_EMPTY           = 0x02,
    SBOT_NOTIFY_EVENT_SPEAK_END             = 0x03,
}
sbot_notify_event_t;

typedef enum sbot_proto_event
{
    SBOT_PROTO_EVENT_RECV             = 0x00,
    SBOT_PROTO_EVENT_RECV_NAK         = 0x01,
    SBOT_PROTO_EVENT_SEND             = 0x02,
    SBOT_PROTO_EVENT_RESEND           = 0x03,
    SBOT_PROTO_EVENT_RECV_RESPOND     = 0x04,
    SBOT_PROTO_EVENT_RECV_REPORT      = 0x05,
    SBOT_PROTO_EVENT_TIMEOUT          = 0x06,
    SBOT_PROTO_EVENT_FC_IO_TMO        = 0x07,
}
sbot_proto_event_t;

typedef enum sbot_flowctrl_type
{
    SBOT_FLOWCTRL_TYPE_NONE     = 0,
    SBOT_FLOWCTRL_TYPE_ACK      = 1,
    SBOT_FLOWCTRL_TYPE_IO       = 2,
}
sbot_flowctrl_type_t;

typedef struct sbot_message
{
    sbot_proto_event_t event;
    uint8_t *data;
    uint16_t size;
}
sbot_message_t;

typedef struct sbot_proto_pending
{
    uint8_t subcmd;
    uint8_t cfgcmd;
    uint8_t valid;
}
sbot_proto_pending_t;

typedef struct __PACKED__ sbot_frame
{
    uint16_t    head;
    uint8_t     version;
    uint8_t     cmd;
    uint16_t    length;
    uint8_t     data[0];
}
sbot_frame_t;

typedef struct sbot_frame_msg
{
    sbot_frame_t *frame;
    sbot_flowctrl_type_t flowctrl;
}
sbot_frame_msg_t;

typedef uint8_t sbot_chksum_t;

static OS_Thread_t task_proto;
static OS_Queue_t q_message;
/* ringbuffer for serial rx */
static ringbuffer_t rfifo_serial_rx;
static uint8_t fifo_serial_buf[SBOT_FRAME_SIZE_MAX * 4] = {0};

static OS_Queue_t q_frame_tx;
static OS_Timer_t t_resend, t_timeout, t_flowctrl;
static sbot_proto_pending_t _pending;
static uint32_t _packet;

static int (*_on_event)(sbot_event_t, uint8_t *, uint16_t);
static int (*_on_output)(uint8_t *, uint16_t);
static bool (*_is_io_fc_ready)(void) = NULL;

static inline uint32_t sbot_le2be_u32(uint32_t le)
{
    return ((le & 0xFF) << 24) | ((le & 0xFF00) << 8) | ((le >> 16) & 0xFF) | ((le >> 24));
}

static inline uint32_t sbot_be2le_u32(uint32_t be)
{
    return sbot_le2be_u32(be);
}

static inline uint16_t sbot_le2be_u16(uint16_t le)
{
    return ((le & 0xFF) << 8) | ((le >> 8));
}

static inline uint16_t sbot_be2le_u16(uint16_t be)
{
    return sbot_le2be_u16(be);
}

static uint8_t sbot_protocol_calc_checksum(sbot_frame_t *frame)
{
    uint8_t *data;
    uint8_t checksum = 0;

    LN_ASSERT(NULL != frame);

    data = (uint8_t *)frame;

    for (unsigned int i = 0; i < SBOT_FRAME_SIZE(frame->length); ++i)
    {
        checksum += data[i];
    }

    return checksum;
}

static inline int sbot_protocol_head_check(sbot_frame_t *frame)
{
    LN_ASSERT(NULL != frame);

    SBOT_VERIFY(frame->head    == SBOT_FRAME_HEAD, -1);
    SBOT_VERIFY(frame->version == SBOT_FRAME_VER_RESP, -2);
    SBOT_VERIFY(frame->cmd     == SBOT_FRAME_CMD, -3);

    return 0;
}

static inline int sbot_proto_validate(sbot_frame_t * frame)
{
    uint8_t chksum_calc = sbot_protocol_calc_checksum(frame);
    uint8_t chksum_recv = ((uint8_t *)frame)[SBOT_FRAME_SIZE(frame->length)];

    if (chksum_calc != chksum_recv)
    {
        LOG(LOG_LVL_ERROR, "[SBOTPROTO] SmartBot checksum failed [%02X:%02X], drop the frame\r\n", chksum_recv, chksum_calc);
        for (unsigned int i = 0; i < SBOT_FRAME_SIZE(frame->length) + sizeof(sbot_chksum_t); ++i)
        {
            LOG(LOG_LVL_ERROR, "%02X ", ((uint8_t *)frame)[i]);
        }
        LOG(LOG_LVL_ERROR, "\r\n");
        return -1;
    }

    return 0;
}

static void sbot_subcmd_process(sbot_frame_t *frame)
{
    uint8_t subcmd;
    LN_ASSERT(frame);
    if (frame->length < 1)
    {
        LOG(LOG_LVL_ERROR, "[SBOTPROTO] Subcmd length invalid.\r\n");
        return;
    }
    subcmd = frame->data[0];
    switch (subcmd)
    {
        case SBOT_SUBCMD_VERSION_QUERY:
        {
            sbot_message_t message;
            struct sbot_cmd_version_query_resp *resp = (struct sbot_cmd_version_query_resp *)frame->data;
            if (_on_event)
            {
                _on_event(resp->query_type == 1 ? SBOT_EVENT_VERSION_QUERIED : SBOT_EVENT_SLAVE_RESTART
                        , resp->version
                        , frame->length - sizeof(struct sbot_cmd_version_query_resp)
                );
            }
            if (resp->query_type == 1)
            {
                sbot_query_confirm(true);
                message.event = SBOT_PROTO_EVENT_RECV_RESPOND;
                OS_QueueSend(&q_message, (const void *)&message, 0);
            }
            break;
        }
        case SBOT_SUBCMD_SET_MIC_CONFIG:
        case SBOT_SUBCMD_SET_SPK_CONFIG:
        case SBOT_SUBCMD_SET_WAKEUP_PIN:
        case SBOT_SUBCMD_SET_SPK_DATA:
        case SBOT_SUBCMD_SET_OFFLINE_CONFIG:
        {
            sbot_message_t message;
            if (!_pending.valid)
            {
                LOG(LOG_LVL_ERROR, "[SBOTPROTO] No Pending subcmd while recv %02X, check the synchronization.\r\n", subcmd);
                break;
            }
            if (_pending.subcmd == subcmd)
            {
                /* if subcmd is set spk data and retcode is not 0, it means the spk is not ready */
                if ((subcmd == SBOT_SUBCMD_SET_SPK_DATA) && (frame->data[1]))
                {
                    struct sbot_cmd_spk_data_resp *resp = (struct sbot_cmd_spk_data_resp *)frame->data;
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Set spk data %08lX nak %d, trigger resend in %dms.\r\n", resp->pkt_cnt, resp->retcode, SBOT_RESEND_INTERVAL_MS);
                    message.event = SBOT_PROTO_EVENT_RECV_NAK;
                }
                /* if subcmd is set offline config and retcode failed or cfgcmd mismatch */
                else if ((subcmd == SBOT_SUBCMD_SET_OFFLINE_CONFIG) && ((frame->data[1] != _pending.cfgcmd) || frame->data[2]))
                {
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Set offline config failed, %d %d %d.\r\n", frame->data[1], _pending.cfgcmd, frame->data[2]);
                    message.event = SBOT_PROTO_EVENT_RESEND;
                }
                /* if retcode failed */
                else if ((subcmd != SBOT_SUBCMD_SET_OFFLINE_CONFIG) && frame->data[1])
                {
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Set subcmd failed, %d %d.\r\n", frame->data[0], frame->data[1]);
                    message.event = SBOT_PROTO_EVENT_RESEND;
                }
                else
                {
                    message.event = SBOT_PROTO_EVENT_RECV_RESPOND;
                    _pending.valid = 0;
                    if (subcmd == SBOT_SUBCMD_SET_SPK_DATA)
                    {
                        struct sbot_cmd_spk_data_resp *resp = (struct sbot_cmd_spk_data_resp *)frame->data;
                        if (resp->pkt_cnt != 0xFFFFFFFF)
                            if (_on_event) _on_event(SBOT_EVENT_PUSH_FRAME_DONE, NULL, 0);
                    }
                }
            }
            else
            {
                LOG(LOG_LVL_ERROR, "[SBOTPROTO] Subcmd mismatch, resend immediately.\r\n");
                message.event = SBOT_PROTO_EVENT_RESEND;
            }
            OS_QueueSend(&q_message, (const void *)&message, 0);
            break;
        }
        case SBOT_SUBCMD_GET_TIME_OUT:
        {
            if (!_on_event) break;
            short timeout_data_len = sizeof(int);
            uint8_t *tmp = (uint8_t *)OS_Malloc(timeout_data_len);
            int ret;
            if (NULL == tmp) {
                LOG(LOG_LVL_ERROR, "[SBOTPROTO] SmartBot timeout malloc failed\r\n");
                break;
            }

            struct sbot_cmd_timeout_event *timeout_data = (struct sbot_cmd_timeout_event *)frame->data;
            timeout_data->event = sbot_be2le_u32(timeout_data->event);
            memcpy(tmp, &timeout_data->event, timeout_data_len);
            ret = _on_event(SBOT_EVENT_DEACTIVATED, tmp, timeout_data_len);
            if (ret) OS_Free(tmp);
            break;
        }
        case SBOT_SUBCMD_EVENT_NOTIFY:
            if (!_on_event) break;
            struct sbot_cmd_event_notify *event_data = (struct sbot_cmd_event_notify *)frame->data;
            switch (sbot_le2be_u32(event_data->event))
            {
                case SBOT_NOTIFY_EVENT_SPEAK_START:
                    _on_event(SBOT_EVENT_SLAVE_SPEAK_PLAYING, NULL, 0);
                    break;
                case SBOT_NOTIFY_EVENT_SPEAK_EMPTY:
                case SBOT_NOTIFY_EVENT_SPEAK_END:
                    _on_event(SBOT_EVENT_SLAVE_SPEAK_END, NULL, 0);
                    break;
                default:
                    break;
            }
            break;
        case SBOT_SUBCMD_GET_OFFLINE_WAKEUP:
        {
            if (!_on_event) break;
            short wakeup_data_len = sizeof(int);
            uint8_t *tmp = (uint8_t *)OS_Malloc(wakeup_data_len);
            int ret;
            if (NULL == tmp) {
                LOG(LOG_LVL_ERROR, "[SBOTPROTO] SmartBot wakeup malloc failed\r\n");
                break;
            }

            struct sbot_cmd_wakeup_event *wakeup_data = (struct sbot_cmd_wakeup_event *)frame->data;
            wakeup_data->event = sbot_be2le_u32(wakeup_data->event);
            memcpy(tmp, &wakeup_data->event, wakeup_data_len);
            ret = _on_event(SBOT_EVENT_KEYWORDS_WAKEUP, tmp, wakeup_data_len);
            if (ret) OS_Free(tmp);
            break;
        }
        case SBOT_SUBCMD_GET_MIC_DATA:
            if (!_on_event) break;
            struct sbot_cmd_mic_data *mic_data = (struct sbot_cmd_mic_data *)frame->data;
            switch (mic_data->indicator)
            {
                case SBOT_SPK_INDI_MID:
                {
                    uint16_t size = frame->length - sizeof(struct sbot_cmd_mic_data);
                    uint8_t *tmp = (uint8_t *)OS_Malloc(size);
                    int ret;
                    if (NULL == tmp) {
                        LOG(LOG_LVL_ERROR, "[SBOTPROTO] SmartBot audio input malloc failed\r\n");
                        break;
                    }
                    memcpy(tmp, mic_data->data, size);
                    ret = _on_event(SBOT_EVENT_AUDIO_INPUT, tmp, size);
                    if (ret) OS_Free(tmp);
                    break;
                }
                case SBOT_SPK_INDI_STOP:
                    _on_event(SBOT_EVENT_AUDIO_INPUT_FIN, NULL, 0);
                    break;
                case SBOT_SPK_INDI_START:
                    _on_event(SBOT_EVENT_AUDIO_INPUT_BEGIN, NULL, 0);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
}

static void sbot_proto_process(void)
{
    static uint16_t wait_len = 0;
    static uint8_t cache[SBOT_FRAME_SIZE_MAX] = {0};
    static uint8_t *viewer = NULL;
    int rx_fifo_len = 0;
    uint8_t tmp;

    static enum sbot_protocol_process_state
    {
        PROTO_STATE_SEARCH,
        PROTO_STATE_VALIDATE,
    }
    state = PROTO_STATE_SEARCH;

    rx_fifo_len = ringbuffer_data_len(&rfifo_serial_rx);

    while (rx_fifo_len)
    {
        switch (state)
        {
            case PROTO_STATE_SEARCH:
            {
                int ret;
                uint16_t payload_len;

                wait_len = sizeof(sbot_frame_t);
                if (rx_fifo_len < wait_len)
                {
                    return;
                }

                viewer = RB_PTR_RD(&rfifo_serial_rx);
                if (*viewer != (SBOT_FRAME_HEAD & 0xFF))
                {
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                ringbuffer_copy(&rfifo_serial_rx, cache, viewer, sizeof(sbot_frame_t));

                /* convert the payload length to little endian for convenience */
                payload_len = sbot_be2le_u16(((sbot_frame_t *)cache)->length);
                ((sbot_frame_t *)cache)->length = payload_len;

                ret = sbot_protocol_head_check((sbot_frame_t *)cache);
                if (ret)
                {
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Serial frame head check failed. %d\r\n", ret);
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                payload_len = ((sbot_frame_t *)cache)->length;
                if (payload_len > (ringbuffer_get_size(&rfifo_serial_rx) - sizeof(sbot_frame_t)))
                {
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Serial frame length invalid.\r\n");
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                ringbuffer_pointer_shift(&rfifo_serial_rx, &(viewer), wait_len);
                wait_len += (payload_len + sizeof(sbot_chksum_t));
                state = PROTO_STATE_VALIDATE;
            }
            break;

            case PROTO_STATE_VALIDATE:
            {
                uint16_t payload_len;

                if (rx_fifo_len < wait_len)
                {
                    return;
                }

                payload_len = ((sbot_frame_t *)cache)->length;

                ringbuffer_copy(&rfifo_serial_rx
                    , (void *)(cache + sizeof(sbot_frame_t))
                    , viewer
                    , MIN((SBOT_FRAME_SIZE_MAX - sizeof(sbot_frame_t)), payload_len + sizeof(sbot_chksum_t))
                );

                state = PROTO_STATE_SEARCH;

                if (sbot_proto_validate((sbot_frame_t *)(cache)))
                {
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Serial frame checksum valid failed.\r\n");
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                sbot_subcmd_process((sbot_frame_t *)(cache));

                ringbuffer_drop(&rfifo_serial_rx, wait_len);
            }
            break;

            default:
                state = PROTO_STATE_SEARCH;
                break;
        }

        rx_fifo_len = ringbuffer_data_len(&rfifo_serial_rx);
    }
}

static void sbot_proto_task_entry(void *arg)
{
    (void)(arg);
    sbot_message_t message;
    OS_Status status;
    sbot_frame_msg_t frame_msg = {0};
    while (1)
    {
        status = OS_QueueReceive(&q_message, (void *)&message, OS_WAIT_FOREVER);
        if (OS_OK != status)
        {
            continue;
        }
        LOG_D("q_msg{%d} event{%d} q_frame{%d}", OS_QueueMessagesWaiting(&q_message), message.event, OS_QueueMessagesWaiting(&q_frame_tx));

        switch (message.event)
        {
            case SBOT_PROTO_EVENT_RECV:
                if (OS_TimerIsActive(&t_timeout)) OS_TimerStop(&t_timeout);
                sbot_proto_process();
                break;
            case SBOT_PROTO_EVENT_RECV_NAK:
                OS_TimerStart(&t_resend);
                break;
            case SBOT_PROTO_EVENT_FC_IO_TMO:
                if (NULL == frame_msg.frame || NULL == frame_msg.frame->data) {
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Last frame invalid in IO flowctrl timeout %p %p\r\n", frame_msg.frame, frame_msg.frame->data);
                    break;
                }
                _pending.valid = 0;
                if (_on_event && ((struct sbot_cmd_spk_data_resp *)frame_msg.frame->data)->pkt_cnt != 0xFFFFFFFF)
                    _on_event(SBOT_EVENT_PUSH_FRAME_DONE, NULL, 0);
                /* start the next transmission immediately */
                goto __FREE_AND_SEND_NEW_FRAME;
            case SBOT_PROTO_EVENT_TIMEOUT:
            case SBOT_PROTO_EVENT_RESEND:
                /* re-send the frame */
                if (NULL == frame_msg.frame) {
                    LOG(LOG_LVL_ERROR, "[SBOTPROTO] Re-Send Frame is NULL\r\n");
                    break;
                }
                goto __SEND_FRAME;
            case SBOT_PROTO_EVENT_SEND:
                if (_pending.valid) break;
                __attribute__((fallthrough));
            case SBOT_PROTO_EVENT_RECV_RESPOND:
__FREE_AND_SEND_NEW_FRAME:
                /* free the previous frame */
                if (frame_msg.frame) OS_Free(frame_msg.frame);
                frame_msg.frame = NULL;
                /* get the new frame */
                if (OS_OK != OS_QueueReceive(&q_frame_tx, (void *)&frame_msg, 0) || NULL == frame_msg.frame) break;
                /* send the frame */
                _pending.valid = 1;
                _pending.subcmd = frame_msg.frame->data[0];
                if (_pending.subcmd == SBOT_SUBCMD_SET_OFFLINE_CONFIG) _pending.cfgcmd = frame_msg.frame->data[1];
__SEND_FRAME:
                if (!_on_output) goto __FREE_AND_SEND_NEW_FRAME;
                /* if flowctrl is not ready, start the timer and quit */
                if ((frame_msg.flowctrl == SBOT_FLOWCTRL_TYPE_IO) && _is_io_fc_ready && !_is_io_fc_ready()) {
                    OS_TimerStart(&t_resend);
                    break;
                }
                if (OS_TimerIsActive(&t_resend)) OS_TimerStop(&t_resend);
                _on_output((uint8_t *)frame_msg.frame
                    , SBOT_FRAME_SIZE(sbot_be2le_u16(frame_msg.frame->length)) + sizeof(sbot_chksum_t)
                );
                switch (frame_msg.flowctrl) {
                    case SBOT_FLOWCTRL_TYPE_ACK:
                        /* start the timeout timer to handle the ack timeout issues */
                        OS_TimerStart(&t_timeout);
                        break;
                    case SBOT_FLOWCTRL_TYPE_IO:
                        /* activate a flowctrl timer to resume the transmission after a flowctrl delay */
                        OS_TimerStart(&t_flowctrl);
                        break;
                    default:
                        goto __FREE_AND_SEND_NEW_FRAME;
                }
                break;
            default:
                break;
        }
    }
}

static void sbot_timer_resend_callback(void *arg)
{
    (void)(arg);
    sbot_message_t message = {.event = SBOT_PROTO_EVENT_RESEND};
    OS_QueueSend(&q_message, (const void *)&message, 0);
}

static void sbot_timer_timeout_callback(void *arg)
{
    (void)(arg);
    sbot_message_t message = {.event = SBOT_PROTO_EVENT_TIMEOUT};
    OS_QueueSend(&q_message, (const void *)&message, 0);
}

static void sbot_timer_flowctrl_callback(void *arg)
{
    (void)(arg);
    sbot_message_t message = {.event = SBOT_PROTO_EVENT_FC_IO_TMO};
    OS_QueueSend(&q_message, (const void *)&message, 0);
}

static int _sbot_proto_send(uint8_t *data, uint16_t size, uint32_t flag)
{
    OS_Status status;
    sbot_frame_t *frame;
    sbot_message_t message;
    sbot_frame_msg_t frame_msg;
    int _total_size = sizeof(sbot_frame_t) + size + sizeof(sbot_chksum_t);

    frame = (sbot_frame_t *)OS_Malloc(_total_size);
    if (NULL == frame)
    {
        return -1;
    }

    frame->head     = SBOT_FRAME_HEAD;
    frame->version  = SBOT_FRAME_VER_REQ;
    frame->cmd      = SBOT_FRAME_CMD,
    frame->length   = size;

    if (NULL != data)
    {
        memcpy(frame->data, data, size);
    }

    frame->data[frame->length] = sbot_protocol_calc_checksum(frame);
    frame->length = sbot_le2be_u16(size);

    frame_msg.frame = frame;
    if (flag & SBOT_FRAME_FLAG_FC_IO)       frame_msg.flowctrl = SBOT_FLOWCTRL_TYPE_IO;
    else if (flag & SBOT_FRAME_FLAG_FC_ACK) frame_msg.flowctrl = SBOT_FLOWCTRL_TYPE_ACK;
    else                                    frame_msg.flowctrl = SBOT_FLOWCTRL_TYPE_NONE;
    status = (flag & SBOT_FRAME_FLAG_URGENT) ? OS_QueueSendToFront(&q_frame_tx, (const void *)&frame_msg, SBOT_TIMEOUT_INTERVAL_MS) :
                      OS_QueueSend(&q_frame_tx, (const void *)&frame_msg, SBOT_TIMEOUT_INTERVAL_MS);
    if (OS_OK != status)
    {
        OS_Free(frame);
        LOG(LOG_LVL_ERROR, "[SBOTPROTO] Frame tx push failed.\r\n");
    }

    /* Attempt to trigger the transmission of existing data */
    message.event = SBOT_PROTO_EVENT_SEND;
    status = OS_QueueSend(&q_message, (const void *)&message, 0);
    if (OS_OK != status)
    {
        LOG(LOG_LVL_ERROR, "[SBOTPROTO] Event tx push failed.\r\n");
        return -1;
    }

    return 0;
}
#define sbot_proto_send(data, size, ...) _sbot_proto_send(data, size, (SBOT_FRAME_FLAG_FC_ACK, ##__VA_ARGS__))

int sbot_proto_init(void)
{
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_message, 16, sizeof(sbot_message_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_tx, 16, sizeof(sbot_frame_msg_t)));
    LN_ASSERT(OS_OK == OS_TimerCreate(&t_resend, OS_TIMER_ONCE, sbot_timer_resend_callback, NULL, SBOT_RESEND_INTERVAL_MS));
    LN_ASSERT(OS_OK == OS_TimerCreate(&t_flowctrl, OS_TIMER_ONCE, sbot_timer_flowctrl_callback, NULL, SBOT_FCIO_INTERVAL_MS));
    LN_ASSERT(OS_OK == OS_TimerCreate(&t_timeout, OS_TIMER_ONCE, sbot_timer_timeout_callback, NULL, SBOT_TIMEOUT_INTERVAL_MS));

    ringbuffer_init(&rfifo_serial_rx, fifo_serial_buf, sizeof(fifo_serial_buf));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_proto
                , "proto"
                , sbot_proto_task_entry
                , NULL
                , OS_PRIORITY_HIGH
                , 1*1024)
    );

    LOG(LOG_LVL_INFO, "[SBOTPROTO] sbot_proto_init done\r\n");

    return 0;
}

int sbot_proto_resync(void)
{
    if (OS_TimerIsActive(&t_resend)) OS_TimerStop(&t_resend);
    if (OS_TimerIsActive(&t_timeout)) OS_TimerStop(&t_timeout);
    {
        sbot_message_t dummy;
        while (OS_OK == OS_QueueReceive(&q_message, (void *)&dummy, 0)) {}
    }
    {
        sbot_frame_msg_t dummy;
        while (OS_OK == OS_QueueReceive(&q_frame_tx, (void *)&dummy, 0)) {}
    }
    ringbuffer_init(&rfifo_serial_rx, fifo_serial_buf, sizeof(fifo_serial_buf));
    _pending.valid = 0;
    return 0;
}

void sbot_proto_input(uint8_t *data, uint16_t size)
{
    size_t wrsize;
    sbot_message_t message;

    OS_DISABLE_INTERRUPTS();

    wrsize = ringbuffer_put(&rfifo_serial_rx, data, size);
    if (wrsize != size)
    {
        LOG(LOG_LVL_ERROR, "[SBOTPROTO] Serial fifo write failed {%d/%d}\r\n", wrsize, size);
    }

    OS_ENABLE_INTERRUPTS();

    message.event = SBOT_PROTO_EVENT_RECV;

    if (OS_OK != OS_QueueSend(&q_message, (const void *)&message, 0))
    {
        LOG(LOG_LVL_ERROR, "[SBOTPROTO] Serial rx post failed.\r\n");
    }
}

void sbot_proto_output_register(int (*on_output)(uint8_t *, uint16_t))
{
    _on_output = on_output;
}

void sbot_proto_on_event_register(int (*on_event)(sbot_event_t, uint8_t *, uint16_t))
{
    _on_event = on_event;
}

void sbot_proto_on_flowctrl_ready(bool (*is_io_ready)(void))
{
    _is_io_fc_ready = is_io_ready;
}

int sbot_query_info(void)
{
    struct sbot_cmd_version_query req_data =
    {
        .cmd = SBOT_SUBCMD_VERSION_QUERY,
    };

    if (0 >= setting_get_blob("/sbot/volume", (uint8_t *)&CFG.sbot.volume, sizeof(CFG.sbot.volume)))
    {
        CFG.sbot.volume = 100;
        setting_set_blob("/sbot/volume", (uint8_t *)&CFG.sbot.volume, sizeof(CFG.sbot.volume));
    }
    if (0 >= setting_get_blob("/sbot/mic_dB", (uint8_t *)&CFG.sbot.mic_dB, sizeof(CFG.sbot.mic_dB)))
    {
        CFG.sbot.mic_dB = 26;
        setting_set_blob("/sbot/mic_dB", (uint8_t *)&CFG.sbot.mic_dB, sizeof(CFG.sbot.mic_dB));
    }

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_query_confirm(bool succ)
{
    struct sbot_cmd_wakeup_confirm req_data =
    {
        .cmd        = SBOT_SUBCMD_VERSION_QUERY,
        .setcode    = succ ? 0x00 : 0x01,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data), SBOT_FRAME_FLAG_URGENT);
}

int sbot_set_mic_config(void)
{
    struct sbot_cmd_mic_config req_data =
    {
        .cmd            = SBOT_SUBCMD_SET_MIC_CONFIG,
        .sample_rate    = sbot_le2be_u32(16000),
        .bit            = 16,
        .channels       = 1,
        .dB             = CFG.sbot.mic_dB,
        .format         = 2,
        .max_recv_len   = sbot_le2be_u32(sizeof(fifo_serial_buf)),
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_spk_config(void)
{
    struct sbot_cmd_spk_config req_data =
    {
        .cmd            = SBOT_SUBCMD_SET_SPK_CONFIG,
        .sample_rate    = sbot_le2be_u32(16000),
        .bit            = 16,
        .volume         = CFG.sbot.volume,
        .format         = CFG.sbot.format_spk,
        .max_send_len   = sbot_le2be_u32(255),
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_mic_onoff(bool on)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_MIC,
        .on         = on ? 0x01 : 0x00,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_spk_volume(uint8_t volume)
{
    CFG.sbot.volume = volume;
    setting_set_blob("/sbot/volume", (uint8_t *)&CFG.sbot.volume, sizeof(CFG.sbot.volume));
    return sbot_set_spk_config();
}

uint8_t sbot_get_spk_volume(void)
{
    return CFG.sbot.volume;
}

int sbot_set_spk_format(uint8_t format)
{
    /**
     * 0: PCM   Supported
     * 1: SPEEX
     * 2: OPUS  Supported
     * 3: MP3
     */
    #define SUPPORT_FORMAT_MASK (0x5)
    if ((0x1 << format) & (~SUPPORT_FORMAT_MASK))
    {
        LOG(LOG_LVL_ERROR, "[SBOTPROTO] Unsupported spk format %d\r\n", format);
        return -1;
    }
    CFG.sbot.format_spk = format;
    return sbot_set_spk_config();
}

int sbot_set_spk_startstop(bool start)
{
    struct sbot_cmd_spk_data req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_SPK_DATA,
        .indicator  = start ? SBOT_SPK_INDI_START : SBOT_SPK_INDI_STOP,
        .pkt_cnt    = 0xFFFFFFFF,
    };
    if (start) _packet = 0;
#if defined(CONFIG_SMARTBOT_FLOWCTRL_USING_IO) && CONFIG_SMARTBOT_FLOWCTRL_USING_IO
    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data), SBOT_FRAME_FLAG_FC_IO);
#else
    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
#endif
}

int sbot_set_spk_data(const uint8_t *data, uint32_t size)
{
    int frame_size = sizeof(struct sbot_cmd_spk_data) + size;

    struct sbot_cmd_spk_data *req_data = OS_Malloc(frame_size);
    if (NULL == req_data) {
        return -1;
    }

    req_data->cmd = SBOT_SUBCMD_SET_SPK_DATA;
    req_data->indicator = SBOT_SPK_INDI_MID;
    req_data->pkt_cnt = sbot_le2be_u32(_packet);
    ++_packet;

    if (size > 0) {
        memcpy((void *)req_data->data, (const void *)data, size);
    }

#if defined(CONFIG_SMARTBOT_FLOWCTRL_USING_IO) && CONFIG_SMARTBOT_FLOWCTRL_USING_IO
    int ret = sbot_proto_send((uint8_t *)req_data, frame_size, SBOT_FRAME_FLAG_FC_IO);
#else
    int ret = sbot_proto_send((uint8_t *)req_data, frame_size);
#endif

    OS_Free(req_data);

    return ret;
}

int sbot_set_spk_data_is_working(void)
{
    return _pending.valid;
}

int sbot_set_kws_tmo(uint8_t timeout)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_SET_KWS_TMO,
        .on         = timeout,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_vad_onoff_or_threshold(uint8_t on_or_threshold)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_VAD,
        .on         = on_or_threshold,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_wakeup_notify(void)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_WAKE_NOTIFY,
        .on         = 0x01,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_vad_sensitivity(uint8_t sensitivity)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_VAD_SENSITIVITY,
        .on         = sensitivity,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_mic_pickup_period(uint8_t period)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_SET_PICKUP_PERIOD,
        .on         = period,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_awk_onoff(bool on)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_WAKEUP,
        .on         = on ? 0x01 : 0x00,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_set_deactivate(void)
{
    struct sbot_cmd_offline_config req_data =
    {
        .cmd        = SBOT_SUBCMD_SET_OFFLINE_CONFIG,
        .subcmd     = SBOT_SUBCMD_OFFLINE_RESET_TMO,
        .on         = 0x01,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}

int sbot_confirm_wakeup(void)
{
    struct sbot_cmd_wakeup_confirm req_data =
    {
        .cmd        = SBOT_SUBCMD_GET_OFFLINE_WAKEUP,
        .setcode    = 0x00,
    };

    return sbot_proto_send((uint8_t *)&req_data, sizeof(req_data));
}
