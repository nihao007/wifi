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

int cos_dev_tea_bar_mode_on(void)
{
    /* to do 茶吧模式-开 */
    xdebug("tea bar mode on");
    return 0;
}

int cos_dev_tea_bar_mode_off(void)
{
    /* to do 茶吧模式-关 */
    xdebug("tea bar mode off");
    return 0;
}

int cos_dev_set_water_temperature(int temperature)
{
    /* to do 设置水温度 */
    xdebug("temperature: %d", temperature);
    return 0;
}

int cos_dev_set_cooling_water(int on_off)
{
    /* to do 设置冷却水 */
    xdebug("on_off: %d", on_off);
    return 0;
}

int cos_dev_set_boil_water(int on_off)
{
    /* to do 设置烧水 */
    xdebug("on_off: %d", on_off);
    return 0;
}

int cos_dev_set_keep_warm(int on_off)
{
    /* to do 设置保温 */
    xdebug("on_off: %d", on_off);
    return 0;
}

int cos_dev_set_add_water(int add_water_opt)
{
    /* to do 设置加水 */
    xdebug("add_water_opt: %d", add_water_opt);
    return 0;
}