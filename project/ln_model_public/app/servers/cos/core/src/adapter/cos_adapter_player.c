#include "osal/osal.h"
#include "utils/debug/log.h"
#include "utils/ringbuffer/ringbuffer.h"
#include "httpsclient.h"
#include "coapi_logger.h"
#include "coapi_dev_thread.h"
#include "cos_adapter_player.h"
#include "cos_cfg_autoconfig.h"
#include "smartbot.h"

#define NET_PLAY_PERIOD     (40)

static OS_Thread_t      tid_download;
static OS_Semaphore_t   sem_play;
static OS_Timer_t       tim_player;
static audio_format_t   audio_format;

static HTTP_INFO *hi = NULL;

static ringbuffer_t rb;
static uint8_t rb_buffer[2304];
static uint8_t audio_chunk[80];

static volatile cos_adapter_player_play_status_t local_play_stat = PLAY_STOP;
static volatile cos_adapter_player_play_status_t net_play_stat = PLAY_STOP;

/**
 * @brief char equal case insensitive
 * @param  a                char
 * @param  b                char
 */
static inline bool ceq_ci(char a, char b) { return tolower((unsigned char)a) == tolower((unsigned char)b); }

/**
 * @brief string search case insensitive
 * @param  haystack         string
 * @param  needle           substring
 * @return const char *
 */
const char *strstr_ci(const char* haystack, const char* needle)
{
    if (!haystack || !needle) return NULL;
    if (!*needle) return haystack;

    for (const char* h = haystack; *h; h++)
    {
        const char* h_ptr = h;
        const char* n_ptr = needle;

        while (*h_ptr && *n_ptr && ceq_ci(*h_ptr, *n_ptr))
        {
            h_ptr++;
            n_ptr++;
        }

        if (!*n_ptr) return h;
    }

    return NULL;
}

static audio_format_t url_format_get(const char *url)
{
    if (NULL == url) return 0;
    const char *p = strrchr(url, '.');
    if (strstr_ci(p, "opus")) return AUDIO_FORMAT_OPUS;
    if (strstr_ci(p, "mp3")) return AUDIO_FORMAT_MP3;
    return AUDIO_FORMAT_NSUP;
}

static int https_download_stream_http_callback(const char *recvbuf, int32_t recvbuf_len, int32_t total_bytes, int8_t is_recv_finished)
{
    int ret = 0;

    if (is_recv_finished)
    {
        set_net_play_status(PLAY_STOP);
        goto __EXIT;
    }

    /* TODO */
    if (audio_format != AUDIO_FORMAT_OPUS)
    {
        xdebug("play format: %d, data: %d\r\n", audio_format, recvbuf_len);
        goto __EXIT;
    }

    ret = ringbuffer_put(&rb, recvbuf, recvbuf_len);
    if (ret != recvbuf_len)
    {
        xerror("ringbuffer overflow\r\n");
        ret = -1;
        goto __EXIT;
    }

    while (ringbuffer_data_len(&rb) >= sizeof(audio_chunk))
    {
        LN_ASSERT(sizeof(audio_chunk) == ringbuffer_get(&rb, audio_chunk, sizeof(audio_chunk)));
        smartbot_audio_play_stream(audio_chunk, sizeof(audio_chunk), AUDIO_FORMAT_OPUS);
        /* waiting for the play ctrl, stop http download if play ctrl not received */
        if (OS_OK != OS_SemaphoreWait(&sem_play, NET_PLAY_PERIOD * 2)) return -1;
    }

__EXIT:
    return ret;
}

static void cos_adapter_player_timer_on_frame(void *params)
{
    OS_SemaphoreRelease(&sem_play);
}

static void cos_adapter_player_download_task_entry(void *params)
{
    ringbuffer_init(&rb, rb_buffer, sizeof(rb_buffer));
    OS_TimerStart(&tim_player);
    http_get_with_callback(hi, (char *)params, https_download_stream_http_callback);
    /* stop the timer and clean the frame sem */
    OS_TimerStop(&tim_player);
    while (OS_OK == OS_SemaphoreWait(&sem_play, 0));
    OS_ThreadDelete(&tid_download);
}

/**
 * @mode 0，查本地播放；1，查网络播放
 */
cos_adapter_player_play_status_t get_current_play_status(int mode)
{
    return (mode == 0) ? local_play_stat : ((mode == 1) ? net_play_stat : PLAY_STOP);
}

void set_net_play_status(cos_adapter_player_play_status_t stat)
{
    net_play_stat = stat;
}

void cos_adapter_player_net_music_mode_init(void)
{
    if (!OS_TimerIsValid(&tim_player))      LN_ASSERT(OS_OK == OS_TimerCreate(&tim_player, OS_TIMER_PERIODIC, cos_adapter_player_timer_on_frame, NULL, NET_PLAY_PERIOD));
    if (!OS_SemaphoreIsValid(&sem_play))    LN_ASSERT(OS_OK == OS_SemaphoreCreate(&sem_play, 0, 100));
    if (NULL == hi)                         LN_ASSERT(NULL != (hi = httpinfo_new()));
}

void cos_adapter_player_net_music_mode_exit(void)
{
    set_net_play_status(PLAY_STOP);
}

int cos_adapter_player_net_music_start(char* url)
{
    int ret = 0;

    set_net_play_status(PLAY_START);

    audio_format = url_format_get(url);
    switch (audio_format)
    {
        case AUDIO_FORMAT_MP3:
        case AUDIO_FORMAT_OPUS:
            ret = OS_ThreadCreate(&tid_download, "audio_dl", cos_adapter_player_download_task_entry, (void *)url, OS_PRIORITY_NORMAL, 2*1024);
            if (ret != OS_OK) xerror("cos adapter start failed\r\n");
            break;
        default:
            xerror("current only support opus file\r\n");
            // 播放本地提示音，提示音频格式不支持
            smartbot_audio_play_local(AUDIO_RES_FMT_NOT_SUPPORT);
            set_net_play_status(PLAY_STOP);
            ret = -1;
            break;
    }

    return ret;
}

void cos_adapter_player_net_music_stop(void)
{
    if (OS_TimerIsActive(&tim_player)) OS_TimerStop(&tim_player);
    set_net_play_status(PLAY_STOP);
    return;
}
