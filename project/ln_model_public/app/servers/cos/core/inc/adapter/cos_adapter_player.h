#ifndef __COS_ADAPTER_PLAYER_H_
#define __COS_ADAPTER_PLAYER_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "servers/server_interface.h"

/**
 * @brief 播放状态
 */
typedef enum {
    PLAY_STOP   = 0,
    PLAY_START  = 1,
    PLAY_PUSH   = 2,
    PLAY_RESUME = 3,
    PLAY_RUN = 4,
} cos_adapter_player_play_status_t;

/**
 * @brief 查询播放状态
 * @mode 0，查本地播放；1，查网络播放
 * @return 播放状态，参考@cos_adapter_player_play_status_t
 */
cos_adapter_player_play_status_t get_current_play_status(int mode);

// 设置 网络播放状态
void set_net_play_status(cos_adapter_player_play_status_t stat);

// void cos_adapter_player_local_music_mode_init(void);
// void cos_adapter_player_local_music_mode_exit(void);
// void cos_adapter_player_local_music_start(char* file_name);
// void cos_adapter_player_local_music_stop(void);

void cos_adapter_player_net_music_mode_init(void);
void cos_adapter_player_net_music_mode_exit(void);
int cos_adapter_player_net_music_start(char* url);
void cos_adapter_player_net_music_stop(void);
void cos_adapter_player_on_error(void (*cb)(const char *message));
void cos_adapter_player_on_incoming_audio(int (*cb)(audio_container_t));
void cos_adapter_player_on_incoming_abort(int (*cb)(void));

#ifdef __cplusplus
} /* "C" */
#endif

#endif
