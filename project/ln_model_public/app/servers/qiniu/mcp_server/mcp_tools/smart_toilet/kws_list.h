#ifndef __KWS_LIST_H__
#define __KWS_LIST_H__

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

// 定义描述的空间占用

// 串口命令结构
typedef struct {
    const uint8_t *data;    // 命令数据
    size_t length;          // 数据长度
} serial_command_t;

// 智能马桶事件定义
typedef struct {
    int event_id;                               // 事件ID
    int local_tts_playback;                     // 是否使用播放本地音频响应， 1:播放，0:不播放（需保证 project/ln_model_public/app/smartbot/audio_data.h 内有对应 event_id 事件的音频数据）
    const char *keywords;                       // 关键词列表，用逗号分隔
    const char *description;                    // 事件描述
    const serial_command_t serial_cmd;          // 发送到串口的命令
    const serial_command_t expected_response;   // 期望的串口响应
    int timeout_ms;                             // 超时时间(毫秒)
} smart_toilet_event_t;

// 智能马桶事件列表
extern const smart_toilet_event_t smart_toilet_events[];
extern const size_t smart_toilet_events_count;

bool get_smart_toilet_local_tts_playback(int event_id);

// 获取事件描述
const char* get_smart_toilet_event_description(int event_id);

// 获取串口命令
const serial_command_t* get_smart_toilet_serial_command(int event_id);

// 获取期望响应
const serial_command_t* get_smart_toilet_expected_response(int event_id);

// 获取超时时间
int get_smart_toilet_timeout(int event_id);

// 验证事件ID是否有效
int is_valid_smart_toilet_event(int event_id);

// 比较两个串口命令是否相等
int serial_command_equal(const serial_command_t *cmd1, const serial_command_t *cmd2);

// 打印串口命令（用于调试）
void print_serial_command(const serial_command_t *cmd, const char *prefix);

#ifdef __cplusplus
}
#endif

#endif // __KWS_LIST_H__
