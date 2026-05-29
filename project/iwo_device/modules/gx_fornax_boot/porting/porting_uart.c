#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <osal/osal.h>
#include <ln_utils.h>
#include "misc.h"
#include "ringbuffer.h"
#include "serial_async.h"

#define UART_DEFAULT_BAUD 115200

static ringbuffer_t uart_rb;

static void uart_on_incoming_data(uint8_t *data, uint16_t size)
{
    int ret = ringbuffer_put(&uart_rb, data, size);
    if (ret != size) LOG(LOG_LVL_ERROR, "[OTA] Ringbuffer write overflow\r\n");
}

static int uart_read_nonblock(uint8_t *buf, size_t size)
{
    return ringbuffer_get(&uart_rb, buf, size);
}

static int uart_read_block(uint8_t *buf, size_t size, size_t timeout_ms)
{
    int rd_size = 0;
    while (rd_size < size && timeout_ms > 0)
    {
        rd_size += ringbuffer_get(&uart_rb, buf + rd_size, size - rd_size);
        --timeout_ms;
        OS_MsDelay(1);
    }
    return rd_size;
}

bool uart_open(const char* dev, void **priv)
{
    uint8_t *pool = NULL;
    LN_UNUSED(dev);
    LN_UNUSED(priv);
    /* ringbuffer */
    pool = OS_Malloc(128);
    if (NULL == pool) return false;
    ringbuffer_init(&uart_rb, pool, 128);
    /* uart already inited at main entry */
    uart_async_on_incoming_data(uart_on_incoming_data);
    return true;
}

void uart_close(void *priv)
{
    LN_UNUSED(priv);
    if (uart_rb.buffer_ptr) {
        OS_Free(uart_rb.buffer_ptr);
        uart_rb.buffer_ptr = NULL;
    }
    return;
}

int  uart_read(void *buf, size_t size, void *priv, size_t timeout_ms)
{
    LN_UNUSED(priv);
    return (timeout_ms == 0) ? uart_read_nonblock(buf, size) : uart_read_block(buf, size, timeout_ms);
}

int  uart_write(const void *buf, size_t size, void *priv, size_t timeout_ms)
{
    LN_UNUSED(priv);
    LN_UNUSED(timeout_ms);
    return uart_sync_write(buf, size);
}

int  uart_ioctl(uint32_t cmd, void *buff, void *priv)
{
    LN_UNUSED(priv);
    switch (cmd)
    {
        case IOCTL_CMD_UART_SET_BAUDRATE:
            uart_set_baudrate(*(uint32_t *)buff);
            break;
        case IOCTL_CMD_UART_GET_BAUDRATE:
            if (NULL != buff) *(uint32_t *)buff = uart_get_baudrate();
            break;
        default:
            break;
    }
    return 0;
}
