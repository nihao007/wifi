#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include "audio_data.h"

// 音频格式枚举
typedef enum sbot_audio_fmt {
    SBOT_AUDIO_FMT_PCM = 0,
    SBOT_AUDIO_FMT_SPEEX = 1,
    SBOT_AUDIO_FMT_OPUS = 2,
    SBOT_AUDIO_FMT_MP3 = 3,
} sbot_audio_fmt_t;

// 音频资源结构体
typedef struct audio_res {
    uint8_t *base;           // 数据起始地址
    uint8_t *end;            // 数据结束地址
    uint8_t framesize;       // 数据帧长
    sbot_audio_fmt_t format; // 音频流类型
} sbot_audio_res_t;

// 分离式二进制格式设计
// ========================================
// 文件头部 (12字节)
typedef struct {
    uint8_t  magic[4];       // 魔数 "SADB"
    uint16_t version;        // 版本号
    uint16_t audio_count;    // 音频条目总数
    uint32_t data_offset;    // 音频数据区起始偏移
} __attribute__((packed)) sbot_audio_header_t;

// 音频条目头部 (16字节) - 集中存储在头部区域
typedef struct {
    uint32_t audio_id;       // 音频ID (0-4294967295)
    uint32_t data_offset;    // 相对于数据区的偏移
    uint32_t data_size;      // 音频数据大小
    uint8_t  framesize;      // 帧大小
    uint8_t  format;         // 音频格式
    uint8_t  variant_id;     // 变体ID (0-255，同一ID的不同音频)
    uint8_t  reserved;       // 保留字段，4字节对齐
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

static uint32_t simple_rand(void) {
    random_seed = random_seed * 1103515245 + 12345;
    return (random_seed >> 16) & 0x7FFF;
}

static void simple_srand(uint32_t seed) {
    random_seed = seed;
}

sbot_audio_res_t *sbot_audio_res_get(int id) {
    static sbot_audio_res_t audio_res;
    #define MAX_MATCH 16
    int match_indices[MAX_MATCH];
    int matching_count = 0;

    if (id < 0) return NULL;

    const sbot_audio_header_t *header = (const sbot_audio_header_t *)audio_bin_data;
    if (header->magic[0] != 'S' || header->magic[1] != 'A' ||
        header->magic[2] != 'D' || header->magic[3] != 'B') {
        return NULL;
    }

    const sbot_audio_entry_header_t *entries =
        (const sbot_audio_entry_header_t *)(audio_bin_data + sizeof(sbot_audio_header_t));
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
    audio_res.framesize = entries[entry_idx].framesize;
    audio_res.format = (sbot_audio_fmt_t)entries[entry_idx].format;

    return &audio_res;
}

// 辅助函数：获取指定ID的音频变体数量（高效实现）
int sbot_audio_get_variant_count(int id) {
    if (id < 0) {
        return 0;
    }

    const sbot_audio_header_t *header = (const sbot_audio_header_t *)audio_bin_data;

    // 验证魔数
    if (header->magic[0] != 'S' || header->magic[1] != 'A' ||
        header->magic[2] != 'D' || header->magic[3] != 'B') {
        return 0;
    }

    // 获取条目头部区域
    const sbot_audio_entry_header_t *entries =
        (const sbot_audio_entry_header_t *)(audio_bin_data + sizeof(sbot_audio_header_t));

    int count = 0;
    for (uint16_t i = 0; i < header->audio_count; i++) {
        if (entries[i].audio_id == (uint32_t)id) {
            count++;
        }
    }

    return count;
}

// 辅助函数：获取指定ID和变体的音频（高效实现）
sbot_audio_res_t *sbot_audio_res_get_variant(int id, int variant_id) {
    static sbot_audio_res_t audio_res;

    if (id < 0 || variant_id < 0) {
        return NULL;
    }

    const sbot_audio_header_t *header = (const sbot_audio_header_t *)audio_bin_data;

    // 验证魔数
    if (header->magic[0] != 'S' || header->magic[1] != 'A' ||
        header->magic[2] != 'D' || header->magic[3] != 'B') {
        return NULL;
    }

    // 获取条目头部区域和数据区域
    const sbot_audio_entry_header_t *entries =
        (const sbot_audio_entry_header_t *)(audio_bin_data + sizeof(sbot_audio_header_t));
    const uint8_t *data_base = audio_bin_data + header->data_offset;

    // 直接在条目头部区域查找
    for (uint16_t i = 0; i < header->audio_count; i++) {
        if (entries[i].audio_id == (uint32_t)id &&
            entries[i].variant_id == (uint8_t)variant_id) {

            // 计算音频数据的实际位置
            const uint8_t *audio_data = data_base + entries[i].data_offset;

            // 填充返回结构体
            audio_res.base = (uint8_t *)audio_data;
            audio_res.end = (uint8_t *)(audio_data + entries[i].data_size);
            audio_res.framesize = entries[i].framesize;
            audio_res.format = (sbot_audio_fmt_t)entries[i].format;

            return &audio_res;
        }
    }

    return NULL;
}

// 辅助函数：列出所有可用的音频ID（高效实现）
int sbot_audio_list_ids(uint32_t *id_array, int max_count) {
    if (id_array == NULL || max_count <= 0) {
        return -1;
    }

    const sbot_audio_header_t *header = (const sbot_audio_header_t *)audio_bin_data;

    // 验证魔数
    if (header->magic[0] != 'S' || header->magic[1] != 'A' ||
        header->magic[2] != 'D' || header->magic[3] != 'B') {
        return -1;
    }

    // 获取条目头部区域
    const sbot_audio_entry_header_t *entries =
        (const sbot_audio_entry_header_t *)(audio_bin_data + sizeof(sbot_audio_header_t));

    int count = 0;
    uint32_t last_id = 0xFFFFFFFF; // 用于去重

    for (uint16_t i = 0; i < header->audio_count && count < max_count; i++) {
        // 简单去重（假设ID按顺序排列）
        if (entries[i].audio_id != last_id) {
            id_array[count++] = entries[i].audio_id;
            last_id = entries[i].audio_id;
        }
    }

    return count;
}

// 使用示例
void main(void)
{
    printf("=== 分离式格式性能测试 ===\n");

    // 高效随机选择测试
    // printf("Random Selection Test:\n");
    // for (int i = 0; i < 5; i++) {
    //     sbot_audio_res_t *audio = sbot_audio_res_get(100);
    //     if (audio != NULL) {
    //         printf("  Attempt %d: format=%d, framesize=%d, size=%ld, base:%p, end:%p\n",
    //                i+1, audio->format, audio->framesize, audio->end - audio->base, audio->base, audio->end);
    //     }
    // }
    sbot_audio_res_t *audio = sbot_audio_res_get(100);
    if (audio != NULL) {
        printf("format=%d, framesize=%d, size=%ld, base:%ld, end:%ld\n",
                audio->format, audio->framesize, audio->end - audio->base, audio->base-audio_bin_data, audio->end-audio_bin_data);
        for (int i = 0; i < audio->end - audio->base; i++) {
            printf("%#x, ", audio->base[i]);
        }
        printf("\n");
    }

    // 变体数量查询（只读取头部区域）
    int variant_count = sbot_audio_get_variant_count(100);
    printf("\nID=100 has %d variants (header-only lookup)\n", variant_count);

    // 精确变体获取（只读取头部区域）
    printf("\nSpecific Variant Test:\n");
    for (int variant = 0; variant < variant_count; variant++) {
        sbot_audio_res_t *audio = sbot_audio_res_get_variant(100, variant);
        if (audio != NULL) {
            printf("  ID=100, variant=%d: format=%d, size=%ld\n",
                   variant, audio->format, audio->end - audio->base);
        }
    }
}
