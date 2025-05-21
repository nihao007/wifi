#include "hal/hal_common.h"
#include "hal_dma.h"
#include "reg_ln_uart.h"
#include "utils/debug/log.h"
#include "serial_async.h"

static volatile int rx_indi;
static uint8_t rx_buffer[256];
static uint16_t rx_size;

void ln_delay_ms(unsigned int time)
{
    //Only supports 40M and 160M
    unsigned int timetout = 0;
    unsigned int time_1ms = 0;
    //40M
    if(hal_clock_get_core_clk() == 40000000)
    {
        time_1ms = 490;
    }
    else
    //160M
    {
        time_1ms = 19995*2;
    }
    while(time--)
    {
        timetout = time_1ms;
        while(timetout--);
    }
}

void serial_async_recv(uint8_t *data, uint16_t size)
{
    memcpy(&rx_buffer[rx_size], data, size);
    rx_size += size;
    rx_indi = 1;
}

int main(int argc, char* argv[])
{
    (void)(argc);
    (void)(argv);

    SetSysClock();

    log_init();
    LOG(LOG_LVL_INFO,"ln882H init!\r\n");

    uart_aysnc_init(serial_async_recv);

    while(1)
    {
        ln_delay_ms(1000);
        if (rx_indi)
        {
            uint16_t sum = 0;
            ln_delay_ms(1000);
            for (int i = 0; i < rx_size; ++i)
            {
                sum += rx_buffer[i];
            }
            LOG(LOG_LVL_INFO, "rx data %d sum: %04X\r\n", rx_size, sum);
            rx_size = 0;
            rx_indi = 0;
        }
    }
}
