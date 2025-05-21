#ifndef __SERLINK_PROTOCOL_H
#define __SERLINK_PROTOCOL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <ln_compiler.h>

#ifndef MIN
    #define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

#define SERLINK_FRAME_MAGIC            (0xA7)
#define SERLINK_FRAME_SIZE_MAX         (256)
#define SERLINK_FRAME_WAIT_MS_MAX      (500)

#define SERLINK_FRAME_SIZE(size)       (sizeof(slink_frame_t) + size)
#define SERLINK_VERIFY(expr, ret)      do { if (!(expr)) return ret; } while (0)

typedef struct serlink_frame
{
    uint8_t     magic;
    uint8_t     len;
    uint8_t     len_inv;
    uint8_t     data[0];
}
__PACKED__ slink_frame_t;

typedef uint8_t slink_chksum_t;

typedef void (*slink_frame_rx_callback_t)(slink_frame_t *);

int serlink_protocol_init(slink_frame_rx_callback_t rx_cb);

int serlink_protocol_send_frame(slink_frame_t *frame);

int serlink_protocol_send_payload(uint8_t *data, uint16_t size);

uint8_t serlink_protocol_calc_checksum(slink_frame_t *frame);

int serlink_protocol_update_checksum(slink_frame_t *frame, uint8_t checksum);

#ifdef __cplusplus
}
#endif

#endif /* __SERLINK_PROTOCOL_H */
