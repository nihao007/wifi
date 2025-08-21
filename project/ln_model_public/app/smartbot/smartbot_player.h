#ifndef __SMARTBOT_PLAYER_H
#define __SMARTBOT_PLAYER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <osal.h>
#include <stdint.h>
#include <stdbool.h>
#include "smartbot_audio_res.h"
#include "smartbot_def.h"

int sbot_player_init(int (*on_event)(sbot_event_t, uint8_t *, uint16_t));
int sbot_player_reset(void);
int sbot_player_load_res_busy(void);
int sbot_player_load_res(sbot_audio_res_t *res);
int sbot_player_clear_frames(void);
int sbot_player_load_frame(sbot_audio_frame_t frame, uint32_t wait);
int sbot_player_push_frame(void);
int sbot_player_set_volume(uint8_t vol);
int sbot_player_get_volume(void);
void sbot_player_set_speaking_status(bool status);
void sbot_player_on_started(void (*cb)(void));
void sbot_player_on_stoped(void (*cb)(void));

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_PLAYER_H */