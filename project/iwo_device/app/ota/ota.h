#ifndef __OTA_H
#define __OTA_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include "ln_types.h"

#define CONFIG_FORNAX_DOWNLOAD_OFFSET (0x0)
#define CONFIG_FORNAX_DOWNLOAD_BLKSIZE (1024)

int ota_upgrade_init(void);
int ota_upgrade_start(const char *url);

void ota_upgrade_on_ready(void (*cb)(void));
void ota_upgrade_on_check_done(void (*cb)(void));

#ifdef __cplusplus
}
#endif

#endif /* __OTA_H */
