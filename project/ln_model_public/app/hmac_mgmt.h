#ifndef __HMAC_MGMT_H__
#define __HMAC_MGMT_H__

#include "ln_types.h"


extern int   ln_hmac_calculate(uint8_t *act_challenge, uint16_t len, uint8_t *hmac_result);
extern char *ln_get_serial_number(void);
extern void  ln_set_serial_number(char *serial_number);
extern char *ln_get_license_key(void);
extern void  ln_set_license_key(char *license_key);
extern int   is_license_key_valid(void);

#endif /* __HMAC_MGMT_H__ */

