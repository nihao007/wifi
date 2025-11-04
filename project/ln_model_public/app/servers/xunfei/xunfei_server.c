#include "net/websocket_yocop/include/librws.h"
#include "common.h"
#include "wifi.h"
#include "wifi_port.h"
#include "netif/ethernetif.h"
#include "wifi_manager.h"
#include "lwip/tcpip.h"
#include <mbedtls/base64.h>
#include "assemble_auth.h"
#include "sntp_manager.h"
#include "cJSON.h"
#include "servers/server_interface.h"

#define LOG_TAG     "[XF]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

static rws_socket _socket = NULL;
static OS_Thread_t g_ser_task_thread;
static OS_Queue_t q_message;

typedef enum server_event
{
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
}
server_event_t;

typedef struct
{
    server_event_t event;
    uint8_t *data;
    uint16_t size;
}
server_message_t;

typedef enum server_indicator
{
    SERVER_INDICATOR_START,
    SERVER_INDICATOR_MIDDLE,
    SERVER_INDICATOR_STOP,
}
server_indicator_t;

static void (*_on_connected)(bool connected) = NULL;
static void (*_on_active)(bool active) = NULL;
static int  (*_on_incoming_audio)(audio_container_t) = NULL;

static int stmid = -1;
static bool is_conn;
static uint8_t data_dec[1024 + 128];

static void _on_sntp_time_update(void)
{
    server_message_t msg = { .event = SERVER_EVENT_SYS_TIME_UPDATE, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
}

static inline uint16_t _le2be_u16(uint16_t le)
{
    return ((le & 0xFF) << 8) | ((le >> 8));
}

static cJSON* cJSON_GetNestedItem(cJSON *json, const char **keys, int num_keys)
{
    cJSON *current = json;

    LN_ASSERT(current);
    LN_ASSERT(keys);
    LN_ASSERT(num_keys > 0);

    for (int i = 0; i < num_keys; ++i) {
        if (!current || !cJSON_IsObject(current)) return NULL;
        current = cJSON_GetObjectItem(current, keys[i]);
    }
    return current;
}

#define XF_AUTH_HOST "aiui.xf-yun.com"
#define XF_AUTH_PATH "/v3/aiint/sos"
#define XF_AUTH_SCENE "main_box"
#define XF_AUTH_APP_ID "ba0b4d26"
#define XF_AUTH_APP_KEY "47cde38909e48fdcad9650c70ff49ae9"
#define XF_AUTH_APP_SECRET "NmUzM2ZjZDJiNDNiMGNjOGFkMGVhOWIy"

#define XF_JSON_TEMPLATE \
"{\"header\":{"\
    "\"appid\":\"%s\","\
    "\"sn\":\"youtestuid\","\
    "\"status\":%d,"\
    "\"stmid\":\"%d\","\
    "\"scene\":\"%s\","\
    "\"msc.lat\":19.65309164062,"\
    "\"msc.lng\":109.259056086,"\
    "\"ver_type\":\"test_demo\","\
    "\"os_sys\":\"android\","\
    "\"interact_mode\":\"continuous_vad\""\
    "},"\
    "\"parameter\":{"\
        "\"iat\":{"\
            "\"iat\":{"\
                "\"encoding\":\"utf8\","\
                "\"compress\":\"raw\","\
                "\"format\":\"json\""\
            "}"\
        "},"\
        "\"nlp\":{"\
            "\"nlp\":{"\
                "\"encoding\":\"utf8\","\
                "\"compress\":\"raw\","\
                "\"format\":\"json\""\
            "},"\
            "\"new_session\":\"global\""\
        "},"\
        "\"tts\":{"\
            "\"vcn\":\"x5_lingxiaoyue_flow\","\
            "\"speed\":50,"\
            "\"volume\":50,"\
            "\"pitch\":50,"\
            "\"tts\":{"\
                "\"encoding\":\"opus-wb\","\
                "\"sample_rate\":16000,"\
                "\"channels\":1,"\
                "\"bit_depth\":16,"\
                "\"frame_size\":0,"\
                "\"flow_ctrl_start\":4000,"\
                "\"flow_ctrl_interval\":400,"\
                "\"flow_ctrl_size\":400,"\
                "\"flow_ctrl_mode\":\"duration\""\
            "}"\
        "}"\
    "},"\
    "\"payload\":{"\
        "\"audio\":{"\
            "\"status\":%d,"\
            "\"audio\":\"%s\","\
            "\"encoding\":\"opus-wb\","\
            "\"sample_rate\":16000,"\
            "\"channels\":1,"\
            "\"bit_depth\":16,"\
            "\"frame_size\":42"\
        "}"\
    "}"\
"}"

#define XF_JSON_TEMPLATE_SIMPLE \
"{\"header\":{"\
    "\"appid\":\"%s\","\
    "\"sn\":\"youtestuid\","\
    "\"status\":%d,"\
    "\"stmid\":\"%d\","\
    "\"scene\":\"%s\","\
    "\"interact_mode\":\"continuous_vad\""\
    "},"\
    "\"payload\":{"\
        "\"audio\":{"\
            "\"audio\":\"%s\","\
            "\"status\":%d,"\
            "\"frame_size\":42,"\
            "\"encoding\":\"opus-wb\","\
            "\"sample_rate\":16000,"\
            "\"channels\":1,"\
            "\"bit_depth\":16"\
        "}"\
    "}"\
"}"

static int _send_data(server_indicator_t s_indi, server_indicator_t a_indi, const char *content_b64)
{
    const int len = 2048 + strlen(content_b64);
    int ret = 0;
    char *json = OS_Malloc(len);
    if (!json) return -1;
    memset(json, 0, len);
    switch (a_indi)
    {
        case SERVER_INDICATOR_START:
            snprintf(json, len, XF_JSON_TEMPLATE, XF_AUTH_APP_ID, s_indi, stmid, XF_AUTH_SCENE, 0, content_b64);
            break;
        case SERVER_INDICATOR_STOP:
            snprintf(json, len, XF_JSON_TEMPLATE_SIMPLE, XF_AUTH_APP_ID, s_indi, stmid, XF_AUTH_SCENE, content_b64, 2);
            break;
        case SERVER_INDICATOR_MIDDLE:
            snprintf(json, len, XF_JSON_TEMPLATE_SIMPLE, XF_AUTH_APP_ID, s_indi, stmid, XF_AUTH_SCENE, content_b64, 1);
            break;
        default:
            break;
    }
    // LOG(LOG_LVL_INFO, "[XF] Sending data: %s\r\n", json);
    ret = rws_socket_send_text(_socket, json);
    if (ret < 0) LOG(LOG_LVL_ERROR, "[XF] Failed to send data: %d\r\n", ret);
    OS_Free(json);
    return ret;
}

static void _on_ws_disconnected(rws_socket socket)
{
    // process error
    rws_error error = rws_socket_get_error(socket);
    if (error)
    {
        LOG(LOG_LVL_INFO, "[XF] Socket disconnect with error code: %i, %s\r\n", rws_error_get_code(error),
            rws_error_get_description(error));
    }
    server_message_t msg = { .event = SERVER_EVENT_WS_DISCONNECTED, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
}

static void _on_ws_connected(rws_socket socket)
{
    LN_UNUSED(socket);
    server_message_t msg = { .event = SERVER_EVENT_WS_CONNECTED, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
}

static void _on_ws_received_text(rws_socket socket, const char *text, const unsigned int length, bool is_finished)
{
    LN_UNUSED(socket);
    LN_UNUSED(is_finished);
    LOG(LOG_LVL_INFO, "[XF] Socket recv text: %.*s\r\n", length, text);
}

static void _on_ws_received_node_decode(cJSON *node, int is_audio)
{
    size_t olen = 0;

    LN_ASSERT(node);

    memset(data_dec, 0, sizeof(data_dec));
    int ret = mbedtls_base64_decode(data_dec, sizeof(data_dec), &olen, (const unsigned char *)(node->valuestring), strlen(node->valuestring));
    if (ret < 0)
    {
        LOG_E("Mbedtls base64dec failed, ret: %d, olen: %d", ret, olen);
        return;
    }

    if (is_audio && _on_incoming_audio) {
        /* 2B-40B */
        audio_container_t container =
        {
            .data = (const char *)data_dec,
            .size = olen,
            .frame_off = 2,
            .frame_size = 42,
            .is_stream = 1,
            .codec = "opus",
        };
        LOG_HEX("opus", 32, data_dec, olen);
        _on_incoming_audio(container);
    }
    else if (strstr((const char *)data_dec, "Eos")) {
        server_message_t msg = { .event = SERVER_EVENT_VAD_EOS, };
        if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
    }
}

static void _on_ws_received_bin(rws_socket socket, const void *data, const unsigned int length, bool is_finished)
{
    LN_UNUSED(socket);
    LN_UNUSED(length);
    LN_UNUSED(is_finished);

    cJSON *json = cJSON_Parse((char *)data);
    if (!json) RETURN_LOG(LOG_LVL_ERROR, , "[XF] Failed to parse json\r\n");

    {
        const char *keys_payload_event_text[] = {"payload", "event", "text"};
        cJSON *text = cJSON_GetNestedItem(json, keys_payload_event_text, 3);
        if (text && cJSON_IsString(text)) {
            _on_ws_received_node_decode(text, 0);
            goto __EXIT;
        }
    }

    {
        const char *keys_payload_event_text[] = {"payload", "iat", "text"};
        cJSON *text = cJSON_GetNestedItem(json, keys_payload_event_text, 3);
        if (text && cJSON_IsString(text)) {
            _on_ws_received_node_decode(text, 0);
            goto __EXIT;
        }
    }

    {
        const char *keys_payload_tts_audio[] = {"payload", "tts", "audio"};
        cJSON *audio = cJSON_GetNestedItem(json, keys_payload_tts_audio, 3);
        if (audio && cJSON_IsString(audio)) {
            LOG_D("audio: %.*s", strlen(audio->valuestring), (char *)audio->valuestring);
            _on_ws_received_node_decode(audio, 1);
            goto __EXIT;
        }
    }

    // LOG(LOG_LVL_INFO, "[XF] Socket recv bin: %.*s\r\n", length, (char *)data);

__EXIT:
    cJSON_Delete(json);
}

static int ws_create_socket(const char *date)
{
    _socket = rws_socket_create();
    if (NULL == _socket) {
        LOG(LOG_LVL_ERROR, "[XF] Failed to create socket\r\n");
        goto __EXIT;
    }

    char *auth_url = assemble_auth_url(XF_AUTH_HOST
                        , XF_AUTH_PATH
                        , date
                        , "GET"
                        , XF_AUTH_APP_KEY
                        , XF_AUTH_APP_SECRET
    );

    if (!auth_url) {
        LOG(LOG_LVL_ERROR, "[XF] Failed to create auth url\r\n");
        goto __EXIT;
    }
    LOG(LOG_LVL_INFO, "[XF] auth_url: %s\r\n", auth_url);

    rws_socket_set_headers(_socket, "");
    rws_socket_set_scheme(_socket, "wss");
    rws_socket_set_host(_socket, XF_AUTH_HOST);
    rws_socket_set_port(_socket, 443);
    rws_socket_set_path(_socket, auth_url);
    OS_Free(auth_url);

    /* Set socket callbacks */
    rws_socket_set_on_disconnected(_socket, _on_ws_disconnected);
    rws_socket_set_on_connected(_socket, _on_ws_connected);
    rws_socket_set_on_received_text(_socket, _on_ws_received_text);
    rws_socket_set_on_received_bin(_socket, _on_ws_received_bin);
    rws_socket_connect(_socket);

    return 0;

__EXIT:
    if (_socket) rws_socket_delete(_socket);
    if (auth_url) OS_Free(auth_url);
    return -1;
}

void server_task_entry(void *params)
{
    LN_UNUSED(params);
    char date[48] = {0};
    size_t olen;
    static uint8_t content_b64[256] = {0};
    struct __PACKED opus_data
    {
        uint16_t size;
        uint8_t data[80];
    }
    opus_data = { .size = sizeof(opus_data.data), };
    time_t t;
    server_message_t msg;

    opus_data.size = _le2be_u16(opus_data.size);

    // 等待网络连接
    while (!netdev_got_ip())
    {
        OS_MsDelay(1000);
        LOG(LOG_LVL_INFO, "[XF] Waiting for network connection...\r\n");
    }

    sntp_manager_on_time_update(_on_sntp_time_update);
    sntp_manager_init();

    while (1)
    {
        if (OS_OK != OS_QueueReceive(&q_message, &msg, OS_WAIT_FOREVER))
        {
            LOG(LOG_LVL_ERROR, "[XF] Failed to receive message\r\n");
            continue;
        }

        LOG_D("Recv event: %d", msg.event);

        switch (msg.event)
        {
            case SERVER_EVENT_SYS_TIME_UPDATE:
                time(&t);
                memset(date, 0, sizeof(date));
                snprintf(date, sizeof(date), "%s GMT",ctime(&t));
                LOG(LOG_LVL_INFO, "[XF] System date updated to: %s\r\n", date);
                if (_on_connected) _on_connected(true);
                break;

            case SERVER_EVENT_AIN_START:
            {
                static server_indicator_t sid = SERVER_INDICATOR_START;
                if (stmid < 0) stmid = 0;
                else stmid++;
                memset(opus_data.data, 0, sizeof(opus_data.data));
                mbedtls_base64_encode(content_b64, sizeof(content_b64), &olen, (const unsigned char *)&opus_data, sizeof(opus_data));
                _send_data(sid, SERVER_INDICATOR_START, (const char *)content_b64);
                LOG(LOG_LVL_INFO, "[XF] Server event: AIN START\r\n");
                if (sid == SERVER_INDICATOR_START) sid = SERVER_INDICATOR_MIDDLE;
                break;
            }

            case SERVER_EVENT_AIN_STOP:
            {
                memset(opus_data.data, 0, sizeof(opus_data.data));
                mbedtls_base64_encode(content_b64, sizeof(content_b64), &olen, (const unsigned char *)&opus_data, sizeof(opus_data));
                _send_data(SERVER_INDICATOR_MIDDLE, SERVER_INDICATOR_STOP, (const char *)content_b64);
                LOG(LOG_LVL_INFO, "[XF] Server event: AIN STOP\r\n");
                break;
            }

            case SERVER_EVENT_AIN_MID:
            {
                // LOG(LOG_LVL_INFO, "[XF] Server event: AIN MID\r\n");
                memcpy(opus_data.data, msg.data, msg.size);
                mbedtls_base64_encode(content_b64, sizeof(content_b64), &olen, (const unsigned char *)&opus_data, sizeof(opus_data));
                _send_data(SERVER_INDICATOR_MIDDLE, SERVER_INDICATOR_MIDDLE, (const char *)content_b64);
                OS_Free(msg.data);
                break;
            }

            case SERVER_EVENT_WS_CONNECTING:
            {
                if (is_conn) break;
                is_conn = true;
                if (ws_create_socket(date) < 0) {
                    is_conn = false;
                    LOG(LOG_LVL_ERROR, "[XF] Failed to create socket\r\n");
                }
                break;
            }

            case SERVER_EVENT_WS_CONNECTED:
                is_conn = false;
                if (_on_active) _on_active(true);
                break;

            case SERVER_EVENT_WS_DISCONNECTED:
                is_conn = false;
                if (_socket)
                {
                    rws_socket_delete(_socket);
                    _socket = NULL;
                }
                if (_on_active) _on_active(false);
                break;

            default:
                break;
        }
    }
}

static inline bool server_is_connected(void)
{
    return (_socket && rws_socket_is_connected(_socket));
}

int server_init(void)
{
    static bool _inited = false;
    if (_inited) return 0;
    _inited = true;

    LN_ASSERT(OS_OK == OS_QueueCreate(&q_message, 24, sizeof(server_message_t)));
    LN_ASSERT(OS_OK == OS_ThreadCreate(&g_ser_task_thread
                        , "XF_Ser"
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
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_send_start_listening(void)
{
    server_message_t msg = { .event = SERVER_EVENT_AIN_START, };
    if (!server_is_connected()) server_connect();
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_send_audio(const uint8_t *data, uint16_t len)
{
    server_message_t msg = { .event = SERVER_EVENT_AIN_MID, .data = (uint8_t *)data, .size = len, };
    if (!server_is_connected()) server_connect();
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_send_stop_listening(void)
{
    server_message_t msg = { .event = SERVER_EVENT_AIN_STOP, };
    if (!server_is_connected()) server_connect();
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) LOG(LOG_LVL_ERROR, "[XF] Queue message full: %d\r\n", __LINE__);
    return 0;
}

int server_send_abort_speaking(const char *reason)
{
    LN_UNUSED(reason);
    if (!server_is_connected()) server_connect();
    return 0;
}

void server_on_connected(void (*cb)(bool connected)) { _on_connected = cb; }
void server_on_active(void (*cb)(bool active)) { _on_active = cb; }
void server_on_incoming_audio(int (*cb)(audio_container_t)) { _on_incoming_audio = cb; }
void server_on_volume_changed(void (*cb)(int)) { LN_UNUSED(cb); }
