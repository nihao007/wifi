#include "configuration.h"
#include "coapi_pf_ext.h"

#include "coapi_funchub.h"
#include "coapi_logger.h"
#include "coapi_media.h"
#include "coapi_dev_thread.h"

#include "cos_player.h"
#include "cos_cfg_autoconfig.h"

#include "cos_adapter_player.h"


/**************************** cos 音频播放器 **********************************/
static cos_player_t *m_player = NULL;

static int isMdedia = 0;

static void* cos_audio_player_task_loop(void *param __attribute__((unused)))
{
    cos_player_cmd_t cmd_do = PLAYER_CMD_NULL;

    xdebug("cos_audio_player_task_loop start");

    // 初始化 本地播放器
    m_player->cmd = PLAYER_CMD_NULL;
    m_player->task_runing = 1;
    while (m_player->task_runing == 1) {

#if 1
        co_mutex_lock(m_player->lock);
        if(PLAYER_CMD_NULL != m_player->cmd
            && ( PLAYER_CMD_NULL == cmd_do || PLAYER_CMD_PLAY_OBSERVE == cmd_do)) {
            cmd_do = m_player->cmd;
            m_player->cmd = PLAYER_CMD_NULL;
        }
        co_mutex_unlock(m_player->lock);
#else
        if(PLAYER_CMD_NULL != m_player->cmd) {
            cmd_do = m_player->cmd;
            m_player->cmd = PLAYER_CMD_NULL;
        }
#endif
        if(m_player->task_runing != 1) {
            break;
        }

        switch (cmd_do) {
            case PLAYER_CMD_LIST_CHECK:
                {
                    xtrace("PLAYER_CMD_LIST_CHECK");
                    cos_player_play_element_list_t* op_list = NULL;

                    co_mutex_lock(m_player->lock);
                    if(!coapi_list_is_empty(&(m_player->foreground_play_element_list->play_element_head))) {
                        xdebug("PLAYER_CMD_LIST_CHECK-> foreground_play_element_list has");
                        op_list = m_player->foreground_play_element_list;
                    } else if (!coapi_list_is_empty(&(m_player->background_play_element_list->play_element_head))) {
                        xdebug("PLAYER_CMD_LIST_CHECK-> background_play_element_list has");
                        op_list = m_player->background_play_element_list;
                    }
                    co_mutex_unlock(m_player->lock);

                    if(NULL == op_list) {
                        xdebug("PLAYER_CMD_LIST_CHECK-> no list has");
                        cmd_do = PLAYER_CMD_NULL;
                        continue;
                    }
#if 0
                    if(0 == co_mutex_trylock(op_list->lock)) {
                        xdebug("PLAYER_CMD_LIST_CHECK-> try lock op_list fail, retry after 50 ms");
                        co_msleep(50);
                        cmd_do = PLAYER_CMD_LIST_CHECK;
                        continue;
                    }
#else
                    co_mutex_lock(op_list->lock);
#endif
                    if(NULL != m_player->play_element) {
                        cos_audio_player_play_element_delete(m_player->play_element);
                        xdebug("del play_element:%p", m_player->play_element);
                        m_player->play_element = NULL;
                    }
                    m_player->play_element = (cos_player_play_element_t*)coapi_list_take(&(op_list->play_element_head));
                    co_mutex_unlock(op_list->lock);
                    xdebug("PLAYER_CMD_LIST_CHECK-> get play_element:%p", m_player->play_element);
                    cmd_do = PLAYER_CMD_PLAY;
                    continue;
                }
                break;

            case PLAYER_CMD_LIST_CLEAN:
                {
                    xtrace("PLAYER_CMD_LIST_CLEAN");
                    co_mutex_lock(m_player->lock);

                    while(!coapi_list_is_empty(&(m_player->foreground_play_element_list->play_element_head))) {
                        co_mutex_lock(m_player->foreground_play_element_list->lock);
                        cos_audio_player_play_element_delete((cos_player_play_element_t*)coapi_list_take(&(m_player->foreground_play_element_list->play_element_head)));
                        co_mutex_unlock(m_player->foreground_play_element_list->lock);
                    }
                    xdebug("PLAYER_CMD_LIST_CLEAN-> clean foreground_play_element_list ok");

                    while(!coapi_list_is_empty(&(m_player->background_play_element_list->play_element_head))) {
                        co_mutex_lock(m_player->background_play_element_list->lock);
                        cos_audio_player_play_element_delete((cos_player_play_element_t*)coapi_list_take(&(m_player->background_play_element_list->play_element_head)));
                        co_mutex_unlock(m_player->background_play_element_list->lock);
                    }
                    xdebug("PLAYER_CMD_LIST_CLEAN-> clean background_play_element_list ok");
                    co_mutex_unlock(m_player->lock);

                    cmd_do = PLAYER_CMD_NULL;
                    continue;
                }
                break;
            case PLAYER_CMD_PLAY:
                {
                    xtrace("PLAYER_CMD_PLAY");
                    xdebug("element:%p", m_player->play_element);
                    xdebug("track:%d", m_player->play_element->track);
                    xdebug("type:%d", m_player->play_element->play_type);
                    xdebug("fmt:%d", m_player->play_element->audio_fmt);

                    if(PLAY_TYPE_MEM == m_player->play_element->play_type) {
                        xdebug("addr:%p", m_player->play_element->clue_info.addr);
                    } else {
                        xdebug("dir:%s", m_player->play_element->clue_info.dir_str);
                    }
                    xdebug("status:%d", m_player->play_element->play_statu);

                    if(PLAY_TYPE_NET == m_player->play_element->play_type || PLAY_TYPE_MEDIA == m_player->play_element->play_type) {
                        cos_adapter_player_net_music_mode_init();
                        co_msleep(10);
                        if(PLAY_TYPE_MEDIA == m_player->play_element->play_type) {
                            cos_dev_set_media_playing(1);//设定当前播放为媒体资源，以便播放器主动拉取下一曲
                        }
                        cos_adapter_player_net_music_start(m_player->play_element->clue_info.dir_str);
                        cmd_do = PLAYER_CMD_PLAY_OBSERVE;
                        continue;
                    }
                    cmd_do = PLAYER_CMD_NULL;
                    continue;
                }
                break;
            case PLAYER_CMD_PLAY_OBSERVE:
                {
                    //xtrace("PLAYER_CMD_PLAY_OBSERVE");
                    cos_adapter_player_play_status_t sta = PLAY_STOP;
                    //cmd_do = PLAYER_CMD_PLAY_OBSERVE;
                    if(PLAY_TYPE_NET == m_player->play_element->play_type || PLAY_TYPE_FM == m_player->play_element->play_type || PLAY_TYPE_MEDIA == m_player->play_element->play_type) {
                        sta = get_current_play_status(1);
                        if(PLAY_STOP == sta) {
                            cos_adapter_player_net_music_mode_exit();
                            cmd_do = PLAYER_CMD_NULL;
                            continue;
                        }
                    } else if (PLAY_TYPE_LOCAL == m_player->play_element->play_type || PLAY_TYPE_MEM == m_player->play_element->play_type) {
                        sta = get_current_play_status(0);
                        if(PLAY_STOP == sta) {
                            cmd_do = PLAYER_CMD_NULL;
                            continue;
                        }
                    }
                    co_msleep(50);
                    continue;
                }
                break;
            case PLAYER_CMD_STOP:
                {
                    xtrace("PLAYER_CMD_STOP");
                    if(NULL != m_player->play_element && (PLAY_TYPE_NET == m_player->play_element->play_type|| PLAY_TYPE_MEDIA == m_player->play_element->play_type)) {
                        cos_adapter_player_net_music_stop();
                        co_msleep(10);
                        cos_adapter_player_net_music_mode_exit();
                        co_msleep(10);
                    }

                if((m_player->foreground_play_element_list && !coapi_list_is_empty(&(m_player->foreground_play_element_list->play_element_head)))
                    || (m_player->background_play_element_list && !coapi_list_is_empty(&(m_player->background_play_element_list->play_element_head)))) {
                        xdebug("PLAYER_CMD_STOP-> have play_element to clean");
                        cmd_do = PLAYER_CMD_LIST_CLEAN;
                        continue;
                    }
                    cmd_do = PLAYER_CMD_NULL;
                    continue;
                }
                break;
            case PLAYER_CMD_PAUSE:
                xdebug("PLAYER_CMD_PAUSE");
                cmd_do = PLAYER_CMD_NULL;
                break;
            case PLAYER_CMD_RESUME:
                xdebug("PLAYER_CMD_RESUME");
                cmd_do = PLAYER_CMD_NULL;
                break;
            case PLAYER_CMD_VOLUME_UP:
                xdebug("PLAYER_CMD_VOLUME_UP");
                cmd_do = PLAYER_CMD_NULL;
                break;
            case PLAYER_CMD_VOLUME_DOWN:
                xdebug("PLAYER_CMD_VOLUME_DOWN");
                cmd_do = PLAYER_CMD_NULL;
                break;
            case PLAYER_CMD_PLAY_PERV:
                xdebug("PLAYER_CMD_PLAY_PERV");
                cmd_do = PLAYER_CMD_NULL;
                break;
            case PLAYER_CMD_PLAY_NEXT:
                xdebug("PLAYER_CMD_PLAY_NEXT");
                cmd_do = PLAYER_CMD_NULL;
                break;
            case PLAYER_CMD_NULL:
                //xtrace("PLAYER_CMD_NULL");
            default:
                // 查询两个元素列表中是否有可播放元素; 如果有，则转播放
                if((!coapi_list_is_empty(&(m_player->foreground_play_element_list->play_element_head)))
                    || (!coapi_list_is_empty(&(m_player->background_play_element_list->play_element_head)))) {
                    xdebug("PLAYER_CMD_NULL-> have play_element to play");
                    cmd_do = PLAYER_CMD_LIST_CHECK;
                    continue;
                }
                //xdebug("PLAYER_CMD_NULL-> nothing to play");

                // 如果结果获取标记被置位，且运行到该位置，说明一轮次AI 对话的结果结束了
                // 清理 结果获取标记

                co_msleep(50);
                cmd_do = PLAYER_CMD_NULL;
                break;
        }
    }

    xerror("cos_audio_player_task_loop end");
    m_player->task_runing = 0;

    return NULL;
}

static cos_player_play_element_list_t* cos_player_play_element_list_init(void)
{
    cos_player_play_element_list_t* play_element_list = NULL;

    play_element_list = co_malloc(sizeof(cos_player_play_element_list_t));
    if(NULL == play_element_list) {
        xerror("create play_element_list failed");
        return NULL;
    }
    xdebug("play_element_list malloc ok");

    play_element_list->lock = co_mutex_create();
    if(NULL == play_element_list->lock) {
        xerror("create lock failed");
        goto err_;
    }
    xdebug("mutex create ok");

    coapi_list_init(&(play_element_list->play_element_head));
    xdebug("play_element_list init ok");

    return play_element_list;

err_:
    if(NULL != play_element_list) {
        xdebug("free play_element_list");
        co_free(play_element_list);
        play_element_list = NULL;
    }

    return play_element_list;
}

static void cos_player_play_element_list_deinit(cos_player_play_element_list_t* play_element_list)
{
    if(NULL == play_element_list) {
        xdebug("play_element_list is NULL");
        return;
    }

    if(NULL != play_element_list->lock) {
        xdebug("destroy mutex");
        co_mutex_destroy(&(play_element_list->lock));
    }

    xdebug("fre play_element_list");
    co_free(play_element_list);

    return;
}

/**
 * @brief cos 音频播放器初始化
 *
 * 成功返回0；失败返回-1
 */
int cos_audio_player_init(void)
{
    if (m_player != NULL) {
        xdebug("m_player hase inited");
        return 0;
    }

    if (m_player == NULL) {
        m_player = co_malloc(sizeof(cos_player_t));
        if(NULL == m_player) {
            xerror("malloc m_player failed");
            return -1;
        }
    }

    m_player->play_thread = NULL;
    m_player->task_runing = 0;
    m_player->cmd = PLAYER_CMD_NULL;
    m_player->foreground_play_element_list = NULL;
    m_player->background_play_element_list = NULL;
    m_player->play_element = NULL;
    co_memset(&(m_player->m_info), 0, sizeof(media_info));

    m_player->lock = co_mutex_create();
    if(NULL == m_player->lock) {
        xerror("create lock failed");
        goto err_;
    }

    // 初始化 前景音播放元素列表
    m_player->foreground_play_element_list = cos_player_play_element_list_init();
    if(NULL == m_player->foreground_play_element_list) {
        xerror("foreground_play_element_list init err");
        goto err_;
    }

    // 初始化 背景主播放播放元素列表
    m_player->background_play_element_list = cos_player_play_element_list_init();
    if(NULL == m_player->background_play_element_list) {
        xerror("background_play_element_list init err");
        goto err_;
    }

    // 创建播放主逻辑
    m_player->play_thread = co_thread_create(THREAD_PLAY_STACK_PRIO, THREAD_PLAY_STACK_SIZE, (co_thread_fn)cos_audio_player_task_loop, NULL, THREAD_PLAY_STACK_NAME);
    if (m_player->play_thread == NULL) {
        xerror("thread init failed");
        goto err_;
    }

    xdebug("cos_audio_player_init() ok");

    return 0;

err_:
    if(NULL != m_player->lock) {
        xdebug("destroy mutex");
        co_mutex_destroy(&(m_player->lock));
    }

    if(NULL != m_player->foreground_play_element_list) {
        cos_player_play_element_list_deinit(m_player->foreground_play_element_list);
        m_player->foreground_play_element_list = NULL;
    }

    if(NULL != m_player->background_play_element_list) {
        cos_player_play_element_list_deinit(m_player->background_play_element_list);
        m_player->background_play_element_list = NULL;
    }

    return -1;
}

/**
 * @brief cos 音频播放器 反初始化
 */
int cos_audio_player_deinit(void)
{
    if (m_player == NULL) {
        xerror("audio player not init");
        return 0;
    }

    return 0;
}

/**
 * @brief 创建一个播放元素对象
 */
cos_player_play_element_t* cos_audio_player_play_element_create(cos_audio_player_track_t        track,
                                                                cos_audio_player_audio_fmt_t    audio_fmt,
                                                                cos_audio_player_play_type_t    play_type,
                                                                void*                           clue_info)
{
    cos_player_play_element_t* play_element = NULL;

    play_element = co_malloc(sizeof(cos_player_play_element_t));
    if(NULL != play_element) {
        play_element->track = track;
        play_element->play_statu = PLAY_STATUS_START;
        play_element->audio_fmt = audio_fmt;
        play_element->play_type = play_type;
        if(PLAY_TYPE_MEM == play_element->play_type) {
            play_element->clue_info.addr = clue_info;
        } else {
            xdebug("clue_info(%p), len(%d), value(%s)", clue_info, co_strlen(clue_info), clue_info);
            play_element->clue_info.dir_str = co_malloc(co_strlen(clue_info) + 1);
            if(NULL == play_element->clue_info.dir_str) {
                xerror("malloc err!");
                goto err_;
            }
            co_strcpy(play_element->clue_info.dir_str, clue_info);
            xdebug("play_element->clue_info.dir_str(%p) create succ, value(%s)", play_element->clue_info.dir_str, play_element->clue_info.dir_str);
        }
        play_element->play_index = 0;
    }

    xdebug("element(%p) create succ", play_element);

    return play_element;

err_:
    if(NULL != play_element) {
        co_free(play_element);
        play_element = NULL;
    }

    xerror("element create err");

    return play_element;
}

/**
* @brief 删除一个播放元素对象
*/
int cos_audio_player_play_element_delete(cos_player_play_element_t* play_element)
{
    if(NULL == play_element) {
        xdebug("play_element is null");
        return -1;
    }

    if((PLAY_TYPE_MEM != play_element->play_type) && (NULL != play_element->clue_info.dir_str)) {
        xdebug("free play_element->clue_info.dir_str");
        co_free(play_element->clue_info.dir_str);
        play_element->clue_info.dir_str = NULL;
    }

    co_free(play_element);
    xdebug("element(%p) free succ", play_element);

    return 0;
}

/**
* @brief cos 音频播放器 播放元素提交
*/
int cos_audio_player_play_element_submit(cos_player_play_element_t* play_element)
{
    if(NULL == play_element) {
        xerror("play_element is NULL");
        return -1;
    }

    if (m_player == NULL) {
        xerror("audio player not init");
        return -1;
    }

    xdebug("play_element->%p", play_element);
    xdebug("track->%d", play_element->track);

    // 将元素插入对应列表
    if(play_element->track == TRACK_FOREGROUND) {
        co_mutex_lock(m_player->foreground_play_element_list->lock);
        coapi_list_insert_before(&(m_player->foreground_play_element_list->play_element_head), &(play_element->node));
        co_mutex_unlock(m_player->foreground_play_element_list->lock);
        xdebug("foreground_play_element_list insert ok");
    } else if (play_element->track == TRACK_BACKGROUND) {
        co_mutex_lock(m_player->background_play_element_list->lock);
        coapi_list_insert_before(&(m_player->background_play_element_list->play_element_head), &(play_element->node));
        co_mutex_unlock(m_player->background_play_element_list->lock);
        xdebug("background_play_element_list insert ok");
    } else {
        cos_audio_player_play_element_delete(play_element);
        xdebug("play_element del ok");
    }

    xdebug("cos_audio_player_play_element_submit ok");

    return 0;
}

/******************************************************************/
/********************** USED BY COAPI *****************************/
/****************** need to be compeleted *************************/
/**
 * @brief 控制播放器开始
 */
void cos_dev_player_start(char *toneurl, char *audiourl, cos_audio_player_play_type_t play_type)
{
    //cos_player_play_element_t* play_element = NULL;

    if(NULL == m_player || 1 != m_player->task_runing) {
        xinfo("cos_player not init ok");
        return;
    }

    if((NULL != toneurl) && (NULL != audiourl)) {
        xdebug("toneurl:%s", toneurl);
        xdebug("audiourl:%s", audiourl);

        co_mutex_lock(m_player->lock);
        cos_audio_player_play_element_submit(cos_audio_player_play_element_create(TRACK_FOREGROUND, AUDIO_FMT_MP3, play_type, toneurl));
        cos_audio_player_play_element_submit(cos_audio_player_play_element_create(TRACK_BACKGROUND, AUDIO_FMT_MP3, play_type, audiourl));
        co_mutex_unlock(m_player->lock);

        return;
    }

    if(NULL != toneurl) {
        xdebug("toneurl:%s", toneurl);
        cos_audio_player_play_element_submit(cos_audio_player_play_element_create(TRACK_FOREGROUND, AUDIO_FMT_MP3, play_type, toneurl));
    }

    if(NULL != audiourl) {
        xdebug("audiourl:%s", audiourl);
        cos_audio_player_play_element_submit(cos_audio_player_play_element_create(TRACK_BACKGROUND, AUDIO_FMT_MP3, play_type, audiourl));
    }

    return;
}

/**
 * @brief 控制播放器停止
 */
void cos_dev_player_stop(void)
{
    xdebug("cos_dev_player_stop in");
    if(NULL == m_player || 1 != m_player->task_runing) {
        xinfo("cos_player not init ok");
        return;
    }

    xdebug("cos_dev_player_stop notify PLAYER_CMD_STOP");

    while(1) {
        co_mutex_lock(m_player->lock);
        if(PLAYER_CMD_NULL == m_player->cmd || PLAYER_CMD_STOP == m_player->cmd) {
            m_player->cmd = PLAYER_CMD_STOP;
            co_mutex_unlock(m_player->lock);
            break;
        }
        xdebug("cos_dev_player_stop wait PLAYER_CMD_NULL");
        co_mutex_unlock(m_player->lock);
        co_msleep(10);
    }

    // 通知云端停止播放
    coapi_media_stop();

    xdebug("cos_dev_player_stop out");

    return;
}

/**
 * @brief 控制播放器暂停
 */
void cos_dev_player_pause(void)
{
    xdebug("cos_dev_player_pause");
    if(NULL == m_player || 1 != m_player->task_runing) {
        xinfo("cos_player not init ok");
        return;
    }

#if 1
    while(1) {
        co_mutex_lock(m_player->lock);
        if(PLAYER_CMD_NULL == m_player->cmd) {
            m_player->cmd = PLAYER_CMD_PAUSE;
            co_mutex_unlock(m_player->lock);
            break;
        }
        co_mutex_unlock(m_player->lock);
        co_msleep(10);
    }
#else
    do {
        co_msleep(10);
    } while(PLAYER_CMD_NULL != m_player->cmd);
    m_player->cmd = PLAYER_CMD_PAUSE;
#endif

    // 通知云端设备播放器暂停
    coapi_media_pause();

    return;
}

/**
 * @brief 控制播放器恢复
 */
void cos_dev_player_resume(void)
{
    xdebug("cos_dev_player_resume");
    if(NULL == m_player || 1 != m_player->task_runing) {
        xinfo("cos_player not init ok");
        return;
    }

#if 1
    while(1) {
        co_mutex_lock(m_player->lock);
        if(PLAYER_CMD_NULL == m_player->cmd) {
            m_player->cmd = PLAYER_CMD_RESUME;
            co_mutex_unlock(m_player->lock);
            break;
        }
        co_mutex_unlock(m_player->lock);
        co_msleep(10);
    }
#else
    do {
        co_msleep(10);
    } while(PLAYER_CMD_NULL != m_player->cmd);
    m_player->cmd = PLAYER_CMD_RESUME;
#endif

    // 通知云端设备在播放
    coapi_media_play();

    return;
}

/**
 * @brief 控制播放器下一曲本地音乐
 */
void cos_dev_player_next_local_music(void)
{
    xdebug("cos_dev_player_next_local_music");
    return;
}

/**
 * @brief 控制播放器上一曲本地音乐
 */
void cos_dev_player_prev_local_music(void)
{
    xdebug("cos_dev_player_prev_local_music");
    return;
}

/**
 * @brief 当前播放的音乐类型　
 * @return
 *       0: 播放的是在线音频
 *       1: 播放的是本地音频
 */
int cos_dev_is_play_local_music(void)
{
    xdebug("cos_dev_is_play_local_music");
    return 0;
}

int cos_dev_media_status(media_info *media)
{
    (void)(media);
    xdebug("cos_dev_media_status");
    return 0;
}

/**
 * @brief 获取本地音频的数量
 * @return
 *      n: 本地音频数量
 *      -1: fail
 */
int cos_dev_get_local_song_num(void)
{
    xdebug("cos_dev_get_local_song_num");
    return 100;
}

int cos_dev_get_volume(void)
{
    xdebug("cos_dev_get_volume");
    return 100;
}

static void (*_on_volume_changed)(int);

void cos_dev_set_volume(int volume)
{
    xdebug("cos_dev_set_volume:%d", volume);
    CFG.sbot.volume = volume;
    if (_on_volume_changed) _on_volume_changed(CFG.sbot.volume);
    return;
}

void cos_dev_volume_up(void)
{
    xdebug("cos_dev_volume_up");
    CFG.sbot.volume = ((CFG.sbot.volume + 10) > 100) ? 100 : (CFG.sbot.volume + 10);
    if (_on_volume_changed) _on_volume_changed(CFG.sbot.volume);
    return;
}

void cos_dev_volume_down(void)
{
    xdebug("cos_dev_volume_down");
    CFG.sbot.volume = ((CFG.sbot.volume - 10) < 10) ? 10 : (CFG.sbot.volume - 10);
    if (_on_volume_changed) _on_volume_changed(CFG.sbot.volume);
    return;
}

int cos_dev_is_media_playing(void)
{
    xdebug("cos_dev_get_media_status");
    return isMdedia;
}

void cos_dev_set_media_playing(int status)
{
    isMdedia = status;
}

void cos_dev_on_volume_changed(void (*cb)(int)) { _on_volume_changed = cb; }
