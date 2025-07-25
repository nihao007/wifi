#ifndef __SERVER_INTERFACE_H
#define __SERVER_INTERFACE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define SERVER_XIAOZHI

int server_init(void);

int server_connect(void);
int server_send_start_listening(void);
int server_send_audio(const uint8_t *data, uint16_t len);
int server_send_stop_listening(void);
int server_send_abort_speaking(const char *reason);

void server_on_connected(void (*cb)(bool connected));
void server_on_active(void (*cb)(bool active));
void server_on_transmit_done(void (*cb)(bool succ));
void server_on_network_error(void (*cb)(const char *message));
void server_on_incoming_audio(void (*cb)(const uint8_t *data, uint16_t size, uint8_t format));

#if defined(CONFIG_SERVER_IMPL_XIAOZHI)
int cli_license_check(void);
#else
static inline int cli_license_check(void) { return 0; }
#endif

#ifdef __cplusplus
}
#endif

#endif /* __SERVER_INTERFACE_H */
