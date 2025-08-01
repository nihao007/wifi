#ifndef __AUDIO_RES_H
#define __AUDIO_RES_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "smartbot_def.h"

typedef struct audio_res
{
    uint8_t *base;
    uint8_t *end;
    uint8_t framesize;
    sbot_audio_fmt_t format;
}
sbot_audio_res_t;

/* Audio resource IDs */
typedef enum
{
    AUDIO_RES_BATLOW = 0,
    AUDIO_RES_FMT_NOT_SUPPORT,
    AUDIO_RES_CONNECTED,
    AUDIO_RES_NETCFG,
    AUDIO_RES_NETCFGDONE,
    AUDIO_RES_NETCFGFAILED,
    AUDIO_RES_NETUNSTABLE,
    AUDIO_RES_NETANOMALY,
    AUDIO_RES_WAKEUP,
    AUDIO_RES_MODE_AWK,
    AUDIO_RES_MODE_CLICK,
    AUDIO_RES_MODE_LONGPRESS,
    AUDIO_RES_MODE_VAD,
    AUDIO_RES_MODE_QA,
    AUDIO_RES_MAX
}
sbot_audio_res_id_t;

sbot_audio_res_t* sbot_audio_res_get(sbot_audio_res_id_t id);

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_RES_H */ 