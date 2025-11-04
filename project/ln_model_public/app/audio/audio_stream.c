#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <osal/osal.h>
#include <utils/debug/ln_assert.h>
#include <linearbuffer/inc/linearbuffer.h>
#include <audio/audio_stream.h>

#define LOG_TAG     "[AS]"
#define LOG_LEVEL   LOG_LVL_INFO
#include <utils/debug/ulog/ulog.h>
#include "audio_stream.h"

typedef struct audio_context
{
    list_t          list;
    audio_info_t    info;
    uint32_t        size;
}
audio_ctx_t;

static OS_Mutex_t lock;

static list_t HEAD = LIST_OBJECT_INIT(HEAD);

static linearbuffer_t lb;
static uint8_t lb_buffer[AS_BUFFER_SIZE];

static inline bool audio_stream_context_can_merge(audio_info_t *curr, audio_info_t *append)
{
    return (curr->format == append->format &&
            curr->is_stream == append->is_stream);
}

int audio_stream_init(void)
{
    if (!OS_MutexIsValid(&lock))
    {
        LN_ASSERT(OS_OK == OS_MutexCreate(&lock));
    }

    linearbuffer_init(&lb, lb_buffer, sizeof(lb_buffer));

    return 0;
}

int audio_stream_deinit(void)
{
    audio_stream_clear();

    if (OS_MutexIsValid(&lock))
    {
        OS_MutexDelete(&lock);
    }

    return 0;
}

int audio_stream_append_data(audio_info_t info, const uint8_t *data, uint32_t size)
{
    int wr_size = 0;
    audio_ctx_t *ctx = NULL;

    /* create a context to store a piece of data in the audio stream */
    ctx = OS_Malloc(sizeof(audio_ctx_t));
    if (!ctx)
    {
        LOG_E("Create audio context failed");
        return -1;
    }
    memset(ctx, 0, sizeof(audio_ctx_t));

    /* push data into the linearbuffer */
    OS_MutexLock(&lock, OS_WAIT_FOREVER);
    wr_size = linearbuffer_push(&lb, data, size);
    OS_MutexUnlock(&lock);
    if (wr_size < 0)
    {
        LOG_E("Push audio stream failed, %d data{%p}, size{%ld}, lb{%p}", wr_size, data, size, &lb);
        OS_Free((void *)ctx);
        return -1;
    }

    /* update the flag and info in context */
    ctx->size = wr_size;
    ctx->info = info;
    if (ctx->size != size)
    {
        LOG_W("Audio stream overflow, %ld/%ld", ctx->size, size);
    }

    /* append the context to the list */
    OS_MutexLock(&lock, OS_WAIT_FOREVER);
    list_insert_before(&HEAD, &ctx->list);
    OS_MutexUnlock(&lock);

    return wr_size;
}

int audio_stream_extend_data(audio_info_t info, const uint8_t *data, uint32_t size)
{
    int wr_size = 0;
    audio_ctx_t *ctx = NULL;

    if (list_isempty(&HEAD))
    {
        goto __APPEND;
    }

    ctx = list_entry((&HEAD)->prev, audio_ctx_t, list);
    OS_MutexLock(&lock, OS_WAIT_FOREVER);
    if (!audio_stream_context_can_merge(&ctx->info, &info))
    {
        goto __APPEND;
    }
    if (info.is_fin)
    {
        if (size) wr_size = linearbuffer_push(&lb, data, size);
        ctx->size += wr_size;
        ctx->info.is_fin = 1;
    }
    else
    {
        wr_size = linearbuffer_push(&lb, data, size);
        ctx->size += wr_size;
    }
    OS_MutexUnlock(&lock);
    if (wr_size != (int)size)
    {
        LOG_W("Audio stream overflow, %ld/%ld", ctx->size, size);
    }

    return wr_size;

__APPEND:
    OS_MutexUnlock(&lock);
    LOG_W("Audio stream extend failed, try append.");
    return audio_stream_append_data(info, data, size);
}

uint8_t *audio_stream_peek(uint32_t size_required, audio_info_t *info, uint32_t *size_ctx)
{
    audio_ctx_t *ctx = NULL;
    uint8_t *ret = NULL;

    if (list_isempty(&HEAD))
    {
        LOG_D("Audio stream empty, peek failed");
        return NULL;
    }

    OS_MutexLock(&lock, OS_WAIT_FOREVER);

    ctx = list_first_entry(&HEAD, audio_ctx_t, list);
    if (ctx->size >= size_required)
    {
        if (info) *info = ctx->info;
        if (size_ctx) *size_ctx = ctx->size;
        ret = lb.bp;
    }

    OS_MutexUnlock(&lock);

    return ret;
}

int audio_stream_consume_data(uint32_t size)
{
    audio_ctx_t *ctx = NULL;

    if (list_isempty(&HEAD))
    {
        LOG_D("Audio stream empty, consume failed");
        return -1;
    }

    OS_MutexLock(&lock, OS_WAIT_FOREVER);

    ctx = list_first_entry(&HEAD, audio_ctx_t, list);
    if (size > ctx->size)
    {
        size = ctx->size;
    }

    /* update linearbuffer */
    linearbuffer_pop(&lb, NULL, size);

    /* context is empty, remove it */
    ctx->size -= size;
    if (!ctx->size)
    {
        list_remove(&ctx->list);
        OS_Free((void *)ctx);
    }

    OS_MutexUnlock(&lock);

    return size;
}

int audio_stream_clear(void)
{
    audio_ctx_t *ctx = NULL, *ctx_bkp = NULL;

    OS_MutexLock(&lock, OS_WAIT_FOREVER);

    list_for_each_entry_safe(ctx, ctx_bkp, &HEAD, list)
    {
        LN_ASSERT(ctx);
        list_remove(&ctx->list);
        OS_Free(ctx);
    }

    linearbuffer_init(&lb, lb_buffer, sizeof(lb_buffer));

    OS_MutexUnlock(&lock);

    return 0;
}

int audio_stream_is_empty(void)
{
    int ret = 0;
    OS_MutexLock(&lock, OS_WAIT_FOREVER);
    ret = list_isempty(&HEAD);
    OS_MutexUnlock(&lock);
    return ret;
}

uint32_t audio_stream_space_len(void)
{
    uint32_t ret = 0;
    OS_MutexLock(&lock, OS_WAIT_FOREVER);
    ret = linearbuffer_space_len(&lb);
    OS_MutexUnlock(&lock);
    return ret;
}

void audio_stream_show(void)
{
    audio_ctx_t *ctx = NULL;

    LOG_I("Stream nodes: ");
    list_for_each_entry(ctx, &HEAD, list)
    {
        LOG_I("\t -> format{%d}, size{%ld}"
                , ctx->info.format
                , ctx->size);
    }
}
