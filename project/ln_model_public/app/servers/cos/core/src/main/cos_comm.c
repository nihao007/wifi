#include "coapi_audio.h"
#include "coapi_cmd.h"
#include "coapi_devctrl.h"
#include "coapi_devsta.h"
#include "coapi_funchub.h"
#include "coapi_logger.h"
#include "coapi_media.h"
#include "coapi_ota.h"
#include "coapi_pf_ext.h"
#include "coapi_sync.h"
#include "coapi_timer.h"

#include "cos_speech_plus.h"
#include "cos_aicmd.h"
#include "cos_dev.h"
#include "cos_dps.h"
#include "cos_player.h"
#include "cos_skills_manager.h"

#define CONF_COMM_DEBUG

static void cos_sync_callback(int cmdid, sync_item *sync, int seq)
{
    (void)(seq);
    /* 用于标记是否反馈或者请求云端 */
    int cbcmd = 0;

    if (cmdid == 0 || sync == NULL) {
        return;
    }

    xdebug("cmdid:%x", cmdid);
    if (cmdid & SYNC_MEDIA_PAUSE) {
        if (1) {
            /* 设备处于播放状态,此处需根据实际做判断修改 */
            /* 通知云端设备播放器暂停 */
            //coapi_media_pause();
            /* 设备执行暂停动作 */
            cos_dev_player_pause();
        } else {
            /* 通知云端设备播放器播放 */
            //coapi_media_play();
            /* 设备执行播放动作 */
            // dev_player_play();
            cos_dev_player_resume();
        }
    }

    if (cmdid & SYNC_MEDIA_STOP) {
        /*
         * 通知云端播放列表会被清空
         */
        //coapi_media_stop();

        /* 设备执行停止播放动作 */
        cos_dev_player_stop();
    }

    if (cmdid & SYNC_MEDIA_PREV) {
        if (cos_dev_is_play_local_music()) {
            /* 播放的是本地内容 */
            cos_dev_player_prev_local_music();
        } else {
            /*
             * 请求云端下发上一曲
             */
            coapi_audio_prev();
        }
    }

    if (cmdid & SYNC_MEDIA_NEXT) {
        if (cos_dev_is_play_local_music()) {
            /* 播放的是本地内容 */
            cos_dev_player_next_local_music();
        } else {
            /*
             * 请求云端下发下一曲
             */
            coapi_audio_next();
        }
    }

    if (cmdid & SYNC_VOLUME_UP) {
        cos_dev_volume_up();
    }

    if (cmdid & SYNC_VOLUME_DOWN) {
        cos_dev_volume_down();
    }

    if (cmdid & SYNC_MEDIA_STATUS) {
        media_info info;
        memset(&info, 0, sizeof(media_info));
        /* 根据实际播放信息meida */
#if 0
        info.type = TYPE_AI;
        info.seq = 0;
        info.status = TYPEER_PLAY;
        info.mode = PLAY_MODE_CIRCUL;
        info.position = 60;
        info.duration = 360;
#else
        cos_dev_media_status(&info);
#endif
        coapi_media_start(&info);
    }

    if (cmdid & SYNC_BATTERY) {
        sync->state.battery = cos_dev_get_battery();
        cbcmd |= SYNC_BATTERY;
    }

    if (cmdid & SYNC_CHILDLOCK) {
        /**
         * 云端设置童锁状态
         */
        if (sync->state.childlock == CHILDLOCK_OPEN) {
            cos_dev_childlock_open();
        } else if (sync->state.childlock == CHILDLOCK_CLOSE) {
            cos_dev_childlock_close();
        } else {
            /* 云端给设备端设置状态 */
            sync->state.childlock = -1;
            cbcmd |= SYNC_CHILDLOCK;
        }
    }

    if (cmdid & SYNC_STORAGE) {
        int cap_all = 0;  /* 存储总容量 */
        int cap_free = 0; /* 可用容量 */

        /* 单位是M */
        cos_dev_get_storage(&cap_all, &cap_free);
        sync->state.storage = (cap_all << 16 | cap_free);
        cbcmd |= SYNC_STORAGE;
    }

    if (cmdid & SYNC_SONG_NUM) {
        sync->state.song_num = cos_dev_get_local_song_num();
        cbcmd |= SYNC_SONG_NUM;
    }

    if (cmdid & SYNC_VOL) {
        /**
         * < 0 表示获取音量大小
         * > 0 表示设置音量大小
         * 音量等级分为: 1 —— 100
         * 可通过线性转换成实际的音量等级
         */
        if (sync->state.volume < 0) {
            sync->state.volume = cos_dev_get_volume();
            cbcmd |= SYNC_VOL;
        } else {
            cos_dev_set_volume(sync->state.volume);
        }
    }

    if (cmdid & SYNC_CHARGE) {
        sync->state.charge = cos_dev_get_charge();
        cbcmd |= SYNC_CHARGE;
    }

    if (cmdid & SYNC_OTA_STATUS) {
        int status = cos_dev_ota_status();
        switch (status) {
        case OTA_SUCCESS:
            coapi_ota_success();
            break;
        case OTA_FAIL:
            coapi_ota_fail();
            break;
        case OTA_NONE:
            coapi_ota_none();
            break;
        default:
            if (status > 0 && status <= 100)
                coapi_ota_process(status);
            break;
        }
    }

    if (cmdid & SYNC_LED) {

    }

    if (cmdid & SYNC_ONOFF) {
        cos_dev_power_onoff();
    }

    if (cmdid & SYNC_FACTORY) {
        cos_dev_factory();
    }

    if (cbcmd == 0) {
        return;
    }

    sync->cmdid = cbcmd;

#ifdef CONF_COMM_DEBUG
    xdebug("*************************************************************************");
    xdebug("*************************** COAPI COMM INFO *****************************");
    xdebug("*************************************************************************");

    xdebug("sync->cmdid: %d", sync->cmdid);
    xdebug("sync->status: %d", sync->status);
    if (NULL != sync->json) {
        xdebug("sync->json: %p", sync->json);
    }
    xdebug("sync->state.volume: %d", sync->state.volume);
    xdebug("sync->state.childlock: %d", sync->state.childlock);
    xdebug("sync->state.battery: %d", sync->state.battery);
    xdebug("sync->state.storage: %d", sync->state.storage);
    xdebug("sync->state.song_num: %d", sync->state.song_num);
    xdebug("sync->state.charge: %d", sync->state.charge);

    xdebug("*************************************************************************");
    xdebug("****************************** END **************************************");
    xdebug("*************************************************************************");
#endif

    coapi_sync_cmd(cbcmd, sync);

    return;
}

static void cos_timer_callback(timer_info **timer, char *event, int cnt, int status, int tick, unsigned char mode, int seq)
{
    (void)(event);
    (void)(seq);
    if (timer == NULL)
        return;

    xdebug("cnt: %d status: %d, mode: %d, tick: %d", cnt, status, mode, tick);

    if (cnt < 0) {
        xdebug("request timer err");
        return;
    }

    if (cnt == 0) {
        xdebug("no timer");
        return;
    }

    /* 模式A */

    if (mode == TIMER_MODE_A) {
#ifdef CONF_COMM_DEBUG
        if ((*timer)->alarmid)
            xdebug("alarmid: %s", (*timer)->alarmid);
        if ((*timer)->date)
            xdebug("date: %s", (*timer)->date);
        if ((*timer)->time)
            xdebug("time: %s", (*timer)->time);
        if ((*timer)->toneurl)
            xdebug("toneurl: %s", (*timer)->toneurl);
        if ((*timer)->audiourl)
            xdebug("audiourl: %s", (*timer)->audiourl);
        if ((*timer)->wcmd)
            xdebug("wcmd: %s", (*timer)->wcmd);
        xdebug("action: %d", (*timer)->action);
        xdebug("minite: %d", (*timer)->minite);
        xdebug("nap: %d", (*timer)->nap);
        xdebug("zone: %d", (*timer)->zone);
        xdebug("eventid: %d", (*timer)->eventid);
#endif
        /* play (*timer)->toneurl */
        /* play (*timer)->audiourl */

        /* 执行定时控制指令 */
        cos_cmd_ctrl_cb((*timer)->action, (*timer)->wcmd);

        cos_dev_player_stop();
        cos_dev_player_start((*timer)->toneurl, (*timer)->audiourl, PLAY_TYPE_NET);

    } else if (mode == TIMER_MODE_B) { /* 模式B */

#ifdef CONF_COMM_DEBUG
        int i = 0;
        for (i = 0; i < cnt; i++) {
            xdebug("timer[%d]->alarmid: %s", i, timer[i]->alarmid);
            xdebug("timer[%d]->date: %s", i, timer[i]->date);
            xdebug("timer[%d]->time: %s", i, timer[i]->time);
            xdebug("timer[%d]->toneurl: %s", i, timer[i]->toneurl);
            xdebug("timer[%d]->audiourl: %s", i, timer[i]->audiourl);
            xdebug("timer[%d]->wcmd: %s", i, timer[i]->wcmd);
            xdebug("timer[%d]->action: %d", i, timer[i]->action);
            xdebug("timer[%d]->minite: %d", i, timer[i]->minite);
            xdebug("timer[%d]->nap: %d", i, timer[i]->nap);
            xdebug("timer[%d]->zone: %d", i, timer[i]->zone);
            xdebug("timer[%d]->eventid: %d", i, timer[i]->eventid);
        }
#endif
    }

    return;
}

static void cos_audio_callback(audio_info *audio, int status, int seq)
{
    (void)(seq);
    if (audio == NULL) {
        return;
    }

#ifdef CONF_COMM_DEBUG
    xdebug("status: %d", status);
    xdebug("audio->type: %d", audio->type);
    xdebug("audio->seq: %d", audio->seq);
    xdebug("audio->toneurl: %s", audio->toneurl);
    xdebug("audio->audiourl: %s\n", audio->audiourl);
    xdebug("audio->out: %s\n", audio->out);
    xdebug("audio->chattype: %d\n", audio->chattype);
    xdebug("audio->eventid: %d\n", audio->eventid);
    xdebug("audio->funcid: %d\n", audio->funcid);
#endif

    switch (audio->type) {
    case TYPE_CUR:
        cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
        break;
    case TYPE_AI: /* 此处为AI上下曲续播，非AI语音对讲 */
        xdebug("audio->funcid: %d\n",audio->funcid);
        //cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
        break;
    case TYPE_PUSH:
        xdebug("audio->funcid: %d\n",audio->funcid);
        cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
        break;
    case TYPE_DAILY:
        cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
        break;
    case TYPE_FMLYCHAT:
        switch (audio->chattype) {
        case CHAT_TYPE_TEXT:
            xdebug("文字信息");
            break;
        case CHAT_TYPE_AUDIO:
            xdebug("语音信息");
            cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
            break;
        case CHAT_TYPE_PIC:
            xdebug("图片信息");
            break;
        case CHAT_TYPE_VIDEO:
            xdebug("视频信息");
            break;
        case CHAT_TYPE_EMOJI:
            xdebug("表情信息");
            break;
        }
        break;
    case TYPE_GUYCHAT:
        cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
        break;
    case TYPE_TIMER:
        cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
        break;
    case TYPE_FUNCHUB:
        switch (audio->funcid) {
        case FUNC_ID_AREQ_RADIO:
            //cos_dev_player_playstart(audio);
            break;
        }
        break;
    case TYPE_PUSHTTS:
        cos_dev_player_start(audio->toneurl, audio->audiourl, PLAY_TYPE_NET);
        break;
    default:
        break;
    }

    return;
}

static void cos_ota_callback(ota_info *ota, int status)
{
    if (ota == NULL)
        return;

#ifdef CONF_COMM_DEBUG
    xdebug("\nstatus: %d", status);
    xdebug("ota->action: %d", ota->action);
    xdebug("ota->endflag: %d", ota->endflag);
    xdebug("ota->mode: %d", ota->mode);
    xdebug("ota->offset: %d", ota->offset);
    xdebug("ota->size: %d", ota->size);
    xdebug("ota->data: %s", ota->data);
    xdebug("ota->md5: %s", ota->md5);
    xdebug("ota->version: %s\n", ota->version);
    xdebug("ota->detail: %s\n", ota->detail);
    xdebug("ota->appkey: %s\n", ota->appkey);
    xdebug("ota->devid: %s\n", ota->devid);
#endif

    if (ota->action == OTA_ACTION_NEW_VERSION) {
        /**
         * 检查到新版本
         * 新的版本号: ota->version
         */
    } else if (ota->action == OTA_ACTION_NO_NEW_VERSION) {
        /* 无升级版本,当前版本是最新的版本 */
    } else if (ota->action == OTA_ACTION_LOAD_PKG) {
        /* 处理升级包,下发OTA升级包数据 */
    } else {
        /* null */
    }

    return;
}

static void cos_json_callback(char *str, int len, int seq)
{
    (void)(len);
    (void)(seq);
    if (str == NULL)
        return;

#ifdef CONF_COMM_DEBUG
    xtrace("JSON: %s", str);
#endif

    return;
}

static void cos_media_callback(media_info *media, int status, int seq)
{
    (void)(seq);
    if (media == NULL) {
        return;
    }

#ifdef CONF_COMM_DEBUG
    xdebug("status: %d", status);
    xdebug("media mode: %d", media->mode);
    xdebug("media position: %d", media->position);
    xdebug("media status: %d", media->status);
    xdebug("media action: %d", media->action);
#endif

    return;
}

static void cos_funchub_callback(funchub_info *info, int seq)
{
    if (info == NULL) {
        return;
    }

    xdebug("info->func: %d seq：%d", info->func, seq);
    if (info->data != NULL) {
        xdebug("info->data_len:%d info->data: %s", co_strlen(info->data), info->data);
    }

    switch (info->func) {
    case FUNC_ID_ECI_WEATHER:
        /*do sth*/
        break;
    case FUNC_ID_ECI_DATE:
        break;
    case FUNC_ID_AREQ_STORY:
    case FUNC_ID_AREQ_SONG:
    case FUNC_ID_AREQ_ENGLISH:
    case FUNC_ID_AREQ_POETRY:
    case FUNC_ID_AREQ_SINOLOGY:
    case FUNC_ID_AREQ_HABIT:
        break;
    case FUNC_ID_ECI_TRANSL_TTS:
        break;
    case FUNC_ID_ECI_MSG_NOTICE:
        /* 处理消息推送,用户套餐服务通知,如订单购买，到期到数等 */
        break;
    case FUNC_ID_ECI_SCAN_RECORD_UPLOAD:
        /* 处理扫读记录上传返回 */
    case FUNC_ID_ECI_INTENSIVE_REVIEW:
        /* 处理强化复习上传返回 */
        break;
    case FUNC_ID_ECI_WORD_SEGMENTATION:
        /* 处理在线分词结果 */
        break;
    case FUNC_ID_ECI_ORA_EVA_CONTENT:
        /* 处理口语评测内容获取 */
        break;
    case FUNC_ID_ECI_ONLINE_DICTION:
        /* 在线词典 */
        break;
    case FUNC_ID_ECI_IPA:
        /* 国际音标 */
        break;
    case FUNC_ID_ECI_SPEECH_PLUS:
        {
            cos_skill_res_pull_cbk_t res_pull_cbk = NULL;
            res_pull_cbk = cos_skill_res_pull_cbk_match((char*)(cos_skill_current_active_skill_get()));
            if (res_pull_cbk != NULL) {
                res_pull_cbk(info);
            } else {
                cos_speech_plus_res_pull_cbk(info);
            }
        }
        break;
    default:
        break;
    }
}


void cos_comm_init(void)
{
    cos_audio_player_init();
    cos_skills_manager_init();

    coapi_sync_init(cos_sync_callback);
    coapi_ota_init(cos_ota_callback, OTA_MODE_PKG);
    coapi_timer_init(cos_timer_callback, TIMER_MODE_A);
    coapi_audio_init(cos_audio_callback);
    coapi_json_init(cos_json_callback);
    coapi_media_init(cos_media_callback);
    coapi_funchub_init(cos_funchub_callback);

    cos_dev_ctrl_init();
}

int cos_comm_deinit(void)
{
    cos_dev_ctrl_deinit();
    coapi_funchub_deinit();
    coapi_media_deinit();
    coapi_audio_deinit();
    coapi_timer_deinit();
    coapi_sync_deinit();

    return 0;
}
