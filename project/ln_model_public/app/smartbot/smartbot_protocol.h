#ifndef __SMARTBOT_PROTOCOL_H
#define __SMARTBOT_PROTOCOL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <ln_compiler.h>

#define SMARTBOT_FRAME_HEAD             (0x55aa)
#define SMARTBOT_FRAME_CMD              (0x92)
#define SMARTBOT_FRAME_VER_REQ          (0x00)
#define SMARTBOT_FRAME_VER_RESP         (0x03)

#ifndef MIN
    #define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

#define SMARTBOT_FRAME_SIZE_MAX         (128)
#define SMARTBOT_FRAME_WAIT_MS_MAX      (500)

#define SMARTBOT_FRAME_SIZE(size)       (sizeof(sbot_frame_t) + smartbot_be2le_u16(size))
#define SMARTBOT_VERIFY(expr, ret)      do { if (!(expr)) return ret; } while (0)

typedef struct smartbot_frame
{
    uint16_t    head;
    uint8_t     version;
    uint8_t     cmd;
    uint16_t    length;
    uint8_t     data[0];
}
__PACKED__ sbot_frame_t;

typedef uint8_t sbot_chksum_t;

typedef void (*sbot_frame_rx_callback_t)(sbot_frame_t *);

static inline uint32_t smartbot_le2be_u32(uint32_t le)
{
    return ((le & 0xFF) << 24) | ((le & 0xFF00) << 8) | ((le >> 16) & 0xFF) | ((le >> 24));
}

static inline uint16_t smartbot_le2be_u16(uint16_t le)
{
    return ((le & 0xFF) << 8) | ((le >> 8));
}

static inline uint16_t smartbot_be2le_u16(uint16_t be)
{
    return smartbot_le2be_u16(be);
}

int smartbot_protocol_init(sbot_frame_rx_callback_t rx_cb);

int smartbot_protocol_send_frame(sbot_frame_t *frame);

int smartbot_protocol_send_payload(uint8_t *data, uint16_t size);

uint8_t smartbot_protocol_calc_checksum(sbot_frame_t *frame);

int smartbot_protocol_update_checksum(sbot_frame_t *frame, uint8_t checksum);

#ifdef __cplusplus
}
#endif

#endif /* __SMARTBOT_PROTOCOL_H */
