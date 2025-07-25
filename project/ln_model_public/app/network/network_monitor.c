#include "common.h"
#include "network_monitor.h"

#define CALLBACK(func) do { if (func) func(); } while (0)

typedef enum network_status
{
    NET_DISCONNECTED,
    NET_CONNECTED,
    NET_UNSTABLE,
}
network_status_t;

typedef struct network_monitor
{
    network_status_t status;
    uint32_t    ng_count        :  8;   /* count */
    uint32_t    ng_threshold    :  8;
    uint32_t    conn_threshold  : 16;   /* ms */
    uint32_t    last_tick_conn;
}
network_monitor_t;

static network_monitor_t _ctx =
{
    .ng_threshold   = 10,
    .conn_threshold = 500,
};
static void (*on_network_anomaly)(void);
static void (*on_network_connected)(void);
static void (*on_network_unstable)(void);

static inline void _network_disconnected_handle_event(network_event_t event)
{
    switch (event)
    {
        case NET_EVENT_CONNECT:
        {
            uint32_t curr = OS_GetTicks();
            if (OS_TimeBefore(curr, (_ctx.last_tick_conn + _ctx.conn_threshold)))
                CALLBACK(on_network_unstable);
            else
                CALLBACK(on_network_connected);
            _ctx.status = NET_CONNECTED;
            _ctx.last_tick_conn = curr;
            break;
        }
        default:
            break;
    }
}

static inline void _network_connected_handle_event(network_event_t event)
{
    switch (event)
    {
        case NET_EVENT_SEND_NG:
            _ctx.status = NET_UNSTABLE;
            _ctx.ng_count = 0;
            break;
        case NET_EVENT_DISCONNECT:
            _ctx.status = NET_DISCONNECTED;
            CALLBACK(on_network_anomaly);
            break;
        default:
            break;
    }
}

static inline void _network_unstable_handle_event(network_event_t event)
{
    switch (event)
    {
        case NET_EVENT_SEND_NG:
            if (++_ctx.ng_count >= _ctx.ng_threshold)
            {
                _ctx.status = NET_DISCONNECTED;
                CALLBACK(on_network_anomaly);
            }
            break;
        case NET_EVENT_DISCONNECT:
            _ctx.status = NET_DISCONNECTED;
            CALLBACK(on_network_anomaly);
            break;
        case NET_EVENT_SEND_OK:
            _ctx.status = NET_CONNECTED;
            _ctx.last_tick_conn = OS_GetTicks();
            break;
        default:
            break;
    }
}

void network_monitor_invoke(network_event_t event)
{
    switch (_ctx.status)
    {
        case NET_DISCONNECTED:
            _network_disconnected_handle_event(event);
            break;
        case NET_CONNECTED:
            _network_connected_handle_event(event);
            break;
        case NET_UNSTABLE:
            _network_unstable_handle_event(event);
            break;
        default:
            break;
    }
}

void network_monitor_on_anomaly(void (*cb)(void)) { on_network_anomaly = cb; }
void network_monitor_on_connected(void (*cb)(void)) { on_network_connected = cb; }
void network_monitor_on_unstable(void (*cb)(void)) { on_network_unstable = cb; }
