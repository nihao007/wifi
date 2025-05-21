#include <ln_compiler.h>
#include <osal.h>
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"
#include "serial_async.h"
#include "serlink_protocol.h"
#include "serlink.h"

#define CONFIG_AUDIO_STREAM_IDLE_TIME   (200)

typedef enum serlink_command
{
    SLINK_CMD_QUERY                 = 0x01,
    SLINK_CMD_SET_DATA              = 0x02,
    SLINK_CMD_GET_CHKSUM            = 0x03,
    SLINK_CMD_SET_CLEAR             = 0x04,
}
slink_cmd_t;

typedef struct serlink_usr_frame
{
    uint8_t    cmd;
    uint8_t    payload[0];
}
slink_usr_frame_t;

static OS_Thread_t task_slink;
static OS_Queue_t  q_frame_rx;
static uint16_t chksum;

static void serlink_frame_rx_callback(slink_frame_t *frame)
{
    if (OS_OK != OS_QueueSend(&q_frame_rx, (const void *)&frame, 0))
    {
        LOG(LOG_LVL_ERROR, "[SLINK] SerialLink frame post failed\r\n");
    }
}

static void serlink_do_query(void)
{
    slink_usr_frame_t frame =
    {
        .cmd = SLINK_CMD_QUERY,
    };

    serlink_protocol_send_payload((uint8_t *)&frame, sizeof(frame));
}

static void serlink_do_set_data(slink_frame_t *frame)
{
    slink_usr_frame_t echo_frame =
    {
        .cmd = SLINK_CMD_SET_DATA,
    };

    for (int i = 1; i < frame->len; ++i)
    {
        chksum += frame->data[i];
    }

    serlink_protocol_send_payload((uint8_t *)&echo_frame, sizeof(echo_frame));
}

static void serlink_do_get_chksum(void)
{
    uint8_t frame_data[sizeof(slink_usr_frame_t) + 2] = {0};
    slink_usr_frame_t *frame = (slink_usr_frame_t *)frame_data;

    frame->cmd = SLINK_CMD_GET_CHKSUM,
    frame->payload[0] = chksum & 0xFF;
    frame->payload[1] = chksum >> 8;

    serlink_protocol_send_payload(frame_data, sizeof(frame_data));
}

static void serlink_do_set_clear(void)
{
    slink_usr_frame_t frame =
    {
        .cmd = SLINK_CMD_SET_CLEAR,
    };

    chksum = 0;

    serlink_protocol_send_payload((uint8_t *)&frame, sizeof(frame));
}

static void serlink_task_entry(void *arg)
{
    (void *)(arg);

    OS_Status status;
    slink_frame_t *frame;
    slink_usr_frame_t *usr_frame;

    LOG(LOG_LVL_INFO, "[SLINK] serlink_task_entry start\r\n");

    while (1)
    {
        frame = NULL;
        status = OS_QueueReceive(&q_frame_rx, (void *)&frame, OS_WAIT_FOREVER);
        if (OS_OK != status || NULL == frame)
        {
            continue;
        }

        usr_frame = (slink_usr_frame_t *)frame->data;

        switch (usr_frame->cmd)
        {
            case SLINK_CMD_QUERY:
            {
                serlink_do_query();
                break;
            }

            case SLINK_CMD_SET_DATA:
            {
                serlink_do_set_data(frame);
                break;
            }

            case SLINK_CMD_GET_CHKSUM:
            {
                serlink_do_get_chksum();
                LOG(LOG_LVL_INFO, "[APP] OS_GetFreeHeapSize: %d\r\n", OS_GetFreeHeapSize());
                break;
            }

            case SLINK_CMD_SET_CLEAR:
            {
                serlink_do_set_clear();
                break;
            }

            default:
                break;
        }

        OS_Free(frame);
    }

    OS_ThreadDelete(&task_slink);
}

int serlink_init(void)
{
    serlink_protocol_init(serlink_frame_rx_callback);

    LN_ASSERT(OS_OK == OS_QueueCreate(&q_frame_rx,  16, sizeof(slink_frame_t *)));

    LN_ASSERT(OS_OK == OS_ThreadCreate(&task_slink
                , "slink"
                , serlink_task_entry
                , NULL
                , OS_PRIORITY_NORMAL
                , 4*1024)
    );

    LOG(LOG_LVL_INFO, "[SLINK] serlink_init done\r\n");

    return 0;
}
