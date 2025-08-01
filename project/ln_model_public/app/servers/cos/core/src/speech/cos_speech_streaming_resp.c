/**
 * @file cos_speech_streaming_resp.c
 * @author cocheer.net
 * @brief speech 流式结果处理
 * @version 0.1
 * @date 2024-07-16
 *
 * @copyright Copyright (c) 2024
 *
 */

#include "co_json.h"
#include "coapi_dev_basic.h"
#include "coapi_logger.h"
#include "coapi_dev_thread.h"
#include "coapi_stream.h"
#include "coapi_funchub.h"
#include "cos_cfg_autoconfig.h"
#include "cos_skills_manager.h"
#include "cos_speech.h"
#include "cos_speech_streaming_resp.h"

#define STREAMING_RESP_IDLE_COUNT_MAX                 (80)  // 32000 ms
#define STREAMING_RESP_RETRY_COUNT                    (2)   // 800 ms
#define STREAMING_RESP_IDLE_MS                        (400) // 400 ms
#define STREAMING_RESP_FUNCHUB_REQ_DATA_CAP           (512)
/**
 * @brief 资源获取状态定义
 * init 初始化
 * run  运行
 * idle 空闲
 * stop 结束
 * stop_ok 结束
 */
typedef enum {
    STREAMING_RESP_PULL_INIT = 0,
    STREAMING_RESP_PULL_RUN = 1,
    STREAMING_RESP_PULL_IDLE = 2,
    STREAMING_RESP_PULL_STOP = 3,
    STREAMING_RESP_PULL_STOP_OK = 4
} streaming_resp_pull_state_t;

typedef struct cos_speech_streaming_resp_manager_s {
    streaming_resp_state_t streaming_resp_sta;
    int streaming_resp_with_content;
    streaming_resp_pull_state_t streaming_resp_pull_sta;
    int retry_mark;
    int retry_idle_count;
    int idle_count;
    cos_speech_streaming_res_process_t res_process;
    char funchub_req_data[STREAMING_RESP_FUNCHUB_REQ_DATA_CAP];
} cos_speech_streaming_resp_handle_t;

/**
 * @brief
 * ai_stream_data: 是否为流式数据结果
 * end_flag: 是否结束;如果没有结束，要通过功能集接口，获取后续的内容
 * spc_domain: spc2xx skill 的sub skill tag
 * task_id: 功能集接口，获取后续的内容,需要上行的数据
 * in_text: 用户输入
 * out_text: 第一段文本；如果end_flag为true,为最后一段
 * out_audio: 第一段音频；如果end_flag为true,为最后一段
 */
typedef struct streaming_resp_pull_task_arg_s
{
    int ai_stream_data;
    int end_flag;
    char* spc_domain;
    char* task_id;
    char* in_text;
    char* out_text;
    char* out_audio;
    cos_speech_streaming_resp_handle_t* handle;
    co_thread_t *p_co_thread;
} streaming_resp_pull_task_arg_t;

/**
 * @brief
 *
 * @param process
 * @return cos_speech_streaming_resp_handle_t*
 */
cos_speech_streaming_resp_handle_t* cos_speech_streaming_resp_init(cos_speech_streaming_res_process_t process)
{
    cos_speech_streaming_resp_handle_t* streaming_resp_handle = NULL;

    streaming_resp_handle = (cos_speech_streaming_resp_handle_t*) co_malloc(sizeof(cos_speech_streaming_resp_handle_t));
    if(NULL == streaming_resp_handle) {
        return NULL;
    }

    streaming_resp_handle->streaming_resp_sta = STREAMING_RESP_STOP;
    streaming_resp_handle->streaming_resp_with_content = 0;
    streaming_resp_handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP_OK;
    co_memset(&streaming_resp_handle->funchub_req_data[0], 0, STREAMING_RESP_FUNCHUB_REQ_DATA_CAP);
    streaming_resp_handle->retry_mark = 0;
    streaming_resp_handle->retry_idle_count = STREAMING_RESP_RETRY_COUNT;
    streaming_resp_handle->idle_count = STREAMING_RESP_IDLE_COUNT_MAX;
    streaming_resp_handle->res_process = process;

    return streaming_resp_handle;
}

/**
 * @brief
 *
 * @param handle
 */
void cos_speech_streaming_resp_deinit(cos_speech_streaming_resp_handle_t* handle)
{
    if(NULL == handle) {
        return;
    }

    co_free(handle);

    return;
}

/**
 * @brief 用户在此处统一处理结果
 * @param in 用户输入信息
 * @param out 返回信息
 * @param out_tone 返回tone
 * @param sta 状态
 */
static void _res_process_(cos_speech_streaming_resp_handle_t* handle, char* in, char* content, char* out, char* tone, int sta)
{
    if(NULL == handle) {
        return;
    }

    if (NULL != handle->res_process) {
        handle->res_process(in, content, out, tone, sta);
    }

    return;
}

/**
 * @brief
 * @param data
 * @return int 0,成功; 1,重试; -1,结束
 */

static int _res_pull_cbk_data_process_(cos_speech_streaming_resp_handle_t* handle, char* data)
{
    co_json_t *root = NULL;
    co_json_t *json_data = NULL;
    co_json_t *json_boj = NULL;
    char* content_text = NULL;
    char* out_text = NULL;
    char* out_audio = NULL;
    int end_flag = 1;
    int status = 0;

    if(NULL == handle) {
        return -1;
    }

    if(NULL == data) {
        return -1;
    }
    root = co_json_parse(data);
    if(NULL == root) {
        return -1;
    }

    json_boj = co_json_get_object_item(root,"status");
    if(NULL == json_boj) {
        co_json_delete(root);
        return -1;
    }
    status = json_boj->valueint;
    if(status != 0 ) {
        return -1;
    }

    json_data = co_json_get_object_item(root,"data");
    if(NULL == json_data) {
        co_json_delete(root);
        return 1;
    }

    json_boj = co_json_get_object_item(json_data,"task_id");
    if(NULL == json_boj) {
        co_json_delete(root);
        return 1;
    }

    json_boj = co_json_get_object_item(json_data,"content");
    if(NULL != json_boj) {
        content_text = json_boj->valuestring;
    }
    json_boj = co_json_get_object_item(json_data,"txt");
    if(NULL != json_boj) {
        out_text = json_boj->valuestring;
    }
    json_boj = co_json_get_object_item(json_data,"url");
    if(NULL != json_boj) {
        out_audio = json_boj->valuestring;
    }
    json_boj = co_json_get_object_item(json_data,"end_flag");
    if(NULL != json_boj) {
        end_flag = json_boj->valueint;
    }

    _res_process_(handle, NULL, content_text, out_text, out_audio, end_flag);
    co_json_delete(root);

    if(status != 0 || end_flag != 0) {
        return -1;
    }
    return 0;
}

/**
 * @brief
 * @param arg
 */
static void* __deel_task(void *arg)
{
    streaming_resp_pull_task_arg_t* res_pull_arg = NULL;
    res_pull_arg = (streaming_resp_pull_task_arg_t*)arg;

    xinfo("__deel_task in");

    if(NULL == res_pull_arg->handle) {
        xerror("res_pull_arg->handle == NULL");
        goto __deel_task_out;
    }

    res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_INIT;
    res_pull_arg->handle->streaming_resp_sta = STREAMING_RESP_START;

    while((res_pull_arg->handle->streaming_resp_pull_sta != STREAMING_RESP_PULL_STOP)
          && (res_pull_arg->handle->streaming_resp_sta != STREAMING_RESP_STOP)) {
        switch (res_pull_arg->handle->streaming_resp_pull_sta) {
        case STREAMING_RESP_PULL_INIT:
            res_pull_arg->handle->idle_count = STREAMING_RESP_IDLE_COUNT_MAX;
            _res_process_(res_pull_arg->handle,
                          res_pull_arg->in_text,
                          (res_pull_arg->handle->streaming_resp_with_content == 0)?(NULL):(res_pull_arg->out_text),
                          res_pull_arg->out_text, res_pull_arg->out_audio, res_pull_arg->end_flag);
            if(res_pull_arg->end_flag == 0) {
                res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_RUN;
                break;
            }
            xdebug("get end_flag, will set STREAMING_RESP_PULL_STOP");
            res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP;
            break;
        case STREAMING_RESP_PULL_RUN:
        {
            int ret = 0;

            co_sprintf((char*)(&(res_pull_arg->handle->funchub_req_data[0])),
                       "{\"event\": \"ai_stream_data\",\"task_id\":\"%s\",\"with_content\":%d}",
                       res_pull_arg->task_id, res_pull_arg->handle->streaming_resp_with_content);
            xtrace("%s", (char*)(&(res_pull_arg->handle->funchub_req_data[0])));
            ret = coapi_funchub_start(FUNC_ID_ECI_SPEECH_PLUS, (char*)(&(res_pull_arg->handle->funchub_req_data[0])));
            if(-1 == ret) {
                xerror("coapi_funchub_start()->-1, time out!!");
                res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP;
                break;
            }
            res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_IDLE;
            break;
        }
        case STREAMING_RESP_PULL_IDLE:
        {
            co_msleep(STREAMING_RESP_IDLE_MS);
            if(res_pull_arg->handle->retry_mark == 1 && 0 == res_pull_arg->handle->retry_idle_count--) {
                res_pull_arg->handle->retry_mark = 0;
                res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_RUN;
            }
            if(0 >= res_pull_arg->handle->idle_count--) {
                xdebug("idle count end, will set STREAMING_RESP_PULL_STOP");
                res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP;
            }

            break;
        }
        case STREAMING_RESP_PULL_STOP:
            xdebug("STREAMING_RESP_PULL_STOP");
            break;
        default:
            xdebug("DEFAULT");
            res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP;
            break;
        }
    }

__deel_task_out:
    xdebug("__deel_task exit");
    if(NULL != res_pull_arg) {
        if(NULL != res_pull_arg->task_id) {
            co_free(res_pull_arg->task_id);
        }
        if(NULL != res_pull_arg->spc_domain) {
            co_free(res_pull_arg->spc_domain);
        }
        if(NULL != res_pull_arg->in_text) {
            co_free(res_pull_arg->in_text);
        }
        if(NULL != res_pull_arg->out_text) {
            co_free(res_pull_arg->out_text);
        }
        if(NULL != res_pull_arg->out_audio) {
            co_free(res_pull_arg->out_audio);
        }
        if(NULL != res_pull_arg->handle) {
            res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP_OK;
        }

        co_thread_destroy(&res_pull_arg->p_co_thread);
        co_free(res_pull_arg);
    }

    return NULL;
}

/**
 * @brief
 * @param arg
 * @param type
 */
static void __create_res_pull_task(void *arg, int type)
{
    (void)(type);
    streaming_resp_pull_task_arg_t* res_pull_arg = NULL;
    res_pull_arg = (streaming_resp_pull_task_arg_t*)arg;

    res_pull_arg->p_co_thread = co_thread_create(THREAD_SPEECH_STREAMING_STACK_PRIO,
                                                 HREAD_SPEECH_STREAMING_STACK_SIZE,
                                                (co_thread_fn)__deel_task,
                                                arg,
                                                THREAD_SPEECH_STREAMING_STACK_NAME);
    if (NULL == res_pull_arg->p_co_thread) {
        xerror("create ai feed thead failed");
        if(NULL != res_pull_arg) {
            if(NULL != res_pull_arg->task_id) {
                co_free(res_pull_arg->task_id);
            }
            if(NULL != res_pull_arg->spc_domain) {
                co_free(res_pull_arg->spc_domain);
            }
            if(NULL != res_pull_arg->in_text) {
                co_free(res_pull_arg->in_text);
            }
            if(NULL != res_pull_arg->out_text) {
                co_free(res_pull_arg->out_text);
            }
            if(NULL != res_pull_arg->out_audio) {
                co_free(res_pull_arg->out_audio);
            }
            if(NULL != res_pull_arg->handle) {
                res_pull_arg->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP_OK;
            }
            co_free(res_pull_arg);
        }

        return;
    }

    return;
}

/**
 * @brief
 * @param pull_arg
 * @param domain
 * @param json_text
 * @return int 返回-1，出错；返回0，非流式；返回1，流式
 */
static int __resp_data_process_(streaming_resp_pull_task_arg_t* pull_arg,
                                char* domain,
                                char* nlu_text,
                                char* in_text,
                                char* out_text,
                                char* out_audio)
{
    if(NULL == pull_arg) {
        xerror("speech_plus_resp_data_process()-> pull_arg err!");
        return -1;
    }

    if (NULL != domain) {
        pull_arg->spc_domain = (char* )co_malloc(sizeof(char) * (co_strlen(domain)+1));
        if(NULL != pull_arg->spc_domain) {
            co_strcpy(pull_arg->spc_domain, domain);
        }
    } else {
        pull_arg->spc_domain = NULL;
    }

    if (NULL != in_text) {
        pull_arg->in_text = (char* )co_malloc(sizeof(char) * (co_strlen(in_text)+1));
        if(NULL != pull_arg->in_text) {
            co_strcpy(pull_arg->in_text, in_text);
        }
    } else {
        pull_arg->in_text = NULL;
    }

    if (NULL != out_text) {
        pull_arg->out_text = (char* )co_malloc(sizeof(char) * (co_strlen(out_text)+1));
        if(NULL != pull_arg->out_text) {
            co_strcpy(pull_arg->out_text, out_text);
        }
    } else {
        pull_arg->out_text = NULL;
    }

    if (NULL != out_audio) {
        pull_arg->out_audio = (char* )co_malloc(sizeof(char) * (co_strlen(out_audio)+1));
        if(NULL != pull_arg->out_audio) {
            co_strcpy(pull_arg->out_audio, out_audio);
        }
    } else {
        pull_arg->out_audio = NULL;
    }

    pull_arg->ai_stream_data = 0;
    pull_arg->end_flag = 1;
    pull_arg->task_id = NULL;

    if(NULL != nlu_text) {
        co_json_t *json = NULL, *json_boj = NULL;
        json = co_json_parse(nlu_text);
        if(NULL != json) {
            json_boj = co_json_get_object_item(json,"ai_stream_data");
            if(NULL != json_boj) {
                pull_arg->ai_stream_data = json_boj->valueint;
            }
            json_boj = co_json_get_object_item(json,"end_flag");
            if(NULL != json_boj) {
                pull_arg->end_flag = json_boj->valueint;
            }
            json_boj = co_json_get_object_item(json,"task_id");
            if(NULL != json_boj) {
                pull_arg->task_id = (char*) co_malloc(sizeof(char) * (co_strlen(json_boj->valuestring) + 1));
                if(NULL != pull_arg->task_id) {
                    co_strcpy(pull_arg->task_id, json_boj->valuestring);
                }
            }
            co_json_delete(json);
        }
    }

    return pull_arg->ai_stream_data;
}

/**
 * @brief
 * @param arg
 * @param seqid
 * @return int 返回-1，出错；返回0，非流式；返回1，流式
 */
int cos_speech_streaming_resp_exec_func(cos_speech_streaming_resp_handle_t* handle, void *arg, int type, int seqid)
{
    (void)(seqid);
    int ret = 0;

    streaming_resp_pull_task_arg_t* res_pull_arg_p = NULL;
    co_json_t *out_json;
    co_json_t *json_boj = NULL;
    char* out_str = " ";

    xinfo("cos_speech_streaming_resp_exec_func(), type:%d", type);
    if(NULL == handle) {
        xerror("handle == NULL");
        goto cos_speech_streaming_resp_exec_func_out;
    }

    res_pull_arg_p = (streaming_resp_pull_task_arg_t*)co_malloc(sizeof(streaming_resp_pull_task_arg_t));
    co_memset(res_pull_arg_p, 0, sizeof(streaming_resp_pull_task_arg_t));
    if(NULL == res_pull_arg_p) {
        xerror("cos_speech_streaming_resp_exec_func()-> malloc err");
        goto cos_speech_streaming_resp_exec_func_out;
    }

    out_json = co_json_parse(((stream_t *)arg)->out);
    if(NULL != out_json) {
        json_boj = co_json_get_object_item(out_json, "output");
        if(NULL != json_boj) {
            out_str = json_boj->valuestring;
        }
    }

    ret = __resp_data_process_(res_pull_arg_p,
                               ((stream_t *)arg)->domain,
                               ((stream_t *)arg)->nlu,
                               ((stream_t *)arg)->in,
                               out_str,
                               //((stream_t *)arg)->toneurl);
                               NULL);
    if (0 == ret) {
        xinfo("is not streaming");
    } else if (1 == ret) {
        xinfo("is streaming");
    } else {
        xerror("__resp_data_process_()-> err");
    }
    if(0 == type) {
        xinfo("streaming over def, end_flag:1");
        res_pull_arg_p->end_flag = 1;
    }
    res_pull_arg_p->handle = handle;
    res_pull_arg_p->handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP;
    __create_res_pull_task(res_pull_arg_p, type);

    co_json_delete(out_json);

cos_speech_streaming_resp_exec_func_out:
    return ret;
}

/**
 * @brief 资源获取回调
 * @param arg
 */
void cos_speech_streaming_resp_funchub_pull_cbk(cos_speech_streaming_resp_handle_t* handle, void *arg)
{
    funchub_info* info = NULL;
    info = (funchub_info*)arg;
    int ret = 0;

    if(NULL == handle) {
        return;
    }

    if(NULL == arg
       || NULL == info->data
       || handle->streaming_resp_sta == STREAMING_RESP_STOP) {
            handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP;
            return;
    }

    ret = _res_pull_cbk_data_process_(handle, info->data);

    if(0 == ret) {
        if(handle->streaming_resp_pull_sta != STREAMING_RESP_PULL_STOP) {
            handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_RUN;
            handle->idle_count = STREAMING_RESP_IDLE_COUNT_MAX;
        }
    } else if(1 == ret) {
        if(handle->streaming_resp_pull_sta != STREAMING_RESP_PULL_STOP){
            handle->retry_mark = 1;
            handle->retry_idle_count = STREAMING_RESP_RETRY_COUNT;
            handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_IDLE;
        }
    } else {
        handle->streaming_resp_pull_sta = STREAMING_RESP_PULL_STOP;
    }

    return;
}

/**
 * @brief 流式结果获取状态设置
 *
 * @param sta
 */
void cos_speech_streaming_resp_sta_set(cos_speech_streaming_resp_handle_t* handle, streaming_resp_state_t sta)
{
    if(NULL == handle) {
        return;
    }

    handle->streaming_resp_sta = sta;

    return;
}

/**
 * @brief 等待结果拉取停止完成
 *
 * @param handle
 */
void cos_speech_streaming_resp_pull_stop_ok_wait(cos_speech_streaming_resp_handle_t* handle)
{
    if(NULL == handle) {
        return;
    }

    // 等待拉取停止完成
    while(handle->streaming_resp_pull_sta != STREAMING_RESP_PULL_STOP_OK) {
        co_msleep(20);
    }

    return;
}

/**
 * @brief 获取当前流式结果获取状态
 *
 * @param handle
 * @return streaming_resp_state_t
 */
streaming_resp_state_t cos_speech_streaming_resp_sta_get(cos_speech_streaming_resp_handle_t* handle)
{
    if(NULL == handle) {
        return STREAMING_RESP_UNDEFINE;
    }

    return handle->streaming_resp_sta;
}