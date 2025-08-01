#include "co_json.h"

#include "coapi_logger.h"
#include "coapi_stream.h"
#include "coapi_funchub.h"
#include "coapi_cmd.h"
#include "coapi_pf_ext.h"
#include "coapi_dev_thread.h"
#include "coapi_tts.h"

#include "cos_cfg_autoconfig.h"
#include "cos_speech_plus.h"
#include "cos_speech_streaming_resp.h"
#include "cos_skills_manager.h"
#include "cos_player.h"
#include "cos_record.h"
#include "cos_aicmd.h"

typedef enum {
    SPEECH_PLUS_DEFAULT         = 0,
    SPEECH_PLUS_INIT            = 1,
    SPEECH_PLUS_START           = 2,
    SPEECH_PLUS_STREAMING_PULL  = 3,
   SPEECH_PLUS_DEINIT           = 4
} speech_plus_sta_t;

static volatile speech_plus_sta_t speech_plus_sta = SPEECH_PLUS_DEFAULT;
static co_json_t *json = NULL;
static char *out = NULL;
static cos_speech_streaming_resp_handle_t* speech_plus_streaming_resp_handle = NULL;

/**
 * @brief 用户在此处统一处理结果,该函数不可阻塞，建议50ms 内返回
 * @param in 用户输入信息
 * @param pout 返回信息
 * @param out_tone 返回tone
 * @param sta 状态； 为0，正常；为1最后一个结果；为-1，异常出错
 */
static void speech_plus_res_process(char* in, char* content, char* pout, char* tone, int sta)
{
    (void)(in);
    (void)(content);
    (void)(pout);
    if(NULL != tone) {
        xinfo("play sys tone-> %s", tone);
        cos_dev_player_start(tone, NULL, PLAY_TYPE_NET);
    }

    if(sta == 1 || sta == -1) {
        speech_plus_sta =  SPEECH_PLUS_DEFAULT;
		// 标记结果获取完成
    }

    return;
}

/**
 * @brief cos_speech_plus_exec_handle 执行体
 * @param arg
 * @param seqid
 */
static int speech_plus_exec_func(void *arg, int seqid)
{
    xdebug("speech_plus_exec_func()");

    /****************** 流式处理 ****************/
    int ret = 0;
    ret = cos_speech_streaming_resp_exec_func(speech_plus_streaming_resp_handle, arg, 1, seqid);
    if(1 == ret) {
        speech_plus_sta =  SPEECH_PLUS_STREAMING_PULL;
    } else {
        speech_plus_sta =  SPEECH_PLUS_DEFAULT;
    }

   return 0;
}

/**
 * @brief cos_speech_plus_mid_exec_handle 执行体
 * @param arg
 * @param seqid
 */
static void speech_plus_mid_exec_func(char *input_str, int str_len, int seqid)
{
    (void)(str_len);
    (void)(seqid);
    xdebug("speech_plus_mid_exec_func()");

    if(NULL != input_str) {
        xinfo("show user in: %s", input_str);
    }

    return;
}

/**
 * @brief 错误通知
 * @param info
 * @param type
 */
static void speech_plus_err_notice_func(char* info, int type)
{
    xerror("speech_plus_err_notice_func()-> type = %d", type);
    if(NULL!= info) {
        xerror("%s", info);
    }

    speech_plus_sta =  SPEECH_PLUS_DEFAULT;

    return;
}

/**
 * @brief  资源获取回调
 * @param arg
 */
void cos_speech_plus_res_pull_cbk(void *arg)
{
    xdebug("cos_speech_plus_res_pull_cbk()");

    cos_speech_streaming_resp_funchub_pull_cbk(speech_plus_streaming_resp_handle, arg);

    return;
}

/**
 * @brief 音频上传回调
 * @param buf
 * @param size
 * @param status
 * @return int
 */
static int speech_plus_record_load_cbk(char *buf, int size, int status)
{
    // xdebug("size: %d\n", size);
    int ret = coapi_stream_feed(buf, size, status == 0 ? RECORD_CONTINUES : RECORD_END);
    return ret;
}

typedef struct dlg_task_arg_s {
    co_thread_t *p_co_thread;
    stream_t* stm_arg;
    int type;
    int seqid;
} dlg_task_arg_t;

static void* __dlg_deel_(void *arg)
{
    dlg_task_arg_t* dlg_arg = NULL;

    dlg_arg =(dlg_task_arg_t*)arg;

    if (NULL != dlg_arg->stm_arg->domain) {
        xtrace("domain: %s", dlg_arg->stm_arg->domain);
    }
    if (NULL != dlg_arg->stm_arg->in) {
        xdebug("in: %s", dlg_arg->stm_arg->in);
    }
    if (NULL != dlg_arg->stm_arg->out) {
        xdebug("out: %s", dlg_arg->stm_arg->out);
    }
    if (NULL != dlg_arg->stm_arg->data) {
        xdebug("data: %s data len:%d", dlg_arg->stm_arg->data, dlg_arg->stm_arg->data_len);
    }
    if (NULL != dlg_arg->stm_arg->toneurl && NULL != dlg_arg->stm_arg->audiourl) {
        xdebug("toneurl: %s", dlg_arg->stm_arg->toneurl);
        xdebug("audiourl: %s", dlg_arg->stm_arg->audiourl);
        cos_dev_player_start(dlg_arg->stm_arg->toneurl, dlg_arg->stm_arg->audiourl, PLAY_TYPE_NET);
    } else {
        if (NULL != dlg_arg->stm_arg->toneurl) {
            xdebug("toneurl: %s", dlg_arg->stm_arg->toneurl);
            cos_dev_player_start(dlg_arg->stm_arg->toneurl, NULL, PLAY_TYPE_NET);
        }
        if (NULL != dlg_arg->stm_arg->audiourl) {
            xdebug("audiourl: %s", dlg_arg->stm_arg->audiourl);
            cos_dev_player_start(NULL, dlg_arg->stm_arg->audiourl, PLAY_TYPE_NET);
        }
    }
    if (NULL != dlg_arg->stm_arg->nlu) {
        xdebug("nlu: %s", dlg_arg->stm_arg->nlu);
    }

    // 处理语音控制指令
    cos_cmd_ctrl_cb(dlg_arg->stm_arg->action, dlg_arg->stm_arg->data);
    // 处理文本、音频链接
    speech_plus_exec_func(dlg_arg->stm_arg, dlg_arg->seqid);

    coapi_stream_free(dlg_arg->stm_arg);

    co_thread_destroy(&(dlg_arg->p_co_thread));

    co_free(dlg_arg);
    
    return NULL;
}

static void create_dlg_task(void *dlg_stm, int type, int seqid)
{
    (void)(seqid);
    dlg_task_arg_t* arg = NULL;

    if(NULL == dlg_stm) {
        xerror("dlg_stm is null");
        return;
    }

    arg = co_malloc(sizeof(dlg_task_arg_t));
    if(NULL == arg) {
        xerror("malloc err");
        coapi_stream_free((stream_t*)dlg_stm);
        return;
    }

    co_memset(arg, 0, sizeof(dlg_task_arg_t));
    arg->stm_arg = (stream_t*)dlg_stm;
    arg->type = type;

    arg->p_co_thread = co_thread_create(THREAD_DLG_STACK_PRIO,
                                   HREAD_DLG_STACK_SIZE,
                                   (co_thread_fn)__dlg_deel_,
                                   arg,
                                   THREAD_DLG_STACK_NAME);
    if (NULL == arg->p_co_thread) {
        xerror("create ai feed thead failed");
        coapi_stream_free((stream_t*)dlg_stm);
        co_free(arg);
        return;
    }

    return;
}

void cos_speech_plus_voice_callback(void *arg, int type, int seqid)
{
    /* 返回错误 */
    if (type == STREAM_RSQ_ERR
        || type == STREAM_RSQ_TIMEOUT) {
        /* 请求超时无返回结果,请友好的告知用户发生了什么 */
        xdebug("STREAM_RSQ_ERR or STREAM_RSQ_TIMEOUT");
        speech_plus_err_notice_func(arg, type);
    }

    /* 过程结果，可忽略不处理 */
    if (type == STREAM_RSQ_MID) {
        stream_req *req = (stream_req *)arg;
        xdebug("STREAM_RSQ_MID");
        speech_plus_mid_exec_func(req->data, req->data_len, seqid);
    }

    /* 最终结果 */
    if (type == STREAM_RSQ_FINAL) {
        xdebug("STREAM_RSQ_FINAL");
        stream_t* dlg_stm = NULL;

        dlg_stm = (stream_t*)co_malloc(sizeof(stream_t));
        if(NULL == dlg_stm) {
            xerror("malloc err");
            return;
        }

        co_memset(dlg_stm, 0, sizeof(stream_t));
        coapi_stream_cpy(dlg_stm, (stream_t *)arg);

        create_dlg_task((void *)dlg_stm, type, seqid);
    }

    return;
}

/**
 * @brief cos_speech_plus 初始化
 */
void cos_speech_plus_init(int with_content)
{
    xdebug("cos_speech_plus_init() in");
    speech_plus_sta = SPEECH_PLUS_INIT;

    if (json != NULL) {
        co_json_delete(json);
        json = NULL;
    }
    if (out != NULL) {
        co_free(out);
        out = NULL;
    }

    if (json == NULL) {
        json = co_json_create_object();
        co_json_add_number_to_object(json, "with_content", with_content);
        out = co_json_print(json);
        xdebug("%s", out);
    }

    cos_skill_current_active_skill_reset();
    if(NULL != speech_plus_streaming_resp_handle) {
        cos_speech_streaming_resp_deinit(speech_plus_streaming_resp_handle);
        speech_plus_streaming_resp_handle = NULL;
    }
    speech_plus_streaming_resp_handle = cos_speech_streaming_resp_init(speech_plus_res_process);

    speech_plus_sta = SPEECH_PLUS_DEFAULT;

    xdebug("cos_speech_plus_init() out");

    return;
}

/**
 * @brief cos_speech_plus 反初始化
 */
void cos_speech_plus_deinit(void)
{
    speech_plus_sta = SPEECH_PLUS_DEINIT;

    cos_speech_streaming_resp_sta_set(speech_plus_streaming_resp_handle, STREAMING_RESP_STOP);
    // 等待拉取停止完成
    cos_speech_streaming_resp_pull_stop_ok_wait(speech_plus_streaming_resp_handle);
    xdebug("cos_speech_streaming_resp_pull_stop_ok_wait() exit");

    if (json != NULL) {
        co_json_delete(json);
        json = NULL;
    }

    if (out != NULL) {
        co_free(out);
        out = NULL;
    }

    cos_speech_streaming_resp_deinit(speech_plus_streaming_resp_handle);

    speech_plus_sta = SPEECH_PLUS_DEFAULT;

    return;
}

/**
 * @brief cos_speech_plus 语音交互，开始
 */
void cos_speech_plus_start(void)
{
    int ret = 0;

    xdebug("cos_speech_plus_start() in");
    if(speech_plus_sta != SPEECH_PLUS_DEFAULT) {
        xerror("speech_plus_sta err, sta-> %d", speech_plus_sta);
        return;
    }
    speech_plus_sta = SPEECH_PLUS_START;

    cos_dev_player_stop();
    co_msleep(400);
    #if 1
    // 播放本地提示音
    xdebug("-----------start---------------\n");
    xdebug("----------end----------------\n");
    // 等待提示音播放完成
    #endif
    cos_speech_streaming_resp_sta_set(speech_plus_streaming_resp_handle, STREAMING_RESP_START);

    ret = coapi_stream_init(cos_speech_plus_voice_callback, FUNC_SPEECH, RESULT_SDS, AI_NO_VAD, TYPE_SPLOPUS_16K);
    if (ret < 0) {
        xerror("not cloud registered !");
        return;
    }

    //设置vad参数
    // coapi_stream_setvad_timeout(7000, 4000, 400);

    ret = coapi_stream_set_extra(out);
    if (ret < 0) {
        xerror("stream set extra fail !");
        return;
    }

    ret = cos_record_create(speech_plus_record_load_cbk);
    if (ret) {
        xerror("record create fail !");
        return;
    }

    xdebug("cos_speech_plus_start() out");
    return;
}

/**
 * @brief cos_speech_plus 语音交互过程中，打断、取消
 */

static volatile unsigned char cos_speech_plus_cancel_do_flag = 0;
void cos_speech_plus_cancel(void)
{
	xdebug("cos_speech_plus_cancel() in");
    while(cos_speech_plus_cancel_do_flag) {
      	co_msleep(10);
    };
    cos_speech_plus_cancel_do_flag = 1;

    if(STREAMING_RESP_STOP == cos_speech_streaming_resp_sta_get(speech_plus_streaming_resp_handle)) {
        goto cos_speech_plus_cancel_out;
    }

    // 取消音频录制
    cos_record_destroy();
    if(speech_plus_sta == SPEECH_PLUS_START) {
        // 取消音频传输（如果已经上行完成开始返回结果，可能操作不成功结果仍旧返回）
        coapi_stream_cancel();
    }

    if(speech_plus_sta == SPEECH_PLUS_STREAMING_PULL) {
        // 停止当前操作流
        cos_speech_streaming_resp_sta_set(speech_plus_streaming_resp_handle, STREAMING_RESP_STOP);
    }

cos_speech_plus_cancel_out:
    // 等待拉取停止完成
    cos_speech_streaming_resp_pull_stop_ok_wait(speech_plus_streaming_resp_handle);
    speech_plus_sta = SPEECH_PLUS_DEFAULT;

    cos_speech_plus_cancel_do_flag = 0;

	xdebug("cos_speech_plus_cancel() exit");

    return;
}

/**
 * @brief 文本交互
 * @param text
 */
void cos_speech_plus_start_by_text(char* text)
{
    if(text == NULL) {
        xerror("input err");
        return;
    }
    xdebug("text->%s", text);

    if(speech_plus_sta != SPEECH_PLUS_DEFAULT) {
        xerror("speech_plus_sta err, sta-> %d", speech_plus_sta);
        return;
    }
    speech_plus_sta = SPEECH_PLUS_START;

    cos_dev_player_stop();
    co_msleep(200);
    cos_speech_streaming_resp_sta_set(speech_plus_streaming_resp_handle, STREAMING_RESP_START);

    coapi_text_dial_with_extra(cos_speech_plus_voice_callback, text, FUNC_TEXT, RESULT_NLU_SDS, out);

    return;
}

static void speech_plus_tts_callback(int status, char *data, int seqid)
{
    (void)(status);
    xdebug("speech_plus_tts_callback seqid: %d", seqid);
    if(data != NULL) {
        xdebug("speech_plus_tts_callback data: %s", data);
        cos_dev_player_start(data, NULL, PLAY_TYPE_NET);
    }
}

/* tts*/
void speech_plus_tts_get(const char *tts_str)
{
    int seqid = 0;
    seqid = coapi_tts_start(speech_plus_tts_callback, 0, (char *)tts_str);
    xdebug("speech_plus_tts_get: %s  seqid = %d", tts_str, seqid);
}

int speech_plus_get_stat(void)
{
    return speech_plus_sta;
}