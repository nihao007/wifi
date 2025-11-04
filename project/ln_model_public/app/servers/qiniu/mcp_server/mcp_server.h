#ifndef __MCP_SERVER_H__
#define __MCP_SERVER_H__

#include <stdbool.h>

#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

// mcp server init
int mcp_server_init(void);

// 解析mcp的json信息
int mcp_server_parse_json(cJSON *json);

// 设置音量回调函数
void mcp_server_set_volume_callback(void (*cb)(int));

// 设置本地播放回调函数
void mcp_server_set_play_local_callback(int (*cb)(int));

// 设置打断回调函数
void mcp_server_set_abort_speaking(int (*cb)(char *, const char *));

// 唤醒消息通知
void mcp_server_wakeup_notification(int event_id);

// 获取音频数据指针
const unsigned char *mcp_server_get_local_audio_data(void);

#ifdef __cplusplus
}
#endif

#endif  // __MCP_SERVER_H__
