#include "hal/hal_common.h"
#include "hal_dma.h"
#include "hal_uart.h"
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

    ln_uart_io_t pin_tx;
    ln_uart_io_t pin_rx;

    uint32_t addr_rx;
    uint8_t buffer[256];
    uint16_t last_wr;
}
ln_uart_t;

enum ln_uart_id
{
#ifdef CONFIG_USING_LN_UART0
    UART0,
#endif
#ifdef CONFIG_USING_LN_UART1
    UART1,
#endif
#ifdef CONFIG_USING_LN_UART2
    UART2,
#endif
};

static ln_uart_t ln_uart_insts[] =
{
#ifdef CONFIG_USING_LN_UART0
    {UART0_BASE, UART0_IRQn, {GPIOB_BASE, GPIO_PIN_9, UART0_TX, }, {GPIOB_BASE, GPIO_PIN_8, UART0_RX, }, UART0_RX_DATA_REG},
#endif
#ifdef CONFIG_USING_LN_UART1
    {UART1_BASE, UART1_IRQn, {GPIOA_BASE, GPIO_PIN_2, UART1_TX, }, {GPIOA_BASE, GPIO_PIN_3, UART1_RX, }, UART1_RX_DATA_REG},
#endif
#ifdef CONFIG_USING_LN_UART2
    {UART2_BASE, UART2_IRQn, {0,          0,          UART2_TX, }, {0,          0,          UART2_RX, }, UART2_RX_DATA_REG},
#endif
};

static void (*_on_incoming_data)(uint8_t *data, uint16_t size);

static void uart_aysc_init_instance(ln_uart_t *ln_uart)
{
    uart_init_t_def huart = {0};

    LN_ASSERT(ln_uart);

    hal_gpio_pin_afio_select(ln_uart->pin_tx.port, ln_uart->pin_tx.pin, ln_uart->pin_tx.af);
    hal_gpio_pin_afio_en(ln_uart->pin_tx.port, ln_uart->pin_tx.pin, HAL_ENABLE);

    hal_gpio_pin_afio_select(ln_uart->pin_rx.port, ln_uart->pin_rx.pin, ln_uart->pin_rx.af);
    hal_gpio_pin_afio_en(ln_uart->pin_rx.port, ln_uart->pin_rx.pin, HAL_ENABLE);

    huart.baudrate  = 1000000;
    huart.parity    = UART_PARITY_NONE;
    huart.stop_bits = UART_STOP_BITS_1;
    huart.word_len  = UART_WORD_LEN_8;
    huart.over_sampl= UART_OVER_SAMPL_8;

    hal_uart_init(ln_uart->base, &huart);
    hal_uart_rx_mode_en(ln_uart->base, HAL_ENABLE);
    hal_uart_tx_mode_en(ln_uart->base, HAL_ENABLE);
    hal_uart_en(ln_uart->base, HAL_ENABLE);

    NVIC_SetPriority(ln_uart->irq, 4);
    NVIC_EnableIRQ(ln_uart->irq);
    hal_uart_it_en(ln_uart->base, USART_IT_IDLE);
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
    dma_init.dma_circ_mode_en = DMA_CIRC_MODE_DIS;
    hal_dma_init(DMA_CH_5, &dma_init);

    hal_uart_dma_en(ln_uart->base, USART_DMA_REQ_RX, HAL_ENABLE);
    hal_dma_it_cfg(DMA_CH_5, DMA_IT_FLAG_TRAN_HALF, HAL_ENABLE);
    hal_dma_it_cfg(DMA_CH_5, DMA_IT_FLAG_TRAN_COMP, HAL_ENABLE);

    NVIC_SetPriority(DMA_IRQn, 3);
    NVIC_EnableIRQ(DMA_IRQn);

    hal_dma_en(DMA_CH_5, HAL_ENABLE);
}

static inline void uart_aysnc_rx_indicate(ln_uart_t *ln_uart, int type)
{
    uint32_t dma_cnt = hal_dma_get_data_num(DMA_CH_5);
    uint8_t *data = ln_uart->buffer + ln_uart->last_wr;
    uint16_t size;

    switch (type)
    {
        case UART_RX_DMA_HALF:
        {
            uint16_t stop_at = (sizeof(ln_uart->buffer) >> 1);
            size = stop_at - ln_uart->last_wr;
            ln_uart->last_wr = stop_at;
            break;
        }

        case UART_RX_DMA_COMP:
        {
            uint16_t stop_at = sizeof(ln_uart->buffer);
            size = stop_at - ln_uart->last_wr;
            ln_uart->last_wr = 0;
            break;
        }

        case UART_RX_IDLE:
        {
            uint16_t stop_at = (sizeof(ln_uart->buffer) - dma_cnt);
            size = stop_at - ln_uart->last_wr;
            ln_uart->last_wr = stop_at;
            break;
        }

        default:
            break;
    }

    if (_on_incoming_data && size)
    {
        _on_incoming_data(data, size);
    }
}

static inline void uart_irq_handler(ln_uart_t *ln_uart)
{
    LN_ASSERT(ln_uart);

    if(hal_uart_it_en_status_get(ln_uart->base, USART_IT_IDLE) && hal_uart_flag_get(ln_uart->base, USART_FLAG_IDLE))
    {
        hal_uart_it_flag_clear(ln_uart->base, USART_IT_FLAG_CLEAR_IDLE);
        uart_aysnc_rx_indicate(ln_uart, UART_RX_IDLE);
    }
}

static inline void dma_uart_rx_restart(uint32_t buffer, uint32_t size)
{
    dma_en_setf(DMA_CH_5, HAL_DISABLE);
    dma_ndt_setf(DMA_CH_5, size);
    dma_ma_setf(DMA_CH_5, buffer);
    dma_en_setf(DMA_CH_5, HAL_ENABLE);
}

static inline void dma_irq_handler(ln_uart_t *ln_uart)
{
    LN_ASSERT(ln_uart);

    if(hal_dma_get_it_flag(DMA_CH_5, DMA_IT_FLAG_TRAN_COMP) == HAL_SET)
    {
        hal_dma_clr_it_flag(DMA_CH_5, DMA_IT_FLAG_TRAN_COMP);
        dma_uart_rx_restart((uint32_t)ln_uart->buffer, sizeof(ln_uart->buffer));
        uart_aysnc_rx_indicate(ln_uart, UART_RX_DMA_COMP);
    }

    if(hal_dma_get_it_flag(DMA_CH_5, DMA_IT_FLAG_TRAN_HALF) == HAL_SET)
    {
        hal_dma_clr_it_flag(DMA_CH_5, DMA_IT_FLAG_TRAN_HALF);
        uart_aysnc_rx_indicate(ln_uart, UART_RX_DMA_HALF);
    }
}

void uart_aysnc_init(void)
{
    for (unsigned int i = 0; i < sizeof(ln_uart_insts) / sizeof(ln_uart_insts[0]); ++i)
    {
        uart_aysc_init_instance(&ln_uart_insts[i]);
        uart_async_init_dma(&ln_uart_insts[i]);
    }

    LOG(LOG_LVL_INFO, "uart init done\r\n");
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

    return size;
}

#ifdef CONFIG_USING_LN_UART0
void UART0_IRQHandler(void)
{
    uart_irq_handler(&(ln_uart_insts[UART0]));
}
#endif

#ifdef CONFIG_USING_LN_UART1
void UART1_IRQHandler(void)
{
    uart_irq_handler(&(ln_uart_insts[UART1]));
}
#endif

#ifdef CONFIG_USING_LN_UART2
void UART2_IRQHandler(void)
{
    uart_irq_handler(&(ln_uart_insts[UART2]));
}
#endif

void DMA_IRQHandler(void)
{
#if defined(CONFIG_USING_LN_UART0)
    dma_irq_handler(&(ln_uart_insts[UART0]));
#elif defined(CONFIG_USING_LN_UART1)
    dma_irq_handler(&(ln_uart_insts[UART1]));
#elif defined(CONFIG_USING_LN_UART2)
    dma_irq_handler(&(ln_uart_insts[UART2]));
#endif
}
