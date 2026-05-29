#ifndef __BOARD_H__
#define __BOARD_H__

#include "ln_types.h"

extern void boardInit(void);

extern void boardPowerSet(bool en);
extern void boardReboot(void);

extern bool boardKeyIsPressPower(void);
extern bool boardKeyIsPressChat(void);
extern bool boardKeyIsPressVolUp(void);
extern bool boardKeyIsPressVolDown(void);

extern bool boardGx8006IsReady(void);
extern void boardGx8006Reset(bool reset);
extern void boardGx8006Boot(bool en);

extern bool boardTempGet(uint32_t *adc_raw);
extern bool boardIsCharging(void);
extern bool boardBatGet(uint8_t *level);

extern void boardLcdReset(bool reset);
extern void boardSpiLcdWriteCmd(uint8_t cmd, const uint8_t *data, uint8_t nb);
extern void boardSpiLcdWriteData(const uint16_t *data, uint16_t nb, bool same);

extern uint32_t boardSpiFlashGetId(void);
extern bool boardSpiFlashWaitBusy(uint32_t timeout_ms);
extern void boardSpiFlashWriteEnable(void);
extern bool boardSpiFlashEraseSector(uint32_t addr);
extern bool boardSpiFlashEraseRange(uint32_t addr, uint32_t size);
extern bool boardSpiFlashProgram(uint32_t addr, const uint8_t *data, uint32_t size);
extern void boardSpiFlashWrite(uint32_t addr, const uint8_t *wData, uint16_t wSize);
extern void boardSpiFlashRead(uint32_t addr, uint8_t *rData, uint16_t rSize);

extern const uint8_t *get_mac_addr(void);
extern const char *get_mac_addr_str(void);
extern const char *get_device_id_str(void);

#endif /* __BOARD_INFO_H__ */
