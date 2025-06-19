#include "hal/hal_gpio.h"
#include "utils/debug/log.h"
#include "osal/osal.h"
#include "multi_button.h"
#include "ui_button.h"

#define CONFIG_BTN_AWK_PORT        (GPIOA_BASE)
#define CONFIG_BTN_AWK_PIN         (GPIO_PIN_9)

#define CONFIG_BTN_NETCFG_PORT     (GPIOA_BASE)
#define CONFIG_BTN_NETCFG_PIN      (GPIO_PIN_10)

enum Button_IDs
{
    btn_id_awk,
    btn_id_netcfg,
};

static struct Button btn_netcfg;
static struct Button btn_awk;
static OS_Timer_t btn_timer;

#define BTN_AWK_EVT_CALL    if (on_btn_awk_event_cb) on_btn_awk_event_cb
static on_btn_event_t on_btn_awk_event_cb;

#define BTN_NETCFG_EVT_CALL    if (on_btn_netcfg_event_cb) on_btn_netcfg_event_cb
static on_btn_event_t on_btn_netcfg_event_cb;

static uint8_t read_button_GPIO(uint8_t button_id)
{
    switch(button_id)
    {
        case btn_id_netcfg:
            return hal_gpio_pin_read(CONFIG_BTN_NETCFG_PORT, CONFIG_BTN_NETCFG_PIN);
        case btn_id_awk:
            return hal_gpio_pin_read(CONFIG_BTN_AWK_PORT, CONFIG_BTN_AWK_PIN);
        default:
            return 0;
    }
}

static int ui_button_io_init(void)
{
    gpio_init_t_def gpio_init = (gpio_init_t_def){ .pin = CONFIG_BTN_AWK_PIN, };
    hal_gpio_init(CONFIG_BTN_AWK_PORT, &gpio_init);

    gpio_init = (gpio_init_t_def){ .pin = CONFIG_BTN_NETCFG_PIN, };
    hal_gpio_init(CONFIG_BTN_NETCFG_PORT, &gpio_init);

    return 0;
}

static void on_btn_awk_longpressed(void* btn) { (void)(btn); BTN_AWK_EVT_CALL(SBOT_EVENT_BTN_LONGPRESS); }
static void on_btn_awk_released(void* btn) { (void)(btn); BTN_AWK_EVT_CALL(SBOT_EVENT_BTN_RELEASE); }
static void on_btn_awk_single_clicked(void* btn) { (void)(btn); BTN_AWK_EVT_CALL(SBOT_EVENT_BTN_SINGLE_CLICK); }
static void on_btn_awk_double_clicked(void* btn) { (void)(btn); BTN_AWK_EVT_CALL(SBOT_EVENT_BTN_DOUBLE_CLICK); }

static void on_btn_netcfg_longpressed(void* btn) { (void)(btn); BTN_NETCFG_EVT_CALL(SBOT_EVENT_BTN_LONGPRESS); }

int ui_button_init(void)
{
    ui_button_io_init();

    button_init(&btn_netcfg, read_button_GPIO, 0, btn_id_netcfg);
    button_init(&btn_awk, read_button_GPIO, 0, btn_id_awk);

    button_attach(&btn_netcfg, LONG_PRESS_START, on_btn_netcfg_longpressed);

    button_attach(&btn_awk, PRESS_UP,         on_btn_awk_released);
    button_attach(&btn_awk, SINGLE_CLICK,     on_btn_awk_single_clicked);
    button_attach(&btn_awk, DOUBLE_CLICK,     on_btn_awk_double_clicked);
    button_attach(&btn_awk, LONG_PRESS_START, on_btn_awk_longpressed);

    button_start(&btn_netcfg);
    button_start(&btn_awk);

    OS_TimerCreate(&btn_timer, OS_TIMER_PERIODIC, (OS_TimerCallback_t)button_ticks, NULL, TICKS_INTERVAL);
    OS_TimerStart(&btn_timer);

    return 0;
}

int ui_button_on_awk_event(on_btn_event_t on_event)
{
    on_btn_awk_event_cb = on_event;
    return 0;
}

int ui_button_on_netcfg_event(on_btn_event_t on_event)
{
    on_btn_netcfg_event_cb = on_event;
    return 0;
}
