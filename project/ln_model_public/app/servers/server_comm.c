#include <osal.h>
#include <ln_compiler.h>
#include <string.h>
#include <ln_utils.h>
#include <servers/server_interface.h>
#include "utils/debug/log.h"

static int (*_on_play_local)(int) = NULL;

__WEAK__ int server_preinit(void) { return 0; }
__WEAK__ void server_on_connected(void (*cb)(bool connected)) { LN_UNUSED(cb); }
__WEAK__ void server_on_active(void (*cb)(bool active)) { LN_UNUSED(cb); }
__WEAK__ void server_on_transmit_done(void (*cb)(bool succ)) { LN_UNUSED(cb); }
__WEAK__ void server_on_error(void (*cb)(const char *message)) { LN_UNUSED(cb); }
__WEAK__ void server_on_incoming_audio(int (*cb)(audio_container_t)) { LN_UNUSED(cb); }
__WEAK__ void server_on_incoming_abort(int (*cb)(void)) { LN_UNUSED(cb); }
__WEAK__ void server_on_volume_changed(void (*cb)(int)) { LN_UNUSED(cb); }
__WEAK__ int server_disconnect(void) { return 0; }
__WEAK__ const unsigned char *server_get_local_audio_data(void) { return NULL; };

__WEAK__ void server_on_trigger_event(uint8_t *data, uint16_t size)
{
    if (!data) {
        LOG(LOG_LVL_ERROR, "error, %s, %d, event is null\r\n", __func__, __LINE__);
        return;
    }
    if (size != sizeof(int)) {
        LOG(LOG_LVL_ERROR, "error, %s, %d\r\n", __func__, __LINE__);
        OS_Free(data);
        return;
    }
    int event_id = -1;
    memcpy(&event_id, data, size);
    OS_Free(data);
    if (_on_play_local) _on_play_local(event_id);
}

__WEAK__ void server_on_play_local(int (*cb)(int))
{
    _on_play_local = cb;
}
