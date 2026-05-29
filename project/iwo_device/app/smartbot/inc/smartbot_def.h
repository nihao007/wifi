#ifndef __SMARTBOT_DEF_H
#define __SMARTBOT_DEF_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "common.h"

typedef uint16_t sbot_event_t;
enum sbot_event {
    SBOT_EVENT_SLAVE_RESTART = 0,
    SBOT_EVENT_VERSION_QUERIED,
    SBOT_EVENT_SET_MODE,
    SBOT_EVENT_SWITCH_MODE,
    SBOT_EVENT_AUDIO_INPUT_BEGIN,
    SBOT_EVENT_AUDIO_INPUT,
    SBOT_EVENT_AUDIO_INPUT_FIN,
    SBOT_EVENT_AUDIO_OUTPUT_STREAM,
    SBOT_EVENT_AUDIO_OUTPUT_LOCAL,
    SBOT_EVENT_AUDIO_OUTPUT_FIN,
    SBOT_EVENT_EXTERNAL_ABORT,
    SBOT_EVENT_KEYWORDS_WAKEUP,
    SBOT_EVENT_EXTERNAL_WAKEUP,
    SBOT_EVENT_EXTERNAL_SHUTDOWN,
    SBOT_EVENT_DEACTIVATED,
    SBOT_EVENT_PUSH_FRAME_DONE,
    SBOT_EVENT_SLAVE_SPEAK_PLAYING,
    SBOT_EVENT_SLAVE_SPEAK_END,
};

typedef enum sbot_button_event {
    SBOT_BUTTON_EVENT_RELEASED = 0,
    SBOT_BUTTON_EVENT_PRESSED,
    SBOT_BUTTON_EVENT_SHORT_PRESSING,
    SBOT_BUTTON_EVENT_SHORT_PRESSED,
    SBOT_BUTTON_EVENT_LONG_PRESSING,
    SBOT_BUTTON_EVENT_LONG_PRESSED,
    SBOT_BUTTON_EVENT_DOUBLE_CLICK,
    SBOT_BUTTON_EVENT_FORCE_WAKEUP,
    SBOT_BUTTON_EVENT_FORCE_SHUTDOWN,
} sbot_button_event_t;

typedef enum sbot_audio_fmt {
    SBOT_AUDIO_FMT_PCM = 0,
    SBOT_AUDIO_FMT_SPEEX = 1,
    SBOT_AUDIO_FMT_OPUS = 2,
    SBOT_AUDIO_FMT_MP3 = 3,
} sbot_audio_fmt_t;

typedef enum sbot_mode_type {
    SBOT_MODE_TYPE_LONG_PRESS,
    SBOT_MODE_TYPE_VAD,
} sbot_mode_type_t;

typedef struct sbot_audio_frame {
    const uint8_t *data;
    uint32_t size;
    uint32_t alloc  : 1;
    uint32_t format : 3;
    uint32_t        : 28;
} sbot_audio_frame_t;

typedef struct sbot_custom_cmd_word {
    uint8_t subcmd; // 必须是 0x11
    uint8_t kws_data[];
} sbot_custom_cmd_word_t;

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_DEF_H */