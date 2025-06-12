#include <ln_compiler.h>
#include <osal.h>
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"
#include "serial_async.h"
#include "smartbot_protocol.h"
#include "smartbot_modes.h"
#include "smartbot.h"
#include "audio_buffer.h"
#include "audio_def.h"
#include "server_interface.h"

#define CONFIG_AUDIO_STREAM_IDLE_TIME   (200)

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

typedef enum smartbot_event
{
    SBOT_EVENT_FRAME_RX             = 0x01,
    SBOT_EVENT_SLAVE_RESTART,
    SBOT_EVENT_KWS_WAKEUP,
    SBOT_EVENT_EXTERNAL_WAKEUP,
    SBOT_EVENT_EXTERNAL_SHUTDOWN,
    SBOT_EVENT_AUDIO_PLAY_STREAM,
    SBOT_EVENT_AUDIO_PLAY_LOCAL,
    SBOT_EVENT_AUDIO_PLAY_STOP,
    SBOT_EVENT_SET_MODE,
    SBOT_EVENT_MIC_DATA_STOP,
    SBOT_EVENT_AUDIO_SET_VOLUME,
}
sbot_event_t;

typedef struct smartbot_message
{
    uint8_t *data;
    uint16_t size;
}
sbot_msg_t;

typedef struct smartbot_rsp_message
{
    sbot_event_t event;
    sbot_frame_t *frame;
}
sbot_rsp_msg_t;

typedef struct smartbot_audio
{
    uint8_t    *end;
    uint8_t    *curr;
    uint16_t    framesize;
    uint16_t    playing;
    OS_Mutex_t  lock;
}
sbot_audio_t;

static OS_Thread_t task_sbot_req, task_sbot_rsp;
static OS_Queue_t  q_event, q_resp, q_frame_ack;
static OS_Timer_t  t_player;
static sbot_audio_t sbot_audio;
static audio_res_t *sbot_audio_res_table[] = SBOT_AUDIO_RES_TABLE;
static uint8_t sbot_spk_volume = 100;

static inline int smartbot_send_event(sbot_event_t event)
{
    return OS_QueueSend(&q_event, (const void *)&event, 0);
}

static inline int smartbot_recv_event(sbot_event_t *event, OS_Time_t timeout)
{
    return OS_QueueReceive(&q_event, (void *)event, timeout);
}

static void smartbot_audio_play_timeout(void *arg)
{
    (void)arg;
    smartbot_send_event(SBOT_EVENT_AUDIO_PLAY_STOP);
}

static void smartbot_frame_rx_callback(sbot_frame_t *frame)
{
    sbot_rsp_msg_t msg = {.event = SBOT_EVENT_FRAME_RX, .frame = frame, };
    if (OS_OK != OS_QueueSend(&q_resp, (const void *)&msg, 0))
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot serial frame post failed\r\n");
    }
}

static void server_on_state_changed(device_state_t state)
{
    switch (state)
    {
        case DEV_STATE_IDLE:
            smartbot_audio_play_local(SBOT_AUDIO_RES_CONNECTED);
            break;

        default:
            break;
    }
}

static sbot_frame_t *smartbot_talk(uint8_t *data, uint16_t size)
{
    OS_Status status;
    sbot_frame_t *rsp_frame = NULL;

    smartbot_protocol_send_payload(data, size);

    status = OS_QueueReceive(&q_frame_ack, (void *)&rsp_frame, SMARTBOT_FRAME_WAIT_MS_MAX);
    if (OS_OK != status || NULL == rsp_frame)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot talk failed [err = %d], please check the UART connection.\r\n", status);
    }

    return rsp_frame;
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
        uint8_t query_type;
        uint8_t flowctrl;
        uint8_t flowctrl_act_level;
        uint8_t version[10];
    }
    __PACKED__ *rsp_data = (struct smartbot_version_query_resp *)(rsp->data);

    LOG(LOG_LVL_INFO, "[SBOT] subcmd: %02X query_type: %d version: %s\r\n", rsp_data->cmd, rsp_data->query_type, rsp_data->version);

    status = !(rsp_data->cmd == req_data.cmd);

    struct smartbot_version_confirm
    {
        uint8_t     cmd;
        uint8_t     setcode;
    }
    __PACKED__ cfm_data =
    {
        .cmd        = SBOT_CMD_VERSION_QUERY,
        .setcode    = status,
    };

    smartbot_protocol_send_payload((uint8_t *)&cfm_data, sizeof(cfm_data));

    OS_Free(rsp);

    return status;
}

static int smartbot_set_mic(void)
{
    sbot_frame_t *rsp = NULL;
    int status = 0;
    struct smartbot_mic_config
    {
        uint8_t     cmd;
        uint32_t    sample_rate;
        uint8_t     bit;
        uint8_t     channels;
        uint8_t     dB; /* 0-32dB */
        uint8_t     format;
        uint32_t    max_recv_len;
    }
    __PACKED__ req_data =
    {
        .cmd            = SBOT_CMD_SET_MIC_CONFIG,
        .sample_rate    = smartbot_le2be_u32(16000),
        .bit            = 16,
        .channels       = 1,
        .dB             = 26,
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

    status = ((rsp_data->cmd == req_data.cmd) && (rsp_data->retcode == 0x00)) ? 0 : -1;
    LOG(LOG_LVL_INFO, "[SBOT] subcmd: %02X retcode: %d\r\n", rsp_data->cmd, rsp_data->retcode);

    OS_Free(rsp);

    return status;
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
        .volume         = sbot_spk_volume,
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

int smartbot_set_offline_config(sbot_offline_subcmd_t subcmd, uint8_t on)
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

    ret = (((rsp_data->cmd == req_data.cmd) &&
            (rsp_data->subcmd == req_data.subcmd) &&
            (rsp_data->retcode == 0x00)) ?
            0 : -1);

    OS_Free(rsp);

    return ret;
}

static int smartbot_set_spk_data(uint8_t pkt_indi, uint8_t *data, uint16_t size)
{
    sbot_frame_t *rsp = NULL;
    int ret = 0;
    static uint32_t pkt_cnt = 0;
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

    pkt_cnt = (pkt_indi == SBOT_PKT_INDI_START) ? 0 : pkt_cnt;

    req_data->cmd = SBOT_CMD_SET_SPK_DATA;
    req_data->indicator = pkt_indi;
    req_data->pkt_cnt = smartbot_le2be_u32(pkt_cnt);

    if (size)
    {
        memcpy(req_data->data, data, size);
    }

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
    if (res >= SBOT_AUDIO_RES_MAX) return -1;

    if (OS_OK != OS_MutexLock(&sbot_audio.lock, 0)) return -1;

    sbot_audio.curr = sbot_audio_res_table[res]->base;
    sbot_audio.end = sbot_audio_res_table[res]->end;
    sbot_audio.framesize = sbot_audio_res_table[res]->framesize;

    OS_MutexUnlock(&sbot_audio.lock);

    LOG(LOG_LVL_INFO, "[SBOT] SmartBot set local audio, {res:%d}\r\n", res);

    smartbot_send_event(SBOT_EVENT_AUDIO_PLAY_LOCAL);

    return 0;
}

static int smartbot_audio_play_shutdown(void)
{
    sbot_audio.playing = 0;
    smartbot_set_spk_data(SBOT_PKT_INDI_STOP, NULL, 0);
    LOG(LOG_LVL_INFO, "[SBOT] =================== SmartBot audio play stop ===================\r\n");
    return 0;
}

static int smartbot_audio_play(uint8_t *data, uint16_t size)
{
    if (!sbot_audio.playing)
    {
        if (!smartbot_set_spk_data(SBOT_PKT_INDI_START, NULL, 0))
        {
            sbot_audio.playing = 1;
            LOG(LOG_LVL_INFO, "[SBOT] =================== SmartBot audio play start ===============\r\n");
        }
        else
        {
            LOG(LOG_LVL_ERROR, "[SBOT] SmartBot audio play start failed\r\n");
            return -1;
        }
    }

    OS_TimerChangePeriod(&t_player, CONFIG_AUDIO_STREAM_IDLE_TIME);

    return smartbot_set_spk_data(SBOT_PKT_INDI_MID, data, size);
}

static void smartbot_req_task_entry(void *arg)
{
    (void)(arg);

    OS_Status status;
    sbot_event_t event;

    enum smartbot_state
    {
        SBOT_STATE_INIT,
        SBOT_STATE_READY,
    }
    state = SBOT_STATE_INIT;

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
                state = SBOT_STATE_READY;
                break;
            }

            case SBOT_STATE_READY:
            {
                status = smartbot_recv_event((void *)&event, OS_WAIT_FOREVER);
                if (OS_OK != status)
                {
                    break;
                }

                switch (event)
                {
                    case SBOT_EVENT_SLAVE_RESTART:
                    {
                        LOG(LOG_LVL_INFO, "[SBOT] ============================== slave reset ==============================\r\n");
                        state = SBOT_STATE_INIT;
                        break;
                    }

                    case SBOT_EVENT_EXTERNAL_WAKEUP:
                    {
                        MODE_CALL(sbot_mode_get(), on_conv_start);
                        smartbot_audio_play_local(SBOT_AUDIO_RES_WAKEUP);
                        LOG(LOG_LVL_INFO, "[SBOT] ============================== external wake up ==============================\r\n");
                        break;
                    }

                    case SBOT_EVENT_EXTERNAL_SHUTDOWN:
                    {
                        MODE_CALL(sbot_mode_get(), on_conv_stop);
                        LOG(LOG_LVL_INFO, "[SBOT] ============================== external shutdown ==============================\r\n");
                        break;
                    }

                    case SBOT_EVENT_SET_MODE:
                    {
                        MODE_CALL(sbot_mode_get(), on_selected);
                        smartbot_audio_play_local(sbot_mode_get()->res);
                        LOG(LOG_LVL_INFO, "[SBOT] ============================== set mode ==============================\r\n");
                        break;
                    }
                    
                    case SBOT_EVENT_MIC_DATA_STOP:
                    {
                        MODE_CALL(sbot_mode_get(), on_mic_stop);
                        break;
                    }

                    case SBOT_EVENT_AUDIO_SET_VOLUME:
                    {
                        smartbot_set_spk();
                        break;
                    }

                    case SBOT_EVENT_AUDIO_PLAY_STREAM:
                    {
                        uint16_t size = 0;
                        uint8_t *data = NULL;
                        int ret;

                        if (!sbot_audio.playing && audio_buffer_block_cnt() < 10)
                        {
                            /* do buffering */
                            break;
                        }

                        data = audio_buffer_peek(&size);
                        /* audio buffer empty */
                        if (NULL == data)
                        {
                            break;
                        }

                        ret = smartbot_audio_play(data, size);
                        // LOG(LOG_LVL_INFO, "[SBOT] SmartBot play stream data: %p %d\r\n", data, size);
                        if (!ret)
                        {
                            audio_buffer_dequeue();
                        }
                        else
                        {
                            OS_MsDelay(40);
                        }

                        smartbot_send_event(SBOT_EVENT_AUDIO_PLAY_STREAM);
                        break;
                    }

                    case SBOT_EVENT_AUDIO_PLAY_LOCAL:
                    {
                        OS_MutexLock(&sbot_audio.lock, OS_WAIT_FOREVER);
                        smartbot_audio_play_shutdown();
                        while (sbot_audio.curr + sbot_audio.framesize <= sbot_audio.end)
                        {
                            if (!smartbot_audio_play(sbot_audio.curr, sbot_audio.framesize))
                            {
                                sbot_audio.curr += sbot_audio.framesize;
                            }
                            else
                            {
                                OS_MsDelay(40);
                            }
                        }
                        OS_MutexUnlock(&sbot_audio.lock);
                        smartbot_audio_play_shutdown();
                        audio_buffer_clear();
                        break;
                    }

                    case SBOT_EVENT_AUDIO_PLAY_STOP:
                    {
                        smartbot_audio_play_shutdown();
                        break;
                    }

                    default:
                        break;
                }
                break;
            }

            default:
                break;
        }
    }

    OS_ThreadDelete(&task_sbot_req);
}

static void smartbot_rsp_task_entry(void *arg)
{
    (void)(arg);

    OS_Status status;
    uint8_t subcmd;
    sbot_rsp_msg_t message;
    sbot_frame_t *frame;

    LOG(LOG_LVL_INFO, "[SBOT] smartbot_rsp_task_entry start\r\n");

    while (1)
    {
        status = OS_QueueReceive(&q_resp, (void *)&message, OS_WAIT_FOREVER);
        if (OS_OK != status)
        {
            continue;
        }

        switch (message.event)
        {
            case SBOT_EVENT_FRAME_RX:
            {
                goto __PROCESS_FRAME;
            }

            case SBOT_EVENT_EXTERNAL_WAKEUP:
            {
                server_if_send_abort(NULL);
                server_if_connect();
                smartbot_send_event(message.event);
                break;
            }

            case SBOT_EVENT_EXTERNAL_SHUTDOWN:
            {
                smartbot_send_event(message.event);
                break;
            }

            case SBOT_EVENT_SET_MODE:
            {
                server_if_send_abort(NULL);
                sbot_mode_switch();
                smartbot_send_event(message.event);
                break;
            }

            default:
                break;
        }

        continue;

__PROCESS_FRAME:
        frame = message.frame;
        subcmd = frame->data[0];

        switch (subcmd)
        {
            case SBOT_CMD_VERSION_QUERY:
            {
                uint8_t query_type = frame->data[1];
                /* The slave's MCU restarted and actively reported version data, send the event to the host thread. */
                if (0 == query_type)
                {
                    smartbot_send_event(SBOT_EVENT_SLAVE_RESTART);
                    break;
                }
                /* else, this frame of data is an ACK to the host, appended to the queue. */
                __attribute__((fallthrough));
            }
            case SBOT_CMD_SET_MIC_CONFIG:
            case SBOT_CMD_SET_SPK_CONFIG:
            case SBOT_CMD_SET_WAKEUP_PIN:
            case SBOT_CMD_SET_SPK_DATA:
            case SBOT_CMD_SET_OFFLINE_CONFIG:
            {
                status = OS_QueueSend(&q_frame_ack, (const void *)&frame, 0);
                if (OS_OK != status)
                {
                    LOG(LOG_LVL_ERROR, "[SBOT] Frame ack post failed, %d\r\n", status);
                    break;
                }
                /* frame posted to the q_frame_ack will be handled by the other thread, so DO NOT free the memory of the frame now */
                continue;
            }

            case SBOT_CMD_GET_MIC_DATA:
            {
                struct smartbot_mic_data
                {
                    uint8_t     cmd;
                    uint8_t     indicator;
                    uint8_t     data[0];
                }
                __PACKED__ *mic_data = (struct smartbot_mic_data *)&(frame->data[0]);

                switch (mic_data->indicator)
                {
                    case SBOT_PKT_INDI_START:
                        LOG(LOG_LVL_INFO, "[SBOT] server upload start\r\n");
                        server_if_audio_upload_start();
                        break;
                    case SBOT_PKT_INDI_STOP:
                        LOG(LOG_LVL_INFO, "[SBOT] server upload stop\r\n");
                        server_if_audio_upload_stop();
                        smartbot_send_event(SBOT_EVENT_MIC_DATA_STOP);
                        break;
                    default:
                        server_if_audio_upload_mid(mic_data->data, smartbot_be2le_u16(frame->length) - sizeof(struct smartbot_mic_data));
                        break;
                }
                break;
            }

            case SBOT_CMD_GET_OFFLINE_WAKEUP:
            {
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

                server_if_send_abort(NULL);
                smartbot_protocol_send_payload((uint8_t *)&cfm_data, sizeof(cfm_data));
                LOG(LOG_LVL_INFO, "[SBOT] ============================== kws wake up ==============================\r\n");
                smartbot_audio_play_local(SBOT_AUDIO_RES_WAKEUP);
                server_if_connect();
                break;
            }

            case SBOT_CMD_GET_TIME_OUT:
            {
                LOG(LOG_LVL_INFO, "[SBOT] ============================== deactivated ==============================\r\n");
                break;
            }

            default:
                break;
        }

        OS_Free(frame);
    }

    OS_ThreadDelete(&task_sbot_rsp);
}

static void on_mode_event(sbot_mode_event_t event)
{
    switch (event)
    {
        case SBOT_MEVT_CONV_MODE_SWITCH:
        {
            sbot_rsp_msg_t message = {.event = SBOT_EVENT_SET_MODE, };
            OS_QueueSend(&q_resp, (const void *)&message, 0);
            break;
        }

        case SBOT_MEVT_CONV_START:
        {
            sbot_rsp_msg_t message = {.event = SBOT_EVENT_EXTERNAL_WAKEUP, };
            OS_QueueSend(&q_resp, (const void *)&message, 0);
            break;
        }

        case SBOT_MEVT_CONV_STOP:
        {
            sbot_rsp_msg_t message = {.event = SBOT_EVENT_EXTERNAL_SHUTDOWN, };
            OS_QueueSend(&q_resp, (const void *)&message, 0);
            break;
        }

        default:
            break;
    }
}

int smartbot_init(void)
{
    smartbot_protocol_init(smartbot_frame_rx_callback);

    sbot_mode_register_callback(on_mode_event);

    LN_ASSERT(OS_OK == OS_QueueCreate(&q_resp,      32, sizeof(sbot_rsp_msg_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_ack, 32, sizeof(sbot_frame_t *)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_event,     16, sizeof(sbot_event_t)));

    LN_ASSERT(OS_OK == OS_TimerCreate(&t_player, OS_TIMER_ONCE, smartbot_audio_play_timeout, NULL, CONFIG_AUDIO_STREAM_IDLE_TIME));

    LN_ASSERT(OS_OK == OS_MutexCreate(&sbot_audio.lock));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_sbot_req
                , "sbot_req"
                , smartbot_req_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 4*1024)
    );

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_sbot_rsp
                , "sbot_rsp"
                , smartbot_rsp_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 2*1024)
    );

    server_if_register_callback(server_on_state_changed);

    LOG(LOG_LVL_INFO, "[SBOT] smartbot_init done\r\n");

    return 0;
}

int smartbot_load_mode(void)
{
    sbot_mode_load();
    smartbot_send_event(SBOT_EVENT_SET_MODE);
    return 0;
}

int smartbot_audio_play_stream(void)
{
    return smartbot_send_event(SBOT_EVENT_AUDIO_PLAY_STREAM);
}

int smartbot_audio_set_volume(uint8_t vol)
{
    sbot_spk_volume = vol;
    return smartbot_send_event(SBOT_EVENT_AUDIO_SET_VOLUME);
}
