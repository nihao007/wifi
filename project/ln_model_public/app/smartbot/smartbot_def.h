#ifndef __SMARTBOT_DEF_H
#define __SMARTBOT_DEF_H

#ifdef __cplusplus
extern "C" {
#endif

#include "common.h"

typedef enum sbot_event
{
    SBOT_EVENT_SLAVE_RESTART        = 1,
    SBOT_EVENT_VERSION_QUERIED      = 2,
    SBOT_EVENT_SET_MODE             = 3,
    SBOT_EVENT_SWITCH_MODE          = 4,
    SBOT_EVENT_AUDIO_INPUT_BEGIN    = 5,
    SBOT_EVENT_AUDIO_INPUT          = 6,
    SBOT_EVENT_AUDIO_INPUT_FIN      = 7,
    SBOT_EVENT_AUDIO_OUTPUT         = 8,
    SBOT_EVENT_AUDIO_OUTPUT_LOCAL   = 9,
    SBOT_EVENT_AUDIO_OUTPUT_FIN     = 10,
    SBOT_EVENT_KEYWORDS_WAKEUP      = 11,
    SBOT_EVENT_EXTERNAL_WAKEUP      = 12,
    SBOT_EVENT_EXTERNAL_SHUTDOWN    = 13,
    SBOT_EVENT_DEACTIVATED          = 14,
    SBOT_EVENT_PUSH_FRAME_DONE      = 15,
    SBOT_EVENT_BTN_SINGLE_CLICK     = 16,
    SBOT_EVENT_BTN_DOUBLE_CLICK     = 17,
    SBOT_EVENT_BTN_LONGPRESS        = 18,
    SBOT_EVENT_BTN_RELEASE          = 19,
    SBOT_EVENT_SLAVE_SPEAK_PLAYING  = 20,
    SBOT_EVENT_SLAVE_SPEAK_END      = 21,
}
sbot_event_t;

typedef enum sbot_audio_fmt
{
    SBOT_AUDIO_FMT_PCM     = 0,
    SBOT_AUDIO_FMT_SPEEX   = 1,
    SBOT_AUDIO_FMT_OPUS    = 2,
    SBOT_AUDIO_FMT_MP3     = 3,
}
sbot_audio_fmt_t;

typedef struct sbot_audio_frame
{
    const uint8_t *data;
    uint32_t size;
    uint32_t alloc  :  1;
    uint32_t format :  3;
    uint32_t        : 28;
}
sbot_audio_frame_t;

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_DEF_H */