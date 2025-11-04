#include <stdbool.h>
#include "freertos_timer.h"
#include "servers/server_interface.h"
#include "osal/osal.h"
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"

#include "netif/ethernetif.h"
#include "lwip/tcpip.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "mbedtls/aes.h"

#include "mqtt_client.h"
#include "cJSON.h"
#include "network_manager.h"
#include "board_info.h"
#include "configuration.h"
#include "common.h"
#include "server_interface.h"
#include "mcp.h"

#define LOG_TAG     "[XZ]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

#define AES_NONCE_CNT_SIZE          (16)
#define AES_KEY_SIZE                (16)
#define UDP_RECV_BUF_SIZE           (256)

#define AUDIO_SAMPLE_RATE           (16000)
#define AUDIO_FRAME_DURATION        (40)

#define SERVER_NETWORK_TIMEOUT      (1500)

#define SERVER_REDIRECT_TO_LOCAL    (0)

#define ENABLE_SKIP_FRAMES_AT_DIALOG_START   (1)     // 是否启用对话开始跳过开始几帧数据的机制

#if SERVER_REDIRECT_TO_LOCAL
    #define SERVER_LOCAL_URL        "192.168.1.109"
    #define SERVER_LOCAL_PORT       (8999)
#endif

typedef struct
{
    char     session_id[10];

    char     udp_ser[18];
    uint16_t udp_port;
    char     udp_enc[16];
    char     udp_key[36];
    char     udp_nonce[36];

    uint16_t audio_sample;
    uint16_t audio_channel;
    uint16_t audio_duration;
}
hello_rsp_t;

typedef struct
{
    mbedtls_aes_context aes_ctx;
    uint8_t nonce_cnt[AES_NONCE_CNT_SIZE];
    uint8_t key[AES_KEY_SIZE];
}
aes_param_t;

typedef struct
{
    uint32_t local_seq;
    uint32_t remote_seq;
    uint32_t timestamp;
}
audio_param_t;

typedef struct
{
    int socket;
    struct sockaddr_in _cli;
    struct sockaddr_in _from;
    struct sockaddr_in _to;
}
udp_param_t;

typedef enum server_state
{
    SERVER_STATE_IDLE,
    SERVER_STATE_LISTENING,
    SERVER_STATE_SPEAKING,
}
server_state_t;

typedef struct
{
    hello_rsp_t   hello_rsp;
    aes_param_t   aes;
    audio_param_t audio;
    udp_param_t   udp;
    server_state_t state;
    uint32_t is_mqtt_connected  : 1;
    uint32_t is_session_valid   : 1;
    uint32_t is_session_creating: 1;
    uint32_t                    : 30;
}
xiaozhi_context_t;

typedef enum server_event
{
    SERVER_EVENT_MQTT_CONNECTED,
    SERVER_EVENT_MQTT_DISCONNECTED,
    SERVER_EVENT_SESSION_CREATE,
    SERVER_EVENT_SESSION_CREATE_TIMEOUT,
    SERVER_EVENT_SESSION_READY,
    SERVER_EVENT_SESSION_GOODBYE,
    SERVER_EVENT_SEND,
}
server_event_t;

typedef struct tx_packet
{
    bool is_audio;
    bool is_alloc;
    const uint8_t *data;
    uint16_t size;
}
tx_packet_t;

typedef struct
{
    server_event_t event;
    uint8_t *data;
    uint16_t size;
}
server_message_t;

void mqtt_incoming_pub_callback(char* topic, uint16_t topic_len, char* message, uint16_t message_len);
static void mqtt_connected_callback(void);
static void mqtt_disconnected_callback(void);

static mqtt_client_cfg_t g_mqtt_cfg =
{
    .connected_cb    = mqtt_connected_callback,
    .disconnected_cb = mqtt_disconnected_callback,
    .incoming_pub_cb = mqtt_incoming_pub_callback,
    .port            = 8883,
    .keepalive       = 90,
};
static xiaozhi_context_t g_xz_ctx = {0};
static OS_Queue_t q_message, q_tx;
static OS_Timer_t t_network;

#if defined (ENABLE_SKIP_FRAMES_AT_DIALOG_START) && ENABLE_SKIP_FRAMES_AT_DIALOG_START
#define SKIP_FRAMES_AT_DIALOG_START_NUM     (2)                     // 对话开始时跳过的帧数
#define SERVER_DIALOG_TIMEOUT               (1000)                  // 对话超时时间，每次云端播放结束后达到此时间认为下次下发的音频是新的对话开始
static OS_Timer_t t_session_tmo;
static char g_skip_audio_data = SKIP_FRAMES_AT_DIALOG_START_NUM;    // 跳过前几帧音频数据，避免杂音，测试无法完全避免
#endif

static void (*_on_connected)(bool connected) = NULL;
static void (*_on_active)(bool active) = NULL;
static void (*_on_transmit_done)(bool succ) = NULL;
static void (*_on_network_error)(const char *message) = NULL;
static int  (*_on_incoming_audio)(audio_container_t) = NULL;
static int  (*_on_incoming_abort)(void) = NULL;

static int server_message_send(server_event_t event, uint8_t *data, uint16_t size)
{
    server_message_t msg = { .event = event, .data = data, .size = size, };
    if (OS_OK != OS_QueueSend(&q_message, &msg, 0)) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_QueueSend event:%d failed\r\n", __func__, __LINE__, event);
    return 0;
}

/**
 * @addtogroup OPUS pack encrypt/decrypt
 * @{
 */
static int opus_packet_encrypt(aes_param_t *aes, audio_param_t *audio, uint8_t *data_in, uint16_t in_len, uint8_t *buf_out)
{
    *(uint16_t*)&(aes->nonce_cnt[2])  = htons(in_len);
    *(uint32_t*)&(aes->nonce_cnt[12]) = htonl(++audio->local_seq);
    memcpy(buf_out, aes->nonce_cnt, 16);

    size_t nc_off = 0;
    uint8_t stream_block[16] = {0};
    if (0 != mbedtls_aes_crypt_ctr(&aes->aes_ctx, in_len, &nc_off, aes->nonce_cnt, stream_block, data_in, (uint8_t*)&buf_out[16])) {
        LOG(LOG_LVL_INFO, "Failed to encrypt audio data");
        return -1;
    }
    // hexdump(1, "encrypt", buf_out, in_len +16);
    return 0;
}

static int opus_packet_decrypt(aes_param_t *aes, audio_param_t *audio, uint8_t *data_in, uint16_t in_len, uint8_t *buf_out)
{
    /* UDP Encrypted OPUS Packet Format:
    * |type 1u|flags 1u|payload_len 2u|ssrc 4u|timestamp 4u|sequence 4u| |payload|
    */
    if (in_len < 16) {
        LOG(LOG_LVL_INFO, "Invalid audio packet size: %d", in_len);
        return -1;
    }
    if (data_in[0] != 0x01) {
        LOG(LOG_LVL_INFO, "Invalid audio packet type: %x", data_in[0]);
        return -1;
    }

    // uint32_t timestamp = ntohl(*(uint32_t*)&data_in[8]);
    uint32_t sequence  = ntohl(*(uint32_t*)&data_in[12]);
    if (sequence < audio->remote_seq) {
        LOG(LOG_LVL_INFO, "RecvOPUS old seq: %ld, expected: %ld\r\n", sequence, audio->remote_seq);
        if (_on_transmit_done) _on_transmit_done(false);
        return -2;
    }
    if (sequence != audio->remote_seq + 1) {
        LOG(LOG_LVL_INFO, "RecvOPUS with wrong seq: %ld, expected: %ld\r\n", sequence, audio->remote_seq + 1);
        if (_on_transmit_done) _on_transmit_done(false);
    } else {
        if (_on_transmit_done) _on_transmit_done(true);
    }
    audio->remote_seq = sequence;

    uint32_t decrypted_size = in_len - 16;
    size_t nc_off = 0;
    uint8_t stream_block[16] = {0};

    uint8_t *nonce_cnt = data_in; //first 16 bytes [12bytes nonce][4bytes counter][raw_data]
    int ret = mbedtls_aes_crypt_ctr(&aes->aes_ctx, decrypted_size, &nc_off, nonce_cnt, stream_block, (uint8_t*)&data_in[16], buf_out);
    if (ret != 0) {
        LOG(LOG_LVL_INFO, "Failed to decrypt audio data, ret: %d\r\n", ret);
        return -3;
    }

    return 0;
}
/**
 * @}
 */

static int _mqtt_send_async(uint8_t *data, uint16_t len, bool is_alloc)
{
    tx_packet_t packet = { .data = data, .size = len, .is_alloc = is_alloc };
    if (!(packet.data)) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] mqtt NULL packet data\r\n", __func__, __LINE__);
    if (OS_OK != OS_QueueSend(&q_tx, (const void*)&packet, 0))
    {
        if (is_alloc) OS_Free(data);
        LOG(LOG_LVL_ERROR, "[%s-%d] mqtt tx queue post failed\r\n", __func__, __LINE__);
        return -1;
    }
    return server_message_send(SERVER_EVENT_SEND, NULL, 0);
}
#define mqtt_send_async(data, len, ...) _mqtt_send_async((uint8_t *)data, len, (true, ##__VA_ARGS__))

int send_json_mcp_message_alloc(const char * payload, int max_alloc_size) {
    char *json_str = OS_Malloc(max_alloc_size);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, max_alloc_size, "{\"session_id\":\"%s\",\"type\":\"mcp\",\"payload\":%s}", g_xz_ctx.hello_rsp.session_id, payload);
    return mqtt_send_async(json_str, strlen(json_str));
}

/**
 * @addtogroup Send Json message:   Client => Server
 * @{
 */
static int send_json_hello_req(void)
{
#define HELLO_STR "{\"type\":\"hello\",\"version\":3,\"transport\":\"udp\", \
\"audio_params\":{\"format\":\"opus\",\"sample_rate\":%d,\"channels\":1,\"frame_duration\":%d}, \
\"features\":{\"consistent_sample_rate\":true,\"mcp\":true}}"
    const int json_len = 220;
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, HELLO_STR, AUDIO_SAMPLE_RATE, AUDIO_FRAME_DURATION);
    return mqtt_send_async(json_str, strlen(json_str));
}

static int send_json_listen_start(char *session_id, const char *mode)
{
#define LISTEN_START_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"start\",\"mode\":\"%s\"}"
    const int json_len = 84;
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, LISTEN_START_STR, session_id, mode);
    return mqtt_send_async(json_str, strlen(json_str));
}

static int send_json_listen_stop(char *session_id)
{
#define LISTEN_STOP_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"stop\"}"
    const int json_len = 64;
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    snprintf(json_str, json_len, LISTEN_STOP_STR, session_id);
    return mqtt_send_async(json_str, strlen(json_str));
}

static int send_json_abort_speaking(char *session_id, const char *reason)
{
#define LISTEN_ABORT_STR "{\"session_id\":\"%s\",\"type\":\"abort\"}"
#define LISTEN_ABORT_REASON_STR "{\"session_id\":\"%s\",\"type\":\"abort\",\"reason\":\"%s\"}"
    const int json_len = 60 + (reason ? strlen(reason) : 0);
    char *json_str = OS_Malloc(json_len);
    if (!json_str) RETURN_LOG(LOG_LVL_ERROR, -1, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    if (reason) {
        snprintf(json_str, json_len, LISTEN_ABORT_REASON_STR, session_id, reason);
    } else {
        snprintf(json_str, json_len, LISTEN_ABORT_STR, session_id);
    }
    return mqtt_send_async(json_str, strlen(json_str));
}

/**
 * @}
 */

/**
 * @addtogroup Parse Json message:   Server => Client
 * @{
 */
static int parse_json_hello_rsp(const char *json_str)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        return -1;
    }

    hello_rsp_t *hello_rsp = &g_xz_ctx.hello_rsp;
    memset(hello_rsp, 0, sizeof(hello_rsp_t));
    cJSON *transport, *session_id, *udp_params, *audio_params;

    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (!type || !cJSON_IsString(type) || strcmp(type->valuestring, "hello") != 0) {
        goto __exit_err;
    }
    transport = cJSON_GetObjectItem(json, "transport");
    if (!transport || !cJSON_IsString(transport) || strcmp(transport->valuestring, "udp") != 0) {
        goto __exit_err;
    }

    /* session_id */
    session_id = cJSON_GetObjectItem(json, "session_id");
    if (session_id && cJSON_IsString(session_id)) {
        strncpy(hello_rsp->session_id, session_id->valuestring, sizeof(hello_rsp->session_id) - 1);
    } else {
        goto __exit_err;
    }

    /* udp */
    udp_params = cJSON_GetObjectItem(json, "udp");
    if (udp_params) {
        cJSON *server     = cJSON_GetObjectItem(udp_params, "server");
        cJSON *port       = cJSON_GetObjectItem(udp_params, "port");
        cJSON *encryption = cJSON_GetObjectItem(udp_params, "encryption");
        cJSON *key        = cJSON_GetObjectItem(udp_params, "key");
        cJSON *nonce      = cJSON_GetObjectItem(udp_params, "nonce");

        if (server     && cJSON_IsString(server) && \
            port       && cJSON_IsNumber(port) && \
            encryption && cJSON_IsString(encryption) && \
            key        && cJSON_IsString(key) && \
            nonce      && cJSON_IsString(nonce))
        {
            strncpy(hello_rsp->udp_ser, server->valuestring, sizeof(hello_rsp->udp_ser) - 1);
            hello_rsp->udp_port = port->valueint;
            strncpy(hello_rsp->udp_enc, encryption->valuestring, sizeof(hello_rsp->udp_enc) - 1);
            strncpy(hello_rsp->udp_key, key->valuestring, sizeof(hello_rsp->udp_key) - 1);
            strncpy(hello_rsp->udp_nonce, nonce->valuestring, sizeof(hello_rsp->udp_nonce) - 1);

            ln_str2bytes((uint8_t *)g_xz_ctx.aes.key, hello_rsp->udp_key);
            ln_str2bytes((uint8_t *)g_xz_ctx.aes.nonce_cnt, hello_rsp->udp_nonce);
        } else {
            goto __exit_err;
        }
    } else {
        goto __exit_err;
    }

    /* audio_params */
    audio_params = cJSON_GetObjectItem(json, "audio_params");
    if (audio_params) {
        cJSON *sample_rate    = cJSON_GetObjectItem(audio_params, "sample_rate");
        cJSON *channels       = cJSON_GetObjectItem(audio_params, "channels");
        cJSON *frame_duration = cJSON_GetObjectItem(audio_params, "frame_duration");

        if (sample_rate    && cJSON_IsNumber(sample_rate) && \
            channels       && cJSON_IsNumber(channels) && \
            frame_duration && cJSON_IsNumber(frame_duration))
        {
            hello_rsp->audio_sample   = sample_rate->valueint;
            hello_rsp->audio_channel  = channels->valueint;
            hello_rsp->audio_duration = frame_duration->valueint;
        } else {
            goto __exit_err;
        }
    } else {
        goto __exit_err;
    }

    cJSON_Delete(json);
    return 0;
__exit_err:
    cJSON_Delete(json);
    return -1;
}

static int parse_json_iot(const char *json_str)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        return -1;
    }

    char *curr_session_id;
    cJSON *session_id, *descriptors, *states;
    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (!type || !cJSON_IsString(type) || strcmp(type->valuestring, "iot") != 0) {
        goto __exit_err;
    }

    curr_session_id = g_xz_ctx.hello_rsp.session_id;
    session_id = cJSON_GetObjectItem(json, "session_id");
    if (!session_id || !cJSON_IsString(session_id) || strcmp(session_id->valuestring, curr_session_id) != 0) {
        goto __exit_err;
    }

    descriptors = cJSON_GetObjectItem(json, "descriptors");
    states      = cJSON_GetObjectItem(json, "states");
    if (descriptors && cJSON_IsString(descriptors)) {
        //TODO:
        LOG(LOG_LVL_INFO, "[%s-%d] IoT:%s\r\n", __func__, __LINE__, descriptors->valuestring);
    } else if (states && cJSON_IsString(states)) {
        //TODO:
        LOG(LOG_LVL_INFO, "[%s-%d] IoT:%s\r\n", __func__, __LINE__, states->valuestring);
    }

    cJSON_Delete(json);
    return 0;
__exit_err:
    cJSON_Delete(json);
    return -1;
}

static int parse_mqtt_msg(const char *json_str)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        return -1;
    }

    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (type && cJSON_IsString(type))
    {
        if (strcmp(type->valuestring, "hello") == 0) {
            if (0 == parse_json_hello_rsp(json_str)) {
                server_message_send(SERVER_EVENT_SESSION_READY, NULL, 0);
            }
        } else if(strcmp(type->valuestring, "goodbye") == 0) {
            server_message_send(SERVER_EVENT_SESSION_GOODBYE, NULL, 0);
        } else if(strcmp(type->valuestring, "iot") == 0) {
            parse_json_iot(json_str);
        } else if(strcmp(type->valuestring, "mcp") == 0) {
            parse_json_mcp(json);
        } else {
            //TODO:
        }
    }
    cJSON_Delete(json);
    return 0;
}

/**
 * @}
 */


/******************************************************************************/
/*                 MQTT client  callback                                      */
/******************************************************************************/
void mqtt_incoming_pub_callback(char* topic, uint16_t topic_len, char* message, uint16_t message_len)
{
    (void)(topic);
    (void)(topic_len);
#if 1
    char *message_str = OS_Malloc(message_len + 1);
    if (message_str) {
        strncpy(message_str, message, message_len);
        message_str[message_len] = '\0';

        LOG(LOG_LVL_INFO, "[XZ-RECV] %s\r\n", message_str);
        OS_Free(message_str);
    }
#endif
    parse_mqtt_msg((const char *)message);
}

static void mqtt_connected_callback(void) {
    netconfig_send_successful();
    server_message_send(SERVER_EVENT_MQTT_CONNECTED, NULL, 0);
}

static void mqtt_disconnected_callback(void) {
    server_message_send(SERVER_EVENT_MQTT_DISCONNECTED, NULL, 0);
}


/******************************************************************************/
/*                  UDP init/deinit/send/recv_task                            */
/******************************************************************************/
static void audio_udp_init(udp_param_t *udp, hello_rsp_t *hello_rsp)
{
    int so_reuseaddr = 1;
    tcpip_ip_info_t ip_info = {0};
    netdev_get_ip_info(NETIF_IDX_STA, &ip_info);

    memset(&udp->_cli, 0, sizeof(struct sockaddr_in));
    udp->_cli.sin_family      = AF_INET;
    udp->_cli.sin_port        = htons(hello_rsp->udp_port);
    udp->_cli.sin_addr.s_addr = ip_info.ip.addr;

    memset(&udp->_from, 0, sizeof(struct sockaddr));
    udp->_from.sin_family      = AF_INET;
    udp->_from.sin_port        = htons(hello_rsp->udp_port);
    udp->_from.sin_addr.s_addr = htonl(INADDR_ANY);

    memset(&udp->_to, 0, sizeof(struct sockaddr));
    udp->_to.sin_family      = AF_INET;
    udp->_to.sin_port        = htons(hello_rsp->udp_port);
    udp->_to.sin_addr.s_addr = ipaddr_addr((const char *)hello_rsp->udp_ser);

    udp->socket = socket(AF_INET, SOCK_DGRAM, 0);
    setsockopt(udp->socket, SOL_SOCKET, SO_REUSEADDR, &so_reuseaddr, sizeof(so_reuseaddr));

    int flags = fcntl(udp->socket, F_GETFL, 0);
    fcntl(udp->socket, F_SETFL, flags | O_NONBLOCK);

    if(bind(udp->socket, (struct sockaddr*)&udp->_cli, sizeof(struct sockaddr_in)) < 0) {
        LOG(LOG_LVL_ERROR, "Cannot bind the socket with the address!\r\n");
    }
}

static void audio_udp_deinit(udp_param_t *udp)
{
    if (udp->socket != -1) {
        close(udp->socket);
        udp->socket = -1;
    }
}

static void audio_40ms_80byte_send(const uint8_t *buf, uint16_t len)
{
#if !SERVER_REDIRECT_TO_LOCAL
    static uint8_t buf_out[100];
    memset(buf_out, 0, sizeof(buf_out));
    opus_packet_encrypt(&g_xz_ctx.aes, &g_xz_ctx.audio, (uint8_t *)buf, len, buf_out);

    uint8_t *send_buf = buf_out;
    uint16_t send_len = len + 16;
#else
    uint8_t *send_buf = (uint8_t *)buf;
    uint16_t send_len = len;
#endif
    int ret = sendto(g_xz_ctx.udp.socket, send_buf, send_len, 0, (struct sockaddr*)&g_xz_ctx.udp._to, sizeof(struct sockaddr_in));
    if (_on_transmit_done) _on_transmit_done((ret >= 0));
    if(ret < 0) {
        LOG(LOG_LVL_INFO, "Send data error!\r\n");
    } else {
        // LOG(LOG_LVL_INFO, "[XZ-SEND] Total %d bytes send!\r\n", send_len);
    }
}

static void audio_send(const uint8_t *buf, uint16_t len)
{
#define _40MS_BYTES  80
    uint16_t _40ms_cnt = len / _40MS_BYTES; //40ms=> 80byte
    uint8_t  remainder = len % _40MS_BYTES;

    for(uint16_t i = 0; i < _40ms_cnt; i++) {
        audio_40ms_80byte_send((buf + i*80), _40MS_BYTES);
    }

    if (remainder > 0) {
        audio_40ms_80byte_send((buf + _40ms_cnt*80), remainder);
    }
}

static int server_if_init(void)
{
    memset(g_xz_ctx.aes.key, 0, AES_KEY_SIZE);
    memset(g_xz_ctx.aes.nonce_cnt, 0, AES_NONCE_CNT_SIZE);
    g_xz_ctx.udp.socket    = -1;
#if defined(CONFIG_LICENSE_ENABLE) && CONFIG_LICENSE_ENABLE
    g_mqtt_cfg.hostname        = CFG.mqtt.hostname;
    g_mqtt_cfg.client_id       = CFG.mqtt.client_id;
    g_mqtt_cfg.username        = CFG.mqtt.username;
    g_mqtt_cfg.password        = CFG.mqtt.password;
#else
    g_mqtt_cfg.hostname        = "mqtt.xiaozhi.me";
    g_mqtt_cfg.client_id       = "GID_test@@@78_1c_3c_4b_51_78@@@7b94d69a-9808-4c59-9c9b-704333b38aff";
    g_mqtt_cfg.username        = "eyJpcCI6IjExNi4yMzcuMjI4LjEzMCJ9";
    g_mqtt_cfg.password        = "V98oD/iz2QFBxmgjAhvhzPUCaZ8+9gclxO3ZwmtY1OQ=";
#endif /* CONFIG_LICENSE_ENABLE */
#if SERVER_REDIRECT_TO_LOCAL
    hello_rsp_t rsp = { .udp_port = SERVER_LOCAL_PORT, .udp_ser  = SERVER_LOCAL_URL, };
    audio_udp_init(&g_xz_ctx.udp, &rsp);
#else
    creat_mqtt_task(&g_mqtt_cfg);
#endif
    return 0;
}

static void server_on_network_timeout_callback(void *params)
{
    (void)(params);
    if (g_xz_ctx.is_session_creating)
    {
        g_xz_ctx.is_session_creating = false;
        server_message_send(SERVER_EVENT_SESSION_CREATE_TIMEOUT, NULL, 0);
    }
}

#if defined (ENABLE_SKIP_FRAMES_AT_DIALOG_START) && ENABLE_SKIP_FRAMES_AT_DIALOG_START
static void server_on_session_timeout_callback(void *params)
{
    (void)(params);
    LOG(LOG_LVL_INFO, "[XZ] Session timeout, Reset skip num.\r\n");
    g_skip_audio_data = SKIP_FRAMES_AT_DIALOG_START_NUM;
}
#endif

static inline bool server_is_connected(void)
{
    return (g_xz_ctx.is_mqtt_connected && g_xz_ctx.is_session_valid);
}


static void server_task_entry(void *params)
{
    (void)(params);
    server_message_t message;
    xiaozhi_context_t *xz = &g_xz_ctx;

    server_if_init();

    while(1)
    {
        if(OS_OK != OS_QueueReceive(&q_message, &message, OS_WAIT_FOREVER)) continue;

        switch(message.event)
        {
            case SERVER_EVENT_MQTT_CONNECTED:
                xz->is_mqtt_connected = true;
                xz->is_session_valid = false;
                if (_on_connected) _on_connected(true);
                break;
            case SERVER_EVENT_MQTT_DISCONNECTED:
                xz->is_mqtt_connected = false;
                xz->is_session_valid = false;
                mbedtls_aes_free(&xz->aes.aes_ctx);
                audio_udp_deinit(&xz->udp);
                if (_on_active) _on_active(false);
                if (_on_connected) _on_connected(false);
                break;
            case SERVER_EVENT_SESSION_GOODBYE:
                xz->is_session_valid = false;
                mbedtls_aes_free(&xz->aes.aes_ctx);
                audio_udp_deinit(&xz->udp);
                if (_on_active) _on_active(false);
                break;
            case SERVER_EVENT_SESSION_CREATE:
                if (!xz->is_mqtt_connected) {
                    LOG(LOG_LVL_ERROR, "[XZ] mqtt not connected");
                    break;
                }
                if (xz->is_session_valid) {
                    LOG(LOG_LVL_WARN, "[XZ] session already valid");
                    break;
                }
                g_xz_ctx.is_session_creating = true;
                send_json_hello_req();
                OS_TimerStart(&t_network);
                break;
            case SERVER_EVENT_SESSION_CREATE_TIMEOUT:
                if (_on_network_error) _on_network_error("Session create timeout");
                break;
            case SERVER_EVENT_SESSION_READY:
                OS_TimerStop(&t_network);
                g_xz_ctx.is_session_creating = false;
                if (!xz->is_mqtt_connected) {
                    LOG(LOG_LVL_ERROR, "[XZ] mqtt not connected");
                    break;
                }
                mbedtls_aes_init(&xz->aes.aes_ctx);
                mbedtls_aes_setkey_enc(&xz->aes.aes_ctx, (const uint8_t*)xz->aes.key, 128);
                audio_udp_init(&xz->udp, &xz->hello_rsp);
                xz->audio.remote_seq = 0;
                xz->is_session_valid = true;
                if (_on_active) _on_active(true);
                break;
            case SERVER_EVENT_SEND:
            {
                tx_packet_t packet = {0};
                if (OS_OK != OS_QueueReceive(&q_tx, &packet, 0)) break;
                if (!packet.data) break;
                if (packet.is_audio) {
                    // LOG(LOG_LVL_INFO, "[XZ-SEND] Audio %p %d bytes\r\n", packet.data, packet.size);
                    audio_send(packet.data, packet.size);
                } else {
                    LOG(LOG_LVL_INFO, "[XZ-SEND] :JSON %s\r\n", (const char *)packet.data);
#if !SERVER_REDIRECT_TO_LOCAL
                    if (__mqtt_cli_publish("device-server", (const char *)packet.data, packet.size, 0, 0))
                        LOG(LOG_LVL_ERROR, "[%s-%d] MQTT send failed\r\n", __func__, __LINE__);
#endif
                }
                if (packet.is_alloc) OS_Free((void *)packet.data);
                break;
            }
            default:
                break;
        }
    }
}

static void udp_rx_task_entry(void *params)
{
    (void)(params);
    xiaozhi_context_t *xz = &g_xz_ctx;
    socklen_t addr_len = sizeof(struct sockaddr_in);
    static uint8_t temp_out[UDP_RECV_BUF_SIZE];
    static uint8_t udp_recv[UDP_RECV_BUF_SIZE];


    LOG(LOG_LVL_INFO, "server init heap: %d\r\n", OS_GetFreeHeapSize());

    while(1)
    {
#if !SERVER_REDIRECT_TO_LOCAL
        if (server_is_connected() && (xz->udp.socket != -1))
#endif
        {
            int rcv_size = recvfrom(xz->udp.socket, udp_recv, UDP_RECV_BUF_SIZE, 0, (struct sockaddr*)&xz->udp._from, &addr_len);
            if(rcv_size > 0)
            {
#if defined (ENABLE_SKIP_FRAMES_AT_DIALOG_START) && ENABLE_SKIP_FRAMES_AT_DIALOG_START
                OS_TimerStart(&t_session_tmo);
#endif
                // LOG(LOG_LVL_INFO, "udp recv %d bytes.\r\n", rcv_size);
                memset(temp_out, 0, sizeof(temp_out));
#if SERVER_REDIRECT_TO_LOCAL
                LOG_HEX("UDPRX", 32, udp_recv, rcv_size);
                rcv_size += 16;
                memcpy(temp_out, udp_recv, rcv_size);
#else
                opus_packet_decrypt(&xz->aes, &xz->audio, udp_recv, rcv_size, temp_out);
#endif
#if defined (ENABLE_SKIP_FRAMES_AT_DIALOG_START) && ENABLE_SKIP_FRAMES_AT_DIALOG_START
                if (g_skip_audio_data > 0) {
                    g_skip_audio_data--;
                    LOG(LOG_LVL_INFO, "[XZ] Skip audio frame, remain num:%d\r\n", g_skip_audio_data);
                    continue;
                }
#endif
                audio_container_t container =
                {
                    .data = (const char *)temp_out,
                    .size = (rcv_size - 16),
                    .codec = "opus",
                };
                if (_on_incoming_audio) _on_incoming_audio(container);
            }
            else
            {
                OS_MsDelay(20);
                //LOG(LOG_LVL_INFO, "udp recv error.\r\n");
            }
        }
        OS_MsDelay(10);
    }
}

int server_init(void)
{
    static bool _inited = false;
    static OS_Thread_t g_ser_task_thread;
    static OS_Thread_t g_udp_rx_task_thread;

    if (_inited) return 0;
    _inited = true;

    LN_ASSERT(OS_OK == OS_QueueCreate(&q_message, 24, sizeof(server_message_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_tx, 16, sizeof(tx_packet_t)));
    LN_ASSERT(OS_OK == OS_TimerCreate(&t_network, OS_TIMER_ONCE, server_on_network_timeout_callback, NULL, SERVER_NETWORK_TIMEOUT));
#if defined (ENABLE_SKIP_FRAMES_AT_DIALOG_START) && ENABLE_SKIP_FRAMES_AT_DIALOG_START
    LN_ASSERT(OS_OK == OS_TimerCreate(&t_session_tmo, OS_TIMER_ONCE, server_on_session_timeout_callback, NULL, SERVER_DIALOG_TIMEOUT));
#endif

    LN_ASSERT(OS_OK == OS_ThreadCreate(&g_ser_task_thread
                        , "XZ_Ser"
                        , server_task_entry
                        , NULL
                        , OS_PRIORITY_ABOVE_NORMAL
                        , 2*1024)
    );
    LN_ASSERT(OS_OK == OS_ThreadCreate(&g_udp_rx_task_thread
                        , "XZ_UDP_RX"
                        , udp_rx_task_entry
                        , NULL
                        , OS_PRIORITY_NORMAL
                        , 1024)
    );

    return 0;
}

int server_send_start_listening(void)
{
    #define SERVER_LISTEN_MODE_AUTO         "auto"
    #define SERVER_LISTEN_MODE_MANUAL       "manual"
    #define SERVER_LISTEN_MODE_REALTIME     "realtime"
    if (!server_is_connected()) server_connect();
    return send_json_listen_start(g_xz_ctx.hello_rsp.session_id, SERVER_LISTEN_MODE_AUTO);
}

int server_connect(void)
{
#if SERVER_REDIRECT_TO_LOCAL
    return 0;
#endif
    if (server_is_connected()) return 0;
    if (g_xz_ctx.is_session_creating) RETURN_LOG(LOG_LVL_INFO, 0, "[XZ] Session already creating\r\n");
    return server_message_send(SERVER_EVENT_SESSION_CREATE, NULL, 0);
}

int server_send_audio(const uint8_t *data, uint16_t len)
{
    tx_packet_t packet = {0};
    if (NULL == data || 0 == len) return -1;
    if (!server_is_connected()) server_connect();
    packet.is_audio = true;
    packet.is_alloc = true;
    packet.data = data;
    packet.size = len;
    if (OS_OK != OS_QueueSend(&q_tx, &packet, 0))
    {
        OS_Free((void *)data);
        LOG(LOG_LVL_ERROR, "[%s-%d] Audio queue send failed\r\n", __func__, __LINE__);
    }
    return server_message_send(SERVER_EVENT_SEND, NULL, 0);
}

int server_send_stop_listening(void)
{
    if (!server_is_connected()) server_connect();
    return send_json_listen_stop(g_xz_ctx.hello_rsp.session_id);
}

int server_send_abort_speaking(const char *reason)
{
    if (!server_is_connected()) server_connect();
    if (_on_incoming_abort) _on_incoming_abort();
    return send_json_abort_speaking(g_xz_ctx.hello_rsp.session_id, reason);
}

void server_on_connected(void (*cb)(bool connected)) { _on_connected = cb; }
void server_on_active(void (*cb)(bool active)) { _on_active = cb; }
void server_on_transmit_done(void (*cb)(bool succ)) { _on_transmit_done = cb; }
void server_on_error(void (*cb)(const char *message)) { _on_network_error = cb; }
void server_on_incoming_audio(int (*cb)(audio_container_t)) { _on_incoming_audio = cb;}
void server_on_incoming_abort(int (*cb)(void)) { _on_incoming_abort = cb; }
void server_on_volume_changed(void (*cb)(int)) { mcp_tools_on_volume_changed(cb); }
