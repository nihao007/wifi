#include <osal/osal.h>
#include <ln_utils.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_processor.h>

#define LOG_TAG     "[APMP3R]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

static void stereo_to_mono(short *stereo, short *mono, uint32_t samples)
{
    for (size_t i = 0; i < samples; i += 2)
    {
        short left = stereo[i];
        short right = stereo[i + 1];
        mono[i / 2] = (left + right) / 2;
    }
}

static int aproc_pcm_mixer_process(audio_processor_t *self, audio_chunk_t *in, audio_chunk_t *out)
{
    LN_UNUSED(self);

    int ret = 0;

    *out = *in;

    if (!(in->size / in->channels))
    {
        ret = -1;
        goto __EXIT;
    }

    switch (in->channels)
    {
        case 1:
            LOG_D("Channel == 1, mixer bypassed");
            break;
        case 2:
            out->size = (in->size / 2);
            out->data = OS_Malloc(out->size);
            if (!out->data)
            {
                ret = -2;
                break;
            }
            out->alloc = 1;
            stereo_to_mono((short *)in->data, (short *)out->data, in->size / 2);
            out->channels = 1;
            LOG_HEX("MIXER", 32, out->data, out->size);
            break;
        default:
            ret = -3;
            LOG_E("Channel {%d} not supported", in->channels);
            break;
    }

__EXIT:
    if (in->alloc) OS_Free((void *)in->data);

    return ret;
}

int aproc_pcm_mixer_init(aproc_pcm_mixer_t *proc)
{
    LN_ASSERT(proc);

    proc->base.name     = "pcm mixer";
    proc->base.setup    = NULL;
    proc->base.teardown = NULL;
    proc->base.process  = aproc_pcm_mixer_process;

    return 0;
}
