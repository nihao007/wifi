#include <osal/osal.h>
#include <ln_utils.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_stream.h>
#include <audio/audio_processor.h>
#include <audio/audio_pipeline.h>

#define LOG_TAG     "[APIPE]"
#define LOG_LEVEL   LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

static void (*_on_audio_sink)(audio_chunk_t);

static OS_Semaphore_t sem_source;
static aproc_opus_bypass_t aproc_opus_bypass;
static aproc_mp3_decoder_t aproc_mp3_dec;
static aproc_mp3_resample_t aproc_mp3_resample;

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
        if (proc->process) proc->process(proc, &input, &intermediate);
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
            };

            sink = audio_pipeline_run(pipeline, source);
            if (!sink.data)
            {
                break;
            }

            if (_on_audio_sink) _on_audio_sink(sink);

            if (sink.consumed)
            {
                audio_stream_consume_data(sink.consumed);
            }
        }
    }
}

int audio_pipeline_init(void)
{
    static OS_Thread_t tid;

    audio_stream_init();

    /* initialize pipeline for mp3 */
    aproc_mp3_decoder_init(&aproc_mp3_dec);
    aproc_mp3_resample_init(&aproc_mp3_resample);
    audio_process_set_next(&aproc_mp3_dec.base, &aproc_mp3_resample.base);
    /* initialize pipeline for opus */
    aproc_opus_bypass_init(&aproc_opus_bypass);

    LN_ASSERT(OS_OK == OS_SemaphoreCreate(&sem_source, 0, 100));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&tid
                            , "audpipe"
                            , audio_pipeline_task_entry
                            , NULL
                            , OS_PRIORITY_NORMAL
                            , 1024)
    );

    return 0;
}

int audio_pipeline_process(audio_chunk_t audio)
{
    int ret = 0;

    LN_ASSERT(OS_SemaphoreIsValid(&sem_source));

    uint32_t tmo_tick = OS_GetTicks() + OS_MSecsToTicks(2000);
    /* blocking */
    while (OS_GetTicks() < tmo_tick)
    {
        if (audio.size <= audio_stream_space_len())
        {
            audio_info_t info =
            {
                .format = audio.format,
                .frame_size = audio.frame_size,
                .is_stream = audio.is_stream,
            };
            if (audio.is_stream) ret = audio_stream_extend_data(info, audio.data, audio.size);
            else                 ret = audio_stream_append_data(info, audio.data, audio.size);
            OS_SemaphoreRelease(&sem_source);
            return ret;
        }
        OS_MsDelay(10);
    }
    /* timeout, return failure */
    return -1;
}

void audio_pipeline_on_audio_sink(void (*cb)(audio_chunk_t)) { _on_audio_sink = cb; }
