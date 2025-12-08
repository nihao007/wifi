#include <osal/osal.h>
#include <FreeRTOS.h>
#include <event_groups.h>
#include <ln_utils.h>
#include <utils/debug/ln_assert.h>
#include <audio/audio_stream.h>
#include <audio/audio_processor.h>
#include <audio/audio_pipeline.h>

#define LOG_TAG     "[APIPE]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

typedef enum audio_pipeline_events
{
    APIPE_EVT_DATA_IN   = 0x1 <<  0U,
    APIPE_EVT_ABORT     = 0x1 <<  1U,
}
audio_pipeline_evt_t;

static void (*_on_audio_clear)(void);
static void (*_on_audio_sink)(audio_chunk_t);

static OS_Thread_t t_pipeline;
static EventGroupHandle_t event_pipeline;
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
        LOG_D("Pipeline Processor {%s} produced: format{%d} size{%ld} in-off{%d} alloc{%d}"
                    ,proc->name , intermediate.format, intermediate.size, input.frame_off, intermediate.alloc);
        if (proc->teardown) proc->teardown(proc);
        input = intermediate;
        proc = proc->next;
    }

    return intermediate;
}

static void audio_pipeline_task_entry(void *params)
{
    LN_UNUSED(params);
    uint32_t size;
    uint8_t *data;
    audio_info_t info;
    audio_chunk_t source, sink;
    audio_processor_t *pipeline;
    uint32_t events = 0;

    while (1)
    {
        events = xEventGroupWaitBits(event_pipeline
                        , APIPE_EVT_ABORT | APIPE_EVT_DATA_IN
                        , pdFALSE
                        , pdFALSE
                        , portMAX_DELAY
        );

        if (events & APIPE_EVT_ABORT)
        {
            xEventGroupClearBits(event_pipeline, APIPE_EVT_ABORT);
            audio_stream_clear();
            if (_on_audio_clear) _on_audio_clear();
            LOG_I("Do audio pipeline clear");
        }
        else if (events & APIPE_EVT_DATA_IN)
        {
            data = audio_stream_peek(0, &info, &size);
            LOG_D("Audio peek: data{%p} size{%ld} space{%ld} stack{%ld}", data, size, audio_stream_space_len(), OS_ThreadGetStackMinFreeSize(&t_pipeline));
            if (NULL == data || 0 == size)
            {
                xEventGroupClearBits(event_pipeline, APIPE_EVT_DATA_IN);
                continue;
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
                .frame_off = info.frame_off,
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
                LOG_D("Sink NULL, break");
                continue;
            }
        }
    }
}

int audio_pipeline_init(void)
{
    static bool _inited = false;
    if (_inited) return 0;
    _inited = true;

    audio_stream_init();

    /* initialize pipeline for mp3 */
    aproc_mp3_decoder_init(&aproc_mp3_dec);
    aproc_pcm_mixer_init(&aproc_pcm_mixer);
    aproc_pcm_resample_init(&aproc_pcm_resample);
    audio_process_set_next(&aproc_mp3_dec.base, &aproc_pcm_mixer.base);
    audio_process_set_next(&aproc_pcm_mixer.base, &aproc_pcm_resample.base);
    /* initialize pipeline for opus */
    aproc_opus_bypass_init(&aproc_opus_bypass);

    LN_ASSERT(NULL != (event_pipeline = xEventGroupCreate()));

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
    int ret = -1;
    uint32_t wait_count = 0;
    const uint32_t max_wait_count = 100; /* 最大等待次数，避免无限等待 */

    /* 等待直到有足够空间或达到最大等待次数 */
    while (audio.size > audio_stream_space_len())
    {
        wait_count++;
        if (wait_count >= max_wait_count)
        {
            LOG_W("Audio buffer full, drop %ld bytes data after waiting", audio.size);
            return -1; /* 缓冲区满，丢弃数据 */
        }

        /* 等待一段时间让管道处理数据 */
        OS_MsDelay(10); /* 等待10ms */

        /* 触发管道处理 */
        xEventGroupSetBits(event_pipeline, APIPE_EVT_DATA_IN);
    }

    /* 现在有足够的空间，写入数据 */
    audio_info_t info =
    {
        .format = audio.format,
        .frame_size = audio.frame_size,
        .frame_off = audio.frame_off,
        .is_stream = audio.is_stream,
        .is_fin = audio.is_fin,
    };
    LOG_D("Audio stream write{%ld/%ld} offset{%d} format{%d}", audio.size, audio_stream_space_len(), audio.frame_off, audio.format);
    if (audio.is_stream) ret = audio_stream_extend_data(info, audio.data, audio.size);
    else                 ret = audio_stream_append_data(info, audio.data, audio.size);

    xEventGroupSetBits(event_pipeline, APIPE_EVT_DATA_IN);
    return ret;
}

void audio_pipeline_clear(void)
{
    xEventGroupSetBits(event_pipeline, APIPE_EVT_ABORT);
}

void audio_pipeline_on_audio_clear(void (*cb)(void)) { _on_audio_clear = cb; }
void audio_pipeline_on_audio_sink(void (*cb)(audio_chunk_t)) { _on_audio_sink = cb; }
