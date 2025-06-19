
#include "flash_partition_table.h"
#include "hal/hal_flash.h"
#include "netif/ethernetif.h"

#include "ln_nvds.h"

#include "utils/reboot_trace/reboot_trace.h"
#include "utils/debug/ln_assert.h"
#include "utils/debug/log.h"
#include "osal/osal.h"
#include "cJSON.h"

#include "httpsclient.h"
#include "httpsclient_wrapper.h"
#include "httpsclient_debug.h"
#include "xiaozhi/ota_activate.h"

#include "xiaozhi/hmac_mgmt.h"
#include "board_info.h"
#include "network_manager.h"
#include "configuration.h"

#include "common.h"

//URL
#define URL_OTA_CHECK_VERSION "https://api.tenclass.net/xiaozhi/ota/"
#define URL_OTA_ACTIVATE      "https://api.tenclass.net/xiaozhi/ota/"

#define HTTP_POST_HDR_EXT  "Activation-Version: %d\r\nDevice-Id: %s\r\nClient-Id: %s\r\nUser-Agent: %s\r\nAccept-Language: %s\r\nContent-Type: %s\r\n"

#define HTTP_POST_BODY  "{ \
\"application\":{\"version\":\"%s\",\"elf_sha256\":\"%s\"}, \
\"board\":{\"type\":\"%s\",\"name\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d,\"channel\":%d,\"ip\":\"%s\",\"mac\":\"%s\"}}"

static int parse_json_http_post_rsp(const char *json_str)
{
    cJSON *mqtt, *firmware, *activation;
    cJSON *json = cJSON_Parse(json_str);

    if (!json) return -1;

    /* mqtt */
    mqtt = cJSON_GetObjectItem(json, "mqtt");
    if (!mqtt) goto __exit_err;

    cJSON *endpoint        = cJSON_GetObjectItem(mqtt, "endpoint");
    cJSON *client_id       = cJSON_GetObjectItem(mqtt, "client_id");
    cJSON *username        = cJSON_GetObjectItem(mqtt, "username");
    cJSON *password        = cJSON_GetObjectItem(mqtt, "password");

    if (endpoint         && cJSON_IsString(endpoint) && \
        client_id        && cJSON_IsString(client_id) && \
        username         && cJSON_IsString(username) && \
        password         && cJSON_IsString(password))
    {
        strncpy(CFG.mqtt.hostname,  endpoint->valuestring,  sizeof(CFG.mqtt.hostname) - 1);
        strncpy(CFG.mqtt.client_id, client_id->valuestring, sizeof(CFG.mqtt.client_id) - 1);
        strncpy(CFG.mqtt.username,  username->valuestring,  sizeof(CFG.mqtt.username) - 1);
        strncpy(CFG.mqtt.password,  password->valuestring,  sizeof(CFG.mqtt.password) - 1);
    }

    /* firmware */
    firmware = cJSON_GetObjectItem(json, "firmware");
    if (!firmware) goto __exit_err;

    cJSON *version = cJSON_GetObjectItem(firmware, "version");
    cJSON *url     = cJSON_GetObjectItem(firmware, "url");

    if (version && cJSON_IsString(version) && \
        url     && cJSON_IsString(url))
    {
        strncpy(CFG.ota_882h.version, version->valuestring, sizeof(CFG.ota_882h.version) - 1);
        strncpy(CFG.ota_882h.url,     url->valuestring,     sizeof(CFG.ota_882h.url) - 1);
    }

    /* activation */
    activation = cJSON_GetObjectItem(json, "activation");
    if (!activation)
    {
        device_notify_activation_state(true);
        goto __exit_err;
    }

    cJSON *code      = cJSON_GetObjectItem(activation, "code");
    cJSON *message   = cJSON_GetObjectItem(activation, "message");
    cJSON *challenge = cJSON_GetObjectItem(activation, "challenge");

    if (code      && cJSON_IsString(code) && \
        message   && cJSON_IsString(message) && \
        challenge && cJSON_IsString(challenge))
    {
        strncpy(CFG.activate.act_code,      code->valuestring,      sizeof(CFG.activate.act_code) - 1);
        strncpy(CFG.activate.act_message,   message->valuestring,   sizeof(CFG.activate.act_message) - 1);
        strncpy(CFG.activate.act_challenge, challenge->valuestring, sizeof(CFG.activate.act_challenge) - 1);
        CFG.activate.act_challenging = true;
        LOG(LOG_LVL_INFO, "*****************************\r\n");
        LOG(LOG_LVL_INFO, "*           %s        *\r\n", CFG.activate.act_code);
        LOG(LOG_LVL_INFO, "*****************************\r\n");
        device_notify_activation_state(false);
    }

    cJSON_Delete(json);
    return 0;
__exit_err:
    cJSON_Delete(json);
    return -1;
}


void gen_activation_payload(char *activation_challenge, char *json_buf, uint16_t buf_len)
{
#define ACTIVATION_CHALLENGE_JSON  "{\"algorithm\":\"hmac-sha256\",\"serial_number\":\"%s\",\"challenge\":\"%s\",\"hmac\":\"%s\"}"

    uint8_t hmac_result[32] = {0};
    char hmac_hex_str[68] = {0};
    char *serial_number = ln_get_serial_number();

    ln_hmac_calculate((uint8_t*)activation_challenge, strlen(activation_challenge), hmac_result);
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
    int ret_code = 0;

    char *tmp_buf = OS_Malloc(HEADER_EXT_BUF_SIZE + BODY_BUF_SIZE + RECV_BUF_SIZE + 1);
    if (tmp_buf == NULL) {
        return -1;
    }
    char *header_ext = tmp_buf;
    char *body       = tmp_buf + HEADER_EXT_BUF_SIZE;
    char *recv_buf   = tmp_buf + HEADER_EXT_BUF_SIZE + BODY_BUF_SIZE;
    memset(tmp_buf, 0, (HEADER_EXT_BUF_SIZE + BODY_BUF_SIZE + RECV_BUF_SIZE));
    snprintf(header_ext, HEADER_EXT_BUF_SIZE, HTTP_POST_HDR_EXT, ACT_VERSION,  get_device_id_str(), get_client_id_str(), USER_AGENT, ACCEPT_LANGUAGE, CONTENT_TYPE);
    snprintf(body,       BODY_BUF_SIZE,       HTTP_POST_BODY,    APP_VERSION, APP_ELF_SHA256, BOARD_TYPE, BOARD_NAME, BOARD_SSID, BOARD_RSSI, BOARD_CHANNEL, BOARD_IP, get_device_id_str());

    LOG_IMSG("http check_version start.!!!");
    if (NULL == (http_info = httpinfo_new())) {
        LOG_EMSG("malloc for @http_info failed.");
        ret_code = -1;
        goto __exit_err;
    }

    if (0 != http_init(&http_info, FALSE)) {
        LOG_EMSG("http init failed.!!!");
        httpinfo_delete(http_info);
        ret_code = -2;
        goto __exit_err;
    }

    int recv_total = http_post(http_info, url_str, header_ext, body, strlen(body), recv_buf, RECV_BUF_SIZE);
    if (recv_total > 0) {
        LOG(LOG_LVL_INFO, "Ser-->Cli:[%s]\r\n", recv_buf);
        parse_json_http_post_rsp((const char *)recv_buf);
    }
    http_close(http_info);
    LOG_IMSG("http check_version done, exit...");
    httpinfo_delete(http_info);

__exit_err:
    if (tmp_buf) OS_Free(tmp_buf);
    return ret_code;
}


int http_activate(char *url_str)
{
#define ACT_HEADER_EXT_BUF_SIZE  (256)
#define ACT_BODY_BUF_SIZE        (256)
#define ACT_RECV_BUF_SIZE        (256)

    HTTP_INFO *http_info = NULL;
    int ret_code = 0;

    if (!CFG.activate.act_challenging) RETURN_LOG(LOG_LVL_INFO, -1, "No activation challenge found\r\n");
    uint16_t act_url_len = strlen(url_str) + strlen("/activate") + 2;
    char *act_url = OS_Malloc(act_url_len);
    if (!act_url) RETURN_LOG(LOG_LVL_ERROR, -1, "OS_Malloc(%d) failed for activation URL\r\n", act_url_len);

    strcpy(act_url, url_str);
    if (act_url[strlen(url_str) - 1] != '/') {
        strcat(act_url, "/activate");
    } else {
        strcat(act_url, "activate");
    }

    char *tmp_buf = OS_Malloc(ACT_HEADER_EXT_BUF_SIZE + ACT_BODY_BUF_SIZE + ACT_RECV_BUF_SIZE + 1);
    if (!tmp_buf) {
        LOG(LOG_LVL_ERROR, "OS_Malloc tmp_buf failed\r\n");
        ret_code = -1;
        goto __exit_err;
    }
    memset(tmp_buf, 0, (ACT_HEADER_EXT_BUF_SIZE + ACT_BODY_BUF_SIZE + ACT_RECV_BUF_SIZE + 1));
    char *header_ext = tmp_buf;
    char *body_json  = tmp_buf + ACT_HEADER_EXT_BUF_SIZE;
    char *recv_buf   = tmp_buf + ACT_HEADER_EXT_BUF_SIZE + ACT_BODY_BUF_SIZE;
    snprintf(header_ext, HEADER_EXT_BUF_SIZE, HTTP_POST_HDR_EXT, ACT_VERSION,  get_device_id_str(), get_client_id_str(), USER_AGENT, ACCEPT_LANGUAGE, CONTENT_TYPE);
    gen_activation_payload(CFG.activate.act_challenge, body_json, ACT_BODY_BUF_SIZE);

    LOG_IMSG("http_activate start.!!!\r\n");
    if (NULL == (http_info = httpinfo_new())) {
        LOG_EMSG("malloc for @http_info failed.\r\n");
        ret_code = -1;
        goto __exit_err;
    }

    if (0 != http_init(&http_info, FALSE)) {
        LOG_EMSG("http init failed.!!!");
        httpinfo_delete(http_info);
        ret_code = -2;
        goto __exit_err;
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

__exit_err:
    if (tmp_buf) OS_Free(tmp_buf);
    if (act_url) OS_Free(act_url);

    if (ret_code == 0) {
        LOG(LOG_LVL_INFO, "\r\n**********************************************\r\n");
        LOG(LOG_LVL_INFO, "*           Activation successful ^_^         \r\n");
        LOG(LOG_LVL_INFO, "**********************************************\r\n\r\n");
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
            break;
        } else if (ret == -3) {
            vTaskDelay(3000);
        } else {
            vTaskDelay(8000);
        }
    } 

    return ret;
}

static OS_Thread_t ota_activate_thread = {0};

static void (*_on_activated)(void) = NULL;

static void ota_activate_thread_entry(void *arg)
{
    (void)(arg);

    while (!netdev_got_ip()) OS_MsDelay(100);

    LOG(LOG_LVL_INFO, "ota_activate_thread_entry 1 free heap: %d\r\n", OS_GetFreeHeapSize());

    http_check_version(URL_OTA_CHECK_VERSION);

    LOG(LOG_LVL_INFO, "ota_activate_thread_entry 2 free heap: %d\r\n", OS_GetFreeHeapSize());

    if (CFG.activate.act_challenging) ota_activate(URL_OTA_ACTIVATE);

    LOG(LOG_LVL_INFO, "ota_activate_thread_entry 3 free heap: %d\r\n", OS_GetFreeHeapSize());

    if (_on_activated) _on_activated();

    OS_ThreadDelete(&ota_activate_thread);
}

int ota_activate_init(void)
{
    LOG(LOG_LVL_INFO, "OTA activate init free heap: %d\r\n", OS_GetFreeHeapSize());
    LN_ASSERT(OS_OK == OS_ThreadCreate(&ota_activate_thread, "ota_act", ota_activate_thread_entry, NULL, OS_PRIORITY_NORMAL, 4*1024));
    return 0;
}

void ota_activate_on_activated(void (*cb)(void))
{
    _on_activated = cb;
}
