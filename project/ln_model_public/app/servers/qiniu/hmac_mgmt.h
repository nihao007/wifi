#ifndef __HMAC_MGMT_H__
#define __HMAC_MGMT_H__

#include <stdint.h>
#include <stdbool.h>

int   ln_hmac_calculate(uint8_t *act_challenge, uint16_t len, uint8_t *hmac_result);
char *ln_get_serial_number(void);
void  ln_set_serial_number(char *serial_number);
char *ln_get_license_key(void);
void  ln_set_license_key(char *license_key);
bool  is_license_key_valid(void);

#endif /* __HMAC_MGMT_H__ */

