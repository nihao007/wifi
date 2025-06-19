/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2021-08-14     Jackistang   add comments for function interface.
 */
#ifndef __RINGBUFFER_H__
#define __RINGBUFFER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <inttypes.h>
#include <assert.h>

#define MIN(X, Y) \
    ({ typeof (X) __x = (X), __y = (Y); \
     (__x < __y) ? __x : __y; })

#define ROUND_DOWN(a, b)  ((a) & ~((b) - 1))

/* ring buffer */
typedef struct
{
    uint8_t *buffer_ptr;
    /* use the msb of the {read,write}_index as mirror bit. You can see this as
     * if the buffer adds a virtual mirror and the pointers point either to the
     * normal or to the mirrored buffer. If the write_index has the same value
     * with the read_index, but in a different mirror, the buffer is full.
     * While if the write_index and the read_index are the same and within the
     * same mirror, the buffer is empty. The ASCII art of the ringbuffer is:
     *
     *          mirror = 0                    mirror = 1
     * +---+---+---+---+---+---+---+|+~~~+~~~+~~~+~~~+~~~+~~~+~~~+
     * | 0 | 1 | 2 | 3 | 4 | 5 | 6 ||| 0 | 1 | 2 | 3 | 4 | 5 | 6 | Full
     * +---+---+---+---+---+---+---+|+~~~+~~~+~~~+~~~+~~~+~~~+~~~+
     *  read_idx-^                   write_idx-^
     *
     * +---+---+---+---+---+---+---+|+~~~+~~~+~~~+~~~+~~~+~~~+~~~+
     * | 0 | 1 | 2 | 3 | 4 | 5 | 6 ||| 0 | 1 | 2 | 3 | 4 | 5 | 6 | Empty
     * +---+---+---+---+---+---+---+|+~~~+~~~+~~~+~~~+~~~+~~~+~~~+
     * read_idx-^ ^-write_idx
     */

    uint32_t read_mirror : 1;
    uint32_t read_index : 31;
    uint32_t write_mirror : 1;
    uint32_t write_index : 31;
    /* as we use msb of index as mirror bit, the size should be signed and
     * could only be positive. */
    int32_t buffer_size;
}ringbuffer_t;

/**
 * has no thread wait or resume feature.
 */
void ringbuffer_init(ringbuffer_t *rb, uint8_t *pool, uint32_t size);
void ringbuffer_reset(ringbuffer_t *rb);
size_t ringbuffer_put(ringbuffer_t *rb, const uint8_t *ptr, uint32_t length);
size_t ringbuffer_put_force(ringbuffer_t *rb, const uint8_t *ptr, uint32_t length);
size_t ringbuffer_putchar(ringbuffer_t *rb, const uint8_t ch);
size_t ringbuffer_putchar_force(ringbuffer_t *rb, const uint8_t ch);
size_t ringbuffer_get(ringbuffer_t *rb, uint8_t *ptr, uint32_t length);
size_t ringbuffer_peek(ringbuffer_t *rb, uint8_t **ptr);
size_t ringbuffer_getchar(ringbuffer_t *rb, uint8_t *ch);
size_t ringbuffer_data_len(ringbuffer_t *rb);

/**
 * ringbuffer extend
 */
#define RB_PTR_BASE(rb)     ((rb)->buffer_ptr)
#define RB_PTR_END(rb)      ((rb)->buffer_ptr + (rb)->buffer_size)
#define RB_PTR_RD(rb)       ((rb)->buffer_ptr + (rb)->read_index)
#define RB_PTR_WR(rb)       ((rb)->buffer_ptr + (rb)->write_index)

uint32_t ringbuffer_copy(ringbuffer_t *rb, uint8_t *dest, uint8_t *src, uint32_t size);
void ringbuffer_pointer_shift(ringbuffer_t *rb, uint8_t **pointer, uint32_t offset);
uint32_t ringbuffer_drop(ringbuffer_t *rb, uint32_t length);

/**
 * @brief Get the buffer size of the ring buffer object.
 *
 * @param rb        A pointer to the ring buffer object.
 *
 * @return  Buffer size.
 */
static inline uint32_t ringbuffer_get_size(ringbuffer_t *rb)
{
    assert(rb != NULL);
    return rb->buffer_size;
}

/** return the size of empty space in rb */
#define ringbuffer_space_len(rb) ((rb)->buffer_size - ringbuffer_data_len(rb))


#ifdef __cplusplus
}
#endif

#endif
