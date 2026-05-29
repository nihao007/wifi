#ifndef __SMARTBOT_PLAYER_H
#define __SMARTBOT_PLAYER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#include "smartbot_audio_res.h"
#include "smartbot_def.h"

int sbot_player_init(int (*on_event)(sbot_event_t, uint8_t *, uint16_t));
int sbot_player_reset(void);
int sbot_player_load_res_busy(void);
int sbot_player_load_res(sbot_audio_res_t *res);
int sbot_player_clear_frames(void);
int sbot_player_load_frame(sbot_audio_fmt_t fmt, const uint8_t *data, uint16_t size);
int sbot_player_push_frame(void);
int sbot_player_set_volume(uint8_t vol);
int sbot_player_get_volume(void);
bool sbot_player_is_playing(void);
void sbot_player_set_speaking_status(bool status);
void sbot_player_on_started(void (*cb)(void));
void sbot_player_on_stoped(void (*cb)(void));
void sbot_player_on_res_play_finish(void (*cb)(void));
void sbot_player_on_volume_changed(void (*cb)(uint8_t cur_vol, uint8_t last_vol));

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_PLAYER_H */