#include "cos_dev.h"
#include "coapi_logger.h"
#include "coapi_media.h"
#include "coapi_pf_ext.h"
#include "coapi_sync.h"

int cos_dev_get_battery(void)
{
    int bat = 0;

    bat = 50;

    /* to do 获取电量 */

    return bat;
}

int cos_dev_get_storage(int *all, int *free)
{
    *all = 4096;
    *free = 512;

    /* to do 获取存储容量 */

    return 0;
}

int cos_dev_get_charge(void)
{
    int cha = 0;

    cha = CHARGE_ING;

    /* to do 获取充电状态 */

    return cha;
}

int cos_dev_ota_status(void)
{
    int status = 0;

    status = 70;
    /* to do ota 获取升级状态 */

    return status;
}

int cos_dev_power_onoff(void)
{
    /* to do 关机/开机 */

    return 0;
}

int cos_dev_factory(void)
{
    /* to do 恢复出厂设置 */

    return 0;
}

int cos_dev_childlock_open(void)
{
    /* to do 童锁开启 */

    return 0;
}

int cos_dev_childlock_close(void)
{
    /* to do 童锁关闭 */

    return 0;
}

int cos_dev_childlock_status(void)
{
    /* to do 获取童锁状态 */

    return 2;
}

int cos_dev_mute(void)
{
    return 0;
}

int cos_dev_unmute(void)
{
    return 0;
}

int cos_dev_ota_start(void)
{
    return 0;
}

int cos_dev_ota_cancle(void)
{
    return 0;
}

int cos_dev_restart(void)
{
    /* to do 重启 */
    return 0;
}