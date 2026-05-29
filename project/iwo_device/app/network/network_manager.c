
#include "ln_utils.h"
#include "ln_wifi_err.h"
#include "osal/osal.h"
#include "utils/debug/log.h"
#include "utils/ln_psk_calc.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "utils/sysparam_factory_setting.h"
#include "utils/system_parameter.h"
#include "wifi.h"
#include "wifi_manager.h"

#include "cJSON.h"

#include "blufi.h"
#include "board.h"
#include "configuration.h"
#include "network_manager.h"

#define LOG_TAG "[NET]"
#define LOG_LEVEL LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

static char g_sta_ssid[SSID_MAX_LEN] = {0};
static char g_sta_pwd[PASSWORD_MAX_LEN] = {0};
static uint8_t psk_value[40] = {0x0};
static uint8_t g_sta_bssid[BSSID_LEN] = {0};

static bool g_flg_net_connected = false;

wifi_sta_connect_t g_connect = {
#if 1
    .ssid = g_sta_ssid,
    .pwd = g_sta_pwd,
#else
    .ssid = "TP-LINK_C0DE",
    .pwd = "12345678",
#endif
    .bssid = g_sta_bssid,
    .psk_value = NULL,
};

static struct {
    OS_Thread_t thread;
    OS_Queue_t queue;
    OS_Timer_t tmr_snd_device_info;

    char ssid[SSID_MAX_LEN];
    char pwd[PASSWORD_MAX_LEN];
    bool send_wifi_list_once;

    void (*on_config_start)(void);
    void (*on_config_stop)(void);
} netcfg_handle;

static void (*_on_net_connected_cb)(void);
static void (*_on_net_disconnected_cb)(void);
static void (*_on_net_connect_failed_cb)(void);

static void wifi_sta_connect_route(void) {
    wifi_sta_connect_t *conn = &g_connect;
    wifi_scan_cfg_t scan_cfg = {
        .channel = 0,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = 20,
    };

    conn->psk_value = NULL;
    if (strlen(conn->pwd) != 0) {
        if (0 == ln_psk_calc(conn->ssid, conn->pwd, psk_value, sizeof(psk_value))) {
            conn->psk_value = psk_value;
            hexdump(LOG_LVL_INFO, "psk value ", psk_value, sizeof(psk_value));
        }
    }

    int ret = wifi_sta_connect_v2(conn, &scan_cfg, 20);
    LOG_I("wifi_sta_connect_v2 ret: %d", ret);
}

static void netdev_get_ip_callback(struct netif *nif) {
    (void)(nif);
    LOG_I("wifi get ip callback");
    g_flg_net_connected = true;
    if (_on_net_connected_cb) {
        _on_net_connected_cb();
    }
}

void wifi_connected_callback(void *arg) {
    (void)(arg);
    LOG_I("wifi connected callback");
}

void wifi_disconnected_callback(void *arg) {
    (void)(arg);
    LOG_I("wifi disconnected callback");
    g_flg_net_connected = false;
    if (_on_net_disconnected_cb) {
        _on_net_disconnected_cb();
    }
}

static void wifi_connect_failed_cb(void *arg) {
    (void)(arg);
    wifi_sta_connect_failed_reason_t reason = *(wifi_sta_connect_failed_reason_t *)arg;
    LOG_I("wifi connect failed callback, reason = %d", reason);
    g_flg_net_connected = false;
    if (_on_net_connect_failed_cb) {
        _on_net_connect_failed_cb();
    }
}

static void wifi_scan_complete_cb(void *arg) {
    LN_UNUSED(arg);

    ln_list_t *list;
    uint8_t node_count = 0;

    wifi_manager_ap_list_update_enable(LN_FALSE);

    // 1.get ap info list.
    wifi_manager_get_ap_list(&list, &node_count);

    if (netcfg_handle.send_wifi_list_once == true) {
        netcfg_handle.send_wifi_list_once = false;
        blufi_net_config_send_wifi_list(list, node_count);
    }

    wifi_manager_ap_list_update_enable(LN_TRUE);
}

static OS_Thread_t g_wifi_init_sta_thread;

static void wifi_init_sta_entry(void *arg) {
    bool conn_route = (bool)(arg);

    wifi_manager_init();

    // 1. generate mac
    uint8_t *mac_addr = (uint8_t *)get_mac_addr();

    // 2. net device(lwip)
    netdev_set_mac_addr(NETIF_IDX_STA, mac_addr);
    netdev_set_active(NETIF_IDX_STA);
    netdev_get_ip_cb_set(netdev_get_ip_callback);

    // 3. wifi start
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_SCAN_COMPLETE, &wifi_scan_complete_cb);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_CONNECTED, &wifi_connected_callback);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_DISCONNECTED, &wifi_disconnected_callback);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_CONNECT_FAILED, &wifi_connect_failed_cb);

    // // use WPA3
    // extern void ln_wpa_sae_enable(void);
    // ln_wpa_sae_enable();
    if (WIFI_ERR_NONE != wifi_sta_start(mac_addr, WIFI_NO_POWERSAVE)) {
        LOG_E("[%s]wifi sta start filed!!!", __func__);
    }

    wifi_scan_cfg_t scan_cfg = {
        .channel = 0,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = 20,
    };
    wifi_sta_scan(&scan_cfg);

    if (conn_route) {
        wifi_sta_connect_route();
    }

    OS_ThreadDelete(&g_wifi_init_sta_thread);
}

void network_manager_init(void) {
    bool conn_route;

    do {
        int ret = sysparam_sta_conn_cfg_get(&g_connect);
        if (ret != SYSPARAM_ERR_NONE) {
            LOG_E("[%s:%d]sysparam_sta_conn_cfg_get failed!", __func__, __LINE__);
            conn_route = false;
            break;
        }

        if (0 == strlen(g_connect.ssid)) {
            LOG_I("[%s:%d]ssid is null !", __func__, __LINE__);
            conn_route = false;
            break;
        }
        conn_route = true;
    } while (0);

    OS_ThreadCreate(&g_wifi_init_sta_thread,
                    "wifi_sta",
                    wifi_init_sta_entry,
                    (void *)conn_route,
                    OS_PRIORITY_BELOW_NORMAL,
                    2 * 1024);

    if (!conn_route) {
        network_manager_netconfig_start();
    }
}

void network_manager_clear_config(void) {
    sysparam_sta_conn_cfg_factory_reset();
    LOG_I("reset wifi sta config");
}

void network_manager_save_config(void) {
    sysparam_sta_conn_cfg_update(&g_connect);
    LOG_I("save wifi sta config");
}

bool network_manager_route_connected(void) {
    return g_flg_net_connected;
}

void network_manager_on_net_connected(void (*cb)(void)) { _on_net_connected_cb = cb; }
void network_manager_on_net_disconnected(void (*cb)(void)) { _on_net_disconnected_cb = cb; }
void network_manager_on_net_connect_failed(void (*cb)(void)) { _on_net_connect_failed_cb = cb; }

#define AP_CONNECT_TIMEOUT 30000
#define NETCFG_MSG_QUEUE_SIZE (24)

enum netcfg_msg_type {
    NETCFG_ID_CONNECT_AP,
    NETCFG_ID_GET_WIFI_LIST,
    NETCFG_ID_SND_CUSTOM_DATA_DEVICE_INFO,
    NETCFG_ID_QUIT,
};

typedef struct {
    uint32_t id;
} ncfg_msg_t;

static void netcfg_msg_send(uint32_t id) {
    if (OS_QueueIsValid(&netcfg_handle.queue)) {
        ncfg_msg_t msg;
        msg.id = id;
        OS_QueueSend(&netcfg_handle.queue, &msg, OS_WAIT_FOREVER);
    }
}

static void timer_callback_call_send_device_info(TimerHandle_t pxTimer) {
    (void)pxTimer;
    netcfg_msg_send(NETCFG_ID_SND_CUSTOM_DATA_DEVICE_INFO);
}

static void netcfg_start_device_info_timer(void) {
    if (OS_TimerIsValid(&netcfg_handle.tmr_snd_device_info)) {
        return;
    }

    OS_TimerCreate(&netcfg_handle.tmr_snd_device_info,
                   OS_TIMER_PERIODIC,
                   timer_callback_call_send_device_info,
                   NULL,
                   OS_MSecsToTicks(1000));
    OS_TimerStart(&netcfg_handle.tmr_snd_device_info);
}

static void netcfg_stop_device_info_timer(void) {
    if (OS_TimerIsValid(&netcfg_handle.tmr_snd_device_info)) {
        if (OS_TimerIsActive(&netcfg_handle.tmr_snd_device_info)) {
            OS_TimerStop(&netcfg_handle.tmr_snd_device_info);
        }

        OS_TimerDelete(&netcfg_handle.tmr_snd_device_info);
        OS_TimerSetInvalid(&netcfg_handle.tmr_snd_device_info);
    }
}

static void cb_blufi_connect(void) {
    netcfg_handle.ssid[0] = '\0';
    netcfg_handle.pwd[0] = '\0';
    netcfg_start_device_info_timer();
}

static void cb_blufi_disconnect(void) {
    netcfg_stop_device_info_timer();
}

static void cb_blufi_get_ssid(const char *ssid, int len) {
    size_t ssid_len = len;
    if (ssid_len > SSID_MAX_LEN - 1) {
        ssid_len = SSID_MAX_LEN - 1;
    }
    memcpy(netcfg_handle.ssid, ssid, ssid_len);
    netcfg_handle.ssid[ssid_len] = 0;

    blufi_net_config_send_device_id();
    netcfg_stop_device_info_timer();

    if (netcfg_handle.pwd[0] != '\0') {
        netcfg_msg_send(NETCFG_ID_CONNECT_AP);
    }
}

static void cb_blufi_get_passwd(const char *passwd, int len) {
    size_t pwd_len = len;
    if (pwd_len > PASSWORD_MAX_LEN - 1) {
        pwd_len = PASSWORD_MAX_LEN - 1;
    }
    memcpy(netcfg_handle.pwd, passwd, pwd_len);
    netcfg_handle.pwd[pwd_len] = 0;

    netcfg_stop_device_info_timer();

    if (netcfg_handle.ssid[0] != '\0') {
        netcfg_msg_send(NETCFG_ID_CONNECT_AP);
    }
}

static void cb_blufi_request_wifi_list(void) {
    netcfg_msg_send(NETCFG_ID_GET_WIFI_LIST);
}

static void netcfg_task_entry(void *params) {
    (void)params;

    if (netcfg_handle.on_config_start) {
        netcfg_handle.on_config_start();
    }

    blufi_net_config_on_connect(cb_blufi_connect);
    blufi_net_config_on_disconnect(cb_blufi_disconnect);
    blufi_net_config_on_get_ssid(cb_blufi_get_ssid);
    blufi_net_config_on_get_passwd(cb_blufi_get_passwd);
    blufi_net_config_on_request_wifi_list(cb_blufi_request_wifi_list);
    blufi_net_config_start();

    ncfg_msg_t msg;
    bool done = false;

    while (!done) {
        if (OS_OK == OS_QueueReceive(&netcfg_handle.queue, (void *)&msg, OS_WAIT_FOREVER)) {
            LOG_I("netcfg_task_entry msg id %ld", msg.id);
            switch (msg.id) {
            case NETCFG_ID_CONNECT_AP: {
                LOG_I("wifi try connect:<%s,%s>", netcfg_handle.ssid, netcfg_handle.pwd);
                strcpy(g_connect.ssid, netcfg_handle.ssid);
                strcpy(g_connect.pwd, netcfg_handle.pwd);
                wifi_sta_connect_route();
                break;
            }
            case NETCFG_ID_GET_WIFI_LIST: {
                netcfg_stop_device_info_timer();
                OS_MsDelay(1500);
                netcfg_handle.send_wifi_list_once = true;
                wifi_sta_status_t status;
                wifi_get_sta_status(&status);
                if (status == WIFI_STA_STATUS_SCANING) {
                    break;
                }

                wifi_scan_cfg_t scan_cfg = {
                    .channel = 0,
                    .scan_type = WIFI_SCAN_TYPE_ACTIVE,
                    .scan_time = 50, /* 增加到 50ms 以确保扫描完成 */
                };
                wifi_sta_scan(&scan_cfg);
                break;
            }
            case NETCFG_ID_SND_CUSTOM_DATA_DEVICE_INFO: {
                blufi_net_config_send_device_info();
                break;
            }
            case NETCFG_ID_QUIT:
                done = true;
                break;
            default:
                break;
            }
        }
    }

    netcfg_stop_device_info_timer();
    OS_QueueDelete(&netcfg_handle.queue);

    blufi_net_config_stop();

    if (netcfg_handle.on_config_stop) {
        netcfg_handle.on_config_stop();
    }

    OS_ThreadSetInvalid(&netcfg_handle.thread);
    vTaskDelete(NULL);
}

bool network_manager_netconfig_is_running(void) {
    return OS_ThreadIsValid(&netcfg_handle.thread);
}

void network_manager_netconfig_start(void) {
    OS_QueueCreate(&netcfg_handle.queue, NETCFG_MSG_QUEUE_SIZE, sizeof(ncfg_msg_t));

    if (OS_OK != OS_ThreadCreate(&netcfg_handle.thread,
                                 "netcfg",
                                 netcfg_task_entry,
                                 NULL,
                                 OS_PRIORITY_ABOVE_NORMAL,
                                 2 * 1024)) {
        OS_QueueDelete(&netcfg_handle.queue);
        OS_ThreadSetInvalid(&netcfg_handle.thread);
        return;
    }

    return;
}

void network_manager_netconfig_stop(void) {
    if (network_manager_netconfig_is_running()) {
        netcfg_msg_send(NETCFG_ID_QUIT);
    }
}

void network_manager_on_netconfig_start(void (*cb)(void)) { netcfg_handle.on_config_start = cb; }
void network_manager_on_netconfig_stop(void (*cb)(void)) { netcfg_handle.on_config_stop = cb; }
