#include "ln_utils.h"
#include "utils/debug/log.h"

// TODO 还未实现具体功能
int uart_init(void)
{
    // 这里应该调用实际的串口初始化函数
    LOG(LOG_LVL_INFO, "uart init\r\n");

    return 0;
}

int send_uart_data(const unsigned char *data, int data_size)
{
    LN_UNUSED(data);
    // 这里应该调用实际的串口发送函数
    LOG(LOG_LVL_INFO, "Sending uart command size: %d\r\n", data_size);

    return 0;
}
