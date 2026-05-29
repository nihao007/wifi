#ifndef __ASSET_H__
#define __ASSET_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#define ASSET_NAME_MAX 32
#define ASSET_MAGIC    0x000555AAu
#define ASSET_VERSION  1u
#define ASSET_HEADER_SIZE 64u
#define ASSET_ENTRY_SIZE  64u

#define ASSET_FMT_RAW          0u
#define ASSET_FMT_RGB565_ANIM  1u

#define ASSET_ANIM_MAGIC       0x4E413552u /* "R5AN" little endian */
#define ASSET_ANIM_PIXEL_RGB565 1u

#define ASSET_ANIM_OP_SKIP     0u
#define ASSET_ANIM_OP_RUN      1u
#define ASSET_ANIM_OP_LITERAL  2u

typedef enum {
    ASSET_TYPE_OPUS = 1,
    ASSET_TYPE_GIF = 2,
} asset_type_t;

typedef struct {
    char name[ASSET_NAME_MAX];
    uint32_t type;
    uint32_t offset;
    uint32_t size;
    uint32_t crc32;
    uint32_t flags;
} asset_entry_t;

typedef struct {
    uint32_t magic;
    uint16_t width;
    uint16_t height;
    uint16_t fps;
    uint16_t pixel_format;
    uint16_t frame_count;
    uint16_t reserved;
    uint32_t frame_table_offset;
    uint32_t data_offset;
} asset_anim_header_t;

typedef struct {
    uint32_t offset;
    uint32_t size;
    uint32_t duration_ms;
} asset_anim_frame_t;

bool assetInit(void);
bool assetIsValid(void);
uint32_t assetTotalSize(void);
uint32_t assetCount(void);
bool assetFindByName(const char *name, asset_entry_t *entry);
bool assetFindByIndex(uint32_t index, asset_entry_t *entry);
bool assetRead(const asset_entry_t *entry, uint32_t offset, uint8_t *data, uint32_t size);
bool assetVerifyEntry(const asset_entry_t *entry);

#ifdef __cplusplus
}
#endif

#endif /* __ASSET_H__ */
