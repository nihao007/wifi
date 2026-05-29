#ifndef __NETWORK_MANAGER_H
#define __NETWORK_MANAGER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "netif/ethernetif.h"

void network_manager_init(void);
void network_manager_clear_config(void);
void network_manager_save_config(void);
bool network_manager_route_connected(void);

void network_manager_on_net_connected(void (*cb)(void));
void network_manager_on_net_disconnected(void (*cb)(void));
void network_manager_on_net_connect_failed(void (*cb)(void));

bool network_manager_netconfig_is_running(void);
void network_manager_netconfig_start(void);
void network_manager_netconfig_stop(void);

void network_manager_on_netconfig_start(void (*cb)(void));
void network_manager_on_netconfig_stop(void (*cb)(void));

#ifdef __cplusplus
}
#endif

#endif /* __NETWORK_MANAGER_H */