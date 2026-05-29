#ifndef __SERIAL_ASYNC_H
#define __SERIAL_ASYNC_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void uart_aysnc_init(void);

void uart_async_on_incoming_data(void (*on_incoming_data)(uint8_t *, uint16_t));

int uart_sync_write(const uint8_t *data, uint16_t size);

int uart_set_baudrate(uint32_t baudrate);

uint32_t uart_get_baudrate(void);

#ifdef __cplusplus
}
#endif

#endif /* __SERIAL_ASYNC_H */