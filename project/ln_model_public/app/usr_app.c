#include "osal/osal.h"
#include "utils/debug/log.h"
#include "wifi.h"
#include "wifi_port.h"
#include "netif/ethernetif.h"
#include "wifi_manager.h"
#include "lwip/tcpip.h"
#include "drv_adc_measure.h"
#include "utils/debug/ln_assert.h"
#include "utils/power_mgmt/ln_pm.h"
#include "hal/hal_adc.h"
#include "hal/hal_gpio.h"
#include "ln_nvds.h"
#include "ln_wifi_err.h"
#include "ln_misc.h"
#include "ln882h.h"
#include "hal/hal_flash.h"
#include "usr_app.h"
#include "usr_ble_app.h"
#include "net_config.h"

#include "servers/server_interface.h"
#include "smartbot/smartbot.h"
#include "audio/audio_buffer.h"

#define PM_DEFAULT_SLEEP_MODE             (ACTIVE)
#define PM_WIFI_DEFAULT_PS_MODE           (WIFI_NO_POWERSAVE)
#define WIFI_TEMP_CALIBRATE               (1)

#define CONFIG_NET_STATUS_PORT            (GPIOA_BASE)
#define CONFIG_NET_STATUS_PIN             (GPIO_PIN_11)

#define WIFI_USER_USE_WPA3                (1) /* 0: Not use; 1: Use */

#define USR_APP_TASK_STACK_SIZE           (2*1024) //Byte


#if WIFI_TEMP_CALIBRATE
static OS_Thread_t g_temp_cal_thread;
#define TEMP_APP_TASK_STACK_SIZE          (4*256) //Byte
#endif

static OS_Thread_t g_usr_app_thread;
static OS_Timer_t g_net_status_timer;

/* declaration */
static void wifi_init_sta(void);
static void usr_app_task_entry(void *params);
static void temp_cal_app_task_entry(void *params);

static uint8_t g_mac_addr[6] = {0x00, 0x50, 0xC2, 0x5E, 0x88, 0x99};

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

uint8_t *get_mac_addr(void)
{
    static uint8_t is_generated = 0;
    if (is_generated == 0) {
        is_generated = 1;
        chip_uuid_generate_mac(g_mac_addr);
    }
    return g_mac_addr;
}



static void usr_net_status_led_init(void)
{
    gpio_init_t_def gpio_init;
    memset(&gpio_init, 0, sizeof(gpio_init));

    gpio_init.dir   = GPIO_OUTPUT;
    gpio_init.pin   = CONFIG_NET_STATUS_PIN;
    gpio_init.speed = GPIO_HIGH_SPEED;
    hal_gpio_init(CONFIG_NET_STATUS_PORT, &gpio_init);

    OS_TimerStart(&g_net_status_timer);
}

static void usr_net_status(void *parameter)
{
    LN_UNUSED(parameter);
    if (!server_if_is_audio_channel_opened())
    {
        hal_gpio_pin_set(CONFIG_NET_STATUS_PORT, CONFIG_NET_STATUS_PIN);
    }
    else
    {
        hal_gpio_pin_reset(CONFIG_NET_STATUS_PORT, CONFIG_NET_STATUS_PIN);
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

//        LOG(LOG_LVL_INFO, "\tCH=%2d,RSSI= %3d,", ap_info->channel, ap_info->rssi);
//        LOG(LOG_LVL_INFO, "BSSID:[%02X:%02X:%02X:%02X:%02X:%02X],SSID:\"%s\"\r\n", \
//                           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], ap_info->ssid);
    }

    wifi_manager_ap_list_update_enable(LN_TRUE);
}


static void wifi_init_sta(void)
{
    sta_ps_mode_t ps_mode = PM_WIFI_DEFAULT_PS_MODE;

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
//    wifi_manager_reg_event_callback(WIFI_MGR_EVENT_STA_CONNECT_FAILED, &wifi_connect_failed_cb);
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
}



static void usr_app_task_entry(void *params)
{
    LN_UNUSED(params);
    wifi_manager_init();
    wifi_init_sta();
    netconfig_manager();
    usr_net_status_led_init();

    while(1)
    {
        OS_MsDelay(5000);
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
        if ((cnt % 10) == 0) {
//            LOG(LOG_LVL_INFO, "adc raw: %4d, temp_IC: %4d\r\n", curr_adc, (int16_t)(25 + (curr_adc - 770) / 2.54f));
//            LOG(LOG_LVL_INFO, "Total:%d; Free:%ld;\r\n", OS_HeapSizeGet(), OS_GetFreeHeapSize());
        }
    }
}

void creat_usr_app_task(void)
{
    {
        ln_pm_sleep_mode_set(PM_DEFAULT_SLEEP_MODE);
        ln_pm_always_clk_disable_select(CLK_G_I2S | CLK_G_WS2811 | CLK_G_SDIO | CLK_G_AES);
        ln_pm_lightsleep_clk_disable_select(CLK_G_GPIOA | CLK_G_GPIOB | CLK_G_SPI0 | CLK_G_SPI1 | CLK_G_I2C0 |
                                            CLK_G_UART1 | CLK_G_UART2 | CLK_G_WDT | CLK_G_TIM1 | CLK_G_TIM2 | CLK_G_MAC | CLK_G_DMA | CLK_G_RF | CLK_G_ADV_TIMER| CLK_G_TRNG);
    }

    if(OS_OK != OS_TimerCreate(&g_net_status_timer, OS_TIMER_PERIODIC, (OS_TimerCallback_t)usr_net_status, NULL, 1000)) {
        LN_ASSERT(1);
    }

    server_if_task_create();
    audio_buffer_init();
    smartbot_init();

    OS_ThreadCreate(&g_usr_app_thread
        , "UsrAPP"
        , usr_app_task_entry
        , NULL
        , OS_PRIORITY_LOW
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
    //TODO: watchdog enable

    /* print sdk version */
    {
        LOG(LOG_LVL_INFO, "LN882H SDK Ver: %s [build time:%s][0x%08x]\r\n",
                LN882H_SDK_VERSION_STRING, LN882H_SDK_BUILD_DATE_TIME, LN882H_SDK_VERSION);
    }
}
