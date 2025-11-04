#include "sys/time.h"
#include "lwip/apps/sntp.h"
#include "sntp_manager.h"

static void (*_on_time_update)(void) = NULL;

void sntp_manager_set_time(uint32_t sntp_time)
{
    time_t t_sntp;
    t_sntp = sntp_time;
    stime(&t_sntp);
    if (_on_time_update) _on_time_update();
}

void sntp_manager_init(void)
{
    uint32_t server_list[SNTP_MAX_SERVERS] = { 0x0B0C5CB6, };
    ip_addr_t sntp_server;

    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_init();

    for(int i = 0; i < SNTP_MAX_SERVERS; i++)
    {
        sntp_server.addr = server_list[i];
        sntp_setserver(i, &sntp_server);
    }

    LOG(LOG_LVL_INFO, "[WS] sntp_init done\r\n");
}

void sntp_manager_on_time_update(void(* cb)(void))
{
    _on_time_update = cb;
}
