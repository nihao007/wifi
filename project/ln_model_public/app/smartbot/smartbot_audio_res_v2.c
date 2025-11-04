#include <stddef.h>

#include "log.h"
#include "smartbot_audio_res.h"
#include "time.h"


// 二进制格式
// ========================================
// 文件头部 (12字节)
typedef struct {
    uint8_t magic[4];      // 魔数 "SADB"
    uint16_t version;      // 版本号
    uint16_t audio_count;  // 音频条目总数
    uint32_t data_offset;  // 音频数据区起始偏移
} __attribute__((packed)) sbot_audio_header_t;

// 音频条目头部 (16字节) - 集中存储在头部区域
typedef struct {
    uint32_t audio_id;     // 音频ID (0-4294967295)
    uint32_t data_offset;  // 相对于数据区的偏移
    uint32_t data_size;    // 音频数据大小
    uint8_t frame_length;  // 帧长度，20ms,40ms,60ms
    uint8_t format;        // 音频格式
    uint8_t variant_id;    // 变体ID (0-255，同一ID的不同音频)
    uint8_t reserved;      // 保留字段，4字节对齐
} __attribute__((packed)) sbot_audio_entry_header_t;

// 二进制数据格式:
// +----------------------+
// | 文件头部(12字节)      |
// +----------------------+
// | 条目头部1(16字节)     |
// | 条目头部2(16字节)     |
// | 条目头部3(16字节)     |
// | ...                  |
// | 条目头部N(16字节)     |
// +----------------------+
// | 音频数据1            |
// | 音频数据2            |
// | 音频数据3            |
// | ...                  |
// | 音频数据N            |
// +----------------------+

// 简单线性同余随机数生成器
static uint32_t random_seed = 1;
// 音频二进制数据指针
static const uint8_t *audio_bin_data = NULL;

static inline uint32_t simple_rand(void)
{
    random_seed = random_seed * 1103515245 + 12345;
    return (random_seed >> 16) & 0x7FFF;
}

static inline void simple_srand(uint32_t seed)
{
    random_seed = seed;
}

#define MAX_MATCH 16

sbot_audio_res_t *sbot_audio_res_get(sbot_audio_res_id_t id)
{
    static sbot_audio_res_t audio_res;
    int match_indices[MAX_MATCH];
    int matching_count = 0;

    const sbot_audio_header_t *header = (const sbot_audio_header_t *)audio_bin_data;
    if (header->magic[0] != 'S' || header->magic[1] != 'A' ||
        header->magic[2] != 'D' || header->magic[3] != 'B') {
        return NULL;
    }

    const sbot_audio_entry_header_t *entries = (const sbot_audio_entry_header_t *)(audio_bin_data +
                                                sizeof(sbot_audio_header_t));
    const uint8_t *data_base = audio_bin_data + header->data_offset;

    for (uint16_t i = 0; i < header->audio_count; i++) {
        if (entries[i].audio_id == (uint32_t)id) {
            if (matching_count < MAX_MATCH) {
                match_indices[matching_count++] = i;
            }
        }
    }
    if (matching_count == 0) return NULL;

    static int seed_initialized = 0;
    if (!seed_initialized) {
        simple_srand((uint32_t)time(NULL));
        seed_initialized = 1;
    }
    int target_index = simple_rand() % matching_count;
    int entry_idx = match_indices[target_index];

    const uint8_t *audio_data = data_base + entries[entry_idx].data_offset;
    audio_res.base = (uint8_t *)audio_data;
    audio_res.end = (uint8_t *)(audio_data + entries[entry_idx].data_size);
    audio_res.format = (sbot_audio_fmt_t)entries[entry_idx].format;
    if (audio_res.format == SBOT_AUDIO_FMT_OPUS) {
        switch (entries[entry_idx].frame_length) {
            case 20:
                audio_res.framesize = 40;
                break;
            case 40:
                audio_res.framesize = 80;
                break;
            case 60:
                audio_res.framesize = 80;
                break;
            default:
                LOG(LOG_LVL_ERROR, "Unsupported opus frame length");
                return NULL;
        }
    } else {
        LOG(LOG_LVL_ERROR, "Unsupported audio stream format");
    }

    return &audio_res;
}

void sbot_audio_res_init(const uint8_t *bin_data)
{
    LN_ASSERT(bin_data != NULL);
    audio_bin_data = bin_data;
}
