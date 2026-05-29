#include "hal/hal_common.h"
#include "hal_dma.h"
#include "hal_uart.h"
#include "hal_timer.h"
#include "hal_gpio.h"
#include "debug/log.h"
#include "debug/ln_assert.h"
#include "serial_async.h"

#define CONFIG_USING_LN_UART1

typedef struct ln_uart_io
{
    uint32_t        port;
    gpio_pin_t      pin;
    afio_function_t af;
}
ln_uart_io_t;

enum uart_async_rx_type
{
    UART_RX_DMA_HALF,
    UART_RX_DMA_COMP,
    UART_RX_IDLE,
};

typedef struct ln_uart
{
    uint32_t base;
    IRQn_Type irq;
    uint32_t baudrate;

    ln_uart_io_t pin_tx;
    ln_uart_io_t pin_rx;

    uint32_t addr_rx;
    uint8_t buffer[256];
    uint16_t last_wr;
}
ln_uart_t;

static ln_uart_t ln_uart_insts =
{
    UART1_BASE, UART1_IRQn, 1000000, {GPIOA_BASE, GPIO_PIN_2, UART1_TX, }, {GPIOA_BASE, GPIO_PIN_3, UART1_RX, }, UART1_RX_DATA_REG,
};

static void (*_on_incoming_data)(uint8_t *data, uint16_t size);

static void uart_async_hwtimer_init(void)
{
    /* At baudrate of 1M, each byte transmission takes 10us, 
     * so the time required to fill the entire buffer is 'sizeof(buffer)*10us'
     * during the entire filling cycle, sampling is initiated 4 times for polling the data reception
     */
    const uint32_t period_us = (sizeof(ln_uart_insts.buffer) * 10) / 4;
    tim_init_t_def tim_init =
    {
        .tim_load_value = ((hal_clock_get_apb0_clk() / 1000000) / 40) * period_us - 1,
        .tim_mode = TIM_USER_DEF_CNT_MODE,
        .tim_div = 39,
    };

    hal_tim_init(TIMER0_BASE, &tim_init);
    hal_tim_en(TIMER0_BASE, HAL_ENABLE);
    hal_tim_it_cfg(TIMER0_BASE, TIM_IT_FLAG_ACTIVE,HAL_ENABLE);

    NVIC_SetPriority(TIMER0_IRQn,     4);
    NVIC_EnableIRQ(TIMER0_IRQn);
}

static void uart_async_init_instance(ln_uart_t *ln_uart)
{
    uart_init_t_def huart = {0};

    LN_ASSERT(ln_uart);

    hal_gpio_pin_afio_select(ln_uart->pin_tx.port, ln_uart->pin_tx.pin, ln_uart->pin_tx.af);
    hal_gpio_pin_afio_en(ln_uart->pin_tx.port, ln_uart->pin_tx.pin, HAL_ENABLE);

    hal_gpio_pin_afio_select(ln_uart->pin_rx.port, ln_uart->pin_rx.pin, ln_uart->pin_rx.af);
    hal_gpio_pin_afio_en(ln_uart->pin_rx.port, ln_uart->pin_rx.pin, HAL_ENABLE);

    huart.baudrate  = ln_uart->baudrate;
    huart.parity    = UART_PARITY_NONE;
    huart.stop_bits = UART_STOP_BITS_1;
    huart.word_len  = UART_WORD_LEN_8;
    huart.over_sampl= UART_OVER_SAMPL_8;

    hal_uart_init(ln_uart->base, &huart);
    hal_uart_rx_mode_en(ln_uart->base, HAL_ENABLE);
    hal_uart_tx_mode_en(ln_uart->base, HAL_ENABLE);
    hal_uart_en(ln_uart->base, HAL_ENABLE);
}

static void uart_async_init_dma(ln_uart_t *ln_uart)
{
    dma_init_t_def dma_init = {0};

    hal_dma_en(DMA_CH_5, HAL_DISABLE);

    dma_init.dma_data_num = sizeof(ln_uart->buffer);
    dma_init.dma_mem_inc_en = DMA_MEM_INC_EN;
    dma_init.dma_mem_addr = (uint32_t)(ln_uart->buffer);
    dma_init.dma_dir = DMA_READ_FORM_P;
    dma_init.dma_p_addr = ln_uart->addr_rx;
    dma_init.dma_circ_mode_en = DMA_CIRC_MODE_EN;
    hal_dma_init(DMA_CH_5, &dma_init);

    hal_uart_dma_en(ln_uart->base, USART_DMA_REQ_RX, HAL_ENABLE);
    hal_dma_it_cfg(DMA_CH_5, DMA_IT_FLAG_TRAN_COMP, HAL_ENABLE);

    NVIC_SetPriority(DMA_IRQn, 3);
    NVIC_EnableIRQ(DMA_IRQn);

    hal_dma_en(DMA_CH_5, HAL_ENABLE);
}

void uart_aysnc_init(void)
{
    uart_async_init_instance(&ln_uart_insts);
    uart_async_init_dma(&ln_uart_insts);
    uart_async_hwtimer_init();

    LOG(LOG_LVL_INFO, "[UART] uart-async-time init done\r\n");
}

void uart_async_on_incoming_data(void (*on_incoming_data)(uint8_t *, uint16_t))
{
    _on_incoming_data = on_incoming_data;
}

int uart_sync_write(const uint8_t *data, uint16_t size)
{
    LN_ASSERT(data);

    for (int i = 0; i < size; ++i)
    {
        while (hal_uart_flag_get(UART1_BASE, USART_FLAG_TXE) != HAL_SET) {};
        hal_uart_send_data(UART1_BASE, data[i]);
    }
    while (hal_uart_flag_get(UART1_BASE, USART_FLAG_TXE) != HAL_SET) {};

    return size;
}

int uart_set_baudrate(uint32_t baudrate)
{
    ln_uart_insts.baudrate = baudrate;
    hal_uart_baudrate_set(ln_uart_insts.base, baudrate);
    return 0;
}

uint32_t uart_get_baudrate(void)
{
    return ln_uart_insts.baudrate;
}

void TIMER0_IRQHandler(void)
{
    uint32_t dma_cnt = hal_dma_get_data_num(DMA_CH_5);
    uint16_t stop_at = (sizeof(ln_uart_insts.buffer) - dma_cnt);
    uint8_t *data = ln_uart_insts.buffer + ln_uart_insts.last_wr;

    if(hal_tim_get_it_flag(TIMER0_BASE, TIM_IT_FLAG_ACTIVE) == 1)
    {
        hal_tim_clr_it_flag(TIMER0_BASE, TIM_IT_FLAG_ACTIVE);
        if (!_on_incoming_data) return;
        if (stop_at > ln_uart_insts.last_wr)
        {
            _on_incoming_data(data, stop_at - ln_uart_insts.last_wr);
        }
        else if (stop_at < ln_uart_insts.last_wr)
        {
            _on_incoming_data(data, sizeof(ln_uart_insts.buffer) - ln_uart_insts.last_wr);
            _on_incoming_data(ln_uart_insts.buffer, stop_at);
        }
        ln_uart_insts.last_wr = stop_at;
    }
}
