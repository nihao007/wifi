#include "smartbot_modes.h"
#include "system_parameter.h"
#include "ui_button.h"
#include "debug/log.h"

#define SBOT_MODE_KEY   ((const char *)"50_sbot_mode")

#define SBOT_MODE_EVT_CALL if (on_sbot_mode_event_cb) on_sbot_mode_event_cb
static on_sbot_mode_event_t on_sbot_mode_event_cb;

static uint8_t _this_mode_index = 0;

static void on_mode_conv_selected(sbot_mode_t *mode_inst)
{
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_MIC, mode_inst->mic);
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_WAKEUP, mode_inst->awk);
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_VAD, mode_inst->vad);

    ui_button_awk_register_callback(mode_inst->on_ui_event);
    sysparam_store(SBOT_MODE_KEY, (const void *)&_this_mode_index, sizeof(_this_mode_index));
}

/* -------------------------- vad conversation mode ------------------------- */

static void on_vad_conv_ui_event(sbot_mode_event_t event)
{
    switch (event)
    {
        case SBOT_MEVT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_MEVT_CONV_MODE_SWITCH);
            break;
        }

        default:
            break;
    }
}

static sbot_mode_t sbot_mode_vad_conv =
{
    .vad = 40,
    .awk = 1,
    .mic = 0,
    .on_ui_event = on_vad_conv_ui_event,
    .res = SBOT_AUDIO_RES_MODE_VAD_CONV,
    .on_selected = on_mode_conv_selected,
};

/* ----------------------- longpress conversation mode ---------------------- */

static void on_longpress_conv_ui_event(sbot_mode_event_t event)
{
    switch (event)
    {
        case SBOT_MEVT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_MEVT_CONV_MODE_SWITCH);
            break;
        }

        case SBOT_MEVT_BTN_LONGPRESS:
        {
            SBOT_MODE_EVT_CALL(SBOT_MEVT_CONV_START);
            break;
        }

        case SBOT_MEVT_BTN_RELEASE:
        {
            SBOT_MODE_EVT_CALL(SBOT_MEVT_CONV_STOP);
            break;
        }

        default:
            break;
    }
}

static void on_longpress_conv_start(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_MIC, 1);
}

static void on_longpress_conv_stop(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_MIC, 0);
}

static sbot_mode_t sbot_mode_longprss_conv =
{
    .vad = 0,
    .awk = 0,
    .mic = 0,
    .on_ui_event = on_longpress_conv_ui_event,
    .res = SBOT_AUDIO_RES_MODE_LONGPRSS_CONV,
    .on_selected = on_mode_conv_selected,
    .on_conv_start = on_longpress_conv_start,
    .on_conv_stop = on_longpress_conv_stop,
};

/* ------------------------- click conversation mode ------------------------ */

static void on_click_conv_ui_event(sbot_mode_event_t event)
{
    switch (event)
    {
        case SBOT_MEVT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_MEVT_CONV_MODE_SWITCH);
            break;
        }

        case SBOT_MEVT_BTN_SINGLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_MEVT_CONV_START);
            break;
        }

        default:
            break;
    }
}

static void on_click_conv_start(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_MIC, 1);
}

static void on_click_mic_stop(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_MIC, 0);
}

static sbot_mode_t sbot_mode_click_conv =
{
    .vad = 1,
    .awk = 0,
    .mic = 0,
    .on_ui_event = on_click_conv_ui_event,
    .res = SBOT_AUDIO_RES_MODE_CLICK_CONV,
    .on_selected = on_mode_conv_selected,
    .on_conv_start = on_click_conv_start,
    .on_mic_stop = on_click_mic_stop,
};

/* -------------------------- kws conversation mode ------------------------- */

static void on_kws_conv_ui_event(sbot_mode_event_t event)
{
    switch (event)
    {
        case SBOT_MEVT_BTN_DOUBLE_CLICK:
        {
            SBOT_MODE_EVT_CALL(SBOT_MEVT_CONV_MODE_SWITCH);
            break;
        }

        default:
            break;
    }
}

static void on_awk_mic_stop(sbot_mode_t *mode_inst)
{
    (void)mode_inst;
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_MIC, 0);
    smartbot_set_offline_config(SBOT_OFFLINE_SUBCMD_RESET_TMO, 1);
}

static sbot_mode_t sbot_mode_awk_conv =
{
    .vad = 1,
    .awk = 1,
    .mic = 0,
    .on_ui_event = on_kws_conv_ui_event,
    .res = SBOT_AUDIO_RES_MODE_AWK_CONV,
    .on_selected = on_mode_conv_selected,
    .on_mic_stop = on_awk_mic_stop,
};

sbot_mode_t *sbot_modes[] = 
{
    &sbot_mode_vad_conv,
    &sbot_mode_longprss_conv,
    &sbot_mode_click_conv,
    &sbot_mode_awk_conv,
};

static sbot_mode_t *_this_mode = &sbot_mode_vad_conv;
static const int max_modes = (sizeof(sbot_modes) / sizeof(sbot_modes[0]));

void sbot_mode_switch(void)
{
    _this_mode_index += 1;
    if (_this_mode_index >= max_modes)
    {
        _this_mode_index = 0;
    }

    _this_mode = sbot_modes[_this_mode_index];
}

sbot_mode_t *sbot_mode_get(void)
{
    return _this_mode;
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
