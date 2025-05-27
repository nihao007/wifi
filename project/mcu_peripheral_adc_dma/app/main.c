/**
 * @file     main.c
 * @author   BSP Team 
 * @brief    
 * @version  0.0.0.1
 * @date     2021-08-05
 * 
 * @copyright Copyright (c) 2021 Shanghai Lightning Semiconductor Technology Co. Ltd
 * 
 */

#include "hal/hal_common.h"
#include "utils/debug/log.h"
#include "hal_adc.h"
#include "ln_drv_adc_dma.h"

uint16_t adc_data[100];
volatile int adc_complete;
void adc_dma_tran_complete(void);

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

int adc_filter(const uint16_t *data, int len)
{
    uint16_t min = data[0];
    uint16_t max = data[0];
    uint32_t sum = data[0];

    for (int i = 1; i < len; ++i)
    {
        if (data[i] < min) min = data[i];
        if (data[i] > max) max = data[i];
        sum += data[i];
    }

    sum -= min;
    sum -= max;

    return (sum / (len - 2));
}

int vbat_check(int dig)
{
    #define R_U 10
    #define R_D 24
    #define REF_ADC 3.3

    float vbat_lut[] =
    {
        0,
        3.74,
        3.82,
        3.92,
        4.20,
    };

    float Vadc = (dig * REF_ADC) / 3669;
    float Vbat = (Vadc * (R_U + R_D)) / R_D;

    for (int i = (sizeof(vbat_lut) / sizeof(vbat_lut[0])) - 1; i >= 0; --i)
    {
        if (Vbat >= vbat_lut[i])
        {
            LOG(LOG_LVL_INFO,"Vadc: %d mV, Vbat: %d mV, idx: %d\r\n", (int)(Vadc * 1000), (int)(Vbat * 1000), i);
            return i;
        }
    }

    return -1;
}

int main (int argc, char* argv[])
{
    int adc_avg;

    SetSysClock();
    log_init();

    LOG(LOG_LVL_INFO,"ln882H init! \n");

    /****************** 2. 外设配置 ***********************/
    /**
        GPIOA0  ->  ADC2
        GPIOA1  ->  ADC3
        GPIOA4  ->  ADC4
        GPIOB3  ->  ADC5
        GPIOB4  ->  ADC6
        GPIOB5  ->  ADC7
     */
    adc_dma_init(ADC_CH5, adc_dma_tran_complete);
    adc_dma_start((uint32_t *)adc_data, sizeof(adc_data) / sizeof(adc_data[0]));

    while(1)
    {
        LOG(LOG_LVL_INFO,"ln882H running!\r\n");

        ln_delay_ms(500);

        if (adc_complete)
        {
            adc_complete = 0;
            adc_avg = adc_filter(adc_data, sizeof(adc_data) / sizeof(adc_data[0]));
            LOG(LOG_LVL_INFO, "ADC average: %d\r\n", adc_avg);
            vbat_check(adc_avg);
            adc_dma_start((uint32_t *)adc_data, sizeof(adc_data) / sizeof(adc_data[0]));
        }
    }
}

void adc_dma_tran_complete()
{
    LOG(LOG_LVL_INFO,"adc acquisition complete! \n");
    adc_complete = 1;
}
