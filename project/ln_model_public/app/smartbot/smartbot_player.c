#include "debug/ln_assert.h"
#include "smartbot_player.h"
#include "smartbot_protocol.h"

#define LOG_TAG     "[SBOTPLAYER]"
#define LOG_LEVEL   LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

#define CONFIG_AUDIO_STREAM_IDLE_TIME   (500)
#define CONFIG_AUDIO_CACHING_SIZE       (10)

typedef struct sbot_player_common
{
    int (*_on_event)(sbot_event_t, uint8_t *, uint16_t);
    uint32_t playing    :  1;
    uint32_t speaking   :  1;
    uint32_t format     :  8;
    uint32_t            : 22;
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

static OS_Queue_t q_audio_frame;

static sbot_player_common_t comm;
static sbot_local_player_t  local_player    = { .player = { .push_frame = sbot_player_push_frame_local, }, };
static sbot_net_player_t    net_player      = { .player = { .push_frame = sbot_player_push_frame_net, }, };

static void (*_on_player_started)(void);
static void (*_on_player_stopped)(void);

static int sbot_player_start(void)
{
    comm.playing = 1;
    if (_on_player_started) _on_player_started();
    return sbot_set_spk_startstop(1);
}

static int sbot_player_stop(void)
{
    comm.playing = 0;
    if (_on_player_stopped) _on_player_stopped();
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
    if (!local_player.curr || !local_player.end) return -1;
    if (comm.format != local_player.format)
    {
        if (comm.speaking)
        {
            LOG_D("Current is speaking, quit");
            return -1;
        }
        comm.format = local_player.format;
        if (comm.playing) sbot_player_stop();
        sbot_set_spk_format(local_player.format);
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
    int ret;
    sbot_audio_frame_t frame;
    OS_Status status;

    if (sbot_set_spk_data_is_working()) return -1;

    status = OS_QueuePeak(&q_audio_frame, (void *)&frame, 0);
    if (OS_OK != status || NULL == frame.data)
    {
        return -1;
    }

    /* audio frame is ready to be pushed to speaker */
    if (comm.format != frame.format)
    {
        if (comm.speaking)
        {
            LOG_D("Current is speaking, quit");
            return -1;
        }
        comm.format = frame.format;
        if (comm.playing) sbot_player_stop();
        sbot_set_spk_format(comm.format);
    }

    status = OS_QueueReceive(&q_audio_frame, (void *)&frame, 0);
    if (OS_OK != status || NULL == frame.data)
    {
        return -1;
    }

    if (!comm.playing) sbot_player_start();
    OS_TimerChangePeriod(&comm.t_idle, CONFIG_AUDIO_STREAM_IDLE_TIME);

    ret = sbot_set_spk_data(frame.data, frame.size);
    if (frame.alloc) OS_Free((void *)frame.data);

    return ret;
}

static void sbot_player_idle_timer_cb(void *arg)
{
    (void)(arg);
    if (comm.playing) sbot_player_stop();
    if (comm._on_event) comm._on_event(SBOT_EVENT_AUDIO_OUTPUT_FIN, NULL, 0);
}

int sbot_player_init(int (*on_event)(sbot_event_t, uint8_t *, uint16_t))
{
    comm.playing = 0;
    comm._on_event = on_event;
    LN_ASSERT(OS_OK == OS_QueueCreate(&q_audio_frame, 1, sizeof(sbot_audio_frame_t)));
    LN_ASSERT(OS_OK == OS_TimerCreate(&comm.t_idle, OS_TIMER_ONCE, sbot_player_idle_timer_cb, NULL, CONFIG_AUDIO_STREAM_IDLE_TIME));
    return 0;
}

int sbot_player_reset(void)
{
    if (comm.playing) sbot_player_stop();
    if (OS_TimerIsActive(&comm.t_idle)) OS_TimerStop(&comm.t_idle);
    if (local_player.curr) local_player.curr = local_player.end = NULL;
    return 0;
}

int sbot_player_load_res_busy(void)
{
    return (local_player.curr != NULL);
}

int sbot_player_load_res(sbot_audio_res_t *res)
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

int sbot_player_clear_frames(void)
{
    sbot_audio_frame_t frame;
    while (OS_OK == OS_QueueReceive(&q_audio_frame, (void *)&frame, 0));
    return 0;
}

int sbot_player_load_frame(sbot_audio_frame_t frame, uint32_t wait)
{
    return (OS_QueueSend(&q_audio_frame, (const void *)&frame, wait) == OS_OK) ? 0 : -1;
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

void sbot_player_set_speaking_status(bool status)
{
    LOG_D("Updata speaking status: %d", status);
    comm.speaking = status;
}

void sbot_player_on_started(void (*cb)(void)) { _on_player_started = cb; }
void sbot_player_on_stoped(void (*cb)(void)) { _on_player_stopped = cb; }
