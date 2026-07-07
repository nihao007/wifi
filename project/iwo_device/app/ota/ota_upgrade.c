#include <string.h>

#include "common.h"
#include "configuration.h"

#include "flash_partition_table.h"
#include "hal/hal_flash.h"
#include "httpsclient.h"
#include "httpsclient_debug.h"
#include "httpsclient_wrapper.h"
#include "ln_nvds.h"
#include "ln_utils.h"
#include "netif/ethernetif.h"
#include "ota_image.h"
#include "ota_port.h"
#include "ota_types.h"

#include "board.h"
#include "ota.h"

#define OTA_DOWNLOAD_URL_SIZE (512)
#define OTA_DOWNLOAD_STACK_SIZE (8 * 1024)
#define OTA_SECTOR_SIZE_4KB (4 * 1024)

static void (*_on_ota_882h_ready)(void);
static void (*_on_ota_check_done)(void);

static OS_Thread_t ota_upgrade_thread;
static OS_Thread_t ota_download_thread;

static bool s_ota_downloading = false;
static char s_ota_url[OTA_DOWNLOAD_URL_SIZE];
static char *s_ota_sector_buf = NULL;
static int32_t s_ota_sector_offset = 0;
static int32_t s_flash_ota_offset = 0;
static bool s_ota_persistent_started = false;
static bool s_ota_ready_to_verify = false;
static bool s_ota_precheck_ok = false;

static bool ota_882h_try_upgrade(HTTP_INFO *http_info) {
    LN_UNUSED(http_info);
    return false;
}

static bool ota_download_precheck(uint32_t app_offset, image_hdr_t *ota_hdr) {
    image_hdr_t app_hdr;

    if (ota_hdr == NULL) {
        return false;
    }

    if (OTA_ERR_NONE != image_header_fast_read(app_offset, &app_hdr)) {
        LOG(LOG_LVL_ERROR, "[OTA] read app header failed\r\n");
        return false;
    }

    if (ota_hdr->image_type != IMAGE_TYPE_ORIGINAL && ota_hdr->image_type != IMAGE_TYPE_ORIGINAL_XZ) {
        LOG(LOG_LVL_ERROR, "[OTA] unsupported image type:%ld\r\n", (uint32_t)ota_hdr->image_type);
        return false;
    }

    if (((ota_hdr->ver.ver_major << 8) + ota_hdr->ver.ver_minor) ==
        ((app_hdr.ver.ver_major << 8) + app_hdr.ver.ver_minor)) {
        LOG(LOG_LVL_ERROR, "[OTA] same version, skip upgrade\r\n");
        return false;
    }

    if (((ota_hdr->img_size_orig + sizeof(image_hdr_t)) > APP_SPACE_SIZE) ||
        ((ota_hdr->img_size_orig_xz + sizeof(image_hdr_t)) > OTA_SPACE_SIZE)) {
        LOG(LOG_LVL_ERROR, "[OTA] image size check failed\r\n");
        return false;
    }

    return true;
}

static bool ota_persistent_start(void) {
    if (s_ota_sector_buf == NULL) {
        s_ota_sector_buf = OS_Malloc(OTA_SECTOR_SIZE_4KB);
        if (s_ota_sector_buf == NULL) {
            LOG(LOG_LVL_ERROR, "[OTA] alloc sector buffer failed\r\n");
            return false;
        }
    }

    memset(s_ota_sector_buf, 0, OTA_SECTOR_SIZE_4KB);
    s_ota_sector_offset = 0;
    s_flash_ota_offset = 0;
    s_ota_ready_to_verify = false;
    s_ota_precheck_ok = false;
    s_ota_persistent_started = true;
    return true;
}

static void ota_persistent_abort(void) {
    if (s_ota_sector_buf) {
        OS_Free(s_ota_sector_buf);
        s_ota_sector_buf = NULL;
    }

    s_ota_sector_offset = 0;
    s_flash_ota_offset = 0;
    s_ota_persistent_started = false;
    s_ota_ready_to_verify = false;
    s_ota_precheck_ok = false;
}

static bool ota_program_sector(void) {
    uint32_t flash_addr = OTA_SPACE_OFFSET + s_flash_ota_offset;

    if (s_flash_ota_offset == 0) {
        if (!ota_download_precheck(APP_SPACE_OFFSET, (image_hdr_t *)s_ota_sector_buf)) {
            LOG(LOG_LVL_ERROR, "[OTA] download precheck failed\r\n");
            s_ota_precheck_ok = false;
            return false;
        }
        s_ota_precheck_ok = true;
    }

    LOG(LOG_LVL_INFO, "[OTA] write flash: 0x%08lx\r\n", flash_addr);
    hal_flash_erase(flash_addr, OTA_SECTOR_SIZE_4KB);
    hal_flash_program(flash_addr, OTA_SECTOR_SIZE_4KB, (uint8_t *)s_ota_sector_buf);

    s_flash_ota_offset += OTA_SECTOR_SIZE_4KB;
    memset(s_ota_sector_buf, 0, OTA_SECTOR_SIZE_4KB);
    s_ota_sector_offset = 0;
    return true;
}

static bool ota_persistent_write(const char *buf, int32_t buf_len) {
    if (!s_ota_persistent_started || buf == NULL || buf_len <= 0) {
        return true;
    }

    while (buf_len > 0) {
        int32_t writable = OTA_SECTOR_SIZE_4KB - s_ota_sector_offset;
        int32_t copy_len = buf_len < writable ? buf_len : writable;

        memcpy(s_ota_sector_buf + s_ota_sector_offset, buf, copy_len);
        s_ota_sector_offset += copy_len;
        buf += copy_len;
        buf_len -= copy_len;

        if (s_ota_sector_offset >= OTA_SECTOR_SIZE_4KB) {
            if (!ota_program_sector()) {
                return false;
            }
        }
    }

    return true;
}

static bool ota_persistent_finish(void) {
    if (!s_ota_persistent_started) {
        return false;
    }

    if (s_ota_sector_offset > 0) {
        if (!ota_program_sector()) {
            return false;
        }
    }

    if (s_ota_sector_buf) {
        OS_Free(s_ota_sector_buf);
        s_ota_sector_buf = NULL;
    }

    s_ota_sector_offset = 0;
    s_flash_ota_offset = 0;
    s_ota_persistent_started = false;
    s_ota_ready_to_verify = true;
    return true;
}

static int ota_http_get_callback(const char *recvbuf, int32_t recvbuf_len, int32_t total_bytes, int8_t is_recv_finished) {
    if (!is_recv_finished) {
        if (!ota_persistent_write(recvbuf, recvbuf_len)) {
            return -1;
        }
    } else {
        if (!ota_persistent_finish()) {
            return -1;
        }
        LOG(LOG_LVL_INFO, "[OTA] recv finished, total:%ld\r\n", total_bytes);
    }

    return recvbuf_len;
}

static bool ota_verify_download(void) {
    image_hdr_t ota_header;

    if (OTA_ERR_NONE != image_header_fast_read(OTA_SPACE_OFFSET, &ota_header)) {
        LOG(LOG_LVL_ERROR, "[OTA] read ota header failed\r\n");
        return false;
    }

    if (OTA_ERR_NONE != image_header_verify(&ota_header)) {
        LOG(LOG_LVL_ERROR, "[OTA] verify ota header failed\r\n");
        return false;
    }

    if (OTA_ERR_NONE != image_body_verify(OTA_SPACE_OFFSET, &ota_header)) {
        LOG(LOG_LVL_ERROR, "[OTA] verify ota body failed\r\n");
        return false;
    }

    LOG(LOG_LVL_INFO, "[OTA] verify ota image ok\r\n");
    return true;
}

static bool ota_update_state(void) {
    if (NVDS_ERR_OK != ln_nvds_set_ota_upg_state(UPG_STATE_DOWNLOAD_OK)) {
        LOG(LOG_LVL_ERROR, "[OTA] set upgrade state failed\r\n");
        return false;
    }
    return true;
}

static void ota_download_thread_entry(void *arg) {
    (void)arg;
    HTTP_INFO *http_info = NULL;
    int recv_total = -1;
    bool upgrade_ready = false;

    while (!netdev_got_ip()) {
        OS_MsDelay(500);
    }

    LOG(LOG_LVL_INFO, "[OTA] start url:%s, free heap:%d\r\n", s_ota_url, OS_GetFreeHeapSize());

    if (OTA_ERR_NONE != ota_port_init()) {
        LOG(LOG_LVL_ERROR, "[OTA] port init failed\r\n");
        goto __EXIT;
    }

    http_info = httpinfo_new();
    if (http_info == NULL) {
        LOG(LOG_LVL_ERROR, "[OTA] alloc http info failed\r\n");
        goto __EXIT;
    }

    if (0 != http_init(&http_info, false)) {
        LOG(LOG_LVL_ERROR, "[OTA] http init failed\r\n");
        goto __EXIT;
    }

    if (ota_persistent_start()) {
        recv_total = http_get_with_callback(http_info, s_ota_url, ota_http_get_callback);
    }

    if (recv_total <= 0) {
        LOG(LOG_LVL_ERROR, "[OTA] http get failed:%d\r\n", recv_total);
        goto __EXIT;
    }

    LOG(LOG_LVL_INFO, "[OTA] total received:%d\r\n", recv_total);

    if (s_ota_precheck_ok && s_ota_ready_to_verify && ota_verify_download() && ota_update_state()) {
        upgrade_ready = true;
    }

__EXIT:
    if (http_info) {
        http_close(http_info);
        httpinfo_delete(http_info);
        http_info = NULL;
    }

    if (!upgrade_ready) {
        ota_persistent_abort();
    }

    s_ota_downloading = false;

    if (upgrade_ready) {
        if (_on_ota_882h_ready) {
            _on_ota_882h_ready();
        }
        LOG(LOG_LVL_INFO, "[OTA] upgrade ready, reboot\r\n");
        OS_MsDelay(100);
        boardReboot();
        while (1) {
        }
    }

    if (_on_ota_check_done) {
        _on_ota_check_done();
    }

    OS_ThreadDelete(&ota_download_thread);
}

static void ota_upgrade_thread_entry(void *arg) {
    (void)(arg);
    HTTP_INFO *http_info = NULL;

    while (!netdev_got_ip()) {
        OS_MsDelay(100);
    }

    http_info = httpinfo_new();
    if (NULL == http_info) {
        LOG(LOG_LVL_ERROR, "malloc for @http_info failed.\r\n");
        goto __EXIT;
    }

    if (ota_882h_try_upgrade(http_info)) {
        LOG(LOG_LVL_INFO, "[OTA] LN882h upgrade done, entering boot...\r\n");
        OS_MsDelay(100);
        boardReboot();
        while (1) {
        }
    }

    if (_on_ota_check_done) {
        _on_ota_check_done();
    }

__EXIT:
    if (http_info) {
        http_close(http_info);
        httpinfo_delete(http_info);
    }
    OS_ThreadDelete(&ota_upgrade_thread);
}

int ota_upgrade_init(void) {
    LOG(LOG_LVL_INFO, "OTA upgrade init free heap: %d\r\n", OS_GetFreeHeapSize());
    LN_ASSERT(OS_OK == OS_ThreadCreate(&ota_upgrade_thread, "ota_upg", ota_upgrade_thread_entry, NULL, OS_PRIORITY_NORMAL, 4 * 1024));
    return 0;
}

int ota_upgrade_start(const char *url) {
    if (url == NULL || url[0] == '\0') {
        return -1;
    }

    if (s_ota_downloading) {
        return -2;
    }

    size_t url_len = strlen(url);
    if (url_len >= sizeof(s_ota_url)) {
        return -3;
    }

    memset(s_ota_url, 0, sizeof(s_ota_url));
    memcpy(s_ota_url, url, url_len);

    s_ota_downloading = true;
    if (OS_OK != OS_ThreadCreate(&ota_download_thread,
                                 "ota_dl",
                                 ota_download_thread_entry,
                                 NULL,
                                 OS_PRIORITY_NORMAL,
                                 OTA_DOWNLOAD_STACK_SIZE)) {
        s_ota_downloading = false;
        s_ota_url[0] = '\0';
        return -4;
    }

    return 0;
}

void ota_upgrade_on_ready(void (*cb)(void)) { _on_ota_882h_ready = cb; }

void ota_upgrade_on_check_done(void (*cb)(void)) { _on_ota_check_done = cb; }
