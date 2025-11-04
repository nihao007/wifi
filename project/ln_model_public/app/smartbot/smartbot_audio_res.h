#ifndef __AUDIO_RES_H
#define __AUDIO_RES_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "smartbot_def.h"

typedef struct audio_res
{
    uint8_t *base;
    uint8_t *end;
    uint8_t framesize;
    sbot_audio_fmt_t format;
}
sbot_audio_res_t;

/* Audio resource IDs */
typedef enum
{
    AUDIO_RES_BATLOW = 0,       // 电量低，请充电
    AUDIO_RES_FMT_NOT_SUPPORT,  // 当前音频流格式不支持
    AUDIO_RES_CONNECTED,        // 我已联网，让我们开始对话吧
    AUDIO_RES_NETCFG,           // 正在配网中
    AUDIO_RES_NETCFGDONE,       // 已收到配网信息，请稍等
    AUDIO_RES_NETCFGFAILED,     // 配网失败
    AUDIO_RES_NETUNSTABLE,      // 网络波动，让我继续吧
    AUDIO_RES_NETANOMALY,       // 网络异常请检查
    AUDIO_RES_MODE_AWK,         // 唤醒对话模式
    AUDIO_RES_MODE_CLICK,       // 按键对话模式
    AUDIO_RES_MODE_LONGPRESS,   // 长按对话模式
    AUDIO_RES_MODE_VAD,         // 随意对话模式
    AUDIO_RES_MODE_QA,          // 问答模式
    AUDIO_RES_MAX,              // 当前 AUDIO_RES_MAX = 13
    AUDIO_RES_TIMEOUT = 15,     // 唤醒超时提醒
    AUDIO_RES_WAKEUP = 100,     // 唤醒默认提醒
}
sbot_audio_res_id_t;

sbot_audio_res_t* sbot_audio_res_get(sbot_audio_res_id_t id);
void sbot_audio_res_init(const uint8_t *bin_data);

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_RES_H */