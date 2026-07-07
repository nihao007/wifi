#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "osal/osal.h"

#include "asset.h"
#include "board.h"
#include "common.h"

#include "display.h"

#include "lcd_st7735.h"

#define LOG_TAG "[DISPLAY]"
#define LOG_LEVEL LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

#define GIF_ASSET_NAME_ANGRY "GIF_ANGRY"
#define GIF_ASSET_NAME_CRYING "GIF_CRYING"
#define GIF_ASSET_NAME_FIREWORKS "GIF_FIREWORKS"
#define GIF_ASSET_NAME_FURY "GIF_FURY"
#define GIF_ASSET_NAME_HAPPY "GIF_HAPPY"
#define GIF_ASSET_NAME_LOVING "GIF_LOVING"
#define GIF_ASSET_NAME_SHY "GIF_SHY"

typedef struct {
    const char *emoji;
    const char *asset_name;
} emojiMap_t;

typedef enum {
    DISPLAY_MSG_STOP = 0,
    DISPLAY_MSG_START,
    DISPLAY_MSG_SET_EMOJI,
    DISPLAY_MSG_SCREEN_FLUSH_FINISHED,
} displayMsgType_t;

typedef struct {
    uint32_t delay_ms;
} displayFlushMsg_t;

typedef struct {
    uint8_t type;
    char asset_name[ASSET_NAME_MAX];
} displayMsg_t;

typedef struct {
    asset_entry_t asset;
    asset_anim_header_t header;
    uint16_t frame_idx;
    bool valid;
} displayAnim_t;

static OS_Queue_t s_displayFlushQueue;
static OS_Queue_t s_displayQueue;
static OS_Thread_t s_displayFlushThread;
static OS_Thread_t s_displayThread;
static uint16_t *s_framebuf;
static char s_assetName[ASSET_NAME_MAX] = GIF_ASSET_NAME_HAPPY;
static bool s_displayEnabled = false;
static volatile bool s_flushPending = false;

static const emojiMap_t s_emojiMapArr[] = {
    {"angry", GIF_ASSET_NAME_ANGRY},
    {"confident", GIF_ASSET_NAME_HAPPY},
    {"confused", GIF_ASSET_NAME_FURY},
    {"cool", GIF_ASSET_NAME_HAPPY},
    {"cry", GIF_ASSET_NAME_CRYING},
    {"crying", GIF_ASSET_NAME_CRYING},
    {"delicious", GIF_ASSET_NAME_HAPPY},
    {"embarrassed", GIF_ASSET_NAME_SHY},
    {"funny", GIF_ASSET_NAME_HAPPY},
    {"fury", GIF_ASSET_NAME_FURY},
    {"happy", GIF_ASSET_NAME_HAPPY},
    {"kissy", GIF_ASSET_NAME_HAPPY},
    {"laughing", GIF_ASSET_NAME_HAPPY},
    {"loving", GIF_ASSET_NAME_LOVING},
    {"neutral", GIF_ASSET_NAME_HAPPY},
    {"relaxed", GIF_ASSET_NAME_HAPPY},
    {"sad", GIF_ASSET_NAME_SHY},
    {"shocked", GIF_ASSET_NAME_ANGRY},
    {"shy", GIF_ASSET_NAME_SHY},
    {"silly", GIF_ASSET_NAME_HAPPY},
    {"sleepy", GIF_ASSET_NAME_HAPPY},
    {"surprised", GIF_ASSET_NAME_FIREWORKS},
    {"thinking", GIF_ASSET_NAME_HAPPY},
    {"winking", GIF_ASSET_NAME_HAPPY},
};

static void _lcdRegInit(const lcdInitLine_t *line, uint32_t nb) {
    for (uint32_t i = 0; i < nb; i++) {
        if (line[i].cmd == 0xff) {
            OS_MsDelay(line[i].data[0]);
        } else {
            boardSpiLcdWriteCmd(line[i].cmd, line[i].data, line[i].len);
        }
    }
}

static void _lcdSetAddr(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2) {
    {
        uint8_t addr_x[4] = {x1 >> 8, x1, x2 >> 8, x2};
        boardSpiLcdWriteCmd(0x2A, addr_x, 4);
    }
    {
        uint8_t addr_y[4] = {y1 >> 8, y1, y2 >> 8, y2};
        boardSpiLcdWriteCmd(0x2B, addr_y, 4);
    }
    boardSpiLcdWriteCmd(0x2C, NULL, 0);
}

static bool _strEqualIgnoreCase(const char *a, const char *b) {
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (*a + 'a' - 'A') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (*b + 'a' - 'A') : *b;
        if (ca != cb) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static const char *_emojiToAssetName(const char *emoji) {
    if (!emoji || !emoji[0]) {
        return GIF_ASSET_NAME_HAPPY;
    }

    for (uint32_t i = 0; i < sizeof(s_emojiMapArr) / sizeof(s_emojiMapArr[0]); ++i) {
        if (_strEqualIgnoreCase(emoji, s_emojiMapArr[i].emoji)) {
            return s_emojiMapArr[i].asset_name;
        }
    }
    return GIF_ASSET_NAME_HAPPY;
}

static bool _animRead(const asset_entry_t *asset, uint32_t offset, void *data, uint32_t size) {
    if (offset > asset->size || size > (asset->size - offset)) {
        return false;
    }
    return assetRead(asset, offset, (uint8_t *)data, size);
}

static bool _displayAnimLoad(displayAnim_t *anim, const char *asset_name) {
    memset(anim, 0, sizeof(*anim));

    if (!assetFindByName(asset_name, &anim->asset)) {
        LOG_W("emoji asset not found: %s", asset_name);
        return false;
    }
    if (anim->asset.type != ASSET_TYPE_GIF || anim->asset.flags != ASSET_FMT_RGB565_ANIM) {
        LOG_W("unsupported emoji asset: %s type:%lu fmt:%lu", asset_name, anim->asset.type, anim->asset.flags);
        return false;
    }
    if (!_animRead(&anim->asset, 0, &anim->header, sizeof(anim->header))) {
        return false;
    }
    if (anim->header.magic != ASSET_ANIM_MAGIC ||
        anim->header.pixel_format != ASSET_ANIM_PIXEL_RGB565 ||
        anim->header.width != DISPLAY_WIDTH ||
        anim->header.height != DISPLAY_HEIGHT ||
        anim->header.frame_count == 0) {
        LOG_W("invalid emoji animation: %s", asset_name);
        return false;
    }

    memset(s_framebuf, 0, DISPLAY_PIXELS * sizeof(uint16_t));
    anim->frame_idx = 0;
    anim->valid = true;
    LOG_I("emoji loaded: %s frames:%u fps:%u", asset_name, anim->header.frame_count, anim->header.fps);
    return true;
}

static bool _displayAnimDecodeFrame(displayAnim_t *anim, uint32_t *duration_ms) {
    asset_anim_frame_t frame;
    uint32_t table_offset = anim->header.frame_table_offset + anim->frame_idx * sizeof(asset_anim_frame_t);
    uint32_t cursor;
    uint32_t end;
    uint32_t pixel_idx = 0;

    if (!s_framebuf) {
        return false;
    }

    if (!_animRead(&anim->asset, table_offset, &frame, sizeof(frame))) {
        return false;
    }
    if (frame.offset > anim->asset.size || frame.size > (anim->asset.size - frame.offset) || frame.size == 0) {
        return false;
    }

    cursor = frame.offset;
    end = frame.offset + frame.size;
    while (cursor < end && pixel_idx < DISPLAY_PIXELS) {
        uint8_t op_head[3];
        uint8_t op;
        uint16_t count;

        if (cursor + sizeof(op_head) > end || !_animRead(&anim->asset, cursor, op_head, sizeof(op_head))) {
            return false;
        }
        op = op_head[0];
        count = (uint16_t)op_head[1] | ((uint16_t)op_head[2] << 8);
        cursor += 3;
        if (count == 0 || pixel_idx + count > DISPLAY_PIXELS) {
            return false;
        }

        if (op == ASSET_ANIM_OP_SKIP) {
            pixel_idx += count;
        } else if (op == ASSET_ANIM_OP_RUN) {
            uint8_t color_raw[2];
            uint16_t color;
            if (cursor + sizeof(color_raw) > end || !_animRead(&anim->asset, cursor, color_raw, sizeof(color_raw))) {
                return false;
            }
            color = (uint16_t)color_raw[0] | ((uint16_t)color_raw[1] << 8);
            cursor += 2;
            for (uint16_t i = 0; i < count; ++i) {
                s_framebuf[pixel_idx++] = color;
            }
        } else if (op == ASSET_ANIM_OP_LITERAL) {
            uint32_t bytes = count * sizeof(uint16_t);
            if (cursor + bytes > end) {
                return false;
            }
            if (!_animRead(&anim->asset, cursor, &s_framebuf[pixel_idx], bytes)) {
                return false;
            }
            cursor += bytes;
            pixel_idx += count;
        } else {
            return false;
        }
    }

    if (cursor != end || pixel_idx != DISPLAY_PIXELS) {
        LOG_W("emoji decode failed, frame:%u cursor:%lu end:%lu pixels:%lu",
              anim->frame_idx, (unsigned long)cursor, (unsigned long)end, (unsigned long)pixel_idx);
        return false;
    }

    *duration_ms = frame.duration_ms ? frame.duration_ms : 100;
    return true;
}

static bool _displayScheduleFrame(displayAnim_t *anim) {
    displayFlushMsg_t flushMsg;

    if (!s_framebuf || !anim->valid) {
        return false;
    }

    uint32_t delay_ms = 100;
    if (!_displayAnimDecodeFrame(anim, &delay_ms)) {
        LOG_W("emoji decode failed, frame:%u", anim->frame_idx);
        return false;
    }

    flushMsg.delay_ms = delay_ms;
    if (OS_OK != OS_QueueSend(&s_displayFlushQueue, &flushMsg, OS_WAIT_FOREVER)) {
        return false;
    }

    return true;
}

static void _displayFreeFramebuf(displayAnim_t *anim) {
    anim->valid = false;
    if (s_framebuf) {
        OS_Free(s_framebuf);
        s_framebuf = NULL;
    }
}

static void _displayFlushScreen(void *arg) {
    (void)arg;
    displayFlushMsg_t flushMsg;

    while (1) {
        if (OS_OK != OS_QueueReceive(&s_displayFlushQueue, &flushMsg, OS_WAIT_FOREVER)) {
            continue;
        }

        s_flushPending = true;

        uint32_t frame_start_ticks = OS_GetTicks();

        _lcdSetAddr(0, 0, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1);
        boardSpiLcdWriteData(s_framebuf, DISPLAY_PIXELS, false);

        uint32_t elapsed_ms = OS_TicksToMSecs(OS_GetTicks() - frame_start_ticks);
        OS_MsDelay((flushMsg.delay_ms > elapsed_ms) ? (flushMsg.delay_ms - elapsed_ms) : 1);

        s_flushPending = false;

        {
            displayMsg_t displayMsg = {
                .type = DISPLAY_MSG_SCREEN_FLUSH_FINISHED,
            };
            OS_QueueSend(&s_displayQueue, &displayMsg, OS_WAIT_FOREVER);
        }
    }
}

void _displayTaskEntry(void *arg) {
    (void)arg;
    displayAnim_t anim;
    displayMsg_t displayMsg;

    _lcdRegInit(initLineTable, sizeof(initLineTable) / sizeof(lcdInitLine_t));

    while (1) {
        if (OS_OK != OS_QueueReceive(&s_displayQueue, &displayMsg, OS_WAIT_FOREVER)) {
            continue;
        }

        switch (displayMsg.type) {
        case DISPLAY_MSG_STOP: {
            s_displayEnabled = false;

            while (s_flushPending) {
                OS_MsDelay(1);
            }

            break;
        }
        case DISPLAY_MSG_START: {
            s_displayEnabled = true;

            if (!s_framebuf) {
                s_framebuf = (uint16_t *)OS_Malloc(DISPLAY_PIXELS * sizeof(uint16_t));
                if (s_framebuf == NULL) {
                    s_displayEnabled = false;
                    LOG_W("display framebuf malloc failed, free heap:%lu", (unsigned long)OS_GetFreeHeapSize());
                    break;
                }
                memset(s_framebuf, 0, DISPLAY_PIXELS * sizeof(uint16_t));
            }

            while (s_flushPending) {
                OS_MsDelay(1);
            }

            if (!_displayAnimLoad(&anim, s_assetName) || !_displayScheduleFrame(&anim)) {
                anim.valid = false;
            }
            break;
        }
        case DISPLAY_MSG_SET_EMOJI: {
            if (!s_displayEnabled || !s_framebuf) {
                break;
            }

            while (s_flushPending) {
                OS_MsDelay(1);
            }

            if (displayMsg.asset_name[0] != '\0') {
                strncpy(s_assetName, displayMsg.asset_name, sizeof(s_assetName) - 1);
                s_assetName[sizeof(s_assetName) - 1] = '\0';
            }

            if (!_displayAnimLoad(&anim, s_assetName) || !_displayScheduleFrame(&anim)) {
                anim.valid = false;
            }
            break;
        }
        case DISPLAY_MSG_SCREEN_FLUSH_FINISHED: {
            if (!s_displayEnabled) {
                _displayFreeFramebuf(&anim);
                break;
            }

            if (!s_framebuf || !anim.valid) {
                break;
            }

            anim.frame_idx = (anim.frame_idx + 1) % anim.header.frame_count;
            if (!_displayScheduleFrame(&anim)) {
                anim.valid = false;
            }
            break;
        }
        default:
            break;
        }
    }
}

void displayInit(void) {
    LN_ASSERT(OS_OK == OS_QueueCreate(&s_displayFlushQueue, 1, sizeof(displayFlushMsg_t)));
    LN_ASSERT(OS_OK == OS_QueueCreate(&s_displayQueue, 4, sizeof(displayMsg_t)));
    OS_ThreadCreate(&s_displayFlushThread,
                    "flush",
                    _displayFlushScreen,
                    NULL,
                    OS_PRIORITY_LOW,
                    1024);

    OS_ThreadCreate(&s_displayThread,
                    "display",
                    _displayTaskEntry,
                    NULL,
                    OS_PRIORITY_LOW,
                    9 * 512);
}

void displayStart(void) {
    if (OS_QueueIsValid(&s_displayQueue) == false) {
        return;
    }

    displayMsg_t displayMsg = {
        .type = DISPLAY_MSG_START,
    };
    OS_QueueSend(&s_displayQueue, &displayMsg, OS_WAIT_FOREVER);
}

void displayStop(void) {
    if (OS_QueueIsValid(&s_displayQueue) == false) {
        return;
    }

    displayMsg_t displayMsg = {
        .type = DISPLAY_MSG_STOP,
    };
    OS_QueueSend(&s_displayQueue, &displayMsg, OS_WAIT_FOREVER);
}

void displaySetEmoji(const char *emoji) {
    displayMsg_t displayMsg;
    const char *asset_name = _emojiToAssetName(emoji);

    strncpy(s_assetName, asset_name, sizeof(s_assetName) - 1);
    s_assetName[sizeof(s_assetName) - 1] = '\0';

    if (OS_QueueIsValid(&s_displayQueue) == false) {
        return;
    }

    memset(&displayMsg, 0, sizeof(displayMsg));
    displayMsg.type = DISPLAY_MSG_SET_EMOJI;
    strncpy(displayMsg.asset_name, asset_name, sizeof(displayMsg.asset_name) - 1);
    OS_QueueSend(&s_displayQueue, &displayMsg, OS_WAIT_FOREVER);
}
