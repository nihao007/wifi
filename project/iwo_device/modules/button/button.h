#ifndef __BUTTON_H
#define __BUTTON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BUTTON_EVENT_RELEASED = 0,
    BUTTON_EVENT_PRESSED,
    BUTTON_EVENT_SHORT_PRESSED,
    BUTTON_EVENT_LONG_PRESS_START,
    BUTTON_EVENT_LONG_PRESS_STOP,
    BUTTON_EVENT_REPEAT,
    BUTTON_EVENT_REPEAT_FINISH,
} buttonEvent_e;

typedef void (*buttonCallback_t)(uint8_t id, buttonEvent_e event, uint8_t times);

typedef struct {
    bool (*pinIsActive)(void);
    uint32_t shortPressTimeMs;
    uint32_t longPressTimeMs;
} buttonConfig_t;

typedef struct button {
    struct button *next;
    buttonCallback_t callback;
    bool (*pinIsActive)(void);
    uint32_t shortPressTime;
    uint32_t longPressTime;
    uint32_t pressTime;
    uint32_t releaseTime;
    uint8_t active    : 1;
    uint8_t debounce  : 3;
    uint8_t initActive : 1;
    uint8_t state     : 3;
    uint8_t id;
    uint8_t repeat;
} button_t;

extern void buttonInit(button_t *button, uint8_t id, const buttonConfig_t *config, buttonCallback_t callback);
extern void buttonStart(button_t *button);
extern void buttonStop(button_t *button);
extern void buttonScan(void);

#ifdef __cplusplus
}
#endif

#endif
