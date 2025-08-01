#include "coapi_pf_ext.h"
#include "coapi_dev_basic.h"
#include "coapi_dev_thread.h"
#include "coapi_stream.h"
#include "coapi_logger.h"

#include "cos_cfg_autoconfig.h"
#include "cos_record.h"
#include "cos_speech.h"
#include "cos_plush_toy_app.h"
#include "cos_adapter_record.h"

#define COS_RECORDER_REC_DATA_TMP_SIZE ((OPUS_FRAME_SIZE * OPUS_FREAME_NUM) + OPUS_FREAME_NUM + 1)

static volatile unsigned char stop_flag = 0;

static co_sem_t * cos_recorder_task_run_sem = NULL;
static volatile unsigned char rec_quit_flag = 1;
static co_thread_t* recorder_thread = NULL;
static void (*_on_transmit_done)(bool succ) = NULL;

/*
 * 功能：录音数据帧重排
 * 注意：rec_data_byte 必须是 OPUS_FRAME_SIZE 的整数倍，且 ≤ (OPUS_FRAME_SIZE * OPUS_FREAME_NUM)
 */
static void rec_data_reorder(unsigned char *rec_data, unsigned int rec_data_byte)
{
    unsigned int frame_cnt = 0;

    if (rec_data_byte == 0 
        || rec_data_byte % OPUS_FRAME_SIZE != 0 
        || rec_data_byte > OPUS_FRAME_SIZE * OPUS_FREAME_NUM) {
        xerror("arg err");
        return;
    }

    frame_cnt = rec_data_byte / OPUS_FRAME_SIZE;

    co_memcpy(rec_data + frame_cnt, rec_data, rec_data_byte);
		for (unsigned int idx = 0; idx < frame_cnt; ++idx) {
        unsigned int dest = idx * (OPUS_FRAME_SIZE + 1);
        unsigned int src  = frame_cnt + idx * OPUS_FRAME_SIZE;

        rec_data[dest] = OPUS_FRAME_SIZE;
        co_memcpy(rec_data + dest + 1, rec_data + src, OPUS_FRAME_SIZE);
    }

    return;
}


static void* cos_recorder_task(void *arg __attribute__((unused)))
{
    int ret = 0;
    int readbyte = 0;
    cap_feed_cb cap_cb = (cap_feed_cb)arg;

    char* rec_data_tmp = NULL;

    if(NULL != cos_recorder_task_run_sem) {
        co_sem_post(cos_recorder_task_run_sem);
    }

    rec_data_tmp = co_malloc(sizeof(char) * (COS_RECORDER_REC_DATA_TMP_SIZE + 128 ));
    if(NULL == rec_data_tmp) {
        xdebug("rec_data_tmp calloc err");
        if(NULL != cos_recorder_task_run_sem) {
            co_sem_destroy(&cos_recorder_task_run_sem);
            cos_recorder_task_run_sem = NULL;
        }
        goto _exit;
    }

    if (0 != cos_adapter_record_init()) {
        xdebug("dev recorder init err");
        co_free(rec_data_tmp);
        if(NULL != cos_recorder_task_run_sem) {
            co_sem_destroy(&cos_recorder_task_run_sem);
            cos_recorder_task_run_sem = NULL;
        }
        goto _exit;
    }
    
    rec_quit_flag = 0;
    stop_flag = 0;
    while (1) {
        co_memset(rec_data_tmp, 0, COS_RECORDER_REC_DATA_TMP_SIZE);

        readbyte = cos_adapter_record_rec_data_read(rec_data_tmp, (OPUS_FRAME_SIZE * OPUS_FREAME_NUM));
        // xdebug("readByte:%d", readbyte);
        if (readbyte == 0) {
            xdebug("read file err");
            co_memset(rec_data_tmp, 0, COS_RECORDER_REC_DATA_TMP_SIZE);
            cap_cb(rec_data_tmp, COS_RECORDER_REC_DATA_TMP_SIZE, 1);
            break;
        } else {
            // 重排
            rec_data_reorder((unsigned char *)rec_data_tmp, readbyte);
            //x_hex_arr(rec_data_tmp, readbyte);
            readbyte = (OPUS_FRAME_SIZE * OPUS_FREAME_NUM) + OPUS_FREAME_NUM;
            ret = cap_cb(rec_data_tmp, readbyte, 0);
            if (_on_transmit_done) _on_transmit_done(ret != -1);
            extern int cos_link_status(void);
            if (stop_flag == 1 || ret == VAD_STOP || -1 == ret || (cos_link_status() != 2)) {
                co_memset(rec_data_tmp, 0, COS_RECORDER_REC_DATA_TMP_SIZE);
                cap_cb(rec_data_tmp, COS_RECORDER_REC_DATA_TMP_SIZE, 1);
                break;
            }
        }
        co_msleep(20);
    }

    xdebug("call cos_adapter_record_exit()");

    cos_adapter_record_exit();
    co_free(rec_data_tmp);
	rec_quit_flag = 1;

    if(NULL != cos_recorder_task_run_sem) {
        co_sem_destroy(&cos_recorder_task_run_sem);
        cos_recorder_task_run_sem = NULL;
    }

_exit:
    co_thread_destroy(&recorder_thread);

    xdebug("call cos_adapter_record_exit() end");

    return NULL;
}

int cos_record_create(cap_feed_cb cap_cb)
{
    while (cos_recorder_task_run_sem != NULL) {
        co_msleep(100);
    }

    cos_recorder_task_run_sem = co_sem_create(0, 0);
    xassert(cos_recorder_task_run_sem);
    
    recorder_thread = co_thread_create(THREAD_REC_STACK_PRIO,
                                       THREAD_REC_STACK_SIZE,
                                       (co_thread_fn)cos_recorder_task,
                                       cap_cb,
                                       THREAD_REC_STACK_NAME);
    if (recorder_thread == NULL) {
        xerror("cos recorder thread create failed");
        if(NULL != cos_recorder_task_run_sem) {
            co_sem_destroy(&cos_recorder_task_run_sem);
            cos_recorder_task_run_sem = NULL;
        }
        return -1;
    }

    co_sem_wait(cos_recorder_task_run_sem);
    co_msleep(100);

    xdebug("cos recorder thread create succ");
    return 0;
}

int cos_record_destroy(void)
{
    xdebug("cos_record_destroy() in");
    stop_flag = 1;

    while(!rec_quit_flag) {
        co_msleep(30);
    }

    xdebug("cos_record_destroy() out");
    return 0;
}

void cos_record_on_transmit_done(void (*cb)(bool succ)) { _on_transmit_done = cb; }
