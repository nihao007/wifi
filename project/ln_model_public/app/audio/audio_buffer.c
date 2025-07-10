#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <osal.h>
#include <utils/mempool/mempool.h>
#include <utils/list.h>
#include "audio_buffer.h"

#define LOG_TAG     "audio_buffer.c"
#define LOG_LEVEL   LOG_LVL_DEBUG
#include <log.h>

typedef struct audio_list
{
    list_t      list;
    uint16_t    size;
    uint8_t     format;
    uint8_t     data[0];
}
audio_list_t;

#define AUDIO_DATA_MAX  (AUDIO_POOL_BLOCK_SIZE - sizeof(audio_list_t))

static mempool_t *_audio_pool;
static OS_Mutex_t _mutex;
static list_t _audio_head;
static bool _is_initialized = false;

int audio_buffer_init(void)
{
    _audio_pool = mempool_create(AUDIO_POOL_BLOCK_COUNT, AUDIO_POOL_BLOCK_SIZE);
    if (_audio_pool == NULL)
    {
        LOG(LOG_LEVEL, "[%s] Failed to create audio pool\r\n", LOG_TAG);
        goto __EXIT;
    }

    if (OS_MutexCreate(&_mutex) != OS_OK)
    {
        LOG(LOG_LEVEL, "[%s] Failed to create opus buffer mutex\r\n", LOG_TAG);
        goto __EXIT;
    }

    list_init(&_audio_head);

    _is_initialized = true;

    return 0;

__EXIT:
    if (_audio_pool != NULL)
    {
        mempool_delete(_audio_pool);
        _audio_pool = NULL;
    }

    OS_MutexDelete(&_mutex);

    return -1;
}

int audio_buffer_deinit(void)
{
    if (!_is_initialized)
    {
        LOG(LOG_LEVEL, "[%s] Audio buffer is not initialized\r\n", LOG_TAG);
        return -1;
    }

    audio_buffer_clear();

    if (_audio_pool != NULL)
    {
        mempool_delete(_audio_pool);
        _audio_pool = NULL;
    }

    if (OS_MutexDelete(&_mutex) != OS_OK)
    {
        LOG(LOG_LEVEL, "[%s] Failed to delete opus buffer mutex\r\n", LOG_TAG);
    }

    _is_initialized = false;

    return 0;
}

int audio_buffer_enqueue(const uint8_t *data, uint16_t size, uint8_t format)
{
    audio_list_t *block = NULL;

    assert(_audio_pool != NULL);
    assert(data != NULL);
    assert(size > 0);

    if (!_is_initialized) return -1;

    OS_MutexLock(&_mutex, OS_WAIT_FOREVER);

    block = (audio_list_t *)mempool_alloc(_audio_pool);
    if (block == NULL)
    {
        LOG(LOG_LEVEL, "[%s] Failed to allocate audio block\r\n", LOG_TAG);
        goto __EXIT;
    }

    if (size > AUDIO_DATA_MAX)
    {
        LOG(LOG_LEVEL, "[%s] Audio block size > %d, data chunked\r\n", LOG_TAG, size);
        size = AUDIO_DATA_MAX;
    }

    memcpy(block->data, data, size);
    block->size = size;
    block->format = format;
    list_insert_before(&_audio_head, &block->list);

__EXIT:
    OS_MutexUnlock(&_mutex);

    return 0;
}

uint8_t *audio_buffer_peek(uint16_t *size, uint8_t *format)
{
    audio_list_t *node = NULL;

    if (!_is_initialized) return NULL;

    if (list_isempty(&_audio_head))
    {
        return NULL;
    }

    node = (audio_list_t *)list_first_entry(&_audio_head, audio_list_t, list);

    if (NULL != size)
    {
        *size = node->size;
    }

    if (NULL != format)
    {
        *format = node->format;
    }

    return node->data;
}

int audio_buffer_dequeue(void)
{
    uint8_t *data = NULL;
    audio_list_t *node = NULL;

    if (!_is_initialized) return -1;

    data = audio_buffer_peek(NULL, NULL);
    if (data == NULL)
    {
        return -1;
    }

    node = list_entry(data, audio_list_t, data);

    OS_MutexLock(&_mutex, OS_WAIT_FOREVER);

    list_remove(&node->list);
    mempool_free(node);

    OS_MutexUnlock(&_mutex);

    return 0;
}

int audio_buffer_clear(void)
{
    audio_list_t *pos = NULL, *node = NULL;

    if (!_is_initialized) return -1;

    OS_MutexLock(&_mutex, OS_WAIT_FOREVER);

    list_for_each_entry_safe(pos, node, &_audio_head, list)
    {
        list_remove(&pos->list);
        mempool_free(pos);
    }

    OS_MutexUnlock(&_mutex);

    return 0;
}

int audio_buffer_block_cnt(void)
{
    int cnt = 0;

    OS_MutexLock(&_mutex, OS_WAIT_FOREVER);

    cnt = list_len(&_audio_head);

    OS_MutexUnlock(&_mutex);

    return cnt;
}

int audio_buffer_debug(void)
{
    if (_is_initialized)
    {
        LOG(LOG_LVL_INFO, "[ABUF] Audio buffer free: %ld total: %ld\r\n", _audio_pool->block_free_count, _audio_pool->block_total_count);
    }
    return 0;
}

int audio_buffer_is_empty(void)
{
    return list_isempty(&_audio_head);
}
