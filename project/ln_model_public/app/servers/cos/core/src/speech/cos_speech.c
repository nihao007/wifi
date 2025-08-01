#include "coapi_pf_ext.h"

#include "co_plist.h"
#include "coapi_cmd.h"
#include "coapi_logger.h"
#include "coapi_stream.h"
#include "coapi_dev_thread.h"

#include "cos_aicmd.h"
#include "cos_cfg_autoconfig.h"
#include "cos_player.h"
#include "cos_record.h"
#include "cos_speech.h"
#include "cos_skills_manager.h"

static unsigned char dlg_type;

static char* domain = "chat";
#define EXTRA_DEFULT "extra"
static char* extra = NULL;

static void* __deel_task(void *arg)
{
    xdebug("url: %s", ((stream_t *)arg)->toneurl);
    if (dlg_type == STREAM_RSQ_FINAL) {
        stream_t *nor = (stream_t *)arg;
        cos_dev_player_start(nor->toneurl, nor->audiourl, PLAY_TYPE_NET);
        /* 处理语音控制指令 */
        cos_cmd_ctrl_cb(nor->action, nor->data);
        coapi_stream_free(nor);
    }

    return NULL;
}

static void cos_create_dlg_task(void *arg, int type)
{
    co_thread_t *p_co_thread = NULL;

    dlg_type = (unsigned char)type;

    xdebug("url: %s", ((stream_t *)arg)->toneurl);

    p_co_thread = co_thread_create(THREAD_DLG_STACK_PRIO,
                                   HREAD_DLG_STACK_SIZE,
                                   (co_thread_fn)__deel_task,
                                   arg,
                                   THREAD_DLG_STACK_NAME);
    if (NULL == p_co_thread) {
        xerror("create ai feed thead failed");
        return;
    }

    return;
}

static void cos_speech_default_exec_func(void *arg, int type, int seqid)
{
    (void)(seqid);
    /* 返回错误 */
    if (type == STREAM_RSQ_ERR
        || type == STREAM_RSQ_TIMEOUT) {
    }

    /* 过程结果，可忽略不处理 */
    if (type == STREAM_RSQ_MID) {
        stream_req *req = (stream_req *)arg;
        xtrace("offset: %d, cid: %d, sid: %d , type: %d, data: %s, len: %d",
               req->offset, req->cid, req->sid, req->type, req->data, req->data_len);
    }

    /* 最终结果 */
    if (type == STREAM_RSQ_FINAL) {
        stream_t *normaldlg = co_malloc(sizeof(stream_t));

        co_memset(normaldlg, 0, sizeof(stream_t));
        coapi_stream_cpy(normaldlg, (stream_t *)arg);
        if (normaldlg->nlu) {
            xtrace("nlu: %s", normaldlg->nlu);
        }
        cos_create_dlg_task((void *)normaldlg, type);
    }

    return;
}

#if 1
/* 返回结果处理 */
void cos_voice_callback(void *arg, int type, int seqid)
{
    /* 返回错误 */
    if (type == STREAM_RSQ_ERR
        || type == STREAM_RSQ_TIMEOUT) {
        cos_skill_res_err_notice_func_t err_notice_func = NULL;
        if (NULL != arg) {
            xerror("ai %s ", (char *)arg);
        }
        xerror("err type %d", type);
        /* 请求超时无返回结果,请友好的告知用户发生了什么 */
        err_notice_func = cos_skill_res_err_notice_func_match((char*)(cos_skill_current_active_skill_get()));
        if (err_notice_func != NULL) {
            err_notice_func(arg, type);
            return;
        } else {
            xinfo("cos_skill_res_err_notice_func_match()->NULL with: %s", (char*)cos_skill_current_active_skill_get());
        }
    }

    /* 过程结果，可忽略不处理 */
    if (type == STREAM_RSQ_MID) {
        cos_skill_mid_res_exec_func_t mid_exec_func = NULL;
        stream_req *req = (stream_req *)arg;

        xdebug("STREAM_RSQ_MID");
        xdebug("offset: %d, cid: %d, sid: %d , type: %d, data: %s, len: %d",
               req->offset, req->cid, req->sid, req->type, req->data, req->data_len);

        mid_exec_func = cos_skill_mid_res_exec_func_match((char*)(cos_skill_current_active_skill_get()));
        if (mid_exec_func != NULL) {
            mid_exec_func(req->data, req->data_len, seqid);
            return;
        } else {
            xinfo("cos_skill_mid_res_exec_func_match()->NULL with: %s", (char*)cos_skill_current_active_skill_get());
        }
    }

    /* 最终结果 */
    if (type == STREAM_RSQ_FINAL) {
        cos_skill_res_exec_func_t exec_func = NULL;

        xdebug("STREAM_RSQ_FINAL");
        if (NULL != ((stream_t *)arg)->domain) {
            xdebug("domain: %s", ((stream_t *)arg)->domain);
        }
        if (NULL != ((stream_t *)arg)->in) {
            xdebug("in: %s", ((stream_t *)arg)->in);
        }
        if (NULL != ((stream_t *)arg)->out) {
            xdebug("out: %s", ((stream_t *)arg)->out);
        }
        if (NULL != ((stream_t *)arg)->data) {
            xdebug("data: %s data len:%d", ((stream_t *)arg)->data, ((stream_t *)arg)->data_len);
        }
        if (NULL != ((stream_t *)arg)->toneurl) {
            xdebug("toneurl: %s", ((stream_t *)arg)->toneurl);
        }
        if (NULL != ((stream_t *)arg)->audiourl) {
            xdebug("audiourl: %s", ((stream_t *)arg)->audiourl);
        }
        if (NULL != ((stream_t *)arg)->nlu) {
            xdebug("nlu: %s", ((stream_t *)arg)->nlu);
        }

        if (NULL != ((stream_t *)arg)->toneurl && NULL != ((stream_t *)arg)->audiourl) {
            xdebug("toneurl: %s", ((stream_t *)arg)->toneurl);
            xdebug("audiourl: %s", ((stream_t *)arg)->audiourl);
            cos_dev_player_start(((stream_t *)arg)->toneurl, ((stream_t *)arg)->audiourl, PLAY_TYPE_NET);
        } else {
            if (NULL != ((stream_t *)arg)->toneurl) {
                xdebug("toneurl: %s", ((stream_t *)arg)->toneurl);
                cos_dev_player_start(((stream_t *)arg)->toneurl, NULL, PLAY_TYPE_NET);
            }
            if (NULL != ((stream_t *)arg)->audiourl) {
                xdebug("audiourl: %s", ((stream_t *)arg)->audiourl);
                cos_dev_player_start(NULL, ((stream_t *)arg)->audiourl, PLAY_TYPE_NET);
            }
        }

        if (NULL != ((stream_t *)arg)->nlu) {
            xdebug("nlu: %s", ((stream_t *)arg)->nlu);
        }

        exec_func = cos_skill_res_exec_func_match((char*)(cos_skill_current_active_skill_get()));
        if (exec_func != NULL) {
            int ret = 0;
            ret = exec_func(arg, seqid);
            if(ret == 1) {
                xdebug("extra reset");
                extra = EXTRA_DEFULT;
                domain = (char*)cos_skill_current_active_skill_reset();
            }
            return;
        } else {
            xdebug("cos_skill_res_exec_func_match()->NULL with: %s",((stream_t *)arg)->domain);
        }

#if 1
        {
            cos_skills_manager_cloud_skill_init_func_t  skill_init_func = NULL;
            /* 处理可能的 云端切换技能导致的 与本地活跃技能标记不吻合情况 */
            skill_init_func = cos_skills_cloud_skill_init_func_match(((stream_t *)arg)->domain);
            if (skill_init_func != NULL) {
                extra = skill_init_func(NULL);
                extra = (extra == NULL) ? (EXTRA_DEFULT):(extra);
                xdebug("extra updat to : %s", extra);
            } else {
                xdebug("cos_skills_cloud_skill_init_func_match()->NULL with: %s",((stream_t *)arg)->domain);
            }
            exec_func = cos_skill_res_exec_func_match(((stream_t *)arg)->domain);
            if (exec_func != NULL) {
                exec_func(arg, seqid);
                return;
            }
        }

#endif

    }

    /* 处理默认技能,不使用后续框架可注释该行 */
    cos_speech_default_exec_func(arg, type, seqid);
    return;
}
#else
/* 返回结果处理 */
void cos_voice_callback(void *arg, int type, int seqid)
{
    xtrace("test, arg:%p, type:%d, seq:%d\n", arg, type, seqid);
}
#endif

/* 上传音频 */
static int cos_record_callback(char *buf, int size, int status)
{
    int ret = 0;

    xdebug("status: %d, size: %d\n",status,size);

    ret = coapi_stream_feed(buf, size, status == 0 ? RECORD_CONTINUES : RECORD_END);

    return ret;
}

/* 初始化和录音 */
void cos_speech_start(void)
{
    int ret = 0;
    cos_dev_player_stop();

    ret = coapi_stream_init(cos_voice_callback, FUNC_SPEECH, RESULT_SDS, ASR_VAD, TYPE_PCM);
    if (ret < 0) {
        xerror("not cloud registered !");
        return;
    }

    domain = (char*)cos_skill_current_active_skill_reset();

    coapi_stream_set_extra(extra);

    ret = cos_record_create(cos_record_callback);
    if (ret) {
        xerror("record create fail !");
        return;
    }

    return;
}

void cos_speech_start_asr(void)
{
    int ret = 0;

    cos_dev_player_stop();

    ret = coapi_stream_init(cos_voice_callback, FUNC_SPEECH, RESULT_ASR, AI_VAD, TYPE_PCM);
    if (ret < 0) {
        xerror("not cloud registered !");
        return;
    }

    domain = (char *)cos_skill_current_active_skill_reset();

    coapi_stream_set_extra(extra);

    ret = cos_record_create(cos_record_callback);
    if (ret) {
        xerror("record create fail !");
        return;
    }

    return;
}

void cos_speech_start_text(char*(*text_speech_loop_cb)(void))
{
    int ret = 0;
    char* input_str = NULL;

    cos_dev_player_stop();

    extra = EXTRA_DEFULT;
    ret = coapi_stream_init(cos_voice_callback, FUNC_SPEECH, RESULT_ASR, AI_VAD, TYPE_PCM);
    if (ret < 0) {
        xerror("not cloud registered !");
        return;
    }
    domain = (char*)cos_skill_current_active_skill_reset();
    while(1) {
        if (NULL != text_speech_loop_cb) {
            input_str = text_speech_loop_cb();
            if(NULL != input_str) {
                xdebug("%s", extra);
                coapi_text_dial_with_extra(cos_voice_callback, input_str, FUNC_TEXT, RESULT_NLU_SDS, extra);
            }
        } else {
            xerror("arg err");
        }
    }

    return;
}

/* 结束录音 */
void cos_speech_stop(void)
{
    cos_record_destroy();
}
