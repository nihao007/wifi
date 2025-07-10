#ifndef __AUDIO_BUFFER_H
#define __AUDIO_BUFFER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define AUDIO_POOL_BLOCK_COUNT  (30)
#define AUDIO_POOL_BLOCK_SIZE   (256)

int audio_buffer_init(void);

int audio_buffer_deinit(void);

int audio_buffer_enqueue(const uint8_t *data, uint16_t size, uint8_t format);

uint8_t *audio_buffer_peek(uint16_t *size, uint8_t *format);

int audio_buffer_dequeue(void);

int audio_buffer_clear(void);

int audio_buffer_block_cnt(void);

int audio_buffer_is_empty(void);

int audio_buffer_debug(void);

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_BUFFER_H */
