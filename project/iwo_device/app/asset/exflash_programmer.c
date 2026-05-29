#include <string.h>

#include "asset.h"
#include "board.h"
#include "common.h"
#include "exflash_programmer.h"
#include "ringbuffer.h"

#define LOG_TAG "[EXFLASH_PRG]"
#define LOG_LEVEL LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

#define FLASH_PROTO_MAGIC0 0x55
#define FLASH_PROTO_MAGIC1 0xAA
#define FLASH_PROTO_HEAD_SIZE 5
#define FLASH_PROTO_CRC_SIZE 2
#define FLASH_PROTO_MAX_PAYLOAD 1024
#define FLASH_PROTO_MAX_FRAME_SIZE (FLASH_PROTO_MAX_PAYLOAD * 2)
#define FLASH_PROTO_RX_FIFO_SIZE 4096

#define CMD_HELLO 0x01
#define CMD_INFO 0x02
#define CMD_BEGIN 0x03
#define CMD_ERASE 0x04
#define CMD_WRITE 0x05
#define CMD_VERIFY 0x06
#define CMD_END 0x07

#define CMD_RESP_FLAG 0x80

#define STATUS_OK 0x00
#define STATUS_BAD_CMD 0x01
#define STATUS_BAD_CRC 0x02
#define STATUS_BAD_LEN 0x03
#define STATUS_FLASH 0x04
#define STATUS_VERIFY 0x05

static uint8_t s_rx_fifo[FLASH_PROTO_RX_FIFO_SIZE];
static ringbuffer_t s_rx_ringbuf;
static OS_Thread_t s_programmer_thread;
static OS_Semaphore_t s_rx_sem;
static bool s_programmer_started;
static uint32_t s_expected_size;
static uint32_t s_expected_crc;
static int (*s_on_output)(const uint8_t *data, uint16_t size);

static uint16_t _crc16_update(uint16_t crc, const uint8_t *data, uint16_t size) {
    while (size--) {
        crc ^= (uint16_t)(*data++) << 8;
        for (uint8_t i = 0; i < 8; ++i) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static uint16_t _rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t _rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void _wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void _send_frame(uint8_t cmd, const uint8_t *payload, uint16_t payload_len) {
    uint8_t hdr[5] = {
        FLASH_PROTO_MAGIC0,
        FLASH_PROTO_MAGIC1,
        (uint8_t)(cmd | CMD_RESP_FLAG),
        (uint8_t)payload_len,
        (uint8_t)(payload_len >> 8),
    };
    uint16_t crc = 0xFFFF;

    if (!s_on_output) {
        LOG_E("output callback not set");
        return;
    }

    s_on_output(hdr, sizeof(hdr));
    if (payload_len) {
        s_on_output(payload, payload_len);
    }

    crc = _crc16_update(crc, hdr, sizeof(hdr));
    crc = _crc16_update(crc, payload, payload_len);
    uint8_t crc_raw[2] = {(uint8_t)crc, (uint8_t)(crc >> 8)};
    s_on_output(crc_raw, sizeof(crc_raw));
}

static void _send_status(uint8_t cmd, uint8_t status) {
    _send_frame(cmd, &status, 1);
}

static uint32_t _crc32_update(uint32_t crc, const uint8_t *data, uint32_t size) {
    for (uint32_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc;
}

static uint32_t _flash_crc32(uint32_t size) {
    uint8_t buf[256];
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t offset = 0;

    while (offset < size) {
        uint32_t chunk = size - offset;
        if (chunk > sizeof(buf)) {
            chunk = sizeof(buf);
        }
        boardSpiFlashRead(offset, buf, chunk);
        crc = _crc32_update(crc, buf, chunk);
        offset += chunk;
    }
    return crc ^ 0xFFFFFFFFu;
}

static bool _programmer_proto_frame_parse(const uint8_t *data, uint16_t *size, bool *is_cutted) {
    uint16_t payload_len = 0;
    uint16_t frame_size = 0;
    uint16_t crc_idx = 0;
    uint16_t expect = 0;
    uint16_t crc = 0xFFFF;
    uint8_t step = 0;

    if (data[0] != FLASH_PROTO_MAGIC0) {
        step = 0;
        goto __ret_error;
    }

    if (*size < FLASH_PROTO_HEAD_SIZE) {
        step = 1;
        goto __ret_cutted;
    }

    if (data[1] != FLASH_PROTO_MAGIC1) {
        step = 2;
        goto __ret_error;
    }

    payload_len = _rd16(&data[3]);
    if (payload_len > FLASH_PROTO_MAX_PAYLOAD) {
        step = 3;
        goto __ret_error;
    }

    frame_size = FLASH_PROTO_HEAD_SIZE + payload_len + FLASH_PROTO_CRC_SIZE;
    if (*size < frame_size) {
        step = 4;
        goto __ret_cutted;
    }

    crc_idx = FLASH_PROTO_HEAD_SIZE + payload_len;
    expect = _rd16(&data[crc_idx]);
    crc = _crc16_update(crc, data, crc_idx);
    if (crc == expect) {
        *size = frame_size;
        goto __ret_ok;
    }
    step = 5;

__ret_error:
    (void)step;
    LOG_D("parse error step:%d cache:%d frame:%d crc_idx:%d crc:%x expect:%x",
          step, *size, frame_size, crc_idx, crc, expect);
    *is_cutted = false;
    return false;

__ret_cutted:
    *is_cutted = true;
    return true;

__ret_ok:
    *is_cutted = false;
    return true;
}

static void _handle_frame(const uint8_t *frame, uint16_t frame_size) {
    uint8_t resp[16] = {0};
    uint8_t cmd = frame[2];
    uint16_t payload_len = _rd16(&frame[3]);
    const uint8_t *payload = frame + FLASH_PROTO_HEAD_SIZE;

    if (frame_size != (FLASH_PROTO_HEAD_SIZE + payload_len + FLASH_PROTO_CRC_SIZE)) {
        _send_status(cmd, STATUS_BAD_LEN);
        return;
    }

    switch (cmd) {
    case CMD_HELLO:
        memcpy(resp, "IWOFLASH", 8);
        _send_frame(cmd, resp, 8);
        break;

    case CMD_INFO:
        _wr32(resp, boardSpiFlashGetId());
        _wr32(resp + 4, ASSET_MAGIC);
        _send_frame(cmd, resp, 8);
        break;

    case CMD_BEGIN:
        if (payload_len != 8) {
            _send_status(cmd, STATUS_BAD_LEN);
            break;
        }
        s_expected_size = _rd32(payload);
        s_expected_crc = _rd32(payload + 4);
        _send_status(cmd, STATUS_OK);
        break;

    case CMD_ERASE:
        if (payload_len != 8) {
            _send_status(cmd, STATUS_BAD_LEN);
            break;
        }
        _send_status(cmd, boardSpiFlashEraseRange(_rd32(payload), _rd32(payload + 4)) ? STATUS_OK : STATUS_FLASH);
        break;

    case CMD_WRITE:
        if (payload_len < 4) {
            _send_status(cmd, STATUS_BAD_LEN);
            break;
        }
        _send_status(cmd, boardSpiFlashProgram(_rd32(payload), payload + 4, payload_len - 4) ? STATUS_OK : STATUS_FLASH);
        break;

    case CMD_VERIFY:
        if (s_expected_size == 0 || _flash_crc32(s_expected_size) != s_expected_crc) {
            _send_status(cmd, STATUS_VERIFY);
            break;
        }
        _send_status(cmd, STATUS_OK);
        break;

    case CMD_END:
        _send_status(cmd, STATUS_OK);
        OS_MsDelay(100);
        boardReboot();
        break;

    default:
        _send_status(cmd, STATUS_BAD_CMD);
        break;
    }
}

static void _programmer_thread_entry(void *arg) {
    (void)arg;
    uint8_t cache[FLASH_PROTO_MAX_FRAME_SIZE];
    uint16_t cache_len = 0;
    uint16_t viewer_len;
    uint8_t *viewer = NULL;
    bool is_cutted = false;

    LOG_W("enter exflash programmer mode");
    while (1) {
        if (OS_OK != OS_SemaphoreWait(&s_rx_sem, OS_WAIT_FOREVER)) {
            continue;
        }

        viewer_len = ringbuffer_get(&s_rx_ringbuf, cache + cache_len, sizeof(cache) - cache_len);
        if (viewer_len == 0) {
            continue;
        }

        cache_len += viewer_len;
        for (uint16_t i = 0; i < cache_len;) {
            viewer = cache + i;
            viewer_len = cache_len - i;

            if (_programmer_proto_frame_parse(viewer, &viewer_len, &is_cutted)) {
                if (is_cutted) {
                    memmove(cache, viewer, cache_len - i);
                    cache_len -= i;
                    break;
                }

                _handle_frame(viewer, viewer_len);
                i += viewer_len;
            } else {
                ++i;
            }

            if (i == cache_len) {
                cache_len = 0;
            }
        }
    }
}

void exflashProgrammerInput(uint8_t *data, uint16_t size) {
    size_t wrsize;

    OS_DISABLE_INTERRUPTS();

    wrsize = ringbuffer_put(&s_rx_ringbuf, data, size);
    if (wrsize != size) {
        LOG_E("Serial fifo write failed {%d/%d}", wrsize, size);
    }

    OS_ENABLE_INTERRUPTS();

    if (wrsize > 0) {
        OS_SemaphoreRelease(&s_rx_sem);
    }
}

void exflashProgrammerRun(void) {
    if (s_programmer_started) {
        return;
    }

    ringbuffer_init(&s_rx_ringbuf, s_rx_fifo, sizeof(s_rx_fifo));
    LN_ASSERT(OS_OK == OS_SemaphoreCreate(&s_rx_sem, 0, FLASH_PROTO_RX_FIFO_SIZE));
    s_expected_size = 0;
    s_expected_crc = 0;
    s_programmer_started = true;

    LN_ASSERT(OS_OK == OS_ThreadCreate(&s_programmer_thread,
                                       "exflash_prg",
                                       _programmer_thread_entry,
                                       NULL,
                                       OS_PRIORITY_HIGH,
                                       10 * 1024));
}

void exflashProgrammerOnOutput(int (*output)(const uint8_t *data, uint16_t size)) {
    s_on_output = output;
}
