#include "debug/ln_assert.h"
#include "audio_buffer.h"
#include "smartbot_player.h"
#include "smartbot_protocol.h"

#define CONFIG_AUDIO_STREAM_IDLE_TIME   (500)
#define CONFIG_AUDIO_CACHING_SIZE       (10)

typedef struct sbot_player_common
{
    int (*_on_event)(sbot_event_t, uint8_t *, uint16_t);
    uint32_t playing    :  1;
    uint32_t format     :  8;
    uint32_t            : 23;
    OS_Timer_t t_idle;
}
sbot_player_common_t;

typedef struct sbot_player
{
    int (*push_frame)(void);
}
sbot_player_t;

typedef struct sbot_local_player
{
    sbot_player_t player;
    uint8_t *end;
    uint8_t *curr;
    uint8_t format;
    uint16_t framesize;
}
sbot_local_player_t;

typedef struct sbot_net_player
{
    sbot_player_t player;
    uint8_t format;
}
sbot_net_player_t;

static int sbot_player_push_frame_local(void);
static int sbot_player_push_frame_net(void);

static sbot_player_common_t comm;
static sbot_local_player_t  local_player    = { .player = { .push_frame = sbot_player_push_frame_local, }, };
static sbot_net_player_t    net_player      = { .player = { .push_frame = sbot_player_push_frame_net, }, };

static int sbot_player_start(void)
{
    comm.playing = 1;
    LOG(LOG_LVL_INFO, "[SBPLAYER] ------------------------------ Start playing -----------------------------\r\n");
    return sbot_set_spk_startstop(1);
}

static int sbot_player_stop(void)
{
    comm.playing = 0;
    LOG(LOG_LVL_INFO, "[SBPLAYER] ------------------------------ Stop playing ------------------------------\r\n");
    return sbot_set_spk_startstop(0);
}

static sbot_player_t *sbot_player_get_active(void)
{
    if (local_player.curr)
        return (sbot_player_t *)(&local_player);
    return (sbot_player_t *)(&net_player);
}

static int sbot_player_push_frame_local(void)
{
    audio_buffer_clear();
    if (!local_player.curr || !local_player.end) return -1;
    if (comm.format != local_player.format)
    {
        sbot_set_spk_format(local_player.format);
        comm.format = local_player.format;
    }
    if (!comm.playing) sbot_player_start();
    if (local_player.curr + local_player.framesize <= local_player.end)
    {
        OS_TimerChangePeriod(&comm.t_idle, CONFIG_AUDIO_STREAM_IDLE_TIME);
        sbot_set_spk_data(local_player.curr, local_player.framesize);
        local_player.curr += local_player.framesize;
        return 0;
    }
    local_player.curr = local_player.end = NULL;
    return -1;
}

static int sbot_player_push_frame_net(void)
{
    uint16_t size = 0;
    uint8_t format = 0;
    uint8_t *data = NULL;
    int ret;
    if (!comm.playing && audio_buffer_block_cnt() < CONFIG_AUDIO_CACHING_SIZE) return 0;
    data = audio_buffer_peek(&size, &format);
    if (NULL == data) return -1;
    /* audio frame is ready to be pushed to speaker */
    if (comm.format != format)
    {
        sbot_set_spk_format(format);
        comm.format = format;
    }
    if (!comm.playing) sbot_player_start();
    OS_TimerChangePeriod(&comm.t_idle, CONFIG_AUDIO_STREAM_IDLE_TIME);
    ret = sbot_set_spk_data(data, size);
    if (!ret) audio_buffer_dequeue();
    return 0;
}

static void sbot_player_idle_timer_cb(void *arg)
{
    (void)(arg);
    sbot_player_stop();
    if (comm._on_event) comm._on_event(SBOT_EVENT_AUDIO_OUTPUT_FIN, NULL, 0);
}

int sbot_player_init(int (*on_event)(sbot_event_t, uint8_t *, uint16_t))
{
    comm.playing = 0;
    comm._on_event = on_event;
    audio_buffer_init();
    OS_TimerCreate(&comm.t_idle, OS_TIMER_ONCE, sbot_player_idle_timer_cb, NULL, CONFIG_AUDIO_STREAM_IDLE_TIME);
    return 0;
}

int sbot_player_reset(void)
{
    audio_buffer_clear();
    if (comm.playing) sbot_player_stop();
    if (OS_TimerIsActive(&comm.t_idle)) OS_TimerStop(&comm.t_idle);
    if (local_player.curr) local_player.curr = local_player.end = NULL;
    return 0;
}

int sbot_player_load_res_busy(void)
{
    return (local_player.curr != NULL);
}

int sbot_player_load_res(audio_res_t *res)
{
    if (NULL == res) return -1;
    /* busy playing */
    if (sbot_player_load_res_busy()) return -1;
    local_player.end = (uint8_t *)res->end;
    local_player.curr = (uint8_t *)res->base;
    local_player.framesize = res->framesize;
    local_player.format = res->format;
    return 0;
}

int sbot_player_load_data(const uint8_t *data, uint16_t size, uint8_t format)
{
    if (NULL == data || size == 0) return -1;
    return audio_buffer_enqueue(data, size, format);
}

int sbot_player_push_frame(void)
{
    int ret;
    sbot_player_t *player = sbot_player_get_active();
    ret = player->push_frame();
    return ret;
}

int sbot_player_set_volume(uint8_t vol)
{
    if (vol > 100) vol = 100;
    return sbot_set_spk_volume(vol);
}

int sbot_player_get_volume(void)
{
    return sbot_get_spk_volume();
}
