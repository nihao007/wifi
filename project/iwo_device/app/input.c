
#include "osal/osal.h"

#include "application.h"
#include "board.h"
#include "button.h"
#include "input.h"
#include "network_manager.h"
#include "server_interface.h"
#include "smartbot.h"

#define LOG_TAG "[INPUT]"
#define LOG_LEVEL LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

#define COMB_KEY_REQ_BOUND_CODE_TIME_INTERVAL (OS_MSecsToTicks(500))

enum {
    INPUT_MSG_TYPE_100MS = 0,
    INPUT_MSG_TYPE_KEY,
};

enum {
    KEY_TYPE_POWER = 0,
    KEY_TYPE_CHAT,
    KEY_TYPE_VOLUME_UP,
    KEY_TYPE_VOLUME_DOWN,
    KEY_TYPE_MAX,
};

typedef struct {
    uint8_t type;

    union {
        struct {
            uint8_t key;
            uint8_t event;
            uint8_t times;
        };
    };

} inputMsg_t;

static OS_Timer_t s_input10msTimer;
static OS_Queue_t s_inputQueue;
static OS_Thread_t s_inputThread;

static button_t btnPower;
static button_t btnChat;
static button_t btnVolUp;
static button_t btnVolDown;

static uint32_t s_pwrKeyPressTime = 0;
static uint32_t s_chatKeyPressTime = 0;

static void _input10msTimerCb(void *arg) {
    (void)arg;
    static int cnt = 0;

    buttonScan();

    if (cnt < 10) {
        cnt++;
    } else {
        cnt = 0;
        inputMsg_t msg = {
            .type = INPUT_MSG_TYPE_100MS,
        };
        OS_QueueSend(&s_inputQueue, &msg, 0);
    }
}

static void combKeyChatAndPower(void) {
    network_manager_clear_config();
    applicationSetReboot("net config");
}

static void _keyProcess(uint8_t key, buttonEvent_e event, uint8_t times) {
    if (applicationGetSleep()) {
        applicationSetSleep(false, DEVICE_SLEEP_REASON_FOR_DIALOGUE_IDLE);
        if (applicationGetSleep()) {
            return;
        }
    }

    applicationUpdateEnterSleepTimer(APPLICATION_UPDATE_SLEEP_TIME_DEFAULT);

    switch (key) {
    case KEY_TYPE_POWER: {
        switch (event) {
        case BUTTON_EVENT_SHORT_PRESSED: {
            s_pwrKeyPressTime = OS_GetTicks();
            if (s_pwrKeyPressTime - s_chatKeyPressTime < COMB_KEY_REQ_BOUND_CODE_TIME_INTERVAL) {
                combKeyChatAndPower();
                break;
            }
            break;
        }
        case BUTTON_EVENT_LONG_PRESS_START: {
            applicationSetPowerOff("button press");
            break;
        }
        case BUTTON_EVENT_REPEAT_FINISH: {
            if (times == 2) {
            }
            break;
        }
        default: {
            break;
        }
        }
        break;
    }
    case KEY_TYPE_CHAT: {
        if (event == BUTTON_EVENT_SHORT_PRESSED) {
            s_chatKeyPressTime = OS_GetTicks();
            if (s_chatKeyPressTime - s_pwrKeyPressTime < COMB_KEY_REQ_BOUND_CODE_TIME_INTERVAL) {
                combKeyChatAndPower();
                break;
            }
        }

        if (!serverDialogueIsReady()) {
            break;
        }

        switch (event) {
        case BUTTON_EVENT_SHORT_PRESSED: {
            smartbot_chat_button_trigger(SBOT_BUTTON_EVENT_SHORT_PRESSED);
            break;
        }
        case BUTTON_EVENT_LONG_PRESS_START: {
            smartbot_chat_button_trigger(SBOT_BUTTON_EVENT_LONG_PRESSING);
            break;
        }
        case BUTTON_EVENT_LONG_PRESS_STOP: {
            smartbot_chat_button_trigger(SBOT_BUTTON_EVENT_LONG_PRESSED);
            break;
        }
        case BUTTON_EVENT_REPEAT_FINISH: {
            if (times == 2) {
                smartbot_chat_button_trigger(SBOT_BUTTON_EVENT_DOUBLE_CLICK);
            }
            break;
        }
        default: {
            break;
        }
        }
        break;
    }
    case KEY_TYPE_VOLUME_UP: {
        switch (event) {
        case BUTTON_EVENT_PRESSED: {
            int vol = smartbot_audio_get_volume();
            vol += 10;
            if (vol > 100) {
                vol = 100;
            }
            smartbot_audio_set_volume(vol);
            if (smartbot_audio_is_playing_local()) {
                smartbot_audio_play_local_clear(true);
            }
            smartbot_audio_play_local(AUDIO_RES_VOICE_UP);
            break;
        }
        default:
            break;
        }
        break;
    }
    case KEY_TYPE_VOLUME_DOWN: {
        switch (event) {
        case BUTTON_EVENT_PRESSED: {
            int vol = smartbot_audio_get_volume();
            vol -= 10;
            if (vol < 0) {
                vol = 0;
            }
            smartbot_audio_set_volume(vol);
            if (smartbot_audio_is_playing_local()) {
                smartbot_audio_play_local_clear(true);
            }
            smartbot_audio_play_local(AUDIO_RES_VOICE_DOWN);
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

static void _inputTaskEntry(void *arg) {
    (void)arg;
    inputMsg_t msg;

    OS_TimerStart(&s_input10msTimer);

    while (1) {
        if (OS_OK != OS_QueueReceive(&s_inputQueue, &msg, OS_WAIT_FOREVER)) {
            continue;
        }

        switch (msg.type) {
        case INPUT_MSG_TYPE_KEY: {
            _keyProcess(msg.key, (buttonEvent_e)msg.event, msg.times);
            break;
        }
        default:
            break;
        }
    }
}

static void _onButtonEvent(uint8_t id, buttonEvent_e event, uint8_t times) {
    LOG_W("button event: %d, %d, :%d", id, event, times);
    inputMsg_t msg = {
        .type = INPUT_MSG_TYPE_KEY,
        .key = id,
        .event = event,
        .times = times,
    };

    if (OS_OK == OS_QueueSend(&s_inputQueue, &msg, 0)) {
        return;
    } else {
        LOG_W("%s event:<%d-%d>", __func__, id, event);
        return;
    }
}

void inputInit(void) {
    buttonConfig_t buttonConfig;
    buttonConfig.pinIsActive = boardKeyIsPressPower;
    buttonConfig.shortPressTimeMs = 100;
    buttonConfig.longPressTimeMs = 2000;
    buttonInit(&btnPower, KEY_TYPE_POWER, &buttonConfig, _onButtonEvent);
    buttonConfig.pinIsActive = boardKeyIsPressChat;
    buttonConfig.shortPressTimeMs = 100;
    buttonConfig.longPressTimeMs = 800;
    buttonInit(&btnChat, KEY_TYPE_CHAT, &buttonConfig, _onButtonEvent);
    buttonConfig.pinIsActive = boardKeyIsPressVolUp;
    buttonConfig.shortPressTimeMs = 100;
    buttonConfig.longPressTimeMs = 800;
    buttonInit(&btnVolUp, KEY_TYPE_VOLUME_UP, &buttonConfig, _onButtonEvent);
    buttonConfig.pinIsActive = boardKeyIsPressVolDown;
    buttonConfig.shortPressTimeMs = 100;
    buttonConfig.longPressTimeMs = 800;
    buttonInit(&btnVolDown, KEY_TYPE_VOLUME_DOWN, &buttonConfig, _onButtonEvent);

    buttonStart(&btnPower);
    buttonStart(&btnChat);
    buttonStart(&btnVolUp);
    buttonStart(&btnVolDown);

    LN_ASSERT(OS_OK == OS_QueueCreate(&s_inputQueue, 20, sizeof(inputMsg_t)));
    LN_ASSERT(OS_OK == OS_TimerCreate(&s_input10msTimer, OS_TIMER_PERIODIC, _input10msTimerCb, NULL, OS_MSecsToTicks(10)));
    LN_ASSERT(OS_OK == OS_ThreadCreate(&s_inputThread, "input", _inputTaskEntry, NULL, OS_PRIORITY_LOW, 2 * 1024));
}