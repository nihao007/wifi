#ifndef _SYS_AT_CMD_BLUFI_H_
#define _SYS_AT_CMD_BLUFI_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void blufi_net_config_start(void);
void blufi_net_config_stop(void);
void blufi_net_config_send_device_id(void);
void blufi_net_config_send_device_info(void);
void blufi_net_config_send_wifi_list(const ln_list_t *list, uint8_t node_count);

void blufi_net_config_on_connect(void (*cb)(void));
void blufi_net_config_on_disconnect(void (*cb)(void));
void blufi_net_config_on_get_ssid(void (*cb)(const char *ssid, int len));
void blufi_net_config_on_get_passwd(void (*cb)(const char *passwd, int len));
void blufi_net_config_on_request_wifi_list(void (*cb)(void));

#endif
