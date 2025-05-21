#include "osal/osal.h"
#include "utils/debug/log.h"
#include "wifi.h"
#include "wifi_port.h"
#include "netif/ethernetif.h"
#include "wifi_manager.h"
#include "lwip/tcpip.h"
#include "drv_adc_measure.h"
#include "utils/debug/ln_assert.h"
#include "utils/system_parameter.h"
#include "utils/sysparam_factory_setting.h"
#include "utils/ln_psk_calc.h"
#include "utils/power_mgmt/ln_pm.h"
#include "hal/hal_adc.h"
#include "hal/hal_gpio.h"
#include "ln_nvds.h"
#include "ln_wifi_err.h"
#include "ln_misc.h"
#include "ln882h.h"
#include "hal/hal_flash.h"
#include "usr_app.h"
#include "app_web_server.h"
#include "smartbot.h"
#include "audio_buffer.h"
#include "server.h"

#define PM_DEFAULT_SLEEP_MODE             (ACTIVE)
#define PM_WIFI_DEFAULT_PS_MODE           (WIFI_NO_POWERSAVE)
#define WIFI_TEMP_CALIBRATE               (1)
#define WIFI_AP_CONFIG_ENABLE             (1)

#define WIFI_USER_USE_WPA3                (1) /* 0: Not use; 1: Use */

#define USR_APP_TASK_STACK_SIZE           (4*1024) //Byte

#if (LWIP_DHCP == 0)
    #define LOCAL_STATIC_IP_ADDR "192.168.1.123"
    #define LOCAL_STATIC_GW_ADDR "192.168.1.1"
    #define LOCAL_STATIC_NM_ADDR "255.255.255.0"
#endif

#if WIFI_TEMP_CALIBRATE
static OS_Thread_t g_temp_cal_thread;
#define TEMP_APP_TASK_STACK_SIZE          (4*256) //Byte
#endif

static OS_Thread_t g_usr_app_thread;
static OS_Timer_t g_net_config_timer;
static OS_Timer_t g_net_status_timer;

/* declaration */
static void wifi_init_ap(void);
static void wifi_init_sta(void);
static void usr_app_task_entry(void *params);
static void temp_cal_app_task_entry(void *params);

static uint8_t mac_addr[6]        = {0x00, 0x50, 0xC2, 0x5E, 0x88, 0x99};
static uint8_t psk_value[40]      = {0x0};

#define DEFAULT_SSID_PREFIX   "LN_WiFi-"
char g_sta_ssid[SSID_MAX_LEN]    = {0};
char g_sta_pwd[PASSWORD_MAX_LEN] = {0};
uint8_t g_sta_bssid[BSSID_LEN]   = {0};
char g_softap_ssid[SSID_MAX_LEN]    = DEFAULT_SSID_PREFIX;
char g_softap_pwd[PASSWORD_MAX_LEN] = "12345678";

wifi_sta_connect_t connect = {
#if WIFI_AP_CONFIG_ENABLE
    .ssid    = g_sta_ssid,
    .pwd     = g_sta_pwd,
#else
    .ssid    = "TP-LINK_FF5F",
    .pwd     = "hellohello",
#endif
    .bssid   = g_sta_bssid,
    .psk_value = NULL,
};

wifi_scan_cfg_t scan_cfg = {
        .channel   = 0,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = 20,
};

wifi_softap_cfg_t ap_cfg = {
    .ssid            = g_softap_ssid,
    .pwd             = g_softap_pwd,
    .bssid           = mac_addr,
    .ext_cfg = {
        .channel         = 6,
        .authmode        = WIFI_AUTH_WPA2_PSK,//WIFI_AUTH_OPEN,
        .ssid_hidden     = 0,
        .beacon_interval = 100,
        .psk_value = NULL,
    }
};

static uint32_t djb_hash_hexdata(const char *input, uint32_t len)
{
    uint32_t hash = 5381;
    int c = *input;

    for (uint32_t i = 0; i < len; i++)
    {
        hash = ((hash << 5) + hash) + c; /* hash * 33 + c */
        input++;
        c = *input;
    }
    return hash;
}

static void chip_uuid_generate_mac(uint8_t mac[6])
{
    uint8_t chip_uid[16] = {0};
    uint32_t hash = 0;
    hal_flash_read_unique_id(chip_uid);
    hash = djb_hash_hexdata((const char *)chip_uid, sizeof(chip_uid));
    mac[0] = 0x00;
    mac[1] = 0x50;
    mac[2] = (uint8_t)((hash) & 0xFF);
    mac[3] = (uint8_t)((hash >> 8) & 0xFF);
    mac[4] = (uint8_t)((hash >> 16) & 0xFF);
    mac[5] = (uint8_t)((hash >> 24) & 0xFF);
}

#if WIFI_AP_CONFIG_ENABLE
static void usr_net_config_button_init(void)
{
    gpio_init_t_def gpio_init =
    {
        .pin = GPIO_PIN_10,
    };

    hal_gpio_init(GPIOA_BASE, &gpio_init);

    OS_TimerStart(&g_net_config_timer);
}

static void usr_net_config_button_check(void *parameter)
{
    static int net_config_gpio_sta = 0;

    LN_UNUSED(parameter);

    if (hal_gpio_pin_read(GPIOA_BASE, GPIO_PIN_10) == 0)
    {
        // LOG(LOG_LVL_INFO, "[user] net config pin pressed %d times\r\n", net_config_gpio_sta);
        net_config_gpio_sta++;
        if (net_config_gpio_sta >= 50)
        {
            wifi_sta_connect_t conn_cfg = { .ssid = "_NoSSID", };
            sysparam_sta_conn_cfg_update(&conn_cfg);
            LOG(LOG_LVL_INFO, "[user] net config start, system reboot...\r\n");
            __NVIC_SystemReset();
            while(1);
        }
    }
    else
    {
        if (net_config_gpio_sta >= 2 && net_config_gpio_sta <= 10)
        {
            smartbot_external_wakeup();
        }
        net_config_gpio_sta = 0;
    }
}
#endif


static void usr_net_status_led_init(void)
{
    gpio_init_t_def gpio_init;
    memset(&gpio_init, 0, sizeof(gpio_init));

    gpio_init.dir   = GPIO_OUTPUT;
    gpio_init.pin   = GPIO_PIN_11;
    gpio_init.speed = GPIO_HIGH_SPEED;
    hal_gpio_init(GPIOA_BASE,&gpio_init);

    OS_TimerStart(&g_net_status_timer);
}

static void usr_net_status(void *parameter)
{
    LN_UNUSED(parameter);
    if (!server_if_is_connected())
    {
        hal_gpio_pin_set(GPIOA_BASE, GPIO_PIN_11);
    }
    else
    {
        hal_gpio_pin_reset(GPIOA_BASE, GPIO_PIN_11);
    }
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
        uint8_t * mac = (uint8_t*)pnode->info.bssid;
        ap_info_t *ap_info = &pnode->info;

        LOG(LOG_LVL_INFO, "\tCH=%2d,RSSI= %3d,", ap_info->channel, ap_info->rssi);
        LOG(LOG_LVL_INFO, "BSSID:[%02X:%02X:%02X:%02X:%02X:%02X],SSID:\"%s\"\r\n", \
                           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], ap_info->ssid);
    }

    wifi_manager_ap_list_update_enable(LN_TRUE);
}

static void wifi_connect_failed_cb(void * arg)
{
    wifi_sta_connect_failed_reason_t reason = *(wifi_sta_connect_failed_reason_t*)arg;
    LOG(LOG_LVL_INFO, "############ wifi_connect_failed!, reason = %d, please retry. ############\r\n", reason);
}

static void wifi_init_sta(void)
{
    sta_ps_mode_t ps_mode = PM_WIFI_DEFAULT_PS_MODE;

    //1. generate mac
    //ln_generate_random_mac(mac_addr);
    chip_uuid_generate_mac(mac_addr);
    sysparam_sta_mac_update((const uint8_t *)mac_addr);

    //2. net device(lwip)
    netdev_set_mac_addr(NETIF_IDX_STA, mac_addr);
    netdev_set_active(NETIF_IDX_STA);
    sysparam_sta_mac_update((const uint8_t *)mac_addr);

    // static ip address
    {
        #if (LWIP_DHCP == 0)
            tcpip_ip_info_t  ip_info;
            ip_info.ip.addr      = ipaddr_addr((const char *)LOCAL_STATIC_IP_ADDR);
            ip_info.gw.addr      = ipaddr_addr((const char *)LOCAL_STATIC_GW_ADDR);
            ip_info.netmask.addr = ipaddr_addr((const char *)LOCAL_STATIC_NM_ADDR);
            netdev_set_ip_info(NETIF_IDX_STA, &ip_info);
        #endif
    }

    //3. wifi start
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_SCAN_COMPLETE, &wifi_scan_complete_cb);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_CONNECT_FAILED, &wifi_connect_failed_cb);
#if (WIFI_USER_USE_WPA3 == 1)
    extern void ln_wpa_sae_enable(void);
    ln_wpa_sae_enable();
#endif
    if(WIFI_ERR_NONE != wifi_sta_start(mac_addr, ps_mode)){
        LOG(LOG_LVL_ERROR, "[%s]wifi sta start filed!!!\r\n", __func__);
    }

    connect.psk_value = NULL;
    if (strlen(connect.pwd) != 0) {
        if (0 == ln_psk_calc(connect.ssid, connect.pwd, psk_value, sizeof (psk_value))) {
            connect.psk_value = psk_value;
            hexdump(LOG_LVL_INFO, "psk value ", psk_value, sizeof(psk_value));
        }
    }

    //wifi_sta_connect(&connect, &scan_cfg);
    wifi_sta_connect_v2(&connect, &scan_cfg, 30);
}

static void ap_startup_cb(void * arg)
{
    netdev_set_state(NETIF_IDX_AP, NETDEV_UP);
}

static void wifi_init_ap(void)
{
    tcpip_ip_info_t  ip_info;
    server_config_t  server_config;

    ip_info.ip.addr      = ipaddr_addr((const char *)"192.168.4.1");
    ip_info.gw.addr      = ipaddr_addr((const char *)"192.168.4.1");
    ip_info.netmask.addr = ipaddr_addr((const char *)"255.255.255.0");

    server_config.server.addr   = ip_info.ip.addr;
    server_config.port          = 67;
    server_config.lease         = 2880;
    server_config.renew         = 2880;
    server_config.ip_start.addr = ipaddr_addr((const char *)"192.168.4.100");
    server_config.ip_end.addr   = ipaddr_addr((const char *)"192.168.4.150");
    server_config.client_max    = 3;
    dhcpd_curr_config_set(&server_config);

    //1. generate mac
    //ln_generate_random_mac(mac_addr);
    chip_uuid_generate_mac(mac_addr);
    sysparam_softap_mac_update((const uint8_t *)mac_addr);

    //2. net device(lwip).
    netdev_set_mac_addr(NETIF_IDX_AP, mac_addr);
    netdev_set_ip_info(NETIF_IDX_AP, &ip_info);
    netdev_set_active(NETIF_IDX_AP);
    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_SOFTAP_STARTUP, &ap_startup_cb);

    snprintf(&g_softap_ssid[strlen(DEFAULT_SSID_PREFIX)], 5, "%02X%02X", mac_addr[4],mac_addr[5]);
    ap_cfg.ext_cfg.psk_value = NULL;
    if ((strlen(ap_cfg.pwd) != 0) &&
        (ap_cfg.ext_cfg.authmode != WIFI_AUTH_OPEN) &&
        (ap_cfg.ext_cfg.authmode != WIFI_AUTH_WEP)) {
        memset(psk_value, 0, sizeof(psk_value));
        if (0 == ln_psk_calc(ap_cfg.ssid, ap_cfg.pwd, psk_value, sizeof (psk_value))) {
            ap_cfg.ext_cfg.psk_value = psk_value;
            hexdump(LOG_LVL_INFO, "psk value ", psk_value, sizeof(psk_value));
        }
    }

    //3. wifi softAP start
    LOG(LOG_LVL_INFO, "softAP ssid:%s,pwd:%s\r\n", g_softap_ssid, g_softap_pwd);
    if(WIFI_ERR_NONE !=  wifi_softap_start(&ap_cfg)){
        LOG(LOG_LVL_ERROR, "[%s, %d]wifi_start() fail.\r\n", __func__, __LINE__);
    }
}

static void wifi_connect_status_dump(void)
{
    wifi_sta_connect_failed_reason_t reason = WIFI_STA_CONN_SUCCESSFUL;
    wifi_sta_conn_fail_detail_t detail = {0};
    wifi_get_sta_conn_fail_reason(&reason);
    wifi_get_sta_conn_fail_detail(&detail);

    return;
    LOG(LOG_LVL_INFO, "[user] reason: %d \r\n", reason);
    LOG(LOG_LVL_INFO, "[802.11] reason: %d; status: %d; private: 0x%02x%02x\r\n",
        detail.reason_code,
        detail.status_code,
        detail.private_err_code[1],
        detail.private_err_code[0]);
}

static void usr_app_task_entry(void *params)
{
    int ret;
    bool is_sta_mode = false;
    LN_UNUSED(params);

    wifi_manager_init();

    usr_net_status_led_init();
#if WIFI_AP_CONFIG_ENABLE
    usr_net_config_button_init();
    ret = sysparam_sta_conn_cfg_get(&connect);
    /* 如果本地没有保存配网信息，则开启ap配网 */
    if (ret != SYSPARAM_ERR_NONE || !strcmp(connect.ssid, "_NoSSID")) {
        LOG(LOG_LVL_ERROR, "[user] sysparam_sta_conn_cfg_get failed, start ap net config\r\n");
        wifi_init_ap();
        ln_tcpip_webserver_start(true);
        smartbot_audio_play_local(SBOT_AUDIO_RES_NETCFG);
    }
    /* 如果本地有保存配网信息，则连接 */
    else
#endif
    {
        LOG(LOG_LVL_INFO, "[user] connect_cfg.ssid: %s\r\n", connect.ssid);
        LOG(LOG_LVL_INFO, "[user] sysparam_sta_conn_cfg_get success, start sta mode\r\n");
        wifi_init_sta();
        is_sta_mode = true;
        wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_CONNECTED, &server_network_connected_callback);
    }

    while(1)
    {
        OS_MsDelay(5000);
        if (wifi_current_mode_get() == WIFI_MODE_STATION) {
            wifi_connect_status_dump();
        }

        LOG(LOG_LVL_INFO, "[APP] OS_GetFreeHeapSize: %d\r\n", OS_GetFreeHeapSize());
        audio_buffer_debug();
    }
}

static void temp_cal_app_task_entry(void *params)
{
    LN_UNUSED(params);
    uint8_t cnt = 0;
    int8_t cap_comp = 0;
    uint16_t adc_val = 0;
    int16_t curr_adc = 0;

    if (NVDS_ERR_OK == ln_nvds_get_xtal_comp_val((uint8_t *)&cap_comp)) {
        if ((uint8_t)cap_comp == 0xFF) {
            cap_comp = 0;
        }
    }

    drv_adc_init();

    wifi_temp_cal_init(drv_adc_read(ADC_CH0), cap_comp);

    while (1)
    {
        OS_MsDelay(1000);

        adc_val = drv_adc_read(ADC_CH0);
        wifi_do_temp_cal_period(adc_val);

        curr_adc = (adc_val & 0xFFF);

        cnt++;
        if ((cnt % 60) == 0) {
            LOG(LOG_LVL_INFO, "adc raw: %4d, temp_IC: %4d\r\n",
                    curr_adc, (int16_t)(25 + (curr_adc - 770) / 2.54f));
            LOG(LOG_LVL_INFO, "Total:%d; Free:%ld;\r\n",
                    OS_HeapSizeGet(), OS_GetFreeHeapSize());
        }
    }
}

void creat_usr_app_task(void)
{
    {
        ln_pm_sleep_mode_set(PM_DEFAULT_SLEEP_MODE);

        /**
         * CLK_G_EFUSE: For wifi temp calibration
         * CLK_G_BLE  CLK_G_I2S  CLK_G_WS2811  CLK_G_DBGH  CLK_G_SDIO  CLK_G_EFUSE  CLK_G_AES
        */
        ln_pm_always_clk_disable_select(CLK_G_I2S | CLK_G_WS2811 | CLK_G_SDIO | CLK_G_AES);

        /**
         * ADC0: For wifi temp calibration
         * TIM3: For wifi pvtcmd evm test
         * CLK_G_ADC  CLK_G_GPIOA  CLK_G_GPIOB  CLK_G_SPI0  CLK_G_SPI1  CLK_G_I2C0  CLK_G_UART1  CLK_G_UART2
         * CLK_G_WDT  CLK_G_TIM_REG  CLK_G_TIM1  CLK_G_TIM2  CLK_G_TIM3  CLK_G_TIM4  CLK_G_MAC  CLK_G_DMA
         * CLK_G_RF  CLK_G_ADV_TIMER  CLK_G_TRNG
        */
        ln_pm_lightsleep_clk_disable_select(CLK_G_GPIOA | CLK_G_GPIOB | CLK_G_SPI0 | CLK_G_SPI1 | CLK_G_I2C0 |
                                            CLK_G_UART1 | CLK_G_UART2 | CLK_G_WDT | CLK_G_TIM1 | CLK_G_TIM2 | CLK_G_MAC | CLK_G_DMA | CLK_G_RF | CLK_G_ADV_TIMER| CLK_G_TRNG);
    }

#if WIFI_AP_CONFIG_ENABLE
    if(OS_OK != OS_TimerCreate(&g_net_config_timer, OS_TIMER_PERIODIC, (OS_TimerCallback_t)usr_net_config_button_check, NULL, 100)) {
        LN_ASSERT(1);
    }
#endif

    if(OS_OK != OS_TimerCreate(&g_net_status_timer, OS_TIMER_PERIODIC, (OS_TimerCallback_t)usr_net_status, NULL, 1000)) {
        LN_ASSERT(1);
    }

    audio_buffer_init();
    smartbot_init();

    OS_ThreadCreate(&g_usr_app_thread
        , "UsrAPP"
        , usr_app_task_entry
        , NULL
        , OS_PRIORITY_BELOW_NORMAL
        , USR_APP_TASK_STACK_SIZE
    );

#if  WIFI_TEMP_CALIBRATE
    OS_ThreadCreate(&g_temp_cal_thread
        , "TempAPP"
        , temp_cal_app_task_entry
        , NULL
        , OS_PRIORITY_BELOW_NORMAL
        , TEMP_APP_TASK_STACK_SIZE
    );
#endif

    /* print sdk version */
    {
        LOG(LOG_LVL_INFO, "LN882H SDK Ver: %s [build time:%s][0x%08x]\r\n",
                LN882H_SDK_VERSION_STRING, LN882H_SDK_BUILD_DATE_TIME, LN882H_SDK_VERSION);
    }
}
