#ifndef __MISC_H__
#define __MISC_H__

#include <stdint.h>
#include <stdio.h>
#include <osal/osal.h>

#define DEBUG

#ifdef DEBUG
#define DBG(fmt, ...)   LOG(LOG_LVL_DEBUG, "[ DBG]" fmt, ##__VA_ARGS__)
#else
#define DBG(fmt, ...)
#endif

#define ERR(fmt, ...)   LOG(LOG_LVL_ERROR, "[ ERR]" fmt, ##__VA_ARGS__)
#define WARN(fmt, ...)  LOG(LOG_LVL_WARN, "[WARN]" fmt, ##__VA_ARGS__)
#define INFO(fmt, ...)  LOG(LOG_LVL_INFO, "[INFO]" fmt, ##__VA_ARGS__)

#define RETURN_ERR(ret, fmt, ...) \
    do { \
        ERR(fmt, ##__VA_ARGS__); \
        return ret; \
    } while (0)

#define VERIFY_RETURN(statement, err_code) \
    do { \
        if (!(statement)) { \
            return (err_code); \
        } \
    } while (0)

#define VERIFY_RETURN_ERR(statement, err_code, fmt, ...) \
    do { \
        if (!(statement)) { \
            RETURN_ERR(err_code, fmt, ##__VA_ARGS__); \
        } \
    } while (0)

#ifndef MIN
    #define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

#ifndef UNUSED
    #define UNUSED(var)         \
        do                      \
        {                       \
            (void)(var);        \
        } while (0)
#endif

typedef enum
{
    IOCTL_CMD_CONFIG_NONE,
    IOCTL_CMD_UART_SET_BAUDRATE = 0x100,
    IOCTL_CMD_UART_GET_BAUDRATE = 0x101,
}
ioctl_cmd_t;

#define IOCTL_WAIT_NONE     0
#define IOCTL_WAIT_FOREVER  1000

typedef struct
{
    uint32_t addr;
    uint8_t *buff;
    uint32_t buff_len;
    uint32_t crc;
}
fw_t;

typedef struct
{
    int32_t fw_num;
    fw_t fw[0];
}
fw_info_t;

uint32_t crc32(uint32_t crc, const uint8_t *p, uint32_t len);

#endif
