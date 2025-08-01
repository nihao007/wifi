#include <osal/osal.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_processor.h>

#define LOG_TAG     "[APMP3R]"
#define LOG_LEVEL   LOG_LEVEL_DEBUG
#include <utils/debug/log.h>

static int aproc_mp3_resample_setup(audio_processor_t *self)
{
    return 0;
}

static int aproc_mp3_resample_teardown(audio_processor_t *self)
{
    return 0;
}

static int aproc_mp3_resample_process(audio_processor_t *self, audio_chunk_t *in, audio_chunk_t *out)
{
    return 0;
}

int aproc_mp3_resample_init(aproc_mp3_resample_t *proc)
{
    LN_ASSERT(proc);

    proc->base.setup    = aproc_mp3_resample_setup;
    proc->base.teardown = aproc_mp3_resample_teardown;
    proc->base.process  = aproc_mp3_resample_process;
}
