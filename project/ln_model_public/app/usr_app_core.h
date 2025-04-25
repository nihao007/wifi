/**
 * @file   usr_app_core.h
 * @brief  用户应用核心头文件
 */

#ifndef __USR_APP_CORE_H__
#define __USR_APP_CORE_H__

#include <stdint.h>

// 事件id
typedef enum {
    GET_MCU_VERSION_CMD = 0x1,
    SET_MIC_PARAM_CMD,
    SET_SPK_PARAM_CMD,
    SET_AWAKE_GPIO_CMD,
    SEND_MIC_DATA_CMD,
    RECV_SPK_DATA_CMD,
    SET_OFFLINE_VOICE_CONFIG_CMD,
    OFFLINE_WAKEUP_CMD,
} SMARTBOT_CMD;

typedef struct {
    uint32_t    sample_rate;
    uint8_t     bit;
    uint8_t     channels;
    uint8_t     mic_gain;
    uint8_t     format;
    uint32_t    max_recv_len;
} __attribute__((packed)) MIC_CONFIG;

typedef struct {
    uint32_t    sample_rate;
    uint8_t     bit;
    uint8_t     spk_volume;
    uint8_t     format;
    uint32_t    max_send_len;
} __attribute__((packed)) SPK_CONFIG;

typedef struct {
    uint8_t    sub_cmd;
    uint8_t    data_mod;
    uint8_t    mic_data;
} __attribute__((packed)) MIC_DATA_FRAME;

typedef struct {
    uint8_t     sub_cmd;
    uint8_t     data_mod;
    uint8_t     spk_data;
} __attribute__((packed)) SPK_DATA_FRAME;


/**
 * @brief 初始化用户应用
 *
 * 初始化串口并启动应用线程，实现与MCU的通信
 *
 * @param port     串口端口号
 * @param baudrate 波特率
 * @return int32_t 0表示成功，非0表示失败
 */
int32_t usr_app_init(uint8_t port, uint32_t baudrate);

/**
 * @brief 发送喇叭播放数据
 *
 * @param data       音频数据
 * @param data_len   数据长度
 * @param frame_type 帧类型 (0:首帧, 1:中间帧, 2:尾帧)
 * @return int32_t   0表示成功，非0表示失败
 */
int32_t usr_app_send_spk_data(uint8_t *data, uint16_t data_len, uint8_t frame_type);

/**
 * @brief 停止用户应用
 *
 * @return int32_t 0表示成功，非0表示失败
 */
int32_t usr_app_stop(void);


typedef enum audio_resource
{
    AUDIO_RESOURCE_WAKEUP,
    AUDIO_RESOURCE_BATLOW,
    AUDIO_RESOURCE_CONNECTED,
    AUDIO_RESOURCE_NETCFG,
    AUDIO_RESOURCE_NETCFGDONE,
    AUDIO_RESOURCE_NETCFGFAILED,
    AUDIO_RESOURCE_MAX,
}
audio_resource_t;

int user_app_play_local(audio_resource_t res);

#endif // __USR_APP_CORE_H__
