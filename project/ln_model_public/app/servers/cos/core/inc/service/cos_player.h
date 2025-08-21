#ifndef __COS_PLAYER_H_
#define __COS_PLAYER_H_

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include "coapi_list.h"
#include "coapi_audio.h"
#include "coapi_dev_basic.h"
#include "coapi_dev_thread.h"
#include "coapi_media.h"

/**
 * @brief 播放类型
 */
typedef enum {
    PLAY_TYPE_LOCAL = 0,
    PLAY_TYPE_NET   = 1,
    PLAY_TYPE_MEM   = 2,
    PLAY_TYPE_FM    = 3,
    PLAY_TYPE_MEDIA = 4,
} cos_audio_player_play_type_t;

/**
 * @brief 音频类型（音频格式）
 */
typedef enum {
    AUDIO_FMT_WAV = 0,
    AUDIO_FMT_MP3 = 1,
    AUDIO_FMT_AAC = 2
} cos_audio_player_audio_fmt_t;

/**
 * @brief 播放状态
 */
typedef enum {
    PLAY_STATUS_STOP   = 0,
    PLAY_STATUS_START  = 1,
    PLAY_STATUS_PUSH   = 2,
    PLAY_STATUS_RESUME = 3
} cos_audio_player_play_status_t;

/**
 * @brief 播放音轨（前景提示音、背景主播放）
 */
typedef enum {
    TRACK_FOREGROUND   = 0,
    TRACK_BACKGROUND   = 1,
} cos_audio_player_track_t;

/**
 * @brief 播放线索信息
 * @dir_str 当为PLAY_TYPE_LOCAL，dir_str 用于记录文件系统中音频文件的路径
 *          当为PLAY_TYPE_NET、PLAY_TYPE_FM， dir_str 用于记录网络音频的 URI 路径
 *          当为PLAY_TYPE_MEM，dir_str 用于音频数据的内存首地址
 */
typedef union cos_player_dir_info_u {
    char* dir_str;
    void* addr;
} cos_player_clue_info_t;

/**
 * @brief 播放元素，每个播放元素，记录了每个播放对象的元数据；播放器内部维护着两个播放列表（前景提示音和背景主播放）
 * @node 链表节点
 * @element_index   元素索引
 * @track           音轨,是前景提示音还是背景主播放，参考@cos_audio_player_track_t
 * @play_statu      播放状态，参考@cos_audio_player_play_status_t
 * @audio_fmt       音频格式类型，参考@cos_audio_player_audio_fmt_t
 * @play_type       播放类型;本地播放、网络播放、内存播放、FM播放，参考@cos_audio_player_play_type_t
 * @clue_info       播放线索信息
 * @play_index      当前播放数据位置，距首位置的字节距离
 */
typedef struct cos_player_play_element_s {
    coapi_list_t                    node;
    unsigned int                    element_index;
    cos_audio_player_track_t        track;
    cos_audio_player_play_status_t  play_statu;
    cos_audio_player_audio_fmt_t    audio_fmt;
    cos_audio_player_play_type_t    play_type;
    cos_player_clue_info_t          clue_info;
    unsigned int                    play_index;
} cos_player_play_element_t;

/**
 * @brief 播放器命令
 */
typedef enum {
    PLAYER_CMD_NULL = 0,     //空闲
    PLAYER_CMD_LIST_CHECK,   //播放列表检查
    PLAYER_CMD_LIST_CLEAN,   //播放列表清除
    PLAYER_CMD_PLAY,         //开始播放
    PLAYER_CMD_PLAY_OBSERVE, //观察播放
    PLAYER_CMD_STOP,         //结束播放
    PLAYER_CMD_PAUSE,        //暂停播放
    PLAYER_CMD_RESUME,       //继续播放
    PLAYER_CMD_VOLUME_UP,    //增大大音量
    PLAYER_CMD_VOLUME_DOWN,  //减小音量
    PLAYER_CMD_PLAY_PERV,    //上一曲（只对背景主播放生效）
    PLAYER_CMD_PLAY_NEXT,    //下一曲（支队背景主播放生效）
} cos_player_cmd_t;

/**
 * @brief 播放元素列表
 */
typedef struct cos_player_play_element_list_s {
    coapi_list_t   play_element_head;
    co_mutex_t*    lock;
} cos_player_play_element_list_t;

/**
 * @brief cos 播放器对象
 */
typedef struct cos_player_s {
    co_thread_t *play_thread;                                        //播放线程结构体
    unsigned char task_runing;                                       //线程运行标志
    cos_player_cmd_t cmd;                                            //播放命令
    co_mutex_t*      lock;                                           //播放器操作锁
    cos_player_play_element_list_t* foreground_play_element_list;    //前景播放元素列表
    cos_player_play_element_list_t* background_play_element_list;    //背景播放元素列表
    cos_player_play_element_t* play_element;                         //当前需要播放或正在播放的元素
    media_info    m_info;                                            //媒体信息，主要用于和云端同步媒体状态
} cos_player_t;

/**
 * @brief cos 音频播放器初始化
 */
int cos_audio_player_init(void);

/**
 * @brief cos 音频播放器 反初始化
 */
int cos_audio_player_deinit(void);

/**
 * @brief 创建一个播放元素对象
 */
cos_player_play_element_t* cos_audio_player_play_element_create(cos_audio_player_track_t        track,
                                                                cos_audio_player_audio_fmt_t    audio_fmt,
                                                                cos_audio_player_play_type_t    play_type,
                                                                void*                           clue_info);

/**
 * @brief 删除一个播放元素对象
 */
int cos_audio_player_play_element_delete(cos_player_play_element_t* play_element);

/**
 * @brief cos 音频播放器 播放元素提交
 */
int cos_audio_player_play_element_submit(cos_player_play_element_t* play_element);



/******************************************************************/
/********************** USED BY COAPI *****************************/
/****************** need to be compeleted *************************/
/**
 * @brief 控制播放器开始
 */
void cos_dev_player_start(char *toneurl, char *audiourl, cos_audio_player_play_type_t play_type);

/**
 * @brief 控制播放器停止
 */
void cos_dev_player_stop(void);

/**
 * @brief 控制播放器下一曲本地音乐
 */
void cos_dev_player_next_local_music(void);

/**
 * @brief 控制播放器上一曲本地音乐
 */
void cos_dev_player_prev_local_music(void);

/**
 * @brief 控制播放器暂停
 */
void cos_dev_player_pause(void);

/**
 * @brief 控制播放器恢复
 */
void cos_dev_player_resume(void);

/**
 * @brief　设置音量大小
 * @volume 0——100　被设置的音量大小
 */
void cos_dev_set_volume(int volume);

/**
 * @brief　获取音量大小
 * @return
 *      success: 0——100　音量大小
 *      fail : -1
 */
int cos_dev_get_volume(void);

/**
 * @brief　音量加
 */
void cos_dev_volume_up(void);

/**
 * @brief　音量减
 */
void cos_dev_volume_down(void);

void cos_dev_on_volume_changed(void (*cb)(int));

/**
 * @brief 当前播放的音乐类型　
 * @return
 *       0: 播放的是在线音频
 *       1: 播放的是本地音频
 */
int  cos_dev_is_play_local_music(void);

/**
 * @brief 获取媒体状态
 * @media 参考coapi_api/coapi_meida.h media_item的定义
 * @return
 *      success: 0
 *      fail : -1
 */
int  cos_dev_media_status(media_info *media);

/**
 * @brief 获取本地音频的数量
 * @return
 *      n: 本地音频数量
 *      -1: fail
 */
int  cos_dev_get_local_song_num(void);

//当前是否在播放媒体资源
int cos_dev_is_media_playing(void);

//设置当前播放媒体资源状态
void cos_dev_set_media_playing(int status);

/******************************************************************/
/*************************** END **********************************/
/******************************************************************/

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* __COAPI_PLAYER_H_ */
