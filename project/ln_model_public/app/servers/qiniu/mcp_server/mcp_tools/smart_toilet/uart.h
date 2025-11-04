#ifndef __UART_H__
#define __UART_H__

#ifdef __cplusplus
extern "C" {
#endif

int uart_init(void);
int send_uart_data(const unsigned char *data, int data_size);

#ifdef __cplusplus
}
#endif

#endif // __UART_H__
