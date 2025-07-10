#ifndef __AUDIO_RES_H
#define __AUDIO_RES_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef enum audio_format
{
    AUDIO_FORMAT_PCM     = 0,
    AUDIO_FORMAT_SPEEX   = 1,
    AUDIO_FORMAT_OPUS    = 2,
    AUDIO_FORMAT_MP3     = 3,
}
audio_format_t;

typedef struct audio_res
{
    uint8_t *base;
    uint8_t *end;
    uint8_t framesize;
    audio_format_t format;
}
audio_res_t;

/* Audio resource IDs */
typedef enum
{
    AUDIO_RES_BATLOW = 0,
    AUDIO_RES_CONNECTED,
    AUDIO_RES_NETCFG,
    AUDIO_RES_NETCFGDONE,
    AUDIO_RES_NETCFGFAILED,
    AUDIO_RES_WAKEUP,
    AUDIO_RES_MODE_AWK,
    AUDIO_RES_MODE_CLICK,
    AUDIO_RES_MODE_LONGPRESS,
    AUDIO_RES_MODE_VAD,
    AUDIO_RES_MAX
}
audio_res_id_t;

audio_res_t* audio_res_get(audio_res_id_t id);

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_RES_H */ 