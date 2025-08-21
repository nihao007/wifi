#include <stdbool.h>
#include <osal/osal.h>
#include <ln_utils.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_processor.h>
#include <codec/helix/pub/mp3dec.h>
#include "common.h"

#define LOG_TAG     "[APMP3D]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

#define MP3_DEC_BUFFER_THRESHOLD    (CONFIG_AUDIO_STEAM_BUFFER_SIZE - 2048)

static HMP3Decoder hMP3Decoder;
static MP3FrameInfo mp3FrameInfo;
static short mp3d_pcm[MAX_NCHAN * MAX_NGRAN * MAX_NSAMP];

static int aproc_mp3_dec_process(audio_processor_t *self, audio_chunk_t *in, audio_chunk_t *out)
{
    LN_UNUSED(self);

    int ret = 0;
    static int init = 0;

    if (!(in->size > MP3_DEC_BUFFER_THRESHOLD || in->is_fin))
    {
        return -1;
    }

    uint8_t *data = (uint8_t *)in->data;
    int data_size = in->size;
    uint8_t *data_ptr = data;

    LOG_D("Mp3 decode: %p %ld", in->data, in->size);

    int offset = MP3FindSyncWord(data_ptr, data_size);
    if (offset < 0) {
        LOG_E("No sync word found");
        offset = 0;
        ret = -1;
        goto __EXIT;
    }

    LOG_D("Offset %d", offset);

    data_ptr += offset;
    data_size -= offset;

    int err = MP3Decode(hMP3Decoder, &data_ptr, &data_size, mp3d_pcm, 0);
    if (err) {
        switch (err) {
            case ERR_MP3_INDATA_UNDERFLOW:
                LOG_E("MP3 decoder: INDATA_UNDERFLOW");
                break;
            case ERR_MP3_MAINDATA_UNDERFLOW:
                LOG_E("MP3 decoder: MAINDATA_UNDERFLOW");
                break;
            case ERR_MP3_FREE_BITRATE_SYNC:
                LOG_E("MP3 decoder: FREE_BITRATE_SYNC");
                break;
            default:
                LOG_E("MP3 decoder: error %d", err);
                break;
        }
        ret = -1;
    } else {
        MP3GetLastFrameInfo(hMP3Decoder, &mp3FrameInfo);

        if (init == 0)
        {
            LOG_I("Bitrate       %dKbps", mp3FrameInfo.bitrate/1000);
            LOG_I("Samprate      %dHz",   mp3FrameInfo.samprate);
            LOG_I("BitsPerSample %db",    mp3FrameInfo.bitsPerSample);
            LOG_I("nChans        %d",     mp3FrameInfo.nChans);
            LOG_I("Layer         %d",     mp3FrameInfo.layer);
            LOG_I("Version       %d",     mp3FrameInfo.version);
            LOG_I("OutputSamps   %d",     mp3FrameInfo.outputSamps);

            if (mp3FrameInfo.nChans == 0 || mp3FrameInfo.samprate == 0) {
                LOG_E("Invalid MP3 format: channels=%d, sample_rate=%d", mp3FrameInfo.nChans, mp3FrameInfo.samprate);
                ret = -1;
                goto __EXIT;
            }
            init = 1;
        }

        if (mp3FrameInfo.outputSamps == 0)
        {
            LOG_E("Invalid MP3 format: outputSamps=%d", mp3FrameInfo.outputSamps);
            ret = -1;
            goto __EXIT;
        }

        LOG_D("Decoded frame{%d} output{%d}", data_ptr - data, sizeof(short) * mp3FrameInfo.outputSamps);
        LOG_HEX("HELIX", 32, mp3d_pcm, sizeof(short) * mp3FrameInfo.outputSamps);
    }

    if (mp3FrameInfo.outputSamps)
    {
        out->size = sizeof(short) * mp3FrameInfo.outputSamps;
        out->data = (const uint8_t *)mp3d_pcm;
        out->alloc = 0;
        out->channels = mp3FrameInfo.nChans;
        out->samplerate = mp3FrameInfo.samprate;
        out->format = AUDIO_FORMAT_PCM;
    }
__EXIT:
    /* if stream is finish and decode failed, drop the remain data */
    if (in->is_fin && ret < 0)  out->consumed = in->size;
    else                        out->consumed = (data_ptr - data);

    return ret;
}

int aproc_mp3_decoder_init(aproc_mp3_decoder_t *proc)
{
    LN_ASSERT(proc);

    hMP3Decoder = MP3InitDecoder();
    if (!hMP3Decoder) {
        LOG_E("Failed to allocate MP3 decoder\n");
        return -1;
    }
    LOG_I("Mp3 Decoder init done: pcm buffer{%d} free heaps{%d}", sizeof(mp3d_pcm), OS_GetFreeHeapSize());

    proc->base.name     = "mp3 decoder";
    proc->base.setup    = NULL;
    proc->base.teardown = NULL;
    proc->base.process  = aproc_mp3_dec_process;

    return 0;
}
