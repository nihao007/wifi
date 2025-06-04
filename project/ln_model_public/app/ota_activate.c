
#include "flash_partition_table.h"
#include "hal/hal_flash.h"
#include "netif/ethernetif.h"

//#include "ota_port.h"
//#include "ota_image.h"
//#include "ota_types.h"
#include "ln_nvds.h"

#include "utils/reboot_trace/reboot_trace.h"
#include "utils/debug/ln_assert.h"
#include "utils/debug/log.h"
#include "osal/osal.h"
#include "cJSON.h"

#include "httpsclient.h"
#include "httpsclient_wrapper.h"
#include "httpsclient_debug.h"
#include "ota_activate.h"

#include "mbedtls/md.h"
#include "mbedtls/sha256.h"


//HTTP headers
#define ACT_VERSION      (2) //1 or 2
#define DEVICE_ID        "00:50:3b:66:d4:a9"//"00:50:3b:66:d4:a8" //MAC   "34:cd:b0:b2:49:60"
#define CLIENT_ID        "7b94d69a-9808-4c59-9c9b-704333b38af7" //CLIENT_ID
#define USER_AGENT       "bread-compact-wifi-128x64/1.0.1" //board_name/firmware_ver
#define ACCEPT_LANGUAGE  "en-US" //"en-US" "en-GB" "zh-CN" "zh-TW" "ja" "ko" 
#define CONTENT_TYPE     "application/json"

#define HTTP_POST_HDR_EXT  "Activation-Version: %d\r\nDevice-Id: %s\r\nClient-Id: %s\r\nUser-Agent: %s\r\nAccept-Language: %s\r\nContent-Type: %s\r\n"

//BODY
#define APP_VERSION     "1.0.1"
#define APP_ELF_SHA256  "c8a8ecb6d6fbcda682494d9675cd1ead240ecf38bdde75282a42365a0e396033"
#define BOARD_TYPE      "bread-compact-wifi"
#define BOARD_NAME      "bread-compact-wifi-128x64"
#define BOARD_SSID      "卧室"
#define BOARD_RSSI      -55
#define BOARD_CHANNEL   1
#define BOARD_IP        "192.168.1.11"
#define BOARD_MAC       DEVICE_ID

#define HTTP_POST_BODY  "{ \
\"application\":{\"version\":\"%s\",\"elf_sha256\":\"%s\"}, \
\"board\":{\"type\":\"%s\",\"name\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d,\"channel\":%d,\"ip\":\"%s\",\"mac\":\"%s\"}}"


void update_system_time(double timestamp, int timezone_offset) // 设置系统时间
{
    struct timeval tv;
    double ts = timestamp;
    
    // 如果有时区偏移，计算本地时间
    if (timezone_offset != 0) {
        ts += (timezone_offset * 60 * 1000); // 转换分钟为毫秒
    }
    
    tv.tv_sec = (time_t)(ts / 1000);  // 转换毫秒为秒
    tv.tv_usec = (suseconds_t)((long long)ts % 1000) * 1000;  // 剩余的毫秒转换为微秒
    settimeofday(&tv, NULL);
}

http_post_rsp_t g_http_post_rsp = {0};

static int parse_json_http_post_rsp(const char *json_str)
{
    cJSON *json = cJSON_Parse(json_str);
    if (!json) {
        return -1;
    }

    http_post_rsp_t *post_rsp = &g_http_post_rsp;
    memset(post_rsp, 0, sizeof(http_post_rsp_t));

    cJSON *mqtt, *server_time, *firmware, *activation;
    /* mqtt */
    mqtt = cJSON_GetObjectItem(json, "mqtt");
    if (mqtt) {
        cJSON *endpoint        = cJSON_GetObjectItem(mqtt, "endpoint");
        cJSON *client_id       = cJSON_GetObjectItem(mqtt, "client_id");
        cJSON *username        = cJSON_GetObjectItem(mqtt, "username");
        cJSON *password        = cJSON_GetObjectItem(mqtt, "password");
        cJSON *publish_topic   = cJSON_GetObjectItem(mqtt, "publish_topic");
        cJSON *subscribe_topic = cJSON_GetObjectItem(mqtt, "subscribe_topic");        

        if (endpoint         && cJSON_IsString(endpoint) && \
            client_id        && cJSON_IsString(client_id) && \
            username         && cJSON_IsString(username) && \
            password         && cJSON_IsString(password) && \
            publish_topic    && cJSON_IsString(publish_topic) && \
            subscribe_topic  && cJSON_IsString(subscribe_topic))
        {
            strncpy(post_rsp->mqtt_endpoint,        endpoint->valuestring,        sizeof(post_rsp->mqtt_endpoint) - 1);
            strncpy(post_rsp->mqtt_client_id,       client_id->valuestring,       sizeof(post_rsp->mqtt_client_id) - 1);
            strncpy(post_rsp->mqtt_username,        username->valuestring,        sizeof(post_rsp->mqtt_username) - 1);
            strncpy(post_rsp->mqtt_password,        password->valuestring,        sizeof(post_rsp->mqtt_password) - 1);
            strncpy(post_rsp->mqtt_publish_topic,   publish_topic->valuestring,   sizeof(post_rsp->mqtt_publish_topic) - 1);
            strncpy(post_rsp->mqtt_subscribe_topic, subscribe_topic->valuestring, sizeof(post_rsp->mqtt_subscribe_topic) - 1);
        } else {
            goto __exit_err;
        }
    } else {
        goto __exit_err;
    }

    /* server_time */
    server_time = cJSON_GetObjectItem(json, "server_time");
    if (server_time) {
        cJSON *timestamp       = cJSON_GetObjectItem(server_time, "timestamp");
        cJSON *timezone_offset = cJSON_GetObjectItem(server_time, "timezone_offset");

        if (timestamp       && cJSON_IsNumber(timestamp) && \
            timezone_offset && cJSON_IsNumber(timezone_offset))
        {
            post_rsp->ser_timestamp       = timestamp->valuedouble;
            post_rsp->ser_timezone_offset = timezone_offset->valueint;
        } else {
            goto __exit_err;
        }
    } else {
        goto __exit_err;
    }

    /* firmware */
    firmware = cJSON_GetObjectItem(json, "firmware");
    if (firmware) {
        cJSON *version = cJSON_GetObjectItem(firmware, "version");
        cJSON *url     = cJSON_GetObjectItem(firmware, "url");

        if (version && cJSON_IsString(version) && \
            url     && cJSON_IsString(url))
        {
            strncpy(post_rsp->firmware_ver, version->valuestring, sizeof(post_rsp->firmware_ver) - 1);
            strncpy(post_rsp->firmware_url, url->valuestring,     sizeof(post_rsp->firmware_url) - 1);
        } else {
            goto __exit_err;
        }
    } else {
        goto __exit_err;
    }

    /* activation */
    activation = cJSON_GetObjectItem(json, "activation");
    if (activation) {
        cJSON *code      = cJSON_GetObjectItem(activation, "code");
        cJSON *message   = cJSON_GetObjectItem(activation, "message");
        cJSON *challenge = cJSON_GetObjectItem(activation, "challenge");

        if (code      && cJSON_IsString(code) && \
            message   && cJSON_IsString(message) && \
            challenge && cJSON_IsString(challenge))
        {
            strncpy(post_rsp->act_code,      code->valuestring,      sizeof(post_rsp->act_code) - 1);
            strncpy(post_rsp->act_message,   message->valuestring,   sizeof(post_rsp->act_message) - 1);
            strncpy(post_rsp->act_challenge, challenge->valuestring, sizeof(post_rsp->act_challenge) - 1);
            post_rsp->has_act_challenge = true;
            LOG(LOG_LVL_INFO, "*****************************\r\n");
            LOG(LOG_LVL_INFO, "*           %s        *\r\n", post_rsp->act_code);
            LOG(LOG_LVL_INFO, "*****************************\r\n");
            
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

char *ln_get_serial_number(void) {
    //return "LN882H_AI_BOX_1_C3719A891706E02F"; // 00:50:3b:66:d4:a8
    return "LN882H_AI_BOX_1_A4A3A6835179FA3D"; // 00:50:3b:66:d4:a9
}
char *ln_get_license_key(void) {
    //return "ILn5KoYRJesMIlOQN7njb9YbNptU8FSm"; // 00:50:3b:66:d4:a8
    return "fcM1oESf0h0raMpT36kg9TzcOMdoNaoe"; // 00:50:3b:66:d4:a9
}


static int ln_cal_hamc_sha256(const uint8_t *key, uint16_t key_len, const uint8_t *msg, uint16_t msg_len, uint8_t *digest, uint16_t digest_len)
{
    int ret = 0;    

    mbedtls_md_context_t ctx;
    mbedtls_md_type_t md_type = MBEDTLS_MD_SHA256;
    mbedtls_md_init(&ctx);
    
    ret = mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(md_type), 1); // 1表示HMAC模式 // 设置HMAC算法
    if (ret != 0) {
        //printf("Error: mbedtls_md_setup() failed with error %d\n", ret);
        goto exit;
    }
    
    ret = mbedtls_md_hmac_starts(&ctx, key, key_len);// 初始化HMAC计算
    if (ret != 0) {
        //printf("Error: mbedtls_md_hmac_starts() failed with error %d\n", ret);
        goto exit;
    }

    ret = mbedtls_md_hmac_update(&ctx, msg, msg_len);// 添加消息数据
    if (ret != 0) {
        //printf("Error: mbedtls_md_hmac_update() failed with error %d\n", ret);
        goto exit;
    }
    
    ret = mbedtls_md_hmac_finish(&ctx, digest);// 完成HMAC计算
    if (ret != 0) {
        //printf("Error: mbedtls_md_hmac_finish() failed with error %d\n", ret);
        goto exit;
    }
    
exit:
    mbedtls_md_free(&ctx);
    return ret;
}

int ln_hmac_calculate(char *key, uint8_t *act_challenge, uint16_t len, uint8_t *hmac_result)
{
    ln_cal_hamc_sha256((const uint8_t *)key, 32, (const uint8_t *)act_challenge, len, hmac_result, 64);
}

void gen_activation_payload(char *activation_challenge, char *json_buf, uint16_t buf_len)
{
#define ACTIVATION_CHALLENGE_JSON  "{\"algorithm\":\"hmac-sha256\",\"serial_number\":\"%s\",\"challenge\":\"%s\",\"hmac\":\"%s\"}"

    uint8_t hmac_result[32] = {0};
    char hmac_hex_str[68] = {0};
    char *license_key   = ln_get_license_key();
    char *serial_number = ln_get_serial_number();
    
    ln_hmac_calculate(license_key, (uint8_t*)activation_challenge, strlen(activation_challenge), hmac_result); // 使用Key0计算HMAC
    for (size_t i = 0; i < sizeof(hmac_result); i++) {
        sprintf(&hmac_hex_str[i*2], "%02x", hmac_result[i]);
    }

    snprintf(json_buf, buf_len, ACTIVATION_CHALLENGE_JSON, serial_number, activation_challenge, hmac_hex_str);
    LOG(LOG_LVL_INFO, "activation_challenge:[%s]\r\n", json_buf);
}

int http_check_version(char *url_str)
{
#define HEADER_EXT_BUF_SIZE  (256)
#define BODY_BUF_SIZE        (400)
#define RECV_BUF_SIZE        (768)

    HTTP_INFO *http_info = NULL;

    char *tmp_buf = OS_Malloc(HEADER_EXT_BUF_SIZE + BODY_BUF_SIZE + RECV_BUF_SIZE + 1);
    if (tmp_buf == NULL) {
        return -1;
    }
    char *header_ext = tmp_buf;
    char *body       = tmp_buf + HEADER_EXT_BUF_SIZE;
    char *recv_buf   = tmp_buf + HEADER_EXT_BUF_SIZE + BODY_BUF_SIZE;
    memset(tmp_buf, 0, (HEADER_EXT_BUF_SIZE + BODY_BUF_SIZE + RECV_BUF_SIZE));
    snprintf(header_ext, HEADER_EXT_BUF_SIZE, HTTP_POST_HDR_EXT, ACT_VERSION,  DEVICE_ID, CLIENT_ID, USER_AGENT, ACCEPT_LANGUAGE, CONTENT_TYPE);
    snprintf(body,       BODY_BUF_SIZE,       HTTP_POST_BODY,    APP_VERSION, APP_ELF_SHA256, BOARD_TYPE, BOARD_NAME, BOARD_SSID, BOARD_RSSI, BOARD_CHANNEL, BOARD_IP, BOARD_MAC);

    LOG_IMSG("http check_version start.!!!");
    if (NULL == (http_info = httpinfo_new())) {
        LOG_EMSG("malloc for @http_info failed.");
        OS_Free(tmp_buf);
        return -1;
    }

    if (0 != http_init(&http_info, FALSE)) {
        LOG_EMSG("http init failed.!!!");
        httpinfo_delete(http_info);
        OS_Free(tmp_buf);
        return -2;
    }

    int recv_total = http_post(http_info, url_str, header_ext, body, strlen(body), recv_buf, RECV_BUF_SIZE);
    if (recv_total > 0) {
        LOG(LOG_LVL_INFO, "Ser-->Cli:[%s]\r\n", recv_buf);
        parse_json_http_post_rsp((const char *)recv_buf);
    }
    http_close(http_info);
    LOG_IMSG("http check_version done, exit...");

    httpinfo_delete(http_info);
    OS_Free(tmp_buf);
    return 0;
}


int http_activate(char *url_str)
{
#define ACT_HEADER_EXT_BUF_SIZE  (256)
#define ACT_BODY_BUF_SIZE        (256)
#define ACT_RECV_BUF_SIZE        (256)

    HTTP_INFO *http_info = NULL;
    int ret_code = 0;
    http_post_rsp_t *post_rsp = &g_http_post_rsp;
    if (!post_rsp->has_act_challenge) {
        LOG(LOG_LVL_INFO, "No activation challenge found\r\n");
        return -1;        
    }

    uint16_t act_url_len = strlen(url_str) + strlen("/activate") + 2;
    char *act_url = OS_Malloc(act_url_len);
    if (!act_url) {
        LOG(LOG_LVL_ERROR, "OS_Malloc(%d) failed for activation URL\r\n", act_url_len);
        return -1;
    }

    strcpy(act_url, url_str);
    if (act_url[strlen(url_str) - 1] != '/') {
        strcat(act_url, "/activate");
    } else {
        strcat(act_url, "activate");
    }

    char *tmp_buf = OS_Malloc(ACT_HEADER_EXT_BUF_SIZE + ACT_BODY_BUF_SIZE + ACT_RECV_BUF_SIZE + 1);
    if (!tmp_buf) {
        LOG(LOG_LVL_ERROR, "OS_Malloc tmp_buf failed\r\n");
        OS_Free(act_url);
        return -1;
    }
    memset(tmp_buf, 0, (ACT_HEADER_EXT_BUF_SIZE + ACT_BODY_BUF_SIZE + ACT_RECV_BUF_SIZE + 1));
    char *header_ext = tmp_buf;
    char *body_json  = tmp_buf + ACT_HEADER_EXT_BUF_SIZE;
    char *recv_buf   = tmp_buf + ACT_HEADER_EXT_BUF_SIZE + ACT_BODY_BUF_SIZE;
    snprintf(header_ext, HEADER_EXT_BUF_SIZE, HTTP_POST_HDR_EXT, ACT_VERSION,  DEVICE_ID, CLIENT_ID, USER_AGENT, ACCEPT_LANGUAGE, CONTENT_TYPE);
    gen_activation_payload(post_rsp->act_challenge, body_json, ACT_BODY_BUF_SIZE);

    LOG_IMSG("http_activate start.!!!\r\n");
    if (NULL == (http_info = httpinfo_new())) {
        LOG_EMSG("malloc for @http_info failed.\r\n");
        OS_Free(tmp_buf);
        return -1;
    }

    if (0 != http_init(&http_info, FALSE)) {
        LOG_EMSG("http init failed.!!!");
        httpinfo_delete(http_info);
        OS_Free(tmp_buf);
        return -2;
    }

    int recv_total = http_post(http_info, act_url, header_ext, body_json, strlen(body_json), recv_buf, ACT_RECV_BUF_SIZE);
    if (recv_total > 0) {
        LOG_I("Ser-->Cli:[%s]\r\n", recv_buf);
    }
    
    if (http_info->response->status_code == 202) {
        ret_code = -3;// 202 means timeout
    }
    if (http_info->response->status_code != 200) {
        LOG_I("Failed to activate, code: %d\r\n", http_info->response->status_code);
        ret_code = -4;
    }
    
    http_close(http_info);
    LOG_IMSG("http_activate done, exit...");
    httpinfo_delete(http_info);
    OS_Free(tmp_buf);

    if (ret_code == 0) {
        LOG_IMSG("Activation successful ^_^\r\n");
    }
    return ret_code;
}


int ota_activate(char *url) {
    int ret = -1;

    // This will block the loop until the activation is done or timeout
    for (int i = 0; i < 20; ++i) {
        LOG(LOG_LVL_INFO, "Activating... %d/%d\r\n", i + 1, 10);
        ret = http_activate(url);

        if (ret == 0) {
            // xEventGroupSetBits(event_group_, CHECK_NEW_VERSION_DONE_EVENT);
            break;
        } else if (ret == -3) {
            vTaskDelay(3000);
        } else {
            vTaskDelay(8000);
        }

        // if (device_state_ == kDeviceStateIdle) {
        //     break;
        // }
    } 
}
