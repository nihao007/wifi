#include <stdbool.h>
#include "osal/osal.h"
#include <utils/list.h>
#include <utils/mempool/mempool.h>
#include <utils/debug/ln_assert.h>
#include "coapi_logger.h"
#include "coapi_dev_basic.h"
#include "cos_adapter_record.h"
#include "cos_cfg_autoconfig.h"

#define CONFIG_MP_MAX_NUM   (32)

typedef enum rec_type
{
    REC_FIN,
    REC_AUDIO,
}
rec_type_t;

typedef struct rec_node
{
    rec_type_t  type;
    list_t      list;
    uint8_t     data[OPUS_FRAME_SIZE];
}
rec_node_t;

static bool         rec_inited;
static list_t       rec_list_head = LIST_OBJECT_INIT(rec_list_head);
static mempool_t   *rec_mp;
static OS_Mutex_t   rec_lock;

static inline void _remove_node(rec_node_t *node)
{
    OS_MutexLock(&rec_lock, OS_WAIT_FOREVER);
    list_remove(&node->list);
    mempool_free((void *)node);
    OS_MutexUnlock(&rec_lock);
}

int cos_adapter_record_init(void)
{
    if (!rec_inited)
    {
        rec_inited = true;
        rec_mp = mempool_create(CONFIG_MP_MAX_NUM, sizeof(rec_node_t));
        LN_ASSERT(OS_OK == OS_MutexCreate(&rec_lock));
    }
    return 0;
}

void cos_adapter_record_exit(void)
{
    return;
}

int cos_adapter_record_rec_data_read(void *data, unsigned int len)
{
    uint32_t tick_start = OS_GetTicks(), tick_end = tick_start + OS_SecsToTicks(1);
    unsigned int read_len = 0;
    rec_node_t *node = NULL;

    LN_ASSERT(data);

    memset(data, 0, len);

    while (OS_GetTicks() < tick_end && read_len < len)
    {
        if (list_isempty(&rec_list_head))
        {
            co_msleep(40);
            continue;
        }

        OS_MutexLock(&rec_lock, OS_WAIT_FOREVER);
        node = list_first_entry(&rec_list_head, rec_node_t, list);
        OS_MutexUnlock(&rec_lock);

        switch (node->type)
        {
            case REC_AUDIO:
                // xdebug("Successfully get %d bytes", sizeof(node->data));
                memcpy(data + read_len, node->data, sizeof(node->data));
                read_len += sizeof(node->data);
                _remove_node(node);
                break;
            case REC_FIN:
                /* only fin node in the list, remove fin and exit */
                if (!read_len)
                {
                    _remove_node(node);
                    goto __EXIT;
                }
                break;
            default:
                xerror("Node type not supported: %d", node->type);
                break;
        }
    }

    /* data not enough, do zero padding, remain the fin node in the list */
    if (read_len > 0) read_len = len;

__EXIT:
    xdebug("Successfully read %d bytes of data", read_len);

    return read_len;
}

int cos_adapter_record_to_file(void)
{
    return 0;
}

int cos_adapter_record_rec_data_write(void *data,  unsigned int len)
{
    int wrsz = -1;

    LN_ASSERT(rec_mp);
    LN_ASSERT(OS_MutexIsValid(&rec_lock));

    OS_MutexLock(&rec_lock, OS_WAIT_FOREVER);
    rec_node_t *block = (rec_node_t *)mempool_alloc(rec_mp);
    if (block)
    {
        if (data)
        {
            wrsz = len > OPUS_FRAME_SIZE ? OPUS_FRAME_SIZE : len;
            memcpy(block->data, data, wrsz);
            // xdebug("Successfully push %d bytes", wrsz);
            block->type = REC_AUDIO;
        }
        else
        {
            xdebug("Successfully push fin");
            block->type = REC_FIN;
        }
        list_insert_before(&rec_list_head, &block->list);
    }
    OS_MutexUnlock(&rec_lock);

    if (data) OS_Free((void *)data);

    return wrsz;
}
