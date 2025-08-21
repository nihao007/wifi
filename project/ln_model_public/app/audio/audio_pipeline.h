#ifndef __AUDIO_PIPELINE_H
#define __AUDIO_PIPELINE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <audio/audio_def.h>

int audio_pipeline_init(void);

int audio_pipeline_process(audio_chunk_t audio);

void audio_pipeline_clear(void);

void audio_pipeline_on_audio_clear(void (*cb)(void));

void audio_pipeline_on_audio_sink(void (*cb)(audio_chunk_t));

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_PIPELINE_H */
