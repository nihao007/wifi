#include <ln_compiler.h>
#include <ln_utils.h>
#include <servers/server_interface.h>

__WEAK__ int server_preinit(void) { return 0; }
__WEAK__ void server_on_connected(void (*cb)(bool connected)) { LN_UNUSED(cb); }
__WEAK__ void server_on_active(void (*cb)(bool active)) { LN_UNUSED(cb); }
__WEAK__ void server_on_transmit_done(void (*cb)(bool succ)) { LN_UNUSED(cb); }
__WEAK__ void server_on_error(void (*cb)(const char *message)) { LN_UNUSED(cb); }
__WEAK__ void server_on_incoming_audio(int (*cb)(audio_container_t)) { LN_UNUSED(cb); }
__WEAK__ void server_on_incoming_abort(int (*cb)(void)) { LN_UNUSED(cb); }
__WEAK__ void server_on_volume_changed(void (*cb)(int)) { LN_UNUSED(cb); }
