/**
 * @file   uart_protocol.c
 * @brief  串口通信协议实现
 */

#include "uart_protocol.h"
#include "osal/osal.h"
#include "utils/debug/log.h"
#include "serial/serial.h"
#include "kernel/FreeRTOS_Adapter/freertos_thread.h"
#include "kernel/FreeRTOS_Adapter/freertos_queue.h"
#include "kernel/FreeRTOS_Adapter/freertos_semaphore.h"

/* 定义日志标签 */
#define UART_TAG "UART"

/* 定义任务优先级和栈大小 */
#define UART_TASK_PRIORITY       OS_PRIORITY_NORMAL
#define UART_TASK_STACK_SIZE     (2*1024)  // 2KB栈大小

/* 串口接收数据结构 */
typedef struct {
    uint8_t  data[UART_RX_PROCESS_BUF_SIZE];
    uint16_t len;
} uart_rx_data_t;

/* 全局变量 */
static Serial_t       g_uart_serial;
static OS_Thread_t    g_uart_thread;
static OS_Semaphore_t g_uart_rx_sem;
static OS_Mutex_t     g_uart_tx_lock;
static OS_Queue_t     g_uart_rx_queue;
static uint8_t        g_uart_initialized = 0;

/* 函数前置声明 */
static void uart_rx_callback(void);
static void uart_task_entry(void *arg);
static uint8_t calculate_checksum(uint8_t *data, uint16_t len);

/**
 * @brief 串口接收回调函数
 *
 * 当串口接收到数据时，该函数被调用，释放信号量通知处理线程
 */
static void uart_rx_callback(void)
{
    OS_SemaphoreRelease(&g_uart_rx_sem);
}

/**
 * @brief 计算校验和
 *
 * @param data 数据缓冲区
 * @param len  数据长度
 * @return uint8_t 校验和
 */
static uint8_t calculate_checksum(uint8_t *data, uint16_t len)
{
    uint8_t checksum = 0;
    for (uint16_t i = 0; i < len; i++) {
        checksum += data[i];
    }
    return checksum % 256;
}

/**
 * @brief 串口任务入口函数
 *
 * 处理串口接收和发送数据，确保读取完整消息
 *
 * @param arg 任务参数
 */
static void uart_task_entry(void *arg)
{
    Serial_t *port = (Serial_t *)arg;
    uart_rx_data_t rx_data;
    uint8_t ch;
    int len = 0;

    // 帧解析状态机状态
    typedef enum {
        FRAME_STATE_HEAD1,       // 等待第一个帧头字节
        FRAME_STATE_HEAD2,       // 等待第二个帧头字节
        FRAME_STATE_VERSION,     // 等待协议版本
        FRAME_STATE_CMD,         // 等待命令字
        FRAME_STATE_LEN_HIGH,    // 等待数据长度高字节
        FRAME_STATE_LEN_LOW,     // 等待数据长度低字节
        FRAME_STATE_DATA,        // 接收数据
        FRAME_STATE_CHECKSUM     // 接收校验和
    } frame_state_t;

    frame_state_t state = FRAME_STATE_HEAD1;
    uint16_t data_len = 0;       // 数据长度
    uint16_t data_count = 0;     // 已接收数据计数

    while (1) {
        /* 等待串口接收数据 */
        if (OS_SemaphoreWait(&g_uart_rx_sem, OS_WAIT_FOREVER) == OS_OK) {
            /* 读取并处理数据 */
            while (!fifo_isempty(&port->rxfifo)) {
                // 读取一个字节
                len = serial_read(port, &ch, 1);
                if (len <= 0) {
                    // 没有更多数据可读，等待下一次通知
                    break;
                }

                // 根据当前状态处理接收到的字节
                switch (state) {
                    case FRAME_STATE_HEAD1:
                        // 检查第一个帧头字节
                        if (ch == FRAME_FIRST) {
                            // 重置接收缓冲区
                            rx_data.len = 0;
                            rx_data.data[rx_data.len++] = ch;
                            state = FRAME_STATE_HEAD2;
                        }
                        break;

                    case FRAME_STATE_HEAD2:
                        // 检查第二个帧头字节
                        if (ch == FRAME_SECOND) {
                            rx_data.data[rx_data.len++] = ch;
                            state = FRAME_STATE_VERSION;
                        } else {
                            // 帧头错误，重新开始
                            LOG(LOG_LVL_ERROR, "[%s] Invalid frame header: 0x%02X 0x%02X\r\n",
                                UART_TAG, ch, rx_data.data[rx_data.len-1]);
                            state = FRAME_STATE_HEAD1;
                        }
                        break;

                    case FRAME_STATE_VERSION:
                        // 接收协议版本
                        rx_data.data[rx_data.len++] = ch;
                        state = FRAME_STATE_CMD;
                        break;

                    case FRAME_STATE_CMD:
                        // 接收命令字
                        rx_data.data[rx_data.len++] = ch;
                        state = FRAME_STATE_LEN_HIGH;
                        break;

                    case FRAME_STATE_LEN_HIGH:
                        // 接收数据长度高字节
                        rx_data.data[rx_data.len++] = ch;
                        data_len = (uint16_t)ch << 8;
                        state = FRAME_STATE_LEN_LOW;
                        break;

                    case FRAME_STATE_LEN_LOW:
                        // 接收数据长度低字节
                        rx_data.data[rx_data.len++] = ch;
                        data_len |= ch;

                        // 检查数据长度是否合法
                        if (data_len == 0) {
                            // 没有数据，直接接收校验和
                            state = FRAME_STATE_CHECKSUM;
                        } else if (data_len + PROTOCOL_HEAD_LEN > UART_RX_PROCESS_BUF_SIZE) {
                            // 数据长度超出缓冲区大小，丢弃该帧
                            LOG(LOG_LVL_ERROR, "[%s] Data length too large: %d\r\n", UART_TAG, data_len);
                            state = FRAME_STATE_HEAD1;
                        } else {
                            // 开始接收数据
                            data_count = 0;
                            state = FRAME_STATE_DATA;
                        }
                        break;

                    case FRAME_STATE_DATA:
                        // 接收数据
                        rx_data.data[rx_data.len++] = ch;
                        data_count++;

                        // 检查是否接收完所有数据
                        if (data_count >= data_len) {
                            state = FRAME_STATE_CHECKSUM;
                        }
                        break;

                    case FRAME_STATE_CHECKSUM:
                        // 接收校验和
                        rx_data.data[rx_data.len++] = ch;

                        // 完整帧接收完毕，放入队列
                        uart_rx_data_t *queue_data = OS_Malloc(sizeof(uart_rx_data_t));
                        if (queue_data) {
                            memcpy(queue_data, &rx_data, sizeof(uart_rx_data_t));
                            if (OS_QueueSend(&g_uart_rx_queue, &queue_data, 0) != OS_OK) {
                                LOG(LOG_LVL_ERROR, "[%s] Failed to send data to rx queue\r\n", UART_TAG);
                                OS_Free(queue_data);
                            }
                        } else {
                            LOG(LOG_LVL_ERROR, "[%s] Failed to allocate memory for rx data\r\n", UART_TAG);
                        }

                        // 重置状态，准备接收下一帧
                        state = FRAME_STATE_HEAD1;
                        break;

                    default:
                        // 未知状态，重置
                        state = FRAME_STATE_HEAD1;
                        break;
                }

                // 检查缓冲区是否已满
                if (rx_data.len >= UART_RX_PROCESS_BUF_SIZE) {
                    LOG(LOG_LVL_ERROR, "[%s] Receive buffer overflow\r\n", UART_TAG);
                    state = FRAME_STATE_HEAD1;
                    rx_data.len = 0;
                }
            }
        }
    }
}

/**
 * @brief 初始化串口通信
 *
 * @param port     串口端口号
 * @param baudrate 波特率
 * @return int32_t 0表示成功，非0表示失败
 */
int32_t smartbot_uart_init(uint8_t port, uint32_t baudrate)
{
    /* 检查是否已初始化 */
    if (g_uart_initialized) {
        LOG(LOG_LVL_WARN, "[%s] UART already initialized\r\n", UART_TAG);
        return 0;
    }

    /* 初始化串口 */
    if (port > SER_PORT_UART1) {
        LOG(LOG_LVL_ERROR, "[%s] Invalid UART port: %d\r\n", UART_TAG, port);
        return -1;
    }

    /* 初始化串口设备 */
    serial_init(&g_uart_serial, port, baudrate, uart_rx_callback);

    /* 创建信号量 */
    if (OS_SemaphoreCreate(&g_uart_rx_sem, 0, 1024) != OS_OK) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to create rx semaphore\r\n", UART_TAG);
        return -1;
    }

    OS_MutexCreate(&g_uart_tx_lock);

    /* 创建接收队列 */
    if (OS_QueueCreate(&g_uart_rx_queue, UART_RX_QUEUE_NUM, sizeof(uart_rx_data_t*)) != OS_OK) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to create rx queue\r\n", UART_TAG);
        OS_SemaphoreDelete(&g_uart_rx_sem);
        return -1;
    }

    /* 创建串口处理线程 */
    if (OS_ThreadCreate(&g_uart_thread, "UART_Task", uart_task_entry,
                                &g_uart_serial, UART_TASK_PRIORITY, UART_TASK_STACK_SIZE) != OS_OK) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to create UART task\r\n", UART_TAG);
        OS_SemaphoreDelete(&g_uart_rx_sem);
        OS_QueueDelete(&g_uart_rx_queue);
        return -1;
    }

    g_uart_initialized = 1;
    LOG(LOG_LVL_INFO, "[%s] UART initialized successfully, port: %d, baudrate: %d\r\n",
        UART_TAG, port, baudrate);

    return 0;
}

/**
 * @brief 发送数据到串口
 *
 * @param cmd      命令字
 * @param data_len 数据长度
 * @param data     数据指针
 * @return int32_t 发送的字节数，负值表示失败
 */
int32_t smartbot_uart_send(uint8_t cmd, uint16_t data_len, uint8_t* data)
{
    uint8_t header[PROTOCOL_HEAD_LEN-1];
    uint8_t checksum = 0;
    int32_t ret = 0;
    int32_t total_sent = 0;
    uint16_t frame_len = PROTOCOL_HEAD_LEN + data_len; // 头部 + 数据 + 校验和

    /* 检查初始化状态 */
    if (!g_uart_initialized) {
        LOG(LOG_LVL_ERROR, "[%s] UART not initialized\r\n", UART_TAG);
        return -1;
    }

    /* 检查参数 */
    if (data_len > 0 && data == NULL) {
        LOG(LOG_LVL_ERROR, "[%s] Invalid parameters\r\n", UART_TAG);
        return -1;
    }

    /* 构建帧头 */
    header[0] = FRAME_FIRST;                  // 帧头第一字节
    header[1] = FRAME_SECOND;                 // 帧头第二字节
    header[2] = MCU_RX_VER;                   // 协议版本
    header[3] = CMD_WORD;                     // 命令字
    header[4] = (data_len >> 8) & 0xFF;       // 数据长度高字节
    header[5] = data_len & 0xFF;              // 数据长度低字节

    /* 计算校验和 */
    // 先计算头部的校验和
    for (int i = 0; i < sizeof(header); i++) {
        checksum += header[i];
    }

    // 再计算数据部分的校验和
    if (data_len > 0 && data != NULL) {
        for (uint16_t i = 0; i < data_len; i++) {
            checksum += data[i];
        }
    }

    checksum %= 256; // 确保校验和在一个字节范围内

    OS_MutexLock(&g_uart_tx_lock, OS_WAIT_FOREVER);

    /* 分段发送数据 */
    // 1. 发送帧头
    ret = serial_write(&g_uart_serial, header, sizeof(header));
    if (ret != sizeof(header)) {
        // LOG(LOG_LVL_ERROR, "[%s] Failed to send header, expected: %d, actual: %d\r\n",
        //     UART_TAG, sizeof(header), ret);
        // return -1;
        goto __EXIT;
    }
    total_sent += ret;

    // 2. 发送数据部分（如果有）
    if (data_len > 0 && data != NULL) {
        ret = serial_write(&g_uart_serial, data, data_len);
        if (ret != data_len) {
            // LOG(LOG_LVL_ERROR, "[%s] Failed to send data, expected: %d, actual: %d\r\n",
            //     UART_TAG, data_len, ret);
            // return -1;
            goto __EXIT;
        }
        total_sent += ret;
    }

    // 3. 发送校验和
    ret = serial_write(&g_uart_serial, &checksum, 1);
    if (ret != 1) {
        // LOG(LOG_LVL_ERROR, "[%s] Failed to send checksum\r\n", UART_TAG);
        // return -1;
        goto __EXIT;
    }
    total_sent += ret;

    if (total_sent != frame_len) {
        // LOG(LOG_LVL_ERROR, "[%s] Total sent bytes mismatch, expected: %d, actual: %d\r\n",
        //     UART_TAG, frame_len, total_sent);
        // return -1;
        goto __EXIT;
    }

    OS_MutexUnlock(&g_uart_tx_lock);
    return total_sent;

__EXIT:
    OS_MutexUnlock(&g_uart_tx_lock);
    return -1;
}

/**
 * @brief 接收串口数据
 *
 * @param smartbot_frame 帧结构体指针
 * @param timeout_ms     超时时间(毫秒)
 * @param recv_buf       接收缓冲区
 * @return int32_t       接收的字节数，负值表示失败
 */
int32_t smartbot_uart_recv(SMARTBOT_FRAME *smartbot_frame, uint32_t timeout_ms, uint8_t *recv_buf)
{
    uart_rx_data_t *rx_data = NULL;
    uint16_t data_len = 0;
    uint8_t checksum = 0;
    uint8_t calculated_checksum = 0;
    int32_t ret = 0;

    /* 检查初始化状态 */
    if (!g_uart_initialized) {
        LOG(LOG_LVL_ERROR, "[%s] UART not initialized\r\n", UART_TAG);
        return -1;
    }

    /* 检查参数 */
    if (smartbot_frame == NULL || recv_buf == NULL) {
        LOG(LOG_LVL_ERROR, "[%s] Invalid parameters\r\n", UART_TAG);
        return -1;
    }

    /* 从队列接收数据 */
    if (OS_QueueReceive(&g_uart_rx_queue, &rx_data, timeout_ms) != OS_OK) {
        return 0; // 超时，没有数据
    }

    /* 检查数据长度 */
    if (rx_data->len < PROTOCOL_HEAD_LEN) { // 至少包含头部和校验和
        LOG(LOG_LVL_ERROR, "[%s] Received data too short: %d\r\n", UART_TAG, rx_data->len);
        OS_Free(rx_data);
        return -1;
    }

    /* 检查帧头 */
    if (rx_data->data[0] != FRAME_FIRST || rx_data->data[1] != FRAME_SECOND) {
        LOG(LOG_LVL_ERROR, "[%s] Invalid frame header: 0x%02X 0x%02X\r\n",
            UART_TAG, rx_data->data[0], rx_data->data[1]);
        OS_Free(rx_data);
        return -1;
    }

    /* 检查协议版本 */
    if (rx_data->data[2] != MCU_TX_VER) {
        LOG(LOG_LVL_ERROR, "[%s] Invalid protocol version: 0x%02X\r\n", UART_TAG, rx_data->data[2]);
        OS_Free(rx_data);
        return -1;
    }

    /* 获取数据长度 - 注意大小端转换 */
    data_len = rx_data->data[5] | (rx_data->data[4] << 8);

    /* 检查数据长度 */
    if (rx_data->len < PROTOCOL_HEAD_LEN + data_len) { // 头部 + 数据 + 校验和
        LOG(LOG_LVL_ERROR, "[%s] Incomplete frame, expected: %d, actual: %d\r\n",
            UART_TAG, PROTOCOL_HEAD_LEN + data_len, rx_data->len);
        OS_Free(rx_data);
        return -1;
    }

    /* 验证校验和 */
    checksum = rx_data->data[PROTOCOL_HEAD_LEN + data_len - 1];
    calculated_checksum = calculate_checksum(rx_data->data, PROTOCOL_HEAD_LEN + data_len - 1);

    if (checksum != calculated_checksum) {
        // LOG(LOG_LVL_ERROR, "[%s] Checksum error, received: 0x%02X, calculated: 0x%02X, data_len: %d, data[0]: 0x%02X, data[1]: 0x%02X\r\n",
            // UART_TAG, checksum, calculated_checksum, data_len, rx_data->data[PROTOCOL_HEAD_LEN-1], rx_data->data[PROTOCOL_HEAD_LEN]);
        OS_Free(rx_data);
        return -1;
    }

    /* 填充帧结构体 */
    smartbot_frame->head[0] = rx_data->data[0];
    smartbot_frame->head[1] = rx_data->data[1];
    smartbot_frame->protocol_version = rx_data->data[2];
    smartbot_frame->cmd = rx_data->data[3];
    smartbot_frame->data_len = data_len;

    /* 复制数据 */
    if (data_len > 0) {
        memcpy(recv_buf, &rx_data->data[PROTOCOL_HEAD_LEN-1], data_len);
        smartbot_frame->data = recv_buf;
    } else {
        smartbot_frame->data = NULL;
    }

    smartbot_frame->checksum = checksum;

    ret = rx_data->len;
    OS_Free(rx_data);

    return ret;
}

/**
 * @brief 打印帧头部信息
 *
 * @param smartbot_frame 帧结构体指针
 */
void smartbot_frame_head_printf(SMARTBOT_FRAME *smartbot_frame)
{
    if (smartbot_frame == NULL) {
        LOG(LOG_LVL_ERROR, "[%s] Invalid frame pointer\r\n", UART_TAG);
        return;
    }

    LOG(LOG_LVL_INFO, "[%s] Frame Info:\r\n", UART_TAG);
    LOG(LOG_LVL_INFO, "  Header: 0x%02X 0x%02X\r\n",
        smartbot_frame->head[0], smartbot_frame->head[1]);
    LOG(LOG_LVL_INFO, "  Protocol Version: 0x%02X\r\n", smartbot_frame->protocol_version);
    LOG(LOG_LVL_INFO, "  Command: 0x%02X\r\n", smartbot_frame->cmd);
    LOG(LOG_LVL_INFO, "  Data Length: %d\r\n", smartbot_frame->data_len);
    LOG(LOG_LVL_INFO, "  Checksum: 0x%02X\r\n", smartbot_frame->checksum);
}

/**
 * @brief 打印帧数据信息
 *
 * @param data 数据指针
 * @param len  数据长度
 */
void smartbot_frame_data_printf(uint8_t *data, uint16_t len)
{
    if (data == NULL || len == 0) {
        LOG(LOG_LVL_ERROR, "[%s] Invalid data pointer or length\r\n", UART_TAG);
        return;
    }
    LOG(LOG_LVL_INFO, "[%s] Data:\r\n", UART_TAG);
    for (uint16_t i = 0; i < len; i++) {
        if (i % 16 == 0) {
            if (i > 0) {
                LOG(LOG_LVL_INFO, "\r\n");
            }
            LOG(LOG_LVL_INFO, "  %04X: ", i);
        }
        LOG(LOG_LVL_INFO, "%02X ", data[i]);
    }
    LOG(LOG_LVL_INFO, "\r\n");
}

