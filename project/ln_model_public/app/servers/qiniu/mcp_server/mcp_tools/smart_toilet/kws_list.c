#include <string.h>
#include "log.h"
#include "kws_list.h"

// 串口命令数据定义
static const uint8_t cmd_wake_up[] = {0xAA, 0x08, 0x02, 0x0B, 0x00, 0x00, 0x00, 0xBF};

// 智能马桶事件列表
const smart_toilet_event_t smart_toilet_events[] = {
    {
        .event_id = 100,
        .local_tts_playback = 1,
        .keywords = "小爱小爱,小度小度",
        .description = "唤醒词",
        .serial_cmd = { .data = cmd_wake_up, .length = sizeof(cmd_wake_up) },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 102,
        .local_tts_playback = 1,
        .keywords = "打开便盖,打开上盖,打开座盖,打开盖子,打开马桶盖,座盖打开",
        .description = "打开便盖",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 103,
        .local_tts_playback = 1,
        .keywords = "关闭便盖,关闭马桶盖,关闭座盖,关闭盖子,关闭上盖",
        .description = "关闭便盖",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 104,
        .local_tts_playback = 1,
        .keywords = "打开座圈,打开马桶圈,座圈打开",
        .description = "打开座圈",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 105,
        .local_tts_playback = 1,
        .keywords = "关闭座圈,关闭马桶圈,座圈关闭",
        .description = "关闭座圈",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 106,
        .local_tts_playback = 0,
        .keywords = "打开照明,打开夜灯",
        .description = "打开照明",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 107,
        .local_tts_playback = 0,
        .keywords = "关闭照明,关闭夜灯",
        .description = "关闭照明",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 108,
        .local_tts_playback = 0,
        .keywords = "打开节能",
        .description = "打开节能",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 109,
        .local_tts_playback = 0,
        .keywords = "关闭节能",
        .description = "关闭节能",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 110,
        .local_tts_playback = 1,
        .keywords = "冲水,开始冲水",
        .description = "冲水,开始冲水",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 111,
        .local_tts_playback = 1,
        .keywords = "马桶冲水",
        .description = "马桶冲水",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 112,
        .local_tts_playback = 0,
        .keywords = "打开泡沫",
        .description = "打开泡沫",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 113,
        .local_tts_playback = 0,
        .keywords = "臀部清洗,打开臀洗",
        .description = "臀部清洗",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 114,
        .local_tts_playback = 0,
        .keywords = "女性清洗,打开妇洗",
        .description = "女性清洗",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 115,
        .local_tts_playback = 0,
        .keywords = "儿童清洗",
        .description = "儿童清洗",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 116,
        .local_tts_playback = 1,
        .keywords = "打开烘干,暖风烘干",
        .description = "打开烘干",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 117,
        .local_tts_playback = 1,
        .keywords = "停止清洗",
        .description = "停止清洗",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 118,
        .local_tts_playback = 1,
        .keywords = "功能停止,停止工作",
        .description = "功能停止",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 119,
        .local_tts_playback = 1,
        .keywords = "关闭清洗",
        .description = "关闭清洗",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 120,
        .local_tts_playback = 1,
        .keywords = "停止烘干",
        .description = "停止烘干",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 121,
        .local_tts_playback = 1,
        .keywords = "关闭烘干",
        .description = "关闭烘干",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 122,
        .local_tts_playback = 0,
        .keywords = "喷口清洗,打开喷口清洗",
        .description = "喷口清洗",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 123,
        .local_tts_playback = 0,
        .keywords = "打开微波感应",
        .description = "打开微波感应",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 124,
        .local_tts_playback = 0,
        .keywords = "关闭微波感应",
        .description = "关闭微波感应",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 125,
        .local_tts_playback = 0,
        .keywords = "升高坐温,座温升高",
        .description = "升高坐温",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 126,
        .local_tts_playback = 0,
        .keywords = "降低坐温,座温降低",
        .description = "降低坐温",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 127,
        .local_tts_playback = 0,
        .keywords = "升高水压,水压升高",
        .description = "升高水压",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 128,
        .local_tts_playback = 0,
        .keywords = "降低水压,水压降低",
        .description = "降低水压",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 129,
        .local_tts_playback = 0,
        .keywords = "升高风温,风温升高",
        .description = "升高风温",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 130,
        .local_tts_playback = 0,
        .keywords = "降低风温,风温降低",
        .description = "降低风温",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 131,
        .local_tts_playback = 0,
        .keywords = "升高水温,水温升高",
        .description = "升高水温",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 132,
        .local_tts_playback = 0,
        .keywords = "降低水温,水温降低",
        .description = "降低水温",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 133,
        .local_tts_playback = 0,
        .keywords = "位置向前",
        .description = "位置向前",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 134,
        .local_tts_playback = 0,
        .keywords = "位置向后",
        .description = "位置向后",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 135,
        .local_tts_playback = 0,
        .keywords = "打开香薰",
        .description = "打开香薰",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 136,
        .local_tts_playback = 0,
        .keywords = "关闭香薰",
        .description = "关闭香薰",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 137,
        .local_tts_playback = 0,
        .keywords = "打开冷热按摩",
        .description = "打开冷热按摩",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 138,
        .local_tts_playback = 0,
        .keywords = "关闭冷热按摩",
        .description = "关闭冷热按摩",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 139,
        .local_tts_playback = 0,
        .keywords = "打开强弱按摩",
        .description = "打开强弱按摩",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 140,
        .local_tts_playback = 0,
        .keywords = "关闭强弱按摩",
        .description = "关闭强弱按摩",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 141,
        .local_tts_playback = 0,
        .keywords = "增大音量,声音大一点",
        .description = "增大音量",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 142,
        .local_tts_playback = 0,
        .keywords = "减小音量,声音小一点",
        .description = "减小音量",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 143,
        .local_tts_playback = 0,
        .keywords = "打开语音播报",
        .description = "打开语音播报",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 144,
        .local_tts_playback = 0,
        .keywords = "关闭语音播报",
        .description = "关闭语音播报",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 145,
        .local_tts_playback = 0,
        .keywords = "打开语音识别",
        .description = "打开语音识别",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 146,
        .local_tts_playback = 0,
        .keywords = "关闭语音识别",
        .description = "关闭语音识别",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 147,
        .local_tts_playback = 0,
        .keywords = "进入休眠",
        .description = "进入休眠",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 148,
        .local_tts_playback = 0,
        .keywords = "打开蓝牙",
        .description = "打开蓝牙",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
    {
        .event_id = 149,
        .local_tts_playback = 0,
        .keywords = "关闭蓝牙",
        .description = "关闭蓝牙",
        .serial_cmd = { .data = NULL, .length = 0 },
        .expected_response = { .data = NULL, .length = 0 },
        .timeout_ms = 500
    },
};

// 事件数量
const size_t smart_toilet_events_count = sizeof(smart_toilet_events) / sizeof(smart_toilet_events[0]);

// 获取是否进行播放本地TTS标志
bool get_smart_toilet_local_tts_playback(int event_id)
{
    for (size_t i = 0; i < smart_toilet_events_count; i++) {
        if (smart_toilet_events[i].event_id == event_id) {
            if (smart_toilet_events[i].local_tts_playback == 1)
                return true;
        }
    }
    return false;
}

// 获取事件描述
const char* get_smart_toilet_event_description(int event_id)
{
    for (size_t i = 0; i < smart_toilet_events_count; i++) {
        if (smart_toilet_events[i].event_id == event_id) {
            return smart_toilet_events[i].description;
        }
    }
    return "Unknown event";
}

// 获取串口命令
const serial_command_t* get_smart_toilet_serial_command(int event_id)
{
    for (size_t i = 0; i < smart_toilet_events_count; i++) {
        if (smart_toilet_events[i].event_id == event_id) {
            return &smart_toilet_events[i].serial_cmd;
        }
    }
    return NULL;
}

// 获取期望响应
const serial_command_t* get_smart_toilet_expected_response(int event_id)
{
    for (size_t i = 0; i < smart_toilet_events_count; i++) {
        if (smart_toilet_events[i].event_id == event_id) {
            return &smart_toilet_events[i].expected_response;
        }
    }
    return NULL;
}

// 获取超时时间
int get_smart_toilet_timeout(int event_id)
{
    for (size_t i = 0; i < smart_toilet_events_count; i++) {
        if (smart_toilet_events[i].event_id == event_id) {
            return smart_toilet_events[i].timeout_ms;
        }
    }
    return 5000; // 默认超时时间
}

// 验证事件ID是否有效
int is_valid_smart_toilet_event(int event_id)
{
    for (size_t i = 0; i < smart_toilet_events_count; i++) {
        if (smart_toilet_events[i].event_id == event_id) {
            return 1;
        }
    }
    return 0;
}

// 比较两个串口命令是否相等
int serial_command_equal(const serial_command_t *cmd1, const serial_command_t *cmd2)
{
    if (!cmd1 || !cmd2) {
        return (cmd1 == cmd2);
    }

    if (cmd1->length != cmd2->length) {
        return 0;
    }

    if (cmd1->length == 0) {
        return 1;
    }

    return (memcmp(cmd1->data, cmd2->data, cmd1->length) == 0);
}

// 打印串口命令（用于调试）
void print_serial_command(const serial_command_t *cmd, const char *prefix)
{
    if (!cmd || !prefix) return;

    LOG(LOG_LVL_DEBUG, "%s", prefix);
    if (cmd->data && cmd->length > 0) {
        for (size_t i = 0; i < cmd->length; i++) {
            LOG(LOG_LVL_DEBUG, "%02X ", cmd->data[i]);
        }
    } else {
        LOG(LOG_LVL_DEBUG, "no data");
    }
    LOG(LOG_LVL_DEBUG, "\r\n");
}
