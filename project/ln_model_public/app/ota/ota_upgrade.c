#include "common.h"
#include "ln_utils.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "netif/ethernetif.h"
#include "httpsclient.h"
#include "httpsclient_wrapper.h"
#include "httpsclient_debug.h"
#include "ota.h"
#include "cJSON.h"
#include "configuration.h"

#define URL_GX8006_VERSION_CHECK "http://192.168.111.190:8000/ota/version"

static void (*_on_ota_8006_upgrade_start)(void);
static void (*_on_ota_8006_upgraded)(void);
static void (*_on_ota_882h_ready)(void);
static void (*_on_ota_check_done)(void);

static OS_Thread_t ota_upgrade_thread;

static uint32_t version_to_number(const char *version)
{
    LN_ASSERT(version);
    int major = 0, minor = 0, patch = 0;
    sscanf(version, "%d.%d.%d", &major, &minor, &patch);
    return (major * 1000000) + (minor * 1000) + patch;
}

static int ota_8006_download_callback(const char *recvbuf, int32_t recvbuf_len, int32_t total_bytes, int8_t is_recv_finished)
{
    LN_UNUSED(total_bytes);
    ota_gx8006_upgrade_on_downloading((const uint8_t *)recvbuf, (uint32_t)recvbuf_len, is_recv_finished);
    return 0;
}

static bool ota_8006_try_upgrade(HTTP_INFO *http_info)
{
    int ret;
    bool status = false;
    cJSON *json = NULL, *version = NULL, *size = NULL, *url = NULL;
    char ver_resp[128] = {0};
    uint32_t ver_new_digital = 0, ver_current_digital = 0;
    int ver_size = 0;

    LOG(LOG_LVL_INFO, "[OTA] GX8006 version check start\r\n");

    ret = http_get(http_info, URL_GX8006_VERSION_CHECK, ver_resp, sizeof(ver_resp));
    if (ret <= 0)
    {
        LOG(LOG_LVL_ERROR, "[OTA] HTTP GET failed\r\n");
        goto __EXIT;
    }

    LOG(LOG_LVL_INFO, "[OTA] GX8006 version check response: %s\r\n", ver_resp);
    json = cJSON_Parse(ver_resp);
    if (NULL == json)
    {
        LOG(LOG_LVL_ERROR, "[OTA] HTTP GET response parse failed\r\n");
        goto __EXIT;
    }

    url = cJSON_GetObjectItem(json, "url");
    size = cJSON_GetObjectItem(json, "size");
    version = cJSON_GetObjectItem(json, "version");
    if (NULL == url || NULL == version || NULL == size)
    {
        LOG(LOG_LVL_ERROR, "[OTA] NULL node find, URL{%p} Version{%p} Size{%p}\r\n", url, version, size);
        goto __EXIT;
    }

    ver_current_digital = version_to_number(CFG.sbot.version);
    ver_size = size->valueint;
    ver_new_digital = version_to_number(version->valuestring);
    LOG(LOG_LVL_INFO, "[OTA] current version: %ld, new version: %ld\r\n", ver_current_digital, ver_new_digital);
    if (ver_current_digital == ver_new_digital)
    {
        LOG(LOG_LVL_INFO, "[OTA] current version is the same as the new version\r\n");
        status = true;
        goto __EXIT;
    }

    if (ver_size <= 0)
    {
        LOG(LOG_LVL_ERROR, "[OTA] Firmware size{%d} invalid\r\n", ver_size);
        goto __EXIT;
    }

    if (_on_ota_8006_upgrade_start) _on_ota_8006_upgrade_start();
    ota_gx8006_env_setup();
    if (ota_gx8006_upgrade_on_begin((uint32_t)ver_size))
    {
        LOG(LOG_LVL_ERROR, "[OTA] GX8006 upgrade on begin failed\r\n");
        goto __BOOT_FAILED;
    }

    LOG(LOG_LVL_INFO, "[OTA] GX8006 version check url: %s\r\n", url->valuestring);
    ret = http_get_with_callback(http_info, url->valuestring, ota_8006_download_callback);
    if (!ota_gx8006_upgrade_on_end()) status = true;

__BOOT_FAILED:
    ota_gx8006_env_teardown();
    if (_on_ota_8006_upgraded) _on_ota_8006_upgraded();

__EXIT:
    if (json) cJSON_Delete(json);
    return status;
}

static bool ota_882h_try_upgrade(HTTP_INFO *http_info)
{
    LN_UNUSED(http_info);
    return false;
}

static void ota_upgrade_thread_entry(void *arg)
{
    (void)(arg);
    HTTP_INFO *http_info = NULL;

    while (!netdev_got_ip()) OS_MsDelay(100);

    http_info = httpinfo_new();
    if (NULL == http_info)
    {
        LOG(LOG_LVL_ERROR, "malloc for @http_info failed.\r\n");
        goto __EXIT;
    }

    if (ota_882h_try_upgrade(http_info))
    {
        LOG(LOG_LVL_INFO, "[OTA] LN882h upgrade done, entering boot...\r\n");
        OS_MsDelay(100);
        ln_chip_reboot();
        while(1);
    }

    LOG(LOG_LVL_INFO, "[OTA] GX8006 upgrade %s\r\n", ota_8006_try_upgrade(http_info) ? "done" : "failed");

    if (_on_ota_check_done) _on_ota_check_done();

__EXIT:
    if (http_info)
    {
        http_close(http_info);
        httpinfo_delete(http_info);
    }
    OS_ThreadDelete(&ota_upgrade_thread);
}

int ota_upgrade_init(void)
{
    LOG(LOG_LVL_INFO, "OTA upgrade init free heap: %d\r\n", OS_GetFreeHeapSize());
    LN_ASSERT(OS_OK == OS_ThreadCreate(&ota_upgrade_thread, "ota_upg", ota_upgrade_thread_entry, NULL, OS_PRIORITY_NORMAL, 4*1024));
    return 0;
}

void ota_upgrade_on_core0_upgrade_start(void (*cb)(void)) { _on_ota_8006_upgrade_start = cb; }

void ota_upgrade_on_core0_upgraded(void (*cb)(void)) { _on_ota_8006_upgraded = cb; }

void ota_upgrade_on_ready(void (*cb)(void)) { _on_ota_882h_ready = cb; }

void ota_upgrade_on_check_done(void (*cb)(void)) { _on_ota_check_done = cb; }
