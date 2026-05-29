#include <string.h>

#include "osal/osal.h"

#include "asset.h"
#include "board.h"
#include "common.h"

#define LOG_TAG "[ASSET]"
#define LOG_LEVEL LOG_LEVEL_INFO
#include <utils/debug/ulog/ulog.h>

typedef struct __PACKED__ {
    uint32_t magic;
    uint16_t version;
    uint16_t header_size;
    uint32_t total_size;
    uint32_t entry_count;
    uint32_t entry_offset;
    uint32_t data_offset;
    uint32_t header_crc;
    uint32_t image_crc;
    uint32_t reserved[8];
} asset_header_disk_t;

typedef struct __PACKED__ {
    char name[ASSET_NAME_MAX];
    uint32_t type;
    uint32_t offset;
    uint32_t size;
    uint32_t crc32;
    uint32_t flags;
    uint32_t reserved[3];
} asset_entry_disk_t;

static asset_header_disk_t s_header;
static bool s_valid;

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

static uint32_t _crc32_flash(uint32_t addr, uint32_t size, uint32_t zero_pos, uint32_t zero_size) {
    uint8_t buf[256];
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t done = 0;

    while (done < size) {
        uint32_t chunk = size - done;
        if (chunk > sizeof(buf)) {
            chunk = sizeof(buf);
        }

        boardSpiFlashRead(addr + done, buf, chunk);
        if (zero_size) {
            uint32_t chunk_start = done;
            uint32_t chunk_end = done + chunk;
            uint32_t zero_end = zero_pos + zero_size;
            if (chunk_start < zero_end && zero_pos < chunk_end) {
                uint32_t patch_start = (zero_pos > chunk_start) ? zero_pos : chunk_start;
                uint32_t patch_end = (zero_end < chunk_end) ? zero_end : chunk_end;
                memset(buf + (patch_start - chunk_start), 0, patch_end - patch_start);
            }
        }
        crc = _crc32_update(crc, buf, chunk);
        done += chunk;
    }

    return crc ^ 0xFFFFFFFFu;
}

static bool _read_entry(uint32_t index, asset_entry_disk_t *entry) {
    if (!entry || index >= s_header.entry_count) {
        return false;
    }
    boardSpiFlashRead(s_header.entry_offset + index * ASSET_ENTRY_SIZE, (uint8_t *)entry, sizeof(*entry));
    return true;
}

static void _copy_entry(asset_entry_t *dst, const asset_entry_disk_t *src) {
    memset(dst, 0, sizeof(*dst));
    memcpy(dst->name, src->name, ASSET_NAME_MAX);
    dst->name[ASSET_NAME_MAX - 1] = '\0';
    dst->type = src->type;
    dst->offset = src->offset;
    dst->size = src->size;
    dst->crc32 = src->crc32;
    dst->flags = src->flags;
}

bool assetInit(void) {
    s_valid = false;
    memset(&s_header, 0, sizeof(s_header));

    boardSpiFlashRead(0, (uint8_t *)&s_header, sizeof(s_header));
    if (s_header.magic != ASSET_MAGIC || s_header.version != ASSET_VERSION ||
        s_header.header_size != ASSET_HEADER_SIZE || s_header.entry_offset != ASSET_HEADER_SIZE) {
        LOG_W("invalid asset header");
        return false;
    }
    if (s_header.entry_count == 0 || s_header.data_offset < (s_header.entry_offset + s_header.entry_count * ASSET_ENTRY_SIZE) ||
        s_header.total_size <= s_header.data_offset) {
        LOG_W("invalid asset layout");
        return false;
    }

    /* Header CRC only: full image CRC over external flash is too slow at boot. */
    uint32_t header_crc = _crc32_flash(0, s_header.data_offset, 24, 8);
    if (header_crc != s_header.header_crc) {
        LOG_W("header crc mismatch %08lx/%08lx", header_crc, s_header.header_crc);
        return false;
    }

    s_valid = true;
    LOG_I("asset ready, count:%lu size:%lu", s_header.entry_count, s_header.total_size);
    return true;
}

bool assetIsValid(void) {
    return s_valid;
}

uint32_t assetTotalSize(void) {
    return s_valid ? s_header.total_size : 0;
}

uint32_t assetCount(void) {
    return s_valid ? s_header.entry_count : 0;
}

bool assetFindByIndex(uint32_t index, asset_entry_t *entry) {
    asset_entry_disk_t disk_entry;

    if (!s_valid || !entry || !_read_entry(index, &disk_entry)) {
        return false;
    }
    _copy_entry(entry, &disk_entry);
    return true;
}

bool assetFindByName(const char *name, asset_entry_t *entry) {
    asset_entry_disk_t disk_entry;

    if (!s_valid || !name || !entry) {
        return false;
    }

    for (uint32_t i = 0; i < s_header.entry_count; ++i) {
        if (!_read_entry(i, &disk_entry)) {
            return false;
        }
        disk_entry.name[ASSET_NAME_MAX - 1] = '\0';
        if (strncmp(name, disk_entry.name, ASSET_NAME_MAX) == 0) {
            _copy_entry(entry, &disk_entry);
            return true;
        }
    }

    return false;
}

bool assetRead(const asset_entry_t *entry, uint32_t offset, uint8_t *data, uint32_t size) {
    if (!s_valid || !entry || !data || offset > entry->size || size > (entry->size - offset)) {
        return false;
    }
    boardSpiFlashRead(entry->offset + offset, data, size);
    return true;
}

bool assetVerifyEntry(const asset_entry_t *entry) {
    if (!s_valid || !entry) {
        return false;
    }
    return _crc32_flash(entry->offset, entry->size, 0, 0) == entry->crc32;
}
