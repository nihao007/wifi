#ifndef __OTA_H
#define __OTA_H

#ifdef __cplusplus
extern "C" {
#endif

#include "ln_types.h"
#include <stdbool.h>

#define CONFIG_FORNAX_DOWNLOAD_OFFSET   (0x0)
#define CONFIG_FORNAX_DOWNLOAD_BLKSIZE  (1024)

void ota_gx8006_reset(void);
int ota_gx8006_env_setup(void);
int ota_gx8006_env_teardown(void);
int ota_gx8006_upgrade_on_begin(uint32_t fw_size);
int ota_gx8006_upgrade_on_downloading(const uint8_t *data, uint32_t size, bool the_last_packet);
int ota_gx8006_upgrade_on_end(void);

int ota_activate_init(void);
void ota_activate_on_activated(void (*cb)(void));
int ota_upgrade_init(void);
static inline void ota_upgrage_core0_reset(void) { ota_gx8006_reset(); }
void ota_upgrade_on_core0_upgrade_start(void (*cb)(void));
void ota_upgrade_on_core0_upgraded(void (*cb)(void));
void ota_upgrade_on_ready(void (*cb)(void));
void ota_upgrade_on_check_done(void (*cb)(void));

#ifdef __cplusplus
}
#endif

#endif /* __OTA_H */
