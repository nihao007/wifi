#include <osal/osal.h>

/*
 * nc_msleep : 睡眠
 */
void nc_msleep(int ms)
{
    OS_MsDelay(ms);
    return ;
}
