#include "smartbot.h"
#include "configuration.h"
#include "log.h"
#include "osal.h"
#include "smartbot_audio_res.h"
#include "smartbot_def.h"
#include "smartbot_modes.h"
#include "smartbot_player.h"
#include "smartbot_protocol.h"

#include "rbuffer.h"

#define LOG_TAG "[SBOT]"
#define LOG_LEVEL LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

typedef struct sbot_message {
    sbot_event_t event;
    uint16_t size;
    uint8_t *data;
} sbot_message_t;

static OS_Thread_t task_sbot;
static OS_Queue_t q_message, q_audio_local;

static RBuffer_t *s_mic_rbuf = NULL;

static void (*on_sbot_abort)(void) = NULL;
static void (*on_sbot_wakeup)(bool wakeup) = NULL;
static void (*on_sbot_mode_switch)(void) = NULL;
static void (*on_sbot_on_record_start)(void) = NULL;
static void (*on_sbot_on_record_data)(const uint8_t *data, uint16_t size) = NULL;
static void (*on_sbot_on_record_stop)(void) = NULL;

static int smartbot_send_event(sbot_event_t event, uint8_t *data, uint16_t size) {
    sbot_message_t message = {
        .event = event,
        .data = data,
        .size = size,
    };
    return (OS_OK == OS_QueueSend(&q_message, (const void *)&message, 0)) ? 0 : -1;
}

int smartbot_mic_data_push_back(uint8_t *data, uint32_t size) {
    return rbuffer_push_back(s_mic_rbuf, data, size);
}

static void smartbot_task_entry(void *arg) {
    (void)(arg);
    OS_Status status;
    sbot_message_t message;

    enum smartbot_state {
        SBOT_STATE_INIT,
        SBOT_STATE_READY,
    } state = SBOT_STATE_INIT;

    LOG_D("smartbot_task_entry start");

    while (1) {
        switch (state) {
        case SBOT_STATE_INIT: {
            sbot_proto_resync();
            sbot_player_reset();
            sbot_query_info();
            sbot_set_mic_config();
            sbot_set_spk_config();
            MODE_CALL(sbot_mode_get(), on_selected);
            state = SBOT_STATE_READY;
            break;
        }

        case SBOT_STATE_READY: {
            status = OS_QueueReceive(&q_message, (void *)&message, OS_WAIT_FOREVER);
            if (OS_OK != status) {
                break;
            }

            LOG_D("Event received: %d", message.event);

            switch (message.event) {
            case SBOT_EVENT_SLAVE_RESTART:
                state = SBOT_STATE_INIT;
                __attribute__((fallthrough));
            case SBOT_EVENT_VERSION_QUERIED:
                if (message.data) {
                    memset(CFG.sbot.version, 0, sizeof(CFG.sbot.version));
                    memcpy(CFG.sbot.version, message.data, message.size);
                    LOG_D("version: %s", CFG.sbot.version);
                }
                break;
            case SBOT_EVENT_EXTERNAL_ABORT:
                if (on_sbot_abort) {
                    on_sbot_abort();
                }
                smartbot_audio_clear_stream();
                break;
            case SBOT_EVENT_KEYWORDS_WAKEUP:
                MODE_CALL(sbot_mode_get(), on_spk_abort);
                __attribute__((fallthrough));
            case SBOT_EVENT_EXTERNAL_WAKEUP: {
                MODE_CALL(sbot_mode_get(), on_conv_start);
                if (on_sbot_wakeup) {
                    on_sbot_wakeup(true);
                }
                break;
            }
            case SBOT_EVENT_EXTERNAL_SHUTDOWN:
                MODE_CALL(sbot_mode_get(), on_conv_stop);
                break;
            case SBOT_EVENT_SWITCH_MODE:
                sbot_mode_switch();
                if (on_sbot_mode_switch) {
                    on_sbot_mode_switch();
                }
                __attribute__((fallthrough));
            case SBOT_EVENT_SET_MODE:
                MODE_CALL(sbot_mode_get(), on_selected);
                break;
            case SBOT_EVENT_AUDIO_INPUT_BEGIN:
                if (on_sbot_on_record_start) {
                    on_sbot_on_record_start();
                }
                MODE_CALL(sbot_mode_get(), on_mic_start);
                break;
            case SBOT_EVENT_AUDIO_INPUT: {
                uint8_t *mic_data;
                uint32_t mic_data_size = 0;
                if (rbuffer_lock_front_data_frame(s_mic_rbuf, &mic_data, &mic_data_size, 10) == 0) {
                    // LOG_I("Mic data received: %d", mic_data_size);
                    if (on_sbot_on_record_data) {
                        on_sbot_on_record_data(mic_data, mic_data_size);
                    }
                    rbuffer_unlock_and_pop_front(s_mic_rbuf);
                }
                break;
            }
            case SBOT_EVENT_AUDIO_INPUT_FIN:
                MODE_CALL(sbot_mode_get(), on_mic_stop);
                /* cos server在stop处理中会占用cpu 100ms左右，导致mic stop的串口帧无法及时下发，这里增加10ms延迟，实测1ms就可下发mic stop */
                OS_MsDelay(10);
                if (on_sbot_on_record_stop) {
                    on_sbot_on_record_stop();
                }
                break;
            case SBOT_EVENT_PUSH_FRAME_DONE:
            case SBOT_EVENT_AUDIO_OUTPUT_STREAM:
                sbot_player_push_frame();
                break;
            case SBOT_EVENT_AUDIO_OUTPUT_FIN:
            case SBOT_EVENT_AUDIO_OUTPUT_LOCAL: {
                sbot_audio_res_t res;
                if (sbot_player_load_res_busy()) {
                    break;
                }
                if (OS_OK != OS_QueueReceive(&q_audio_local, &res, 0)) {
                    LOG_D("Audio queue empty, no prompt tone left.");
                    break;
                }
                if (sbot_player_load_res(&res)) {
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
            case SBOT_EVENT_DEACTIVATED: {
                MODE_CALL(sbot_mode_get(), on_deactived);

                if (on_sbot_wakeup) {
                    on_sbot_wakeup(false);
                }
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

static void (*s_app_local_play_finish_cb)(void);

static void on_local_res_play_finish(void) {
    smartbot_send_event(SBOT_EVENT_AUDIO_OUTPUT_LOCAL, NULL, 0);
    if (s_app_local_play_finish_cb) {
        s_app_local_play_finish_cb();
    }
}

static void on_player_started(void) {
    MODE_CALL(sbot_mode_get(), on_spk_start);
}

static void on_player_stopped(void) {
    MODE_CALL(sbot_mode_get(), on_spk_stop);
}

int smartbot_init(void) {
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_message, 32, sizeof(sbot_message_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_audio_local, 8, sizeof(sbot_audio_res_t)));
    s_mic_rbuf = rbuffer_create(NULL, 80 * 20, 20, RQ_LOCK_TYPE_MUTEX);
    LN_ASSERT(s_mic_rbuf);

    sbot_proto_init();
    sbot_proto_on_event_register(smartbot_send_event);

    sbot_player_on_started(on_player_started);
    sbot_player_on_stoped(on_player_stopped);
    sbot_player_init(smartbot_send_event);
    sbot_player_on_res_play_finish(on_local_res_play_finish);

    sbot_mode_register_callback(smartbot_send_event);
    sbot_mode_init();

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_sbot, "sbot", smartbot_task_entry, NULL, OS_PRIORITY_NORMAL, 2 * 1024));

    LOG_D("smartbot_init done");

    return 0;
}

void smartbot_chat_button_trigger(sbot_button_event_t event) {
    if (q_message.handle == NULL) {
        return;
    }
    sbot_mode_button_event(event);
}

void smartbot_proto_input(uint8_t *data, uint16_t size) {
    sbot_proto_input(data, size);
}

int smartbot_audio_play_local(int id) {
    sbot_audio_res_t res;
    if (false == sbot_audio_res_get(id, &res)) {
        LOG_W("SmartBot audio get local res %d, NULL pointer", id);
        return -1;
    }
    LOG_D("SmartBot audio play local res %d", id);
    if (OS_OK != OS_QueueSend(&q_audio_local, &res, 0)) {
        LOG_E("SmartBot push local res failed, queue full");
        return -1;
    }
    smartbot_send_event(SBOT_EVENT_AUDIO_OUTPUT_LOCAL, NULL, 0);
    return 0;
}

bool smartbot_audio_is_playing_local(void) {
    return sbot_player_load_res_busy();
}

int smartbot_audio_play_local_clear(bool stop_cur_play) {
    sbot_audio_res_t res;
    if (stop_cur_play) {
        sbot_player_reset();
    }
    while (OS_OK == OS_QueueReceive(&q_audio_local, &res, 0)) {
        ;
    }
    return 0;
}

int smartbot_audio_clear_stream(void) {
    return sbot_player_clear_frames();
}

int smartbot_audio_play_stream(sbot_audio_fmt_t fmt, const uint8_t *data, uint16_t size) {
    int ret = 0;
    ret = sbot_player_load_frame(fmt, data, size);
    if (ret < 0) {
        return ret;
    }

    smartbot_send_event(SBOT_EVENT_AUDIO_OUTPUT_STREAM, NULL, 0);
    return ret;
}

int smartbot_audio_get_volume(void) {
    return sbot_player_get_volume();
}

int smartbot_audio_set_volume(uint8_t vol) {
    if (q_message.handle == NULL) {
        return -1;
    }

    return sbot_player_set_volume(vol);
}

void smartbot_restart(void) {
    smartbot_send_event(SBOT_EVENT_SLAVE_RESTART, NULL, 0);
}

void smartbot_load_mode(void) {
    static bool _inited = false;
    if (!_inited) {
        _inited = true;
        sbot_mode_load();
        smartbot_send_event(SBOT_EVENT_SET_MODE, NULL, 0);
    }
}

sbot_mode_type_t smartbot_get_mode_type(void) {
    return sbot_mode_get()->type;
}

int smartbot_set_custom_cmd_word(const sbot_custom_cmd_word_t *cmd_word, uint32_t size) {
    if (q_message.handle == NULL) {
        return -1;
    }

    return sbot_set_custom_cmd_key(cmd_word, size);
}

void smartbot_on_output(int (*output)(const uint8_t *data, uint16_t num)) { sbot_proto_output_register(output); }
void smartbot_on_flowctrl_ready(bool (*is_io_ready)(void)) { sbot_proto_on_flowctrl_ready(is_io_ready); }
void smartbot_on_abort(void (*cb)(void)) { on_sbot_abort = cb; }
void smartbot_on_wakeup(void (*cb)(bool wakeup)) { on_sbot_wakeup = cb; }
void smartbot_on_mode_switch(void (*cb)(void)) { on_sbot_mode_switch = cb; }
void smartbot_on_audio_record_start(void(*cb)) { on_sbot_on_record_start = cb; }
void smartbot_on_audio_record_data(void (*cb)(const uint8_t *data, uint16_t size)) { on_sbot_on_record_data = cb; }
void smartbot_on_audio_record_stop(void(*cb)) { on_sbot_on_record_stop = cb; }
void smartbot_on_local_play_finish(void (*cb)(void)) { s_app_local_play_finish_cb = cb; }
void smartbot_on_volume_change(void (*cb)(uint8_t cur_vol, uint8_t last_vol)) { sbot_player_on_volume_changed(cb); }
