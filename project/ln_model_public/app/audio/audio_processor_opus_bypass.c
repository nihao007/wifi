#include <osal/osal.h>
#include <ln_utils.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_processor.h>

#define LOG_TAG     "[APOPUSBP]"
#define LOG_LEVEL   LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

static int aproc_opus_bypass_process(audio_processor_t *self, audio_chunk_t *in, audio_chunk_t *out)
{
    uint32_t frame_size = 0;
    int ret = 0;

    LN_UNUSED(self);

    if (in->is_stream)
    {
        if (in->size >= in->frame_size) frame_size = in->frame_size;
        /* drop the remain data if stream stopped but not enough. */
        else if (in->is_fin)            out->consumed = in->size;
    }
    else if (!in->is_stream)
    {
        frame_size = in->size;
    }

    if (frame_size)
    {
        out->size = frame_size - in->frame_off;
        out->data = (const uint8_t *)OS_Malloc(out->size);
        if (NULL == out->data)
        {
            ret = -1;
            goto __EXIT;
        }
        memcpy((uint8_t *)out->data, in->data + in->frame_off, out->size);
        out->alloc = 1;
        out->consumed = frame_size;
        out->format = AUDIO_FORMAT_OPUS;
    }

__EXIT:
    if (in->alloc) OS_Free((void *)in->data);

    return ret;
}

int aproc_opus_bypass_init(aproc_opus_bypass_t *proc)
{
    LN_ASSERT(proc);

    proc->base.name     = "opus bypass";
    proc->base.setup    = NULL;
    proc->base.teardown = NULL;
    proc->base.process  = aproc_opus_bypass_process;

    return 0;
}
