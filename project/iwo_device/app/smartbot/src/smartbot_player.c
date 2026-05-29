
#include <osal.h>

#include "asset.h"
#include "debug/ln_assert.h"
#include "smartbot_player.h"
#include "smartbot_protocol.h"

#include "rbuffer.h"

#define LOG_TAG "[SBOTPLAYER]"
#define LOG_LEVEL LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

#define CONFIG_FRAME_SIZE (80)

#define CONFIG_AUDIO_LOCAL_IDLE_TIME (1000)
#define CONFIG_AUDIO_STREAM_IDLE_TIME (500)

static RBuffer_t *s_rbuf_audio_frame = NULL;

static struct {
    int (*_on_event)(sbot_event_t, uint8_t *, uint16_t);
    void (*_on_started)(void);
    void (*_on_stopped)(void);
    void (*_on_volume_changed)(uint8_t cur_vol, uint8_t last_vol);
    void (*_on_res_play_finish)(void);

    uint32_t playing  : 1;
    uint32_t speaking : 1;
    uint32_t format   : 8;
    uint32_t          : 22;
    OS_Timer_t t_idle;

    struct {
        uint32_t size;
        uint32_t offset;
        asset_entry_t asset;
        uint8_t frame[CONFIG_FRAME_SIZE];
    } local_player;

    struct {
        uint8_t format;
    } net_player;

} player_manager;
static int sbot_player_start(void) {
    player_manager.playing = 1;
    if (player_manager._on_started) {
        player_manager._on_started();
    }
    return sbot_set_spk_startstop(1);
}

static int sbot_player_stop(void) {
    player_manager.playing = 0;
    if (player_manager._on_stopped) {
        player_manager._on_stopped();
    }
    return sbot_set_spk_startstop(0);
}

static void sbot_player_idle_timer_cb(void *arg) {
    (void)(arg);
    if (player_manager.playing) {
        sbot_player_stop();
    }

    if (player_manager._on_event) {
        player_manager._on_event(SBOT_EVENT_AUDIO_OUTPUT_FIN, NULL, 0);
    }
}

int sbot_player_init(int (*on_event)(sbot_event_t, uint8_t *, uint16_t)) {
    player_manager.playing = 0;
    player_manager._on_event = on_event;
    s_rbuf_audio_frame = rbuffer_create(NULL,
                                        1024 * 8,
                                        8,
                                        RQ_LOCK_TYPE_MUTEX);
    LN_ASSERT(OS_OK == OS_TimerCreate(&player_manager.t_idle, OS_TIMER_ONCE, sbot_player_idle_timer_cb, NULL, CONFIG_AUDIO_STREAM_IDLE_TIME));
    return 0;
}

int sbot_player_reset(void) {
    if (player_manager.playing) {
        sbot_player_stop();
    }

    if (OS_TimerIsActive(&player_manager.t_idle)) {
        OS_TimerStop(&player_manager.t_idle);
    }

    player_manager.local_player.size = 0;
    player_manager.local_player.offset = 0;

    sbot_player_clear_frames();

    return 0;
}

int sbot_player_load_res_busy(void) {
    return (player_manager.local_player.size != 0);
}

int sbot_player_load_res(sbot_audio_res_t *res) {
    if (NULL == res) {
        return -1;
    }
    /* busy playing */
    if (sbot_player_load_res_busy()) {
        return -1;
    }

    player_manager.local_player.size = res->asset.size;
    player_manager.local_player.asset = res->asset;
    player_manager.local_player.offset = 0;
    return 0;
}

int sbot_player_clear_frames(void) {
    if (s_rbuf_audio_frame == NULL) {
        return -1;
    }

    rbuffer_reset(s_rbuf_audio_frame);
    return 0;
}

int sbot_player_load_frame(sbot_audio_fmt_t fmt, const uint8_t *data, uint16_t size) {
    uint8_t *tmp_addr = NULL;
    int tmp_size = size + 1;
    int ret = rbuffer_lock_back_free_frame(s_rbuf_audio_frame, &tmp_addr, tmp_size);
    if (ret == 0) {
        tmp_addr[0] = fmt;
        memcpy(tmp_addr + 1, data, size);
        ret = rbuffer_unlock_and_push_back(s_rbuf_audio_frame, tmp_size);
    }

    return ret;
}

int sbot_player_push_frame(void) {
    if (player_manager.local_player.size) {
        if (player_manager.format != SBOT_AUDIO_FMT_OPUS) {
            if (player_manager.speaking) {
                LOG_D("Current is speaking, quit");
                return -1;
            }

            player_manager.format = SBOT_AUDIO_FMT_OPUS;
            if (player_manager.playing) {
                sbot_player_stop();
            }
            sbot_set_spk_format(SBOT_AUDIO_FMT_OPUS);
        }

        if (!player_manager.playing) {
            sbot_player_start();
        }

        if (player_manager.local_player.offset + CONFIG_FRAME_SIZE <= player_manager.local_player.size) {
            OS_TimerChangePeriod(&player_manager.t_idle, pdMS_TO_TICKS(CONFIG_AUDIO_LOCAL_IDLE_TIME));
            if (!assetRead(&player_manager.local_player.asset,
                           player_manager.local_player.offset,
                           player_manager.local_player.frame,
                           CONFIG_FRAME_SIZE)) {
                player_manager.local_player.size = 0;
                return -1;
            }
            sbot_set_spk_data(player_manager.local_player.frame, CONFIG_FRAME_SIZE);
            player_manager.local_player.offset += CONFIG_FRAME_SIZE;
            return 0;
        }

        player_manager.local_player.size = 0;

        // clear net frames
        sbot_player_clear_frames();

        if (player_manager._on_res_play_finish) {
            player_manager._on_res_play_finish();
        }
        return -1;
    } else {
        int ret;

        if (sbot_set_spk_data_is_working()) {
            return -1;
        }

        uint8_t *tmp_addr = NULL;
        uint32_t tmp_size;
        ret = rbuffer_lock_front_data_frame(s_rbuf_audio_frame, (uint8_t **)&tmp_addr, &tmp_size, 0);
        if (ret != 0) {
            return -1;
        }
        tmp_size -= 1;

        /* audio frame is ready to be pushed to speaker */
        if (player_manager.format != tmp_addr[0]) {
            if (player_manager.speaking) {
                LOG_D("Current is speaking, quit");
                rbuffer_unlock_and_pop_front(s_rbuf_audio_frame);
                return -1;
            }
            player_manager.format = tmp_addr[0];
            if (player_manager.playing) {
                sbot_player_stop();
            }
            sbot_set_spk_format(player_manager.format);
        }

        if (!player_manager.playing) {
            sbot_player_start();
        }
        OS_TimerChangePeriod(&player_manager.t_idle, pdMS_TO_TICKS(CONFIG_AUDIO_STREAM_IDLE_TIME));

        ret = sbot_set_spk_data(tmp_addr + 1, tmp_size);
        rbuffer_unlock_and_pop_front(s_rbuf_audio_frame);

        return ret;
    }
}

int sbot_player_set_volume(uint8_t vol) {
    if (vol > 100) {
        vol = 100;
    }

    uint8_t last_vol = sbot_get_spk_volume();
    if (last_vol != vol) {
        if (player_manager._on_volume_changed) {
            player_manager._on_volume_changed(vol, last_vol);
        }
    }

    return sbot_set_spk_volume(vol);
}

int sbot_player_get_volume(void) {
    return sbot_get_spk_volume();
}

void sbot_player_set_speaking_status(bool status) {
    LOG_D("Updata speaking status: %d", status);
    player_manager.speaking = status;
}

bool sbot_player_is_playing(void) {
    return player_manager.playing;
}

void sbot_player_on_started(void (*cb)(void)) { player_manager._on_started = cb; }
void sbot_player_on_stoped(void (*cb)(void)) { player_manager._on_stopped = cb; }
void sbot_player_on_res_play_finish(void (*cb)(void)) { player_manager._on_res_play_finish = cb; }
void sbot_player_on_volume_changed(void (*cb)(uint8_t cur_vol, uint8_t last_vol)) { player_manager._on_volume_changed = cb; }
