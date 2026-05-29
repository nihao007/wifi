
#include <string.h>

#include "osal/osal.h"

#include "button.h"

#define BUTTON_DEBOUNCE_TICKS 3U /**< 去抖采样次数 */

typedef enum {
    BTN_STATE_IDLE = 0,
    BTN_STATE_PRESSED_DOWN, /**< 已按下，等待释放或长按 */
    BTN_STATE_RELEASE_WAIT, /**< 已释放，等待超时判断单击或连击 */
    BTN_STATE_REPEAT_PRESS, /**< 连击过程中，再次按下 */
    BTN_STATE_LONG_PRESS_HOLD, /**< 长按保持中 */
} btnState_t;

static button_t *s_buttonHead = NULL;

void buttonInit(button_t *btn, uint8_t id, const buttonConfig_t *config, buttonCallback_t callback) {
    if ((btn == NULL) || (config == NULL) || (config->pinIsActive == NULL)) {
        return;
    }

    uint32_t shortPressTimeMs = config->shortPressTimeMs <= 100 ? 100 : config->shortPressTimeMs;
    uint32_t longPressTimeMs = config->longPressTimeMs <= 500 ? 500 : config->longPressTimeMs;
    if (longPressTimeMs < shortPressTimeMs) {
        longPressTimeMs = (shortPressTimeMs << 1);
    }

    memset(btn, 0, sizeof(button_t));
    btn->id = id;
    btn->pinIsActive = config->pinIsActive;
    btn->shortPressTime = OS_MSecsToTicks(shortPressTimeMs);
    btn->longPressTime = OS_MSecsToTicks(longPressTimeMs);
    btn->callback = callback;
    if (btn->pinIsActive) {
        btn->initActive = btn->pinIsActive();
        btn->active = btn->initActive;
    }
}

static void buttonProcess(button_t *btn) {
    if ((btn == NULL) || (btn->pinIsActive == NULL) || (btn->callback == NULL)) {
        return;
    }

    {
        bool currentLevel = btn->pinIsActive();
        if (currentLevel != btn->active) {
            if (btn->debounce < BUTTON_DEBOUNCE_TICKS) {
                btn->debounce++;
            } else {
                btn->active = currentLevel;
                btn->debounce = 0;
            }
        } else {
            btn->debounce = 0;
        }
    }

    uint32_t curTime = OS_GetTicks();
    switch (btn->state) {
    case BTN_STATE_IDLE:
        if (btn->initActive) {
            if (btn->active == 0) {
                btn->initActive = false;
            }
            break;
        }

        if (btn->active) { // Start press down
            btn->state = BTN_STATE_PRESSED_DOWN;
            btn->pressTime = curTime;
            btn->repeat = 1;

            // Event: PRESSED
            if (btn->callback) {
                btn->callback(btn->id, BUTTON_EVENT_PRESSED, btn->repeat);
            }
        }
        break;

    case BTN_STATE_PRESSED_DOWN:
        if (!btn->active) { // Released press up
            btn->state = BTN_STATE_RELEASE_WAIT;
            btn->releaseTime = curTime;

            if (btn->callback) {
                btn->callback(btn->id, BUTTON_EVENT_RELEASED, btn->repeat);
            }
        } else {
            // Still pressed, check for long press
            uint32_t duration = curTime - btn->pressTime;
            if (duration >= btn->longPressTime) {
                btn->state = BTN_STATE_LONG_PRESS_HOLD;

                // Event: LONG_PRESS_START
                if (btn->callback) {
                    btn->callback(btn->id, BUTTON_EVENT_LONG_PRESS_START, btn->repeat);
                }
            }
        }
        break;

    case BTN_STATE_RELEASE_WAIT:
        if (btn->active) { // Press down again within timeout
            uint32_t idleTime = curTime - btn->releaseTime;

            // 如果在短按时间内再次按下，视为连击
            btn->state = BTN_STATE_REPEAT_PRESS;
            btn->pressTime = curTime;

            if (btn->repeat < 0xFF) {
                btn->repeat++;
            }

            // 同时也发送 PRESSED 事件，表示物理按下
            if (btn->callback) {
                btn->callback(btn->id, BUTTON_EVENT_PRESSED, btn->repeat);
            }

            // 注意：这里立即通知应用层发生了连击，而不是等待结束
            if (btn->callback) {
                btn->callback(btn->id, BUTTON_EVENT_REPEAT, btn->repeat);
            }

        } else {
            // Still released, check timeout
            uint32_t duration = curTime - btn->releaseTime;

            // 如果超过短按时间阈值，说明连击窗口结束
            if (duration >= OS_MSecsToTicks(300)) {
                if (btn->repeat == 1) {
                    // Single Click
                    if (btn->callback) {
                        btn->callback(btn->id, BUTTON_EVENT_SHORT_PRESSED, btn->repeat);
                    }
                } else {
                    // 这里我们发送 BUTTON_EVENT_REPEAT_FINISH 来表示最后一次点击确认
                    if (btn->callback) {
                        btn->callback(btn->id, BUTTON_EVENT_REPEAT_FINISH, btn->repeat);
                    }
                }

                // Reset
                btn->state = BTN_STATE_IDLE;
                btn->repeat = 0;
            }
        }
        break;

    case BTN_STATE_REPEAT_PRESS: // State 3
        if (!btn->active) { // Released press up
            btn->state = BTN_STATE_RELEASE_WAIT;
            btn->releaseTime = curTime;

            // Event: RELEASED
            if (btn->callback) {
                btn->callback(btn->id, BUTTON_EVENT_RELEASED, btn->repeat);
            }
        } else {
            // Still pressed during repeat
            uint32_t duration = curTime - btn->pressTime;

            // 如果连击过程中按住不放，超过短按时间但小于长按时间，可以转回普通按下状态或保持
            if (duration >= btn->shortPressTime) {
                // 如果此时还没到长按，转回 PRESSED_DOWN 状态继续检测长按
                // 或者直接视为一次普通的长按开始？
                btn->state = BTN_STATE_PRESSED_DOWN;
                // 注意：这里不重置 repeat，保持连击计数上下文?
                // 通常连击后接长按比较少见，这里简化处理：转回按下状态，如果后续触发长按，repeat保持当前值
            }
        }
        break;

    case BTN_STATE_LONG_PRESS_HOLD:
        if (!btn->active) { // Released
            btn->state = BTN_STATE_IDLE;
            btn->repeat = 0;

            if (btn->callback) {
                btn->callback(btn->id, BUTTON_EVENT_LONG_PRESS_STOP, 0);
            }
        } else {
            // Continue hold, can trigger repeat long press events if needed
            // multi_button 在此状态下不做额外操作，除非需要连续长按触发
        }
        break;

    default:
        btn->state = BTN_STATE_IDLE;
        break;
    }
}

void buttonScan(void) {
    button_t *current = s_buttonHead;

    while (current != NULL) {
        buttonProcess(current);
        current = current->next;
    }
}

void buttonStart(button_t *btn) {
    button_t *tmp;

    if (btn == NULL) {
        return;
    }

    tmp = s_buttonHead;
    while (tmp != NULL) {
        if (tmp == btn) {
            return;
        }
        tmp = tmp->next;
    }

    btn->next = s_buttonHead;
    s_buttonHead = btn;
}

void buttonStop(button_t *btn) {
    button_t **curr = &s_buttonHead;

    if (btn == NULL) {
        return;
    }

    while (*curr != NULL) {
        button_t *entry = *curr;

        if (entry == btn) {
            *curr = entry->next;
            entry->next = NULL;
            return;
        }

        curr = &entry->next;
    }
}
