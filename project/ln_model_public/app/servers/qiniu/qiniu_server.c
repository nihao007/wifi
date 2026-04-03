#include "FreeRTOS.h"
#include "ln_utils.h"
#include "net/websocket_yocop/include/librws.h"
#include "common.h"
#include "rws_socket.h"
#include "wifi.h"
#include "wifi_port.h"
#include "netif/ethernetif.h"
#include "wifi_manager.h"
#include "lwip/tcpip.h"
#include <mbedtls/base64.h>
#include <stdint.h>
#include "sntp_manager.h"
#include "board_info.h"
#include "cJSON.h"
#include "servers/server_interface.h"
#include "qiniu_server.h"
#include "configuration.h"
#include "common.h"
#include "mcp_server.h"
#include "audio/audio_stream.h"


#define LOG_TAG     "[QN]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

static char *g_header_buf = NULL;
static rws_socket _socket = NULL;
static OS_Thread_t g_ser_task_thread;
static OS_Queue_t q_message;

typedef enum server_event {
    SERVER_EVENT_SYS_TIME_UPDATE,
    SERVER_EVENT_WS_CONNECTING,
    SERVER_EVENT_WS_CONNECTED,
    SERVER_EVENT_WS_DISCONNECTED,
    SERVER_EVENT_AIN_START,
    SERVER_EVENT_AIN_MID,
    SERVER_EVENT_AIN_STOP,
    SERVER_EVENT_SEND,
    SERVER_EVENT_VAD_BOS,
    SERVER_EVENT_VAD_EOS,
    SERVER_EVENT_VAD_SILENCE,
} server_event_t;

typedef struct server_message {
    server_event_t event;
    uint8_t *data;
    uint16_t size;
} server_message_t;

typedef enum server_indicator {
    SERVER_INDICATOR_START,
    SERVER_INDICATOR_MIDDLE,
    SERVER_INDICATOR_STOP,
} server_indicator_t;

typedef struct url_parts {
    char scheme[16];
    char host[50];
    char path[20];
} url_parts_t;

static void (*_on_connected)(bool connected) = NULL;
static void (*_on_active)(bool active) = NULL;
static void (*_on_transmit_done)(bool succ) = NULL;
static int  (*_on_incoming_audio)(audio_container_t) = NULL;
static int  (*_on_incoming_abort)(void) = NULL;

static bool is_conn;

int _parse_websocket_url(const char* url, url_parts_t* parts)
{
    if (!url || !parts) {
        return -1; // 无效参数
    }

    // 初始化结构体
    memset(parts, 0, sizeof(url_parts_t));

    const char* ptr = url;

    // 1. 提取scheme (ws:// 或 wss://)
    const char* scheme_end = strstr(ptr, "://");
    if (!scheme_end) {
        return -1; // 没有找到scheme分隔符
    }

    size_t scheme_len = scheme_end - ptr;
    if (scheme_len >= sizeof(parts->scheme)) {
        return -1; // scheme太长
    }

    strncpy(parts->scheme, ptr, scheme_len);
    parts->scheme[scheme_len] = '\0';

    // 移动指针到host开始位置
    ptr = scheme_end + 3;

    // 2. 提取host (直到第一个'/'或字符串结束)
    const char* host_end = strchr(ptr, '/');
    if (!host_end) {
        // 没有path部分，整个剩余部分都是host
        size_t host_len = strlen(ptr);
        if (host_len >= sizeof(parts->host)) {
            return -1; // host太长
        }
        strcpy(parts->host, ptr);
        strcpy(parts->path, "/"); // 默认路径
        return 0;
    }

    size_t host_len = host_end - ptr;
    if (host_len >= sizeof(parts->host)) {
        return -1; // host太长
    }

    strncpy(parts->host, ptr, host_len);
    parts->host[host_len] = '\0';

    // 3. 提取path (从第一个'/'开始到字符串结束)
    size_t path_len = strlen(host_end);
    if (path_len >= sizeof(parts->path)) {
        return -1; // path太长
    }

    strcpy(parts->path, host_end);

    return 0; // 成功
}

static void _on_sntp_time_update(void)
{
    server_message_t msg = { .event = SERVER_EVENT_SYS_TIME_UPDATE, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);
}

static inline uint16_t _le2be_u16(uint16_t le)
{
    return ((le & 0xFF) << 8) | ((le >> 8));
}

static inline bool server_is_connected(void)
{
    return (_socket && rws_socket_is_connected(_socket));
}

typedef enum {
    MSG_TYPE_MCP,
    MSG_TYPE_STT,
    MSG_TYPE_TTS,
    MSG_TYPE_LLM,
    MSG_TYPE_HELLO,
    MSG_TYPE_UNKNOWN
} msg_type_t;

static msg_type_t _get_message_type(const char *type_str)
{
    if (!type_str) return MSG_TYPE_UNKNOWN;

    static const struct {
        const char *name;
        msg_type_t type;
    } type_map[] = {
        {"mcp", MSG_TYPE_MCP},
        {"stt", MSG_TYPE_STT},
        {"tts", MSG_TYPE_TTS},
        {"llm", MSG_TYPE_LLM},
        {"hello", MSG_TYPE_HELLO}
    };

    for (size_t i = 0; i < sizeof(type_map) / sizeof(type_map[0]); i++) {
        if (strcmp(type_str, type_map[i].name) == 0) {
            return type_map[i].type;
        }
    }
    return MSG_TYPE_UNKNOWN;
}

static int _handle_stt_message(cJSON *json)
{
    cJSON *text = cJSON_GetObjectItem(json, "text");
    if (!text || !cJSON_IsString(text)) {
        LOG(LOG_LVL_ERROR, "[QN] stt missing text\r\n");
        return -1;
    }

    const char *text_str = text->valuestring;
    LOG(LOG_LVL_INFO, "[QN] sst_text:%s\r\n", text_str);
    return 0;
}

static int _handle_tts_message(cJSON *json)
{
    cJSON *state = cJSON_GetObjectItem(json, "state");
    if (!state || !cJSON_IsString(state)) {
        LOG(LOG_LVL_ERROR, "[QN] tts missing state\r\n");
        return -1;
    }

    const char *state_str = state->valuestring;
    LOG(LOG_LVL_INFO, "[QN] tts_state:%s\r\n", state_str);


    // 播放停止状态
    if (strcmp(state_str, "stop") == 0) {
        cJSON *is_aborted = cJSON_GetObjectItem(json, "is_aborted");
        if (!is_aborted || !cJSON_IsBool(is_aborted)) {
            LOG(LOG_LVL_ERROR, "[QN] tts missing is_aborted\r\n");
            return -1;
        }

        bool is_aborted_bool = cJSON_IsTrue(is_aborted);
        LOG(LOG_LVL_INFO, "[QN] is_aborted:%d\r\n", is_aborted_bool);

        // 是否中断播放 //默认会清空队列
        if (!is_aborted_bool) {
            // 等待播放完成
            while (!audio_stream_is_empty()) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        }else{
            audio_stream_clear(); //中断播放，清空队列
        }
    }



    // 处理可选的text字段
    cJSON *text = cJSON_GetObjectItem(json, "text");
    if (text && cJSON_IsString(text)) {
        const char *text_str = text->valuestring;
        LOG(LOG_LVL_INFO, "[QN] tts_text:%s\r\n", text_str);
    }

    return 0;
}

static int _handle_llm_message(cJSON *json)
{
    cJSON *text = cJSON_GetObjectItem(json, "text");
    if (!text || !cJSON_IsString(text)) {
        LOG(LOG_LVL_ERROR, "[QN] llm missing text\r\n");
        return -1;
    }

    cJSON *emotion = cJSON_GetObjectItem(json, "emotion");
    if (!emotion || !cJSON_IsString(emotion)) {
        LOG(LOG_LVL_ERROR, "[QN] llm missing emotion\r\n");
        return -1;
    }

    const char *text_str = text->valuestring;
    const char *emotion_str = emotion->valuestring;

    LOG(LOG_LVL_INFO, "[QN] llm_text:%s\r\n", text_str);
    LOG(LOG_LVL_INFO, "[QN] emotion:%s\r\n", emotion_str);

    return 0;
}

static int _parse_json_msg(const char *json_str)
{
    if (!json_str) {
        LOG(LOG_LVL_ERROR, "[QN] json_str is null\r\n");
        return -1;
    }

    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        LOG(LOG_LVL_ERROR, "[QN] Failed to parse JSON\r\n");
        return -1;
    }

    int result = 0;

    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (!type || !cJSON_IsString(type)) {
        LOG(LOG_LVL_ERROR, "[QN] Missing or invalid type field\r\n");
        result = -1;
        goto cleanup;
    }

    msg_type_t msg_type = _get_message_type(type->valuestring);

    switch (msg_type) {
        case MSG_TYPE_MCP:
            result = mcp_server_parse_json(json);
            break;

        case MSG_TYPE_STT:
            result = _handle_stt_message(json);
            break;

        case MSG_TYPE_TTS:
            result = _handle_tts_message(json);
            break;

        case MSG_TYPE_LLM:
            result = _handle_llm_message(json);
            break;

        case MSG_TYPE_HELLO:
            LOG(LOG_LVL_INFO, "[QN] Receive hello message.\r\n");
            break;

        case MSG_TYPE_UNKNOWN:
        default:
            LOG(LOG_LVL_WARN, "[QN] Unprocessed json message type: %s\r\n",
                type->valuestring);
            break;
    }

cleanup:
    cJSON_Delete(json);
    return result;
}

/* qiniu 云示例请求头，2026.04.02
// 构建websocket请求头
char extra_headers[1024];
sprintf(extra_headers, sizeof(extra_headers),
    "Pragma: no-cache\r\n"
    "Cache-Control: no-cache\r\n"
    "Authorization: Bearer %s\r\n"
    "Device-Id: %s\r\n"
    "Client-Id: %s\r\n"
    "Protocol-Version: 1",
    g_ws_token, MAC, UUID);
 */
static void _gen_qn_ws_header(char *buf, uint32_t buf_len,  char *ws_token, char *protocol_ver, char *device_id, char *client_id)
{
    snprintf(buf, buf_len,
            "Pragma: no-cache\r\n"
            "Cache-Control: no-cache\r\n"
            "Authorization: Bearer %s\r\n"
            "Device-Id: %s\r\n"
            "Client-Id: %s\r\n"
            "Protocol-Version: %s\r\n",
            ws_token, device_id, client_id, protocol_ver);
}

static inline rws_bool _socket_send_text(char *json_str)
{
    rws_bool ret = rws_socket_send_text(_socket, json_str);
    if (ret == rws_false)
        _on_transmit_done(false);
    else
        _on_transmit_done(true);

    return ret;
}

static int _send_json_hello_req(void)
{
    #define HELLO_STR "{\"type\":\"hello\",\"version\":1,\"transport\":\"websocket\", \"features\":{\"mcp\":true},\
    \"audio_params\":{\"format\":\"opus\",\"sample_rate\":%d,\"channels\":1,\"frame_duration\":%d,\"play_buffer_duration\":%d}}"

    const int json_len = 260; /* 增加缓冲区大小以容纳新参数 */
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[QN] [%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, HELLO_STR, AUDIO_SAMPLE_RATE, AUDIO_FRAME_DURATION, AUDIO_PLAY_BUFFER_DURATION); /* 基于缓冲区大小计算的播放时长(ms) */
    rws_bool ret = _socket_send_text(json_str);
    if (ret != rws_true) LOG(LOG_LVL_ERROR, "[QN] Failed to %s, %d\r\n", __func__, __LINE__);
    OS_Free(json_str);
    return ret;
}

static int _send_json_listen_start(char *session_id, const char *mode)
{
    #define LISTEN_START_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"start\",\"mode\":\"%s\"}"

    const int json_len = 84;
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[QN] [%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, LISTEN_START_STR, session_id, mode);
    rws_bool ret = _socket_send_text(json_str);
    if (ret != rws_true) LOG(LOG_LVL_ERROR, "[QN] Failed to %s, %d\r\n", __func__, __LINE__);
    OS_Free(json_str);
    return ret;
}

static int _send_json_listen_stop(char *session_id, const char *mode)
{
    LN_UNUSED(mode);

    #define LISTEN_STOP_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"stop\"}"

    const int json_len = 84;
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[QN] [%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, LISTEN_STOP_STR, session_id);
    rws_bool ret = _socket_send_text(json_str);
    if (ret != rws_true) LOG(LOG_LVL_ERROR, "[QN] Failed to %s, %d\r\n", __func__, __LINE__);
    OS_Free(json_str);
    return ret;
}

static int _send_json_abort(char *session_id, const char *reason)
{
    LOG(LOG_LVL_INFO, "[QN] %s:%s\r\n", __func__, reason);

    #define LISTEN_ABORT_STR "{\"session_id\":\"%s\",\"type\":\"abort\",\"reason\":\"%s\"}"

    const int json_len = 84;
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[QN] [%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, LISTEN_ABORT_STR, session_id, reason);
    // LOG(LOG_LVL_INFO, "[QN] [SEND]===>%s\r\n", json_str);
    rws_bool ret = _socket_send_text(json_str);
    if (ret != rws_true) LOG(LOG_LVL_ERROR, "[QN] Failed to %s, %d\r\n", __func__, __LINE__);
    OS_Free(json_str);
    return ret;
}

static int __attribute__((unused))  _send_json_detect(char *session_id, const char *kws)
{
    LOG(LOG_LVL_INFO, "[QN] %s:%s\r\n", __func__, kws);

    #define LISTEN_DETECT_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"detect\",\"text\":\"%s\"}"

    const int json_len = 84;
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[QN] [%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, LISTEN_DETECT_STR, session_id, kws);
    rws_bool ret = _socket_send_text(json_str);
    if (ret != rws_true) LOG(LOG_LVL_ERROR, "[QN] Failed to %s, %d\r\n", __func__, __LINE__);
    OS_Free(json_str);
    return ret;
}

static int _send_audio_bin_data(int type, const char *audio_data, int audio_data_size)
{
    LN_UNUSED(type);
    // LOG(LOG_LVL_INFO, "[QN] %s, type:%d, size:%d\r\n", __func__, type, audio_data_size);
    if (audio_data == NULL || audio_data_size == 0){
        return 0;
    }

    rws_bool ret = 0;
    ret = rws_socket_is_send_buffer_full(_socket, audio_data_size);
    if (ret == rws_true) {
        LOG(LOG_LVL_ERROR, "[QN] Failed, send buffer full check\r\n");
        _on_transmit_done(false);
        return ret;
    } else {
        _on_transmit_done(true);
    }

    ret = rws_socket_send_bin_start(_socket, "", 0);
    if (ret != rws_true) {
        LOG(LOG_LVL_ERROR, "[QN] Failed to send start\r\n");
    }

    ret = rws_socket_send_bin_continue(_socket, audio_data, audio_data_size);
    if (ret != rws_true) {
        LOG(LOG_LVL_ERROR, "[QN] Failed to send bin data\r\n");
    }

    ret = rws_socket_send_bin_finish(_socket, "", 0);
    if (ret != rws_true) {
        LOG(LOG_LVL_ERROR, "[QN] Failed to send finish\r\n");
    }

    return ret;
}

static void _on_ws_disconnected(rws_socket socket)
{
    // process error
    rws_error error = rws_socket_get_error(socket);
    if (error) {
        LOG(LOG_LVL_INFO, "[QN] Socket disconnect with error code: %i, %s\r\n",
                           rws_error_get_code(error), rws_error_get_description(error));
    }
    server_message_t msg = { .event = SERVER_EVENT_WS_DISCONNECTED, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);
}

static void _on_ws_connected(rws_socket socket)
{
    LN_UNUSED(socket);
    server_message_t msg = { .event = SERVER_EVENT_WS_CONNECTED, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);
}

static void _on_ws_received_text(rws_socket socket, const char *text, const unsigned int length, bool is_finished)
{
    LN_UNUSED(socket);
    LN_UNUSED(is_finished);
    LN_UNUSED(length);
#if 1
    char *message_str = OS_Malloc(length + 1);
    if (message_str) {
        strncpy(message_str, text, length);
        message_str[length] = '\0';
        LOG(LOG_LVL_INFO, "[QN] [RECV]===> %s\r\n", message_str);
        OS_Free(message_str);
    } else {
        LOG(LOG_LVL_ERROR, "[QN] [%s-%d] OS_Malloc failed\r\n", __func__,  __LINE__);
    }
#endif
    _parse_json_msg((const char *)text);
}

static void _on_ws_received_bin(rws_socket socket, const void *data, const unsigned int length, bool is_finished)
{
    LN_UNUSED(socket);
    LN_UNUSED(is_finished);
    unsigned int ret = 0;
    if (_on_incoming_audio) {
        audio_container_t container = {
            .data = (const char *)data,
            .size = length,
            .codec = "opus",
        };
        LOG_HEX("opus", 32, data, length);
        ret = _on_incoming_audio(container);
        if (ret != length) {
            LOG(LOG_LVL_ERROR, "[QN] Failed to process incoming audio, ret:%d, data_len:%d\r\n", ret, length);
        }
    }

    // LOG(LOG_LVL_INFO, "[QN] Socket recv bin: %d, ret:%d\r\n", length, ret);
}

int send_json_mcp_message_alloc(const char *payload, int max_alloc_size)
{
    char *json_str = OS_Malloc(max_alloc_size);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[QN] [%s-%d] OS_Malloc failed\r\n", __func__,  __LINE__);
    snprintf(json_str, max_alloc_size, "{\"session_id\":\"%s\",\"type\":\"mcp\",\"payload\":%s}", "", payload);
    // LOG(LOG_LVL_INFO, "[QN] [SEND]===>%s\r\n", json_str);
    rws_bool ret = _socket_send_text(json_str);
    if (ret != rws_true) LOG(LOG_LVL_ERROR, "[QN] Failed to %s, %d\r\n", __func__, __LINE__);
    OS_Free(json_str);
    return ret;
}

static int ws_create_socket(void)
{
    mcp_server_set_abort_speaking(_send_json_abort);
    mcp_server_init();

    _socket = rws_socket_create();
    if (NULL == _socket) {
        LOG(LOG_LVL_ERROR, "[QN] Failed to create socket\r\n");
        goto __EXIT;
    }

    uint32_t g_header_buf_len = 500;
    if (!g_header_buf) {
        g_header_buf = OS_Malloc(g_header_buf_len);
        LOG(LOG_LVL_INFO, "[QN] g_header_buf malloc %p\r\n", g_header_buf);
    }
    if (!g_header_buf) {
        LOG(LOG_LVL_ERROR, "[QN] Failed to malloc auth url\r\n");
        goto __EXIT;
    }

#if defined(CONFIG_LICENSE_ENABLE) && CONFIG_LICENSE_ENABLE
    url_parts_t parts;
    LOG(LOG_LVL_INFO, "[QN] url analyze: %s\r\n", CFG.websocket.url);
    if (_parse_websocket_url(CFG.websocket.url, &parts) == 0) {
        LOG(LOG_LVL_INFO, "Scheme: %s\r\n", parts.scheme);
        LOG(LOG_LVL_INFO, "Host: %s\r\n", parts.host);
        LOG(LOG_LVL_INFO, "Path: %s\r\n", parts.path);
    } else {
        LOG(LOG_LVL_ERROR, "[QN] Unable to resolve this URL: %s\n", parts.path);
    }
    _gen_qn_ws_header(g_header_buf, g_header_buf_len, CFG.websocket.token, SERVER_PROTOCOL_VERSION, get_device_id_str(), get_client_id_str());
    rws_socket_set_scheme(_socket, parts.scheme);
    rws_socket_set_host(_socket, parts.host);
    rws_socket_set_path(_socket, parts.path);
    rws_socket_set_port(_socket, SERVER_PORT);
    rws_socket_set_headers(_socket, (const char*)g_header_buf);
#else
    #define CONFIG_DEVICE_ID    "00:50:a5:8a:ca:bb"
    #define CONFIG_CLIENT_ID    "4ada7c7e-0010-9fc8-0001-38297d55a55a"
    _gen_qn_ws_header(g_header_buf, g_header_buf_len, SERVER_ACCESS_TOKEN, SERVER_PROTOCOL_VERSION, CONFIG_DEVICE_ID, CONFIG_CLIENT_ID);
    rws_socket_set_scheme(_socket, "ws");
    rws_socket_set_host(_socket, SERVER_HOST);
    rws_socket_set_path(_socket, SERVER_PATH);
    rws_socket_set_port(_socket, SERVER_PORT);
    rws_socket_set_headers(_socket, (const char*)g_header_buf);
    #undef CONFIG_DEVICE_ID
    #undef CONFIG_CLIENT_ID
#endif /* CONFIG_LICENSE_ENABLE */

    LOG(LOG_LVL_INFO, "[QN] header: %s\r\n", g_header_buf);

    /* Set socket callbacks */
    rws_socket_set_on_connected(_socket, _on_ws_connected);
    rws_socket_set_on_disconnected(_socket, _on_ws_disconnected);
    rws_socket_set_on_received_text(_socket, _on_ws_received_text);
    rws_socket_set_on_received_bin(_socket, _on_ws_received_bin);

    /* Connect socket */
    if (rws_socket_connect(_socket) != rws_true) {
        LOG(LOG_LVL_ERROR, "[QN] Failed to connect socket\r\n");
        if (g_header_buf) OS_Free(g_header_buf);
        goto __EXIT;
    }

    return 0;

__EXIT:
    if (_socket) rws_socket_delete(_socket);
    return -1;
}

void server_task_entry(void *params)
{
    LN_UNUSED(params);
    time_t           t;
    char             date[48] = {0};
    server_message_t msg;
    struct __PACKED opus_data
    {
        uint16_t size;
        uint8_t  data[80];
    } opus_data = {
        .size = sizeof(opus_data.data),
    };

    opus_data.size = _le2be_u16(opus_data.size);

    // 等待网络连接
    while (!netdev_got_ip()) {
        OS_MsDelay(1000);
        LOG(LOG_LVL_INFO, "[QN] Waiting for network connection...\r\n");
    }

    sntp_manager_on_time_update(_on_sntp_time_update);
    sntp_manager_init();
    // server_connect();   // note 屏蔽，在唤醒后再连接服务器

    while (1) {
        if (OS_OK != OS_QueueReceive(&q_message, &msg, OS_WAIT_FOREVER)) {
            LOG(LOG_LVL_ERROR, "[QN] Failed to receive message\r\n");
            continue;
        }

        LOG_D("============ [QN] Recv event: %d ================\r\n", msg.event);

        switch (msg.event) {
            case SERVER_EVENT_SYS_TIME_UPDATE:
            {
                time(&t);
                memset(date, 0, sizeof(date));
                snprintf(date, sizeof(date), "%s GMT", ctime(&t));
                LOG(LOG_LVL_INFO, "[QN] System date updated to: %s\r\n", date);
                if (_on_connected) _on_connected(true);
                break;
            }

            case SERVER_EVENT_AIN_START:
            {
                memset(opus_data.data, 0, sizeof(opus_data.data));
                LOG(LOG_LVL_INFO, "[QN] [I] [QN]------------------------------ Mic start ------------------------------\r\n");
                // _send_json_listen_start("", SERVER_LISTEN_MODE_REALTIME);

                break;
            }

            case SERVER_EVENT_AIN_STOP:
            {
                memset(opus_data.data, 0, sizeof(opus_data.data));
                LOG(LOG_LVL_INFO, "[QN] [I] [QN]------------------------------ Mic stop ------------------------------\r\n");
                // _send_json_listen_stop("", SERVER_LISTEN_MODE_REALTIME);
                break;
            }

            case SERVER_EVENT_AIN_MID:
            {
                // LOG(LOG_LVL_INFO, "[QN] Server event: AIN MID\r\n");
                memcpy(opus_data.data, msg.data, msg.size);
                _send_audio_bin_data(SERVER_INDICATOR_MIDDLE, (const char *)opus_data.data, msg.size);
                OS_Free(msg.data);
                break;
            }

            case SERVER_EVENT_WS_CONNECTING:
            {
                LOG(LOG_LVL_INFO, "[QN] Server event: CONNECTING\r\n");
                if (is_conn) break;
                is_conn = true;
                if (ws_create_socket() < 0) {
                    is_conn = false;
                    LOG(LOG_LVL_ERROR, "[QN] Failed to create socket\r\n");
                }
                break;
            }

            case SERVER_EVENT_WS_CONNECTED:
                LOG(LOG_LVL_INFO, "[QN] Server event: CONNECTED\r\n");
                if (g_header_buf) {
                    LOG(LOG_LVL_INFO, "[QN] g_header_buf free %p\r\n", g_header_buf);
                    OS_Free(g_header_buf); // 握手完成后释放
                    g_header_buf = NULL;
                }
                if (_on_active) _on_active(true);
                _send_json_hello_req();

                _send_json_listen_start("", SERVER_LISTEN_MODE_REALTIME);
                break;

            case SERVER_EVENT_WS_DISCONNECTED:
                LOG(LOG_LVL_INFO, "[QN] Server event: DISCONNECTED\r\n");
                is_conn = false;
                if (_socket) {
                    rws_socket_delete(_socket);
                    _socket = NULL;
                }
                if (_on_active) _on_active(false);
                break;

            default: break;
        }
    }
}

int server_init(void)
{
    static bool _inited = false;
    if (_inited) return 0;
    _inited = true;

    LN_ASSERT(OS_OK == OS_QueueCreate(&q_message, 24, sizeof(server_message_t)));
    LN_ASSERT(OS_OK == OS_ThreadCreate(&g_ser_task_thread
                        , "QN_Ser"
                        , server_task_entry
                        , NULL
                        , OS_PRIORITY_ABOVE_NORMAL
                        , 2*1024)
    );

    return 0;
}

int server_connect(void)
{
    server_message_t msg = { .event = SERVER_EVENT_WS_CONNECTING, };
    if (is_conn) {
        LOG_D("Session already creating");
        return 0;
    }
    if (server_is_connected()) return 0;
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_send_start_listening(void)
{
    server_message_t msg = { .event = SERVER_EVENT_AIN_START, };
    if (!server_is_connected()) server_connect();
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_send_audio(const uint8_t *data, uint16_t len)
{
    server_message_t msg = { .event = SERVER_EVENT_AIN_MID, .data = (uint8_t *)data, .size = len, };
    if (!server_is_connected()) server_connect();
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_send_stop_listening(void)
{
    server_message_t msg = { .event = SERVER_EVENT_AIN_STOP, };
    if (!server_is_connected()) server_connect();
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_disconnect(void)
{
    LOG(LOG_LVL_INFO, "[QN] server actively disconnect\r\n");
    server_message_t msg = { .event = SERVER_EVENT_WS_DISCONNECTED, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[QN] Queue message full: %d\r\n", __LINE__);

    return 0;
}

int server_send_abort_speaking(const char *reason)
{
    LN_UNUSED(reason);
    if (_on_incoming_abort) _on_incoming_abort();
    if (server_is_connected()) return _send_json_abort("", "wake_word_detected");
    else return 0;
}

void server_on_trigger_event(uint8_t *data, uint16_t size)
{
    if (!server_is_connected()) server_connect();
    if (size != sizeof(int)) {
        LOG(LOG_LVL_ERROR, "[QN] error, %s, %d\r\n", __func__, __LINE__);
        return;
    }
    int event_id = -1;
    memcpy(&event_id, data, size);
    mcp_server_wakeup_notification(event_id);

    if (data) OS_Free((void *)data);
}

const unsigned char *server_get_local_audio_data(void)
{
    return mcp_server_get_local_audio_data();
}

void server_on_connected(void (*cb)(bool connected)) { _on_connected = cb; }
void server_on_active(void (*cb)(bool active)) { _on_active = cb; }
void server_on_transmit_done(void (*cb)(bool succ)) { _on_transmit_done = cb; }
void server_on_incoming_audio(int (*cb)(audio_container_t)) { _on_incoming_audio = cb; }
void server_on_incoming_abort(int (*cb)(void)) { _on_incoming_abort = cb; }
void server_on_volume_changed(void (*cb)(int)) { mcp_server_set_volume_callback(cb); }
void server_on_play_local(int (*cb)(int)) { mcp_server_set_play_local_callback(cb); }
