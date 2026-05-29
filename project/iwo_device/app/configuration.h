#ifndef __CONFIGURATION_H
#define __CONFIGURATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

struct config_smartbot {
    char version[12];
    uint8_t volume;
    uint8_t format_spk;
    uint8_t mic_dB;
};

struct config {
    struct config_smartbot sbot;
};

extern struct config CFG;

#ifdef __cplusplus
}
#endif

#endif /* __CONFIGURATION_H */