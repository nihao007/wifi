#ifndef __SETTING_H
#define __SETTING_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

int setting_init(void);
int setting_deinit(void);

int setting_get_blob(const char *key, uint8_t *value, int size);
int setting_set_blob(const char *key, uint8_t *value, int size);

int setting_erase(const char *key);

#ifdef __cplusplus
}
#endif

#endif /* __SETTING_H */
