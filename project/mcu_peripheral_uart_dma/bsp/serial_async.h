#ifndef __SERIAL_ASYNC_H
#define __SERIAL_ASYNC_H

#ifdef __cplusplus
extern "C" {
#endif

void uart_aysnc_init(void (*on_recv_callback)(uint8_t *, uint16_t));

#ifdef __cplusplus
}
#endif

#endif /* __SERIAL_ASYNC_H */