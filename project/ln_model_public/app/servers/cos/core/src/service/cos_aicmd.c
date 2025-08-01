#include "coapi_bindcode.h"
#include "coapi_cmd.h"
#include "coapi_logger.h"
#include "coapi_pf_ext.h"
#include "coapi_timer.h"
#include "coapi_audio.h"
#include "cos_app.h"
#include "cos_player.h"
#include "cos_dev.h"


/**
 * @brief 开关机相关的语音控制指令
 */
void cos_cmd_type_switch(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);

    switch (cmd) {
    case CMD_SWITCH_BOOTUP:         /* 开机*/
        break;
    case CMD_SWITCH_SHUTDOWN:       /* 关机 */
        break;
    case CMD_SWITCH_REBOOT:         /* 重启 */
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 待机唤醒相关的语音控制指令
 */
void cos_cmd_type_standby(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    switch (cmd) {
    case CMD_STANDBY_ON:            /* 休眠 */
        break;
    case CMD_STANDBY_WAKEUP:        /* 唤醒 */
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 音量相关的语音控制指令
 */
void cos_cmd_type_volume(int action)
{
    int cmd = 0, val = 0;

    cmd = coapi_get_ctrl_cmd(action);
    /* 获取音量值 */
    val = coapi_get_ctrl_val(action);

    xdebug("cmd: %d, val:%d", cmd, val);

    switch (cmd) {
    case CMD_VOLUME_UP:             /* 音量加 */
        cos_dev_volume_up();
        break;
    case CMD_VOLUME_DOWN:           /* 音量减 */
        cos_dev_volume_down();
        break;
    case CMD_VOLUME_VAL:            /* 设置音量值 */
        cos_dev_set_volume(val);
        break;
    case CMD_VOLUME_MUTE:           /* 静音 */
        //cos_dev_set_volume(0);
        break;
    case CMD_VOLUME_MAX:            /* 最大音量 */
        cos_dev_set_volume(MAX_VOLUME);
        break;
    case CMD_VOLUME_MIN:            /* 最小音量 */
        cos_dev_set_volume(MIN_VOLUME);
        break;
    case CMD_VOLUME_MUTE_CANCEL:    /* 取消静音 */
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 灯相关的语音控制指令
 */
void cos_cmd_type_led(int action)
{
    int cmd = 0, val = 0;

    cmd = coapi_get_ctrl_cmd(action);

    /* 获取亮度值 */
    val = coapi_get_ctrl_val(action);

    xdebug("cmd: %d, val:%d", cmd, val);
    switch (cmd) {
    case CMD_LED_ON:            /* 开灯 */
        break;
    case CMD_LED_OFF:           /* 关灯 */
        break;
    case CMD_LED_UP:            /* 亮度调高 */
        break;
    case CMD_LED_DOWN:          /* 亮度调低 */
        break;
    case CMD_LED_BLUE:          /* 蓝灯 */
        break;
    case CMD_LED_GREEN:         /*  绿灯 */
        break;
    case CMD_LED_VIOLET:        /* 紫灯 */
        break;
    case CMD_LED_WHITE:         /* 白灯 */
        break;
    case CMD_LED_WARM:          /* 暖光灯 */
        break;
    case CMD_LED_COLD:          /* 冷光灯 */
        break;
    case CMD_LED_SUNLIGHT:      /* 日光灯 */
        break;
    case CMD_LED_MOONLIGHT:     /* 月光灯 */
        break;
    case CMD_LED_BREATING:      /* 呼吸灯 */
        break;
    case CMD_LED_BREATING_UP:   /* 加速呼吸 */
        break;
    case CMD_LED_BREATING_DOWN: /* 减速呼吸 */
        break;
    case CMD_LED_COLORFUL:      /* 七彩灯 */
        break;
    case CMD_LED_BRIGHTNESS_VAL: /* 亮度值 */
        break;
    case CMD_LED_BRIGHTNESS_MAX: /* 亮度最大 */
        break;
    case CMD_LED_BRIGHTNESS_MIN: /* 亮度最低 */
        break;
    case CMD_LED_ORANGE:        //橙灯
        break;
    case CMD_LED_CANDLELIGHT:   //烛光灯
        break;
    case CMD_LED_RHYTHM:        //彩灯律动
        break;
    case CMD_LED_NATURE:        //自然灯
        break;
    case CMD_LED_TUNE_WARM:     //调暖
        break;
    case CMD_LED_TUNE_COLD:     //调冷
        break;
    case CMD_LED_SLEEP_MODE:    //睡眠模式
        break;
    case CMD_LED_READ_MODE:     //阅读模式
        break;
    default:
        break;
    }

    return;
}

/**
 * @brief 运动相关的语音控制指令
 */
void cos_cmd_type_battery(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_BATTERY_CHECK: /* 电量检查 */
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 运动相关的控制指令
 */
void cos_cmd_type_motion(int action)
{
    int cmd = 0, val = 0;

    cmd = coapi_get_ctrl_cmd(action);

    /* 速度值 */
    val = coapi_get_ctrl_val(action);
    xdebug("cmd: %d, val:%d", cmd, val);
    switch (cmd) {
    case CMD_MOTION_ON:             /* 开始运动 */
        break;
    case CMD_MOTION_OFF:            /* 停止运动 */
        break;
    case CMD_MOTION_SPEED_UP:       /* 提高速度 */
        break;
    case CMD_MOTION_SPEED_DOWN:     /* 降低速度 */
        break;
    case CMD_MOTION_SPEED_HIGH:     /* 高速 */
        break;
    case CMD_MOTION_SPEED_LOW:      /* 低速*/
        break;
    case CMD_MOTION_SPEED_MID:      /* 中速 */
        break;
    case CMD_MOTION_DIREC_LEFT:     /* 向左转 */
        break;
    case CMD_MOTION_DIREC_RIGHT:    /* 向右转 */
        break;
    case CMD_MOTION_DIREC_FORWARD:  /* 向前 */
        break;
    case CMD_MOTION_DIREC_BACKWARD: /* 向后 */
        break;
    case CMD_MOTION_SPEED_VAL:      /* 控制速度值 */
        break;
    case CMD_MOTION_SPEED_MAX:      /* 设置最高速度 */
        break;
    case CMD_MOTION_SPEED_MIN:      /* 设置最低速度 */
        break;
    case CMD_MOTION_STAND_AT_ATTENTION:  /* 立正 */
    case CMD_MOTION_STAND_AT_EASE:       /* 稍息 */
    case CMD_MOTION_DIREC_LEFT_GO_N:     /* 往左走N步 */
    case CMD_MOTION_DIREC_RIGHT_GO_N:    /* 往右走N步 */
    case CMD_MOTION_DIREC_FORWARD_GO_N:  /* 往前走N步 */
    case CMD_MOTION_DIREC_BACKWARD_GO_N: /* 往后走N步 */
    case CMD_MOTION_GO_N:                /* 走N步 */
    case CMD_MOTION_TRANSFORM:           /* 变形 */
        break;
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 闹钟铃声相关的控制指令
 */
void cos_cmd_type_ring(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_RING_START:    /* 开启铃声 */
        break;
    case CMD_RING_STOP:     /* 关闭铃声 */
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 播放相关的语音控制指令处理
 */
void cos_cmd_type_player(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_PLAYER_START:      /* 开始播放 */
        break;
    case CMD_PLAYER_STOP:       /* 停止播放 */
        break;
    case CMD_PLAYER_PAUSE:      /* 暂停播放 */
        break;
    case CMD_PLAYER_CONTINUE:   /* 继续播放 */
        break;
    case CMD_PLAYER_PREV:       /* 上一曲 */
		{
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
        break;
    case CMD_PLAYER_NEXT:       /* 下一曲 */
        {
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
        break;
    case CMD_PLAYER_RANDOM:     /* 随机播放 */
        break;
    case CMD_PLAYER_SINGLE:     /* 单曲循环播放 */
        break;
    case CMD_PLAYER_LOOP:       /* 列表循环播放 */
        break;
    case CMD_PLAYER_LOCAL:      /* 本地播放 */
        break;
    default:
        break;
    }

    return;
}

/**
 * @brief 处理特殊指令
 */
static void cos_cmd_type_special(int action, void *data)
{
    (void)(data);
    switch (action) {
    case CMD_WIRELESS_CTRL:
        break;
    case CMD_CODE_BIND:
        coapi_bindcode_start(cos_dev_bindcode_cb);
    default:
        break;
    }
    return;
}

/**
 * @brief AI相关的语音控制指令处理
 */
void cos_cmd_type_ai(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_AI_VAD_ENTER: /* 进入AI的vad连续对讲模式 */
        break;
    case CMD_AI_VAD_EXIT: /* 退出AI的vad连续对讲模式 */
        break;
    default:
        break;
    }

    return;
}

/**
 * @brief 风扇控制相关的语音指令处理
 */
void cos_cmd_type_fan(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_FAN_OPEN: /* 打开风扇 */
        break;
    case CMD_FAN_CLOSE: /* 关闭风扇 */
        break;
    case CMD_FAN_SPEED1: /* 风速1挡 */
        break;
    case CMD_FAN_SPEED2: /* 风速2挡 */
        break;
    case CMD_FAN_SPEED3: /* 风速3挡 */
        break;
    default:
        break;
    }

    return;
}

/**
 * @brief 服务切换控制相关的语音指令处理
 */
void cos_cmd_type_hostchange(int action)
{
    (void)(action);
    return;
}

/**
 * @brief 返回控制相关的语音指令处理
 */
void cos_cmd_type_return(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_RETURN: /* 返回 */
        xdebug("=====返回指令=======");
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 拍照控制相关的语音指令处理
 */
void cos_cmd_type_take_photos(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_TAKE_PHOTO: /* 拍照 */
        xdebug("=====拍照指令=======");
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 风扇控制相关的语音指令处理
 */
void cos_cmd_type_video_chat(int action)
{
    int cmd = 0;

    cmd = coapi_get_ctrl_cmd(action);
    xdebug("cmd: %d", cmd);
    switch (cmd) {
    case CMD_VIDEO_CHAT_START: /* 进入视频聊天 */
        xdebug("=====进入视频聊天指令=======");
        break;
    case CMD_VIDEO_CHAT_STOP: /* 退出视频聊天 */
        xdebug("=====退出视频聊天指令=======");
        break;
    default:
        break;
    }
    return;
}

/**
 * @brief 处理语音控制指令
 */
void cos_cmd_ctrl_cb(int action, char *data)
{
    int type = 0;

    if (action == 0) {
        return;
    }
    type = coapi_get_cmd_type(action);
    switch (type) {
    case CMD_TYPE_SWITCH:
        cos_cmd_type_switch(action);
        break;
    case CMD_TYPE_VOLUME:
        cos_cmd_type_volume(action);
        break;
    case CMD_TYPE_LEDCTRL:
        cos_cmd_type_led(action);
        break;
    case CMD_TYPE_BATCHECK:
        cos_cmd_type_battery(action);
        break;
    case CMD_TYPE_MOTION:
        cos_cmd_type_motion(action);
        break;
    case CMD_TYPE_RING:
        cos_cmd_type_ring(action);
        break;
    case CMD_TYPE_PLAYCTRL:
        cos_cmd_type_player(action);
        break;
    case CMD_TYPE_SPECIAL:
        cos_cmd_type_special(action, data);
        break;
    case CMD_TYPE_AICTRL:
        cos_cmd_type_ai(action);
        break;
    case CMD_TYPY_FANCTRL:
        cos_cmd_type_fan(action);
        break;
    case CMD_TYPE_HOST_CHANGCTRL:
        cos_cmd_type_hostchange(action);
        break;
    case CMD_TYPE_RETURNCTRL:
        cos_cmd_type_return(action);
        break;
    case CMD_TYPE_TAKEPHOTOCTRL:
        cos_cmd_type_take_photos(action);
        break;
    case CMD_TYPE_VIDEOCHATCTRL:
        cos_cmd_type_video_chat(action);
        break;

    default:
        break;
    }

    return;
}

