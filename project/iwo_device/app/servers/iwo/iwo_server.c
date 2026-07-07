#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "httpsclient.h"
#include "rws_socket.h"

#include "board.h"
#include "common.h"
#include "servers/server_interface.h"

#include "rbuffer.h"

#define LOG_TAG "[SERVER]"
#define LOG_LEVEL LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

// #define HTTP_BOUND_CODE_URL "https://tenant-iwo.zhijianiot.com/api/mqtt/bind/code"
// #define HTTP_REGISTER_URL "https://tenant-iwo.zhijianiot.com/api/mqtt/register"

// #define HTTP_MQTT_KEY_URL "https://tenant-iwo.zhijianiot.com/api/mqtt/sign/init"
// #define HTTP_BOUND_CODE_URL "https://tenant-iwo.zhijianiot.com/api/mqtt/bind/code"
// #define HTTP_REGISTER_URL "https://tenant-iwo.zhijianiot.com/api/mqtt/register"

// #define HTTP_MQTT_KEY_URL "https://open-tenant-iwo.zhijianiot.com/api/mqtt/sign/init"
// #define HTTP_BOUND_CODE_URL "https://open-tenant-iwo.zhijianiot.com/api/mqtt/bind/code"
// #define HTTP_REGISTER_URL "https://open-tenant-iwo.zhijianiot.com/api/mqtt/register"

// #define HTTP_MQTT_KEY_URL "https://aws-tenant-iwo.zhijianiot.com/api/mqtt/sign/init"
#define HTTP_BOUND_CODE_URL "https://aws-tenant-iwo.zhijianiot.com/api/mqtt/bind/code"
#define HTTP_REGISTER_URL "https://aws-tenant-iwo.zhijianiot.com/api/mqtt/register"

// #define HTTP_MQTT_KEY_URL "https://test-tenant-iwo.zhijianiot.com/api/mqtt/sign/init"
// #define HTTP_BOUND_CODE_URL "https://test-tenant-iwo.zhijianiot.com/api/mqtt/bind/code"
// #define HTTP_REGISTER_URL "https://test-tenant-iwo.zhijianiot.com/api/mqtt/register"

// #define HTTP_MQTT_KEY_URL "https://dev-tenant-iwo.zhijianiot.com/api/mqtt/sign/init"
// #define HTTP_BOUND_CODE_URL "https://dev-tenant-iwo.zhijianiot.com/api/mqtt/bind/code"
// #define HTTP_REGISTER_URL "https://dev-tenant-iwo.zhijianiot.com/api/mqtt/register"
#define PRODUCT_ID "202508221057495449"
#define USER_NAME "aiTenant"

#define HEADER_BUF_SIZE (128)
#define BODY_BUF_SIZE (512)
#define RECV_BUF_SIZE (2048)

#define SERVER_DIALOGUE_FRAME_DURATION CONFIG_AUDIO_FRAME_DURATION
#define SERVER_DIALOGUE_FRAME_FAST_DURATION 10

#define WEBSOCKET_RECV_BPACKET_NB_MAX 40
#define WEBSOCKET_RECV_BPACKET_SZIE_MAX 200
#define WEBSOCKET_RECV_TPACKET_NB_MAX 3
#define WEBSOCKET_RECV_TPACKET_SIZE_MAX 1024
#define WEBSOCKET_SEND_MPACKET_NB_MAX 40
#define WEBSOCKET_SEND_MPACKET_SIZE_MAX 80

typedef enum {
    SERVER_STATUS_CLOSE,
    SERVER_STATUS_REQUEST_CONNECT,
    SERVER_STATUS_CONNECTING,
    SERVER_STATUS_CONNECTED
} serverStatus_e;

typedef enum {
    SERVER_RCV_EVENT_1S_TICK,
    SERVER_RCV_EVENT_CALL_CLOSE,
    SERVER_RCV_EVENT_CALL_POST_REGISTER,
    SERVER_RCV_EVENT_CALL_POST_BOUND_CODE,
    SERVER_RCV_EVENT_CALL_WSS_CONNECT,
    SERVER_RCV_EVENT_WSS_CONNNECT_SUCCESS,
    SERVER_RCV_EVENT_WSS_DISCONNECT,
    SERVER_RCV_EVENT_CONNECT_RESULT,
    SERVER_RCV_EVENT_GET_TDATA,
    SERVER_RCV_EVENT_GET_BDATA,
} serverRcvEvent_e;

typedef struct {
    serverRcvEvent_e event;
    uint32_t size;
    void *data;
} serverRcvMsg_t;

typedef enum {
    SERVER_SND_EVENT_MIC_START,
    SERVER_SND_EVENT_MIC_STOP,
    SERVER_SND_EVENT_MIC_DATA,
    SERVER_SND_EVENT_MIC_EMPTY_DATA,
    SERVER_SND_EVENT_TXT_DATA,
} serverSndEvent_e;

typedef struct {
    serverSndEvent_e event;
    void *data;
} serverSndMsg_t;

typedef struct {
    char scheme[16];
    char host[128];
    char path[256];
} urlParts_t;

static void (*s_onDisconnect)(void) = NULL;
static void (*s_onConnectResult)(const void *data, serverConnectErr_e err) = NULL;
static void (*s_onTransmitDone)(bool succ) = NULL;
static void (*s_onGetBinData)(const uint8_t *data, uint32_t size) = NULL;
static void (*s_onGetDialogueInfo)(const char *data, serverDialogueInfo_e info) = NULL;
static void (*s_onGetOtherTxtData)(const char *name, const cJSON *root) = NULL;

static OS_Thread_t s_rcvThread;
static OS_Thread_t s_sndThread;
static OS_Queue_t s_rcvQueue;
static OS_Queue_t s_sndQueue;
static OS_Timer_t s_rcvThread1sTickTimer;
static OS_Timer_t s_sndMicDataTimer;
static OS_Timer_t s_handleBdataTimer;

static RBuffer_t *s_rcvBdataRbuff = NULL;
static RBuffer_t *s_rcvTdataRbuff = NULL;
static RBuffer_t *s_sndMicdataRbuff = NULL;

static rws_socket s_socket = NULL;
static serverStatus_e s_serverStatus = SERVER_STATUS_CLOSE;
static serverDialogueMode_e s_listenMode = SERVER_DIALOGUE_MODE_MANUAL;
static bool s_flgDialogueEnable = false;
static bool s_flgDialogueSpeaking = false;
static uint32_t s_sendEmptyDataCount = 0;

static uint32_t s_httpRegisterOtCnt = 0;
static uint32_t s_wsConnectOtCnt = 0;
static uint32_t s_httpBoundCodeOtCnt = 0;
static bool s_boundCodeRequstAbility = false;
static uint32_t s_boundCodeValidCnt = 0;

static struct serverProductInfo s_productInfo = {0};
static char s_deviceId[32];

static int _serverRcvQueuePush(serverRcvEvent_e event, void *data, uint32_t size) {
    serverRcvMsg_t message = {
        .event = event,
        .size = size,
        .data = data,
    };

    if (OS_OK == OS_QueueSend(&s_rcvQueue, &message, 0)) {
        return 0;
    } else {
        LOG_W("%s push event:%x failed", __func__, event);
        return -1;
    }
}

static int _serverSndQueuePush(serverSndEvent_e event, void *data) {
    serverSndMsg_t message = {
        .event = event,
        .data = data,
    };

    if (OS_OK == OS_QueueSend(&s_sndQueue, &message, 0)) {
        return 0;
    } else {
        LOG_W("%s event:%x", __func__, event);
        return -1;
    }
}

static void _serverRcvThread1sTickTimerFunc(void *arg) {
    (void)arg;
    _serverRcvQueuePush(SERVER_RCV_EVENT_1S_TICK, NULL, 0);
}

////////////////////////////////////////////////////////////// serever http protocol  ////////////////////////////////////////////////////////////////////////////
static cJSON *_serverHttpPostJson(const char *url, const char *body) {
    cJSON *root = NULL;
    char *tmp_buf = OS_Malloc(HEADER_BUF_SIZE + RECV_BUF_SIZE + 1);
    if (tmp_buf == NULL) {
        LOG_E("%s malloc for tmp_buf failed!", __func__);
        goto __END;
    }

    memset(tmp_buf, 0, (HEADER_BUF_SIZE + RECV_BUF_SIZE + 1));
    char *header = tmp_buf;
    char *recv = tmp_buf + HEADER_BUF_SIZE;
    int recv_total = 0;
    const char *device_id = s_deviceId[0] ? s_deviceId : get_device_id_str();

    snprintf(header, HEADER_BUF_SIZE, "Content-Type: application/json\r\ndevice-id: %s\r\n", device_id);

    LOG_I("http try new");
    HTTP_INFO *http_info = httpinfo_new();
    if (NULL == http_info) {
        LOG_E("%s http malloc for failed!", __func__);
        goto __END;
    }

    LOG_I("http try init");
    if (0 != http_init(&http_info, FALSE)) {
        LOG_E("%s http init failed!", __func__);
        httpinfo_delete(http_info);
        goto __END;
    }

    LOG_I("http try post");
    recv_total = http_post(http_info, (char *)url, header, (char *)body, strlen(body), recv, RECV_BUF_SIZE);
    http_close(http_info);
    httpinfo_delete(http_info);
    if (recv_total <= 0) {
        LOG_E("%s http post failed!", __func__);
        goto __END;
    }

    LOG_I("%s http response: %s", __func__, recv);
    root = cJSON_Parse((const char *)recv);

__END:
    if (tmp_buf) {
        OS_Free(tmp_buf);
    }

    return root;
}

static void _serverHttpRegister(void) {
    LOG_I("%s start", __func__);

    serverConnectErr_e err = SERVER_CONNECT_HTTP_RESPONSE_ERROR;
    void *msg_data = NULL;
    char body[BODY_BUF_SIZE];

    memset(&s_productInfo, 0, sizeof(s_productInfo));
    snprintf(body,
             sizeof(body),
             "{\"deviceCode\":\"%s\",\"pId\":\"%s\",\"userName\":\"%s\",\"version\":\"%s\","
             "\"board\":{\"type\":\"LN_WIFI_JXH\",\"wifi\":{}}}",
             s_deviceId,
             PRODUCT_ID,
             USER_NAME,
             VERSION_STRING);

    cJSON *root = _serverHttpPostJson(HTTP_REGISTER_URL, body);
    if (root == NULL) {
        LOG_E("%s http response json parse failed!", __func__);
        goto __END;
    }

    { // check is registered and bound
        cJSON *code = cJSON_GetObjectItem(root, "code");
        if (cJSON_IsNumber(code)) {
            if (code->valueint == 200 || code->valueint == 201) {
                s_productInfo.not_bound = (code->valueint == 201);
            } else if (code->valueint == 500) {
                err = SERVER_CONNECT_DEVICE_NOT_REGISTERED;
                goto __END;
            } else if (code->valueint == 531) {
                err = SERVER_CONNECT_DEVICE_NOT_BOUND;
                goto __END;
            } else {
                // 返回其他code认为错误
                goto __END;
            }
        }
    }

    cJSON *data = cJSON_GetObjectItem(root, "data");
    if (!data) {
        LOG_E("%s http json no data item!", __func__);
        goto __END;
    }

    { // check is need force ota
        cJSON *need_upgrade = cJSON_GetObjectItem(data, "needUpgrade");
        cJSON *version_path = cJSON_GetObjectItem(data, "versionPath");
        if (cJSON_IsBool(need_upgrade) && cJSON_IsTrue(need_upgrade) && cJSON_IsString(version_path)) {
            msg_data = strdup(version_path->valuestring);
            if (msg_data) {
                err = SERVER_CONNECT_FORCE_OTA;
            }
            goto __END;
        }
    }

    {
        cJSON *isVoice = cJSON_GetObjectItem(data, "isVoice"); // 未绑定，但是给你用，语音
        if (cJSON_IsBool(isVoice)) {
            s_productInfo.bound_tips = cJSON_IsTrue(isVoice);
        }

        cJSON *linkSoundVoice = cJSON_GetObjectItem(data, "linkSoundVoice"); // 7天 长短
        if (cJSON_IsBool(linkSoundVoice)) {
            s_productInfo.trial_expired = cJSON_IsTrue(linkSoundVoice);
        }
    }

    {
        cJSON *wsUrl = cJSON_GetObjectItem(data, "wsUrl");
        if (!cJSON_IsString(wsUrl)) {
            LOG_E("%s http json no wsUrl item!", __func__);
            goto __END;
        }

        int string_item_len = strlen(wsUrl->valuestring);
        if (string_item_len <= 10) {
            LOG_E("%s http json wsUrl too short! %d :%s", __func__, string_item_len, wsUrl->valuestring);
            goto __END;
        }

        msg_data = strdup(wsUrl->valuestring);
        if (msg_data == NULL) {
            LOG_E("%s http json wsUrl dup failed!", __func__);
            goto __END;
        }
        err = SERVER_CONNECT_OK;
    }

__END:
    if (root) {
        cJSON_Delete(root);
    }

    if (_serverRcvQueuePush(SERVER_RCV_EVENT_CONNECT_RESULT, msg_data, err)) {
        if (msg_data) {
            free(msg_data);
        }
    }

    return;
}

static void _serverHttpBoundCode(void) {
    char body[BODY_BUF_SIZE];
    snprintf(body,
             sizeof(body),
             "{\"deviceCode\":\"%s\",\"pId\":\"%s\",\"userName\":\"%s\",\"version\":\"%s\"}",
             s_deviceId,
             PRODUCT_ID,
             USER_NAME,
             VERSION_STRING);

    cJSON *root = _serverHttpPostJson(HTTP_BOUND_CODE_URL, body);
    if (root == NULL) {
        LOG_E("%s http response json parse failed!", __func__);
        s_httpBoundCodeOtCnt = 0;
        return;
    }

    cJSON *code = cJSON_GetObjectItem(root, "code");
    cJSON *data = cJSON_GetObjectItem(root, "data");
    if (cJSON_IsNumber(code) && code->valueint == 200 && cJSON_IsString(data) && strlen(data->valuestring) >= 4) {
        char *msg_data = strdup(data->valuestring);
        if (msg_data) {
            if (_serverRcvQueuePush(SERVER_RCV_EVENT_CONNECT_RESULT, msg_data, SERVER_CONNECT_HTTP_BOUND_CODE_RETURN)) {
                free(msg_data);
            }
        }
    } else {
        LOG_E("%s invalid response code=%d", __func__, cJSON_IsNumber(code) ? code->valueint : -1);
        s_httpBoundCodeOtCnt = 0;
    }

    cJSON_Delete(root);
}

////////////////////////////////////////////////////////////// serever websocket protocol  ////////////////////////////////////////////////////////////////////////////
static inline rws_bool _wssSendTxt(const char *data) {
    rws_bool ret = rws_socket_send_text(s_socket, data);
    if (ret == rws_false) {
        LOG_E("%s send failed, %s", __func__, data);
        if (s_onTransmitDone) {
            s_onTransmitDone(false);
        }
    } else if (s_onTransmitDone) {
        s_onTransmitDone(true);
    }
    return ret;
}

static int _wssSendBin(const char *data, int size) {
    rws_bool ret = 0;
    ret = rws_socket_is_send_buffer_full(s_socket, size);
    if (ret == rws_true) {
        LOG_E("%s, send buffer full", __func__);
        if (s_onTransmitDone) {
            s_onTransmitDone(false);
        }
        return ret;
    } else if (s_onTransmitDone) {
        s_onTransmitDone(true);
    }

    ret = rws_socket_send_bin_start(s_socket, "", 0);
    if (ret != rws_true) {
        LOG_E("%s, send start failed", __func__);
    }

    ret = rws_socket_send_bin_continue(s_socket, data, size);
    if (ret != rws_true) {
        LOG_E("%s, send bin failed", __func__);
    }

    ret = rws_socket_send_bin_finish(s_socket, "", 0);
    if (ret != rws_true) {
        LOG_E("%s, send finish failed", __func__);
    }

    return ret;
}

static void _sendHello(void) {
    char buf[300];
    snprintf(buf,
             sizeof(buf),
             "{\"type\":\"hello\",\"version\":1,\"transport\":\"websocket\",\"audio_params\":{"
             "\"format\":\"opus\",\"output_format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":%d,"
             "\"output_params\":{\"frame_duration\":%d,\"opus_complexity\":0,\"opus_vbr\":false,\"opus_bitrate\":16000}}}",
             SERVER_DIALOGUE_FRAME_DURATION,
             SERVER_DIALOGUE_FRAME_DURATION);
    _wssSendTxt(buf);
}

static void _sendDeviceOn(void) {
    const char buf[] = "{\"type\":\"deviceOpen\",\"version\":\"1.0\"}";
    _wssSendTxt(buf);
}

static void _sendListenStart(const char *session_id, const char *mode) {
    char buf[256];
    snprintf(buf,
             sizeof(buf),
             "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"start\",\"mode\":\"%s\"}",
             session_id ? session_id : "",
             mode ? mode : "manual");
    _wssSendTxt(buf);
}

static void _sendListenStop(const char *session_id) {
    char buf[256];
    snprintf(buf,
             sizeof(buf),
             "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"stop\"}",
             session_id ? session_id : "");
    _wssSendTxt(buf);
}

static void _sendAbort(const char *session_id, const char *reason) {
    char buf[84];
    if (reason) {
        snprintf(buf, sizeof(buf), "{\"session_id\":\"%s\",\"type\":\"abort\",\"reason\":\"%s\"}", session_id ? session_id : "", reason);
    } else {
        snprintf(buf, sizeof(buf), "{\"session_id\":\"%s\",\"type\":\"abort\"}", session_id ? session_id : "");
    }
    _wssSendTxt(buf);
}

static void _sendHeartBeat(const char *session_id) {
    char buf[128];
    snprintf(buf, sizeof(buf), "{\"session_id\":\"%s\",\"type\":\"heartbeat\"}", session_id);
    _wssSendTxt(buf);
}

static void _serverGetTxtDataEventHandle(const char *data_ptr) {
    cJSON *root = cJSON_Parse(data_ptr);
    if (!root) {
        return;
    }

    // 获取 type 字段，判断消息类型
    cJSON *jtype = cJSON_GetObjectItem(root, "type");
    if (!cJSON_IsString(jtype)) {
        cJSON_Delete(root);
        return;
    }
    const char *type = jtype->valuestring;

    if (strcmp(type, "hello") == 0) {
        cJSON *transport = cJSON_GetObjectItem(root, "transport");
        if (cJSON_IsString(transport) && strcmp(transport->valuestring, "websocket") == 0) {
        }
    } else if (strcmp(type, "stt") == 0) {
        cJSON *text = cJSON_GetObjectItem(root, "text");
        if (cJSON_IsString(text)) {
            if (s_onGetDialogueInfo) {
                LOG_I("dialogue_listen: %s", text->valuestring);
                s_onGetDialogueInfo(text->valuestring, SERVER_DIALOGUE_INFO_STT);
            }
        }
    } else if (strcmp(type, "llm") == 0) {
        cJSON *emotion = cJSON_GetObjectItem(root, "emotion");
        if (cJSON_IsString(emotion)) {
            if (s_onGetDialogueInfo) {
                LOG_I("dialogue_emoji: %s", emotion->valuestring);
                s_onGetDialogueInfo(emotion->valuestring, SERVER_DIALOGUE_INFO_LLM);
            }
        }
    } else if (strcmp(type, "tts") == 0) {
        cJSON *state = cJSON_GetObjectItem(root, "state");
        cJSON *text = cJSON_GetObjectItem(root, "text");
        if (cJSON_IsString(state)) {
            if (strcmp(state->valuestring, "sentence_start") == 0) {
                if (cJSON_IsString(text)) {
                    if (s_onGetDialogueInfo) {
                        LOG_I("dialogue_speak: %s", text->valuestring);
                        s_onGetDialogueInfo(text->valuestring, SERVER_DIALOGUE_INFO_TTS_CONTENT);
                    }
                }
            } else if (strcmp(state->valuestring, "start") == 0) {
                s_flgDialogueSpeaking = true;
                if (s_onGetDialogueInfo) {
                    s_onGetDialogueInfo(NULL, SERVER_DIALOGUE_INFO_TTS_START);
                }
            } else if (strcmp(state->valuestring, "stop") == 0) {
                s_flgDialogueSpeaking = false;
                if (s_onGetDialogueInfo) {
                    s_onGetDialogueInfo(NULL, SERVER_DIALOGUE_INFO_TTS_STOP);
                }
            }
        }
    } else {
        if (s_onGetOtherTxtData) {
            s_onGetOtherTxtData(type, root);
        }
    }

    cJSON_Delete(root);
}

static void _onWssDisconnected(rws_socket socket) {
    // process error
    rws_error error = rws_socket_get_error(socket);
    LOG_I("%s code: %i, %s", __func__, rws_error_get_code(error), rws_error_get_description(error));
    _serverRcvQueuePush(SERVER_RCV_EVENT_WSS_DISCONNECT, NULL, 0);
}

static void _onWssConnected(rws_socket socket) {
    (void)socket;
    _serverRcvQueuePush(SERVER_RCV_EVENT_WSS_CONNNECT_SUCCESS, NULL, 0);
}

static void _onWssRevTxt(rws_socket socket, const char *data, const unsigned int size, bool is_finished) {
    (void)socket;
    (void)is_finished;

    if (s_rcvTdataRbuff == NULL) {
        return;
    }

    int err;
    err = rbuffer_push_back(s_rcvTdataRbuff, (uint8_t *)data, size);
    if (err != 0) {
        LOG_W("%s no buffer, error: %d", __func__, err);
        return;
    }
    _serverRcvQueuePush(SERVER_RCV_EVENT_GET_TDATA, NULL, 0);
}

static void _onWssRevBin(rws_socket socket, const void *data, const unsigned int size, bool is_finished) {
    (void)socket;
    (void)is_finished;
    int err;

    if (!s_flgDialogueEnable || s_onGetBinData == NULL || s_rcvBdataRbuff == NULL) {
        return;
    }

    err = rbuffer_push_back(s_rcvBdataRbuff, (uint8_t *)data, size);
    if (err != 0) {
        LOG_W("%s no buffer, error: %d, size:%d", __func__, err, size);
        return;
    }

    if (OS_TimerIsActive(&s_handleBdataTimer)) {
        return;
    }

    _serverRcvQueuePush(SERVER_RCV_EVENT_GET_BDATA, NULL, 0);
}

static void _handleBdataTimerFunc(void *argument) {
    (void)argument;
    _serverRcvQueuePush(SERVER_RCV_EVENT_GET_BDATA, NULL, 0);
}

static int _serverParseWsUrl(const char *url, urlParts_t *parts) {
    if (!url || !parts) {
        return -1; // 无效参数
    }

    // 初始化结构体
    memset(parts, 0, sizeof(urlParts_t));

    const char *ptr = url;

    // 1. 提取scheme (ws:// 或 wss://)
    const char *scheme_end = strstr(ptr, "://");
    if (!scheme_end) {
        return -2; // 没有找到scheme分隔符
    }

    size_t scheme_len = scheme_end - ptr;
    if (scheme_len >= sizeof(parts->scheme)) {
        return -3; // scheme太长
    }

    strncpy(parts->scheme, ptr, scheme_len);
    parts->scheme[scheme_len] = '\0';

    // 移动指针到host开始位置
    ptr = scheme_end + 3;

    // 2. 提取host (直到第一个'/'或字符串结束)
    const char *host_end = strchr(ptr, '/');
    if (!host_end) {
        // 没有path部分，整个剩余部分都是host
        size_t host_len = strlen(ptr);
        if (host_len >= sizeof(parts->host)) {
            return -4; // host太长
        }
        strcpy(parts->host, ptr);
        strcpy(parts->path, "/"); // 默认路径
        return 0;
    }

    size_t host_len = host_end - ptr;
    if (host_len >= sizeof(parts->host)) {
        return -5; // host太长
    }

    strncpy(parts->host, ptr, host_len);
    parts->host[host_len] = '\0';

    // 3. 提取path (从第一个'/'开始到字符串结束)
    size_t path_len = strlen(host_end);
    if (path_len >= sizeof(parts->path)) {
        return -6; // path太长
    }

    strcpy(parts->path, host_end);

    return 0; // 成功
}

static void _serverWssConnect(const char *url) {
    s_socket = rws_socket_create();
    if (NULL == s_socket) {
        LOG_E("%s create socket fail!", __func__);
        goto __END;
    }

    {
        urlParts_t parts;
        int ret = _serverParseWsUrl(url, &parts);
        if (ret == 0) {
            LOG_I("Scheme:%s Host:%s Path:%s", parts.scheme, parts.host, parts.path);
        } else {
            LOG_E("Unable to resolve this URL err:%d: %s", ret, parts.path);
            goto __END;
        }

        rws_socket_set_scheme(s_socket, parts.scheme);
        rws_socket_set_host(s_socket, parts.host);
        rws_socket_set_path(s_socket, parts.path);
        rws_socket_set_port(s_socket, (strcmp(parts.scheme, "wss") == 0) ? 443 : 80);

        char header[HEADER_BUF_SIZE];
        snprintf(header, HEADER_BUF_SIZE, "Content-Type: application/json\r\ndevice-id: %s\r\n", s_deviceId);
        rws_socket_set_headers(s_socket, header);
    }

    /* Set socket callbacks */
    rws_socket_set_on_connected(s_socket, _onWssConnected);
    rws_socket_set_on_disconnected(s_socket, _onWssDisconnected);
    rws_socket_set_on_received_text(s_socket, _onWssRevTxt);
    rws_socket_set_on_received_bin(s_socket, _onWssRevBin);

    /* Connect socket */
    if (rws_socket_connect(s_socket) != rws_true) {
        LOG_E("Failed to connect socket");
        goto __END;
    }
    return;

__END:
    if (s_socket) {
        rws_socket_delete(s_socket);
        s_socket = NULL;
    }
    return;
}

static void _sndMicDataTimerFunc(void *arg) {
    (void)arg;
    if (rbuffer_get_data_frames_num(s_sndMicdataRbuff)) {
        _serverSndQueuePush(SERVER_SND_EVENT_MIC_DATA, NULL);
    } else {
        _serverSndQueuePush(SERVER_SND_EVENT_MIC_EMPTY_DATA, NULL);
    }
}

void _serverRcvThreadEntry(void *params) {
    (void)params;

    serverRcvMsg_t msg;
    char *buf;
    uint32_t buf_size = 1024;

    OS_TimerCreate(&s_rcvThread1sTickTimer, OS_TIMER_PERIODIC, _serverRcvThread1sTickTimerFunc, NULL, OS_MSecsToTicks(1000));
    OS_TimerStart(&s_rcvThread1sTickTimer);

    buf = (char *)malloc(buf_size);
    LN_ASSERT(buf);

    while (1) {
        if (OS_OK != OS_QueueReceive(&s_rcvQueue, &msg, OS_WAIT_FOREVER)) {
            LOG_E("Failed to receive message");
            continue;
        }

        switch (msg.event) {
        case SERVER_RCV_EVENT_GET_BDATA: {
            if (s_rcvBdataRbuff == NULL || !s_flgDialogueEnable || rbuffer_get_data_frames_num(s_rcvBdataRbuff) <= 0) {
                OS_TimerStop(&s_handleBdataTimer);
                break;
            }

            OS_TimerStart(&s_handleBdataTimer);
            uint8_t *bdata;
            uint32_t size = 0;
            if (rbuffer_lock_front_data_frame(s_rcvBdataRbuff, &bdata, &size, 10) == 0) {
                if (s_onGetBinData) {
                    s_onGetBinData(bdata, size);
                }
                rbuffer_unlock_and_pop_front(s_rcvBdataRbuff);
            }
            break;
        }
        case SERVER_RCV_EVENT_GET_TDATA: {
            {
                uint8_t *tdata;
                uint32_t size = 0;
                if (s_rcvTdataRbuff && rbuffer_lock_front_data_frame(s_rcvTdataRbuff, &tdata, &size, 10) == 0) {
                    if ((size + 1) > buf_size) {
                        char *tmp = realloc(buf, size + 1);
                        if (tmp) {
                            buf = tmp;
                            buf_size = size + 1;
                        } else {
                            rbuffer_unlock_and_pop_front(s_rcvTdataRbuff);
                            break;
                        }
                    }
                    memcpy(buf, tdata, size);
                    buf[size] = '\0';
                    rbuffer_unlock_and_pop_front(s_rcvTdataRbuff);
                } else {
                    break;
                }
            }

            _serverGetTxtDataEventHandle(buf);
            break;
        }
        case SERVER_RCV_EVENT_WSS_DISCONNECT: {
            s_serverStatus = SERVER_STATUS_CLOSE;
            s_flgDialogueEnable = false;

            if (s_socket) {
                rws_socket_delete(s_socket);
                s_socket = NULL;
            }

            if (s_onDisconnect) {
                s_onDisconnect();
            }

            if (OS_TimerIsValid(&s_sndMicDataTimer) == true) {
                OS_TimerDelete(&s_sndMicDataTimer);
                OS_TimerSetInvalid(&s_sndMicDataTimer);
            }

            if (OS_TimerIsValid(&s_handleBdataTimer) == true) {
                OS_TimerDelete(&s_handleBdataTimer);
                OS_TimerSetInvalid(&s_handleBdataTimer);
            }

            if (s_rcvBdataRbuff) {
                rbuffer_close(s_rcvBdataRbuff);
                s_rcvBdataRbuff = NULL;
            }

            if (s_rcvTdataRbuff) {
                rbuffer_close(s_rcvTdataRbuff);
                s_rcvTdataRbuff = NULL;
            }

            if (s_sndMicdataRbuff) {
                rbuffer_close(s_sndMicdataRbuff);
                s_sndMicdataRbuff = NULL;
            }
            break;
        }
        case SERVER_RCV_EVENT_WSS_CONNNECT_SUCCESS: {
            if (OS_TimerIsValid(&s_sndMicDataTimer) == false) {
                OS_TimerCreate(&s_sndMicDataTimer,
                               OS_TIMER_ONCE,
                               _sndMicDataTimerFunc,
                               NULL,
                               OS_MSecsToTicks(SERVER_DIALOGUE_FRAME_DURATION));
            }

            if (OS_TimerIsValid(&s_handleBdataTimer) == false) {
                OS_TimerCreate(&s_handleBdataTimer,
                               OS_TIMER_ONCE,
                               _handleBdataTimerFunc,
                               NULL,
                               OS_MSecsToTicks(SERVER_DIALOGUE_FRAME_DURATION));
            }

            if (s_rcvBdataRbuff == NULL) {
                s_rcvBdataRbuff = rbuffer_create(NULL,
                                                 WEBSOCKET_RECV_BPACKET_SZIE_MAX * WEBSOCKET_RECV_BPACKET_NB_MAX,
                                                 WEBSOCKET_RECV_BPACKET_NB_MAX,
                                                 RQ_LOCK_TYPE_MUTEX);
            }

            if (s_rcvTdataRbuff == NULL) {
                s_rcvTdataRbuff = rbuffer_create(NULL,
                                                 WEBSOCKET_RECV_TPACKET_SIZE_MAX * WEBSOCKET_RECV_TPACKET_NB_MAX,
                                                 WEBSOCKET_RECV_TPACKET_NB_MAX,
                                                 RQ_LOCK_TYPE_MUTEX);
            }

            if (s_sndMicdataRbuff == NULL) {
                s_sndMicdataRbuff = rbuffer_create(NULL,
                                                   WEBSOCKET_SEND_MPACKET_SIZE_MAX * WEBSOCKET_SEND_MPACKET_NB_MAX,
                                                   WEBSOCKET_SEND_MPACKET_NB_MAX,
                                                   RQ_LOCK_TYPE_MUTEX);
            }

            s_serverStatus = SERVER_STATUS_CONNECTED;
            s_flgDialogueEnable = true;
            s_boundCodeRequstAbility = true;
            s_boundCodeValidCnt = 0;

            s_wsConnectOtCnt = 0;

            _sendHello();

            if (s_onConnectResult) {
                s_onConnectResult(&s_productInfo, SERVER_CONNECT_OK);
            }
            break;
        }
        case SERVER_RCV_EVENT_CALL_WSS_CONNECT: {
            s_serverStatus = SERVER_STATUS_CONNECTING;
            s_wsConnectOtCnt = 8;

            _serverWssConnect((char *)msg.data);
            break;
        }
        case SERVER_RCV_EVENT_CONNECT_RESULT: {
            serverConnectErr_e err = (serverConnectErr_e)msg.size;

            // 以下处理 http register 结果
            if (err == SERVER_CONNECT_HTTP_BOUND_CODE_RETURN) {
                s_httpBoundCodeOtCnt = 0;
                s_boundCodeValidCnt = 280;
                if (s_onConnectResult) {
                    s_onConnectResult(msg.data, err);
                }
                msg.data = NULL;
                break;
            } else if (err == SERVER_CONNECT_HTTP_BOUND_CODE_EXPIRED) {
                s_httpBoundCodeOtCnt = 0;
                if (s_onConnectResult) {
                    s_onConnectResult(NULL, err);
                }
                break;
            }

            s_httpRegisterOtCnt = 0;

            if (err == SERVER_CONNECT_OK) {
                s_boundCodeRequstAbility = true;
                s_boundCodeValidCnt = 0;
                void *tmp = msg.data;
                msg.data = NULL;
                if (_serverRcvQueuePush(SERVER_RCV_EVENT_CALL_WSS_CONNECT, tmp, 0)) {
                    free(tmp);
                }
                break;
            }

            if (err == SERVER_CONNECT_DEVICE_NOT_REGISTERED) {
                s_boundCodeRequstAbility = false;
            } else if (err == SERVER_CONNECT_DEVICE_NOT_BOUND) {
                s_boundCodeRequstAbility = true;
            }

            if (s_onConnectResult) {
                s_onConnectResult(msg.data, err);
            }

            s_serverStatus = SERVER_STATUS_CLOSE;
            break;
        }
        case SERVER_RCV_EVENT_CALL_POST_BOUND_CODE: {
            s_flgDialogueEnable = false;
            s_httpBoundCodeOtCnt = 5;
            _serverHttpBoundCode();
            break;
        }
        case SERVER_RCV_EVENT_CALL_POST_REGISTER: {
            s_serverStatus = SERVER_STATUS_REQUEST_CONNECT;
            s_httpRegisterOtCnt = 8;

            _serverHttpRegister();
            break;
        }
        case SERVER_RCV_EVENT_CALL_CLOSE: {
            s_httpRegisterOtCnt = 0;
            s_wsConnectOtCnt = 0;
            s_httpBoundCodeOtCnt = 0;
            s_boundCodeValidCnt = 0;
            s_boundCodeRequstAbility = false;
            s_flgDialogueEnable = false;
            if (s_socket) {
                rws_socket_disconnect_and_release(s_socket);
                s_socket = NULL;

                // 由于 rws_socket_disconnect_and_release 不会主动触发断开回调，所以这里主动触发断开回调
                _serverRcvQueuePush(SERVER_RCV_EVENT_WSS_DISCONNECT, NULL, 0);
            }
            break;
        }
        case SERVER_RCV_EVENT_1S_TICK: {
            if (s_httpRegisterOtCnt) {
                --s_httpRegisterOtCnt;
                if (s_httpRegisterOtCnt == 0) {
                    _serverRcvQueuePush(SERVER_RCV_EVENT_CONNECT_RESULT, NULL, SERVER_CONNECT_HTTP_TIMEOUT);
                }
            }

            if (s_wsConnectOtCnt) {
                --s_wsConnectOtCnt;
                if (s_wsConnectOtCnt == 0) {
                    _serverRcvQueuePush(SERVER_RCV_EVENT_CONNECT_RESULT, NULL, SERVER_CONNECT_WSS_TIMEOUT);
                }
            }

            if (s_httpBoundCodeOtCnt) {
                --s_httpBoundCodeOtCnt;
                if (s_httpBoundCodeOtCnt == 0) {
                    _serverRcvQueuePush(SERVER_RCV_EVENT_CONNECT_RESULT, NULL, SERVER_CONNECT_HTTP_BOUND_CODE_TIMEOUT);
                }
            }

            if (s_boundCodeValidCnt) {
                --s_boundCodeValidCnt;
                if (s_boundCodeValidCnt == 0) {
                    _serverRcvQueuePush(SERVER_RCV_EVENT_CONNECT_RESULT, NULL, SERVER_CONNECT_HTTP_BOUND_CODE_EXPIRED);
                }
            }
            break;
        }
        default:
            break;
        }

        if (msg.data) {
            free(msg.data);
        }
    }
}

void _serverSndThreadEntry(void *params) {
    (void)params;
    serverSndMsg_t msg;

    while (1) {
        if (OS_OK != OS_QueueReceive(&s_sndQueue, &msg, OS_MSecsToTicks(10000))) {
            if (s_socket && rws_socket_is_connected(s_socket) == rws_true) {
                _sendHeartBeat(s_deviceId);
            }
            continue;
        }

        switch (msg.event) {
        case SERVER_SND_EVENT_MIC_START: {
            _sendListenStart(s_deviceId, s_listenMode == SERVER_DIALOGUE_MODE_MANUAL ? "manual" : "realtime");
            break;
        }

        case SERVER_SND_EVENT_MIC_STOP: {
            _sendListenStop(s_deviceId);
            break;
        }

        case SERVER_SND_EVENT_MIC_DATA: {
            uint8_t *mic_data;
            uint32_t mic_data_size = 0;
            uint32_t backlog = 0;
            if (s_sndMicdataRbuff == NULL) {
                break;
            }
            if (rbuffer_lock_front_data_frame(s_sndMicdataRbuff, &mic_data, &mic_data_size, 10) == 0) {
                _wssSendBin((const char *)mic_data, mic_data_size);
                rbuffer_unlock_and_pop_front(s_sndMicdataRbuff);
            }
            backlog = rbuffer_get_data_frames_num(s_sndMicdataRbuff);

            if (s_listenMode == SERVER_DIALOGUE_MODE_REALTIME) {
                // realtime need send empty data
                s_sendEmptyDataCount = 40;
            } else {
                s_sendEmptyDataCount = 1;
            }
            OS_TimerChangePeriod(&s_sndMicDataTimer,
                                 OS_MSecsToTicks(backlog > 2 ? SERVER_DIALOGUE_FRAME_FAST_DURATION
                                                              : SERVER_DIALOGUE_FRAME_DURATION));
            OS_TimerStart(&s_sndMicDataTimer);
            break;
        }
        case SERVER_SND_EVENT_MIC_EMPTY_DATA: {
            if (s_sendEmptyDataCount) {
                --s_sendEmptyDataCount;
                if (s_sendEmptyDataCount == 0) {
                    if (OS_TimerIsActive(&s_sndMicDataTimer)) {
                        OS_TimerStop(&s_sndMicDataTimer);
                    }
                    break;
                }
            }

            const uint8_t mic_empty_data[] = {
                0x53, 0x41, 0x3f, 0x03, 0x71, 0xbc, 0xe4, 0x66, 0xe3, 0x3c, 0x3c, 0xb5, 0x08, 0x8a, 0x6b, 0x21, 0x40,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            _wssSendBin((const char *)mic_empty_data, sizeof(mic_empty_data));
            OS_TimerStart(&s_sndMicDataTimer);
            break;
        }
        case SERVER_SND_EVENT_TXT_DATA: {
            char *json = (char *)msg.data;
            if (json) {
                _wssSendTxt(json);
                cJSON_free(json);
            }
            break;
        }
        default:
            break;
        }
    }
}

void serverInit(void) {
    static bool _inited = false;
    if (_inited) {
        return;
    }
    _inited = true;

    snprintf(s_deviceId, sizeof(s_deviceId), "%s", get_device_id_str());

    LN_ASSERT(OS_OK == OS_QueueCreate(&s_rcvQueue, 40, sizeof(serverRcvMsg_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&s_sndQueue, 24, sizeof(serverSndMsg_t)));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&s_rcvThread, "svr_rcv", _serverRcvThreadEntry, NULL, OS_PRIORITY_ABOVE_NORMAL, 11 * 512));
    LN_ASSERT(OS_OK == OS_ThreadCreate(&s_sndThread, "svr_snd", _serverSndThreadEntry, NULL, OS_PRIORITY_NORMAL, 8 * 512));
}

void serverStart(void) {
    if (OS_ThreadIsValid(&s_rcvThread) == 0) {
        LOG_W("server rcv thread not started");
        return;
    }

    if (s_serverStatus != SERVER_STATUS_CLOSE) {
        LOG_W("server already started");
        return;
    }

    s_boundCodeRequstAbility = false;
    s_boundCodeValidCnt = 0;
    _serverRcvQueuePush(SERVER_RCV_EVENT_CALL_POST_REGISTER, NULL, 0);
}

void serverStop(void) {
    if (OS_ThreadIsValid(&s_rcvThread) == 0) {
        return;
    }
    LOG_I("%s", __func__);
    _serverRcvQueuePush(SERVER_RCV_EVENT_CALL_CLOSE, NULL, 0);
}

bool serverIsReady(void) {
    return s_serverStatus == SERVER_STATUS_CONNECTED;
}

void serverRequestBoundCode(void) {
    if (!s_boundCodeRequstAbility) {
        return;
    }

    _serverRcvQueuePush(SERVER_RCV_EVENT_CALL_POST_BOUND_CODE, NULL, 0);
}

void serverReport(void (*reportJsonAddInfo)(cJSON *root)) {
    if (reportJsonAddInfo == NULL) {
        return;
    }

    if (!serverIsReady() || s_socket == NULL || rws_socket_is_connected(s_socket) != rws_true) {
        return;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return;
    }

    reportJsonAddInfo(root);

    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (json == NULL) {
        return;
    }

    LOG_I("WS report: %s", json);

    if (_serverSndQueuePush(SERVER_SND_EVENT_TXT_DATA, json)) {
        cJSON_free(json);
    }
}

bool serverDialogueIsReady(void) {
    return s_flgDialogueEnable && s_socket && rws_socket_is_connected(s_socket) == rws_true;
}

bool serverDialoguePrologueTrigger(void) {
    if (!serverDialogueIsReady()) {
        return false;
    }

    _sendDeviceOn();

    return true;
}

void serverDialogueListenStart(serverDialogueMode_e mode) {
    s_listenMode = mode;
    if (!serverDialogueIsReady()) {
        return;
    }

    _serverSndQueuePush(SERVER_SND_EVENT_MIC_START, NULL);
}

void serverDialogueListenDataSend(const uint8_t *data, uint16_t size) {
    if (!serverDialogueIsReady() || s_sndMicdataRbuff == NULL) {
        return;
    }

    if (0 == rbuffer_push_back(s_sndMicdataRbuff, data, size)) {
        if (OS_TimerIsActive(&s_sndMicDataTimer) == 0) {
            _serverSndQueuePush(SERVER_SND_EVENT_MIC_DATA, NULL);
        }
    }
}

void serverDialogueListenStop(void) {
    if (!serverDialogueIsReady()) {
        return;
    }

    _serverSndQueuePush(SERVER_SND_EVENT_MIC_STOP, NULL);
}

void serverDialogueSpeakAbort(void) {
    if (OS_TimerIsValid(&s_sndMicDataTimer) == false) {
        return;
    }

    int flgListening = OS_TimerIsActive(&s_sndMicDataTimer);
    LOG_I("dialogue speak abort, speaking:%d, listening:%d", s_flgDialogueSpeaking, flgListening);
    if (s_flgDialogueSpeaking) {
        if (flgListening == 0) {
            _sendAbort(s_deviceId, NULL);
        }
        // abort 后本地就不要再认为 TTS 还在说，否则会重复 abort
        s_flgDialogueSpeaking = false;
    }
}

void serverOnDisconnect(void (*cb)(void)) { s_onDisconnect = cb; }
void serverOnConnectRusult(void (*cb)(const void *data, serverConnectErr_e err)) { s_onConnectResult = cb; }
void serverOnTransmitDone(void (*cb)(bool succ)) { s_onTransmitDone = cb; }
void serverOnGetDialogueSpeakData(void (*cb)(const uint8_t *data, uint32_t size)) {
    s_onGetBinData = cb;
    if (cb == NULL && s_rcvBdataRbuff) {
        rbuffer_reset(s_rcvBdataRbuff);
    }
}
void serverOnGetDialogueInfo(void (*cb)(const char *data, serverDialogueInfo_e info)) { s_onGetDialogueInfo = cb; }
void serverOnGetOtherTxtData(void (*cb)(const char *name, const cJSON *root)) { s_onGetOtherTxtData = cb; }
