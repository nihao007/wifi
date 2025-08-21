#ifndef __SMARTBOT_MODES_H
#define __SMARTBOT_MODES_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "smartbot.h"
#include "smartbot_def.h"

#define MODE_CALL(mode, func) if (mode && (mode->func)) mode->func(mode)

typedef struct smartbot_mode sbot_mode_t;

typedef void (*on_sbot_mode_event_t)(sbot_event_t);

struct smartbot_mode
{
    /* config */
    bool qa_conv_deactivated;
    bool longpress_conv_pressed;
    sbot_audio_res_id_t res;

    /* function */
    void (*on_ui_event)(sbot_mode_t *, sbot_event_t);
    void (*on_selected)(sbot_mode_t *);
    void (*on_conv_start)(sbot_mode_t *);
    void (*on_conv_stop)(sbot_mode_t *);
    void (*on_mic_start)(sbot_mode_t *);
    void (*on_mic_stop)(sbot_mode_t *);
    void (*on_spk_start)(sbot_mode_t *);
    void (*on_spk_stop)(sbot_mode_t *);
    void (*on_spk_abort)(sbot_mode_t *);
};

int sbot_mode_init(void);

void sbot_mode_switch(void);

sbot_mode_t *sbot_mode_get(void);

void sbot_mode_on_event(sbot_event_t event);

void sbot_mode_load(void);

void sbot_mode_register_callback(on_sbot_mode_event_t cb);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_MODES_H */