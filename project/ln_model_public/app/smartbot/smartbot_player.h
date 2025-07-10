#ifndef __SMARTBOT_PLAYER_H
#define __SMARTBOT_PLAYER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <osal.h>
#include <stdint.h>
#include <stdbool.h>
#include "audio_res.h"
#include "audio_buffer.h"
#include "smartbot_def.h"

int sbot_player_init(int (*on_event)(sbot_event_t, uint8_t *, uint16_t));
int sbot_player_reset(void);
int sbot_player_load_res_busy(void);
int sbot_player_load_res(audio_res_t *res);
int sbot_player_load_data(const uint8_t *data, uint16_t size, uint8_t format);
int sbot_player_push_frame(void);
int sbot_player_set_volume(uint8_t vol);
int sbot_player_get_volume(void);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_PLAYER_H */