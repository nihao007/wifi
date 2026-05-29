#ifndef __SMARTBOT_MODES_H
#define __SMARTBOT_MODES_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "smartbot.h"
#include "smartbot_def.h"

#define MODE_CALL(mode, func)       \
    do {                            \
        if (mode && (mode->func)) { \
            mode->func(mode);       \
        }                           \
    } while (0)

// 可变参数宏版本
#define MODE_CALL_VAR(mode, func, ...)       \
    do {                                     \
        if (mode && (mode->func)) {          \
            mode->func(mode, ##__VA_ARGS__); \
        }                                    \
    } while (0)

typedef struct smartbot_mode sbot_mode_t;

typedef int (*on_sbot_mode_event_t)(sbot_event_t, uint8_t *data, uint16_t size);

struct smartbot_mode {
    sbot_mode_type_t type;
    /* function */
    void (*on_btn_event)(sbot_mode_t *, sbot_button_event_t);
    void (*on_selected)(sbot_mode_t *);
    void (*on_conv_start)(sbot_mode_t *);
    void (*on_conv_stop)(sbot_mode_t *);
    void (*on_mic_start)(sbot_mode_t *);
    void (*on_mic_stop)(sbot_mode_t *);
    void (*on_spk_start)(sbot_mode_t *);
    void (*on_spk_stop)(sbot_mode_t *);
    void (*on_spk_abort)(sbot_mode_t *);
    void (*on_deactived)(sbot_mode_t *);
};

int sbot_mode_init(void);

void sbot_mode_switch(void);

sbot_mode_t *sbot_mode_get(void);

void sbot_mode_button_event(sbot_button_event_t event);

void sbot_mode_load(void);

void sbot_mode_register_callback(on_sbot_mode_event_t cb);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_MODES_H */