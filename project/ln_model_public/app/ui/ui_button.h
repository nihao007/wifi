#ifndef __UI_BUTTON_H
#define __UI_BUTTON_H

#ifdef __cplusplus
extern "C" {
#endif

#include "smartbot_modes.h"

typedef void (*on_btn_event_t)(sbot_mode_event_t);

int ui_button_init(void);

int ui_button_awk_register_callback(on_btn_event_t on_event);

#ifdef __cplusplus
}
#endif

#endif /* __UI_BUTTON_H */