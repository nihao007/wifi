#ifndef __OTA_ACTIVATE_H
#define __OTA_ACTIVATE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "ln_types.h"
#include <stdbool.h>

int ota_activate_init(void);
void ota_activate_on_activated(void (*cb)(void));

int   http_check_version(char *url_str);
int   ota_activate(char *url);

#ifdef __cplusplus
}
#endif

#endif /* __OTA_ACTIVATE_H */
