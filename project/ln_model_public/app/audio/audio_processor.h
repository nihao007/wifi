#ifndef __AUDIO_PROCESSOR_H
#define __AUDIO_PROCESSOR_H

#ifdef __cplusplus
extern "C" {
#endif

#include <audio/audio_def.h>

typedef struct audio_processor audio_processor_t;

struct audio_processor
{
    char *name;
    int (*setup)    (audio_processor_t *self);
    int (*process)  (audio_processor_t *self, audio_chunk_t *in, audio_chunk_t *out);
    int (*teardown) (audio_processor_t *self);
    audio_processor_t *next;
};

static inline void audio_process_set_next(audio_processor_t *self, audio_processor_t *next)
{
    if (NULL == self || NULL == next) return;
    self->next = next;
}

typedef struct audio_proc_opus_bypass
{
    audio_processor_t base;
}
aproc_opus_bypass_t;

int aproc_opus_bypass_init(aproc_opus_bypass_t *proc);

typedef struct audio_proc_mp3_decoder
{
    audio_processor_t base;
}
aproc_mp3_decoder_t;

int aproc_mp3_decoder_init(aproc_mp3_decoder_t *proc);

typedef struct audio_proc_pcm_resample
{
    audio_processor_t base;
    int out_samplerate;
}
aproc_pcm_resample_t;

int aproc_pcm_resample_init(aproc_pcm_resample_t *proc);

typedef struct audio_proc_pcm_mixer
{
    audio_processor_t base;
}
aproc_pcm_mixer_t;

int aproc_pcm_mixer_init(aproc_pcm_mixer_t *proc);

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_PROCESSOR_H */
