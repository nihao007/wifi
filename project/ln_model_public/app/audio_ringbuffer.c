/**
 * @file   audio_ringbuffer.c
 * @brief  音频循环缓冲区模块实现
 */

#include <string.h>
#include "audio_ringbuffer.h"
#include "utils/debug/log.h"

/* 定义日志标签 */
#define RING_TAG "AUDIO_RING"

/* 全局变量 */
static opus_buffer_t g_opus_buffer;
static uint8_t g_opus_buffer_initialized = 0;  // 循环缓冲区初始化标志

/**
 * @brief 初始化循环缓冲区
 *
 * @return int 0表示成功，非0表示失败
 */
int audio_ringbuffer_init(void)
{
    if (g_opus_buffer_initialized) {
        return 0; // 已经初始化
    }

    memset(&g_opus_buffer, 0, sizeof(g_opus_buffer));

    // 创建互斥锁
    if (OS_MutexCreate(&g_opus_buffer.mutex) != OS_OK) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to create opus buffer mutex\r\n", RING_TAG);
        return -1;
    }

    // 创建信号量
    if (OS_SemaphoreCreate(&g_opus_buffer.sem, 0, MAX_FRAMES) != OS_OK) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to create opus buffer semaphore\r\n", RING_TAG);
        OS_MutexDelete(&g_opus_buffer.mutex);
        return -1;
    }

    g_opus_buffer_initialized = 1;
    LOG(LOG_LVL_INFO, "[%s] Opus buffer initialized\r\n", RING_TAG);
    return 0;
}

/**
 * @brief 销毁循环缓冲区，释放资源
 *
 * @return int 0表示成功，非0表示失败
 */
int audio_ringbuffer_deinit(void)
{
    if (!g_opus_buffer_initialized) {
        return 0; // 已经销毁或未初始化
    }

    // 确保信号量有值，避免线程一直阻塞
    for (int i = 0; i < g_opus_buffer.count; i++) {
        OS_SemaphoreRelease(&g_opus_buffer.sem);
    }

    // 删除信号量和互斥锁
    OS_MutexDelete(&g_opus_buffer.mutex);
    OS_SemaphoreDelete(&g_opus_buffer.sem);

    // 重置循环缓冲区状态
    memset(&g_opus_buffer, 0, sizeof(g_opus_buffer));
    g_opus_buffer_initialized = 0;

    LOG(LOG_LVL_INFO, "[%s] Opus buffer deinitialized\r\n", RING_TAG);
    return 0;
}

/**
 * @brief 添加音频帧到循环缓冲区
 *
 * @param data 音频数据
 * @param size 数据大小
 * @param type 帧类型
 * @return int 0表示成功，1表示缓冲区已满，-1表示错误
 */
int audio_ringbuffer_put(const uint8_t *data, uint16_t size, uint8_t type)
{
    int ret = 0;

    if (!g_opus_buffer_initialized || !data || size == 0 || size > MAX_FRAME_SIZE) {
        return -1;
    }

    // 加锁
    OS_MutexLock(&g_opus_buffer.mutex, OS_WAIT_FOREVER);

    // 检查缓冲区是否已满
    if (g_opus_buffer.count >= MAX_FRAMES) {
        // LOG(LOG_LVL_WARN, "[%s] Opus buffer full, stopping reception\r\n", RING_TAG);
        g_opus_buffer.stop_receiving = 1;
        ret = 1; // 缓冲区已满
    } else {
        // 将帧复制到缓冲区
        audio_frame_t *frame = &g_opus_buffer.frames[g_opus_buffer.write_idx];
        memcpy(frame->data, data, size);
        frame->size = size;
        frame->type = type;

        // 更新写索引和计数
        g_opus_buffer.write_idx = (g_opus_buffer.write_idx + 1) % MAX_FRAMES;
        g_opus_buffer.count++;

        // 减少缓冲区满标志
        if (g_opus_buffer.count < MAX_FRAMES - 5) { // 留有余量再恢复接收
            g_opus_buffer.stop_receiving = 0;
        }

        // 发送信号通知处理线程
        OS_SemaphoreRelease(&g_opus_buffer.sem);
        ret = 0; // 成功
    }

    // 解锁
    OS_MutexUnlock(&g_opus_buffer.mutex);

    return ret;
}

/**
 * @brief 从循环缓冲区获取音频帧
 *
 * @param frame 音频帧输出
 * @return int 0表示成功，-1表示错误或空
 */
int audio_ringbuffer_get(audio_frame_t *frame)
{
    int ret = -1;

    if (!g_opus_buffer_initialized || !frame) {
        return -1;
    }

    // 加锁
    OS_MutexLock(&g_opus_buffer.mutex, OS_WAIT_FOREVER);

    // 检查缓冲区是否为空
    if (g_opus_buffer.count == 0) {
        ret = -1; // 缓冲区为空
    } else {
        // 获取帧数据
        audio_frame_t *src_frame = &g_opus_buffer.frames[g_opus_buffer.read_idx];
        memcpy(frame->data, src_frame->data, src_frame->size);
        frame->size = src_frame->size;
        frame->type = src_frame->type;

        // 更新读索引和计数
        g_opus_buffer.read_idx = (g_opus_buffer.read_idx + 1) % MAX_FRAMES;
        g_opus_buffer.count--;

        // 重置缓冲区满标志
        if (g_opus_buffer.count < MAX_FRAMES / 2) {
            g_opus_buffer.stop_receiving = 0;
        }

        ret = 0; // 成功
    }

    // 解锁
    OS_MutexUnlock(&g_opus_buffer.mutex);

    return ret;
}

/**
 * @brief 检查循环缓冲区是否应该停止接收
 *
 * @return int 1表示停止接收，0表示继续接收
 */
int audio_ringbuffer_should_stop_receiving(void)
{
    int stop = 0;

    if (!g_opus_buffer_initialized) {
        return 0;
    }

    // 加锁
    OS_MutexLock(&g_opus_buffer.mutex, OS_WAIT_FOREVER);
    stop = g_opus_buffer.stop_receiving;
    OS_MutexUnlock(&g_opus_buffer.mutex);

    return stop;
}

/**
 * @brief 等待音频帧可用
 *
 * @param timeout_ms 超时时间(毫秒)
 * @return int 0表示成功，-1表示超时或错误
 */
int audio_ringbuffer_wait(uint32_t timeout_ms)
{
    if (!g_opus_buffer_initialized) {
        return -1;
    }

    // 等待信号量，表示有新的音频数据
    if (OS_SemaphoreWait(&g_opus_buffer.sem, timeout_ms) == OS_OK) {
        return 0;  // 成功
    }

    return -1;  // 超时或错误
}

/**
 * @brief 获取当前缓冲区中的帧数量
 *
 * @return uint32_t 当前帧数量
 */
uint32_t audio_ringbuffer_get_count(void)
{
    uint32_t count = 0;

    if (!g_opus_buffer_initialized) {
        return 0;
    }

    // 加锁
    OS_MutexLock(&g_opus_buffer.mutex, OS_WAIT_FOREVER);
    count = g_opus_buffer.count;
    OS_MutexUnlock(&g_opus_buffer.mutex);

    return count;
}

/**
 * @brief 清空循环缓冲区
 *
 * @return int 0表示成功
 */
int audio_ringbuffer_clear(void)
{
    int count_to_clear;
    
    if (!g_opus_buffer_initialized) {
        return -1;
    }

    // 加锁
    OS_MutexLock(&g_opus_buffer.mutex, OS_WAIT_FOREVER);
    
    // 保存当前计数，用于清除信号量
    count_to_clear = g_opus_buffer.count;

    // 重置计数器和索引
    g_opus_buffer.count = 0;
    g_opus_buffer.write_idx = 0;
    g_opus_buffer.read_idx = 0;
    g_opus_buffer.stop_receiving = 0;
    
    // 解锁
    OS_MutexUnlock(&g_opus_buffer.mutex);
    
    // 清空信号量（消耗掉所有现有的信号量）
    for (int i = 0; i < count_to_clear; i++) {
        // 非阻塞方式尝试获取信号量，使其计数降为0
        OS_SemaphoreWait(&g_opus_buffer.sem, 0); 
    }
    
    // 再释放一个信号量，确保任何正在等待的线程能够被唤醒
    // 这样线程会醒来，发现缓冲区为空，然后重新等待新数据
    if (count_to_clear > 0) {
        OS_SemaphoreRelease(&g_opus_buffer.sem);
    }

    return 0;
}
