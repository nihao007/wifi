#ifndef __SMARTBOT_H
#define __SMARTBOT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "common.h"
#include "smartbot_audio_res.h"
#include "smartbot_def.h"

int smartbot_init(void);

void smartbot_chat_button_trigger(sbot_button_event_t event);

void smartbot_proto_input(uint8_t *data, uint16_t size);

int smartbot_audio_play_local(int id);

bool smartbot_audio_is_playing_local(void);

int smartbot_audio_play_local_clear(bool stop_cur_play);

int smartbot_audio_clear_stream(void);

int smartbot_audio_play_stream(sbot_audio_fmt_t fmt, const uint8_t *data, uint16_t size);

int smartbot_audio_get_volume(void);

int smartbot_audio_set_volume(uint8_t vol);

void smartbot_restart(void);

void smartbot_load_mode(void);

sbot_mode_type_t smartbot_get_mode_type(void);

int smartbot_set_custom_cmd_word(const sbot_custom_cmd_word_t *cmd_word, uint32_t size);

void smartbot_on_output(int (*output)(const uint8_t *, uint16_t));

void smartbot_on_flowctrl_ready(bool (*is_io_ready)(void));

void smartbot_on_abort(void (*cb)(void));

void smartbot_on_wakeup(void (*cb)(bool wakeup));

void smartbot_on_mode_switch(void (*cb)(void));

void smartbot_on_audio_record_start(void(*cb));

void smartbot_on_audio_record_data(void (*cb)(const uint8_t *data, uint16_t size));

void smartbot_on_audio_record_stop(void(*cb));

void smartbot_on_local_play_finish(void (*cb)(void));

void smartbot_on_volume_change(void (*cb)(uint8_t cur_vol, uint8_t last_vol));

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_H */
