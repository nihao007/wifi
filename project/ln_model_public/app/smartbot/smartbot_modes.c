#include <ln_utils.h>
#include "system_parameter.h"
#include "smartbot_def.h"
#include "smartbot_modes.h"
#include "smartbot_protocol.h"

#define SBOT_MODE_KEY   ((const char *)"50_sbot_mode")

#define SBOT_MODE_EVT_CALL if (on_sbot_mode_event_cb) on_sbot_mode_event_cb
static on_sbot_mode_event_t on_sbot_mode_event_cb;

static uint8_t _this_mode_index = 0;

/* -------------------------- vad conversation mode ------------------------- */
#if defined(CONFIG_SBOT_MODE_VAD_CONV_ENABLE) && CONFIG_SBOT_MODE_VAD_CONV_ENABLE

static void on_vad_conv_ui_event(sbot_mode_t *mode_inst, sbot_event_t event)
{
    LN_UNUSED(mode_inst);

    switch (event)
    {
        case SBOT_EVENT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_SWITCH_MODE);
            break;
        }

        default:
            break;
    }
}

static void on_vad_conv_selected(sbot_mode_t *mode_inst)
{
    (void)(mode_inst);
    sbot_set_kws_tmo(30);
    sbot_set_vad_onoff_or_threshold(5);
    sbot_set_awk_onoff(1);
    sbot_set_deactivate();
    sbot_set_mic_onoff(1);
}

static sbot_mode_t sbot_mode_vad_conv =
{
    .res            = AUDIO_RES_MODE_VAD,
    .on_ui_event    = on_vad_conv_ui_event,
    .on_selected    = on_vad_conv_selected,
};
#endif

/* ----------------------- longpress conversation mode ---------------------- */

static void on_longpress_conv_ui_event(sbot_mode_t *mode_inst, sbot_event_t event)
{
    switch (event)
    {
        case SBOT_EVENT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_SWITCH_MODE);
            break;
        }

        case SBOT_EVENT_BTN_LONGPRESS:
        {
            mode_inst->longpress_conv_pressed = true;
            SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_WAKEUP);
            break;
        }

        case SBOT_EVENT_BTN_RELEASE:
        {
            if (mode_inst->longpress_conv_pressed)
            {
                mode_inst->longpress_conv_pressed = false;
                SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_SHUTDOWN);
            }
            break;
        }

        default:
            break;
    }
}

static void on_longpress_conv_selected(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_mic_pickup_period(60);
    sbot_set_mic_onoff(0);
    sbot_set_awk_onoff(0);
    sbot_set_vad_onoff_or_threshold(0);
}

static void on_longpress_conv_start(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_mic_onoff(1);
}

static void on_longpress_conv_stop(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_mic_onoff(0);
}

static sbot_mode_t sbot_mode_longprss_conv =
{
    .res            = AUDIO_RES_MODE_LONGPRESS,
    .on_ui_event    = on_longpress_conv_ui_event,
    .on_selected    = on_longpress_conv_selected,
    .on_conv_start  = on_longpress_conv_start,
    .on_conv_stop   = on_longpress_conv_stop,
};

/* ------------------------- click conversation mode ------------------------ */

static void on_click_conv_ui_event(sbot_mode_t *mode_inst, sbot_event_t event)
{
    LN_UNUSED(mode_inst);

    switch (event)
    {
        case SBOT_EVENT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_SWITCH_MODE);
            break;
        }

        case SBOT_EVENT_BTN_SINGLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_EXTERNAL_WAKEUP);
            break;
        }

        default:
            break;
    }
}

static void on_click_conv_selected(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_kws_tmo(30);
    sbot_set_vad_onoff_or_threshold(5);
    sbot_set_mic_onoff(0);
    sbot_set_awk_onoff(0);
}

static void on_click_conv_start(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_mic_onoff(1);
}

static void on_click_mic_stop(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_mic_onoff(0);
}

static sbot_mode_t sbot_mode_click_conv =
{
    .res            = AUDIO_RES_MODE_CLICK,
    .on_ui_event    = on_click_conv_ui_event,
    .on_selected    = on_click_conv_selected,
    .on_conv_start  = on_click_conv_start,
    .on_mic_stop    = on_click_mic_stop,
};

/* -------------------------- kws conversation mode ------------------------- */

static void on_kws_conv_ui_event(sbot_mode_t *mode_inst, sbot_event_t event)
{
    LN_UNUSED(mode_inst);

    switch (event)
    {
        case SBOT_EVENT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_SWITCH_MODE);
            break;
        }

        default:
            break;
    }
}

static void on_kws_conv_selected(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_kws_tmo(5);
    sbot_set_vad_onoff_or_threshold(5);
    sbot_set_awk_onoff(1);
    sbot_set_deactivate();
    sbot_set_mic_onoff(1);
}

static void on_kws_mic_stop(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_deactivate();
}

static sbot_mode_t sbot_mode_kws_conv =
{
    .res            = AUDIO_RES_MODE_AWK,
    .on_ui_event    = on_kws_conv_ui_event,
    .on_selected    = on_kws_conv_selected,
    .on_mic_stop    = on_kws_mic_stop,
};

/* -------------------------- qa conversation mode ------------------------- */

static void on_qa_conv_ui_event(sbot_mode_t *mode_inst, sbot_event_t event)
{
    LN_UNUSED(mode_inst);

    switch (event)
    {
        case SBOT_EVENT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_EVENT_SWITCH_MODE);
            break;
        }

        default:
            break;
    }
}

static void on_qa_conv_selected(sbot_mode_t *mode_inst)
{
    (void)(mode_inst);
    sbot_set_kws_tmo(30);
    sbot_set_vad_onoff_or_threshold(5);
    sbot_set_awk_onoff(1);
    sbot_set_deactivate();
    sbot_set_mic_onoff(1);
}

static void on_qa_conv_mic_stop(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    sbot_set_deactivate();
    mode_inst->qa_conv_deactivated = true;
}

static void on_qa_conv_spk_start(sbot_mode_t *mode_inst)
{
    (void)(mode_inst);
    sbot_set_mic_onoff(0);
}

static void on_qa_conv_spk_stop(sbot_mode_t *mode_inst)
{
    (void)(mode_inst);
    sbot_set_mic_onoff(1);
    if (mode_inst->qa_conv_deactivated)
    {
        mode_inst->qa_conv_deactivated = false;
        sbot_set_wakeup_notify();
    }
}

static void on_qa_conv_spk_abort(sbot_mode_t *mode_inst)
{
    (void)(mode_inst);
    sbot_set_mic_onoff(1);
}

static sbot_mode_t sbot_mode_qa_conv =
{
    .res            = AUDIO_RES_MODE_QA,
    .on_ui_event    = on_qa_conv_ui_event,
    .on_selected    = on_qa_conv_selected,
    .on_mic_stop    = on_qa_conv_mic_stop,
    .on_spk_start   = on_qa_conv_spk_start,
    .on_spk_stop    = on_qa_conv_spk_stop,
    .on_spk_abort   = on_qa_conv_spk_abort,
};

static sbot_mode_t *sbot_modes[] = 
{
#if defined(CONFIG_SBOT_MODE_VAD_CONV_ENABLE) && CONFIG_SBOT_MODE_VAD_CONV_ENABLE
    &sbot_mode_vad_conv,
#endif
    &sbot_mode_qa_conv,
    &sbot_mode_kws_conv,
    &sbot_mode_click_conv,
    &sbot_mode_longprss_conv,
};

static sbot_mode_t *_this_mode = NULL;
static const int max_modes = (sizeof(sbot_modes) / sizeof(sbot_modes[0]));

int sbot_mode_init(void)
{
    _this_mode = sbot_modes[0];
    return 0;
}

void sbot_mode_switch(void)
{
    _this_mode_index += 1;
    if (_this_mode_index >= max_modes)
    {
        _this_mode_index = 0;
    }

    _this_mode = sbot_modes[_this_mode_index];
    sysparam_store(SBOT_MODE_KEY, (const void *)&_this_mode_index, sizeof(_this_mode_index));
}

sbot_mode_t *sbot_mode_get(void)
{
    return _this_mode;
}

void sbot_mode_on_event(sbot_event_t event)
{
    if (_this_mode->on_ui_event) _this_mode->on_ui_event(_this_mode, event);
}

void sbot_mode_load(void)
{
    int ret = -1;

    if (sysparam_has_stored(SBOT_MODE_KEY))
    {
        ret = sysparam_load(SBOT_MODE_KEY, (void *)&_this_mode_index, sizeof(_this_mode_index));
        LOG(LOG_LVL_INFO, "[SBOT] Smartbot mode has key, read %d\r\n", ret);
    }

    if (ret || _this_mode_index >= max_modes)
    {
        _this_mode_index = 0;
    }
    _this_mode = sbot_modes[_this_mode_index];;

    LOG(LOG_LVL_INFO, "[SBOT] Smartbot mode set %d\r\n", _this_mode_index);
}

void sbot_mode_register_callback(on_sbot_mode_event_t cb)
{
    on_sbot_mode_event_cb = cb;
}
