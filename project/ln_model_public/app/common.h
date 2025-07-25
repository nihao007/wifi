#ifndef __COMMON_H
#define __COMMON_H

#ifdef __cplusplus
extern "C" {
#endif

#include <osal.h>
#include <stdint.h>
#include <stdbool.h>
#include <ln_compiler.h>
#include "version.h"
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"

#define RETURN_LOG(level,ret,...) do { LOG(level, __VA_ARGS__); return ret; } while (0)

/**
 * @addtogroup config
 * @{
 */
#define CONFIG_LICENSE_ENABLE               (0)
#define CONFIG_LICENSE_ERASE                (0)
#define CONFIG_OTA_ENABLE                   (0)
/** @} */

/**
 * @addtogroup smartbot
 * @{
 */
#ifdef CONFIG_SERVER_IMPL_XUNFEI
    #define CONFIG_SMARTBOT_FLOWCTRL_USING_IO
#else
    #define CONFIG_SMARTBOT_FLOWCTRL_USING_ACK
#endif

#ifdef CONFIG_SMARTBOT_FLOWCTRL_USING_IO
    #define CONFIG_SMARTBOT_FC_IO_PORT                      (GPIOA_BASE)
    #define CONFIG_SMARTBOT_FC_IO_PIN                       (GPIO_PIN_5)
    #define CONFIG_SMARTBOT_FC_IO_ACTIVE_HIGH               (1)
#endif
/** @} */

typedef enum audio_format
{
    AUDIO_FORMAT_PCM     = 0,
    AUDIO_FORMAT_SPEEX   = 1,
    AUDIO_FORMAT_OPUS    = 2,
    AUDIO_FORMAT_MP3     = 3,
    AUDIO_FORMAT_NSUP    = 255, /* audio format not supported */
}
audio_format_t;

#ifdef __cplusplus
}
#endif

#endif /* __COMMON_H */