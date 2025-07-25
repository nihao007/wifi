#ifndef __SMARTBOT_H
#define __SMARTBOT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "common.h"
#include "audio_res.h"
#include "smartbot_def.h"

int smartbot_init(void);

void smartbot_on_output(int (*output)(uint8_t *, uint16_t));

void smartbot_on_flowctrl_ready(bool (*is_io_ready)(void));

void smartbot_on_ui_event(sbot_event_t event);

void smartbot_on_wakeup(void (*cb)(void));

void smartbot_on_mode_switch(void (*cb)(void));

void smartbot_on_audio_record_start(void (*cb));

void smartbot_on_audio_record_data(void (*cb)(uint8_t *data, uint16_t size));

void smartbot_on_audio_record_stop(void (*cb));

void smartbot_proto_input(uint8_t *data, uint16_t size);

int smartbot_audio_play_local(audio_res_id_t id);

int smartbot_audio_play_stream(const uint8_t *data, uint16_t size, uint8_t format);

int smartbot_audio_set_volume(uint8_t vol);

void smartbot_restart(void);

void smartbot_load_mode(void);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_H */
