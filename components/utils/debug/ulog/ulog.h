#ifndef __ULOG_H
#define __ULOG_H

#ifdef __cplusplus
extern "C" {
#endif

/* Set default level to @LOG_LEVEL_ERROR */
#ifndef LOG_TAG
    #define LOG_TAG             ""
#endif

/* Set default level to @LOG_LEVEL_ERROR */
#ifndef LOG_LEVEL
    #define LOG_LEVEL           LOG_LEVEL_ERROR
#endif

/* Set color disable in default  */
#ifndef LOG_COLOR_ENABLE
    #define LOG_COLOR_ENABLE    (1)
#endif

/* Logging color definition */
#if LOG_COLOR_ENABLE
    #define LOG_COLOR_ERROR     "\033[31m"
    #define LOG_COLOR_WARN      "\033[33m"
    #define LOG_COLOR_INFO      "\033[32m"
    #define LOG_COLOR_DEBUG     "\033[37m"
    #define LOG_COLOR_NONE      "\033[0m"
#else
    #define LOG_COLOR_ERROR
    #define LOG_COLOR_WARN
    #define LOG_COLOR_INFO
    #define LOG_COLOR_DEBUG
    #define LOG_COLOR_NONE
#endif

/* Logging tag definition */
#define LOG_TAG_ERROR   "[E] "
#define LOG_TAG_WARN    "[W] "
#define LOG_TAG_INFO    "[I] "
#define LOG_TAG_DEBUG   "[D] "

/* Logging level definition */
#define LOG_LEVEL_NONE  (0)
#define LOG_LEVEL_ERROR (1)
#define LOG_LEVEL_WARN  (2)
#define LOG_LEVEL_INFO  (3)
#define LOG_LEVEL_DEBUG (4)

/* Porting */
#include <utils/debug/log.h>
#define LOG_RAW log_printf

void log_hex(const char *name, size_t width, const void *buf, size_t size);

#undef LOG_E
#undef LOG_W
#undef LOG_I
#undef LOG_D
#define LOG_E(...) {LOG_RAW(LOG_COLOR_ERROR LOG_TAG_ERROR LOG_TAG); LOG_RAW(__VA_ARGS__); LOG_RAW(LOG_COLOR_NONE"\r\n");}
#define LOG_W(...) {LOG_RAW(LOG_COLOR_WARN  LOG_TAG_WARN  LOG_TAG); LOG_RAW(__VA_ARGS__); LOG_RAW(LOG_COLOR_NONE"\r\n");}
#define LOG_I(...) {LOG_RAW(LOG_COLOR_INFO  LOG_TAG_INFO  LOG_TAG); LOG_RAW(__VA_ARGS__); LOG_RAW(LOG_COLOR_NONE"\r\n");}
#define LOG_D(...) {LOG_RAW(LOG_COLOR_DEBUG LOG_TAG_DEBUG LOG_TAG); LOG_RAW(__VA_ARGS__); LOG_RAW(LOG_COLOR_NONE"\r\n");}
#define LOG_HEX(name, width, buf, size) log_hex(name, width, buf, size)

#if LOG_LEVEL < LOG_LEVEL_DEBUG
    #undef LOG_D
    #undef LOG_HEX
    #define LOG_D(...)
    #define LOG_HEX(...)
#endif

#if LOG_LEVEL < LOG_LEVEL_INFO
    #undef LOG_I
    #define LOG_I(...)
#endif

#if LOG_LEVEL < LOG_LEVEL_WARN
    #undef LOG_W
    #define LOG_W(...)
#endif

#if LOG_LEVEL < LOG_LEVEL_ERROR
    #undef LOG_E
    #define LOG_E(...)
#endif

#ifdef __cplusplus
}
#endif

#endif /* __ULOG_H */