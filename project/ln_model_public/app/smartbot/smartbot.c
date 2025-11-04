#include "smartbot.h"
#include "osal.h"
#include "log.h"
#include "smartbot_audio_res.h"
#include "smartbot_def.h"
#include "smartbot_modes.h"
#include "smartbot_player.h"
#include "smartbot_protocol.h"
#include "configuration.h"

#define LOG_TAG     "[SBOT]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

typedef struct sbot_message
{
    sbot_event_t event;
    uint8_t *data;
    uint16_t size;
}
sbot_message_t;

static OS_Thread_t task_sbot;
static OS_Queue_t  q_message, q_audio_local;

static void (*on_sbot_wakeup)(uint8_t *data, uint16_t size);
static void (*on_sbot_mode_switch)(void);
static void (*on_sbot_on_record_start)(void);
static void (*on_sbot_on_record_data)(uint8_t *data, uint16_t size);
static void (*on_sbot_on_record_stop)(void);
static const uint8_t *(*on_sbot_on_get_local_audio_data)(void);

static inline int smartbot_send_event(sbot_event_t event, uint8_t *data, uint16_t size)
{
    sbot_message_t message = {.event = event, .data = data, .size = size, };
    return (OS_OK == OS_QueueSend(&q_message, (const void *)&message, 0)) ? 0 : -1;
}

static void smartbot_task_entry(void *arg)
{
    (void)(arg);
    OS_Status status;
    sbot_message_t message;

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
                sbot_proto_resync();
                sbot_player_reset();
                sbot_query_info();
                sbot_set_mic_config();
                sbot_set_spk_config();
                state = SBOT_STATE_READY;
                break;
            }

            case SBOT_STATE_READY:
            {
                status = OS_QueueReceive(&q_message, (void *)&message, OS_WAIT_FOREVER);
                if (OS_OK != status)
                {
                    break;
                }

                LOG_D("Event received: %d", message.event);

                switch (message.event)
                {
                    case SBOT_EVENT_SLAVE_RESTART:
                        state = SBOT_STATE_INIT;
                        LOG(LOG_LVL_INFO, "[SBOT] ------------------------------- slave reset ------------------------------\r\n");
                        __attribute__((fallthrough));
                    case SBOT_EVENT_VERSION_QUERIED:
                        if (message.data)
                        {
                            memset(CFG.sbot.version, 0, sizeof(CFG.sbot.version));
                            memcpy(CFG.sbot.version, message.data, message.size);
                            LOG(LOG_LVL_INFO, "[SBOT] version: %s\r\n", CFG.sbot.version);
                        }
                        break;
                    case SBOT_EVENT_KEYWORDS_WAKEUP:
                        MODE_CALL(sbot_mode_get(), on_spk_abort);
                        __attribute__((fallthrough));
                    case SBOT_EVENT_EXTERNAL_WAKEUP:
                    {
                        MODE_CALL(sbot_mode_get(), on_conv_start);
                        int event_id = -1;
                        memcpy(&event_id, message.data, message.size);
                        // smartbot_audio_play_local(event_id); // 移动到server下做
                        LOG(LOG_LVL_INFO, "[SBOT] --------------------------------- wake up %d --------------------------------\r\n", event_id);
                        if (on_sbot_wakeup) on_sbot_wakeup(message.data, message.size);
                        break;
                    }
                    case SBOT_EVENT_EXTERNAL_SHUTDOWN:
                        MODE_CALL(sbot_mode_get(), on_conv_stop);
                        LOG(LOG_LVL_INFO, "[SBOT] ---------------------------- external shutdown ---------------------------\r\n");
                        break;
                    case SBOT_EVENT_SWITCH_MODE:
                        sbot_mode_switch();
                        if (on_sbot_mode_switch) on_sbot_mode_switch();
                        __attribute__((fallthrough));
                    case SBOT_EVENT_SET_MODE:
                        MODE_CALL(sbot_mode_get(), on_selected);
                        smartbot_audio_play_local(sbot_mode_get()->res);
                        LOG(LOG_LVL_INFO, "[SBOT] -------------------------------- set mode --------------------------------\r\n");
                        break;
                    case SBOT_EVENT_AUDIO_INPUT_BEGIN:
                        if (on_sbot_on_record_start) on_sbot_on_record_start();
                        MODE_CALL(sbot_mode_get(), on_mic_start);
                        break;
                    case SBOT_EVENT_AUDIO_INPUT:
                        if (NULL == message.data) {
                            LOG(LOG_LVL_ERROR, "[SBOT] Audio input data is NULL\r\n");
                            break;
                        }
                        if (on_sbot_on_record_data) on_sbot_on_record_data(message.data, message.size);
                        break;
                    case SBOT_EVENT_AUDIO_INPUT_FIN:
                        MODE_CALL(sbot_mode_get(), on_mic_stop);
                        /* cos server在stop处理中会占用cpu 100ms左右，导致mic stop的串口帧无法及时下发，这里增加10ms延迟，实测1ms就可下发mic stop */
                        OS_MsDelay(10);
                        if (on_sbot_on_record_stop) on_sbot_on_record_stop();
                        break;
                    case SBOT_EVENT_PUSH_FRAME_DONE:
                    case SBOT_EVENT_AUDIO_OUTPUT:
                        sbot_player_push_frame();
                        break;
                    case SBOT_EVENT_AUDIO_OUTPUT_FIN:
                    case SBOT_EVENT_AUDIO_OUTPUT_LOCAL:
                    {
                        sbot_audio_res_t *res = NULL;
                        if (sbot_player_load_res_busy()) break;
                        if (OS_OK != OS_QueueReceive(&q_audio_local, (void *)&res, 0))
                        {
                            LOG_D("Audio queue empty, no prompt tone left.");
                            break;
                        }
                        if (sbot_player_load_res(res))
                        {
                            LOG_D("Audio queue load failed");
                            break;
                        }
                        sbot_player_push_frame();
                        break;
                    }
                    case SBOT_EVENT_SLAVE_SPEAK_END:
                        sbot_player_push_frame();
                        __attribute__((fallthrough));
                    case SBOT_EVENT_SLAVE_SPEAK_PLAYING:
                        sbot_player_set_speaking_status(message.event == SBOT_EVENT_SLAVE_SPEAK_PLAYING);
                        break;
                    case SBOT_EVENT_DEACTIVATED:
                    {
                        if (!message.data) {
                            LOG(LOG_LVL_ERROR, "error, [%s,%d], event is null\r\n", __func__, __LINE__);
                            return;
                        }
                        if (message.size != sizeof(int)) {
                            LOG(LOG_LVL_ERROR, "error, [%s,%d], data length\r\n", __func__, __LINE__);
                            OS_Free(message.data);
                            return;
                        }
                        int event_id = -1;
                        memcpy(&event_id, message.data, message.size);
                        OS_Free(message.data);
                        MODE_CALL_VAR(sbot_mode_get(), on_timeout, event_id);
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
}

static int on_mode_event(sbot_event_t event, uint8_t *data, uint16_t size)
{
    return smartbot_send_event(event, data, size);
}

static void on_player_started(void)
{
    MODE_CALL(sbot_mode_get(), on_spk_start);
    LOG_I("------------------------------ Start playing -----------------------------");
}

static void on_player_stopped(void)
{
    MODE_CALL(sbot_mode_get(), on_spk_stop);
    LOG_I("------------------------------ Stop playing ------------------------------");
}

int smartbot_init(void)
{
    sbot_audio_res_init(on_sbot_on_get_local_audio_data());

    sbot_proto_init();
    sbot_proto_on_event_register(smartbot_send_event);

    sbot_player_on_started(on_player_started);
    sbot_player_on_stoped(on_player_stopped);
    sbot_player_init(smartbot_send_event);

    sbot_mode_register_callback(on_mode_event);
    sbot_mode_init();

    LN_ASSERT(OS_OK == OS_QueueCreate(&q_message, 32, sizeof(sbot_message_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_audio_local, 4, sizeof(sbot_audio_res_t *)));
    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_sbot
                , "sbot"
                , smartbot_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 2*1024)
    );

    LOG(LOG_LVL_INFO, "[SBOT] smartbot_init done\r\n");

    return 0;
}

void smartbot_on_output(int (*output)(uint8_t *, uint16_t)) { sbot_proto_output_register(output); }
void smartbot_on_flowctrl_ready(bool (*is_io_ready)(void)) { sbot_proto_on_flowctrl_ready(is_io_ready); }
void smartbot_on_ui_event(sbot_event_t event) { sbot_mode_on_event(event); }
void smartbot_on_timeout(void (*cb)(void)) { sbot_mode_register_timeout_callback(cb); }
void smartbot_on_wakeup(void (*cb)(uint8_t *data, uint16_t size)) { on_sbot_wakeup = cb; }
void smartbot_on_mode_switch(void (*cb)(void)) { on_sbot_mode_switch = cb; }
void smartbot_on_audio_record_start(void (*cb)) { on_sbot_on_record_start = cb; }
void smartbot_on_audio_record_data(void (*cb)(uint8_t *data, uint16_t size)) { on_sbot_on_record_data = cb; }
void smartbot_on_audio_record_stop(void (*cb)) { on_sbot_on_record_stop = cb; }
void smartbot_on_get_local_audio_data(const uint8_t *(*cb)(void)) { on_sbot_on_get_local_audio_data = cb; }

int smartbot_audio_play_local(int id)
{
    sbot_audio_res_t *res = sbot_audio_res_get(id);
    if (NULL == res) RETURN_LOG(LOG_LVL_WARN, -1, "[SBOT] SmartBot audio get local res %d, NULL pointer\r\n", id);
    LOG(LOG_LVL_INFO, "[SBOT] SmartBot audio play local res %d\r\n", id);
    if (OS_OK != OS_QueueSend(&q_audio_local, (const void *)&res, 0)) RETURN_LOG(LOG_LVL_ERROR, -1, "[SBOT] SmartBot push local res failed, queue full\r\n");
    smartbot_send_event(SBOT_EVENT_AUDIO_OUTPUT_LOCAL, NULL, 0);
    return 0;
}

int smartbot_audio_clear_stream(void)
{
    LOG_D("Smartbot audio clear stream");
    return sbot_player_clear_frames();
}

int smartbot_audio_play_stream(sbot_audio_frame_t frame)
{
    int ret = 0;
    LOG_D("Smartbot audio play stream %ld bytes", frame.size);
    ret = sbot_player_load_frame(frame, 500);
    if (ret < 0)
    {
        LOG_W("Smartbot audio stream play {%ld} bytes failed{%d}, alloc{%d}", frame.size, ret, frame.alloc);
        if (frame.alloc) OS_Free((void *)frame.data);
    }
    smartbot_send_event(SBOT_EVENT_AUDIO_OUTPUT, NULL, 0);
    return ret;
}

int smartbot_audio_set_volume(uint8_t vol)
{
    return sbot_player_set_volume(vol);
}

void smartbot_proto_input(uint8_t *data, uint16_t size)
{
    sbot_proto_input(data, size);
}

void smartbot_restart(void)
{
    smartbot_send_event(SBOT_EVENT_SLAVE_RESTART, NULL, 0);
}

void smartbot_set_idle(void)
{
    MODE_CALL(sbot_mode_get(), on_set_idle);
}

void smartbot_load_mode(void)
{
    static bool _inited = false;
    if (!_inited)
    {
        _inited = true;
        sbot_mode_load();
        smartbot_send_event(SBOT_EVENT_SET_MODE, NULL, 0);
    }
}
