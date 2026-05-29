#include "smartbot_modes.h"
#include <ln_utils.h>
#include "FreeRTOS.h"
#include "freertos_timer.h"
#include "smartbot_audio_res.h"
#include "smartbot_def.h"
#include "smartbot_protocol.h"
#include "system_parameter.h"

#define LOG_TAG "[SBOTMODE]"
#define LOG_LEVEL LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

#define SBOT_MODE_KEY ((const char *)"50_sbot_mode")

#define SBOT_MODE_EVT_CALL(event_id)                    \
    do {                                                \
        if (on_sbot_mode_event_cb)                      \
            on_sbot_mode_event_cb((event_id), NULL, 0); \
    } while (0)

static on_sbot_mode_event_t on_sbot_mode_event_cb;
static uint8_t _this_mode_index = 0;

static enum {
    VAD_CONV_STATE_IDLE,
    VAD_CONV_STATE_SPEAK,
    VAD_CONV_STATE_LISTEN,
} s_vad_conv_state = VAD_CONV_STATE_IDLE;

static void on_vad_conv_btn_event(sbot_mode_t *mode_inst, sbot_button_event_t event) {
    LN_UNUSED(mode_inst);
    switch (event) {
    case SBOT_BUTTON_EVENT_DOUBLE_CLICK: {
        SBOT_MODE_EVT_CALL(SBOT_EVENT_SWITCH_MODE);
        break;
    }
    case SBOT_BUTTON_EVENT_SHORT_PRESSED:
        __attribute__((fallthrough));
    case SBOT_BUTTON_EVENT_LONG_PRESSED: {
        if (s_vad_conv_state == VAD_CONV_STATE_IDLE) {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_WAKEUP);
        } else {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_SHUTDOWN);
        }
        break;
    }
    case SBOT_BUTTON_EVENT_FORCE_WAKEUP: {
        if (s_vad_conv_state == VAD_CONV_STATE_IDLE) {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_WAKEUP);
        }
        break;
    }
    case SBOT_BUTTON_EVENT_FORCE_SHUTDOWN: {
        if (s_vad_conv_state != VAD_CONV_STATE_IDLE) {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_SHUTDOWN);
        }
        break;
    }
    default:
        break;
    }
}

static void on_vad_conv_selected(sbot_mode_t *mode_inst) {
    (void)(mode_inst);
    sbot_set_keep_wake_silent_timeout(60);
    sbot_set_audio_wakeup_key_onoff(1);
    sbot_set_vad_onoff_or_threshold(25);
    // sbot_set_wakeup_notify();
    sbot_set_mic_onoff(1);
    s_vad_conv_state = VAD_CONV_STATE_IDLE;
}

static void on_vad_deactived(sbot_mode_t *mode_inst) {
    (void)(mode_inst);
    s_vad_conv_state = VAD_CONV_STATE_IDLE;
}

static void on_vad_conv_start(sbot_mode_t *mode_inst) {
    (void)(mode_inst);
    sbot_set_wakeup_notify();
    s_vad_conv_state = VAD_CONV_STATE_LISTEN;
}

static void on_vad_conv_stop(sbot_mode_t *mode_inst) {
    (void)(mode_inst);
    sbot_set_deactivate();
    s_vad_conv_state = VAD_CONV_STATE_IDLE;
}

static sbot_mode_t sbot_mode_vad_conv = {
    .type = SBOT_MODE_TYPE_VAD,
    .on_btn_event = on_vad_conv_btn_event,
    .on_selected = on_vad_conv_selected,
    .on_deactived = on_vad_deactived,
    .on_conv_start = on_vad_conv_start,
    .on_conv_stop = on_vad_conv_stop,
};

/* ----------------------- longpress conversation mode ---------------------- */

static void on_longpress_conv_btn_event(sbot_mode_t *mode_inst, sbot_button_event_t event) {
    (void)(mode_inst);

    static bool pressed = false;
    switch (event) {
    case SBOT_BUTTON_EVENT_DOUBLE_CLICK: {
        SBOT_MODE_EVT_CALL(SBOT_EVENT_SWITCH_MODE);
        break;
    }
    case SBOT_BUTTON_EVENT_SHORT_PRESSED: {
        SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_ABORT);
        break;
    }
    case SBOT_BUTTON_EVENT_LONG_PRESSING: {
        pressed = true;
        SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_WAKEUP);
        break;
    }
    case SBOT_BUTTON_EVENT_LONG_PRESSED: {
        if (pressed) {
            pressed = false;
            SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_SHUTDOWN);
        }
        break;
    }

    default:
        break;
    }
}

static void on_longpress_conv_selected(sbot_mode_t *mode_inst) {
    (void)mode_inst;
    sbot_set_mic_pickup_period(60);
    sbot_set_mic_onoff(0);
    sbot_set_audio_wakeup_key_onoff(0);
    sbot_set_vad_onoff_or_threshold(0);
}

static void on_longpress_conv_start(sbot_mode_t *mode_inst) {
    (void)mode_inst;
    sbot_set_mic_onoff(1);
}

static void on_longpress_conv_stop(sbot_mode_t *mode_inst) {
    (void)mode_inst;
    sbot_set_mic_onoff(0);
    smartbot_audio_play_local(AUDIO_RES_CHAT_LISTEN_OVER);
}

static sbot_mode_t sbot_mode_longprss_conv = {
    .type = SBOT_MODE_TYPE_LONG_PRESS,
    .on_btn_event = on_longpress_conv_btn_event,
    .on_selected = on_longpress_conv_selected,
    .on_conv_start = on_longpress_conv_start,
    .on_conv_stop = on_longpress_conv_stop,
};

static sbot_mode_t *sbot_modes[] = {
    &sbot_mode_vad_conv,
    &sbot_mode_longprss_conv,
};

static sbot_mode_t *_this_mode = NULL;
static const int max_modes = (sizeof(sbot_modes) / sizeof(sbot_modes[0]));

int sbot_mode_init(void) {
    _this_mode = sbot_modes[0];
    return 0;
}

void sbot_mode_switch(void) {
    _this_mode_index += 1;
    if (_this_mode_index >= max_modes) {
        _this_mode_index = 0;
    }

    _this_mode = sbot_modes[_this_mode_index];
}

sbot_mode_t *sbot_mode_get(void) {
    return _this_mode;
}

void sbot_mode_button_event(sbot_button_event_t event) {
    if (_this_mode->on_btn_event) {
        _this_mode->on_btn_event(_this_mode, event);
    }
}

void sbot_mode_load(void) {
    int ret = -1;

    if (ret || _this_mode_index >= max_modes) {
        _this_mode_index = 0;
    }
    _this_mode = sbot_modes[_this_mode_index];

    LOG_I("mode set %d", _this_mode_index);
}

void sbot_mode_register_callback(on_sbot_mode_event_t cb) {
    on_sbot_mode_event_cb = cb;
}
