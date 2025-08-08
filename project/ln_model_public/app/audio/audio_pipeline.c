#include <osal/osal.h>
#include <ln_utils.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_stream.h>
#include <audio/audio_processor.h>
#include <audio/audio_pipeline.h>

#define LOG_TAG     "[APIPE]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

static void (*_on_audio_sink)(audio_chunk_t);

static OS_Thread_t t_pipeline;
static OS_Semaphore_t sem_source;
static aproc_opus_bypass_t aproc_opus_bypass;
static aproc_mp3_decoder_t aproc_mp3_dec;
static aproc_pcm_resample_t aproc_pcm_resample;
static aproc_pcm_mixer_t aproc_pcm_mixer;

static audio_processor_t *audio_pipeline_get(audio_fmt_t fmt)
{
    audio_processor_t *proc = NULL;

    switch (fmt)
    {
        case AUDIO_FORMAT_MP3:
            proc = &aproc_mp3_dec.base;
            break;

        case AUDIO_FORMAT_OPUS:
            proc = &aproc_opus_bypass.base;
            break;

        default:
            break;
    }

    return proc;
}

static audio_chunk_t audio_pipeline_run(audio_processor_t *proc, audio_chunk_t source)
{
    audio_chunk_t input = source, intermediate = {0};

    while (proc)
    {
        intermediate = (audio_chunk_t){0};
        if (proc->setup) proc->setup(proc);
        if (proc->process)
        {
            int ret = proc->process(proc, &input, &intermediate);
            if (ret < 0) break;
        }
        LOG_D("Pipeline Processor {%s} produced: format{%d} size{%ld} alloc{%d}"
                    ,proc->name , intermediate.format, intermediate.size, intermediate.alloc);
        if (proc->teardown) proc->teardown(proc);
        input = intermediate;
        proc = proc->next;
    }

    return intermediate;
}

static void audio_pipeline_task_entry(void *params)
{
    LN_UNUSED(params);
    int ret = OS_OK;
    uint32_t size;
    uint8_t *data;
    audio_info_t info;
    audio_chunk_t source, sink;
    audio_processor_t *pipeline;

    while (1)
    {
        ret = OS_SemaphoreWait(&sem_source, OS_WAIT_FOREVER);
        if (ret != OS_OK)
        {
            continue;
        }

        while (1)
        {
            data = audio_stream_peek(0, &info, &size);
            LOG_D("Audio peek: data{%p} size{%ld} space{%ld} stack{%ld}", data, size, audio_stream_space_len(), OS_ThreadGetStackMinFreeSize(&t_pipeline));
            if (NULL == data)
            {
                break;
            }

            pipeline = audio_pipeline_get(info.format);
            if (NULL == pipeline)
            {
                LOG_W("No suitable pipeline found, drop {%ld} bytes data in format {%d}", size, info.format);
                audio_stream_consume_data(size);
                continue;
            }

            source = (audio_chunk_t)
            {
                .format = info.format,
                .is_stream = info.is_stream,
                .frame_size = info.frame_size,
                .data = data,
                .size = size,
                .is_fin = info.is_fin,
            };

            sink = audio_pipeline_run(pipeline, source);
            if (sink.consumed)
            {
                audio_stream_consume_data(sink.consumed);
                LOG_D("Consumed{%ld} Space{%ld}", sink.consumed, audio_stream_space_len());
            }

            if (sink.data)
            {
                LOG_D("Sink: size{%ld} format{%d}", sink.size, sink.format);
                if (_on_audio_sink) _on_audio_sink(sink);
            }
            else
            {
                break;
            }
        }
    }
}

int audio_pipeline_init(void)
{
    audio_stream_init();

    /* initialize pipeline for mp3 */
    aproc_mp3_decoder_init(&aproc_mp3_dec);
    aproc_pcm_mixer_init(&aproc_pcm_mixer);
    aproc_pcm_resample_init(&aproc_pcm_resample);
    audio_process_set_next(&aproc_mp3_dec.base, &aproc_pcm_mixer.base);
    audio_process_set_next(&aproc_pcm_mixer.base, &aproc_pcm_resample.base);
    /* initialize pipeline for opus */
    aproc_opus_bypass_init(&aproc_opus_bypass);

    LN_ASSERT(OS_OK == OS_SemaphoreCreate(&sem_source, 0, 5));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&t_pipeline
                            , "audpipe"
                            , audio_pipeline_task_entry
                            , NULL
                            , OS_PRIORITY_NORMAL
                            , 1024 * 3)
    );

    return 0;
}

int audio_pipeline_process(audio_chunk_t audio)
{
    int ret = 0;

    LN_ASSERT(OS_SemaphoreIsValid(&sem_source));

    uint32_t tmo_tick = OS_GetTicks() + OS_MSecsToTicks(5000);
    /* blocking */
    LOG_D("Audio stream write wait{%ld/%ld} format{%d}", audio.size, audio_stream_space_len(), audio.format);
    while (OS_GetTicks() < tmo_tick)
    {
        if (audio.size <= audio_stream_space_len())
        {
            audio_info_t info =
            {
                .format = audio.format,
                .frame_size = audio.frame_size,
                .is_stream = audio.is_stream,
                .is_fin = audio.is_fin,
            };
            LOG_D("Audio stream write{%ld/%ld} format{%d}", audio.size, audio_stream_space_len(), audio.format);
            if (audio.is_stream) ret = audio_stream_extend_data(info, audio.data, audio.size);
            else                 ret = audio_stream_append_data(info, audio.data, audio.size);
            OS_SemaphoreRelease(&sem_source);
            return ret;
        }
        OS_MsDelay(10);
    }
    /* timeout, return failure */
    LOG_E("Audio stream write timeout");
    return -1;
}

void audio_pipeline_on_audio_sink(void (*cb)(audio_chunk_t)) { _on_audio_sink = cb; }
