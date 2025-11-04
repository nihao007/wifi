#ifndef __COS_DEV_H_
#define __COS_DEV_H_

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#define MAX_VOLUME (100)
#define MIN_VOLUME (5)


/******************************************************************/
/********************** USED BY COAPI *****************************/
/****************** need to be compeleted *************************/

/**
 * @brief 获取电量
 * @return
 *      success: 电量值0——100
 *      fail: -1;
 */
int cos_dev_get_battery(void);

/**
 * @brief 获取存储容量
 * @all  存储总容量
 * @free  剩余容量
 * @return
 *      success: 0
 *      fail: -1;
 */
int cos_dev_get_storage(int *all, int *free);

/**
 * @brief 获取充电状态
 * @return 返回值
 *      1: 没有充电
 *      2: 充电中
 *      3: 充满了
 */
int cos_dev_get_charge(void);

/**
 * @brief 获取ota的状态
 * @return 返回值
 *      0——100: 升级进度百分比
 *      1001: 升级成功
 *      1002: 升级失败
 *      1003: 没有升级
 */
int cos_dev_ota_status(void);

/**
 * @brief 控制开关机（休眠/唤醒）
 * @return
 *      success: 0
 *      fail: -1;
 */
int cos_dev_power_onoff(void);

/**
 * @brief 控制恢复出厂设置
 * @return
 *      success: 0
 *      fail: -1;
 */
int cos_dev_factory(void);

/**
 * @brief 获取童锁状态
 * @return
 *      0: 无此功能
 *      1: 童锁开启
 *      2: 童锁关闭
 */
int cos_dev_childlock_status(void);

/**
 * @brief 控制童锁打开
 * @return
 *      success: 0
 *      fail: -1;
 */
int cos_dev_childlock_open(void);

/**
 * @brief 控制童锁关闭
 * @return
 *      success: 0
 *      fail: -1;
 */
int cos_dev_childlock_close(void);

int cos_dev_mute(void);

int cos_dev_unmute(void);

int cos_dev_ota_start(void);

int cos_dev_ota_cancle(void);

int cos_dev_restart(void);

int cos_dev_tea_bar_mode_on(void);

int cos_dev_tea_bar_mode_off(void);

int cos_dev_set_water_temperature(int temperature);

int cos_dev_set_cooling_water(int on_off);

int cos_dev_set_boil_water(int on_off);

int cos_dev_set_keep_warm(int on_off);

int cos_dev_set_add_water(int add_water_opt);


/******************************************************************/
/*************************** END **********************************/
/******************************************************************/

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* __COS_DEV_H_ */
