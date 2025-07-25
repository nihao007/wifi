#ifndef _COAPI_CMD_H_
#define _COAPI_CMD_H_

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CMD_TYPE_SPECIAL = 0,    /* 处理特殊指令 */
    CMD_TYPE_SWITCH = 101,   /* 开关机相关的语音控制指令 */
    CMD_TYPE_STANDBY,        /* 待机唤醒相关的语音控制指令 */
    CMD_TYPE_VOLUME,         /* 音量相关的语音控制指令 */
    CMD_TYPE_LEDCTRL,        /* 灯相关的语音控制指令 */
    CMD_TYPE_BATCHECK,       /* 电量相关的语音控制指令 */
    CMD_TYPE_MOTION,         /* 运动相关的控制指令 */
    CMD_TYPE_RING,           /* 闹钟铃声相关的控制指令 */
    CMD_TYPE_PLAYCTRL,       /* 播放相关的语音控制指令处理 */
    CMD_TYPE_AICTRL,
    CMD_TYPY_FANCTRL,
    CMD_TYPE_HOST_CHANGCTRL,
    CMD_TYPE_RETURNCTRL,
    CMD_TYPE_TAKEPHOTOCTRL,
    CMD_TYPE_VIDEOCHATCTRL,
    CMD_TYPE_WIRELESS = 0xff,
} cmd_type;

typedef enum {
    CMD_SWITCH_BOOTUP = 1,     /* 开机*/
    CMD_SWITCH_SHUTDOWN,       /* 关机 */
    CMD_SWITCH_REBOOT,         /* 重启 */
} cmd_switch_ctrl;

typedef enum {
    CMD_STANDBY_ON = 1,        /* 休眠 */
    CMD_STANDBY_WAKEUP,        /* 唤醒 */
} cmd_standby_ctrl;

typedef enum {
    CMD_VOLUME_UP = 1,         /* 音量加 */
    CMD_VOLUME_DOWN,           /* 音量减 */
    CMD_VOLUME_VAL,            /* 设置音量值 */
    CMD_VOLUME_MUTE,           /* 静音 */
    CMD_VOLUME_MAX,            /* 最大音量 */
    CMD_VOLUME_MIN,            /* 最小音量 */
    CMD_VOLUME_MUTE_CANCEL,    /* 取消静音 */
} cmd_volume_ctrl;

typedef enum {
    CMD_LED_ON = 1, 		 	/* 开灯 */
    CMD_LED_OFF,				/* 关灯 */
    CMD_LED_UP,					/* 亮度调高 */
    CMD_LED_DOWN,				/* 亮度调低 */
    CMD_LED_BLUE,				/* 蓝灯 */
    CMD_LED_RED,				/* 红灯 */
    CMD_LED_GREEN,				/*  绿灯 */
    CMD_LED_YELLOW,				/* 黄灯 */
    CMD_LED_VIOLET,				/* 紫灯 */
    CMD_LED_WHITE,				/* 白灯 */
    CMD_LED_WARM,				/* 暖光灯 */
    CMD_LED_COLD,				/* 冷光灯 */
    CMD_LED_SUNLIGHT,			/* 日光灯 */
    CMD_LED_MOONLIGHT,			/* 月光灯 */
    CMD_LED_BREATING,			/* 呼吸灯 */
    CMD_LED_BREATING_UP,      	/* 加速呼吸 */
    CMD_LED_BREATING_DOWN,      /* 减速呼吸 */
    CMD_LED_COLORFUL,			/* 七彩灯 */
    CMD_LED_BRIGHTNESS_VAL,		/* 亮度值 */
    CMD_LED_BRIGHTNESS_MAX,     /* 亮度最大 */
    CMD_LED_BRIGHTNESS_MIN,     /* 亮度最低 */
    CMD_LED_ORANGE,			    /* 橙灯 */
    CMD_LED_CANDLELIGHT,	    /* 烛光灯 */
    CMD_LED_RHYTHM,			    /* 彩灯律动 */
    CMD_LED_NATURE,			    /* 自然灯 */
    CMD_LED_TUNE_WARM,		    /* 调暖 */
    CMD_LED_TUNE_COLD,		    /* 调冷 */
    CMD_LED_SLEEP_MODE,		    /* 睡眠模式 */
    CMD_LED_READ_MODE,		    /* 阅读模式 */
    CMD_LED_NIGHT_LIGHT,	    /* 夜灯模式 */
} cmd_led_ctrl;

typedef enum {
    CMD_BATTERY_CHECK = 1,
} cmd_bat_ctrl;


typedef enum {
   CMD_MOTION_ON = 1, 			/* 开始运动 */
   CMD_MOTION_OFF,				/* 停止运动 */
   CMD_MOTION_SPEED_UP,			/* 提高速度 */
   CMD_MOTION_SPEED_DOWN,		/* 降低速度 */
   CMD_MOTION_SPEED_HIGH,		/* 高速 */
   CMD_MOTION_SPEED_LOW,		/* 低速*/
   CMD_MOTION_SPEED_MID,		/* 中速 */
   CMD_MOTION_DIREC_LEFT,		/* 向左转 */
   CMD_MOTION_DIREC_RIGHT,		/* 向右转 */
   CMD_MOTION_DIREC_FORWARD,	/* 向前 */
   CMD_MOTION_DIREC_BACKWARD,	/* 向后 */
   CMD_MOTION_SPEED_VAL,		/* 控制速度值 */
   CMD_MOTION_SPEED_MAX,		/* 设置最高速度 */
   CMD_MOTION_SPEED_MIN,		/* 设置最低速度 */
   CMD_MOTION_STAND_AT_ATTENTION,
   CMD_MOTION_STAND_AT_EASE,
   CMD_MOTION_DIREC_LEFT_GO_N,
   CMD_MOTION_DIREC_RIGHT_GO_N,
   CMD_MOTION_DIREC_FORWARD_GO_N,
   CMD_MOTION_DIREC_BACKWARD_GO_N,
   CMD_MOTION_GO_N,
   CMD_MOTION_TRANSFORM
} cmd_motion_ctrl;

typedef enum {
   CMD_WIRELESS_CTRL = 0xff,  	/* 无线控制 */
   CMD_ALARM_UPDATE = 0xfe,	  	/* 更新闹铃 */
   CMD_CODE_BIND = 0xfd,
   CMD_DEVCTRL_DPS = 0xfc,
} cmd_spe_ctrl;

typedef enum {
   CMD_RING_START = 1,    		/* 开启铃声 */
   CMD_RING_STOP,				/* 关闭铃声 */
} cmd_ring_ctrl;

typedef enum {
   CMD_AI_VAD_ENTER = 1,
   CMD_AI_VAD_EXIT,
} cmd_ai_ctrl;

typedef enum {
   CMD_PLAYER_START = 1,		/* 开始播放 */
   CMD_PLAYER_STOP,				/* 停止播放 */
   CMD_PLAYER_PAUSE,			/* 暂停播放 */
   CMD_PLAYER_CONTINUE,			/* 继续播放 */
   CMD_PLAYER_PREV,				/* 上一曲 */
   CMD_PLAYER_NEXT,				/* 下一曲 */
   CMD_PLAYER_RANDOM,			/* 随机播放 */
   CMD_PLAYER_SINGLE,			/* 单曲循环播放 */
   CMD_PLAYER_LOOP,				/* 列表循环播放 */
   CMD_PLAYER_LOCAL,			/* 本地播放 */
} cmd_player_ctrl;

typedef enum {
   CMD_FAN_OPEN = 1,
   CMD_FAN_CLOSE,
   CMD_FAN_SPEED1,
   CMD_FAN_SPEED2,
   CMD_FAN_SPEED3,
} cmd_fan_ctrl;

typedef enum {
   CMD_TAKE_PHOTO = 1,
} cmd_takephoto_ctrl;

typedef enum {
   CMD_RETURN = 1,
} cmd_return_ctrl;

typedef enum {
   CMD_VIDEO_CHAT_START = 1,
   CMD_VIDEO_CHAT_STOP,
} cmd_video_chat_ctrl;

int coapi_get_cmd_type(int action);
int coapi_get_ctrl_cmd(int action);
int coapi_get_ctrl_val(int action);

#ifdef __cplusplus
} /* "C" */
#endif

#endif
