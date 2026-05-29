#include "common.h"
#include "configuration.h"

#include "httpsclient.h"
#include "httpsclient_debug.h"
#include "httpsclient_wrapper.h"
#include "ln_utils.h"
#include "netif/ethernetif.h"

#include "cJSON.h"

#include "board.h"
#include "ota.h"

static void (*_on_ota_882h_ready)(void);
static void (*_on_ota_check_done)(void);

static OS_Thread_t ota_upgrade_thread;

static bool ota_882h_try_upgrade(HTTP_INFO *http_info) {
    LN_UNUSED(http_info);
    return false;
}

static void ota_upgrade_thread_entry(void *arg) {
    (void)(arg);
    HTTP_INFO *http_info = NULL;

    while (!netdev_got_ip()) OS_MsDelay(100);

    http_info = httpinfo_new();
    if (NULL == http_info) {
        LOG(LOG_LVL_ERROR, "malloc for @http_info failed.\r\n");
        goto __EXIT;
    }

    if (ota_882h_try_upgrade(http_info)) {
        LOG(LOG_LVL_INFO, "[OTA] LN882h upgrade done, entering boot...\r\n");
        OS_MsDelay(100);
        boardReboot();
        while (1);
    }

    if (_on_ota_check_done)
        _on_ota_check_done();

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

void ota_upgrade_on_ready(void (*cb)(void)) { _on_ota_882h_ready = cb; }

void ota_upgrade_on_check_done(void (*cb)(void)) { _on_ota_check_done = cb; }
