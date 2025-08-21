#ifndef __AUDIO_DEF_H
#define __AUDIO_DEF_H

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
audio_fmt_t;

typedef struct audio_chunk
{
    audio_fmt_t     format;
    const uint8_t  *data;
    uint32_t        size;
    uint32_t        consumed;
    uint32_t        samplerate;
    uint32_t        alloc      :  1;
    uint32_t        is_stream  :  1;   /* Frame: 0, Stream: 1 */
    uint32_t        is_fin     :  1;
    uint32_t        frame_off  : 10;
    uint32_t        frame_size : 10;
    uint32_t        channels   :  4;
    uint32_t                   :  5;
}
audio_chunk_t;

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_DEF_H */
