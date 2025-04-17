/**
 * @file   audio_ringbuffer.h
 * @brief  音频循环缓冲区模块，用于管理音频数据的缓存和传输
 */

#ifndef AUDIO_RINGBUFFER_H
#define AUDIO_RINGBUFFER_H

#include <stdint.h>
#include "osal/osal.h"

/* 定义音频循环缓冲区相关常量 */
#define MAX_FRAMES              8        // 最大帧数
#define MAX_FRAME_SIZE          (256)     // 最大帧大小

/* 音频帧结构体 */
typedef struct {
    uint8_t  data[MAX_FRAME_SIZE];  // 帧数据
    uint16_t size;                   // 数据大小
    uint8_t  type;                   // 帧类型 (0:首帧, 1:中间帧, 2:尾帧)
} audio_frame_t;

/* 循环缓冲区结构体 */
typedef struct {
    audio_frame_t frames[MAX_FRAMES];  // 帧数组
    uint32_t      write_idx;           // 写索引
    uint32_t      read_idx;            // 读索引
    uint32_t      count;               // 当前缓冲区中的帧数量
    OS_Mutex_t    mutex;               // 互斥锁
    OS_Semaphore_t sem;                // 信号量，用于通知有新数据
    uint8_t       stop_receiving;      // 停止接收标志（缓冲区满）
} opus_buffer_t;

/**
 * @brief 初始化循环缓冲区
 *
 * @return int 0表示成功，非0表示失败
 */
int audio_ringbuffer_init(void);

/**
 * @brief 销毁循环缓冲区，释放资源
 *
 * @return int 0表示成功，非0表示失败
 */
int audio_ringbuffer_deinit(void);

/**
 * @brief 添加音频帧到循环缓冲区
 *
 * @param data 音频数据
 * @param size 数据大小
 * @param type 帧类型
 * @return int 0表示成功，1表示缓冲区已满，-1表示错误
 */
int audio_ringbuffer_put(const uint8_t *data, uint16_t size, uint8_t type);

/**
 * @brief 从循环缓冲区获取音频帧
 *
 * @param frame 音频帧输出
 * @return int 0表示成功，-1表示错误或空
 */
int audio_ringbuffer_get(audio_frame_t *frame);

/**
 * @brief 检查循环缓冲区是否应该停止接收
 *
 * @return int 1表示停止接收，0表示继续接收
 */
int audio_ringbuffer_should_stop_receiving(void);

/**
 * @brief 等待音频帧可用
 *
 * @param timeout_ms 超时时间(毫秒)
 * @return int 0表示成功，-1表示超时或错误
 */
int audio_ringbuffer_wait(uint32_t timeout_ms);

/**
 * @brief 获取当前缓冲区中的帧数量
 *
 * @return uint32_t 当前帧数量
 */
uint32_t audio_ringbuffer_get_count(void);

/**
 * @brief 清空循环缓冲区
 *
 * @return int 0表示成功
 */
int audio_ringbuffer_clear(void);

#endif /* AUDIO_RINGBUFFER_H */