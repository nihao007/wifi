#ifndef __NETWORK_MONITOR_H
#define __NETWORK_MONITOR_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum network_event
{
    NET_EVENT_SEND_NG,
    NET_EVENT_DISCONNECT,
    NET_EVENT_CONNECT,
    NET_EVENT_SEND_OK,
}
network_event_t;

void network_monitor_invoke(network_event_t event);
void network_monitor_on_anomaly(void (*cb)(void));
void network_monitor_on_connected(void (*cb)(void));
void network_monitor_on_unstable(void (*cb)(void));

#ifdef __cplusplus
}
#endif

#endif /* __NETWORK_MONITOR_H */
