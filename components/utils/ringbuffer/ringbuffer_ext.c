/**
 * ringbuffer extend
 */

#include <assert.h>
#include <string.h>
#include <stddef.h>
#include <utils/ringbuffer/ringbuffer.h>

uint32_t ringbuffer_copy(ringbuffer_t *rb, uint8_t *dest, uint8_t *src, uint32_t size)
{
    uint8_t *end;

    assert(NULL != rb);
    assert(NULL != dest);
    assert(NULL != src);

    if (src < RB_PTR_BASE(rb) || src >= RB_PTR_END(rb))
    {
        return 0;
    }

    size = MIN(size, rb->buffer_size);
    end = src + size;

    if (end >= RB_PTR_END(rb))
    {
        int c2end = RB_PTR_END(rb) - src;
        memcpy(dest, src, c2end);
        memcpy(dest + c2end, RB_PTR_BASE(rb), size - c2end);
    }
    else
    {
        memcpy(dest, src, size);
    }

    return size;
}

void ringbuffer_pointer_shift(ringbuffer_t *rb, uint8_t **pointer, uint32_t offset)
{
    uint8_t *tmp;

    assert(NULL != rb);
    assert(NULL != pointer);

    tmp = *pointer + offset;

    /* (data)----(r)----(w)----(end) */
    if (RB_PTR_RD(rb) <= RB_PTR_WR(rb))
    {
        *pointer = MIN(tmp, RB_PTR_WR(rb));
    }
    /* (data)----(w)----(r)----(end) */
    else
    {
        if (tmp >= RB_PTR_END(rb))
        {
            tmp = RB_PTR_BASE(rb) + (tmp - RB_PTR_END(rb));
            *pointer = MIN(tmp, RB_PTR_WR(rb));
        }
        else
        {
            *pointer = tmp;
        }
    }
}

uint32_t ringbuffer_drop(ringbuffer_t *rb, uint32_t length)
{
    uint32_t size;

    assert(rb != NULL);

    /* whether has enough data  */
    size = ringbuffer_data_len(rb);

    /* no data */
    if (size == 0)
        return 0;

    /* less data */
    if (size < length)
        length = size;

    if (rb->buffer_size - rb->read_index > length)
    {
        /* this should not cause overflow because there is enough space for
         * length of data in current mirror */
        rb->read_index += length;

        return length;
    }

    /* we are going into the other side of the mirror */
    rb->read_mirror = ~rb->read_mirror;
    rb->read_index = length - (rb->buffer_size - rb->read_index);

    return length;
}
