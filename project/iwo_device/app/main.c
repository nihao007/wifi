#include "flash_partition_table.h"
#include "hal/hal_interrupt.h"
#include "ln_at.h"
#include "ln_kv_api.h"
#include "ln_nvds.h"
#include "ln_utils.h"
#include "netif/ethernetif.h"
#include "osal/osal.h"
#include "proj_config.h"
#include "utils/debug/CmBacktrace/cm_backtrace.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "utils/runtime/runtime.h"
#include "utils/system_parameter.h"
#include "wifi.h"
#include "wifi_port.h"

#include "application.h"

#if defined(__CC_ARM)
void *$Sub$$malloc(size_t size) {
    void *addr = OS_Malloc(size);
    return addr;
}

void $Sub$$free(void *addr) {
    OS_Free(addr);
}
#endif

int main(int argc, char *argv[]) {
    LN_UNUSED(argc);
    LN_UNUSED(argv);

    // 0. check reboot cause
    ln_chip_get_reboot_cause();

    // 1.sys clock,interrupt
    SetSysClock();
    set_interrupt_priority();
    switch_global_interrupt(HAL_ENABLE);
    ln_runtime_measure_init();

    // 2. register os heap mem
    OS_DefineHeapRegions();

    log_init();

    cm_backtrace_init("iwo_device", "HW_V1.0", "SW_V1.0");
    LOG(LOG_LVL_INFO, "------  iwo ln wifi jxh ------\r\n");

    if (NVDS_ERR_OK != ln_nvds_init(NVDS_SPACE_OFFSET)) {
        LOG(LOG_LVL_ERROR, "NVDS init filed!\r\n");
    }

    if (KV_ERR_NONE != ln_kv_port_init(KV_SPACE_OFFSET, (KV_SPACE_OFFSET + KV_SPACE_SIZE))) {
        LOG(LOG_LVL_ERROR, "KV init filed!\r\n");
    }

    // init system parameter
    sysparam_integrity_check_all();

    // 3.rf preprocess,img cal
    wifi_rf_calibration();

    // Init wifi stack.
    wifi_init();
    // wlib_pvtcmd_output_cb_set(ln_at_vprintf);

    // Init lwip stack.
    lwip_tcpip_init();

    // Creat usr app task.
    applicationRun();

    OS_ThreadStartScheduler();

    return 0;
}

// ----------------------------------------------------------------------------
