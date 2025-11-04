#ifndef __NETWORK_MANAGER_H
#define __NETWORK_MANAGER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "netif/ethernetif.h"

void network_manager_init(void);

void network_manager_clear_config(void);

void network_manager_on_netconfig_start(void (*cb)(void));
void network_manager_on_netconfig_got_net_info(void (*cb)(void));
void network_manager_on_netconfig_ready(void (*cb)(void));
void network_manager_on_netconfig_succeed(void (*cb)(void));
void network_manager_on_netconfig_failed(void (*cb)(void));

void network_manager_on_net_connected(void (*cb)(void));
void network_manager_on_net_disconnected(void (*cb)(void));
void network_manager_on_net_connect_failed(void (*cb)(void));

void netconfig_info_parser(char *data, uint16_t data_len);

void netconfig_send_successful(void);

void wifi_connected_callback(void * arg);
void wifi_disconnected_callback(void * arg);
void netdev_get_ip_callback(struct netif *nif);
void device_notify_activation_state(bool is_activated);
bool network_manager_route_connected(void);

#ifdef __cplusplus
}
#endif

#endif /* __NETWORK_MANAGER_H */