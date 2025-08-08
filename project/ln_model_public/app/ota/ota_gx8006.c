#include <hal/hal_gpio.h>
#include <reg_gpio.h>
#include <time.h>
#include <osal/osal.h>
#include <utils/runtime/runtime.h>
#include <debug/ln_assert.h>
#include "ringbuffer.h"
#include "ota.h"
#include "misc.h"
#include "uart.h"
#include "protocol.h"

#define CONFIG_BOOT_PORT        (GPIOA_BASE)
#define CONFIG_BOOT_PIN         (GPIO_PIN_9)

#define CONFIG_RESET_PORT       (GPIOA_BASE)
#define CONFIG_RESET_PIN        (GPIO_PIN_7)

static bool uart_ops_open(void) { return uart_open(NULL, NULL); }
static void uart_ops_close(void) { return uart_close(NULL); }
static int uart_ops_read(void *buff, size_t len, size_t timeout_ms) { return uart_read(buff, len, NULL, timeout_ms); }
static int uart_ops_write(const void *buff, size_t len, size_t timeout_ms) { return uart_write(buff, len, NULL, timeout_ms); }
static int uart_ops_ioctl(uint32_t cmd, void *buff) { return uart_ioctl(cmd, buff, NULL); }

static void on_progress(uint32_t curr, uint32_t total)
{
    static time_t start_time = 0;
    static uint32_t last_total = 0;

    if (total != last_total) {
        start_time = time(NULL);
        last_total = total;
    }

    double percent = (double)curr / (total ? total : 1);
    int bar_width = 40;
    int pos = (int)(bar_width * percent);

    time_t now = time(NULL);
    int elapsed = (int)(now - start_time);
    int eta = (curr > 0 && curr < total) ? (int)(elapsed * (total - curr) / curr) : 0;

    LOG(LOG_LVL_INFO, "\r[");
    for (int i = 0; i < bar_width; ++i) {
        if (i < pos) LOG(LOG_LVL_INFO, "=");
        else if (i == pos) LOG(LOG_LVL_INFO, ">");
        else LOG(LOG_LVL_INFO, " ");
    }
    LOG(LOG_LVL_INFO, "] %3d%% %ld/%ld", (int)(percent * 100), curr, total);

    if (curr > 0 && elapsed > 0) {
        double speed = curr / (double)elapsed;
        LOG(LOG_LVL_INFO, " | %.2f/s", speed);
        if (curr < total)
            LOG(LOG_LVL_INFO, " | ETA: %ds", eta);
        else
            LOG(LOG_LVL_INFO, " | Time: %ds", elapsed);
    }

    fflush(stdout);
    if (curr == total) LOG(LOG_LVL_INFO, "\r\n");
}

static void ln_gpio_init_dump(gpio_init_t_def *gpio_init, uint32_t base, gpio_pin_t pin)
{
    LN_ASSERT(gpio_init);

    *gpio_init = (gpio_init_t_def)
    {
        .dir    = (gpio_ddr_getf(base) & pin) ? GPIO_OUTPUT : GPIO_INPUT,
        .mode   = (gpio_dsel_getf(base) & pin) ? GPIO_MODE_DIGITAL : GPIO_MODE_ANALOG,
        .pin    = pin,
        .pull   = (gpio_pu_getf(base) & pin) ? ((gpio_pd_getf(base) & pin) ? GPIO_PULL_UP_AND_PULL_DOWN : GPIO_PULL_UP) :
                                                ((gpio_pd_getf(base) & pin) ? GPIO_PULL_DOWN : GPIO_PULL_NONE),
        .speed  = (gpio_hp_getf(base) & pin) ? GPIO_HIGH_SPEED : GPIO_NORMAL_SPEED,
    };
}

static gpio_init_t_def _bkp_gpio_init;
static uint32_t _bkp_uart_baudrate;
static ringbuffer_t ota_rb;
static uint8_t *ota_rb_pool, *ota_rb_cache;

device_ops_t uart_ops =
{
    .open   = uart_ops_open,
    .close  = uart_ops_close,
    .read   = uart_ops_read,
    .write  = uart_ops_write,
    .ioctl  = uart_ops_ioctl,
};

void ota_gx8006_reset(void)
{
    gpio_init_t_def gpio_init = {.dir = GPIO_OUTPUT, .pin = CONFIG_RESET_PIN};
    hal_gpio_init(CONFIG_RESET_PORT, &gpio_init);
    hal_gpio_pin_reset(CONFIG_RESET_PORT, CONFIG_RESET_PIN);
    ln_block_delayms(100);
    hal_gpio_pin_set(CONFIG_RESET_PORT, CONFIG_RESET_PIN);
    ln_block_delayms(200);
}

/**
 * @brief Boot io init
 * 
 * BOOT     ________|```````
 * RESET    ____|```````````
 */
int ota_gx8006_env_setup(void)
{
    gpio_init_t_def gpio_init = {.dir = GPIO_OUTPUT, .pin = CONFIG_BOOT_PIN};
    ota_rb_pool = OS_Malloc(CONFIG_FORNAX_DOWNLOAD_BLKSIZE * 4);
    if (NULL == ota_rb_pool)
    {
        LOG(LOG_LVL_ERROR, "[OTA] Error malloc ringbuffer\r\n");
        return -1;
    }
    ringbuffer_init(&ota_rb, ota_rb_pool, CONFIG_FORNAX_DOWNLOAD_BLKSIZE * 3);
    ota_rb_cache = ota_rb_pool + CONFIG_FORNAX_DOWNLOAD_BLKSIZE * 3;

    ln_gpio_init_dump(&_bkp_gpio_init, CONFIG_BOOT_PORT, CONFIG_BOOT_PIN);
    uart_ops.ioctl(IOCTL_CMD_UART_GET_BAUDRATE, (void *)&_bkp_uart_baudrate);
    LOG(LOG_LVL_INFO, "[OTA] uart baudrate backup: %ld\r\n", _bkp_uart_baudrate);

    hal_gpio_init(CONFIG_BOOT_PORT, &gpio_init);
    hal_gpio_pin_reset(CONFIG_BOOT_PORT, CONFIG_BOOT_PIN);
    ota_gx8006_reset();
    hal_gpio_pin_set(CONFIG_BOOT_PORT, CONFIG_BOOT_PIN);

    proto_register_ops(uart_ops);
    proto_on_progress(on_progress);

    uart_ops.open();

    return 0;
}

int ota_gx8006_env_teardown(void)
{
    if (ota_rb_pool)
    {
        OS_Free(ota_rb_pool);
        ota_rb_pool = NULL;
    }
    uart_ops.close();
    uart_ops.ioctl(IOCTL_CMD_UART_SET_BAUDRATE, (void *)&_bkp_uart_baudrate);
    hal_gpio_pin_reset(CONFIG_RESET_PORT, CONFIG_RESET_PIN);
    OS_MsDelay(100);
    hal_gpio_pin_set(CONFIG_RESET_PORT, CONFIG_RESET_PIN);
    hal_gpio_init(CONFIG_BOOT_PORT, &_bkp_gpio_init);
    return 0;
}

int ota_gx8006_upgrade_on_begin(uint32_t fw_size)
{
    extern const unsigned char fornax_nre_boot[];
    return proto_download_start(5000, (uint8_t *)fornax_nre_boot, CONFIG_FORNAX_DOWNLOAD_OFFSET, fw_size, CONFIG_FORNAX_DOWNLOAD_BLKSIZE);
}

int ota_gx8006_upgrade_on_downloading(const uint8_t *data, uint32_t size, bool the_last_packet)
{
    size_t ret = 0;
    LN_ASSERT(data);
    if (!the_last_packet)
    {
        ret = ringbuffer_put(&ota_rb, data, size);
        if (ret != size)
        {
            LOG(LOG_LVL_ERROR, "[OTA] Ringbuffer write overflow %d/%d/%ld\r\n", ota_rb.read_index, ota_rb.write_index, ringbuffer_space_len(&ota_rb));
            return -1;
        }
    }
    while ((ringbuffer_data_len(&ota_rb) >= CONFIG_FORNAX_DOWNLOAD_BLKSIZE) || the_last_packet)
    {
        ret = ringbuffer_get(&ota_rb, ota_rb_cache, CONFIG_FORNAX_DOWNLOAD_BLKSIZE);
        proto_download_data(ota_rb_cache, ret);
        if (the_last_packet) break;
    }
    return 0;
}

int ota_gx8006_upgrade_on_end(void)
{
    int ret = 0;
    if (proto_download_finish())
    {
        ret = -1;
        LOG(LOG_LVL_ERROR, "[OTA] download finish failed\r\n");
    }
    else LOG(LOG_LVL_INFO, "[OTA] download finish success\r\n");
    return ret;
}
