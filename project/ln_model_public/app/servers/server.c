#include <osal.h>
#include <utils/debug/ln_assert.h>
#include <utils/debug/log.h>
#include "audio_buffer.h"
#include "server_interface.h"
#include "server.h"
#include "smartbot.h"

typedef enum server_state
{
    SERVER_STATE_WAIT_IP,
    SERVER_STATE_READY,
}
server_state_t;

static OS_Thread_t task_server;
static server_state_t state = SERVER_STATE_WAIT_IP;
static const char *g_device_id = "00:11:22:33:44:56";
static const char *g_client_id = "2cbe0172-2e41-408e-ae36-39922932f3b5";

static int server_message_callback(server_message_t *msg, const uint8_t *audio_data, size_t audio_len)
{
    LN_ASSERT(NULL != msg);

    switch (msg->type)
    {
        case SERVER_MSG_HELLO:
            LOG(LOG_LVL_INFO, "[SERVER] Received hello message\r\n");
            break;

        case SERVER_MSG_LISTEN:
            LOG(LOG_LVL_INFO, "[SERVER] Received listen message: state=%s, mode=%s\r\n",
                msg->data.listen.state, msg->data.listen.mode);
            break;

        case SERVER_MSG_TTS:
            if (msg->data.tts.state == SERVER_TTS_SENTENCE_START)
            {
                LOG(LOG_LVL_INFO, "[SERVER] TTS text: %s\r\n", msg->data.tts.text);
            }
            else if (msg->data.tts.state == SERVER_TTS_START)
            {
                LOG(LOG_LVL_INFO, "[SERVER] TTS start\r\n");
                smartbot_audio_play_stream(SBOT_PKT_INDI_START);
            }
            else if (msg->data.tts.state == SERVER_TTS_STOP)
            {
                LOG(LOG_LVL_INFO, "[SERVER] TTS stop\r\n");
                smartbot_audio_play_stream(SBOT_PKT_INDI_STOP);
            }
            break;

        case SERVER_MSG_STT:
            LOG(LOG_LVL_INFO, "[SERVER] STT text=%s\r\n", msg->data.stt.text);
            break;

        case SERVER_MSG_LLM:
            LOG(LOG_LVL_INFO, "[SERVER] LLM emotion=%s\r\n", msg->data.llm.emotion);
            break;

        case SERVER_MSG_AUDIO:
            // LOG(LOG_LVL_INFO, "[SERVER] Rev TTS Audio\r\n");
            audio_buffer_enqueue(audio_data, audio_len);
            smartbot_audio_play_stream(SBOT_PKT_INDI_MID);
            break;

        case SERVER_MSG_DISCONNECTED:
            LOG(LOG_LVL_INFO, "[SERVER] Received disconnected message\r\n");
            break;

        default:
            LOG(LOG_LVL_INFO, "[SERVER] Received unknown message type: %d\r\n", msg->type);
            break;
    }

    return 0;
}

int server_upload_audio(server_listen_indi_t indicator, uint8_t *data, uint16_t size)
{
    // LOG(LOG_LVL_INFO, "[SERVER] Server upload audio {indi:%d} {data:%p} {size:%d}\r\n", indicator, data, size);

    switch (indicator)
    {
        case SERVER_LISTEN_START:
        {
            LOG(LOG_LVL_INFO, "[SERVER] Server upload audio start\r\n");
            server_if_send_abort("wake_word_detected");
            server_if_start_listen(SERVER_LISTEN_AUTO);
            break;
        }

        case SERVER_LISTEN_STOP:
        {
            LOG(LOG_LVL_INFO, "[SERVER] Server upload audio stop\r\n");
            server_if_stop_listen();
            break;
        }

        case SERVER_LISTEN_MID:
        {
            // LOG(LOG_LVL_INFO, "[SERVER] Server upload audio {size:%d}\r\n", size);
            server_if_send_audio(data, size);
            break;
        }

        default:
            break;
    }
}

int server_connect_network(void)
{
    if (!server_if_is_connected()) {
        if (server_if_connect() != 0) {
            LOG(LOG_LVL_ERROR, "[XZ] Failed to connect to Xiaozhi server\r\n");
            return -1;
        }
    }
}

int server_network_connected_callback(void)
{
    smartbot_audio_play_local(SBOT_AUDIO_RES_CONNECTED);
    state = SERVER_STATE_READY;
    server_if_init(g_device_id, g_client_id, server_message_callback);
    return 0;
}
