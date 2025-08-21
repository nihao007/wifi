#include "common.h"
#include "ln882h.h"
#include "hal/hal_adc.h"
#include "hal/hal_gpio.h"
#include "hal/hal_flash.h"
#include "drv_adc_measure.h"
#include "utils/power_mgmt/ln_pm.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "ln_nvds.h"
#include "ln_utils.h"
#include "wifi.h"
#include "ui_button.h"
#include "serial_async.h"
#include "usr_app.h"
#include "usr_ble_app.h"
#include "network_manager.h"
#include "network_monitor.h"
#include "server_interface.h"
#include "ota.h"
#include "smartbot.h"
#include "configuration.h"
#include <audio/audio_pipeline.h>

#define LOG_TAG     "[APP]"
#define LOG_LEVEL   LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

#define PM_DEFAULT_SLEEP_MODE               (ACTIVE)

#define WIFI_TEMP_CALIBRATE                 (1)
#if WIFI_TEMP_CALIBRATE
    static OS_Thread_t g_temp_cal_thread;
    #define TEMP_APP_TASK_STACK_SIZE        (4*256)
#endif

#define CONFIG_NET_STATUS_PORT              (GPIOA_BASE)
#define CONFIG_NET_STATUS_PIN               (GPIO_PIN_11)

struct config CFG =
{
    .sbot =
    {
        .format_spk = AUDIO_FORMAT_OPUS,
    },
};

#if defined(CONFIG_SMARTBOT_FLOWCTRL_USING_IO) && CONFIG_SMARTBOT_FLOWCTRL_USING_IO
static void smartbot_flowctrl_io_init(void)
{
    gpio_init_t_def gpio_init = { .pin = CONFIG_SMARTBOT_FC_IO_PIN, };
    hal_gpio_init(CONFIG_SMARTBOT_FC_IO_PORT, &gpio_init);
}

static bool smartbot_flowctrl_is_ready(void)
{
    return hal_gpio_pin_read(CONFIG_SMARTBOT_FC_IO_PORT, CONFIG_SMARTBOT_FC_IO_PIN) == CONFIG_SMARTBOT_FC_IO_ACTIVE_HIGH;
}
#endif /* CONFIG_SMARTBOT_FLOWCTRL_USING_IO */

static void led_net_status_init(void)
{
    gpio_init_t_def gpio_init = {0};
    gpio_init.dir   = GPIO_OUTPUT;
    gpio_init.pin   = CONFIG_NET_STATUS_PIN;
    hal_gpio_pin_set(CONFIG_NET_STATUS_PORT, CONFIG_NET_STATUS_PIN);
    hal_gpio_init(CONFIG_NET_STATUS_PORT, &gpio_init);
}

static void _uart_on_incoming_data(uint8_t *data, uint16_t size)
{
    smartbot_proto_input(data, size);
}

static int _uart_on_output(uint8_t *data, uint16_t size)
{
    return uart_sync_write(data, size);
}

static void _ui_button_on_awk_event(sbot_event_t event)
{
    LOG(LOG_LVL_INFO, "[APP] ui_button_on_awk_event: %d\r\n", event);
    smartbot_on_ui_event(event);
}

static void _ui_button_on_netcfg_event(sbot_event_t event)
{
    static int press_cnt = 0;
    if (press_cnt++ >= 200)
    {
        LOG(LOG_LVL_INFO, "[APP] ui_button_on_netcfg_event: %d\r\n", event);
        network_manager_clear_config();
        LOG(LOG_LVL_INFO, "[APP] NET Config start, system reboot...\r\n");
        ln_chip_reboot();
        while(1);
    }
}

static void _smartbot_on_wakeup(void)
{
    server_send_abort_speaking(NULL);
}

static void _smartbot_on_mode_switch(void)
{
    server_send_abort_speaking(NULL);
}

static void _smartbot_on_audio_record_start(void)
{
    server_send_start_listening();
}

static void _smartbot_on_audio_record_data(uint8_t *data, uint16_t size)
{
    server_send_audio(data, size);
}

static void _smartbot_on_audio_record_stop(void)
{
    server_send_stop_listening();
}

static void _audio_pipeline_on_audio_clear(void)
{
    smartbot_audio_clear_stream();
}

static void _audio_pipeline_on_audio_sink(audio_chunk_t sink)
{
    sbot_audio_frame_t frame =
    {
        .alloc = sink.alloc,
        .data = sink.data,
        .format = sink.format,
        .size = sink.size,
    };
    smartbot_audio_play_stream(frame);
}

static int _server_on_incoming_audio(audio_container_t container)
{
    audio_chunk_t chunk =
    {
        .data = (const uint8_t *)container.data,
        .size = container.size,
        .frame_size = container.frame_size,
        .frame_off = container.frame_off,
        .is_stream = container.is_stream,
        .is_fin = container.is_fin,
    };

    if (!strcmp(container.codec, "mp3"))
    {
        chunk.format = AUDIO_FORMAT_MP3;
    }
    else if (!strcmp(container.codec, "opus"))
    {
        chunk.format = AUDIO_FORMAT_OPUS;
    }
    else LN_ASSERT(0);

    return audio_pipeline_process(chunk);
}

static int _server_on_incoming_abort(void)
{
    audio_pipeline_clear();
    return 0;
}

static void _server_on_error(const char *message)
{
    if (!strcmp("/error/server/format", message))
    {
        smartbot_audio_play_local(AUDIO_RES_FMT_NOT_SUPPORT);
    }
    else
    {
        LOG(LOG_LVL_ERROR, "[APP] Server error: %s\r\n", message);
    }
}

static void _server_on_connected(bool connected)
{
    LOG(LOG_LVL_ERROR, "[APP] network connected: %d\r\n", connected);
    network_monitor_invoke(connected ? NET_EVENT_CONNECT : NET_EVENT_DISCONNECT);
}

static void _server_on_active(bool active)
{
    void (*_ioctrl)(uint32_t, gpio_pin_t) = active ? hal_gpio_pin_reset : hal_gpio_pin_set;
    _ioctrl(CONFIG_NET_STATUS_PORT, CONFIG_NET_STATUS_PIN);
    if (!active) smartbot_set_idle();
}

static void _server_on_transmit_done(bool succ)
{
    network_monitor_invoke(succ ? NET_EVENT_SEND_OK : NET_EVENT_SEND_NG);
}

static void _server_on_value_changed(int value)
{
    smartbot_audio_set_volume((uint8_t)value);
}

#if defined(CONFIG_OTA_ENABLE) && CONFIG_OTA_ENABLE
static void _ota_upgrade_on_core0_upgrade_start(void)
{
    LOG(LOG_LVL_INFO, "[APP] ota upgrade on core0 start\r\n");
    smartbot_on_output(NULL);
}

static void _ota_upgrade_on_core0_upgraded(void)
{
    LOG(LOG_LVL_INFO, "[APP] ota upgrade on core0 upgraded\r\n");
    uart_async_on_incoming_data(_uart_on_incoming_data);
    smartbot_on_output(_uart_on_output);
    smartbot_restart();
}

static void _ota_upgrade_on_ready(void)
{
    LOG(LOG_LVL_INFO, "[APP] ota upgrade on ready\r\n");
}
#endif

static void _ota_upgrade_on_check_done(void)
{
    LOG(LOG_LVL_INFO, "[APP] ota upgrade on check done\r\n");

    audio_pipeline_on_audio_clear(_audio_pipeline_on_audio_clear);
    audio_pipeline_on_audio_sink(_audio_pipeline_on_audio_sink);
    audio_pipeline_init();

    server_on_incoming_audio(_server_on_incoming_audio);
    server_on_incoming_abort(_server_on_incoming_abort);
    server_on_error(_server_on_error);
    server_on_connected(_server_on_connected);
    server_on_active(_server_on_active);
    server_on_transmit_done(_server_on_transmit_done);
    server_on_volume_changed(_server_on_value_changed);
    server_init();
}

static void _ota_activate_on_activated(void)
{
    LOG(LOG_LVL_INFO, "[APP] ota activate done\r\n");
#if defined(CONFIG_OTA_ENABLE) && CONFIG_OTA_ENABLE
    ota_upgrade_on_core0_upgrade_start(_ota_upgrade_on_core0_upgrade_start);
    ota_upgrade_on_core0_upgraded(_ota_upgrade_on_core0_upgraded);
    ota_upgrade_on_ready(_ota_upgrade_on_ready);
    ota_upgrade_on_check_done(_ota_upgrade_on_check_done);
    ota_upgrade_init();
#else
    _ota_upgrade_on_check_done();
#endif /* CONFIG_OTA_ENABLE */
}

static void _network_monitor_on_anomaly(void)
{
    LOG(LOG_LVL_INFO, "[APP] netmonitor anomaly\r\n");
    smartbot_audio_play_local(AUDIO_RES_NETANOMALY);
}

static void _network_monitor_on_connected(void)
{
    LOG(LOG_LVL_INFO, "[APP] netmonitor connected\r\n");
    smartbot_audio_play_local(AUDIO_RES_CONNECTED);
}

static void _network_monitor_on_unstable(void)
{
    LOG(LOG_LVL_INFO, "[APP] netmonitor unstable\r\n");
    smartbot_audio_play_local(AUDIO_RES_NETUNSTABLE);
}

static void _network_manager_on_netconfig_start(void)
{
    LOG(LOG_LVL_INFO, "[APP] netconfig start\r\n");
    smartbot_audio_play_local(AUDIO_RES_NETCFG);
}

static void _network_manager_on_netconfig_ready(void)
{
    LOG(LOG_LVL_INFO, "[APP] netconfig ready\r\n");
    smartbot_load_mode();
}

static void _network_manager_on_net_connected(void)
{
    LOG(LOG_LVL_INFO, "[APP] netconfig connected\r\n");
    smartbot_load_mode();
#if defined(CONFIG_LICENSE_ENABLE) && CONFIG_LICENSE_ENABLE
    ota_activate_on_activated(_ota_activate_on_activated);
    ota_activate_init();
#else
    _ota_activate_on_activated();
#endif /* CONFIG_LICENSE_ENABLE */
}

static void temp_cal_app_task_entry(void *params)
{
    LN_UNUSED(params);
    int8_t cap_comp = 0;
    uint16_t adc_val = 0;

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
        LOG(LOG_LVL_INFO, "[APP] Free Heap: %d\r\n", OS_GetFreeHeapSize());
        adc_val = drv_adc_read(ADC_CH0);
        wifi_do_temp_cal_period(adc_val);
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

    ota_upgrage_core0_reset();

#if defined(CONFIG_LICENSE_ENABLE) && CONFIG_LICENSE_ENABLE
#if defined(CONFIG_LICENSE_ERASE) && CONFIG_LICENSE_ERASE
    hal_flash_security_area_erase(0);
#endif /* CONFIG_LICENSE_ERASE */
    if (!cli_license_check()) return;
#endif /* CONFIG_LICENSE_ENABLE */

    led_net_status_init();

    uart_async_on_incoming_data(_uart_on_incoming_data);
    uart_aysnc_init();

#if defined(CONFIG_SMARTBOT_FLOWCTRL_USING_IO) && CONFIG_SMARTBOT_FLOWCTRL_USING_IO
    smartbot_flowctrl_io_init();
    smartbot_on_flowctrl_ready(smartbot_flowctrl_is_ready);
#endif /* CONFIG_SMARTBOT_FLOWCTRL_USING_IO */
    smartbot_on_output(_uart_on_output);
    smartbot_on_wakeup(_smartbot_on_wakeup);
    smartbot_on_mode_switch(_smartbot_on_mode_switch);
    smartbot_on_audio_record_start(_smartbot_on_audio_record_start);
    smartbot_on_audio_record_data(_smartbot_on_audio_record_data);
    smartbot_on_audio_record_stop(_smartbot_on_audio_record_stop);
    smartbot_init();

    ui_button_on_awk_event(_ui_button_on_awk_event);
    ui_button_on_netcfg_event(_ui_button_on_netcfg_event);
    ui_button_init();

    network_monitor_on_anomaly(_network_monitor_on_anomaly);
    network_monitor_on_connected(_network_monitor_on_connected);
    network_monitor_on_unstable(_network_monitor_on_unstable);

    network_manager_on_netconfig_start(_network_manager_on_netconfig_start);
    network_manager_on_netconfig_ready(_network_manager_on_netconfig_ready);
    network_manager_on_net_connected(_network_manager_on_net_connected);
    network_manager_init();

    server_preinit();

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
        LOG(LOG_LVL_INFO, "[APP] Voice_WiFi_Solution SDK Ver: v%s [build time:%s][0x%08lx]\r\n",
                VERSION_STRING, LN882H_SDK_BUILD_DATE_TIME, LN882H_SDK_VERSION);
    }
}

#if defined(CONFIG_DEBUG_MALLOC_TRACE_ENABLE) && CONFIG_DEBUG_MALLOC_TRACE_ENABLE
void usr_app_malloc_trace(unsigned int addr, unsigned int size)
{
    if (addr == 0)
    {
        LOG_W("Malloc failed, mem: %08X %d, space: %d", addr, size, OS_GetFreeHeapSize());
    }
    else if (size > CONFIG_DEBUG_MALLOC_TRACE_THRESHOLD)
    {
        LOG_W("Malloc huge mem: %08X %d, space: %d", addr, size, OS_GetFreeHeapSize());
    }
}
void usr_app_free_trace(unsigned int addr, unsigned int size)
{
    if (size > CONFIG_DEBUG_MALLOC_TRACE_THRESHOLD)
    {
        LOG_W("Free huge mem: %08X %d, space: %d", addr, size, OS_GetFreeHeapSize());
    }
}
#else
void usr_app_malloc_trace(unsigned int addr, unsigned int size) { LN_UNUSED(addr); LN_UNUSED(size); }
void usr_app_free_trace(unsigned int addr, unsigned int size) { LN_UNUSED(addr); LN_UNUSED(size); }
#endif
