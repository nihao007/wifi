#ifndef __LCD_PRIVATE_H__
#define __LCD_PRIVATE_H__

typedef struct {
    uint8_t cmd;
    uint8_t len;
    uint8_t data[32];
} lcdInitLine_t;

#endif