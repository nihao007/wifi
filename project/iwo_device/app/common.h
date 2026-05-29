#ifndef __COMMON_H
#define __COMMON_H

#ifdef __cplusplus
extern "C" {
#endif

#include <ln_compiler.h>
#include <osal.h>
#include <stdbool.h>
#include <stdint.h>
#include "utils/debug/ln_assert.h"
#include "utils/debug/log.h"
#include "version.h"

/**
 * @addtogroup config
 * @{
 */

/** @} */

/**
 * @addtogroup server
 * @{
 */

/** @} */

/**
 * @addtogroup audio
 * @{
 */
#define CONFIG_AUDIO_STEAM_BUFFER_SIZE (10 * 1024)
#define CONFIG_AUDIO_SAMPLE_RATE (16000)
#define CONFIG_AUDIO_FRAME_DURATION (40)
/** @} */

/**
 * @addtogroup smartbot
 * @{
 */
#define CONFIG_SMARTBOT_FLOWCTRL_USING_IO (1)

/** @} */

/**
 * @addtogroup debug
 * @{
 */
#define CONFIG_DEBUG_MALLOC_TRACE_ENABLE (0)
#define CONFIG_DEBUG_MALLOC_TRACE_THRESHOLD (1024)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* __COMMON_H */