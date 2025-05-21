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
}

typedef enum smartbot_packet_indicator
{
    SBOT_PKT_INDI_START = 0,
    SBOT_PKT_INDI_MID   = 1,
    SBOT_PKT_INDI_STOP  = 2,
}
sbot_pkt_indi_t;

int smartbot_init(void);

int smartbot_external_wakeup(void);

int smartbot_audio_play_local(sbot_audio_res_t res);

int smartbot_audio_play_stream(void);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_H */