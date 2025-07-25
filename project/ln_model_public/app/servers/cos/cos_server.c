#include "osal/osal.h"
#include "ln_utils.h"
#include "utils/debug/log.h"
#include "utils/debug/ln_assert.h"
#include "server_interface.h"
#include "cos_adapter_record.h"
#include "cos_plush_toy_app.h"

static void (*_on_connected)(bool connected) = NULL;
static void (*_on_active)(bool active) = NULL;
static void (*_on_transmit_done)(bool succ) = NULL;
static void (*_on_network_error)(const char *message) = NULL;
static void (*_on_incoming_audio)(const uint8_t *data, uint16_t size, uint8_t format) = NULL;

int server_init(void)
{
    cos_plush_toy_app_init();
    return 0;
}

int server_connect(void)
{
    // 空实现
    return 0;
}

int server_send_start_listening(void)
{
    return cos_plush_toy_app_ai_speech_start(NULL);
}

int server_send_audio(const uint8_t *data, uint16_t len)
{
    return cos_adapter_record_rec_data_write((void *)data, (unsigned int)len);
}

int server_send_stop_listening(void)
{
    // 酷旗自带云端vad，这里空实现
    return 0;
}

int server_send_abort_speaking(const char *reason)
{
    LN_UNUSED(reason);
    // 空实现
    return 0;
}

void server_on_connected(void (*cb)(bool connected)) { _on_connected = cb; }
void server_on_active(void (*cb)(bool active)) { _on_active = cb; }
void server_on_transmit_done(void (*cb)(bool succ)) { _on_transmit_done = cb; }
void server_on_network_error(void (*cb)(const char *message)) { _on_network_error = cb; }
void server_on_incoming_audio(void (*cb)(const uint8_t *data, uint16_t size, uint8_t format)) { _on_incoming_audio = cb; }

