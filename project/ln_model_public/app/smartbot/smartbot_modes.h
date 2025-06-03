#ifndef __SMARTBOT_MODES_H
#define __SMARTBOT_MODES_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "smartbot.h"

#define MODE_CALL(mode, func) if (mode && (mode->func)) mode->func(mode)

typedef struct smartbot_mode sbot_mode_t;

typedef enum smartbot_mode_event
{
    /* ui event */
    SBOT_MEVT_BTN_SINGLE_CLICK,
    SBOT_MEVT_BTN_DOUBLE_CLICK,
    SBOT_MEVT_BTN_LONGPRESS,
    SBOT_MEVT_BTN_RELEASE,
    /* app event */
    SBOT_MEVT_CONV_MODE_SWITCH,
    SBOT_MEVT_CONV_START,
    SBOT_MEVT_CONV_STOP,
    /* private */
    SBOT_MEVT_MAX,
}
sbot_mode_event_t;

typedef void (*on_sbot_mode_event_t)(sbot_mode_event_t);

struct smartbot_mode
{
    /* config */
    uint16_t vad;
    bool     mic;
    bool     awk;
    sbot_audio_res_t res;

    /* function */
    void (*on_ui_event)(sbot_mode_event_t);
    void (*on_selected)(sbot_mode_t *);
    void (*on_conv_start)(sbot_mode_t *);
    void (*on_conv_stop)(sbot_mode_t *);
    void (*on_mic_stop)(sbot_mode_t *);
};

extern sbot_mode_t *sbot_modes[];

void sbot_mode_switch(void);

sbot_mode_t *sbot_mode_get(void);

void sbot_mode_load(void);

void sbot_mode_register_callback(on_sbot_mode_event_t cb);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_MODES_H */