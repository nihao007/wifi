#ifndef __RBUFFER_H__
#define __RBUFFER_H__

#include <stdbool.h>
#include <stdint.h>

#include "rqueue.h"

typedef struct RBuffer_ RBuffer_t;

RBuffer_t *rbuffer_create(uint8_t *addr, uint32_t size, uint32_t count,
                          RBufferLockType_e lock_type);
int rbuffer_close(RBuffer_t *rb);
uint32_t rbuffer_get_data_frames_num(RBuffer_t *rb);
int rbuffer_reset(RBuffer_t *rb);

int rbuffer_push_back(RBuffer_t *rb, const uint8_t *frame, uint32_t frame_size);
int rbuffer_pop_front(RBuffer_t *rb, uint8_t *frame, uint32_t *frame_size,
                      uint32_t Timeout);
int rbuffer_lock_back_free_frame(RBuffer_t *rb, uint8_t **frame_addr,
                                 uint32_t frame_size);
int rbuffer_unlock_and_push_back(RBuffer_t *rb, uint32_t frame_size);
int rbuffer_unlock_back_free_frame(RBuffer_t *rbuffer);

int rbuffer_lock_front_data_frame(RBuffer_t *rb, uint8_t **frame_addr,
                                  uint32_t *frame_size, uint32_t timeout_ms);
int rbuffer_unlock_and_pop_front(RBuffer_t *rb);
int rbuffer_unlock_front_data_frame(RBuffer_t *rbuffer);

#endif /* __RBUFFER_H__ */
