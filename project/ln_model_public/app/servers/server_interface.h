#ifndef __XIAOZHI_SERVER_H__
#define __XIAOZHI_SERVER_H__

#include <stddef.h>
#include <stdint.h>  // For uint8_t

/**
 * @brief 监听模式定义
 */
typedef enum {
    SERVER_LISTEN_AUTO = 0,      // 自动停止
    SERVER_LISTEN_MANUAL = 1,    // 手动停止
    SERVER_LISTEN_REALTIME = 2,  // 持续监听
} server_listen_mode_t;

/**
 * @brief 帧类型定义
 */
typedef enum {
    SERVER_FRAME_NORMAL = 0,  // 普通帧
    SERVER_FRAME_FIRST = 1,   // 第一帧
    SERVER_FRAME_LAST = 2,    // 最后一帧
} server_frame_type_t;

/**
 * @brief TTS状态定义
 */
typedef enum {
    SERVER_TTS_START = 0,         // 开始播放
    SERVER_TTS_STOP = 1,          // 停止播放
    SERVER_TTS_SENTENCE_START = 2 // 新句子开始
} server_tts_state_t;

/**
 * @brief 消息类型定义
 */
typedef enum {
    SERVER_MSG_HELLO = 0,       // Hello消息
    SERVER_MSG_LISTEN = 1,      // 语音识别消息
    SERVER_MSG_TTS = 2,         // 语音合成消息
    SERVER_MSG_STT = 3,         // 语音识别消息
    SERVER_MSG_ABORT = 4,       // 中止消息
    SERVER_MSG_IOT = 5,         // IoT设备消息
    SERVER_MSG_LLM = 6,         // 情感状态消息
    SERVER_MSG_AUDIO = 7,       // 音频数据
    SERVER_MSG_DISCONNECTED = 8, // 服务器断开连接
    SERVER_MSG_UNKNOWN = 9,     // 未知消息
} server_message_type_t;

/**
 * @brief 消息结构体
 */
typedef struct {
    server_message_type_t type;  // 消息类型
    union {
        struct {
            int sample_rate;      // 采样率
            char session_id[64];  // 会话ID
        } hello;
        struct {
            char state[16];       // 状态: start, stop, detect
            char mode[16];        // 模式: auto, manual, realtime
            char text[128];       // 唤醒词文本
        } listen;
        struct {
            server_tts_state_t state;  // TTS状态
            char text[512];             // 文本内容
        } tts;
        struct {
            char text[512];             // 文本内容
        } stt;
        struct {
            char reason[32];      // 中止原因
        } abort;
        struct {
            char emotion[32];     // 情感类型
        } llm;
    } data;
} server_message_t;

/**
 * @brief 消息处理回调函数类型
 *
 * @param msg 消息结构体
 * @param audio_data 音频数据缓冲区 (如果是音频消息)
 * @param audio_len 音频数据长度
 * @return int 处理结果，0表示成功
 */
typedef int (*server_message_handler)(server_message_t *msg, const uint8_t *audio_data, size_t audio_len);

/**
 * @brief 初始化Xiaozhi服务器连接
 * 
 * @param device_id 设备MAC地址
 * @param client_id 设备UUID
 * @param handler 消息处理回调函数
 * @return int 0表示成功，非0表示失败
 */
int server_if_init(const char *device_id, const char *client_id, server_message_handler handler);

/**
 * @brief 连接到Xiaozhi服务器
 *
 * @return int 0表示成功，非0表示失败
 */
int server_if_connect(void);

/**
 * @brief 断开与Xiaozhi服务器的连接
 */
void server_if_disconnect(void);

/**
 * @brief 开始监听
 *
 * @param mode 监听模式
 * @return int 0表示成功，非0表示失败
 */
int server_if_start_listen(server_listen_mode_t mode);

/**
 * @brief 停止监听
 *
 * @return int 0表示成功，非0表示失败
 */
int server_if_stop_listen(void);

/**
 * @brief 发送唤醒词检测消息
 *
 * @param wake_word 唤醒词
 * @return int 0表示成功，非0表示失败
 */
int server_if_send_wake_word(const char *wake_word);

/**
 * @brief 发送中止消息
 *
 * @param reason 中止原因
 * @return int 0表示成功，非0表示失败
 */
int server_if_send_abort(const char *reason);

/**
 * @brief 发送音频数据到Xiaozhi服务器
 *
 * @param buf 音频数据缓冲区
 * @param len 音频数据长度
 * @return int 0表示成功，非0表示失败
 */
int server_if_send_audio(const uint8_t *buf, size_t len);

/**
 * @brief 检查与Xiaozhi服务器的连接状态
 *
 * @return int 1表示已连接，0表示未连接
 */
int server_if_is_connected(void);

/**
 * @brief 清理Xiaozhi服务器资源
 */
void server_if_deinit(void);

#endif /* __XIAOZHI_SERVER_H__ */
