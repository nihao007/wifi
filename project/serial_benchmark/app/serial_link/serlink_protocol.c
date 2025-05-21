#include <osal.h>
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"
#include "utils/ringbuffer/ringbuffer.h"
#include "serial_async.h"
#include "serlink_protocol.h"
#include "serlink.h"

typedef struct slink_serial_blob
{
    uint8_t *data;
    uint16_t size;
}
slink_serial_blob_t;

static OS_Thread_t task_proto_rx;
static OS_Semaphore_t sem_serial_rx;
static ringbuffer_t rfifo_serial_rx;
static uint8_t fifo_serial_buf[SERLINK_FRAME_SIZE_MAX * 4] = {0};
static slink_frame_rx_callback_t slink_frame_rx_cb;

static OS_Thread_t task_proto_tx;
static OS_Queue_t q_frame_tx;

static void serial_rx_callback(uint8_t *data, uint16_t size)
{
    int wrsize = 0;

    wrsize = ringbuffer_put(&rfifo_serial_rx, data, size);
    if (wrsize != size)
    {
        LOG(LOG_LVL_ERROR, "[SLINK] Serial fifo write failed {%d|%d}.\r\n", size, wrsize);
    }

    OS_SemaphoreRelease(&sem_serial_rx);
}

static inline int serlink_proto_validate(slink_frame_t * frame)
{
    uint8_t chksum_calc = serlink_protocol_calc_checksum(frame);
    uint8_t chksum_recv = ((uint8_t *)frame)[SERLINK_FRAME_SIZE(frame->len)];

    if (chksum_calc != chksum_recv)
    {
        LOG(LOG_LVL_ERROR, "[SLINK] checksum failed [%02X:%02X], drop the frame\r\n", chksum_recv, chksum_calc);
        for (int i = 0; i < SERLINK_FRAME_SIZE(frame->len) + sizeof(slink_chksum_t); ++i)
        {
            LOG(LOG_LVL_ERROR, "%02X ", ((uint8_t *)frame)[i]);
        }
        LOG(LOG_LVL_ERROR, "\r\n");
        return -1;
    }

    return 0;
}

static void serlink_proto_process(void)
{
    static uint16_t wait_len = 0;
    static uint8_t cache[SERLINK_FRAME_SIZE_MAX] = {0};
    static uint8_t *viewer = NULL;
    int rx_fifo_len = 0;
    uint8_t tmp;

    static enum serlink_protocol_process_state
    {
        PROTO_STATE_SEARCH,
        PROTO_STATE_VALIDATE,
    }
    state = PROTO_STATE_SEARCH;

    rx_fifo_len = ringbuffer_data_len(&rfifo_serial_rx);

    while (rx_fifo_len)
    {
        switch (state)
        {
            case PROTO_STATE_SEARCH:
            {
                int ret;

                wait_len = sizeof(slink_frame_t);
                if (rx_fifo_len < wait_len)
                {
                    return;
                }

                viewer = RB_PTR_RD(&rfifo_serial_rx);
                if (*viewer != SERLINK_FRAME_MAGIC)
                {
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                ringbuffer_copy(&rfifo_serial_rx, cache, viewer, sizeof(slink_frame_t));

                if ((((slink_frame_t *)cache)->len | ((slink_frame_t *)cache)->len_inv) != 0xFF)
                {
                    LOG(LOG_LVL_ERROR, "[SLINK] Serial frame length invalid %02X|%02X.\r\n", ((slink_frame_t *)cache)->len, ((slink_frame_t *)cache)->len_inv);
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                ringbuffer_pointer_shift(&rfifo_serial_rx, &(viewer), wait_len);
                wait_len += (((slink_frame_t *)cache)->len + sizeof(slink_chksum_t));
                state = PROTO_STATE_VALIDATE;
            }
            break;

            case PROTO_STATE_VALIDATE:
            {
                uint16_t payload_len;

                if (rx_fifo_len < wait_len)
                {
                    return;
                }

                payload_len = ((slink_frame_t *)cache)->len;

                ringbuffer_copy(&rfifo_serial_rx
                    , (void *)(cache + sizeof(slink_frame_t))
                    , viewer
                    , MIN((SERLINK_FRAME_SIZE_MAX - sizeof(slink_frame_t)), payload_len + sizeof(slink_chksum_t))
                );

                state = PROTO_STATE_SEARCH;

                if (serlink_proto_validate((slink_frame_t *)(cache)))
                {
                    LOG(LOG_LVL_ERROR, "[SLINK] Serial frame checksum valid failed.\r\n");
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                if (slink_frame_rx_cb)
                {
                    int total_size = payload_len + sizeof(slink_chksum_t) + sizeof(slink_frame_t);
                    slink_frame_t *frame = (slink_frame_t *)OS_Malloc(total_size);
                    if (NULL != frame)
                    {
                        memcpy((void *)frame, cache, total_size);
                        slink_frame_rx_cb(frame);
                    }
                }

                ringbuffer_drop(&rfifo_serial_rx, wait_len);
            }
            break;

            default:
                state = PROTO_STATE_SEARCH;
                break;
        }

        rx_fifo_len = ringbuffer_data_len(&rfifo_serial_rx);
    }
}

static void serlink_proto_rx_task_entry(void *arg)
{
    OS_Status status;
    slink_frame_t *frame;

    while (1)
    {
        status = OS_SemaphoreWait(&sem_serial_rx, OS_WAIT_FOREVER);
        if (OS_OK != status)
        {
            continue;
        }

        serlink_proto_process();
    }

    OS_ThreadDelete(&task_proto_rx);
}

static void serlink_proto_tx_task_entry(void *arg)
{
    OS_Status status;

    while (1)
    {
        slink_frame_t *frame = NULL;

        status = OS_QueueReceive(&q_frame_tx, (void *)&frame, OS_WAIT_FOREVER);
        if (OS_OK != status)
        {
            continue;
        }

        if (NULL == frame)
        {
            continue;
        }

        uart_sync_write((uint8_t *)frame, SERLINK_FRAME_SIZE(frame->len) + sizeof(slink_chksum_t));

        OS_Free(frame);
    }

    OS_ThreadDelete(&task_proto_tx);
}

int serlink_protocol_init(slink_frame_rx_callback_t rx_cb)
{
    uart_aysnc_init(serial_rx_callback);

    ringbuffer_init(&rfifo_serial_rx, fifo_serial_buf, sizeof(fifo_serial_buf));

    slink_frame_rx_cb = rx_cb;

    LN_ASSERT(OS_OK == OS_SemaphoreCreate(&sem_serial_rx, 0, 16));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_tx,  8, sizeof(slink_frame_t *)));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_proto_rx
                , "proto_rx"
                , serlink_proto_rx_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 1*1024)
    );

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_proto_tx
                , "proto_tx"
                , serlink_proto_tx_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 1*1024)
    );

    LOG(LOG_LVL_INFO, "[SLINK] serlink_protocol_init done\r\n");

    return 0;
}

int serlink_protocol_send_frame(slink_frame_t *frame)
{
    return OS_QueueSend(&q_frame_tx, (const void *)&frame, 0);
}

int serlink_protocol_send_payload(uint8_t *data, uint16_t size)
{
    slink_frame_t *frame;
    uint8_t checksum;
    int _total_size = sizeof(slink_frame_t) + size + sizeof(slink_chksum_t);

    frame = (slink_frame_t *)OS_Malloc(_total_size);

    if (NULL == frame)
    {
        goto __EXIT;
    }

    frame->magic    = SERLINK_FRAME_MAGIC;
    frame->len      = size;
    frame->len_inv  = ~size;

    if (NULL != data)
    {
        memcpy(frame->data, data, size);
    }

    checksum = serlink_protocol_calc_checksum(frame);
    serlink_protocol_update_checksum(frame, checksum);

    return serlink_protocol_send_frame(frame);

__EXIT:
    return -1;
}

uint8_t serlink_protocol_calc_checksum(slink_frame_t *frame)
{
    uint8_t *data;
    uint8_t checksum = 0;

    LN_ASSERT(NULL != frame);

    data = (uint8_t *)frame;

    for (int i = 0; i < SERLINK_FRAME_SIZE(frame->len); ++i)
    {
        checksum += data[i];
    }

    return checksum;
}

int serlink_protocol_update_checksum(slink_frame_t *frame, uint8_t checksum)
{
    LN_ASSERT(NULL != frame);

    *(frame->data + frame->len) = checksum;

    return 0;
}
