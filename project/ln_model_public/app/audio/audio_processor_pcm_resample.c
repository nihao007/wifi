#include <osal/osal.h>
#include <ln_utils.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_processor.h>

#define LOG_TAG     "[APMP3R]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

static int aproc_pcm_resample_process(audio_processor_t *self, audio_chunk_t *in, audio_chunk_t *out)
{
    int ret = 0;
    int inSampleRate = in->samplerate;
    int channels = in->channels;
    int outSampleRate = ((aproc_pcm_resample_t *)self)->out_samplerate;
    short *input = (short *)in->data, *output = NULL;
    uint64_t inputSize = in->size / sizeof(short); /* input samples */
    uint64_t outputSize = (uint64_t)(inputSize * (double)outSampleRate / (double)inSampleRate); /* output samples */
    outputSize -= outputSize % channels;

    out->size = outputSize * sizeof(short);
    LOG_D("Resample: insize{%ld} outsize{%ld}", in->size, out->size);

    if (out->size)
    {
        out->data = OS_Malloc(out->size);
        if (!out->data)
        {
            ret = -1;
            goto __EXIT;
        }
        out->alloc = 1;
        out->format = in->format;
        memset((void *)out->data, 0, out->size);
        output = (short *)out->data;

        double stepDist = ((double)inSampleRate / (double)outSampleRate);
        const uint64_t fixedFraction = (1LL << 32);
        const double normFixed = (1.0 / (1LL << 32));
        uint64_t step = ((uint64_t)(stepDist * fixedFraction + 0.5));
        uint64_t curOffset = 0;

        for (uint32_t i = 0; i < outputSize - channels; i += channels)
        {
            uint64_t currentPos = curOffset >> 32;
            uint64_t nextPos = currentPos + 1;
            for (int c = 0; c < channels; c++)
            {
                int16_t current = input[currentPos * channels + c];
                int16_t next = input[nextPos * channels + c];
                double frac = (curOffset & (fixedFraction - 1)) * normFixed;
                *output++ = (int16_t)(current + (next - current) * frac);
            }
            curOffset += step;
            uint64_t frameSkip = (curOffset >> 32);
            curOffset &= (fixedFraction - 1);
            input += frameSkip * channels;
        }
        uint64_t lastPos = (curOffset >> 32);
        for (int c = 0; c < channels; c++)
        {
            *output++ = input[lastPos * channels + c];
        }

        LOG_HEX("RESAMP", 32, out->data, out->size);
    }
    out->consumed = in->consumed;

__EXIT:
    if (in->alloc) OS_Free((void *)in->data);

    return ret;
}

int aproc_pcm_resample_init(aproc_pcm_resample_t *proc)
{
    LN_ASSERT(proc);

    proc->base.name         = "pcm resample";
    proc->base.setup        = NULL;
    proc->base.teardown     = NULL;
    proc->base.process      = aproc_pcm_resample_process;
    proc->out_samplerate    = 16000;

    return 0;
}
