#ifndef __SMARTBOT_PROTOCOL_H
#define __SMARTBOT_PROTOCOL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "smartbot_def.h"

int sbot_proto_init(void);
int sbot_proto_resync(void);
void sbot_proto_input(uint8_t *data, uint16_t size);
void sbot_proto_output_register(int (*on_output)(uint8_t *, uint16_t));
void sbot_proto_on_event_register(int (*on_event)(sbot_event_t, uint8_t *, uint16_t));
void sbot_proto_on_flowctrl_ready(bool (*is_io_ready)(void));

int sbot_query_info(void);
int sbot_query_confirm(bool succ);
int sbot_set_mic_config(void);
int sbot_set_spk_config(void);
int sbot_set_spk_volume(uint8_t volume);
uint8_t sbot_get_spk_volume(void);
int sbot_set_spk_format(uint8_t format);
int sbot_set_spk_startstop(bool start);
int sbot_set_spk_data(const uint8_t *data, uint32_t size);
int sbot_set_spk_data_is_working(void);
int sbot_set_mic_onoff(bool on);
int sbot_set_kws_tmo(uint8_t timeout);
int sbot_set_vad_onoff_or_threshold(uint8_t on_or_threshold);
int sbot_set_vad_sensitivity(uint8_t sensitivity);
int sbot_set_mic_pickup_period(uint8_t period);
int sbot_set_awk_onoff(bool on);
int sbot_set_wakeup_notify(void);
int sbot_set_deactivate(void);
int sbot_confirm_wakeup(void);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_PROTOCOL_H */
