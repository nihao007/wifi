#ifndef __MEMPOOL_H
#define __MEMPOOL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/**
 * Base structure of Memory pool object
 */
typedef struct mempool
{
    void      *start_address;                     /**< memory pool start */
    uint32_t   size;                              /**< size of memory pool */

    uint32_t   block_size;                        /**< size of memory blocks */
    uint8_t   *block_list;                        /**< memory blocks list */

    uint32_t   block_total_count;                 /**< numbers of memory block */
    uint32_t   block_free_count;                  /**< numbers of free memory block */
    uint32_t   block_usage;                       /**< usage of memory block */
}
mempool_t;

/**
 * @brief Create a memory pool.
 *
 * This function creates a memory pool with a specified number of blocks and block size.
 *
 * @param block_count The number of blocks in the memory pool.
 * @param block_size The size of each block.
 * @return A pointer to the created memory pool object, or NULL on failure.
 */
mempool_t *mempool_create(uint32_t block_count, uint32_t block_size);

/**
 * @brief Delete a memory pool.
 *
 * This function deletes a memory pool and releases its memory.
 *
 * @param mp The memory pool object to delete.
 * @return SRF_SUCCESS on success.
 */
int mempool_delete(mempool_t *mp);

/**
 * @brief Allocate a block from the memory pool.
 *
 * This function allocates a block from the specified memory pool.
 *
 * @param mp The memory pool object.
 * @return A pointer to the allocated memory block, or NULL on failure.
 */
void *mempool_alloc(mempool_t *mp);

/**
 * @brief Free a memory block.
 *
 * This function releases a previously allocated memory block back to the memory pool.
 *
 * @param block The address of the memory block to be released.
 */
void mempool_free(void *block);

#ifdef __cplusplus
}
#endif

#endif /* __MEMPOOL_H */