#include <stdint.h>

#include <mbedtls/base64.h>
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

#define HTTP_REGISTER_URL "https://test.imagestoryai.com/api/device/conn/info"
// #define HTTP_REGISTER_URL "https://www.imagestoryai.com/api/device/conn/info"

#define PRODUCT_ID "123" // 用户id
#define USER_NAME "aiTenant" // 用户名

#define HEADER_BUF_SIZE (128)
#define BODY_BUF_SIZE (256)
#define RECV_BUF_SIZE (768)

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
    SERVER_SND_EVENT_REQ_BOUND_CODE,
    SERVER_SND_EVENT_ALL_IOT_THING_STATE,
    SERVER_SND_EVENT_SINGLE_IOT_THING_STATE,
} serverSndEvent_e;

typedef struct {
    serverSndEvent_e event;
    void *data;
} serverSndMsg_t;

typedef struct {
    uint32_t size;
    void *data;
} serverMicData_t;

typedef struct {
    char scheme[16];
    char host[50];
    char path[128];
} urlPasts_t;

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
static bool s_flgDialogueSpeaking = false;
static uint32_t s_sendEmptyDataCount = 0;

static uint32_t s_httpRegisterOtCnt = 0;
static uint32_t s_wsConnectOtCnt = 0;

static struct serverProductInfo s_productInfo = {0};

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
static cJSON *_serverHttpRegisterGetJson(void) {
    cJSON *root = NULL;
    char *tmp_buf = OS_Malloc(HEADER_BUF_SIZE + BODY_BUF_SIZE + RECV_BUF_SIZE + 1);
    if (tmp_buf == NULL) {
        LOG_E("%s malloc for tmp_buf failed!", __func__);
        goto __END;
    }

    memset(tmp_buf, 0, (HEADER_BUF_SIZE + BODY_BUF_SIZE + RECV_BUF_SIZE));
    char *header = tmp_buf;
    char *body = tmp_buf + HEADER_BUF_SIZE;
    char *recv = tmp_buf + HEADER_BUF_SIZE + BODY_BUF_SIZE;
    int recv_total = 0;

    snprintf(header, HEADER_BUF_SIZE, "Content-Type: application/json\r\ndevice-id: %s\r\n", get_device_id_str());
    snprintf(body, BODY_BUF_SIZE,
             "{\"deviceId\": \"%s\",\"pId\": \"%s\",\"userName\": \"%s\",\"firmwareVersion\": \"%s\",\"board\": {\"type\": \"LN_WIFI_JXH\",\"wifi\": {}}}",
             get_device_id_str(), PRODUCT_ID, USER_NAME, VERSION_STRING);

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
    recv_total = http_post(http_info, HTTP_REGISTER_URL, header, body, strlen(body), recv, RECV_BUF_SIZE);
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

    cJSON *root = _serverHttpRegisterGetJson();
    if (root == NULL) {
        LOG_E("%s http response json parse failed!", __func__);
        goto __END;
    }

    { // check is registered and bound
        cJSON *code = cJSON_GetObjectItem(root, "code");
        if (cJSON_IsNumber(code)) {
            if (code->valueint == 200 || code->valueint == 201) {
                memset(&s_productInfo, 0, sizeof(struct serverProductInfo));
                if (code->valueint == 201) {
                    s_productInfo.not_bound = true;
                }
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
        cJSON *target_version = cJSON_GetObjectItem(data, "targetVersion");
        cJSON *version_path = cJSON_GetObjectItem(data, "versionPath");
        if (cJSON_IsBool(need_upgrade) && cJSON_IsString(target_version) && cJSON_IsString(version_path)) {
            if (cJSON_IsTrue(need_upgrade)) {
                msg_data = strdup(version_path->valuestring);
                if (msg_data) {
                    err = SERVER_CONNECT_FORCE_OTA;
                }
                goto __END;
            }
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
            OS_Free(msg_data);
        }
    }

    return;
}

////////////////////////////////////////////////////////////// serever websocket protocol  ////////////////////////////////////////////////////////////////////////////
static inline rws_bool _wssSendTxt(const char *data) {
    rws_bool ret = rws_socket_send_text(s_socket, data);
    if (ret == rws_false) {
        LOG_E("%s send failed, %s", __func__, data);
        s_onTransmitDone(false);
    } else {
        s_onTransmitDone(true);
    }
    return ret;
}

static int _wssSendBin(const char *data, int size) {
    rws_bool ret = 0;
    ret = rws_socket_is_send_buffer_full(s_socket, size);
    if (ret == rws_true) {
        LOG_E("%s, send buffer full", __func__);
        s_onTransmitDone(false);
        return ret;
    } else {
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
    char buf[256];
    snprintf(buf, 256,
             "{\"type\":\"hello\",\"version\":1,\"transport\":\"websocket\",\"audio_params\":{"
             "\"format\":\"opus\",\"output_format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":%d,\"output_params\":{"
             "\"opus_complexity\":0,\"opus_vbr\":false,\"opus_bitrate\":16000}}}",
             CONFIG_AUDIO_FRAME_DURATION);
    _wssSendTxt(buf);
}

static void _sendDeviceOn(void) {
    const char buf[] = "{\"type\":\"deviceOpen\",\"version\":\"1.0\"}";
    _wssSendTxt(buf);
}

static void _sendListenStart(const char *session_id, const char *mode) {
    char buf[84];
    snprintf(buf, 84, "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"start\",\"mode\":\"%s\"}", session_id, mode);
    _wssSendTxt(buf);
}

static void _sendListenStop(const char *session_id) {
    char buf[84];
    snprintf(buf, 84, "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"stop\"}", session_id);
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

    if (s_onGetBinData == NULL) {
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

static int _serverParseWsUrl(const char *url, urlPasts_t *parts) {
    if (!url || !parts) {
        return -1; // 无效参数
    }

    // 初始化结构体
    memset(parts, 0, sizeof(urlPasts_t));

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
        urlPasts_t parts;
        int ret = _serverParseWsUrl(url, &parts);
        if (ret == 0) {
            LOG_I("Scheme:%s Host:%s Path:%s", parts.scheme, parts.host, parts.path);
        } else {
            LOG_E("Unable to resolve this URL err:%d: %s", ret, parts.path);
        }

        rws_socket_set_scheme(s_socket, parts.scheme);
        rws_socket_set_host(s_socket, parts.host);
        rws_socket_set_path(s_socket, parts.path);
        rws_socket_set_port(s_socket, 80);

        char header[HEADER_BUF_SIZE];
        snprintf(header, HEADER_BUF_SIZE, "Content-Type: application/json\r\ndevice-id: %s\r\n", get_device_id_str());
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
            if (rbuffer_get_data_frames_num(s_rcvBdataRbuff) <= 0) {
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
                if (rbuffer_lock_front_data_frame(s_rcvTdataRbuff, &tdata, &size, 10) == 0) {
                    if (size > buf_size) {
                        char *tmp = realloc(buf, size);
                        if (tmp) {
                            buf = tmp;
                            buf_size = size;
                        } else {
                            rbuffer_unlock_and_pop_front(s_rcvTdataRbuff);
                            break;
                        }
                    }
                    memcpy(buf, tdata, size);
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
                               OS_MSecsToTicks(CONFIG_AUDIO_FRAME_DURATION));
            }

            if (OS_TimerIsValid(&s_handleBdataTimer) == false) {
                OS_TimerCreate(&s_handleBdataTimer,
                               OS_TIMER_ONCE,
                               _handleBdataTimerFunc,
                               NULL,
                               OS_MSecsToTicks(CONFIG_AUDIO_FRAME_DURATION));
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
            s_httpRegisterOtCnt = 0;

            if (err == SERVER_CONNECT_OK) {
                void *tmp = msg.data;
                msg.data = NULL;
                if (_serverRcvQueuePush(SERVER_RCV_EVENT_CALL_WSS_CONNECT, tmp, 0)) {
                    free(tmp);
                }
                break;
            }

            if (s_onConnectResult) {
                s_onConnectResult(msg.data, err);
            }

            s_serverStatus = SERVER_STATUS_CLOSE;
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
            break;
        }
        default:
            break;
        }

        if (msg.data) {
            OS_Free(msg.data);
        }
    }
}

void _serverSndThreadEntry(void *params) {
    (void)params;
    serverSndMsg_t msg;

    while (1) {
        if (OS_OK != OS_QueueReceive(&s_sndQueue, &msg, OS_MSecsToTicks(10000))) {
            if (rws_socket_is_connected(s_socket) == rws_true) {
                _sendHeartBeat("");
            }
            continue;
        }

        switch (msg.event) {
        case SERVER_SND_EVENT_MIC_START: {
            _sendListenStart("", s_listenMode == SERVER_DIALOGUE_MODE_MANUAL ? "manual" : "realtime");
            break;
        }

        case SERVER_SND_EVENT_MIC_STOP: {
            _sendListenStop("");
            break;
        }

        case SERVER_SND_EVENT_MIC_DATA: {
            uint8_t *mic_data;
            uint32_t mic_data_size = 0;
            if (rbuffer_lock_front_data_frame(s_sndMicdataRbuff, &mic_data, &mic_data_size, 10) == 0) {
                _wssSendBin((const char *)mic_data, mic_data_size);
                rbuffer_unlock_and_pop_front(s_sndMicdataRbuff);
            }

            if (s_listenMode == SERVER_DIALOGUE_MODE_REALTIME) {
                // realtime need send empty data
                s_sendEmptyDataCount = 40;
            } else {
                s_sendEmptyDataCount = 1;
            }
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
        case SERVER_SND_EVENT_REQ_BOUND_CODE: {
            const char *req_bound_code_data = "{\"type\":\"matchingCode\"}";
            _wssSendTxt(req_bound_code_data);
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
    if (s_serverStatus != SERVER_STATUS_CONNECTED) {
        return;
    }

    _serverSndQueuePush(SERVER_SND_EVENT_REQ_BOUND_CODE, NULL);
}

bool serverDialogueIsReady(void) {
    return rws_socket_is_connected(s_socket) == rws_true;
}

bool serverDialoguePrologueTrigger(void) {
    if (rws_socket_is_connected(s_socket) == rws_false) {
        return false;
    }

    _sendDeviceOn();

    return true;
}

void serverDialogueListenStart(serverDialogueMode_e mode) {
    s_listenMode = mode;
    if (rws_socket_is_connected(s_socket) == rws_false) {
        return;
    }

    _serverSndQueuePush(SERVER_SND_EVENT_MIC_START, NULL);
}

void serverDialogueListenDataSend(const uint8_t *data, uint16_t size) {
    if (rws_socket_is_connected(s_socket) == rws_false) {
        return;
    }

    if (0 == rbuffer_push_back(s_sndMicdataRbuff, data, size)) {
        if (OS_TimerIsActive(&s_sndMicDataTimer) == 0) {
            _serverSndQueuePush(SERVER_SND_EVENT_MIC_DATA, NULL);
        }
    }
}

void serverDialogueListenStop(void) {
    if (rws_socket_is_connected(s_socket) == rws_false) {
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
            _sendAbort("", NULL);
        }
    }
}

void serverOnDisconnect(void (*cb)(void)) { s_onDisconnect = cb; }
void serverOnConnectRusult(void (*cb)(const void *data, serverConnectErr_e err)) { s_onConnectResult = cb; }
void serverOnTransmitDone(void (*cb)(bool succ)) { s_onTransmitDone = cb; }
void serverOnGetDialogueSpeakData(void (*cb)(const uint8_t *data, uint32_t size)) { s_onGetBinData = cb; }
void serverOnGetDialogueInfo(void (*cb)(const char *data, serverDialogueInfo_e info)) { s_onGetDialogueInfo = cb; }
void serverOnGetOtherTxtData(void (*cb)(const char *name, const cJSON *root)) { s_onGetOtherTxtData = cb; }
