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
#include "ota.h"

#include "hmac_mgmt.h"
#include "board_info.h"
#include "network_manager.h"
#include "configuration.h"

#include "ota_port.h"
#include "ota_image.h"
#include "ota_types.h"
#include "hal/hal_flash.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "common.h"
#include <math.h>
#include <stdint.h>

// OTA 升级测试总开关
#define TEST_OTA_UPGRADE        0

// 实际上不要升级或写入闪存
#define TEST_OTA_UPGRADE_FAKE   0

// 定义测试用的 OTA 升级文件 URL，需替换为实际可访问的 URL，未定义则使用服务器返回的 URL
// #define TEST_OTA_UPGRADE_URL    "http://192.168.111.190:8000/flashimage-ota-xz-v0.1.bin"

#define URL_OTA_ACTIVATE        "https://xrobo.qiniuapi.com/v1/ota/"
#define HTTP_POST_HDR_EXT       "Content-Type: application/json\r\n" \
                                "Activation-Version: %d\r\n" \
                                "Device-Id: %s\r\n" \
                                "Client-Id: %s\r\n" \
                                "User-Agent: %s\r\n" \
                                "Accept-Language: %s\r\n"
#define HTTP_POST_BODY          "{ " \
                                "\"mac_address\":\"%s\"," \
                                "\"application\":{\"version\":\"%s\",\"elf_sha256\":\"%s\"}," \
                                "\"board\":{\"type\":\"%s\",\"name\":\"%s\"}," \
                                "\"device\":{\"ssid\":\"%s\",\"rssi\":%d}" \
                                "}"

// for ota
static uint32_t parse_version(const char *ver_str)
{
    char *token;
    char copy[64];

    snprintf(copy, sizeof(copy) - 1, "%s", ver_str);
    char *ptr = copy;
    uint32_t result = 0;

    for (int i = 0, weight = 3; (token = strsep(&ptr, ".")) != NULL && weight >= 0; i++, weight--) {
        result += atoi(token) * (uint32_t)pow(100, weight);
    }

    return result;
}

static bool is_new_version(const char *ver_str)
{
    uint32_t old_ver = parse_version(APP_VERSION);
    uint32_t new_ver = parse_version(ver_str);

    return new_ver > old_ver;
}

static int parse_json_http_post_rsp(const char *json_str)
{
    cJSON *server_time, *firmware, *websocket, *activation;
    cJSON *json = cJSON_Parse(json_str);

    if (!json) return -1;

    /* server_time */
    server_time = cJSON_GetObjectItem(json, "server_time");
    if (server_time) {
        cJSON *timestamp = cJSON_GetObjectItem(server_time, "timestamp");
        cJSON *timeZone = cJSON_GetObjectItem(server_time, "timeZone");
        cJSON *timezone_offset = cJSON_GetObjectItem(server_time, "timezone_offset");

        if (timestamp && cJSON_IsNumber(timestamp)) {
            // CFG.server_time.timestamp = (time_t)(timestamp->valuedouble / 1000);
        }
        if (timeZone && cJSON_IsString(timeZone)) {
            // strncpy(CFG.server_time.timeZone, timeZone->valuestring, sizeof(CFG.server_time.timeZone) - 1);
        }
        if (timezone_offset && cJSON_IsNumber(timezone_offset)) {
            // CFG.server_time.timezone_offset = timezone_offset->valueint;
        }
    }

#if TEST_OTA_UPGRADE && (defined TEST_OTA_UPGRADE_URL)
    (void)(firmware);
    strncpy(CFG.ota_882h.version,   "1.2.0",                sizeof(CFG.ota_882h.version) - 1);
    strncpy(CFG.ota_882h.url,       TEST_OTA_UPGRADE_URL,   sizeof(CFG.ota_882h.url) - 1);
#else
    /* firmware */
    firmware = cJSON_GetObjectItem(json, "firmware");
    if (!firmware)
    {
        LOG(LOG_LVL_ERROR, "Missing 'firmware' object in JSON\n");
        goto __exit_err;
    }

    cJSON *version = cJSON_GetObjectItem(firmware, "version");
    cJSON *url     = cJSON_GetObjectItem(firmware, "url");

    if (version && cJSON_IsString(version) && \
        url && cJSON_IsString(url))
    {
        strncpy(CFG.ota_882h.version, version->valuestring, sizeof(CFG.ota_882h.version) - 1);
        strncpy(CFG.ota_882h.url,     url->valuestring,     sizeof(CFG.ota_882h.url) - 1);
        LOG(LOG_LVL_INFO, "ota_882h version: %s\r\n", CFG.ota_882h.version);
        LOG(LOG_LVL_INFO, "ota_882h url: %s\r\n", CFG.ota_882h.url);
    } else {
        LOG(LOG_LVL_ERROR, "Invalid or missing fields in 'firmware' object\r\n");
        goto __exit_err;
    }
#endif

    /* websocket */
    websocket = cJSON_GetObjectItem(json, "websocket");
    if (!websocket) {
        LOG(LOG_LVL_ERROR, "Missing 'websocket' object in JSON\r\n");
        goto __exit_err;
    }

    cJSON *ws_url = cJSON_GetObjectItem(websocket, "url");
    if (ws_url && cJSON_IsString(ws_url)) {
        strncpy(CFG.websocket.url, ws_url->valuestring, sizeof(CFG.websocket.url) - 1);
        LOG(LOG_LVL_INFO, "websocket url: %s\r\n", CFG.websocket.url);
    } else {
        LOG(LOG_LVL_ERROR, "Invalid or missing fields in 'websocket.ws_url' object\r\n");
        goto __exit_err;
    }

    cJSON *ws_token = cJSON_GetObjectItem(websocket, "token"); // 七牛云新版本被去除 2026.03.31 发现
    if (ws_token && cJSON_IsString(ws_token)) {
        strncpy(CFG.websocket.token, ws_token->valuestring, sizeof(CFG.websocket.token) - 1);
        LOG(LOG_LVL_INFO, "websocket token: %s\r\n", CFG.websocket.token);
    } else {
        LOG(LOG_LVL_WARN, "Invalid or missing fields in 'websocket.ws_token' object\r\n");
        CFG.websocket.token[0] = '\0';
    }

    /* Note: https://linx.qiniu.com/docs/xrobot/platform/OTA#%E5%93%8D%E5%BA%94%E7%A4%BA%E4%BE%8B
        按文档激活流程时，服务器会返回一个 activation 对象，包含 code、message 和 challenge 字段。
        - code: 激活码，例如 "909086" 表示需要将此码在控制台中新增，用来绑定设备到控制台。
        - message: 描述信息。
        - challenge: 服务器生成的随机字符串，用于设备生成 HMAC。
        此字段仅在设备未绑定时返回，已绑定设备不返回。
     */

    /* activation */
    activation = cJSON_GetObjectItem(json, "activation");
    if (!activation)
    {
        LOG(LOG_LVL_WARN, "Invalid or missing fields in 'activation' object\n");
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
    return 0; // 解析成功

__exit_err:
    if (json) {
        cJSON_Delete(json);
    }
    return -1; // 解析失败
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
    snprintf(header_ext, HEADER_EXT_BUF_SIZE, HTTP_POST_HDR_EXT, ACT_VERSION, get_device_id_str(), get_client_id_str(), USER_AGENT, ACCEPT_LANGUAGE);
    snprintf(body,       BODY_BUF_SIZE,       HTTP_POST_BODY,    get_device_id_str(), APP_VERSION, APP_ELF_SHA256, BOARD_TYPE, BOARD_NAME, BOARD_SSID, BOARD_RSSI);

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
    } else {
        LOG(LOG_LVL_ERROR, "http_post failed, recv_total: %d\r\n", recv_total);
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
    snprintf(header_ext, HEADER_EXT_BUF_SIZE, HTTP_POST_HDR_EXT, ACT_VERSION,  get_device_id_str(), get_client_id_str(), USER_AGENT, ACCEPT_LANGUAGE);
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
    } else {
        LOG_E("http_post failed, recv_total: %d\r\n", recv_total);
        ret_code = -3;
        goto __exit_err;
    }

    if (http_info->response->status_code == 202) {
        ret_code = -4;// 202 means timeout
    }
    if (http_info->response->status_code != 200) {
        LOG_I("Failed to activate, code: %d\r\n", http_info->response->status_code);
        ret_code = -5;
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

#define SECTOR_SIZE_4KB (1024 * 4)

typedef struct {
    unsigned char sector_buf[SECTOR_SIZE_4KB];
    size_t sector_offset;
    uint32_t flash_ota_start_addr;
    uint32_t flash_ota_offset;
    int error_code;
} upgrade_priv_t;

upgrade_priv_t *ota_ctx = NULL;

/**
 * @brief Pre-check the image file to be downloaded.
 *
 * @attention None
 *
 * @param[in]  app_offset  The offset of the APP partition in Flash.
 * @param[in]  ota_hdr     pointer to ota partition info struct.
 *
 * @return  whether the check is successful.
 * @retval  #LN_TRUE     successful.
 * @retval  #LN_FALSE    failed.
 */
static bool ota_download_precheck(uint32_t app_offset, image_hdr_t *ota_hdr)
{
    image_hdr_t *app_hdr = NULL;
    if (NULL == (app_hdr = OS_Malloc(sizeof(image_hdr_t)))) {
        LOG(LOG_LVL_ERROR, "[%s:%d] malloc failed.\r\n", __func__, __LINE__);
        return false;
    }

    if (OTA_ERR_NONE != image_header_fast_read(app_offset, app_hdr)) {
        LOG(LOG_LVL_ERROR, "failed to read app header.\r\n");
        goto ret_err;
    }

    if ((ota_hdr->image_type == IMAGE_TYPE_ORIGINAL) ||
        (ota_hdr->image_type == IMAGE_TYPE_ORIGINAL_XZ)) {
#if !TEST_OTA_UPGRADE
        // check version
        if (((ota_hdr->ver.ver_major << 8) + ota_hdr->ver.ver_minor) ==
            ((app_hdr->ver.ver_major << 8) + app_hdr->ver.ver_minor)) {
            LOG(LOG_LVL_ERROR, "[%s:%d] same version, do not upgrade!\r\n", __func__, __LINE__);
            goto ret_err;
        }
#endif
        // check file size
        if (((ota_hdr->img_size_orig + sizeof(image_hdr_t)) > APP_SPACE_SIZE) ||
            ((ota_hdr->img_size_orig_xz + sizeof(image_hdr_t)) > OTA_SPACE_SIZE)) {
            LOG(LOG_LVL_ERROR, "[%s:%d] size check failed.\r\n", __func__, __LINE__);
            goto ret_err;
        }
    } else {
        // image type not support!
        goto ret_err;
    }

    OS_Free(app_hdr);
    return true;

ret_err:
    OS_Free(app_hdr);
    return false;
}

// @return comsumed recv buffer
static bool on_receive_firmware_data(upgrade_priv_t *priv, const unsigned char *data, size_t size)
{
    size_t consumed = 0;
    size_t nleft = size;

    while (nleft > 0) {
        if (priv->sector_offset + nleft < SECTOR_SIZE_4KB) {
            // copy partial
            memcpy(priv->sector_buf + priv->sector_offset, data + consumed, nleft);
            priv->sector_offset += nleft;
            consumed += nleft;
            break;
        }

        nleft = priv->sector_offset + nleft - SECTOR_SIZE_4KB;
        size_t nread = SECTOR_SIZE_4KB - priv->sector_offset;

        memcpy(priv->sector_buf + priv->sector_offset, data + consumed, nread);
        priv->sector_offset += nread;
        consumed += nread;

        // trigger write
        // write to flash
        LOG(LOG_LVL_INFO, "write at flash: 0x%08lx, len:%d\r\n", priv->flash_ota_start_addr + priv->flash_ota_offset, nleft);

        if (priv->flash_ota_offset == 0) {
            if (!ota_download_precheck(APP_SPACE_OFFSET, (image_hdr_t *)priv->sector_buf)) {
                LOG(LOG_LVL_ERROR, "ota download precheck failed\r\n");
                return false;
            }
        }

#if TEST_OTA_UPGRADE && TEST_OTA_UPGRADE_FAKE
#else
        hal_flash_erase(priv->flash_ota_start_addr + priv->flash_ota_offset, SECTOR_SIZE_4KB);
        hal_flash_program(priv->flash_ota_start_addr + priv->flash_ota_offset, SECTOR_SIZE_4KB, (uint8_t *)priv->sector_buf);
#endif

        priv->flash_ota_offset += SECTOR_SIZE_4KB;
        memset(priv->sector_buf, 0, SECTOR_SIZE_4KB);
        priv->sector_offset = 0;
    }

    return true;
}

/**
 * @brief save last block and clear flags.
 * @return return LN_TRUE on success, LN_FALSE on failure.
 */
static bool ota_persistent_finish(upgrade_priv_t *priv)
{
    if (priv->flash_ota_offset == 0) {
        LOG(LOG_LVL_ERROR, "ota persistent finish failed, empty header\r\n");
        return false;
    }

    // write to flash
    LOG(LOG_LVL_INFO, "write at flash: 0x%08lx\r\n", priv->flash_ota_start_addr + priv->flash_ota_offset);
#if TEST_OTA_UPGRADE && TEST_OTA_UPGRADE_FAKE
#else
    hal_flash_erase(priv->flash_ota_start_addr + priv->flash_ota_offset, SECTOR_SIZE_4KB);
    hal_flash_program(priv->flash_ota_start_addr + priv->flash_ota_offset, SECTOR_SIZE_4KB, (uint8_t *)priv->sector_buf);
#endif

    priv->sector_offset = 0;
    return true;
}

static void update_ota_state(void)
{
    upg_state_t state = UPG_STATE_DOWNLOAD_OK;
    ln_nvds_set_ota_upg_state(state);
}

/**
 * @brief check ota image header, body.
 * @return return LN_TRUE on success, LN_FALSE on failure.
 */
static bool ota_verify_download(void)
{
    image_hdr_t ota_header;

    if (OTA_ERR_NONE != image_header_fast_read(OTA_SPACE_OFFSET, &ota_header)) {
        LOG(LOG_LVL_ERROR, "failed to read ota header.\r\n");
        return false;
    }

    if (OTA_ERR_NONE != image_header_verify(&ota_header)) {
        LOG(LOG_LVL_ERROR, "failed to verify ota header.\r\n");
        return false;
    }

    if (OTA_ERR_NONE != image_body_verify(OTA_SPACE_OFFSET, &ota_header)) {
        LOG(LOG_LVL_ERROR, "failed to verify ota body.\r\n");
        return false;
    }

    LOG(LOG_LVL_INFO, "Succeed to verify OTA image content.\r\n");
    return true;
}

static int http_firmware_get_callback(const char *recvbuf, int32_t recvbuf_len, int32_t total_bytes, int8_t is_recv_finished)
{
    (void) total_bytes;

    if (is_recv_finished) {
        // check if download content ok
        if (!ota_persistent_finish(ota_ctx)) {
            LOG_E("ota persistent finish failed\r\n");
            return -1;
        }
    } else {
        if (!on_receive_firmware_data(ota_ctx, (const unsigned char *)recvbuf, recvbuf_len)) {
            LOG_E("receive firmware data failed\r\n");
            return -1;
        }
    }

    return recvbuf_len;
}

static int ota_upgrade(const char *url)
{
    HTTP_INFO *http_info = NULL;
    upgrade_priv_t *priv = OS_Malloc(sizeof(upgrade_priv_t));
    if (priv == NULL) {
        LOG_EMSG("malloc for upgrade_priv_t failed.\r\n");
        return -1;
    }

    memset(priv, 0, sizeof(upgrade_priv_t));

    priv->flash_ota_start_addr  = OTA_SPACE_OFFSET;

    ota_ctx = priv;

    if (NULL == (http_info = httpinfo_new())) {
        LOG_EMSG("malloc for @http_info failed.\r\n");
        OS_Free(priv);
        return -1;
    }

    int ret = 0;
    int recv_total = http_get_with_callback(http_info, (char *)url, http_firmware_get_callback);
    if (recv_total < 0) {
        LOG_EMSG("ota upgrade failed.\r\n");
        ret = recv_total;
    } else {
        LOG(LOG_LVL_INFO, "total received %d bytes. ota verify image ...\r\n", recv_total);

        if (ota_verify_download()) {
            update_ota_state();
            ln_chip_reboot();
        } else {
            LOG(LOG_LVL_ERROR, "upgrade verify failed\r\n");
            ret = -1;
        }
    }

    http_close(http_info);
    httpinfo_delete(http_info);
    OS_Free(priv);
    ota_ctx = NULL;

    return ret;
}

static OS_Thread_t ota_activate_thread = {0};

static void (*_on_activated)(void) = NULL;

static void ota_activate_thread_entry(void *arg)
{
    (void)(arg);

    while (!netdev_got_ip()) OS_MsDelay(100);
    LOG(LOG_LVL_INFO, "===========     qiniu app version %s     ===============================\r\n", APP_VERSION);

    LOG(LOG_LVL_INFO, "[qiniu] ota_activate_thread_entry 1 free heap: %d\r\n", OS_GetFreeHeapSize());

    http_check_version(URL_OTA_ACTIVATE);

    if (CFG.ota_882h.url[0] && CFG.ota_882h.version[0] && is_new_version(CFG.ota_882h.version)) {
        LOG(LOG_LVL_INFO, "Fonud new verison %s, do upgrade ...\r\n", CFG.ota_882h.version);
        LOG(LOG_LVL_INFO, "upgrade result: %d\r\n", ota_upgrade(CFG.ota_882h.url));
    }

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
