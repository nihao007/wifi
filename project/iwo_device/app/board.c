
#include "osal/osal.h"
#include "utils/reboot_trace/reboot_trace.h"

#include "hal/hal_adc.h"
#include "hal/hal_dma.h"
#include "hal/hal_flash.h"
#include "hal/hal_gpio.h"
#include "hal/hal_spi.h"

#include "flash_partition_table.h"
#include "ota_image.h"
#include "ota_port.h"

#include "board.h"
#include "common.h"

#define LOG_TAG "[BOARD]"
#define LOG_LEVEL LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

#define POWER_CTRL_PORT (GPIOB_BASE)
#define POWER_CTRL_PIN (GPIO_PIN_8)

#define POWER_CHRG_PORT (GPIOA_BASE) // 充电检测引脚
#define POWER_CHRG_PIN (GPIO_PIN_10)

#define GX8006_BOOT_PORT (GPIOA_BASE)
#define GX8006_BOOT_PIN (GPIO_PIN_9)

#define GX8006_RESET_PORT (GPIOA_BASE)
#define GX8006_RESET_PIN (GPIO_PIN_7)

#define KEY_PWR_PORT (GPIOB_BASE)
#define KEY_PWR_PIN (GPIO_PIN_7)

#define KEY_CHAT_PORT (GPIOA_BASE)
#define KEY_CHAT_PIN (GPIO_PIN_4)

#define KEY_VOL_UP_PORT (GPIOA_BASE)
#define KEY_VOL_UP_PIN (GPIO_PIN_9)

#define KEY_VOL_DOWN_PORT (GPIOA_BASE)
#define KEY_VOL_DOWN_PIN (GPIO_PIN_8)

#define SMARTBOT_FC_IO_PORT (GPIOA_BASE)
#define SMARTBOT_FC_IO_PIN (GPIO_PIN_7)
#define SMARTBOT_FC_IO_ACTIVE_HIGH (1)

#define SPI_DMA_TX_CH DMA_CH_4
#define SPI_DMA_RX_CH DMA_CH_3

#define LCD_SPI_BASE SPI0_BASE
#define LCD_DMA_PADDR (SPI0_DATA_REG)
#define LCD_DC_PORT (GPIOA_BASE)
#define LCD_DC_PIN (GPIO_PIN_11)
#define LCD_RST_PORT (GPIOB_BASE)
#define LCD_RST_PIN (GPIO_PIN_4)
#define LCD_MOSI_PORT (GPIOA_BASE)
#define LCD_MOSI_PIN (GPIO_PIN_12)
#define LCD_SCLK_PORT (GPIOB_BASE)
#define LCD_SCLK_PIN (GPIO_PIN_3)

#define EXFLASH_SPI_BASE SPI1_BASE
#define EXFLASH_DMA_PADDR (SPI1_DATA_REG)
#define EXFLASH_MISO_PORT (GPIOA_BASE)
#define EXFLASH_MISO_PIN (GPIO_PIN_5)
#define EXFLASH_MOSI_PORT (GPIOA_BASE)
#define EXFLASH_MOSI_PIN (GPIO_PIN_1)
#define EXFLASH_SCLK_PORT (GPIOA_BASE)
#define EXFLASH_SCLK_PIN (GPIO_PIN_0)
#define EXFLASH_CS_PORT (GPIOA_BASE)
#define EXFLASH_CS_PIN (GPIO_PIN_6)
#define EXFLASH_PAGE_SIZE 256u
#define EXFLASH_SECTOR_SIZE 4096u

static OS_Mutex_t s_exflashMutex;

static void _gpioInit(void) {
    gpio_init_t_def gpio_init;

    gpio_init.dir = GPIO_OUTPUT;
    gpio_init.pin = POWER_CTRL_PIN;
    gpio_init.pull = GPIO_PULL_NONE;
    hal_gpio_init(POWER_CTRL_PORT, &gpio_init);

    gpio_init.pin = POWER_CHRG_PIN;
    gpio_init.dir = GPIO_INPUT;
    gpio_init.pull = GPIO_PULL_UP;
    hal_gpio_init(POWER_CHRG_PORT, &gpio_init);

    gpio_init.dir = GPIO_OUTPUT;
    gpio_init.pin = GX8006_RESET_PIN;
    gpio_init.pull = GPIO_PULL_NONE;
    hal_gpio_init(GX8006_RESET_PORT, &gpio_init);

    gpio_init.pin = KEY_PWR_PIN;
    gpio_init.dir = GPIO_INPUT;
    gpio_init.pull = GPIO_PULL_UP;
    hal_gpio_init(KEY_PWR_PORT, &gpio_init);

    gpio_init.pin = KEY_CHAT_PIN;
    gpio_init.dir = GPIO_INPUT;
    gpio_init.pull = GPIO_PULL_UP;
    hal_gpio_init(KEY_CHAT_PORT, &gpio_init);

    gpio_init.pin = KEY_VOL_UP_PIN;
    gpio_init.dir = GPIO_INPUT;
    gpio_init.pull = GPIO_PULL_UP;
    hal_gpio_init(KEY_VOL_UP_PORT, &gpio_init);

    gpio_init.pin = KEY_VOL_DOWN_PIN;
    gpio_init.dir = GPIO_INPUT;
    gpio_init.pull = GPIO_PULL_UP;
    hal_gpio_init(KEY_VOL_DOWN_PORT, &gpio_init);

    gpio_init.pin = SMARTBOT_FC_IO_PIN;
    gpio_init.dir = GPIO_INPUT;
    gpio_init.pull = GPIO_PULL_NONE;
    hal_gpio_init(SMARTBOT_FC_IO_PORT, &gpio_init);

    // LCD
    gpio_init.dir = GPIO_OUTPUT;
    gpio_init.pin = LCD_DC_PIN;
    gpio_init.pull = GPIO_PULL_NONE;
    hal_gpio_init(LCD_DC_PORT, &gpio_init);

    gpio_init.dir = GPIO_OUTPUT;
    gpio_init.pin = LCD_RST_PIN;
    gpio_init.pull = GPIO_PULL_NONE;
    gpio_init.speed = GPIO_HIGH_SPEED;
    hal_gpio_init(LCD_RST_PORT, &gpio_init);
    hal_gpio_pin_reset(LCD_RST_PORT, LCD_RST_PIN);

    hal_gpio_pin_afio_select(LCD_SCLK_PORT, LCD_SCLK_PIN, SPI0_CLK);
    hal_gpio_pin_afio_select(LCD_MOSI_PORT, LCD_MOSI_PIN, SPI0_MOSI);
    hal_gpio_pin_afio_en(LCD_SCLK_PORT, LCD_SCLK_PIN, HAL_ENABLE);
    hal_gpio_pin_afio_en(LCD_MOSI_PORT, LCD_MOSI_PIN, HAL_ENABLE);

    // exflash
    gpio_init.dir = GPIO_OUTPUT;
    gpio_init.speed = GPIO_HIGH_SPEED;
    gpio_init.pin = EXFLASH_CS_PIN;
    hal_gpio_init(EXFLASH_CS_PORT, &gpio_init);
    hal_gpio_pin_set(EXFLASH_CS_PORT, EXFLASH_CS_PIN);

    hal_gpio_pin_afio_select(EXFLASH_SCLK_PORT, EXFLASH_SCLK_PIN, SPI1_CLK);
    hal_gpio_pin_afio_select(EXFLASH_MOSI_PORT, EXFLASH_MOSI_PIN, SPI1_MOSI);
    hal_gpio_pin_afio_select(EXFLASH_MISO_PORT, EXFLASH_MISO_PIN, SPI1_MISO);
    hal_gpio_pin_afio_en(EXFLASH_SCLK_PORT, EXFLASH_SCLK_PIN, HAL_ENABLE);
    hal_gpio_pin_afio_en(EXFLASH_MOSI_PORT, EXFLASH_MOSI_PIN, HAL_ENABLE);
    hal_gpio_pin_afio_en(EXFLASH_MISO_PORT, EXFLASH_MISO_PIN, HAL_ENABLE);
}

static void _adcInit(void) {
    adc_init_t_def adc_init;

    memset(&adc_init, 0, sizeof(adc_init));
    adc_init.adc_ch = ADC_CH0;
    adc_init.adc_conv_mode = ADC_CONV_MODE_CONTINUE;
    adc_init.adc_presc = 0xFF;
    adc_init.adc_ov_smp_ratio = ADC_OVER_SAMPLING_RATIO_X8;
    adc_init.adc_ov_smp_ratio_en = ADC_OVER_SAMPLING_EN_STATUS_BIT0;
    hal_adc_init(ADC_BASE, &adc_init);

    memset(&adc_init, 0, sizeof(adc_init));
    hal_gpio_pin_mode_set(GPIOB_BASE, GPIO_PIN_5, GPIO_MODE_ANALOG);
    adc_init.adc_ch = ADC_CH7;
    adc_init.adc_conv_mode = ADC_CONV_MODE_CONTINUE;
    adc_init.adc_presc = 0xFF;
    adc_init.adc_ov_smp_ratio = ADC_OVER_SAMPLING_RATIO_X8;
    adc_init.adc_ov_smp_ratio_en = ADC_OVER_SAMPLING_EN_STATUS_BIT4;
    adc_init.adc_vref_set = ADC_VREF_0_8_5_V;
    hal_adc_init(ADC_BASE, &adc_init);

    hal_adc_en(ADC_BASE, HAL_ENABLE);
    hal_adc_start_conv(ADC_BASE);
}

static void _spiInit(void) {
    // LCD SPI
    spi_init_type_def spi_init;
    memset(&spi_init, 0, sizeof(spi_init));
    spi_init.spi_baud_rate_prescaler = SPI_BAUDRATEPRESCALER_2;
    spi_init.spi_mode = SPI_MODE_MASTER;
    spi_init.spi_data_size = SPI_DATASIZE_8B;
    spi_init.spi_first_bit = SPI_FIRST_BIT_MSB;
    spi_init.spi_cpol = SPI_CPOL_LOW;
    spi_init.spi_cpha = SPI_CPHA_1EDGE;
    hal_spi_init(LCD_SPI_BASE, &spi_init);
    hal_spi_en(LCD_SPI_BASE, HAL_ENABLE);
    hal_spi_ssoe_en(LCD_SPI_BASE, HAL_DISABLE);
    hal_spi_dma_en(LCD_SPI_BASE, SPI_DMA_TX_EN, HAL_DISABLE);

    // EXFLASH SPI
    memset(&spi_init, 0, sizeof(spi_init));
    spi_init.spi_baud_rate_prescaler = SPI_BAUDRATEPRESCALER_4;
    spi_init.spi_mode = SPI_MODE_MASTER;
    spi_init.spi_data_size = SPI_DATASIZE_8B;
    spi_init.spi_first_bit = SPI_FIRST_BIT_MSB;
    spi_init.spi_cpol = SPI_CPOL_LOW;
    spi_init.spi_cpha = SPI_CPHA_1EDGE;
    spi_init.spi_nss_mode = SPI_NSS_SOFT;
    hal_spi_init(EXFLASH_SPI_BASE, &spi_init);
    hal_spi_en(EXFLASH_SPI_BASE, HAL_ENABLE);
    hal_spi_ssoe_en(EXFLASH_SPI_BASE, HAL_DISABLE);
    hal_spi_dma_en(EXFLASH_SPI_BASE, SPI_DMA_TX_EN, HAL_DISABLE);
    hal_spi_dma_en(EXFLASH_SPI_BASE, SPI_DMA_RX_EN, HAL_DISABLE);

    /* DMA
        spi0和spi1的发送共用DMA_CH_4, 接收公用DMA_CH_3, 同时使用需要分时复用。
     */
    dma_init_t_def dma_init;
    memset(&dma_init, 0, sizeof(dma_init));
    dma_init.dma_mem_addr = (uint32_t)0;
    dma_init.dma_data_num = 0;
    dma_init.dma_dir = DMA_READ_FORM_MEM;
    dma_init.dma_mem_inc_en = DMA_MEM_INC_EN;
    dma_init.dma_p_addr = LCD_DMA_PADDR;
    dma_init.dma_p_size = DMA_P_SIZE_16_BIT;
    dma_init.dma_mem_size = DMA_MEM_SIZE_16_BIT;
    hal_dma_init(SPI_DMA_TX_CH, &dma_init);
    hal_dma_en(SPI_DMA_TX_CH, HAL_DISABLE);

    memset(&dma_init, 0, sizeof(dma_init));
    dma_init.dma_mem_addr = (uint32_t)0;
    dma_init.dma_data_num = 0;
    dma_init.dma_dir = DMA_READ_FORM_P;
    dma_init.dma_mem_inc_en = DMA_MEM_INC_EN;
    dma_init.dma_p_addr = EXFLASH_DMA_PADDR;
    dma_init.dma_p_size = DMA_P_SIZE_8_BIT;
    dma_init.dma_mem_size = DMA_MEM_SIZE_8_BIT;
    hal_dma_init(SPI_DMA_RX_CH, &dma_init);
    hal_dma_en(SPI_DMA_RX_CH, HAL_DISABLE);
}

void boardInit(void) {
    OS_MutexCreate(&s_exflashMutex);
    _gpioInit();
    _adcInit();
    _spiInit();
}

void boardPowerSet(bool en) {
    void (*_ioctrl)(uint32_t, gpio_pin_t) = en ? hal_gpio_pin_reset : hal_gpio_pin_set;
    _ioctrl(POWER_CTRL_PORT, POWER_CTRL_PIN);
}

static void _boot0_set_output_low(void) {
    gpio_init_t_def gpio_init;
    memset(&gpio_init, 0, sizeof(gpio_init));
    gpio_init.pin = GPIO_PIN_8;
    gpio_init.dir = GPIO_OUTPUT;
    gpio_init.pull = GPIO_PULL_NONE;
    hal_gpio_init(GPIOA_BASE, &gpio_init);

    hal_gpio_pin_reset(GPIOA_BASE, GPIO_PIN_8);
}

void boardReboot(void) {
    _boot0_set_output_low();
    OS_MsDelay(200);
    ln_chip_reboot();
}

bool boardKeyIsPressPower(void) { return !hal_gpio_pin_read(KEY_PWR_PORT, KEY_PWR_PIN); }
bool boardKeyIsPressChat(void) { return !hal_gpio_pin_read(KEY_CHAT_PORT, KEY_CHAT_PIN); }
bool boardKeyIsPressVolUp(void) { return !hal_gpio_pin_read(KEY_VOL_UP_PORT, KEY_VOL_UP_PIN); }
bool boardKeyIsPressVolDown(void) { return !hal_gpio_pin_read(KEY_VOL_DOWN_PORT, KEY_VOL_DOWN_PIN); }
bool boardGx8006IsReady(void) { return hal_gpio_pin_read(SMARTBOT_FC_IO_PORT, SMARTBOT_FC_IO_PIN); }

void boardGx8006Reset(bool reset) {
    void (*_ioctrl)(uint32_t, gpio_pin_t) = reset ? hal_gpio_pin_reset : hal_gpio_pin_set;
    _ioctrl(GX8006_RESET_PORT, GX8006_RESET_PIN);
}

void boardGx8006Boot(bool en) {
    void (*_ioctrl)(uint32_t, gpio_pin_t) = en ? hal_gpio_pin_reset : hal_gpio_pin_set;
    _ioctrl(GX8006_BOOT_PORT, GX8006_BOOT_PIN);
}

bool _adc_read(adc_ch_t ch, uint32_t *adc_raw) {
    uint16_t cnt = 0;

    while (cnt < 5) {
        if (hal_adc_get_conv_status(ADC_BASE, ch) == 0) {
            ++cnt;
            OS_MsDelay(1);
            continue;
        }

        *adc_raw = hal_adc_get_data(ADC_BASE, ch);
        hal_adc_clr_conv_status(ADC_BASE, ch);
        return true;
    }

    return false;
}

bool boardTempGet(uint32_t *adc_raw) {
    return _adc_read(ADC_CH0, adc_raw);
}

bool boardIsCharging(void) {
    return hal_gpio_pin_read(POWER_CHRG_PORT, POWER_CHRG_PIN);
}

bool boardBatGet(uint8_t *level) {
    uint32_t adc_raw, adc_avg;
    int tmp_level;

    if (_adc_read(ADC_CH7, &adc_raw) == false) {
        return false;
    }
    adc_avg = adc_raw;

    if (adc_avg > 2310) // 4.2V
    {
        tmp_level = 100;
    } else if (adc_avg >= 2290) {
        tmp_level = 95;
    } else if (adc_avg >= 2220) // 4.1
    {
        tmp_level = 90;
    } else if (adc_avg >= 2170) // 4.0
    {
        tmp_level = 80;
    } else if (adc_avg >= 2130) // 3.9
    {
        tmp_level = 70;
    } else if (adc_avg >= 2075) // 3.8
    {
        tmp_level = 50;
    } else if (adc_avg >= 2020) // 3.7
    {
        tmp_level = 30;
    } else if (adc_avg >= 1970) // 3.6
    {
        tmp_level = 20;
    } else if (adc_avg >= 1920) // 3.55
    {
        tmp_level = 15;
    } else // 3.5
    {
        tmp_level = 5;
    }
    *level = tmp_level;

    return true;
}

static void _lcdSpiWriteByte(uint8_t data) {
    uint8_t rx_data;

    if (hal_spi_wait_txe(LCD_SPI_BASE, 1000000) == HAL_SET) {
        hal_spi_send_data(LCD_SPI_BASE, data);
    }
    if (hal_spi_wait_rxne(LCD_SPI_BASE, 1000000) == HAL_SET) {
        rx_data = hal_spi_recv_data(LCD_SPI_BASE);
        (void)rx_data;
    }
    hal_spi_wait_bus_idle(LCD_SPI_BASE, 1000000);
}

static void _lcdSpiWriteHalfWord(uint16_t data) {
    if (hal_spi_wait_txe(LCD_SPI_BASE, 1000000) == HAL_SET) {
        hal_spi_send_data(LCD_SPI_BASE, data);
    }
}

extern void boardLcdReset(bool reset) {
    void (*_ioctrl)(uint32_t, gpio_pin_t) = reset ? hal_gpio_pin_reset : hal_gpio_pin_set;
    _ioctrl(LCD_RST_PORT, LCD_RST_PIN);
}

void boardSpiLcdWriteCmd(uint8_t cmd, const uint8_t *data, uint8_t len) {
    hal_spi_set_data_size(LCD_SPI_BASE, SPI_DATASIZE_8B);

    hal_gpio_pin_reset(LCD_DC_PORT, LCD_DC_PIN);
    _lcdSpiWriteByte(cmd);
    hal_gpio_pin_set(LCD_DC_PORT, LCD_DC_PIN);

    for (uint8_t i = 0; i < len; i++) {
        _lcdSpiWriteByte(data[i]);
    }
}

void boardSpiLcdWriteData(const uint16_t *data, uint16_t nb, bool same) {
    hal_spi_set_data_size(LCD_SPI_BASE, SPI_DATASIZE_16B);

    if (same) {
        for (uint16_t i = 0; i < nb; ++i) {
            _lcdSpiWriteHalfWord(data[0]);
        }
    } else {
        for (uint16_t i = 0; i < nb; ++i) {
            _lcdSpiWriteHalfWord(data[i]);
        }
    }
    hal_spi_wait_bus_idle(LCD_SPI_BASE, 1000000);
}

static void _spiFlashDmaConfig(const uint8_t *tx, uint8_t *rx, uint16_t size, dma_mem_inc_en_t txInc, dma_mem_inc_en_t rxInc) {
    hal_dma_set_p_addr(SPI_DMA_TX_CH, EXFLASH_DMA_PADDR);
    hal_dma_set_p_size(SPI_DMA_TX_CH, DMA_P_SIZE_8_BIT);
    hal_dma_set_mem_size(SPI_DMA_TX_CH, DMA_MEM_SIZE_8_BIT);
    hal_dma_set_mem_addr(SPI_DMA_TX_CH, (uint32_t)tx);
    hal_dma_set_data_num(SPI_DMA_TX_CH, size);
    hal_dma_set_mem_inc_en(SPI_DMA_TX_CH, txInc);

    hal_dma_set_p_addr(SPI_DMA_RX_CH, EXFLASH_DMA_PADDR);
    hal_dma_set_p_size(SPI_DMA_RX_CH, DMA_P_SIZE_8_BIT);
    hal_dma_set_mem_size(SPI_DMA_RX_CH, DMA_MEM_SIZE_8_BIT);
    hal_dma_set_mem_addr(SPI_DMA_RX_CH, (uint32_t)rx);
    hal_dma_set_data_num(SPI_DMA_RX_CH, size);
    hal_dma_set_mem_inc_en(SPI_DMA_RX_CH, rxInc);
}

static void _spiFlashDmaStart(void) {
    hal_dma_en(SPI_DMA_RX_CH, HAL_ENABLE);
    hal_dma_en(SPI_DMA_TX_CH, HAL_ENABLE);
    hal_spi_dma_en(EXFLASH_SPI_BASE, SPI_DMA_RX_EN, HAL_ENABLE);
    hal_spi_dma_en(EXFLASH_SPI_BASE, SPI_DMA_TX_EN, HAL_ENABLE);
}

static void _spiFlashDmaWait(void) {
    while (hal_dma_get_data_num(SPI_DMA_RX_CH) != 0 || hal_dma_get_data_num(SPI_DMA_TX_CH) != 0) {
    }
    hal_spi_wait_bus_idle(EXFLASH_SPI_BASE, 10000);
}

static void _spiFlashDmaStop(void) {
    hal_spi_dma_en(EXFLASH_SPI_BASE, SPI_DMA_TX_EN, HAL_DISABLE);
    hal_spi_dma_en(EXFLASH_SPI_BASE, SPI_DMA_RX_EN, HAL_DISABLE);
    hal_dma_en(SPI_DMA_TX_CH, HAL_DISABLE);
    hal_dma_en(SPI_DMA_RX_CH, HAL_DISABLE);
    hal_spi_wait_bus_idle(EXFLASH_SPI_BASE, 10000);
}

static void _spiFlashWriteRead(const uint8_t *txData, uint8_t *rxData, uint16_t size) {
    uint16_t tmp;

    hal_spi_set_data_size(EXFLASH_SPI_BASE, SPI_DATASIZE_8B);

    hal_gpio_pin_reset(EXFLASH_CS_PORT, EXFLASH_CS_PIN);
    for (int i = 0; i < size; i++) {
        if (hal_spi_wait_txe(EXFLASH_SPI_BASE, 1000000) == HAL_SET) {
            hal_spi_send_data(EXFLASH_SPI_BASE, txData[i]);
        }

        if (hal_spi_wait_rxne(EXFLASH_SPI_BASE, 1000000) == HAL_SET) {
            tmp = hal_spi_recv_data(EXFLASH_SPI_BASE);
            if (rxData) {
                rxData[i] = tmp;
            }
        }
        hal_spi_wait_bus_idle(EXFLASH_SPI_BASE, 1000000);
    }
    hal_gpio_pin_set(EXFLASH_CS_PORT, EXFLASH_CS_PIN);
}

uint32_t boardSpiFlashGetId(void) {
    uint8_t rx[4];
    const uint8_t cmdReadId[4] = {0x9F, 0xFF, 0xFF, 0xFF};
    _spiFlashWriteRead(cmdReadId, rx, 4);

    return (rx[1] << 16) | (rx[2] << 8) | rx[3];
}

static bool _spiFlashIsBusy(void) {
    uint8_t tx[2] = {0x05, 0xFF};
    uint8_t rx[2];
    _spiFlashWriteRead(tx, rx, 2);

    return rx[1] & 0x01;
}

bool boardSpiFlashWaitBusy(uint32_t timeout_ms) {
    while (timeout_ms--) {
        if (!_spiFlashIsBusy()) {
            return true;
        }
        OS_MsDelay(1);
    }
    return !_spiFlashIsBusy();
}

void boardSpiFlashWriteEnable(void) {
    uint8_t cmd = 0x06;
    uint8_t rx = 0;
    _spiFlashWriteRead(&cmd, &rx, 1);
}

static void boardSpiFlashErase(uint32_t addr) {
    uint8_t tx[4] = {0x20, addr >> 16, addr >> 8, addr};
    uint8_t rx[4];
    _spiFlashWriteRead(tx, rx, 4);
}

bool boardSpiFlashEraseSector(uint32_t addr) {
    boardSpiFlashWriteEnable();
    boardSpiFlashErase(addr & ~(EXFLASH_SECTOR_SIZE - 1u));
    return boardSpiFlashWaitBusy(1000);
}

bool boardSpiFlashEraseRange(uint32_t addr, uint32_t size) {
    uint32_t start = addr & ~(EXFLASH_SECTOR_SIZE - 1u);
    uint32_t end = (addr + size + EXFLASH_SECTOR_SIZE - 1u) & ~(EXFLASH_SECTOR_SIZE - 1u);

    for (uint32_t sector = start; sector < end; sector += EXFLASH_SECTOR_SIZE) {
        if (!boardSpiFlashEraseSector(sector)) {
            return false;
        }
    }
    return true;
}

void boardSpiFlashWrite(uint32_t addr, const uint8_t *wData, uint16_t wSize) {
    uint8_t dummy;
    uint8_t cmd[4] = {0x02, (addr >> 16), (addr >> 8), addr};

    hal_spi_set_data_size(EXFLASH_SPI_BASE, SPI_DATASIZE_8B);
    _spiFlashDmaConfig(cmd, &dummy, 4, DMA_MEM_INC_EN, DMA_MEM_INC_DIS);

    hal_gpio_pin_reset(EXFLASH_CS_PORT, EXFLASH_CS_PIN);

    /* 阶段1：发送命令*/
    _spiFlashDmaStart();
    _spiFlashDmaWait();
    _spiFlashDmaStop();
    /* 阶段2：写数据*/
    if (wSize) {
        dummy = 0xFF;
        _spiFlashDmaConfig(wData, &dummy, wSize, DMA_MEM_INC_EN, DMA_MEM_INC_DIS);
        _spiFlashDmaStart();
        _spiFlashDmaWait();
        _spiFlashDmaStop();
    }

    hal_gpio_pin_set(EXFLASH_CS_PORT, EXFLASH_CS_PIN);
}

bool boardSpiFlashProgram(uint32_t addr, const uint8_t *data, uint32_t size) {
    while (size) {
        uint32_t page_left = EXFLASH_PAGE_SIZE - (addr & (EXFLASH_PAGE_SIZE - 1u));
        uint32_t chunk = (size < page_left) ? size : page_left;

        if (chunk > 0xFFFFu) {
            chunk = 0xFFFFu;
        }
        boardSpiFlashWriteEnable();
        boardSpiFlashWrite(addr, data, (uint16_t)chunk);
        if (!boardSpiFlashWaitBusy(1000)) {
            return false;
        }

        addr += chunk;
        data += chunk;
        size -= chunk;
    }
    return true;
}

void boardSpiFlashRead(uint32_t addr, uint8_t *rData, uint16_t rSize) {
    uint8_t dummy;
    uint8_t cmd[4] = {0x03, (addr >> 16), (addr >> 8), addr};

    OS_MutexLock(&s_exflashMutex, OS_WAIT_FOREVER);

    hal_spi_set_data_size(EXFLASH_SPI_BASE, SPI_DATASIZE_8B);
    _spiFlashDmaConfig(cmd, &dummy, 4, DMA_MEM_INC_EN, DMA_MEM_INC_DIS);

    hal_gpio_pin_reset(EXFLASH_CS_PORT, EXFLASH_CS_PIN);

    /* 阶段1：发送命令*/
    _spiFlashDmaStart();
    _spiFlashDmaWait();
    _spiFlashDmaStop();
    /* 阶段2：读数据*/
    dummy = 0xFF;
    _spiFlashDmaConfig(&dummy, rData, rSize, DMA_MEM_INC_DIS, DMA_MEM_INC_EN);
    _spiFlashDmaStart();
    _spiFlashDmaWait();
    _spiFlashDmaStop();

    hal_gpio_pin_set(EXFLASH_CS_PORT, EXFLASH_CS_PIN);

    OS_MutexUnlock(&s_exflashMutex);
}

static uint32_t djb_hash_hexdata(const char *input, uint32_t len) {
    uint32_t hash = 5381;
    int c = *input;

    for (uint32_t i = 0; i < len; i++) {
        hash = ((hash << 5) + hash) + c; /* hash * 33 + c */
        input++;
        c = *input;
    }
    return hash;
}

static void chip_uuid_generate_mac(uint8_t mac[6]) {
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

const uint8_t *get_mac_addr(void) {
    static uint8_t g_mac_addr[6] = {0x00, 0x50, 0xC2, 0x5E, 0x88, 0x99};
    static uint8_t is_generated = 0;
    if (is_generated == 0) {
        is_generated = 1;
        chip_uuid_generate_mac(g_mac_addr);
    }
    return g_mac_addr;
}

const char *get_mac_addr_str(void) {
    static char mac_addr_str[20] = {0};
    static uint8_t is_generated = 0;
    if (is_generated == 0) {
        is_generated = 1;
        const uint8_t *mac = get_mac_addr();
        snprintf(mac_addr_str, sizeof(mac_addr_str), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
    return mac_addr_str;
}

const char *get_device_id_str(void) {
    static char device_id_str[20] = {0};
    static uint8_t is_generated = 0;
    if (is_generated == 0) {
        is_generated = 1;
        const uint8_t *mac = get_mac_addr();
        snprintf(device_id_str, sizeof(device_id_str), "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
    return device_id_str;
}
