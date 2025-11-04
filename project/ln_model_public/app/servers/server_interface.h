#ifndef __SERVER_INTERFACE_H
#define __SERVER_INTERFACE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct audio_container
{
    const char *data;
    uint16_t size;
    uint32_t is_stream  :  1;   /* Frame: 0, Stream: 1 */
    uint32_t is_fin     :  1;
    uint32_t frame_off  : 10;
    uint32_t frame_size : 10;
    uint32_t            : 10;
    char codec[10];
}
audio_container_t;

int server_preinit(void);
int server_init(void);

int server_connect(void);
int server_send_start_listening(void);
int server_send_audio(const uint8_t *data, uint16_t len);
int server_send_stop_listening(void);
int server_send_abort_speaking(const char *reason);
int server_disconnect(void);
const unsigned char *server_get_local_audio_data(void);

void server_on_connected(void (*cb)(bool connected));
void server_on_active(void (*cb)(bool active));
void server_on_transmit_done(void (*cb)(bool succ));
void server_on_error(void (*cb)(const char *message));
void server_on_incoming_audio(int (*cb)(audio_container_t));
void server_on_incoming_abort(int (*cb)(void));
void server_on_volume_changed(void (*cb)(int));
void server_on_trigger_event(uint8_t *data, uint16_t size);
void server_on_play_local(int (*cb)(int));

#if defined(CONFIG_SERVER_IMPL_XIAOZHI) || defined(CONFIG_SERVER_IMPL_QINIU)
int cli_license_check(void);
#else
static inline int cli_license_check(void) { return 0; }
#endif

#ifdef __cplusplus
}
#endif

#endif /* __SERVER_INTERFACE_H */
