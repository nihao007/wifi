#include "network_manager.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "utils/system_parameter.h"
#include "utils/sysparam_factory_setting.h"
#include "utils/ln_psk_calc.h"
#include "ln_utils.h"
#include "utils/debug/log.h"
#include "osal/osal.h"
#include "wifi.h"
#include "ln_wifi_err.h"
#include "cJSON.h"
#include "usr_ble_app.h"
#include "wifi_manager.h"
#include "configuration.h"
#include "board_info.h"

#define WIFI_AP_CONFIG_ENABLE             (1)
#define NETCFG_KEY_LONG_PRESS_MS          (5000)
#define NETCFG_KEY_PRESS_CHECK_MS         (100)

#define PM_WIFI_DEFAULT_PS_MODE           (WIFI_NO_POWERSAVE)
#define WIFI_USER_USE_WPA3                (0) /* 0: Not use; 1: Use */

#if WIFI_AP_CONFIG_ENABLE
    #define CONFIG_NET_CONFIG_PORT        (GPIOA_BASE)
    #define CONFIG_NET_CONFIG_PIN         (GPIO_PIN_10)
#endif

enum netcfg_msg_type {
    NETCFG_ID_WAIT_NET_CONFIG = 0,
    NETCFG_ID_GOT_NET_INFO,
    NETCFG_ID_WIFI_CONNECTED,
    NETCFG_ID_DEV_ACTIVATED,
    NETCFG_ID_NO_ACTIVATED,
    NETCFG_ID_SUCCESSFUL,
};

typedef enum
{
    NETCFG_WAIT_NET_CONFIG  = 0, //未配网状态
    NETCFG_GOT_NET_INFO     = 1, //获取到ssid/pwd
    NETCFG_WIFI_CONNECTED   = 2, //连接路由器 got_ip
    NETCFG_DEV_ACTIVATED    = 3,
    NETCFG_DEV_NO_ACTIVATED = 4,
    NETCFG_SUCCESSFUL       = 5, //配网成功（连接云端成功）
}net_cfg_state_code_t;

static char g_sta_ssid[SSID_MAX_LEN]    = {0};
static char g_sta_pwd[PASSWORD_MAX_LEN] = {0};
static uint8_t psk_value[40] = {0x0};
static uint8_t g_sta_bssid[BSSID_LEN] = {0};

static uint8_t netcfg_mode = 0;
static uint8_t g_route_state = NETCFG_WAIT_NET_CONFIG;

wifi_sta_connect_t g_connect = {
#if WIFI_AP_CONFIG_ENABLE
    .ssid    = g_sta_ssid,
    .pwd     = g_sta_pwd,
#else
    .ssid    = "TP-LINK_C0DE",
    .pwd     = "12345678",
#endif
    .bssid   = g_sta_bssid,
    .psk_value = NULL,
};

typedef struct {
    uint16_t  id;
    uint16_t  len;
    void     *msg;
} ncfg_msg_t;
#define NETCFG_MSG_QUEUE_SIZE    (24)
static OS_Queue_t _msg_queue;

static void (*_on_netconfig_start_cb)(void);
static void (*_on_netconfig_got_net_info_cb)(void);
static void (*_on_netconfig_ready_cb)(void);
static void (*_on_netconfig_succeed_cb)(void);
static void (*_on_netconfig_failed_cb)(void);
static void (*_on_net_connected_cb)(void);
static void (*_on_net_disconnected_cb)(void);
static void (*_on_net_connect_failed_cb)(void);

static void _msg_queue_send(uint16_t id, uint16_t length, void *msg) {
    ncfg_msg_t _msg;
    _msg.id = id;
    _msg.len = length;
    _msg.msg = msg;
    if (_msg_queue.handle != NULL) {
        OS_QueueSend(&_msg_queue, &_msg, OS_WAIT_FOREVER);
    }
}

void wifi_sta_connect_route(void)
{
    wifi_sta_connect_t *conn = &g_connect;
    wifi_scan_cfg_t scan_cfg = {
        .channel   = 0,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = 20,
    };

    conn->psk_value = NULL;
    if (strlen(conn->pwd) != 0) {
        if (0 == ln_psk_calc(conn->ssid, conn->pwd, psk_value, sizeof (psk_value))) {
            conn->psk_value = psk_value;
            hexdump(LOG_LVL_INFO, "psk value ", psk_value, sizeof(psk_value));
        }
    }

    int ret = wifi_sta_connect_v2(conn, &scan_cfg, 60);
    LOG(LOG_LVL_INFO, "wifi_sta_connect_v2 ret: %d\r\n", ret);
}

bool is_net_config_ok(wifi_sta_connect_t *conn_cfg)
{
    int ret = sysparam_sta_conn_cfg_get(conn_cfg);
    if (ret != SYSPARAM_ERR_NONE) {
        LOG(LOG_LVL_ERROR, "[%s:%d]sysparam_sta_conn_cfg_get failed!\r\n", __func__, __LINE__);
        return false;
    }
    if (0 == strlen(conn_cfg->ssid)) {
        LOG(LOG_LVL_INFO, "[%s:%d]ssid is null !\r\n", __func__, __LINE__);
        return false;
    }

    return true;
}


static void ble_send_wifi_ap_list(void)
{
    ln_list_t *list;
    uint8_t node_count = 0;
    ap_info_node_t *pnode;
    char json_str_buf[88] = {0};
    #define AP_STR "{\"rssi\":%d,\"mac\":\"%02X%02X%02X%02X%02X%02X\",\"ssid\":\"%s\"}\r\n"
    int8_t ap_max = 30;

    #define SEND_WIFI_LIST_TIME_MIN  3000
    static uint32_t last_tick = 0;
    if ((OS_GetTicks() - last_tick) < SEND_WIFI_LIST_TIME_MIN) {
        last_tick = OS_GetTicks();
        return;
    }
    last_tick = OS_GetTicks();

    wifi_manager_ap_list_update_enable(LN_FALSE);
    // 1.get ap info list.
    wifi_manager_get_ap_list(&list, &node_count);
    // 2.print all ap info in the list.
    LN_LIST_FOR_EACH_ENTRY(pnode, ap_info_node_t, list,list)
    {
        uint8_t * m = (uint8_t*)pnode->info.bssid;
        ap_info_t *ap_info = &pnode->info;

        if ((strlen(ap_info->ssid) > 0) && (ap_max--)) {
            snprintf(json_str_buf, sizeof(json_str_buf), AP_STR, ap_info->rssi, m[0],m[1],m[2],m[3],m[4],m[5], ap_info->ssid);
            ble_trans_svr_notify_send(json_str_buf, strlen(json_str_buf));
            LOG(LOG_LVL_INFO, "\t%s", (char *)json_str_buf);
        }
    }
    LOG(LOG_LVL_INFO, "=====================>\r\n");
    wifi_manager_ap_list_update_enable(LN_TRUE);
}

void netconfig_info_parser(char *data, uint16_t data_len)
{
    (void)(data_len);
    //{"ForceGetSSID":"true"}
    //{"ssid":"tplink","password":"12345678"}
    cJSON *root = cJSON_Parse((char*)data);
    if (root != NULL) {
        cJSON *ssid = cJSON_GetObjectItem(root, "ssid");
        cJSON *password = cJSON_GetObjectItem(root, "password");
        cJSON *force_get_ssid = cJSON_GetObjectItem(root, "ForceGetSSID");

        if (ssid && cJSON_IsString(ssid) && password && cJSON_IsString(password)) {
            LOG(LOG_LVL_INFO, "ssid:%s\r\n",ssid->valuestring);
            LOG(LOG_LVL_INFO, "password:%s\r\n",password->valuestring);
            strcpy(g_connect.ssid, ssid->valuestring);
            strcpy(g_connect.pwd, password->valuestring);
            _msg_queue_send(NETCFG_ID_GOT_NET_INFO, 0, NULL);
        }

        if (force_get_ssid && cJSON_IsString(force_get_ssid)) {
            _msg_queue_send(NETCFG_ID_WAIT_NET_CONFIG, 0, NULL);
        }
    }
}

static void ble_send_netcfg_state(int netcfg_state)
{
    char json_str_buf[60] = {0};
    snprintf(json_str_buf, sizeof(json_str_buf), "{\"sta_code\":\"%d\"}\r\n", netcfg_state);
    ble_trans_svr_notify_send(json_str_buf, strlen(json_str_buf));
    LOG(LOG_LVL_INFO, "\t%s", (char *)json_str_buf);
}

static void ble_send_activation_code(char *act_code)
{
    char json_str_buf[60] = {0};
    snprintf(json_str_buf, sizeof(json_str_buf), "{\"act_code\":\"%s\"}\r\n", act_code);
    ble_trans_svr_notify_send(json_str_buf, strlen(json_str_buf));
    LOG(LOG_LVL_INFO, "\t%s", (char *)json_str_buf);
}

void netdev_get_ip_callback(struct netif *nif) {
    (void)(nif);
    LOG(LOG_LVL_INFO, "wifi get ip callback\r\n");
    g_route_state = NETCFG_WIFI_CONNECTED;
    if (_on_net_connected_cb) _on_net_connected_cb();
    _msg_queue_send(NETCFG_ID_WIFI_CONNECTED, 0, NULL);
}

void device_notify_activation_state(bool is_activated) {
    if (is_activated) {
        _msg_queue_send(NETCFG_ID_DEV_ACTIVATED, 0, NULL);
    } else  {
        _msg_queue_send(NETCFG_ID_NO_ACTIVATED, 0, NULL);
    }
}

void netcfg_app_task_entry(void *params)
{
    (void)(params);
    ncfg_msg_t _msg;
    while (1)
    {
        if(OS_OK == OS_QueueReceive(&_msg_queue, (void *)&_msg, OS_WAIT_FOREVER))
        {
            switch(_msg.id)
            {
                case NETCFG_ID_WAIT_NET_CONFIG:
                    ble_send_wifi_ap_list();
                    break;
                case NETCFG_ID_GOT_NET_INFO:
                    ble_send_netcfg_state(NETCFG_GOT_NET_INFO);
                    if (_on_netconfig_got_net_info_cb) _on_netconfig_got_net_info_cb();
                    wifi_sta_connect_route();
                    break;
                case NETCFG_ID_WIFI_CONNECTED:
                    sysparam_sta_conn_cfg_update((const wifi_sta_connect_t *)&g_connect);
                    ble_send_netcfg_state(NETCFG_WIFI_CONNECTED);
                    break;
                case NETCFG_ID_DEV_ACTIVATED:
                    ble_send_netcfg_state(NETCFG_DEV_ACTIVATED);
                    break;
                case NETCFG_ID_NO_ACTIVATED:
                    ble_send_netcfg_state(NETCFG_DEV_NO_ACTIVATED);
                    ble_send_activation_code(CFG.activate.act_code);
                    break;
                case NETCFG_ID_SUCCESSFUL:
                    ble_send_netcfg_state(NETCFG_SUCCESSFUL);
                    break;
                default:
                    break;
            }
        }
    }
}

void netconfig_task_creat(void)
{
    static OS_Thread_t g_netcfg_app_thread;
    #define _TASK_STACK_SIZE    (2*1024)

    OS_QueueCreate(&_msg_queue, NETCFG_MSG_QUEUE_SIZE, sizeof(ncfg_msg_t));
    OS_ThreadCreate(&g_netcfg_app_thread, "netcfg", netcfg_app_task_entry, NULL, OS_PRIORITY_BELOW_NORMAL, _TASK_STACK_SIZE);
}


void wifi_connected_callback(void * arg) {
    (void)(arg);
    LOG(LOG_LVL_INFO, "wifi connected callback\r\n");
    // note 移动到获取到IP地址(netdev_get_ip_callback)后
    // g_route_state = NETCFG_WIFI_CONNECTED;
    // if (_on_net_connected_cb) _on_net_connected_cb();
}

void wifi_disconnected_callback(void * arg) {
    (void)(arg);
    LOG(LOG_LVL_INFO, "wifi disconnected callback\r\n");
    g_route_state = NETCFG_WAIT_NET_CONFIG;
    if (_on_net_disconnected_cb) _on_net_disconnected_cb();
}

static void wifi_connect_failed_cb(void * arg)
{
    (void)(arg);
    wifi_sta_connect_failed_reason_t reason = *(wifi_sta_connect_failed_reason_t*)arg;
    LOG(LOG_LVL_INFO, "wifi connect failed callback, reason = %d\r\n", reason);
    g_route_state = NETCFG_WAIT_NET_CONFIG;
    if (_on_net_connect_failed_cb) _on_net_connect_failed_cb();
}

static void wifi_scan_complete_cb(void * arg)
{
    LN_UNUSED(arg);

    ln_list_t *list;
    uint8_t node_count = 0;
    ap_info_node_t *pnode;

    wifi_manager_ap_list_update_enable(LN_FALSE);

    // 1.get ap info list.
    wifi_manager_get_ap_list(&list, &node_count);

    // 2.print all ap info in the list.
    LN_LIST_FOR_EACH_ENTRY(pnode, ap_info_node_t, list,list)
    {
/*
        uint8_t * mac = (uint8_t*)pnode->info.bssid;
        ap_info_t *ap_info = &pnode->info;
        LOG(LOG_LVL_INFO, "\tCH=%2d,RSSI= %3d,", ap_info->channel, ap_info->rssi);
        LOG(LOG_LVL_INFO, "BSSID:[%02X:%02X:%02X:%02X:%02X:%02X],SSID:\"%s\"\r\n", \
                            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], ap_info->ssid);
*/
    }

    wifi_manager_ap_list_update_enable(LN_TRUE);
}
static OS_Thread_t g_wifi_init_sta_thread;

static void wifi_init_sta_entry(void *arg)
{
    bool conn_route = (bool)(arg);
    sta_ps_mode_t ps_mode = PM_WIFI_DEFAULT_PS_MODE;

    wifi_manager_init();

    //1. generate mac
    uint8_t *mac_addr = get_mac_addr();

    //2. net device(lwip)
    netdev_set_mac_addr(NETIF_IDX_STA, mac_addr);
    netdev_set_active(NETIF_IDX_STA);
    netdev_get_ip_cb_set(netdev_get_ip_callback);

    //3. wifi start
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_SCAN_COMPLETE, &wifi_scan_complete_cb);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_CONNECTED, &wifi_connected_callback);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_DISCONNECTED, &wifi_disconnected_callback);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_CONNECT_FAILED, &wifi_connect_failed_cb);
#if (WIFI_USER_USE_WPA3 == 1)
    extern void ln_wpa_sae_enable(void);
    ln_wpa_sae_enable();
#endif
    if(WIFI_ERR_NONE != wifi_sta_start(mac_addr, ps_mode)){
        LOG(LOG_LVL_ERROR, "[%s]wifi sta start filed!!!\r\n", __func__);
    }
    wifi_scan_cfg_t scan_cfg = {
        .channel   = 0,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = 20,
    };
    wifi_sta_scan(&scan_cfg);

    if (conn_route) wifi_sta_connect_route();

    OS_ThreadDelete(&g_wifi_init_sta_thread);
}

void network_manager_init(void)
{
    bool conn_route = is_net_config_ok(&g_connect);
    OS_ThreadCreate(&g_wifi_init_sta_thread
            , "wifi_sta"
            , wifi_init_sta_entry
            , (void*)conn_route
            , OS_PRIORITY_BELOW_NORMAL
            , _TASK_STACK_SIZE
    );

    if (!conn_route)
    {
        netcfg_mode = 1;
        if (_on_netconfig_start_cb) _on_netconfig_start_cb();
        ble_app_task_creat();   //BLE task
        netconfig_task_creat(); //net config task
    }
    else
    {
        if (_on_netconfig_ready_cb) _on_netconfig_ready_cb();
    }
}

void network_manager_clear_config(void)
{
    sysparam_sta_conn_cfg_factory_reset();
    LOG(LOG_LVL_INFO, "[%s] sysparam_sta_conn_cfg_factory_reset\r\n", __func__);
}

void network_manager_on_netconfig_start(void(* cb)(void)) { _on_netconfig_start_cb = cb; }
void network_manager_on_netconfig_got_net_info(void (*cb)(void)) { _on_netconfig_got_net_info_cb = cb; }
void network_manager_on_netconfig_ready(void (*cb)(void)) { _on_netconfig_ready_cb = cb; }
void network_manager_on_netconfig_succeed(void (*cb)(void)) { _on_netconfig_succeed_cb = cb; }
void network_manager_on_netconfig_failed(void (*cb)(void)) { _on_netconfig_failed_cb = cb; }
void network_manager_on_net_connected(void (*cb)(void)) { _on_net_connected_cb = cb; }
void network_manager_on_net_disconnected(void (*cb)(void)) { _on_net_disconnected_cb = cb; }
void network_manager_on_net_connect_failed(void (*cb)(void)) { _on_net_connect_failed_cb = cb; }

void netconfig_send_successful(void)
{
    if (netcfg_mode) {
        _msg_queue_send(NETCFG_ID_SUCCESSFUL, 0, NULL);
    }
}

bool network_manager_route_connected(void)
{
    if (g_route_state == NETCFG_WIFI_CONNECTED) {
        LOG(LOG_LVL_INFO, "Router connection status: Connected\r\n");
        return true;
    } else {
        LOG(LOG_LVL_INFO, "Router connection status: Not connected\r\n");
        return false;
    }
}
