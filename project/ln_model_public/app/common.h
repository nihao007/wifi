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
#define CONFIG_LICENSE_CHECK                (0)     /*!< CONFIG_LICENSE_ENABLE 为 1 时有效，默认关闭，方便测试，量产注意打开 */
#define CONFIG_OTA_ENABLE                   (0)
/** @} */

/**
 * @addtogroup server
 * @{
 */
#if defined(CONFIG_SERVER_IMPL_COS)
    #define COS_BLE_NET_CFG_EN
    #define CONFIG_SBOT_MODE_VAD_CONV_ENABLE    (0)
#elif defined(CONFIG_SERVER_IMPL_QINIU)
    #define CONFIG_MIC_STOP_SET_DEACTIVATE      (0)
    #define CONFIG_SBOT_MODE_VAD_CONV_ENABLE    (1)
#else
    #define CONFIG_MIC_STOP_SET_DEACTIVATE      (1)
    #define CONFIG_SBOT_MODE_VAD_CONV_ENABLE    (1)
#endif
/** @} */

/**
 * @addtogroup audio
 * @{
 */
#define CONFIG_AUDIO_STEAM_BUFFER_SIZE      (10*1024)
/** @} */

/**
 * @addtogroup smartbot
 * @{
 */
#define CONFIG_SMARTBOT_FLOWCTRL_USING_IO   (1)

#if defined(CONFIG_SMARTBOT_FLOWCTRL_USING_IO) && CONFIG_SMARTBOT_FLOWCTRL_USING_IO
    #define CONFIG_SMARTBOT_FC_IO_PORT                      (GPIOA_BASE)
    #define CONFIG_SMARTBOT_FC_IO_PIN                       (GPIO_PIN_5)
    #define CONFIG_SMARTBOT_FC_IO_ACTIVE_HIGH               (1)
#endif
/** @} */

/**
 * @addtogroup debug
 * @{
 */
#define CONFIG_DEBUG_MALLOC_TRACE_ENABLE                    (0)
#define CONFIG_DEBUG_MALLOC_TRACE_THRESHOLD                 (1024)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* __COMMON_H */