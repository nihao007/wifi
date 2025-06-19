#include <stddef.h>
#include <stdlib.h>
#include <assert.h>
#include <osal.h>
#include <ln_utils.h>
#include "mempool.h"

/**
 * @def _ALIGN(size, align)
 * Return the most contiguous size aligned at specified width. _ALIGN(13, 4)
 * would return 16.
 */
#define _ALIGN(size, align)           (((size) + (align) - 1) & ~((align) - 1))

/**
 * This function will create a mempool object and allocate the memory pool from
 * heap.
 *
 * @param name the name of memory pool
 * @param block_count the count of blocks in memory pool
 * @param block_size the size for each block
 *
 * @return the created mempool object
 */
mempool_t *mempool_create(uint32_t block_count, uint32_t block_size)
{
    uint8_t *block_ptr;
    mempool_t *mp;
    register uint32_t offset;

    /* parameter check */
    assert(block_count > 0 && block_size > 0);

    /* allocate object */
    mp = (mempool_t *)OS_Malloc(sizeof(mempool_t));
    /* allocate object failed */
    if (mp == NULL)
        return NULL;

    /* initialize memory pool */
    block_size     = _ALIGN(block_size, 4);
    mp->block_size = block_size;
    mp->size       = (block_size + sizeof(uint8_t *)) * block_count;

    /* allocate memory */
    mp->start_address = OS_Malloc(mp->size);
    if (mp->start_address == NULL)
    {
        /* no memory, delete memory pool object */
        OS_Free(mp);

        return NULL;
    }

    mp->block_total_count = block_count;
    mp->block_free_count  = mp->block_total_count;
    mp->block_usage       = 0;

    /* initialize free block list */
    block_ptr = (uint8_t *)mp->start_address;
    for (offset = 0; offset < mp->block_total_count; offset ++)
    {
        *(uint8_t **)(block_ptr + offset * (block_size + sizeof(uint8_t *)))
            = block_ptr + (offset + 1) * (block_size + sizeof(uint8_t *));
    }

    *(uint8_t **)(block_ptr + (offset - 1) * (block_size + sizeof(uint8_t *)))
        = NULL;

    mp->block_list = block_ptr;

    return mp;
}

/**
 * This function will delete a memory pool and release the object memory.
 *
 * @param mp the memory pool object
 *
 * @return 0 on success, -1 on failure
 */
int mempool_delete(mempool_t *mp)
{
    /* parameter check */
    assert(mp != NULL);

    /* release allocated room */
    OS_Free(mp->start_address);

    /* detach object */
    OS_Free(mp);

    return 0;
}

/**
 * This function will allocate a block from memory pool
 *
 * @param mp the memory pool object
 * @param time the waiting time
 *
 * @return the allocated memory block or RT_NULL on allocated failed
 */
void *mempool_alloc(mempool_t *mp)
{
    uint8_t *block_ptr;

    /* parameter check */
    assert(mp != NULL);

    if (mp->block_free_count == 0)
    {
        return NULL;
    }

    /* memory block is available. decrease the free block counter */
    mp->block_free_count--;
    mp->block_usage = MAX(mp->block_total_count - mp->block_free_count, mp->block_usage);

    /* get block from block list */
    block_ptr = mp->block_list;
    assert(block_ptr != NULL);

    /* Setup the next free node. */
    mp->block_list = *(uint8_t **)block_ptr;

    /* point to memory pool */
    *(uint8_t **)block_ptr = (uint8_t *)mp;

    return (uint8_t *)(block_ptr + sizeof(uint8_t *));
}

/**
 * This function will release a memory block
 *
 * @param block the address of memory block to be released
 */
void mempool_free(void *block)
{
    uint8_t **block_ptr;
    mempool_t *mp;

    /* parameter check */
    if (block == NULL) return;

    /* get the control block of pool which the block belongs to */
    block_ptr = (uint8_t **)((uint8_t *)block - sizeof(uint8_t *));
    mp        = (mempool_t *)*block_ptr;

    /* increase the free block count */
    mp->block_free_count ++;

    /* link the block into the block list */
    *block_ptr = mp->block_list;
    mp->block_list = (uint8_t *)block_ptr;
}
