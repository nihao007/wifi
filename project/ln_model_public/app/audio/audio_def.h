#ifndef __AUDIO_DEF_H
#define __AUDIO_DEF_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct audio_res
{
    uint8_t *base;
    uint8_t *end;
    uint8_t framesize;
}
audio_res_t;

extern audio_res_t audio_res_batlow;
extern audio_res_t audio_res_connected;
extern audio_res_t audio_res_netcfg;
extern audio_res_t audio_res_netcfgdone;
extern audio_res_t audio_res_netcfgfailed;
extern audio_res_t audio_res_wakeup;
extern audio_res_t audio_res_mode_awk;
extern audio_res_t audio_res_mode_click;
extern audio_res_t audio_res_mode_longpress;
extern audio_res_t audio_res_mode_vad;

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_DEF_H */