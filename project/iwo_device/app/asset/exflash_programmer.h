#ifndef __EXFLASH_PROGRAMMER_H__
#define __EXFLASH_PROGRAMMER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void exflashProgrammerInput(uint8_t *data, uint16_t size);
void exflashProgrammerOnOutput(int (*output)(const uint8_t *data, uint16_t size));
void exflashProgrammerRun(void);

#ifdef __cplusplus
}
#endif

#endif /* __EXFLASH_PROGRAMMER_H__ */
