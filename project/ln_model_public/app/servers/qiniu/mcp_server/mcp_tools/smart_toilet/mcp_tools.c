#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <osal.h>
#include "description.h"
#include "freertos_queue.h"
#include "freertos_time.h"
#include "freertos_timer.h"
#include "ln_utils.h"
#include "utils/debug/log.h"
#include "debug/ln_assert.h"
#include "configuration.h"
#include "kws_list.h"
#include "mcp_core.h"
#include "uart.h"
#include "audio_data.h"

typedef enum {
    TRIGGER_NONE = 0,
    TRIGGER_CLOUD = 1,
    TRIGGER_LOCAL = 2
} TriggerState;

typedef struct {
    unsigned int event_id;
    unsigned int start_time;
} CheckInfo;

typedef struct {
    TriggerState current_state;
    OS_Queue_t q_message;
    OS_Timer_t t_check_timeout;
} TriggerManager;

#define CONFIG_CHECK_TIMEOUT_MS     3000    // 本地触发后避免云端再次触发的超时时间。
static TriggerManager g_trigger_manager;    // 本地和云端触发管理，防止两边都触发。
static bool g_mcp_tools_init_flag = false;

// 回调函数指针
static void (*_on_volume_changed)(int) = NULL;
static int (*_on_play_local)(int) = NULL;
static int (*_on_abort_speaking)(char *, const char *) = NULL;

static int _send_uart_data(unsigned int event_id)
{
    const serial_command_t *serial_cmd = get_smart_toilet_serial_command(event_id);
    if (serial_cmd && serial_cmd->data && serial_cmd->length > 0) {
        send_uart_data(serial_cmd->data, serial_cmd->length);
    } else {
        LOG(LOG_LVL_INFO, "No serial command for event %d\r\n", event_id);
        return -1;
    }

    return 0;
}

static void _check_trigger_timer_cb(void *arg)
{
    LN_UNUSED(arg);
    LOG(LOG_LVL_INFO, "[MCP_TOOL] Time out to Clear Q_NUM: %d\r\n", OS_QueueMessagesWaiting(&g_trigger_manager.q_message));

    while (OS_QueueMessagesWaiting(&g_trigger_manager.q_message) > 0) {
        CheckInfo msg;
        OS_QueueReceive(&g_trigger_manager.q_message, &msg, 0);
    }

}

static void trigger_init(TriggerManager* manager)
{
    manager->current_state = TRIGGER_NONE;
    LN_ASSERT(OS_OK == OS_QueueCreate(&manager->q_message, 10, sizeof(CheckInfo)));
    LN_ASSERT(OS_OK == OS_TimerCreate(&manager->t_check_timeout, OS_TIMER_ONCE, _check_trigger_timer_cb, NULL, CONFIG_CHECK_TIMEOUT_MS));
}

// 本地识别触发
static bool local_recognition_trigger(TriggerManager* manager, unsigned int event_id)
{
    manager->current_state = TRIGGER_LOCAL;

    LOG(LOG_LVL_INFO, "trigger source:%d, event:%u, %s\r\n",
                       manager->current_state, event_id,
                       get_smart_toilet_event_description(event_id));

    // 发送串口数据
    _send_uart_data(event_id);

    CheckInfo msg = {
        .event_id = event_id,
        .start_time = OS_TicksToMSecs(OS_GetTicks()),
    };

    if (OS_OK != OS_QueueSend(&manager->q_message, &msg, 0)) {
        LOG(LOG_LVL_ERROR, "[MCP_TOOL] Failed to send local trigger message\r\n");
        return false;
    }

    OS_TimerChangePeriod(&manager->t_check_timeout, CONFIG_CHECK_TIMEOUT_MS);

    LOG(LOG_LVL_INFO, "trigger:%d, start_time:%d\r\n", event_id, msg.start_time);

    // 不进行本地播放退出
    if (!get_smart_toilet_local_tts_playback(event_id)) return true;
    if (_on_play_local) _on_play_local(event_id);

    return true;
}

// 云端识别触发
static bool cloud_recognition_trigger(TriggerManager* manager, unsigned int event_id)
{
    manager->current_state = TRIGGER_CLOUD;

    LOG(LOG_LVL_INFO, "trigger source:%d, event:%u, %s\r\n",
                       manager->current_state, event_id,
                       get_smart_toilet_event_description(event_id));

    CheckInfo msg;
    if (OS_OK == OS_QueueReceive(&manager->q_message, &msg, 0)) {
        unsigned int cur_time_ms = OS_TicksToMSecs(OS_GetTicks());
        if (_on_abort_speaking) {
            LOG(LOG_LVL_INFO, "[MCP_TOOL] ===  abort speaking %d  ===\r\n", cur_time_ms - msg.start_time);
            // 不进行本地播放直接退出
            if (!get_smart_toilet_local_tts_playback(event_id)) return true;
            _on_abort_speaking("", "wake_word_detected");
        }
    } else {
        _send_uart_data(event_id);
    }

    return true;
}

// 设备状态处理函数
static cJSON *device_get_status_handler(mcp_property_t *args, int args_count)
{
    (void)args;
    (void)args_count;

    cJSON *json = cJSON_CreateObject();
    cJSON *json_spk = cJSON_CreateObject();
    cJSON_AddNumberToObject(json_spk, "volume", CFG.sbot.volume);
    LOG(LOG_LVL_INFO, "Get current volume:%d\n", CFG.sbot.volume);
    cJSON_AddItemToObject(json, "audio_speaker", json_spk);

    return json;
}

// 设置音量处理函数
static cJSON *device_set_volume_handler(mcp_property_t *args, int args_count)
{
    for (int i = 0; i < args_count; i++) {
        mcp_property_t *prop = &args[i];
        if (strcmp(prop->name, "volume") == 0 &&
            prop->type == kPropertyTypeInteger) {
            int value = prop->value.ival;
            LOG(LOG_LVL_INFO, "Change volume to %d\r\n", value);
            if (_on_volume_changed) _on_volume_changed(value);
            return cJSON_CreateBool(true);
        }
    }
    return cJSON_CreateBool(false);
}

// 智能马桶处理函数
static cJSON *smart_toilet_handler(mcp_property_t *args, int args_count)
{
    for (int i = 0; i < args_count; i++) {
        mcp_property_t *prop = &args[i];
        if (strcmp(prop->name, "smart_toilet_event_id") == 0 &&
            prop->type == kPropertyTypeInteger) {
            unsigned int event_id = prop->value.ival;

            // 验证事件ID有效性
            if (!is_valid_smart_toilet_event(event_id)) {
                LOG(LOG_LVL_ERROR, "Invalid smart toilet event ID: %d\r\n", event_id);
                return cJSON_CreateBool(false);
            }

            cloud_recognition_trigger(&g_trigger_manager, event_id);

            return cJSON_CreateBool(true);
        }
    }
    return cJSON_CreateBool(false);
}

// 设备状态工具定义
const mcp_tool_t mcp_tool_device_get_status = {
    .name = "device.device_get_status",
    .description =
        "功能：获取硬件设备的实时状态信息。\n"
        "用途：用于在执行设置类操作前，确认设备当前状态。\n"
        "\n"
        "【功能说明】\n"
        "1. 状态查询：返回硬件组件的当前运行参数。\n"
        "   例如：音频扬声器的当前音量等级。\n"
        "2. 控制前置检查：在执行设置操作（如调节音量）前，"
        "   先调用本工具以获取当前状态，确保操作合理。\n"
        "\n"
        "【参数说明】\n"
        "- 无参数。\n"
        "\n"
        "【返回值】\n"
        "- 返回 JSON 对象，包含设备实时状态数据。\n"
        "  示例：{\"audio_speaker\": {\"volume\": 70}}\n"
        "  其中 volume 表示当前音量。\n"
        "\n"
        "【注意事项】\n"
        "- 本工具仅用于读取状态，不会修改任何设置。\n"
        "- 建议在执行设置类操作前，先调用本工具。",
    .call = device_get_status_handler,
    .call_in_task = false,
    .properties = {{ .name = NULL }}
};

// 设置音量工具定义
const mcp_tool_t mcp_tool_device_set_volume = {
    .name = "device.device_set_volume",
    .description =
        "功能：设置音频扬声器的音量。\n"
        "\n"
        "【参数说明】\n"
        "- volume (整数)：目标音量值。\n"
        "  - 有效范围：10 ~ 100。\n"
        "  - 步进规则：以 10 为增量单位，系统自动向下取整到最接近的 10。\n"
        "    例如：输入 34 或 36 → 实际设置为 30；输入 95 → 实际设置为 90。\n"
        "  - 超出范围的值将导致调用失败。\n"
        "\n"
        "【前置条件】\n"
        "- 必须已知当前设备状态。\n"
        "- 若当前音量未知，应先调用 `self.get_device_status` 获取状态，然后再调用此工具。\n"
        "\n"
        "【行为说明】\n"
        "- 成功调用后，扬声器音量将被设置为按规则计算后的值。",
    .call = device_set_volume_handler,
    .call_in_task = false,
    .properties = {
        {
            .name = "volume",
            .type = kPropertyTypeInteger,
            .has_min_value = true,
            .min_value = 0,
            .has_max_value = true,
            .max_value = 100
        },
        { .name = NULL }
    }
};

// 智能马桶工具定义
const mcp_tool_t mcp_tool_smart_toilet = {
    .name = "device.smart_toilet",
    .description = __MCP_DESCRIPTION__,
    .call = smart_toilet_handler,
    .call_in_task = false,
    .properties = {
        {
            .name = "smart_toilet_event_id",
            .type = kPropertyTypeInteger,
            .has_min_value = true,
            .min_value = 100,
            .has_max_value = true,
            .max_value = 149
        },
        { .name = NULL }
    }
};

// 注册所有内置工具
static int mcp_tools_register_all(void)
{
    int result = 0;

    result |= mcp_core_register_tool(&mcp_tool_device_get_status);
    result |= mcp_core_register_tool(&mcp_tool_device_set_volume);
    result |= mcp_core_register_tool(&mcp_tool_smart_toilet);

    if (result == 0) {
        LOG(LOG_LVL_INFO, "All MCP tools registered successfully\r\n");
    } else {
        LOG(LOG_LVL_ERROR, "Failed to register some MCP tools\r\n");
    }

    return result;
}

// 设置音量回调函数
void mcp_tools_set_volume_callback(void (*cb)(int))
{
    LOG(LOG_LVL_INFO, "[I] [QN] set func volume ctrl\r\n");
    _on_volume_changed = cb;
}

void mcp_tools_set_play_local_callback(int (*cb)(int))
{
    LOG(LOG_LVL_INFO, "[I] [QN] set func play local\r\n");
    _on_play_local = cb;
}

void mcp_tools_set_abort_speaking(int (*cb)(char *, const char *))
{
    LOG(LOG_LVL_INFO, "[I] [QN] set func abort_speaking\r\n");
    _on_abort_speaking = cb;
}

int mcp_tools_wakeup_notification(int event_id)
{
    LOG(LOG_LVL_INFO, "[I] [QN] event_id:%d\r\n", event_id);

    // 验证事件ID有效性
    if (!is_valid_smart_toilet_event(event_id)) {
        LOG(LOG_LVL_ERROR, "Invalid smart toilet event ID: %d\r\n", event_id);
        return -1;
    }

    local_recognition_trigger(&g_trigger_manager, event_id);

    return 0;
}

int mcp_tools_init(void)
{
    if (g_mcp_tools_init_flag == true) return 0;

    if (uart_init() != 0) {
        LOG(LOG_LVL_ERROR, "MCP tools init uart\r\n");
    }

    if (mcp_tools_register_all() != 0) {
        LOG(LOG_LVL_ERROR, "MCP tools register\r\n");
    }

    trigger_init(&g_trigger_manager);

    g_mcp_tools_init_flag = true;
    return 0;
}

const unsigned char *mcp_tool_get_local_audio_data(void)
{
    if (audio_bin_data == NULL) {
        LOG(LOG_LVL_ERROR, "No audio data available\r\n");
        return NULL;
    }

    return audio_bin_data;
}
