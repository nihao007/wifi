#ifndef __COMMON_H
#define __COMMON_H

#ifdef __cplusplus
extern "C" {
#endif

#include <osal.h>
#include <ln_compiler.h>
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"

#define BREAK_LOG(level,...) do { LOG(level, __VA_ARGS__); break; } while (0)
#define RETURN_LOG(level,ret,...) do { LOG(level, __VA_ARGS__); return ret; } while (0)


/**
 * @addtogroup config
 * @{
 */
#define CONFIG_LICENSE_ENABLE               (0)
#define CONFIG_LICENSE_ERASE                (0)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* __COMMON_H */