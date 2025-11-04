#ifndef __MCP_TOOLS_H__
#define __MCP_TOOLS_H__

#ifdef __cplusplus
extern "C" {
#endif

// MCP工具初始化
int mcp_tools_init(void);

// 设置本地播放回调函数
void mcp_tools_set_play_local_callback(int (*cb)(int));

// 设置音量回调函数
void mcp_tools_set_volume_callback(void (*cb)(int));

// 设置打断对话回调函数
void mcp_tools_set_abort_speaking(int (*cb)(char *, const char *));

// 唤醒消息通知
int mcp_tools_wakeup_notification(int event_id);

const unsigned char *mcp_tool_get_local_audio_data(void);

#ifdef __cplusplus
}
#endif

#endif // __MCP_TOOLS_H__
