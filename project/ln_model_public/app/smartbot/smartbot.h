#ifndef __SMARTBOT_H
#define __SMARTBOT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "common.h"
#include "smartbot_audio_res.h"
#include "smartbot_def.h"

int smartbot_init(void);

void smartbot_on_output(int (*output)(uint8_t *, uint16_t));

void smartbot_on_flowctrl_ready(bool (*is_io_ready)(void));

void smartbot_on_ui_event(sbot_event_t event);

void smartbot_on_wakeup(void (*cb)(uint8_t *data, uint16_t size));

void smartbot_on_timeout(void (*cb)(void));

void smartbot_on_mode_switch(void (*cb)(void));

void smartbot_on_audio_record_start(void (*cb));

void smartbot_on_audio_record_data(void (*cb)(uint8_t *data, uint16_t size));

void smartbot_on_audio_record_stop(void (*cb));

void smartbot_on_get_local_audio_data(const uint8_t *(*cb)(void));

void smartbot_proto_input(uint8_t *data, uint16_t size);

int smartbot_audio_play_local(int id);

int smartbot_audio_clear_stream(void);

int smartbot_audio_play_stream(sbot_audio_frame_t frame);

int smartbot_audio_set_volume(uint8_t vol);

void smartbot_set_idle(void);

void smartbot_restart(void);

void smartbot_load_mode(void);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_H */
