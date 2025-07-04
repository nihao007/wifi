#ifndef __UART_H__
#define __UART_H__

#include <stdbool.h>
#include <stdint.h>

bool uart_open(const char* dev, void **priv);
void uart_close(void *priv);
int  uart_read(void *buf, size_t size, void *priv, size_t timeout_ms);
int  uart_write(const void *buf, size_t size, void *priv, size_t timeout_ms);
int  uart_ioctl(uint32_t cmd, void *buff, void *priv);

#endif
