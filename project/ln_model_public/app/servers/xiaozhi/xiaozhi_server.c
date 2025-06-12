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

#include "smartbot/smartbot.h"
#include "audio/audio_buffer.h"

#include "mqtt_client.h"
#include "cJSON.h"
#include "net_config.h"
#include "ota_activate.h"

typedef struct {
    char     session_id[10];
    
    char     udp_ser[18];
    uint16_t udp_port;
    char     udp_enc[16];
    char     udp_key[36];
    char     udp_nonce[36];

    uint16_t audio_sample;
    uint16_t audio_channel;
    uint16_t audio_duration;    
} hello_rsp_t;

typedef struct {
    mbedtls_aes_context aes_ctx;
    uint8_t *nonce_cnt; //（OS_Malloc）16 bytes align 4byte
    uint8_t *key;       //（OS_Malloc）16 bytes align 4byte
} aes_param_t;

typedef struct {
    uint32_t local_seq;
    uint32_t remote_seq;
    uint32_t timestamp;
} audio_param_t;

typedef struct {
    int       socket;
    uint8_t  *recv_buf; //（OS_Malloc）256 bytes align 4byte

    struct sockaddr_in _cli;
    struct sockaddr_in _from;
    struct sockaddr_in _to;
} udp_param_t;

typedef struct {
    hello_rsp_t   hello_rsp;
    aes_param_t   aes;
    audio_param_t audio;
    udp_param_t   udp;
    bool           is_mqtt_connected;
    bool           IsAudioChannelOpened; // is_session_valid
    bool           IsAudioChannelBusy;
    device_state_t state;
} xiaozhi_context_t;

xiaozhi_context_t g_xz_ctx = {0};
#define AES_NONCE_CNT_SIZE  16
#define AES_KEY_SIZE        16
#define UDP_RECV_BUF_SIZE   256
char *pub_topic = "device-server";

#define SERVER_DO_CALL   if (on_state_changed) on_state_changed
static on_server_state_changed_t on_state_changed;

//11:22:33:44:55:66 JDG Activate device
//mqtt_client_cfg_t g_mqtt_cfg = {
//    .hostname  = "mqtt.xiaozhi.me",
//    .port      = 8883,
//    .keepalive = 90,
//    .client_id = "GID_test@@@11_22_33_44_55_66@@@7b94d69a-9808-4c59-9c9b-704333b38aff",
//    .username  = "eyJpcCI6IjExNi4yMzcuMjI4LjEzMCJ9",
//    .password  = "QYFk283hq8wp41Bsxbi2Fw+qBGGAIzAE47p+cKhYK1c=",
//};

// //78:1c:3c:4b:51:78 doit-ai-01-kit WL Activate device
// mqtt_client_cfg_t g_mqtt_cfg = {
//     .hostname  = "mqtt.xiaozhi.me",
//     .port      = 8883,
//     .keepalive = 90,
//     .client_id = "GID_test@@@78_1c_3c_4b_51_78@@@7b94d69a-9808-4c59-9c9b-704333b38aff",
//     .username  = "eyJpcCI6IjExNi4yMzcuMjI4LjEzMCJ9",
//     .password  = "V98oD/iz2QFBxmgjAhvhzPUCaZ8+9gclxO3ZwmtY1OQ=",
// };

// //34:cd:b0:b2:49:60 (虾哥 Mini C3 红色)
// mqtt_client_cfg_t g_mqtt_cfg = {
//     .hostname  = "mqtt.xiaozhi.me",
//     .port      = 8883,
//     .keepalive = 90,
//     .client_id = "GID_test@@@34_cd_b0_b2_49_60@@@7b94d69a-9808-4c59-9c9b-704333b38aff",
//     .username  = "eyJpcCI6IjExNi4yMzcuMjI4LjEzMCJ9",
//     .password  = "H40/lcDh81kWvGphnx8MKwSXKaEf/Y//3sLYYrWA1is=",
// };

static mqtt_client_cfg_t g_mqtt_cfg = {0};
static void mqtt_client_param_update(void) {
    http_post_rsp_t * http_rsp = get_http_post_result();

    g_mqtt_cfg.hostname  = http_rsp->mqtt_endpoint;
    g_mqtt_cfg.port      = 8883;
    g_mqtt_cfg.keepalive = 90;
    g_mqtt_cfg.client_id = http_rsp->mqtt_client_id;
    g_mqtt_cfg.username  = http_rsp->mqtt_username;
    g_mqtt_cfg.password  = http_rsp->mqtt_password;
}

typedef enum {
    SERVER_CONNECTED,
    SERVER_DISCONNECTED,
    SERVER_SESSION_CREATE,
    SERVER_SESSION_READY,
    SERVER_SESSION_GOODBYE,

    SERVER_TTS_START,
    SERVER_TTS_STOP,
} server_msg_id_t;


/******************************************************************************/
/*                      msg queue                                             */
/******************************************************************************/
typedef struct
{
    uint16_t  id;
    uint16_t  len;
    void     *msg;
} _msg_t;
#define _MSG_QUEUE_SIZE    (24)
static OS_Queue_t _msg_queue;

static void _msg_queue_send(uint16_t id, uint16_t length, void *msg) {
    _msg_t usr_msg;
    usr_msg.id = id;
    usr_msg.len = length;
    usr_msg.msg = msg;
    OS_QueueSend(&_msg_queue, &usr_msg, OS_WAIT_FOREVER);
}

static int _msg_queue_recv(void *msg, uint32_t timeout) {
    return OS_QueueReceive(&_msg_queue, msg, timeout);
}

/******************************************************************************/
/*                      OPUS pack encrypt/decrypt                             */
/******************************************************************************/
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
        return -2;
    }
    if (sequence != audio->remote_seq + 1) {
        LOG(LOG_LVL_INFO, "RecvOPUS with wrong seq: %ld, expected: %ld\r\n", sequence, audio->remote_seq + 1);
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

/******************************************************************************/
/*                 Send Json message:   Client => Server                      */
/******************************************************************************/
static int send_json_hello_req(uint16_t sample_rate, uint8_t frame_duration);
static int send_json_listen_start(char *session_id, const char *mode);
static int send_json_listen_stop(char *session_id);
static int send_json_listen_detect(char *session_id, const char *text);
static int send_json_abort_speaking(char *session_id, const char *reason);

static int send_json_hello_req(uint16_t sample_rate, uint8_t frame_duration)
{
#define HELLO_STR "{\"type\":\"hello\",\"version\":%d,\"transport\":\"%s\", \
\"audio_params\":{\"format\":\"opus\",\"sample_rate\":%d,\"channels\":1,\"frame_duration\":%d}, \
\"features\":{\"consistent_sample_rate\":true}}"

    char *json_str = OS_Malloc(220);
    if (json_str) {
        snprintf(json_str, 220, HELLO_STR, 3, "udp", sample_rate, frame_duration); //version: 1, transport: udp, sample_rate: 16000, frame_duration: 40
        __mqtt_cli_publish((const char*)pub_topic, (const char *)json_str, strlen(json_str), 0, 0);
        OS_Free(json_str);
        return 0;
    }
    LOG(LOG_LVL_ERROR, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    return -1;
}

static int send_json_iot_descriptors(char *session_id)
{
#define IOT_STR "{\"session_id\":\"%s\",\"type\":\"iot\",\"update\":true,\"descriptors\":\
[{\"name\":\"Speaker\",\"description\":\"扬声器\",\"properties\":{\
\"volume\":{\"description\":\"当前音量值\",\"type\":\"number\"}},\
\"methods\":{\"SetVolume\":{\"description\":\"设置音量\",\
\"parameters\":{\"volume\":{\"description\":\"0到100之间的整数\",\"type\":\"number\"}}}}}]}"

    char *json_str = OS_Malloc(350);
    if (json_str) {
        snprintf(json_str, 350, IOT_STR, session_id);
        __mqtt_cli_publish((const char*)pub_topic, (const char *)json_str, strlen(json_str), 0, 0);
        OS_Free(json_str);
        return 0;
    }
    LOG(LOG_LVL_ERROR, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    return -1;
}

static int send_json_iot_states(char *session_id, uint8_t volumn)
{
#define IOT_STATE_STR "{\"session_id\":\"%s\",\"type\":\"iot\",\"update\":true,\"states\":[{\"name\":\"Speaker\",\"state\":{\"volume\":%d}}]}"

    char *json_str = OS_Malloc(120);
    if (json_str) {
        snprintf(json_str, 120, IOT_STATE_STR, session_id, volumn);
        __mqtt_cli_publish((const char*)pub_topic, (const char *)json_str, strlen(json_str), 0, 0);
        OS_Free(json_str);
        return 0;
    }
    LOG(LOG_LVL_ERROR, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    return -1;
}

static int send_json_listen_start(char *session_id, const char *mode)
{
#define LISTEN_START_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"start\",\"mode\":\"%s\"}"

    char *json_str = OS_Malloc(84);
    if (json_str) {
        snprintf(json_str, 84, LISTEN_START_STR, session_id, mode);    
        __mqtt_cli_publish((const char*)pub_topic, (const char *)json_str, strlen(json_str), 0, 0);
        OS_Free(json_str);
        return 0;
    }
    LOG(LOG_LVL_ERROR, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    return -1;
}

static int send_json_listen_stop(char *session_id)
{
#define LISTEN_STOP_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"stop\"}"

    char *json_str = OS_Malloc(64);
    if (json_str) {
        snprintf(json_str, 64, LISTEN_STOP_STR, session_id);    
        __mqtt_cli_publish((const char*)pub_topic, (const char *)json_str, strlen(json_str), 0, 0);
        OS_Free(json_str);
        return 0;
    }
    LOG(LOG_LVL_ERROR, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    return -1;
}

static int send_json_listen_detect(char *session_id, const char *text)
{
#define LISTEN_DETECT_STR "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"detect\",\"text\":\"%s\"}"

    uint16_t text_len = strlen(text);
    char *json_str = OS_Malloc(84 + text_len);
    if (json_str) {
        snprintf(json_str, (84 + text_len), LISTEN_DETECT_STR, session_id, text);    
        __mqtt_cli_publish((const char*)pub_topic, (const char *)json_str, strlen(json_str), 0, 0);
        OS_Free(json_str);
        return 0;
    }
    LOG(LOG_LVL_ERROR, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    return -1;
}

static int send_json_abort_speaking(char *session_id, const char *reason)
{
#define LISTEN_ABORT_STR "{\"session_id\":\"%s\",\"type\":\"abort\"}"
#define LISTEN_ABORT_REASON_STR "{\"session_id\":\"%s\",\"type\":\"abort\",\"reason\":\"%s\"}"

    char *json_str = OS_Malloc(84);
    if (json_str) {
        if (reason) {
            snprintf(json_str, (84), LISTEN_ABORT_REASON_STR, session_id, reason);
        } else {
            snprintf(json_str, (84), LISTEN_ABORT_STR, session_id);
        }
        __mqtt_cli_publish((const char*)pub_topic, (const char *)json_str, strlen(json_str), 0, 0);
        OS_Free(json_str);
        return 0;
    }
    LOG(LOG_LVL_ERROR, "[%s-%d] OS_Malloc failed\r\n", __func__, __LINE__);
    return -1;
}


int server_if_listen_start(server_listen_mode_t mode) {
    const char *mode_str[] = {"auto", "manual", "realtime"};
    return send_json_listen_start(g_xz_ctx.hello_rsp.session_id, mode_str[mode]);
}

int server_if_listen_stop(void) {
    return send_json_listen_stop(g_xz_ctx.hello_rsp.session_id);
}

int server_if_listen_detect(const char *wake_word) {
    return send_json_listen_detect(g_xz_ctx.hello_rsp.session_id, (wake_word ? wake_word : ""));
}

int server_if_send_abort(const char *reason) {
    if (!server_if_is_audio_channel_opened() || g_xz_ctx.state != DEV_STATE_SPEAKING) return -1;
    return send_json_abort_speaking(g_xz_ctx.hello_rsp.session_id, reason);
}

/******************************************************************************/
/*                 Parse Json message:   Server => Client                     */
/******************************************************************************/
static int parse_json_hello_rsp(const char *json_str);
static int parse_json_tts(const char *json_str);
static int parse_json_iot(const char *json_str);
static int parse_json_llm(const char *json_str);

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

static int parse_json_tts(const char *json_str)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        return -1;
    }

    cJSON *state, *text;
    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (!type || !cJSON_IsString(type) || strcmp(type->valuestring, "tts") != 0) {
        goto __exit_err;
    }
    
    state = cJSON_GetObjectItem(json, "state");
    if (state && cJSON_IsString(state))
    {
        if (strcmp(state->valuestring, "start") == 0) {
            //TODO:
            g_xz_ctx.state = DEV_STATE_SPEAKING;
            _msg_queue_send(SERVER_TTS_START, 0, NULL);
        } else if(strcmp(state->valuestring, "stop") == 0) {
            //TODO:
            g_xz_ctx.state = DEV_STATE_STANDBY;
            _msg_queue_send(SERVER_TTS_STOP, 0, NULL);
        } else if(strcmp(state->valuestring, "sentence_start") == 0) {
            //TODO:
        } else {        
            goto __exit_err;
        }
    } else {
        goto __exit_err;
    }

    text = cJSON_GetObjectItem(json, "text");
    if (text && cJSON_IsString(text)) {
        //TODO: LCD display text
        //LOG(LOG_LVL_INFO, "[%s-%d] TEXT:%s\r\n", __func__, __LINE__, text->valuestring);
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
    cJSON *session_id, *descriptors, *states, *commands;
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

    commands = cJSON_GetObjectItem(json, "commands");
    if (commands && cJSON_IsArray(commands)) {
        // 从commands数组中取出第一个item
        cJSON *first_command = cJSON_GetArrayItem(commands, 0);
        if (first_command && cJSON_IsObject(first_command)) {
            // 取出parameters对象
            cJSON *parameters = cJSON_GetObjectItem(first_command, "parameters");
            if (parameters && cJSON_IsObject(parameters)) {
                // 取出volume
                cJSON *volume = cJSON_GetObjectItem(parameters, "volume");
                if (volume && cJSON_IsNumber(volume)) {
                    LOG(LOG_LVL_INFO, "[%s-%d] IoT: volume=%d\r\n", __func__, __LINE__, volume->valueint);
                    smartbot_audio_set_volume(volume->valueint);
                    send_json_iot_states(g_xz_ctx.hello_rsp.session_id, volume->valueint);
                }
            }
        }
    } 

    cJSON_Delete(json);
    return 0;
__exit_err:
    cJSON_Delete(json);
    return -1;
}

static int parse_json_llm(const char *json_str)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        return -1;
    }
    
    cJSON *emotion;
    cJSON *type = cJSON_GetObjectItem(json, "type");
    if (!type || !cJSON_IsString(type) || strcmp(type->valuestring, "llm") != 0) {
        goto __exit_err;
    }

    emotion = cJSON_GetObjectItem(json, "emotion");
    if (emotion && cJSON_IsString(emotion)) {
        //TODO: LCD display emotion
        // LOG(LOG_LVL_INFO, "[%s-%d] LLM emotion:%s\r\n", __func__, __LINE__, emotion->valuestring);
    } else {
        goto __exit_err;
    }

    cJSON_Delete(json);
    return 0;
__exit_err:
    cJSON_Delete(json);
    return -1;
}

#if 0
static int parse_json_goodbye(const char *json_str)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        return -1;
    }
   
    char *curr_session_id = g_xz_ctx.hello_rsp.session_id;
    cJSON *session_id = cJSON_GetObjectItem(json, "session_id");
    if (session_id && cJSON_IsString(session_id)) {
        if (strcmp(session_id->valuestring, curr_session_id) != 0) {
            LOG(LOG_LVL_INFO, "[%s-%d] Warning!!! goodbye session_id:%s, curr_session_id:%s\r\n", \
                      __func__, __LINE__, session_id->valuestring, curr_session_id);
        }
    } else {
        LOG(LOG_LVL_INFO, "[%s-%d] Warning!!! paras goodbye error\r\n", __func__, __LINE__);
    }

    cJSON_Delete(json);
    return 0;
}
#endif

static void print_hello_rsp(hello_rsp_t *hello) {
    LOG(LOG_LVL_INFO, "hello rsp:\r\n");
    LOG(LOG_LVL_INFO, "\t session_id    : %s\r\n", hello->session_id);
    LOG(LOG_LVL_INFO, "\t udp->udp_ser  : %s\r\n", hello->udp_ser);
    LOG(LOG_LVL_INFO, "\t udp->udp_port : %d\r\n", hello->udp_port);
    LOG(LOG_LVL_INFO, "\t udp->udp_enc  : %s\r\n", hello->udp_enc);
    LOG(LOG_LVL_INFO, "\t udp->udp_key  : %s\r\n", hello->udp_key);
    LOG(LOG_LVL_INFO, "\t udp->udp_nonce: %s\r\n", hello->udp_nonce);
    LOG(LOG_LVL_INFO, "\t audio_sample: %d, audio_channel: %d, audio_duration: %d\r\n", \
                     hello->audio_sample, hello->audio_channel, hello->audio_duration);
}

static void audio_udp_deinit(udp_param_t *udp);
static void audio_udp_init(udp_param_t *udp, hello_rsp_t *hello_rsp);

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
                print_hello_rsp(&g_xz_ctx.hello_rsp);
                _msg_queue_send(SERVER_SESSION_READY, 0, NULL);
            }
        } else if(strcmp(type->valuestring, "tts") == 0) {
            parse_json_tts(json_str);
        } else if(strcmp(type->valuestring, "llm") == 0) {
            parse_json_llm(json_str);
        } else if(strcmp(type->valuestring, "goodbye") == 0) {
            //parse_json_goodbye(json_str);
            _msg_queue_send(SERVER_SESSION_GOODBYE, 0, NULL);
        } else if(strcmp(type->valuestring, "iot") == 0) {
            parse_json_iot(json_str);
        } else {
            //TODO:
        }
    }
    cJSON_Delete(json);
    return 0;
}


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
        
        LOG(LOG_LVL_INFO, "%s\r\n", message_str);
        OS_Free(message_str);
    }
#endif
    parse_mqtt_msg((const char *)message);
}

static void mqtt_connected_callback(void) {
    netconfig_send_successful();
    _msg_queue_send(SERVER_CONNECTED, 0, NULL);
}

static void mqtt_disconnected_callback(void) {
    _msg_queue_send(SERVER_DISCONNECTED, 0, NULL);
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

static void audio_40ms_80byte_send(uint8_t *buf, uint16_t len)
{
    static uint8_t buf_out[100];
    memset(buf_out, 0, sizeof(buf_out));
    opus_packet_encrypt(&g_xz_ctx.aes, &g_xz_ctx.audio, (uint8_t *)buf, len, buf_out);

    uint8_t *send_buf = buf_out;
    uint16_t send_len = len + 16;
    int ret = sendto(g_xz_ctx.udp.socket, send_buf, send_len, 0, (struct sockaddr*)&g_xz_ctx.udp._to, sizeof(struct sockaddr_in));
    if(ret < 0) {
        LOG(LOG_LVL_INFO, "Send data error!\r\n");
    } else {
        // LOG(LOG_LVL_INFO, "Total %d bytes send!\r\n", send_len);
    }
}

static void audio_send(uint8_t *buf, uint16_t len)
{
#define _40MS_BYTES  80
    uint16_t _40ms_cnt = len / _40MS_BYTES; //40ms=> 80byte
    uint8_t  remainder = len % _40MS_BYTES;
    
    for(uint16_t i = 0; i < _40ms_cnt; i++) {
        audio_40ms_80byte_send((buf + i*80), _40MS_BYTES);
        //OS_MsDelay(40);
    }
    
    if (remainder > 0) {
        audio_40ms_80byte_send((buf + _40ms_cnt*80), remainder);
        //OS_MsDelay(35);
    }
}


static int server_if_init(void) {
    g_xz_ctx.aes.key       = OS_Malloc(AES_KEY_SIZE);
    g_xz_ctx.aes.nonce_cnt = OS_Malloc(AES_NONCE_CNT_SIZE);
    g_xz_ctx.udp.recv_buf  = OS_Malloc(UDP_RECV_BUF_SIZE);
    g_xz_ctx.udp.socket    = -1;

    g_mqtt_cfg.connected_cb    = mqtt_connected_callback;
    g_mqtt_cfg.disconnected_cb = mqtt_disconnected_callback;
    g_mqtt_cfg.incoming_pub_cb = mqtt_incoming_pub_callback;
    mqtt_client_param_update();

    if(OS_OK != OS_QueueCreate(&_msg_queue, _MSG_QUEUE_SIZE, sizeof(_msg_t))) {
        LOG(LOG_LVL_INFO, "_msg_queue OS_QueueCreate failed!\r\n");
    }
    creat_mqtt_task(&g_mqtt_cfg);
    return 0;
}

int server_if_is_audio_channel_opened(void) {
    return (g_xz_ctx.is_mqtt_connected && g_xz_ctx.IsAudioChannelOpened);
}

// server_if_listen_detect("你好小智");

void server_if_audio_upload_start(void) {

    if (g_xz_ctx.state == DEV_STATE_IDLE)
    {
        if (server_if_connect()) {
            LOG(LOG_LVL_INFO, "Recreate session failed!\r\n");
            return;
        }
    }
    else if (g_xz_ctx.state == DEV_STATE_STANDBY) {
        LOG(LOG_LVL_INFO, "g_xz_ctx.state == DEV_STATE_STANDBY\r\n");
        server_if_listen_start(SERVER_LISTEN_AUTO);
        g_xz_ctx.state = DEV_STATE_LISTENING;
    } 
    else if (g_xz_ctx.state == DEV_STATE_SPEAKING) {
        LOG(LOG_LVL_INFO, "g_xz_ctx.state == DEV_STATE_SPEAKING\r\n");
        server_if_send_abort(ABORT_NONE);
        server_if_listen_start(SERVER_LISTEN_AUTO);
        g_xz_ctx.state = DEV_STATE_LISTENING;
    } else {
        LOG(LOG_LVL_INFO, "g_xz_ctx.state==================\r\n");
    }
}

void server_if_audio_upload_stop(void) {
    if (g_xz_ctx.state == DEV_STATE_LISTENING) {
        server_if_listen_stop();
        g_xz_ctx.state = DEV_STATE_STANDBY;
    }
}

int server_if_audio_upload_mid(const uint8_t *data, uint16_t len) {   
    if (!data || !len) {
        return -1;
    }

    if (server_if_connect()) {
        LOG(LOG_LVL_INFO, "Recreate session failed!\r\n");
        return -1;
    }

    g_xz_ctx.IsAudioChannelBusy = true;
    audio_send((uint8_t *)data, len);
    g_xz_ctx.IsAudioChannelBusy = false;
    return 0;
}

int server_if_is_audio_channel_busy(void) {
    return g_xz_ctx.IsAudioChannelBusy;
}

int server_if_connect(void)
{
    if (server_if_is_audio_channel_opened()) return 0;

    _msg_queue_send(SERVER_SESSION_CREATE, 0, NULL);

    uint16_t timeout = 1500;
    while (timeout--)  {
        if (server_if_is_audio_channel_opened()) {
            LOG(LOG_LVL_INFO, "g_xz_ctx.state == DEV_STATE_IDLE\r\n");
            server_if_listen_start(SERVER_LISTEN_AUTO);
            g_xz_ctx.state = DEV_STATE_LISTENING;
            return 0;
        }
        OS_MsDelay(5);
    }

    return -1;
}

static void server_task_entry(void *params)
{
    (void)(params);
    _msg_t ser_msg;
    uint32_t timeout = 50; //ms
    xiaozhi_context_t *xz = &g_xz_ctx;

    xz->state = DEV_STATE_STARTING;
    server_if_init();
    xz->state = DEV_STATE_CONNECTING;

    while(1)
    {
        if(OS_OK == _msg_queue_recv((void *)&ser_msg, timeout))
        {
            switch(ser_msg.id)
            {
                case SERVER_CONNECTED:
                    xz->is_mqtt_connected = true;
                    xz->IsAudioChannelOpened = false;
                    xz->state = DEV_STATE_IDLE;
                    SERVER_DO_CALL(xz->state);
                    break;

                case SERVER_DISCONNECTED:
                    xz->is_mqtt_connected = false;
                    xz->IsAudioChannelOpened = false;
                    mbedtls_aes_free(&xz->aes.aes_ctx);
                    audio_udp_deinit(&xz->udp);
                    xz->state = DEV_STATE_CONNECTING; //MQTT auto connect
                    break;

                case SERVER_SESSION_GOODBYE:
                    xz->IsAudioChannelOpened = false;
                    xz->state = DEV_STATE_IDLE;
                    mbedtls_aes_free(&xz->aes.aes_ctx);
                    audio_udp_deinit(&xz->udp);
                    break;

                case SERVER_SESSION_CREATE:
                    if (!xz->IsAudioChannelOpened && xz->is_mqtt_connected) {
                        send_json_hello_req(AUDIO_SAMPLE_RATE, AUDIO_FRAME_DURATION);
                    }
                    break;

                case SERVER_SESSION_READY:
                    mbedtls_aes_init(&xz->aes.aes_ctx);
                    mbedtls_aes_setkey_enc(&xz->aes.aes_ctx, (const uint8_t*)xz->aes.key, 128);// 仅需调用一次
                    audio_udp_init(&xz->udp, &xz->hello_rsp);
                    xz->audio.remote_seq = 0;
                    xz->IsAudioChannelOpened = true;
                    send_json_iot_descriptors(g_xz_ctx.hello_rsp.session_id);
                    send_json_iot_states(g_xz_ctx.hello_rsp.session_id, 100);
                    xz->state = DEV_STATE_STANDBY;
                    break;

                case SERVER_TTS_START:
                    break;

                case SERVER_TTS_STOP:
                    break;
                    
                default:
                    break;
            }
        }
    }
}


static void udp_rx_task_entry(void *params)
{
    (void)(params);
    xiaozhi_context_t *xz = &g_xz_ctx;
    socklen_t addr_len = sizeof(struct sockaddr_in);

    while(1)
    {
        if (server_if_is_audio_channel_opened() && (xz->udp.socket != -1)) {

            int rcv_size = recvfrom(xz->udp.socket, xz->udp.recv_buf, UDP_RECV_BUF_SIZE, 0, (struct sockaddr*)&xz->udp._from, &addr_len);
            if(rcv_size > 0) {
                // LOG(LOG_LVL_INFO, "udp recv %d bytes.\r\n", rcv_size);
                static uint8_t temp_out[UDP_RECV_BUF_SIZE];
                memset(temp_out, 0, sizeof(temp_out));
                opus_packet_decrypt(&xz->aes, &xz->audio, xz->udp.recv_buf, rcv_size, temp_out);
                audio_buffer_enqueue(temp_out, (rcv_size - 16));
                smartbot_audio_play_stream();
            } else {
                OS_MsDelay(20);
                //LOG(LOG_LVL_INFO, "udp recv error.\r\n");
            }
        }

        OS_MsDelay(10);
    }
}

void server_if_task_create(void) {
    static OS_Thread_t g_ser_task_thread;
    #define SER_TASK_STACK_SIZE    (2048)
    static OS_Thread_t g_udp_rx_task_thread;
    #define UDP_RX_TASK_STACK_SIZE (2048)

    OS_ThreadCreate(&g_ser_task_thread, "XZ_Ser", server_task_entry, NULL, OS_PRIORITY_ABOVE_NORMAL, SER_TASK_STACK_SIZE);
    OS_ThreadCreate(&g_udp_rx_task_thread, "XZ_UDP_RX", udp_rx_task_entry, NULL, OS_PRIORITY_NORMAL, UDP_RX_TASK_STACK_SIZE);
}

void server_if_register_callback(on_server_state_changed_t cb)
{
    on_state_changed = cb;
}