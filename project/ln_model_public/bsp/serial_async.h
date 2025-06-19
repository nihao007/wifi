#ifndef __SERIAL_ASYNC_H
#define __SERIAL_ASYNC_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void uart_aysnc_init(void);

void uart_async_on_incoming_data(void (*on_incoming_data)(uint8_t *, uint16_t));

int uart_sync_write(uint8_t *data, uint16_t size);

#ifdef __cplusplus
}
#endif

#endif /* __SERIAL_ASYNC_H */