#include <osal.h>
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"
#include "utils/ringbuffer/ringbuffer.h"
#include "serial_async.h"
#include "smartbot_protocol.h"
#include "smartbot.h"

typedef struct sbot_serial_blob
{
    uint8_t *data;
    uint16_t size;
}
sbot_serial_blob_t;

static OS_Thread_t task_proto_rx;
static OS_Queue_t  q_serial_rx;
static ringbuffer_t rfifo_serial_rx;
static uint8_t fifo_serial_buf[SMARTBOT_FRAME_SIZE_MAX * 2] = {0};
static sbot_frame_rx_callback_t sbot_frame_rx_cb;

static OS_Thread_t task_proto_tx;
static OS_Queue_t q_frame_tx;

static void serial_rx_callback(uint8_t *data, uint16_t size)
{
    OS_Status status;
    sbot_serial_blob_t blob;

    blob.data = data;
    blob.size = size;

    status = OS_QueueSend(&q_serial_rx, (const void *)&blob, 0);
    if (OS_OK != status)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] Serial rx post failed.\r\n");
    }
}

static inline int smartbot_protocol_head_check(sbot_frame_t *frame)
{
    LN_ASSERT(NULL != frame);

    SMARTBOT_VERIFY(frame->head    == smartbot_be2le_u16(SMARTBOT_FRAME_HEAD), -1);
    SMARTBOT_VERIFY(frame->version == SMARTBOT_FRAME_VER_RESP, -2);
    SMARTBOT_VERIFY(frame->cmd     == SMARTBOT_FRAME_CMD, -3);

    return 0;
}

static inline int smartbot_proto_validate(sbot_frame_t * frame)
{
    uint8_t chksum_calc = smartbot_protocol_calc_checksum(frame);
    uint8_t chksum_recv = ((uint8_t *)frame)[SMARTBOT_FRAME_SIZE(frame->length)];

    if (chksum_calc != chksum_recv)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] SmartBot checksum failed [%02X:%02X], drop the frame\r\n", chksum_recv, chksum_calc);
        for (unsigned int i = 0; i < SMARTBOT_FRAME_SIZE(frame->length) + sizeof(sbot_chksum_t); ++i)
        {
            LOG(LOG_LVL_ERROR, "%02X ", ((uint8_t *)frame)[i]);
        }
        LOG(LOG_LVL_ERROR, "\r\n");
        return -1;
    }

    return 0;
}

static void smartbot_proto_process(void)
{
    static uint16_t wait_len = 0;
    static uint8_t cache[SMARTBOT_FRAME_SIZE_MAX] = {0};
    static uint8_t *viewer = NULL;
    int rx_fifo_len = 0;
    uint8_t tmp;

    static enum smartbot_protocol_process_state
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
                uint16_t payload_len;

                wait_len = sizeof(sbot_frame_t);
                if (rx_fifo_len < wait_len)
                {
                    return;
                }

                viewer = RB_PTR_RD(&rfifo_serial_rx);
                if (*viewer != (SMARTBOT_FRAME_HEAD >> 8U))
                {
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                ringbuffer_copy(&rfifo_serial_rx, cache, viewer, sizeof(sbot_frame_t));

                ret = smartbot_protocol_head_check((sbot_frame_t *)cache);
                if (ret)
                {
                    LOG(LOG_LVL_ERROR, "[SBOT] Serial frame head check failed. %d\r\n", ret);
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                payload_len = smartbot_be2le_u16(((sbot_frame_t *)cache)->length);
                if (payload_len > (ringbuffer_get_size(&rfifo_serial_rx) - sizeof(sbot_frame_t)))
                {
                    LOG(LOG_LVL_ERROR, "[SBOT] Serial frame length invalid.\r\n");
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                ringbuffer_pointer_shift(&rfifo_serial_rx, &(viewer), wait_len);
                wait_len += (payload_len + sizeof(sbot_chksum_t));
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

                payload_len = smartbot_be2le_u16(((sbot_frame_t *)cache)->length);

                ringbuffer_copy(&rfifo_serial_rx
                    , (void *)(cache + sizeof(sbot_frame_t))
                    , viewer
                    , MIN((SMARTBOT_FRAME_SIZE_MAX - sizeof(sbot_frame_t)), payload_len + sizeof(sbot_chksum_t))
                );

                state = PROTO_STATE_SEARCH;

                if (smartbot_proto_validate((sbot_frame_t *)(cache)))
                {
                    LOG(LOG_LVL_ERROR, "[SBOT] Serial frame checksum valid failed.\r\n");
                    ringbuffer_getchar(&rfifo_serial_rx, &tmp);
                    break;
                }

                if (sbot_frame_rx_cb)
                {
                    int total_size = payload_len + sizeof(sbot_chksum_t) + sizeof(sbot_frame_t);
                    sbot_frame_t *frame = (sbot_frame_t *)OS_Malloc(total_size);
                    if (NULL != frame)
                    {
                        memcpy((void *)frame, cache, total_size);
                        sbot_frame_rx_cb(frame);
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

static void smartbot_proto_rx_task_entry(void *arg)
{
    (void)(arg);

    OS_Status status;
    sbot_serial_blob_t blob;
    int wrsize;

    ringbuffer_init(&rfifo_serial_rx, fifo_serial_buf, sizeof(fifo_serial_buf));
    uart_aysnc_init(serial_rx_callback);

    while (1)
    {
        status = OS_QueueReceive(&q_serial_rx, (void *)&blob, OS_WAIT_FOREVER);
        if (OS_OK != status || NULL == blob.data || 0 == blob.size)
        {
            continue;
        }

        wrsize = ringbuffer_put(&rfifo_serial_rx, blob.data, blob.size);
        if (wrsize != blob.size)
        {
            LOG(LOG_LVL_ERROR, "[SBOT] Serial fifo write failed {%d/%d}\r\n", wrsize, blob.size);
        }

        smartbot_proto_process();
    }

    OS_ThreadDelete(&task_proto_rx);
}

static void smartbot_proto_tx_task_entry(void *arg)
{
    (void)(arg);

    OS_Status status;

    while (1)
    {
        sbot_frame_t *frame = NULL;

        status = OS_QueueReceive(&q_frame_tx, (void *)&frame, OS_WAIT_FOREVER);
        if (OS_OK != status || NULL == frame)
        {
            continue;
        }

        uart_sync_write((uint8_t *)frame, SMARTBOT_FRAME_SIZE(frame->length) + sizeof(sbot_chksum_t));

        OS_Free(frame);
    }

    OS_ThreadDelete(&task_proto_tx);
}

int smartbot_protocol_init(sbot_frame_rx_callback_t rx_cb)
{
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_serial_rx, 32, sizeof(sbot_serial_blob_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_tx, 8, sizeof(sbot_frame_t *)));

    sbot_frame_rx_cb = rx_cb;

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_proto_rx
                , "proto_rx"
                , smartbot_proto_rx_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 1*1024)
    );

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_proto_tx
                , "proto_tx"
                , smartbot_proto_tx_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 1*1024)
    );

    LOG(LOG_LVL_INFO, "[SBOT] smartbot_protocol_init done\r\n");

    return 0;
}

int smartbot_protocol_send_frame(sbot_frame_t *frame)
{
    OS_Status status;

    status = OS_QueueSend(&q_frame_tx, (const void *)&frame, 0);
    if (OS_OK != status)
    {
        LOG(LOG_LVL_ERROR, "[SBOT] Frame tx push failed.\r\n");
        return -1;
    }
    return 0;
}

int smartbot_protocol_send_payload(uint8_t *data, uint16_t size)
{
    sbot_frame_t *frame;
    uint8_t checksum;
    int _total_size = sizeof(sbot_frame_t) + size + sizeof(sbot_chksum_t);

    frame = (sbot_frame_t *)OS_Malloc(_total_size);

    if (NULL == frame)
    {
        goto __EXIT;
    }

    frame->head     = smartbot_le2be_u16(SMARTBOT_FRAME_HEAD);
    frame->version  = SMARTBOT_FRAME_VER_REQ;
    frame->cmd      = SMARTBOT_FRAME_CMD,
    frame->length   = smartbot_le2be_u16(size);

    if (NULL != data)
    {
        memcpy(frame->data, data, size);
    }

    checksum = smartbot_protocol_calc_checksum(frame);
    smartbot_protocol_update_checksum(frame, checksum);

    return smartbot_protocol_send_frame(frame);

__EXIT:
    return -1;
}

uint8_t smartbot_protocol_calc_checksum(sbot_frame_t *frame)
{
    uint8_t *data;
    uint8_t checksum = 0;

    LN_ASSERT(NULL != frame);

    data = (uint8_t *)frame;

    for (unsigned int i = 0; i < SMARTBOT_FRAME_SIZE(frame->length); ++i)
    {
        checksum += data[i];
    }

    return checksum;
}

int smartbot_protocol_update_checksum(sbot_frame_t *frame, uint8_t checksum)
{
    LN_ASSERT(NULL != frame);

    *(frame->data + smartbot_be2le_u16(frame->length)) = checksum;

    return 0;
}
