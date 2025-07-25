#ifndef _COS_SPEECH_STREAMING_RESP_H_
#define _COS_SPEECH_STREAMING_RESP_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief
 */
typedef enum {
    STREAMING_RESP_UNDEFINE = 0,
    STREAMING_RESP_START = 1,
    STREAMING_RESP_STOP = 2
} streaming_resp_state_t;

typedef struct cos_speech_streaming_resp_manager_s cos_speech_streaming_resp_handle_t;
typedef void (*cos_speech_streaming_res_process_t)(char* in, char* content, char* out, char* tone, int sta);

/**
 * @brief 
 * 
 * @param process 
 * @return cos_speech_streaming_resp_manager_t* 
 */
cos_speech_streaming_resp_handle_t* cos_speech_streaming_resp_init(cos_speech_streaming_res_process_t process);

/**
 * @brief 
 * 
 * @param handle 
 */
void cos_speech_streaming_resp_deinit(cos_speech_streaming_resp_handle_t* handle);

/**
 * @brief 
 * @param arg
 * @return int 返回-1，出错；返回0，非流式；返回1，流式
 */
int cos_speech_streaming_resp_exec_func(cos_speech_streaming_resp_handle_t* handle, void *arg, int type, int seqid);

/**
 * @brief 资源获取回调
 * @param arg
 */
void cos_speech_streaming_resp_funchub_pull_cbk(cos_speech_streaming_resp_handle_t* handle,void *arg);

/**
 * @brief 
 * 
 * @param sta 
 */
void cos_speech_streaming_resp_sta_set(cos_speech_streaming_resp_handle_t* handle, streaming_resp_state_t sta);

/**
 * @brief 获取当前流式结果获取状态
 * 
 * @param handle 
 * @return streaming_resp_state_t 
 */
streaming_resp_state_t cos_speech_streaming_resp_sta_get(cos_speech_streaming_resp_handle_t* handle);

/**
 * @brief 等待结果拉取停止完成
 * 
 * @param handle 
 */
void cos_speech_streaming_resp_pull_stop_ok_wait(cos_speech_streaming_resp_handle_t* handle);


#ifdef __cplusplus
} /* "C" */
#endif

#endif
