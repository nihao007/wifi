#include "osal/osal.h"
#include "utils/debug/log.h"
#include "wifi.h"
#include "wifi_port.h"
#include "netif/ethernetif.h"
#include "wifi_manager.h"
#include "lwip/tcpip.h"
#include "lwip/apps/websocket_client.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "utils/debug/ln_assert.h"
#include "kernel/FreeRTOS_Adapter/freertos_thread.h"

/* Crypto and JSON */
#include "mbedtls/base64.h"
#include "cJSON.h"

#include "server.h"

/* cJSON helper macros */
#define cJSON_IsNumber(object) ((object) != NULL && ((object)->type & 0xFF) == cJSON_Number)
#define cJSON_IsString(object) ((object) != NULL && ((object)->type & 0xFF) == cJSON_String)

/* Define constants */
#define XIAOZHI_OFFICE_SERVER
/* Define constants */
#ifdef XIAOZHI_OFFICE_SERVER
#define SERVER_URL          "api.tenclass.net"
#define SERVER_PATH         "/xiaozhi/v1/"
#define SERVER_PORT         443  // WSS (WebSocket Secure)
#else
#define SERVER_URL          "192.168.108.103"
#define SERVER_PATH         "/"
#define SERVER_PORT         8000  // 修改为8000，非加密WebSocket
#endif
#define ACCESS_TOKEN        "test-token"
#define PROTOCOL_VERSION    "1"

#define TCP_CONNECTION_TIMEOUT 50    // 5秒超时 (50 * 100ms)
#define HELLO_RESPONSE_TIMEOUT 50    // 5秒超时 (50 * 100ms)

/* 集中管理配置和状态的结构体 */
typedef struct {
    wsock_state_t ws_state;
    int is_connected;
    int hello_received;
    char device_id[32];
    char client_id[64];
    char session_id[64];
    server_message_handler message_handler;
    int audio_seq;
    char *hello_message;
} xiaozhi_context_t;

/* 全局上下文对象，替代多个全局变量 */
static xiaozhi_context_t g_context = {
    .is_connected = 0,
    .hello_received = 0,
    .device_id = {0},
    .client_id = {0},
    .session_id = {0},
    .message_handler = NULL,
    .audio_seq = 0,
    .hello_message = NULL
};

int g_got_ip;

/* 等待 TCP 连接完全建立 */
static int wait_for_tcp_connection(void)
{
    int timeout = TCP_CONNECTION_TIMEOUT;

    while (g_context.ws_state.tcp_state != WS_TCP_CONNECTED) {
        OS_MsDelay(100);
        timeout--;

        if (timeout <= 0) {
            LOG(LOG_LVL_ERROR, "[XZ] TCP connection timeout\r\n");
            return 0; // 连接失败
        }
    }

    return 1; // 连接成功
}

/* 创建hello消息JSON字符串 */
static int generate_hello_message(void)
{
    cJSON *hello_json = cJSON_CreateObject();
    if (!hello_json) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to create hello JSON\r\n");
        return -1;
    }

    // 添加基本字段
    cJSON_AddStringToObject(hello_json, "type", "hello");
    cJSON_AddNumberToObject(hello_json, "version", 1);
    cJSON_AddStringToObject(hello_json, "transport", "websocket");

    // 添加音频参数
    cJSON *audio_params = cJSON_CreateObject();
    cJSON_AddStringToObject(audio_params, "format", "opus");
    cJSON_AddNumberToObject(audio_params, "sample_rate", 16000);
    cJSON_AddNumberToObject(audio_params, "channels", 1);
    cJSON_AddNumberToObject(audio_params, "frame_duration", 40);
    cJSON_AddItemToObject(hello_json, "audio_params", audio_params);

    // 转换为字符串并保存
    char *hello_str = cJSON_PrintUnformatted(hello_json);
    int hello_str_len = strlen(hello_str);
    g_context.hello_message = OS_Malloc(hello_str_len+1);
    strncpy(g_context.hello_message, hello_str, hello_str_len);
    g_context.hello_message[hello_str_len] = '\0';

    cJSON_Delete(hello_json);
    OS_Free(hello_str);

    LOG(LOG_LVL_INFO, "[XZ] hello message: %s\r\n", g_context.hello_message);
    return 0;
}

/* 发送Hello消息 */
static int send_hello_message(void)
{
    err_t err = wsock_write(&g_context.ws_state, g_context.hello_message,
                           strlen(g_context.hello_message), OPCODE_TEXT);

    return (err == ERR_OK) ? 0 : -1;
}

/* 解析服务器返回的Hello消息 */
static int parse_hello_response(const char *json_str)
{
    g_context.hello_received = 1;
    return 0;

    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to parse hello response\r\n");
        return -1;
    }

    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (!type || !cJSON_IsString(type) || strcmp(type->valuestring, "hello") != 0) {
        LOG(LOG_LVL_ERROR, "[XZ] Invalid hello response type\r\n");
        cJSON_Delete(json);
        return -1;
    }

    cJSON *transport = cJSON_GetObjectItem(json, "transport");
    if (!transport || !cJSON_IsString(transport) || strcmp(transport->valuestring, "websocket") != 0) {
        LOG(LOG_LVL_ERROR, "[XZ] Invalid transport in hello response\r\n");
        cJSON_Delete(json);
        return -1;
    }

    /* 创建hello消息结构体 */
    server_message_t hello_msg;
    memset(&hello_msg, 0, sizeof(hello_msg));
    hello_msg.type = SERVER_MSG_HELLO;

    /* 提取并存储session_id */
    cJSON *session_id = cJSON_GetObjectItem(json, "session_id");
    if (session_id && cJSON_IsString(session_id)) {
        strncpy(g_context.session_id, session_id->valuestring, sizeof(g_context.session_id) - 1);
        LOG(LOG_LVL_INFO, "[XZ] Server session ID: %s\r\n", g_context.session_id);

        /* 填充消息结构体 */
        strncpy(hello_msg.data.hello.session_id, session_id->valuestring,
                sizeof(hello_msg.data.hello.session_id) - 1);
    }

    /* 处理服务器的音频参数 */
    cJSON *audio_params = cJSON_GetObjectItem(json, "audio_params");
    if (audio_params) {
        cJSON *sample_rate = cJSON_GetObjectItem(audio_params, "sample_rate");
        if (sample_rate && cJSON_IsNumber(sample_rate)) {
            int server_sample_rate = sample_rate->valueint;
            LOG(LOG_LVL_INFO, "[XZ] Server sample rate: %d Hz\r\n", server_sample_rate);

            /* 填充消息结构体 */
            hello_msg.data.hello.sample_rate = server_sample_rate;

            /* 检查服务器的采样率是否与我们的不同 */
            if (server_sample_rate != 16000) {
                LOG(LOG_LVL_INFO, "[XZ] Server sample rate (%d Hz) differs from client (%d Hz)\r\n",
                    server_sample_rate, 16000);
                /* 注意：这里可以添加采样率转换逻辑，但目前我们只是记录差异 */
            }
        }

        cJSON *channels = cJSON_GetObjectItem(audio_params, "channels");
        if (channels && cJSON_IsNumber(channels)) {
            LOG(LOG_LVL_INFO, "[XZ] Server channels: %d\r\n", channels->valueint);
        }

        cJSON *format = cJSON_GetObjectItem(audio_params, "format");
        if (format && cJSON_IsString(format)) {
            LOG(LOG_LVL_INFO, "[XZ] Server audio format: %s\r\n", format->valuestring);
        }

        cJSON *frame_duration = cJSON_GetObjectItem(audio_params, "frame_duration");
        if (frame_duration && cJSON_IsNumber(frame_duration)) {
            LOG(LOG_LVL_INFO, "[XZ] Server frame duration: %d ms\r\n", frame_duration->valueint);
        }
    }

    /* 调用消息处理回调函数 */
    if (g_context.message_handler) {
        g_context.message_handler(&hello_msg, NULL, 0);
    }

    LOG(LOG_LVL_INFO, "[XZ] Hello response received and processed successfully\r\n");

    cJSON_Delete(json);
    return 0;
}

/* 解析TTS消息并填充消息结构 */
static int parse_tts_message(const char *json_str, server_message_t *msg)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to parse TTS message\r\n");
        return -1;
    }

    msg->type = SERVER_MSG_TTS;

    cJSON *state = cJSON_GetObjectItem(json, "state");
    if (state && cJSON_IsString(state)) {
        if (strcmp(state->valuestring, "start") == 0) {
            msg->data.tts.state = SERVER_TTS_START;
        } else if (strcmp(state->valuestring, "stop") == 0) {
            msg->data.tts.state = SERVER_TTS_STOP;
        } else if (strcmp(state->valuestring, "sentence_start") == 0) {
            msg->data.tts.state = SERVER_TTS_SENTENCE_START;

            cJSON *text = cJSON_GetObjectItem(json, "text");
            if (text && cJSON_IsString(text)) {
                strncpy(msg->data.tts.text, text->valuestring, sizeof(msg->data.tts.text) - 1);
            }
        }
    }

    cJSON_Delete(json);
    return 0;
}

/* 解析LLM消息并填充消息结构 */
static int parse_llm_message(const char *json_str, server_message_t *msg)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to parse LLM message\r\n");
        return -1;
    }

    msg->type = SERVER_MSG_LLM;

    cJSON *emotion = cJSON_GetObjectItem(json, "emotion");
    if (emotion && cJSON_IsString(emotion)) {
        strncpy(msg->data.llm.emotion, emotion->valuestring, sizeof(msg->data.llm.emotion) - 1);
    }

    cJSON_Delete(json);
    return 0;
}

/* 解析STT消息并填充消息结构 */
static int parse_stt_message(const char *json_str, server_message_t *msg)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to parse STT message\r\n");
        return -1;
    }

    msg->type = SERVER_MSG_STT;

    cJSON *text = cJSON_GetObjectItem(json, "text");
    if (text && cJSON_IsString(text)) {
        strncpy(msg->data.stt.text, text->valuestring, sizeof(msg->data.stt.text) - 1);
    }

    cJSON_Delete(json);
    return 0;
}

/* 根据消息类型调用对应的解析函数 */
static int parse_message_by_type(const char *json_str, const char *type, server_message_t *msg)
{
    if (strcmp(type, "tts") == 0) {
        return parse_tts_message(json_str, msg);
    } else if (strcmp(type, "stt") == 0) {
        return parse_stt_message(json_str, msg);
    } else if (strcmp(type, "llm") == 0) {
        return parse_llm_message(json_str, msg);
    }
    return -1; // 未知消息类型
}

/* 处理连接关闭事件 */
static void handle_connection_close(void)
{
    g_context.is_connected = 0;
    g_context.hello_received = 0;
    g_context.ws_state.wsclose_rcvd = 1;

    // 通知应用层连接已断开
    if (g_context.message_handler) {
        server_message_t msg;
        msg.type = SERVER_MSG_DISCONNECTED;
        g_context.message_handler(&msg, NULL, 0);
    }
}

/* 处理收到的二进制消息 */
static void handle_binary_message(const char *buf, size_t len)
{
    if (g_context.message_handler) {
        server_message_t msg;
        msg.type = SERVER_MSG_AUDIO;
        g_context.message_handler(&msg, (const uint8_t *)buf, len);
    }
}

/* 处理收到的文本消息 */
static void handle_text_message(const char *buf)
{
    cJSON *json = cJSON_Parse(buf);
    if (!json) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to parse JSON message: %s\r\n", cJSON_GetErrorPtr());
        return;
    }

    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (!type || !cJSON_IsString(type)) {
        LOG(LOG_LVL_ERROR, "[XZ] Missing or invalid message type\r\n");
        cJSON_Delete(json);
        return;
    }

    // 处理不同类型的消息
    if (strcmp(type->valuestring, "hello") == 0) {
        parse_hello_response(buf);
    } else if (g_context.message_handler) {
        server_message_t msg;
        if (parse_message_by_type(buf, type->valuestring, &msg) == 0) {
            g_context.message_handler(&msg, NULL, 0);
        } else {
            LOG(LOG_LVL_INFO, "[XZ] Unknown message type: %s\r\n", type->valuestring);
        }
    }

    cJSON_Delete(json);
}

/* WebSocket消息处理函数 */
static err_t handle_ws_message(char *buf, size_t len, uint8_t opcode)
{
    // 检查是否是服务器关闭连接的消息
    if (opcode == OPCODE_CLOSE) {
        LOG(LOG_LVL_ERROR, "[XZ] Received CLOSE from the websocket server\r\n");
        handle_connection_close();
        return ERR_OK;
    }

    if (!buf || len == 0) {
        LOG(LOG_LVL_ERROR, "[XZ] Empty message received\r\n");
        return ERR_OK;
    }

    // 根据消息类型处理
    if (opcode == OPCODE_BINARY) {
        handle_binary_message(buf, len);
    } else if (opcode == OPCODE_TEXT) {
        handle_text_message(buf);
    }

    return ERR_OK;
}

/* 等待网络连接 */
static int wait_for_network_connection(void)
{
    while (!netdev_got_ip()) {
        OS_MsDelay(1000);
        LOG(LOG_LVL_INFO, "[XZ] Waiting for network connection...\r\n");
    }
    return 0;
}

/* 等待Hello响应 */
static int wait_for_hello_response(void)
{
    int timeout = HELLO_RESPONSE_TIMEOUT;
    while (!g_context.hello_received && timeout > 0) {
        OS_MsDelay(100);
        timeout--;
    }

    if (!g_context.hello_received) {
        LOG(LOG_LVL_ERROR, "[XZ] Timeout waiting for hello response\r\n");
        return -1;
    }
    return 0;
}

/* 创建并发送JSON消息 */
static int send_json_message(const char *type, const char *state, const char *additional_key, const char *additional_value)
{
    if (!g_context.is_connected) {
        LOG(LOG_LVL_ERROR, "[XZ] Not connected to Xiaozhi server\r\n");
        return -1;
    }

    cJSON *json = cJSON_CreateObject();

    if (g_context.session_id[0] != '\0') {
        cJSON_AddStringToObject(json, "session_id", g_context.session_id);
    }

    cJSON_AddStringToObject(json, "type", type);

    if (state) {
        cJSON_AddStringToObject(json, "state", state);
    }

    if (additional_key && additional_value) {
        cJSON_AddStringToObject(json, additional_key, additional_value);
    }

    char *json_str = cJSON_PrintUnformatted(json);
    LOG(LOG_LVL_INFO, "[XZ] Sending message: %s\r\n", json_str);

    err_t err = wsock_write(&g_context.ws_state, json_str, strlen(json_str), OPCODE_TEXT);

    cJSON_Delete(json);
    OS_Free(json_str);

    if (err != ERR_OK) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to send message: %d\r\n", err);
        return -1;
    }

    return 0;
}

/* 初始化Xiaozhi服务器连接 */
int server_init(const char *device_id, const char *client_id, server_message_handler handler)
{
    /* 保存设备ID和客户端ID */
    if (device_id) {
        strncpy(g_context.device_id, device_id, sizeof(g_context.device_id) - 1);
    } else {
        strncpy(g_context.device_id, "unknown", sizeof(g_context.device_id) - 1);
    }

    if (client_id) {
        strncpy(g_context.client_id, client_id, sizeof(g_context.client_id) - 1);
    } else {
        strncpy(g_context.client_id, "unknown", sizeof(g_context.client_id) - 1);
    }

    /* 保存消息处理回调函数 */
    g_context.message_handler = handler;

    generate_hello_message();

    /* 等待网络连接 */
    // wait_for_network_connection();

    return 0;
}

/* 连接到Xiaozhi服务器 */
int server_connect(void)
{
    err_t err;

    /* 等待网络连接 */
    // wait_for_network_connection();
    if (!g_got_ip) return -1;

    /* 初始化WebSocket */
#ifdef XIAOZHI_OFFICE_SERVER
    err = wsock_init(&g_context.ws_state, 1, 1, handle_ws_message);  // 启用 SSL
#else
    err = wsock_init(&g_context.ws_state, 0, 0, handle_ws_message);  // 禁用 SSL
#endif

    if (err != ERR_OK) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to initialize WebSocket: %d\r\n", err);
        return -1;
    }

    /* 准备多个头部 */
    wsock_header_t headers[] = {
        {"Authorization", "Bearer test-token"},
        {"Protocol-Version", PROTOCOL_VERSION},
        {"Device-Id", g_context.device_id},
        {"Client-Id", g_context.client_id}
    };

    /* 连接到WebSocket服务器 */
    err = wsock_connect_with_headers(&g_context.ws_state, SERVER_URL, SERVER_PATH, SERVER_PORT,
                                   NULL, NULL, headers, sizeof(headers) / sizeof(headers[0]));

    if (err != ERR_OK) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to connect to WebSocket server: %d\r\n", err);
        return -1;
    }

    /* 等待TCP连接完全建立 */
    if (!wait_for_tcp_connection()) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to establish TCP connection\r\n");
        wsock_close(&g_context.ws_state, WSOCK_RESULT_LOCAL_ABORT, ERR_ABRT);
        return -1;
    }

    g_context.is_connected = 1;

    /* 发送Hello消息并等待回复 */
    g_context.hello_received = 0;  // 重置 hello 接收标志

    if (send_hello_message() != 0) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to send hello message\r\n");
        wsock_close(&g_context.ws_state, WSOCK_RESULT_LOCAL_ABORT, ERR_ABRT);
        g_context.is_connected = 0;
        return -1;
    }

    // 等待服务器回复 hello 消息
    if (wait_for_hello_response() != 0) {
        wsock_close(&g_context.ws_state, WSOCK_RESULT_LOCAL_ABORT, ERR_ABRT);
        g_context.is_connected = 0;
        return -1;
    }

    return 0;
}

/* 断开与Xiaozhi服务器的连接 */
void server_disconnect(void)
{
    if (g_context.is_connected) {
        wsock_close(&g_context.ws_state, WSOCK_RESULT_LOCAL_ABORT, ERR_ABRT);
        g_context.is_connected = 0;
        g_context.hello_received = 0;
    }
}

/* 开始监听 */
int server_start_listen(server_listen_mode_t mode)
{
    const char *mode_str;

    switch (mode) {
        case SERVER_LISTEN_AUTO:
            mode_str = "auto";
            break;
        case SERVER_LISTEN_MANUAL:
            mode_str = "manual";
            break;
        case SERVER_LISTEN_REALTIME:
            mode_str = "realtime";
            break;
        default:
            mode_str = "auto";
            break;
    }

    return send_json_message("listen", "start", "mode", mode_str);
}

/* 停止监听 */
int server_stop_listen(void)
{
    return send_json_message("listen", "stop", NULL, NULL);
}

/* 发送唤醒词检测消息 */
int server_send_wake_word(const char *wake_word)
{
    return send_json_message("listen", "detect", "text", wake_word ? wake_word : "");
}

/* 发送中止消息 */
int server_send_abort(const char *reason)
{
    return send_json_message("abort", NULL, "reason", reason);
}

/* 发送音频数据到Xiaozhi服务器 */
int server_send_audio(const uint8_t *buf, size_t len)
{
    if (!server_is_connected()) {
        if (server_connect() != 0) {
            LOG(LOG_LVL_ERROR, "[XZ] Failed to connect to Xiaozhi server\r\n");
            return -1;
        }
        LOG(LOG_LVL_INFO, "[XZ] Start listening\r\n");
        server_start_listen(SERVER_LISTEN_AUTO);
    }

    if (!g_context.is_connected || g_context.ws_state.tcp_state != WS_TCP_CONNECTED) {
        LOG(LOG_LVL_ERROR, "[XZ] WebSocket not connected, cannot send audio, connect_state: %d\r\n",
            g_context.ws_state.tcp_state);
        return -1;
    }

    if (!buf) {
        LOG(LOG_LVL_ERROR, "[XZ] Invalid audio data buffer\r\n");
        return -1;
    }

    err_t err = wsock_write(&g_context.ws_state, (const char *)buf, len, OPCODE_BINARY);
    if (err != ERR_OK) {
        LOG(LOG_LVL_INFO, "[XZ] Failed to send audio frame: %d\r\n", err);
        return -1;
    }

    return 0;
}

/* 检查与Xiaozhi服务器的连接状态 */
int server_is_connected(void)
{
    return g_context.is_connected && (g_context.ws_state.tcp_state == WS_TCP_CONNECTED);
}

/* 清理Xiaozhi服务器资源 */
void server_deinit(void)
{
    // 断开连接并清理资源
    server_disconnect();
    if (g_context.hello_message) {
        OS_Free(g_context.hello_message);
        g_context.hello_message = NULL;
    }
    LOG(LOG_LVL_INFO, "[XZ] Xiaozhi WebSocket client deinitialized\r\n");
}
