#ifndef __SMARTBOT_CMD_H
#define __SMARTBOT_CMD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "ln_compiler.h"

struct __PACKED__ sbot_cmd_version_query {
    uint8_t cmd;
};

struct __PACKED__ sbot_cmd_version_query_resp {
    uint8_t cmd;
    uint8_t query_type;
    uint16_t reserved;
    uint8_t version[0];
};

struct __PACKED__ sbot_cmd_version_confirm {
    uint8_t cmd;
    uint8_t setcode;
};

struct __PACKED__ sbot_cmd_mic_config {
    uint8_t cmd;
    uint32_t sample_rate;
    uint8_t bit;
    uint8_t channels;
    uint8_t dB;
    uint8_t format;
    uint32_t max_recv_len;
};

struct __PACKED__ sbot_cmd_mic_config_resp {
    uint8_t cmd;
    uint8_t retcode;
};

struct __PACKED__ sbot_cmd_spk_config {
    uint8_t cmd;
    uint32_t sample_rate;
    uint8_t bit;
    uint8_t volume;
    uint8_t format;
    uint32_t max_send_len;
};

struct __PACKED__ sbot_cmd_spk_config_resp {
    uint8_t cmd;
    uint8_t retcode;
    uint32_t max_send_len;
};

struct __PACKED__ sbot_cmd_offline_config {
    uint8_t cmd;
    uint8_t subcmd;
    uint8_t on;
};

struct __PACKED__ sbot_cmd_offline_config_resp {
    uint8_t cmd;
    uint8_t subcmd;
    uint8_t retcode;
};

struct __PACKED__ sbot_cmd_offline_config_vad_sensitivity {
    uint8_t cmd;
    uint8_t subcmd;
    uint8_t playing_sensitivity;
    uint8_t silence_sensitivity;
};

struct __PACKED__ sbot_cmd_offline_config_env_sound_pressure {
    uint8_t cmd;
    uint8_t subcmd;
    uint8_t threshold;
};

struct __PACKED__ sbot_cmd_offline_config_asr_gain {
    uint8_t cmd;
    uint8_t subcmd;
    uint8_t gain;
};

struct __PACKED__ sbot_cmd_spk_data {
    uint8_t cmd;
    uint8_t indicator;
    uint32_t pkt_cnt;
    uint8_t data[0];
};

struct __PACKED__ sbot_cmd_spk_data_resp {
    uint8_t cmd;
    uint8_t retcode;
    uint32_t pkt_cnt;
};

struct __PACKED__ sbot_cmd_mic_data {
    uint8_t cmd;
    uint8_t indicator;
    uint8_t data[0];
};

struct __PACKED__ sbot_cmd_timeout_event {
    uint8_t cmd;
    uint32_t event;
};

struct __PACKED__ sbot_cmd_wakeup_event {
    uint8_t cmd;
    uint32_t event;
};

struct __PACKED__ sbot_cmd_wakeup_confirm {
    uint8_t cmd;
    uint8_t setcode;
};

struct __PACKED__ sbot_cmd_event_notify {
    uint8_t cmd;
    uint32_t event;
};

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_CMD_H */