#ifndef _SYS_AT_CMD_BLUFI_PORT_H_
#define _SYS_AT_CMD_BLUFI_PORT_H_

#include "utils/debug/log.h"
#include "netif/ethernetif.h"
#include "wifi.h"
#include <stdbool.h>

#define DBG_ENABLE
#define DBG_COLOR

/* DEBUG level */
#define DBG_ERROR           0
#define DBG_WARNING         1
#define DBG_INFO            2
#define DBG_DEBUG           3

#ifdef DBG_ENABLE

#ifdef DBG_LVL
#ifndef DBG_LEVEL
#define DBG_LEVEL         DBG_LVL
#endif
#else
/* compatible with old version */
#ifndef DBG_LEVEL
#define DBG_LEVEL         DBG_DEBUG
#endif
#endif /* DBG_LVL */

/*
 * The color for terminal (foreground)
 * BLACK    30
 * RED      31
 * GREEN    32
 * YELLOW   33
 * BLUE     34
 * PURPLE   35
 * CYAN     36
 * WHITE    37
 */
#ifdef DBG_COLOR
#define _DBG_COLOR(n)        log_printf("\033["#n"m")
#define _DBG_LOG_HDR(lvl_name, color_n, tag_name)                    \
    log_printf("\033["#color_n"m[" lvl_name "/" tag_name "] ")
#define _DBG_LOG_X_END                                     \
    log_printf("\033[0m\r\n")
#else
#define _DBG_COLOR(n)
#define _DBG_LOG_HDR(lvl_name, color_n, tag_name)           \
    log_printf("[" lvl_name "/" tag_name "] ");
#define _DBG_LOG_X_END                                      \
    log_printf("\r\n")
#endif /* DBG_COLOR */


#define dbg_log_line(lvl, color_n, tag_name, fmt, ...)      \
    do                                                      \
    {                                                       \
        _DBG_LOG_HDR(lvl, color_n, tag_name);               \
        log_printf(fmt, ##__VA_ARGS__);                     \
        _DBG_LOG_X_END;                                     \
    }                                                       \
    while (0)

#define dbg_log_line_no_color(lvl, tag_name, fmt, ...)      \
    log_printf("[" lvl "/" tag_name "] " fmt "\r\n", ##__VA_ARGS__);

#else
#define dbg_log_line(lvl, color_n, tag_name, fmt, ...)
#define dbg_log_line_no_color(lvl, tag_name, fmt, ...)
#endif /* DBG_ENABLE */

#if (DBG_LEVEL >= DBG_DEBUG)
#define LOG_D(tag, fmt, ...)      dbg_log_line("D", 0, tag, fmt, ##__VA_ARGS__)
#else
#define LOG_D(...)
#endif

#if (DBG_LEVEL >= DBG_INFO)
#define LOG_I(tag, fmt, ...)      dbg_log_line_no_color("I", tag, fmt, ##__VA_ARGS__)
#else
#define LOG_I(...)
#endif

// highlight info
#define LOG_H(tag, fmt, ...)      dbg_log_line("I", 32, tag, fmt, ##__VA_ARGS__)

#if (DBG_LEVEL >= DBG_WARNING)
#define LOG_W(tag, fmt, ...)      dbg_log_line("W", 33, tag, fmt, ##__VA_ARGS__)
#else
#define LOG_W(...)
#endif

#if (DBG_LEVEL >= DBG_ERROR)
#define LOG_E(tag, fmt, ...)      dbg_log_line("E", 31, tag, fmt, ##__VA_ARGS__)
#else
#define LOG_E(...)
#endif

//ESP wifi mode
enum{
    ESP_WIFI_TURNOFF = 0,
    ESP_WIFI_STA,
    ESP_WIFI_AP,
    ESP_WIFI_STA_AP
};

#define WIFI_MODE_OFF               (WIFI_MODE_MAX + 1)
#define LN_WIFI_MODE_TURNOFF        (WIFI_MODE_OFF)
#define ESP2LN_WIFI_MODE(x)         ((x) == ESP_WIFI_TURNOFF ? LN_WIFI_MODE_TURNOFF : ((x) - 1))
#define LN2ESP_WIFI_MODE(x)         ((x) == LN_WIFI_MODE_TURNOFF ? ESP_WIFI_TURNOFF : ((x) + 1))


void blufi_on_connect_result(bool success);
void network_manager_got_credential(const char *ssid, const char *password);

#endif
