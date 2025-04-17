#ifndef __UART_H__
#define __UART_H__

#include <stdint.h>

// 定义收发缓存
#define UART_RX_PROCESS_BUF_SIZE    (128)  // 串口数据接收处理缓存长度
#define UART_RX_QUEUE_NUM           64     // 串口数据接收队列可存储个数

// 定义常量
#define FRAME_FIRST                 0x55  // 帧头第一字节
#define FRAME_SECOND                0xaa  // 帧头第二字节
#define MCU_TX_VER                  0x03  // MCU->模组
#define MCU_RX_VER                  0x00  // 模组->MCU
#define CMD_WORD                    0x92  // 命令字
#define PROTOCOL_HEAD_LEN           0x07  // 协议头长度[固定]

// 帧结构定义
typedef struct {
    uint8_t  head[2];           // 帧头     2Byte, 固定 0x55aa
    uint8_t  protocol_version;  // 版本     1Byte MCU->模组:0x03 模组->MCU:0x00
    uint8_t  cmd;               // 命令字    1Byte
    uint16_t data_len;          // 数据长度(包含子命令)  2Byte
    uint8_t  checksum;          // 校验和   1Byte
    uint8_t *data;              // 数据    (data_len)Byte
} SMARTBOT_FRAME;

/* 核心协议接口 */
int32_t smartbot_uart_init(uint8_t port, uint32_t baudrate);
int32_t smartbot_uart_send(uint8_t cmd, uint16_t data_len, uint8_t* data);
int32_t smartbot_uart_recv(SMARTBOT_FRAME *smartbot_frame, uint32_t timeout_ms, uint8_t *recv_buf);

/* 调试辅助接口 */
void smartbot_frame_head_printf(SMARTBOT_FRAME *smartbot_frame);
void smartbot_frame_data_printf(uint8_t *data, uint16_t len);

#endif // __UART_H__
