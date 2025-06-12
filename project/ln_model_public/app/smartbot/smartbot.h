#ifndef __SMARTBOT_H
#define __SMARTBOT_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum smartbot_audio_resource
{
    SBOT_AUDIO_RES_WAKEUP,
    SBOT_AUDIO_RES_BATLOW,
    SBOT_AUDIO_RES_CONNECTED,
    SBOT_AUDIO_RES_NETCFG,
    SBOT_AUDIO_RES_NETCFGDONE,
    SBOT_AUDIO_RES_NETCFGFAILED,
    SBOT_AUDIO_RES_MODE_VAD_CONV,
    SBOT_AUDIO_RES_MODE_LONGPRSS_CONV,
    SBOT_AUDIO_RES_MODE_CLICK_CONV,
    SBOT_AUDIO_RES_MODE_AWK_CONV,
    SBOT_AUDIO_RES_MAX,
}
sbot_audio_res_t;

#define SBOT_AUDIO_RES_TABLE        \
{                                   \
    &audio_res_wakeup,              \
    &audio_res_batlow,              \
    &audio_res_connected,           \
    &audio_res_netcfg,              \
    &audio_res_netcfgdone,          \
    &audio_res_netcfgfailed,        \
    &audio_res_mode_vad,            \
    &audio_res_mode_longpress,      \
    &audio_res_mode_click,          \
    &audio_res_mode_awk,            \
}

typedef enum smartbot_packet_indicator
{
    SBOT_PKT_INDI_START = 0,
    SBOT_PKT_INDI_MID   = 1,
    SBOT_PKT_INDI_STOP  = 2,
}
sbot_pkt_indi_t;

typedef enum smartbot_offline_sub_command
{
    SBOT_OFFLINE_SUBCMD_MIC         = 0x01,
    SBOT_OFFLINE_SUBCMD_WAKEUP      = 0x03,
    SBOT_OFFLINE_SUBCMD_VAD         = 0x04,
    SBOT_OFFLINE_SUBCMD_WAKE_NOTIFY = 0x05,
    SBOT_OFFLINE_SUBCMD_RESET_TMO   = 0x06,
    SBOT_OFFLINE_SUBCMD_SET_KWS_TMO = 0x07,
}
sbot_offline_subcmd_t;

int smartbot_init(void);

int smartbot_load_mode(void);

int smartbot_set_offline_config(sbot_offline_subcmd_t subcmd, uint8_t on);

int smartbot_audio_play_local(sbot_audio_res_t res);

int smartbot_audio_play_stream(void);

int smartbot_audio_set_volume(uint8_t vol);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_H */