#include <osal/osal.h>
#include <utils/debug/ln_assert.h>
#include <utils/ringbuffer/ringbuffer.h>
#include <net/httpsclient/inc/httpsclient.h>

#include "coapi_logger.h"
#include "coapi_dev_thread.h"
#include "cos_adapter_player.h"
#include "cos_cfg_autoconfig.h"

#define LOG_TAG     "[COSPLAYER]"
#define LOG_LEVEL   LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

static OS_Thread_t tid_download;
static HTTP_INFO *hi = NULL;
static volatile cos_adapter_player_play_status_t local_play_stat = PLAY_STOP;
static volatile cos_adapter_player_play_status_t net_play_stat = PLAY_STOP;

static void (*_on_error)(const char *message) = NULL;
static int  (*_on_incoming_audio)(audio_container_t) = NULL;

/**s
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

static const char *url_format_get(const char *url)
{
    if (NULL == url) return 0;
    const char *p = strrchr(url, '.');
    if (strstr_ci(p, "opus")) return "opus";
    if (strstr_ci(p, "mp3")) return "mp3";
    return "nsup";
}

static int https_opus_download_callback(const char *recvbuf, int32_t recvbuf_len, int32_t total_bytes, int8_t is_recv_finished)
{
    (void)(total_bytes);
    if (is_recv_finished)
    {
        set_net_play_status(PLAY_STOP);
        return 0;
    }

    if (_on_incoming_audio)
    {
        audio_container_t container =
        {
            .data = recvbuf,
            .size = recvbuf_len,
            .is_stream = 1,
            .frame_size = 80,
            .codec = "opus",
        };
        return _on_incoming_audio(container);
    }

    return recvbuf_len;
}

static int https_mp3_download_callback(const char *recvbuf, int32_t recvbuf_len, int32_t total_bytes, int8_t is_recv_finished)
{
    (void)(total_bytes);

    const char *data = is_recv_finished ? NULL : recvbuf;
    int size = is_recv_finished ? 0 : recvbuf_len;
    int ret = size;

    if (_on_incoming_audio)
    {
        audio_container_t container =
        {
            .data = data,
            .size = size,
            .is_stream = 1,
            .is_fin = is_recv_finished,
            .codec = "mp3",
        };
        ret = _on_incoming_audio(container);
    }

    if (is_recv_finished)
    {
        set_net_play_status(PLAY_STOP);
    }

    return ret;
}

static void cos_adapter_player_download_task_entry(void *params)
{
    char *url = (char *)params;
    const char *format = url_format_get(url);

    if (!strcmp("mp3", format))
    {
        http_get_with_callback(hi, url, https_mp3_download_callback);
    }
    else if (!strcmp("opus", format))
    {
        http_get_with_callback(hi, url, https_opus_download_callback);
    }
    else
    {
        xerror("current only support opus file\r\n");
        if (_on_error) _on_error("/error/server/format");
        set_net_play_status(PLAY_STOP);
    }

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
    if (NULL == hi) LN_ASSERT(NULL != (hi = httpinfo_new()));
}

void cos_adapter_player_net_music_mode_exit(void)
{
    set_net_play_status(PLAY_STOP);
}

int cos_adapter_player_net_music_start(char* url)
{
    int ret = 0;

    set_net_play_status(PLAY_START);

    ret = OS_ThreadCreate(&tid_download
                    , "audio_dl"
                    , cos_adapter_player_download_task_entry
                    , (void *)url
                    , OS_PRIORITY_NORMAL, 3*1024
    );

    if (ret != OS_OK) xerror("cos adapter start failed\r\n");

    return ret;
}

void cos_adapter_player_net_music_stop(void)
{
    set_net_play_status(PLAY_STOP);
    return;
}

void cos_adapter_player_on_incoming_audio(int (*cb)(audio_container_t)) { _on_incoming_audio = cb; }

void cos_adapter_player_on_error(void (*cb)(const char *message)) { _on_error = cb; }
