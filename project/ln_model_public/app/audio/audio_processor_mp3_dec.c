#include <osal/osal.h>
#include <utils/debug/ln_assert.h>

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_NO_STDIO
#define MINIMP3_IMPLEMENTATION
#include <codec/minimp3/minimp3_ex.h>

#include <audio/audio_processor.h>

#define LOG_TAG     "[APMP3D]"
#define LOG_LEVEL   LOG_LEVEL_DEBUG
#include <utils/debug/log.h>

static int aproc_mp3_dec_setup(audio_processor_t *self)
{
    return 0;
}

static int aproc_mp3_dec_teardown(audio_processor_t *self)
{
    return 0;
}

static int aproc_mp3_dec_process(audio_processor_t *self, audio_chunk_t *in, audio_chunk_t *out)
{
    return 0;
}

int aproc_mp3_decoder_init(aproc_mp3_decoder_t *proc)
{
    LN_ASSERT(proc);

    proc->base.setup    = aproc_mp3_dec_setup;
    proc->base.teardown = aproc_mp3_dec_teardown;
    proc->base.process  = aproc_mp3_dec_process;
}
