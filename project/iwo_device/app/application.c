#include <stdlib.h>
#include <string.h>

#include "hal/hal_adc.h"
#include "hal/hal_flash.h"
#include "hal/hal_gpio.h"
#include "ln882h.h"
#include "ln_nvds.h"
#include "ln_utils.h"
#include "utils/power_mgmt/ln_pm.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "wifi.h"

#include "application.h"
#include "asset.h"
#include "board.h"
#include "common.h"
#include "configuration.h"
#include "display.h"
#include "exflash_programmer.h"
#include "input.h"
#include "network_manager.h"
#include "network_monitor.h"
#include "ota.h"
#include "serial_async.h"
#include "server_interface.h"
#include "smartbot.h"

#include "task.h"

#define LOG_TAG "[APP]"
#define LOG_LEVEL LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

#define PM_DEFAULT_SLEEP_MODE (ACTIVE)

#define WIFI_TEMP_CALIBRATE (1)

#define BOUND_CODE_PLAY_INTERVAL_MS (15000)
#define BOUND_CODE_PLAY_FIRST_PLAY_DELAY_MS (100)

#define CHAT_MODE_MANUAL_STRING "manual"
#define CHAT_MODE_REALTIME_STRING "realtime"

typedef enum {
    APP_MSG_TYPE_CALL_POWER_OFF = 0,
    APP_MSG_TYPE_CALL_REBOOT,
    APP_MSG_TYPE_CALL_SET_SLEEP,
    APP_MSG_TYPE_CALL_SET_CONFIG,
    APP_MSG_TYPE_CALL_UPGRADE,
    APP_MSG_TYPE_CALL_PROLOGUE, // 触发开场白

    APP_MSG_TYPE_SERVER_DISCONNECTED_BY_AUTO, // 服务器断开连接(自动)
    APP_MSG_TYPE_SERVER_DISCONNECTED_BY_MANUAL, // 服务断开连接(人为)

    APP_MSG_TYPE_SERVER_CONNECTED, // 服务器连接成功

    APP_MSG_TYPE_BOUND_CODE_GET,
    APP_MSG_TYPE_BOUND_CODE_PLAY,
    APP_MSG_TYPE_1S_TICK, // 1s定时器
} appMsgType_e;

typedef struct {
    appMsgType_e type;
    void *data; // data不为NULL时，须为alloc数据，在消息队列接收后会被释放
} appMsg_t;

static OS_Thread_t s_appThread;
static OS_Queue_t s_appMsgQueue;
static OS_Timer_t s_app1sTimer;
static OS_Timer_t s_sleepTimer;
static OS_Timer_t s_setConfigTimer;
static OS_Timer_t s_prologueTimer;
static OS_Timer_t s_boundCodePlayTimer;

static bool s_flgUpgrading = false;
static uint32_t s_sleepState;
static char *s_boundCode = NULL;

static bool s_flgTipsModePress = false;
static bool s_flgTipsModeContinue = false;
static int s_reportVolumeOverride = -1;

struct config CFG = {
    .sbot = {
        .format_spk = SBOT_AUDIO_FMT_OPUS,
    },
};

static int _appMsgQueuePush(appMsgType_e type, void *data) {
    appMsg_t message = {
        .type = type,
        .data = data,
    };

    if (OS_OK == OS_QueueSend(&s_appMsgQueue, &message, 0)) {
        return 0;
    } else {
        LOG_W("%s push event:%x failed", __func__, type);
        return -1;
    }
}

////////////////////////////////////////////////////////  system application   //////////////////////////////////////////////////////////////////////////
static void _onServerDisconnectManual(void) { _appMsgQueuePush(APP_MSG_TYPE_SERVER_DISCONNECTED_BY_MANUAL, NULL); }
static void _onServerDisconnectAuto(void) { _appMsgQueuePush(APP_MSG_TYPE_SERVER_DISCONNECTED_BY_AUTO, NULL); }
static void _app1sTimerCb(void *arg) {
    (void)arg;
    _appMsgQueuePush(APP_MSG_TYPE_1S_TICK, NULL);
}

static void _sleepTimerCb(void *arg) {
    (void)arg;
    applicationSetSleep(true, DEVICE_SLEEP_REASON_FOR_DIALOGUE_IDLE);
}
void applicationUpdateEnterSleepTimer(uint32_t second) {
    OS_TimerChangePeriod(&s_sleepTimer, pdMS_TO_TICKS(second * 1000));
}

static void _setConfigTimerCb(void *arg) {
    (void)arg;
    _appMsgQueuePush(APP_MSG_TYPE_CALL_SET_CONFIG, NULL);
}

static void _playPrologueTimerCb(void *arg) {
    (void)arg;
    _appMsgQueuePush(APP_MSG_TYPE_CALL_PROLOGUE, NULL);
}
static void _onLocalPlayFinishToTryPlayPrologue(void) {
    if (OS_TimerIsValid(&s_prologueTimer) == 0) {
        OS_TimerCreate(&s_prologueTimer, OS_TIMER_ONCE, _playPrologueTimerCb, NULL, OS_MSecsToTicks(1000));
    }
    OS_TimerStart(&s_prologueTimer);
}

static void _applicationDialogueEnable(bool enable);

////////////////////////////////////////////////////////  network application   //////////////////////////////////////////////////////////////////////////
static void _onNetmonitorAnomaly(void) {
    LOG_I("netmonitor anomaly");
    // smartbot_audio_play_local(AUDIO_RES_NETANOMALY);
    // 模式进入idle状态，确保882+8006模组进入timeout状态
    //  -- 因为有一种情况是，网络恢复时，882+8806都还处于active状态，音频直接上传云端，上传云端会先发 hello，而收到 hello rsp 需要时间
    //  -- 这段时间内，会因为 NET_EVENT_SEND_NG 导致网络状态变为 NET_UNSTABLE，很容易触发10次的上限，进而触发网络异常提示音
    //  -- 但后面没多久 hello rsp 就下来，导致网络状态又变为 NET_CONNECTED，重新触发网络恢复提示音

    // TODO 网络异常时需要处理，如断开服务器连接释放资源
}

static void _onNetmonitorConnect(void) {
    LOG_I("netmonitor connected");
    // smartbot_audio_play_local(AUDIO_RES_CONNECTED);
}

static void _onNetmonitorUnstable(void) {
    LOG_I("netmonitor unstable");
    smartbot_audio_play_local(AUDIO_RES_NETWORK_SIGNAL_WEAK);
}

static void _onNetconfigStart(void) {
    LOG_I("netconfig start");
    smartbot_audio_play_local(AUDIO_RES_NETWORK_CONFIG_MODE);
    smartbot_audio_play_local(AUDIO_RES_SERVER_UNBOUND);
}

static void _onNetconfigStop(void) {
    LOG_I("netconfig stop");
}

static void _onNetworkConnected(void) {
    LOG_I("network connected");
    if (network_manager_netconfig_is_running()) {
        network_manager_save_config();
        network_manager_netconfig_stop();
    }
}

// 上电后首次连接失败会走这里，需要触发网络异常提示音
static void _onNetworkConnectFailed(void) {
    LOG_I("network connect failed");
    smartbot_audio_play_local(AUDIO_RES_NETWORK_CONNECT_FAIL);
}

static void _onNetworkDisconnected(void) {
    LOG_I("network disconnect");
}

////////////////////////////////////////////////////////  server other txt application  //////////////////////////////////////////////////////////////////////////
static const char *_getChatModeString(void) {
    return smartbot_get_mode_type() == SBOT_MODE_TYPE_LONG_PRESS ? CHAT_MODE_MANUAL_STRING : CHAT_MODE_REALTIME_STRING;
}

static bool _jsonReadInt(const cJSON *item, int *value) {
    if (value == NULL) {
        return false;
    }

    if (cJSON_IsNumber(item)) {
        *value = item->valueint;
        return true;
    }

    if (cJSON_IsString(item)) {
        *value = atoi(item->valuestring);
        return true;
    }

    return false;
}

static bool _chatModeStringToType(const char *mode, sbot_mode_type_t *type) {
    if (mode == NULL || type == NULL) {
        return false;
    }

    if (strcmp(mode, CHAT_MODE_MANUAL_STRING) == 0 ||
        strcmp(mode, "press") == 0 ||
        strcmp(mode, "long_press") == 0) {
        *type = SBOT_MODE_TYPE_LONG_PRESS;
        return true;
    }

    if (strcmp(mode, CHAT_MODE_REALTIME_STRING) == 0 ||
        strcmp(mode, "continue") == 0 ||
        strcmp(mode, "vad") == 0) {
        *type = SBOT_MODE_TYPE_VAD;
        return true;
    }

    return false;
}

static cJSON *_iotAddStatesRoot(cJSON *root) {
    cJSON_AddStringToObject(root, "type", "iot");

    cJSON *states = cJSON_CreateArray();
    if (states) {
        cJSON_AddItemToObject(root, "states", states);
    }
    return states;
}

static cJSON *_iotAddState(cJSON *states, const char *name) {
    if (states == NULL || name == NULL) {
        return NULL;
    }

    cJSON *item = cJSON_CreateObject();
    cJSON *state = cJSON_CreateObject();
    if (item == NULL || state == NULL) {
        if (item) {
            cJSON_Delete(item);
        }
        if (state) {
            cJSON_Delete(state);
        }
        return NULL;
    }

    cJSON_AddStringToObject(item, "name", name);
    cJSON_AddItemToObject(item, "state", state);
    cJSON_AddItemToArray(states, item);
    return state;
}

static void _iotAddSpeakerState(cJSON *states, int volume) {
    cJSON *state = _iotAddState(states, "Speaker");
    if (state) {
        cJSON_AddNumberToObject(state, "volume", volume);
    }
}

static void _iotAddBatteryState(cJSON *states) {
    uint8_t level = 0;
    boardBatGet(&level);

    cJSON *state = _iotAddState(states, "Battery");
    if (state) {
        cJSON_AddNumberToObject(state, "level", level);
        cJSON_AddBoolToObject(state, "charging", boardIsCharging());
    }
}

static void _iotAddChatModeState(cJSON *states) {
    cJSON *state = _iotAddState(states, "ChatMode");
    if (state) {
        cJSON_AddStringToObject(state, "mode", _getChatModeString());
    }
}

static void _reportIotSpeakerState(cJSON *root) {
    cJSON *states = _iotAddStatesRoot(root);
    int volume = s_reportVolumeOverride >= 0 ? s_reportVolumeOverride : smartbot_audio_get_volume();
    _iotAddSpeakerState(states, volume);
}

static void _reportIotBatteryState(cJSON *root) {
    cJSON *states = _iotAddStatesRoot(root);
    _iotAddBatteryState(states);
}

static void _reportIotChatModeState(cJSON *root) {
    cJSON *states = _iotAddStatesRoot(root);
    _iotAddChatModeState(states);
}

static void _reportIotAllStates(cJSON *root) {
    cJSON *states = _iotAddStatesRoot(root);
    int volume = s_reportVolumeOverride >= 0 ? s_reportVolumeOverride : smartbot_audio_get_volume();
    _iotAddSpeakerState(states, volume);
    _iotAddBatteryState(states);
    _iotAddChatModeState(states);
}

static void _requestUpgradeByUrl(const char *url) {
    if (url == NULL || url[0] == '\0') {
        return;
    }

    char *tmp = strdup(url);
    if (tmp == NULL) {
        return;
    }

    if (_appMsgQueuePush(APP_MSG_TYPE_CALL_UPGRADE, tmp)) {
        free(tmp);
    }
}

static void _handleServerUnbind(void) {
    _applicationDialogueEnable(false);
    serverOnDisconnect(_onServerDisconnectManual);
    serverStop();
}

static void _handleSpeakerCommand(const char *method, const cJSON *parameters) {
    if (method == NULL) {
        return;
    }

    if (strcmp(method, "SetVolume") == 0) {
        int volume = 0;
        if (_jsonReadInt(cJSON_GetObjectItemCaseSensitive(parameters, "volume"), &volume)) {
            if (volume < 0) {
                volume = 0;
            } else if (volume > 100) {
                volume = 100;
            }
            smartbot_audio_set_volume((uint8_t)volume);
        }
    } else if (strcmp(method, "GetState") == 0 || strcmp(method, "GetVolume") == 0) {
        serverReport(_reportIotSpeakerState);
    }
}

static void _handleChatCommand(const char *method, const cJSON *parameters) {
    if (method == NULL) {
        return;
    }

    if (strcmp(method, "SetMode") == 0) {
        cJSON *mode = cJSON_GetObjectItemCaseSensitive(parameters, "mode");
        if (!cJSON_IsString(mode)) {
            mode = cJSON_GetObjectItemCaseSensitive(parameters, "value");
        }

        sbot_mode_type_t set_mode;
        if (cJSON_IsString(mode) && _chatModeStringToType(mode->valuestring, &set_mode)) {
            if (set_mode != smartbot_get_mode_type()) {
                smartbot_chat_button_trigger(SBOT_BUTTON_EVENT_DOUBLE_CLICK);
            } else {
                serverReport(_reportIotChatModeState);
            }
        }
    } else if (strcmp(method, "GetState") == 0 || strcmp(method, "GetMode") == 0) {
        serverReport(_reportIotChatModeState);
    }
}

static void _handleDeviceCommand(const char *method, const cJSON *parameters) {
    (void)parameters;

    if (method == NULL) {
        return;
    }

    if (strcmp(method, "Unbind") == 0) {
        _handleServerUnbind();
    } else if (strcmp(method, "PowerOff") == 0) {
        applicationSetPowerOff("server call power off");
    } else if (strcmp(method, "WakeUp") == 0) {
        applicationSetSleep(false, DEVICE_SLEEP_REASON_FOR_DIALOGUE_IDLE);
    } else if (strcmp(method, "GetState") == 0) {
        serverReport(_reportIotAllStates);
    }
}

static void _handleOtaCommand(const char *method, const cJSON *parameters) {
    if (method == NULL) {
        return;
    }

    if (strcmp(method, "Upgrade") == 0 || strcmp(method, "Start") == 0) {
        cJSON *url = cJSON_GetObjectItemCaseSensitive(parameters, "url");
        if (cJSON_IsString(url)) {
            _requestUpgradeByUrl(url->valuestring);
        }
    }
}

static void _handleIotCommand(const cJSON *item) {
    cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
    cJSON *method = cJSON_GetObjectItemCaseSensitive(item, "method");
    cJSON *parameters = cJSON_GetObjectItemCaseSensitive(item, "parameters");
    if (!cJSON_IsString(name) || !cJSON_IsString(method)) {
        return;
    }

    if (!cJSON_IsObject(parameters)) {
        parameters = NULL;
    }

    LOG_I("iot command name:%s, method:%s", name->valuestring, method->valuestring);

    if (strcmp(name->valuestring, "Speaker") == 0) {
        _handleSpeakerCommand(method->valuestring, parameters);
    } else if (strcmp(name->valuestring, "Battery") == 0) {
        if (strcmp(method->valuestring, "GetState") == 0) {
            serverReport(_reportIotBatteryState);
        }
    } else if (strcmp(name->valuestring, "Chat") == 0 || strcmp(name->valuestring, "ChatMode") == 0) {
        _handleChatCommand(method->valuestring, parameters);
    } else if (strcmp(name->valuestring, "Device") == 0) {
        _handleDeviceCommand(method->valuestring, parameters);
        if (strcmp(method->valuestring, "Upgrade") == 0) {
            _handleOtaCommand("Upgrade", parameters);
        }
    } else if (strcmp(name->valuestring, "OTA") == 0 || strcmp(name->valuestring, "Ota") == 0 || strcmp(name->valuestring, "OtaApp") == 0) {
        _handleOtaCommand(method->valuestring, parameters);
    }
}

static void _handleLegacyPlatformCommand(const char *type, const cJSON *root) {
    cJSON *payload = cJSON_GetObjectItem(root, "payload");

    if (strcmp(type, "volume.set") == 0) {
        int volume = 0;
        cJSON *value = cJSON_GetObjectItem(payload, "value");
        if (_jsonReadInt(value, &volume)) {
            if (volume < 0) {
                volume = 0;
            } else if (volume > 100) {
                volume = 100;
            }
            smartbot_audio_set_volume((uint8_t)volume);
        }
    } else if (strcmp(type, "volume.get") == 0) {
        serverReport(_reportIotSpeakerState);
    } else if (strcmp(type, "chat.mode.set") == 0) {
        cJSON *value = cJSON_GetObjectItem(payload, "value");
        sbot_mode_type_t set_mode;
        if (cJSON_IsString(value) && _chatModeStringToType(value->valuestring, &set_mode)) {
            if (set_mode != smartbot_get_mode_type()) {
                smartbot_chat_button_trigger(SBOT_BUTTON_EVENT_DOUBLE_CLICK);
            } else {
                serverReport(_reportIotChatModeState);
            }
        }
    } else if (strcmp(type, "chat.mode.get") == 0) {
        serverReport(_reportIotChatModeState);
    } else if (strcmp(type, "unbind") == 0) {
        _handleServerUnbind();
    } else if (strcmp(type, "ota.app") == 0) {
        cJSON *url = cJSON_GetObjectItem(payload, "url");
        if (cJSON_IsString(url)) {
            _requestUpgradeByUrl(url->valuestring);
        }
    } else if (strcmp(type, "power.set") == 0) {
        applicationSetPowerOff("server call power off");
    } else if (strcmp(type, "wake.up") == 0) {
        applicationSetSleep(false, DEVICE_SLEEP_REASON_FOR_DIALOGUE_IDLE);
    }
}

static void _onGetOtherTxtData(const char *type, const cJSON *root) {
    if (type == NULL || root == NULL) {
        return;
    }

    if (strcmp(type, "iot") == 0) {
        cJSON *commands = cJSON_GetObjectItem(root, "commands");
        if (cJSON_IsArray(commands)) {
            cJSON *item = NULL;
            cJSON_ArrayForEach(item, commands) {
                _handleIotCommand(item);
            }
        }
    } else {
        _handleLegacyPlatformCommand(type, root);
    }
}

static void _applicationStateMonitor(void) {
    static bool inited = false;
    static uint8_t last_level = 0;
    static bool last_charging = false;
    static uint8_t check_cnt = 0;

    if (!serverIsReady()) {
        return;
    }

    ++check_cnt;
    if (check_cnt < 10) {
        return;
    }
    check_cnt = 0;

    uint8_t level = 0;
    boardBatGet(&level);
    bool charging = boardIsCharging();

    if (!inited) {
        inited = true;
        last_level = level;
        last_charging = charging;
        return;
    }

    if (last_level != level || last_charging != charging) {
        last_level = level;
        last_charging = charging;
        serverReport(_reportIotBatteryState);
    }
}

////////////////////////////////////////////////////////  server dialogue application  //////////////////////////////////////////////////////////////////////////
static void _onGetServerDialogueSpeakData(const uint8_t *data, uint32_t size) {
    smartbot_audio_play_stream(SBOT_AUDIO_FMT_OPUS, data, size);
}

static void _onGetServerDialogueInfo(const char *data, serverDialogueInfo_e info) {
    (void)data;
    applicationUpdateEnterSleepTimer(APPLICATION_UPDATE_SLEEP_TIME_DEFAULT);

    switch (info) {
    case SERVER_DIALOGUE_INFO_STT: {
        break;
    }
    case SERVER_DIALOGUE_INFO_LLM: {
        // displaySetEmoji(data);
        break;
    }
    case SERVER_DIALOGUE_INFO_TTS_START: {
        break;
    }
    case SERVER_DIALOGUE_INFO_TTS_STOP: {
        break;
    }
    case SERVER_DIALOGUE_INFO_TTS_CONTENT: {
        break;
    }
    default: {
        break;
    }
    }
}

////////////////////////////////////////////////////////  server connect application  //////////////////////////////////////////////////////////////////////////
static void _boundCodePlayTimerCb(void *arg) {
    (void)arg;
    _appMsgQueuePush(APP_MSG_TYPE_BOUND_CODE_PLAY, NULL);
}

static void _startOnceBoundCodePlay(void) {
    if (OS_TimerIsValid(&s_boundCodePlayTimer)) {
        OS_TimerStart(&s_boundCodePlayTimer);
    } else {
        OS_TimerCreate(&s_boundCodePlayTimer,
                       OS_TIMER_ONCE,
                       _boundCodePlayTimerCb,
                       NULL,
                       OS_MSecsToTicks(BOUND_CODE_PLAY_FIRST_PLAY_DELAY_MS));
    }
}

static void _onServerConnect(const void *data, serverConnectErr_e err) {
    switch (err) {
    case SERVER_CONNECT_OK: {
        if (OS_TimerIsValid(&s_boundCodePlayTimer) && OS_TimerIsActive(&s_boundCodePlayTimer)) {
            OS_TimerStop(&s_boundCodePlayTimer);
        }

        struct serverProductInfo *productInfo = NULL;
        if (data) {
            productInfo = malloc(sizeof(struct serverProductInfo));
            memcpy(productInfo, data, sizeof(struct serverProductInfo));
        }

        if (_appMsgQueuePush(APP_MSG_TYPE_SERVER_CONNECTED, productInfo)) {
            free(productInfo);
        }
        break;
    }
    case SERVER_CONNECT_WSS_TIMEOUT:
        if (OS_TimerIsValid(&s_boundCodePlayTimer) && OS_TimerIsActive(&s_boundCodePlayTimer)) {
            OS_TimerStop(&s_boundCodePlayTimer);
        }
        smartbot_audio_play_local(AUDIO_RES_SERVER_CONNECT_FAIL);
        smartbot_audio_play_local(AUDIO_RES_NUMBER_0 + err);
        break;
    case SERVER_CONNECT_HTTP_TIMEOUT:
    case SERVER_CONNECT_HTTP_RESPONSE_ERROR: {
        smartbot_audio_play_local(AUDIO_RES_SERVER_CONNECT_FAIL);
        smartbot_audio_play_local(AUDIO_RES_NUMBER_0 + err);
        break;
    }
    case SERVER_CONNECT_DEVICE_NOT_REGISTERED: {
        smartbot_audio_play_local(AUDIO_RES_SERVER_UNREGISTER);
        break;
    }
    case SERVER_CONNECT_DEVICE_NOT_BOUND:
    case SERVER_CONNECT_HTTP_BOUND_CODE_TIMEOUT:
    case SERVER_CONNECT_HTTP_BOUND_CODE_EXPIRED: {
        serverRequestBoundCode();
        break;
    }
    case SERVER_CONNECT_HTTP_BOUND_CODE_RETURN: {
        if (data == NULL) {
            break;
        }
        char *tmp = strdup((const char *)data);
        if (tmp == NULL) {
            break;
        }
        if (_appMsgQueuePush(APP_MSG_TYPE_BOUND_CODE_GET, tmp)) {
            free(tmp);
        }
        break;
    }
    case SERVER_CONNECT_FORCE_OTA: {
        char *tmp = strdup((char *)data);
        if (tmp == NULL) {
            break;
        }

        if (_appMsgQueuePush(APP_MSG_TYPE_CALL_UPGRADE, tmp)) {
            free(tmp);
        }
        break;
    }
    default:
        break;
    }
}

////////////////////////////////////////////////////////  smartbot application   //////////////////////////////////////////////////////////////////////////
static void _onVolumeChange(uint8_t cur_vol, uint8_t last_vol) {
    (void)last_vol;

    s_reportVolumeOverride = cur_vol;
    serverReport(_reportIotSpeakerState);
    s_reportVolumeOverride = -1;
}

static void _onRecordStart(void) {
    // if (audioIsBusy()) {
    //     applicationSetAudioUrlPlayStopReason(AUDIO_URL_PLAY_ABOART_BY_DIALOGUE);
    //     audioStopPlay();
    // }

    serverDialogueSpeakAbort();
    serverOnGetDialogueSpeakData(NULL);
    smartbot_audio_clear_stream();

    if (smartbot_get_mode_type() == SBOT_MODE_TYPE_LONG_PRESS) {
        serverDialogueListenStart(SERVER_DIALOGUE_MODE_MANUAL); // 开始聆听通知
    }
}

static void _onRecordStop(void) {
    serverOnGetDialogueSpeakData(_onGetServerDialogueSpeakData); // 开启播放数据接收
    if (smartbot_get_mode_type() == SBOT_MODE_TYPE_LONG_PRESS) {
        serverDialogueListenStop(); // 结束聆听通知
    }
}

static void _applicationDialogueEnable(bool enable) {
    if (enable) {
        smartbot_on_audio_record_start(_onRecordStart);
        smartbot_on_audio_record_data(serverDialogueListenDataSend);
        smartbot_on_audio_record_stop(_onRecordStop);
        serverOnGetDialogueSpeakData(_onGetServerDialogueSpeakData);
    } else {
        serverDialogueSpeakAbort();
        serverOnGetDialogueSpeakData(NULL);
        smartbot_audio_clear_stream();
        smartbot_on_audio_record_start(NULL);
        smartbot_on_audio_record_data(NULL);
        smartbot_on_audio_record_stop(NULL);
    }
}

static void _onWakeup(bool wakeup) {
    if (wakeup) {
        // 配置音频回调处理
        _applicationDialogueEnable(true);
        if (smartbot_get_mode_type() == SBOT_MODE_TYPE_VAD) {
            serverDialogueListenStart(SERVER_DIALOGUE_MODE_REALTIME);
        }
        if (s_sleepState) {
            applicationSetSleep(false, DEVICE_SLEEP_REASON_FOR_DIALOGUE_IDLE);
        } else {
            smartbot_audio_play_local(AUDIO_RES_CHAT_LISTEN_START);
        }
    } else {
        // 断开音频回调处理
        _applicationDialogueEnable(false);

        applicationUpdateEnterSleepTimer(APPLICATION_UPDATE_SLEEP_TIME_DEFAULT);
        smartbot_audio_play_local(smartbot_get_mode_type() == SBOT_MODE_TYPE_VAD ? AUDIO_RES_CHAT_LISTEN_OVER
                                                                                 : AUDIO_RES_CHAT_IDLE);
    }
}

static void _onModeSwitch(void) {
    _applicationDialogueEnable(false);

    serverReport(_reportIotChatModeState);

    if (smartbot_get_mode_type() == SBOT_MODE_TYPE_VAD) {
        smartbot_audio_play_local(AUDIO_RES_CHAT_MODE_CONTINUE);
        if (s_flgTipsModeContinue) {
            s_flgTipsModeContinue = false;
            smartbot_audio_play_local(AUDIO_RES_TIPS_USE_CONTINUE);
        }
    } else {
        smartbot_audio_play_local(AUDIO_RES_CHAT_MODE_PRESS);
        if (s_flgTipsModePress) {
            s_flgTipsModePress = false;
            smartbot_audio_play_local(AUDIO_RES_TIPS_USE_PRESS);
        }
    }

    smartbot_on_local_play_finish(_onLocalPlayFinishToTryPlayPrologue);
}

static void _onServerTransmitDone(bool succ) {
    network_monitor_invoke(succ ? NET_EVENT_SEND_OK : NET_EVENT_SEND_NG);
}

static void _applicationServerReconnect(void) {
    if (serverDialogueIsReady()) {
        return;
    }

    static uint32_t s_serverConnectingCnt = 0;
    if (s_serverConnectingCnt) {
        --s_serverConnectingCnt;
        return;
    }

    if (s_sleepState) {
        return;
    }

    if (s_flgUpgrading) {
        return;
    }

    { // check network is configing
        static uint32_t net_config_cnt = 0;

        if (network_manager_netconfig_is_running()) {
            ++net_config_cnt;
        } else {
            net_config_cnt = 0;
        }

        if (net_config_cnt) {
            if (net_config_cnt > 25) {
                net_config_cnt = 1;
                smartbot_audio_play_local(AUDIO_RES_NETWORK_CONFIG_MODE);
                smartbot_audio_play_local(AUDIO_RES_SERVER_UNBOUND);
            }
            return;
        }
    }

    { // check network is connected
        static uint32_t net_connect_cnt = 0;

        if (network_manager_route_connected()) {
            net_connect_cnt = 0;
        } else {
            ++net_connect_cnt;
        }

        if (net_connect_cnt) {
            if (net_connect_cnt > 25) {
                net_connect_cnt = 1;
                smartbot_audio_play_local(AUDIO_RES_NETWORK_CONNECT_FAIL);
            }
            return;
        }
    }

    { // check network signal
        static uint32_t net_signal_check_cnt = 0;
        // if (gStatus.csqLevel == 0) {
        //     ++net_signal_check_cnt;
        // } else {
        //     net_signal_check_cnt = 0;
        // }

        if (net_signal_check_cnt) {
            if (net_signal_check_cnt > 15) {
                net_signal_check_cnt = 1;
                smartbot_audio_play_local(AUDIO_RES_NETWORK_SIGNAL_WEAK);
            }
            return;
        }
    }

    serverStart();
    s_serverConnectingCnt = 15; // 重连间隔15s
}

static void _enterExflashProgrammer(const char *reason) {
    LOG_W("Enter exflash programmer mode: %s", reason);
    exflashProgrammerOnOutput(uart_sync_write);
    exflashProgrammerRun();
    uart_async_on_incoming_data(exflashProgrammerInput);
    uart_aysnc_init();
}

static void _userAppTaskEntry(void *params) {
    LN_UNUSED(params);

    appMsg_t msg;

    {
        uint16_t elapsed = 0;
        for (; elapsed < 3000; elapsed += 50) {
            if (!boardKeyIsPressVolDown()) {
                break;
            }
            OS_MsDelay(50);
        }

        if (elapsed >= 3000) {
            _enterExflashProgrammer("key force");
            goto __EXIT;
        }
    }

    if (!assetInit()) {
        _enterExflashProgrammer("asset invalid");
        goto __EXIT;
    }

    boardLcdReset(true);
    boardGx8006Reset(true);
    OS_MsDelay(100);
    boardLcdReset(false);
    boardGx8006Reset(false);
    OS_MsDelay(50);

    OS_TimerCreate(&s_app1sTimer, OS_TIMER_PERIODIC, _app1sTimerCb, NULL, OS_MSecsToTicks(1000));
    OS_TimerCreate(&s_sleepTimer, OS_TIMER_ONCE, _sleepTimerCb, NULL, OS_MSecsToTicks(APPLICATION_UPDATE_SLEEP_TIME_DEFAULT * 1000));
    OS_TimerCreate(&s_setConfigTimer, OS_TIMER_ONCE, _setConfigTimerCb, NULL, OS_MSecsToTicks(1000));
    OS_QueueCreate(&s_appMsgQueue, 20, sizeof(appMsg_t));

    displayInit();
    displayStart();

    uart_async_on_incoming_data(smartbot_proto_input);
    uart_aysnc_init();

    smartbot_on_flowctrl_ready(boardGx8006IsReady);
    smartbot_on_output(uart_sync_write);
    smartbot_on_abort(serverDialogueSpeakAbort);
    smartbot_on_wakeup(_onWakeup);
    smartbot_on_mode_switch(_onModeSwitch);
    smartbot_on_volume_change(_onVolumeChange);
    smartbot_init();
    smartbot_audio_play_local(AUDIO_RES_DEVICE_OPEN);

    network_monitor_on_anomaly(_onNetmonitorAnomaly);
    network_monitor_on_connected(_onNetmonitorConnect);
    network_monitor_on_unstable(_onNetmonitorUnstable);

    network_manager_on_netconfig_start(_onNetconfigStart);
    network_manager_on_netconfig_stop(_onNetconfigStop);

    network_manager_on_net_connected(_onNetworkConnected);
    network_manager_on_net_connect_failed(_onNetworkConnectFailed);
    network_manager_on_net_disconnected(_onNetworkDisconnected);
    network_manager_init();
    smartbot_audio_play_local(AUDIO_RES_NETWORK_WIFI_CONNECTING);

    serverOnDisconnect(_onServerDisconnectAuto);
    serverOnConnectRusult(_onServerConnect);
    serverOnGetDialogueInfo(_onGetServerDialogueInfo);
    serverOnGetOtherTxtData(_onGetOtherTxtData);
    serverOnTransmitDone(_onServerTransmitDone);
    serverInit();

    inputInit();

    {
        int8_t cap_comp = 0;
        uint32_t adc_val = 0;

        if (NVDS_ERR_OK == ln_nvds_get_xtal_comp_val((uint8_t *)&cap_comp)) {
            if ((uint8_t)cap_comp == 0xFF) {
                cap_comp = 0;
            }
        }

        if (boardTempGet(&adc_val)) {
            wifi_temp_cal_init(adc_val, cap_comp);
        }
    }

    OS_TimerStart(&s_app1sTimer);
    while (1) {
        if (OS_QueueReceive(&s_appMsgQueue, &msg, OS_WAIT_FOREVER) != OS_OK) {
            continue;
        }

        switch (msg.type) {
        case APP_MSG_TYPE_CALL_POWER_OFF: {
            _applicationDialogueEnable(false);
            serverOnDisconnect(_onServerDisconnectManual);
            serverStop();
            displayStop();
            OS_MsDelay(150);
            boardSpiLcdWriteCmd(0x28, NULL, 0);
            OS_MsDelay(20);
            boardSpiLcdWriteCmd(0x10, NULL, 0);
            OS_MsDelay(120);

            while (1) {
                smartbot_audio_play_local_clear(true);
                smartbot_audio_play_local(AUDIO_RES_DEVICE_CLOSE);
                boardPowerSet(false);
                LOG_I("power off start");
                OS_MsDelay(4000);
                LOG_I("power off end");
                boardPowerSet(true);
                OS_MsDelay(300);
            }

            break;
        }
        case APP_MSG_TYPE_CALL_REBOOT: {
            boardReboot();
            break;
        }
        case APP_MSG_TYPE_CALL_SET_SLEEP: {
            uint32_t last_state = (uint32_t)msg.data;
            msg.data = 0;

            if (s_sleepState) {
                if (last_state) {
                    break;
                }

                /********  前置条件判断 ********/
                if (s_flgUpgrading) {
                    break;
                }

                /********  触发实际休眠动作 ********/
                // 休眠提示音
                if (s_sleepState & DEVICE_SLEEP_REASON_FOR_TEMP_HIGH) {
                    smartbot_audio_play_local(AUDIO_RES_DEVICE_NEED_BREAK);
                } else if (s_sleepState & DEVICE_SLEEP_REASON_FOR_DIALOGUE_IDLE) {
                    smartbot_audio_play_local(AUDIO_RES_DEVICE_SLEEP);
                }

                // 关闭服务
                _applicationDialogueEnable(false);
                serverOnDisconnect(_onServerDisconnectManual);
                serverStop();

                OS_MsDelay(1000);
            } else {
                if (last_state) {
                    smartbot_audio_play_local(AUDIO_RES_DEVICE_WAKEUP);
                }
            }
            break;
        }
        case APP_MSG_TYPE_CALL_SET_CONFIG: {
            break;
        }
        case APP_MSG_TYPE_CALL_UPGRADE: {
            if (!msg.data) {
                break;
            }
            char *url = (char *)msg.data;
            msg.data = NULL;
            LOG_I("upgrade url:%s", url);

            s_flgUpgrading = true;

            // 关闭服务
            _applicationDialogueEnable(false);
            serverOnDisconnect(_onServerDisconnectManual);
            serverStop();
            OS_MsDelay(1000);

            smartbot_audio_play_local(AUDIO_RES_UPGRADE_START);

            int ret = ota_upgrade_start(url);
            if (ret != 0) {
                LOG_W("upgrade start failed, ret:%d", ret);
                s_flgUpgrading = false;
                serverOnDisconnect(_onServerDisconnectAuto);
                smartbot_audio_play_local(AUDIO_RES_UPGRADE_FAILED);
            }

            free(url);

            // TODO 升级
            break;
        }
        case APP_MSG_TYPE_CALL_PROLOGUE: {
            if (smartbot_audio_is_playing_local()) {
                LOG_I("try to call prologue failed, for playing busy");
                break;
            }

            if (smartbot_get_mode_type() == SBOT_MODE_TYPE_VAD) {
                smartbot_chat_button_trigger(SBOT_BUTTON_EVENT_FORCE_WAKEUP);
            }

            _applicationDialogueEnable(true);

            if (serverDialoguePrologueTrigger()) {
                // 完成播放开场白，不在播放开场白
                smartbot_on_local_play_finish(NULL);
                if (OS_TimerIsValid(&s_prologueTimer)) {
                    if (OS_TimerIsActive(&s_prologueTimer)) {
                        OS_TimerStop(&s_prologueTimer);
                    }
                    OS_TimerDelete(&s_prologueTimer);
                    OS_TimerSetInvalid(&s_prologueTimer);
                }
            }
            break;
        }
        case APP_MSG_TYPE_SERVER_DISCONNECTED_BY_AUTO:
            network_monitor_invoke(NET_EVENT_DISCONNECT);
            smartbot_audio_play_local(AUDIO_RES_SERVER_CONNECT_FAIL);
            serverOnDisconnect(_onServerDisconnectAuto);
            break;
        case APP_MSG_TYPE_SERVER_DISCONNECTED_BY_MANUAL: {
            // Keep GIF running for sleep/manual server stop; power-off stops display explicitly.
            serverOnDisconnect(_onServerDisconnectAuto);
            // TODO 触发检查状态
            break;
        }
        case APP_MSG_TYPE_SERVER_CONNECTED: {
            network_monitor_invoke(NET_EVENT_CONNECT);

            smartbot_on_local_play_finish(_onLocalPlayFinishToTryPlayPrologue); // 设置本地音频播放完后，在播放开场白
            smartbot_audio_play_local(AUDIO_RES_SERVER_CONNECT_OK);

            // TODO 触发检查状态
            applicationUpdateEnterSleepTimer(APPLICATION_UPDATE_SLEEP_TIME_DEFAULT);

            if (s_boundCode != NULL) {
                free(s_boundCode);
                s_boundCode = NULL;
            }

            struct serverProductInfo product_info;
            if (msg.data) {
                memcpy(&product_info, msg.data, sizeof(product_info));
                free(msg.data);
                msg.data = NULL;
            } else {
                memset(&product_info, 0, sizeof(product_info));
            }

            LOG_I("get product_info:%p, info:%d,%d,%d", msg.data, product_info.not_bound, product_info.bound_tips, product_info.trial_expired);
            if (product_info.bound_tips) {
                smartbot_audio_play_local(AUDIO_RES_TIPS_BOUND_BENEFIT);
            }

            if (product_info.trial_expired) {
                smartbot_audio_play_local(AUDIO_RES_TIPS_CAN_DIALOGUE);
            }
            s_flgTipsModePress = true;
            s_flgTipsModeContinue = true;

            if (smartbot_get_mode_type() == SBOT_MODE_TYPE_VAD) {
                serverDialogueListenStart(SERVER_DIALOGUE_MODE_REALTIME);
                smartbot_audio_play_local(AUDIO_RES_CHAT_MODE_CONTINUE);
                if (s_flgTipsModeContinue) {
                    s_flgTipsModeContinue = false;
                    smartbot_audio_play_local(AUDIO_RES_TIPS_USE_CONTINUE);
                }
            } else {
                smartbot_audio_play_local(AUDIO_RES_CHAT_MODE_PRESS);
                if (s_flgTipsModePress) {
                    s_flgTipsModePress = false;
                    smartbot_audio_play_local(AUDIO_RES_TIPS_USE_PRESS);
                }
            }

            serverReport(_reportIotAllStates);
            break;
        }
        case APP_MSG_TYPE_BOUND_CODE_GET: {
            if (s_boundCode != NULL) {
                free(s_boundCode);
            }
            s_boundCode = msg.data;
            msg.data = NULL;
            if (s_boundCode == NULL) {
                break;
            }
            _startOnceBoundCodePlay();
            break;
        }
        case APP_MSG_TYPE_BOUND_CODE_PLAY: {
            if (s_boundCode) {
                smartbot_audio_play_local(AUDIO_RES_SERVER_UNBOUND);
                int code_len = (int)strlen(s_boundCode);
                for (int i = 0; i < code_len; i++) {
                    if (s_boundCode[i] >= '0' && s_boundCode[i] <= '9') {
                        smartbot_audio_play_local(AUDIO_RES_NUMBER_0 + (s_boundCode[i] - '0'));
                    }
                }
                OS_TimerChangePeriod(&s_boundCodePlayTimer, OS_MSecsToTicks(BOUND_CODE_PLAY_INTERVAL_MS));
                OS_TimerStart(&s_boundCodePlayTimer);
            } else {
                smartbot_audio_play_local(AUDIO_RES_SERVER_CONNECT_FAIL);
            }
            break;
        }
        case APP_MSG_TYPE_1S_TICK: {
            static uint8_t cnt_1s_tick = 0;
            ++cnt_1s_tick;
            if (cnt_1s_tick >= 10) {
                cnt_1s_tick = 0;

                LOG_I("Free Heap: %d", OS_GetFreeHeapSize());

                // static char buf[2048];
                // vTaskList(buf);
                // LOG_I("\r\nname          state  priority  stack   num\r\n%s", buf);

                static TaskStatus_t pxTaskStatus[20];
                UBaseType_t taskCount = uxTaskGetNumberOfTasks();
                uxTaskGetSystemState(pxTaskStatus, taskCount, NULL);
                LOG_I("Task Name       State   Prio   StackLeft\r\n-----------------------------------------");
                for (UBaseType_t i = 0; i < taskCount; i++) {
                    LOG_I("%-15s %d      %lu     %u",
                          pxTaskStatus[i].pcTaskName,
                          pxTaskStatus[i].eCurrentState,
                          pxTaskStatus[i].uxCurrentPriority,
                          pxTaskStatus[i].usStackHighWaterMark);
                }
            }

            _applicationServerReconnect();

            _applicationStateMonitor();

#if WIFI_TEMP_CALIBRATE
            {
                uint32_t adc_val = 0;
                if (boardTempGet(&adc_val) == false) {
                    continue;
                }
                wifi_do_temp_cal_period(adc_val);
            }
#endif

            break;
        }
        default:
            break;
        }
    }

__EXIT:
    OS_ThreadDelete(&s_appThread);
}

void applicationRun(void) {
    {
        ln_pm_sleep_mode_set(PM_DEFAULT_SLEEP_MODE);
        ln_pm_always_clk_disable_select(CLK_G_I2S | CLK_G_WS2811 | CLK_G_SDIO | CLK_G_AES);
        ln_pm_lightsleep_clk_disable_select(CLK_G_GPIOA | CLK_G_GPIOB | CLK_G_SPI0 | CLK_G_SPI1 | CLK_G_I2C0 |
                                            CLK_G_UART1 | CLK_G_UART2 | CLK_G_WDT | CLK_G_TIM1 | CLK_G_TIM2 | CLK_G_MAC | CLK_G_DMA | CLK_G_RF | CLK_G_ADV_TIMER | CLK_G_TRNG);
    }

    boardInit();

    OS_ThreadCreate(&s_appThread,
                    "usrApp",
                    _userAppTaskEntry,
                    NULL,
                    OS_PRIORITY_BELOW_NORMAL,
                    3 * 1024);
    // TODO: watchdog enable

    /* print sdk version */
    {
        LOG_I("Voice_WiFi_Solution SDK Ver: v%s [build time:%s][0x%08lx]",
              VERSION_STRING, LN882H_SDK_BUILD_DATE_TIME, LN882H_SDK_VERSION);
    }
}

void applicationSetReboot(const char *reason) {
    if (reason) {
        LOG_I("set_reboot, reason for:%s", reason);
    }

    _appMsgQueuePush(APP_MSG_TYPE_CALL_REBOOT, NULL);
}

void applicationSetPowerOff(const char *reason) {
    if (reason) {
        LOG_I("set_power_off, reason for:%s", reason);
    }

    _appMsgQueuePush(APP_MSG_TYPE_CALL_POWER_OFF, NULL);
}

void applicationSetSleep(bool en, deviceSleepReason_e reason) {
    uint32_t last_reason = s_sleepState;

    if (en) {
        s_sleepState |= reason;
    } else {
        s_sleepState &= ~reason;
    }
    LOG_I("set sleep %d, reason:%ld", en, (uint32_t)reason);
    _appMsgQueuePush(APP_MSG_TYPE_CALL_SET_SLEEP, (void *)last_reason);
}

uint32_t applicationGetSleep(void) {
    return s_sleepState;
}
