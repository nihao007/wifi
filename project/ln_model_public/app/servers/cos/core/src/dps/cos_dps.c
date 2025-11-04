/**
 *  COAPI - Copyright (C) 2019 Cocheer Tech. Co., Ltd.
 *  All rights reserved
 *
 *  @file cos_dps.c
 *  @brief 设备能力/数据点应用参考
 *
 *  @author   lixiaoxiao
 *  @version  v1.0.0
 *  @date     2019.11.28
 *  @copyright  2019 <Cocheer Tech. Co., Ltd.>
 *
 * ----------------------------------------------------------------------------
 *  Remark : Description
 * ----------------------------------------------------------------------------
 *
 *  Change History :
 * | Date       | Version   | Author      | Description  |
 * | ----:      | :----:    | :---:       | :---         |
 * | 2019.11.26 | v0.4.0    | lixiaoxiao  | 初版         |
 *
 */
#include "coapi_dev_thread.h"
#include "coapi_devctrl.h"
#include "coapi_devsta.h"
#include "coapi_logger.h"
#include "coapi_ota.h"
#include "coapi_pf_ext.h"
#include "coapi_sync.h"

#include "cos_cfg_autoconfig.h"
#include "cos_dev.h"
#include "cos_dps.h"
#include "cos_player.h"

void cos_dev_volume_up_ctrl(char *appkey __attribute__((unused)),
                            char *devid __attribute__((unused)),
                            int dpid __attribute__((unused)),
                            char *data __attribute__((unused)),
                            int len __attribute__((unused)),
                            int opt __attribute__((unused)))
{
    xdebug("exec cos_dev_volume_up_ctrl");
    cos_dev_volume_up();
    return;
}

void cos_dev_volume_down_ctrl(char *appkey __attribute__((unused)),
                              char *devid __attribute__((unused)),
                              int dpid __attribute__((unused)),
                              char *data __attribute__((unused)),
                              int len __attribute__((unused)),
                              int opt __attribute__((unused)))
{
    cos_dev_volume_down();
    return;
}

static void cos_dev_volume_val_ctrl(char *appkey __attribute__((unused)),
                                    char *devid __attribute__((unused)),
                                    int dpid __attribute__((unused)),
                                    char *data __attribute__((unused)),
                                    int len __attribute__((unused)),
                                    int opt __attribute__((unused)))
{
    int volume = 0;

    volume = dp_bytes_to_int((const unsigned char *)data);
    cos_dev_set_volume(volume);
    return;
}

static void cos_dev_volume_mute_ctrl(char *appkey __attribute__((unused)),
                                     char *devid __attribute__((unused)),
                                     int dpid __attribute__((unused)),
                                     char *data __attribute__((unused)),
                                     int len __attribute__((unused)),
                                     int opt __attribute__((unused)))
{
    cos_dev_mute();
    return;
}

static void cos_dev_volume_max_ctrl(char *appkey __attribute__((unused)),
                                    char *devid __attribute__((unused)),
                                    int dpid __attribute__((unused)),
                                    char *data __attribute__((unused)),
                                    int len __attribute__((unused)),
                                    int opt __attribute__((unused)))
{
    cos_dev_set_volume(MAX_VOLUME);
    return;
}

static void cos_dev_volume_min_ctrl(char *appkey __attribute__((unused)),
                                    char *devid __attribute__((unused)),
                                    int dpid __attribute__((unused)),
                                    char *data __attribute__((unused)),
                                    int len __attribute__((unused)),
                                    int opt __attribute__((unused)))
{
    cos_dev_set_volume(MIN_VOLUME);
    return;
}

static void cos_dev_volume_unmute_ctrl(char *appkey __attribute__((unused)),
                                       char *devid __attribute__((unused)),
                                       int dpid __attribute__((unused)),
                                       char *data __attribute__((unused)),
                                       int len __attribute__((unused)),
                                       int opt __attribute__((unused)))
{
    cos_dev_unmute();
    return;
}

static void cos_dev_on_ctrl(char *appkey __attribute__((unused)),
                            char *devid __attribute__((unused)),
                            int dpid __attribute__((unused)),
                            char *data __attribute__((unused)),
                            int len __attribute__((unused)),
                            int opt __attribute__((unused)))
{
    cos_dev_power_onoff();
    return;
}

static void cos_dev_off_ctrl(char *appkey __attribute__((unused)),
                             char *devid __attribute__((unused)),
                             int dpid __attribute__((unused)),
                             char *data __attribute__((unused)),
                             int len __attribute__((unused)),
                             int opt __attribute__((unused)))
{
    cos_dev_power_onoff();
    return;
}

static void cos_dev_reboot_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    cos_dev_restart();
    return;
}

// 保温开关 控制
static void cos_dev_keep_warm_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    int on_off = dp_bytes_to_bool((const unsigned char *)data);
    cos_dev_set_keep_warm(on_off);
    return;
}

// 加水 控制
static void cos_dev_add_water_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    int add_water_opt = dp_bytes_to_enum((const unsigned char *)data);
    cos_dev_set_add_water(add_water_opt);
    return;
}

// 烧水 控制
static void cos_dev_boil_water_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    int on_off = dp_bytes_to_bool((const unsigned char *)data);
    cos_dev_set_boil_water(on_off);
    return;
}

// 制冷 控制
static void cos_dev_cooling_water_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    int on_off = dp_bytes_to_bool((const unsigned char *)data);
    cos_dev_set_cooling_water(on_off);
    return;
}

// 水温控制
static void cos_dev_water_temperature_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    int water_temperature = dp_bytes_to_int((const unsigned char *)data);
    cos_dev_set_water_temperature(water_temperature);
    return;
}

// 茶吧模式-开 控制
static void cos_dev_tea_bar_mode_on_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    cos_dev_tea_bar_mode_on();
    return;
}

// 茶吧模式-关 控制
static void cos_dev_tea_bar_mode_off_ctrl(char *appkey __attribute__((unused)),
                                char *devid __attribute__((unused)),
                                int dpid __attribute__((unused)),
                                char *data __attribute__((unused)),
                                int len __attribute__((unused)),
                                int opt __attribute__((unused)))
{
    cos_dev_tea_bar_mode_off();
    return;
}

static void cos_sub_dev_ctrl_cbk(char *appkey __attribute__((unused)),
                                 char *devid __attribute__((unused)),
                                 int dpid __attribute__((unused)),
                                 char *data __attribute__((unused)),
                                 int len __attribute__((unused)),
                                 int opt __attribute__((unused)))
{
    if(appkey) {
        xdebug("appkey:%s ", appkey);
    }
    if(devid) {
        xdebug("devid:%s ", devid);
    }
    xdebug("dpid:%s ", dpid);
    xdebug("opt:%s ", opt);
    xdebug("len:%s ", len);
    xdebug("data:%p ", data);


    return;
}

static devctrl_dps_t handles[] = {
    {DEV_VOLUME_UP, DEV_TYPE_INT, cos_dev_volume_up_ctrl, NULL, NULL},
    {DEV_VOLUME_DOWN, DEV_TYPE_INT, cos_dev_volume_down_ctrl, NULL, NULL},
    {DEV_VOLUME_VAL, DEV_TYPE_INT, cos_dev_volume_val_ctrl, NULL, NULL},
    {DEV_VOLUME_MUTE, DEV_TYPE_INT, cos_dev_volume_mute_ctrl, NULL, NULL},
    {DEV_VOLUME_MAX, DEV_TYPE_INT, cos_dev_volume_max_ctrl, NULL, NULL},
    {DEV_VOLUME_MIN, DEV_TYPE_INT, cos_dev_volume_min_ctrl, NULL, NULL},
    {DEV_VOLUME_UNMUTE, DEV_TYPE_INT, cos_dev_volume_unmute_ctrl, NULL, NULL},
    {DEV_ON, DEV_TYPE_INT, cos_dev_on_ctrl, NULL, NULL},
    {DEV_OFF, DEV_TYPE_INT, cos_dev_off_ctrl, NULL, NULL},
    {DEV_REBOOT, DEV_TYPE_INT, cos_dev_reboot_ctrl, NULL, NULL},

    {200000001, DEV_TYPE_BOOL, cos_dev_keep_warm_ctrl, NULL, NULL},          // 保温开关
    {200000002, DEV_TYPE_ENUM, cos_dev_add_water_ctrl, NULL, NULL},          // 加水
    {200000003, DEV_TYPE_BOOL, cos_dev_boil_water_ctrl, NULL, NULL},         // 烧水
    {200000004, DEV_TYPE_BOOL, cos_dev_cooling_water_ctrl, NULL, NULL},      // 制冷
    {200000005, DEV_TYPE_INT, cos_dev_water_temperature_ctrl, NULL, NULL},   // 水温控制
    {200000006, DEV_TYPE_STRING, cos_dev_tea_bar_mode_on_ctrl, NULL, NULL},  // 茶吧模式-开
    {200000007, DEV_TYPE_STRING, cos_dev_tea_bar_mode_off_ctrl, NULL, NULL}, // 茶吧模式-关
};

static co_sem_t* _update_thread_run_sem = NULL;

void cos_dev_status_could_update_can_be(void)
{
    if(NULL != _update_thread_run_sem) {
        co_sem_post(_update_thread_run_sem);
    }
    return;
}

static co_thread_t *p_dev_status_update_thread = NULL;
static void *cos_dev_status_update_thread(void *arg)
{
    (void)(arg);
    int exit = 0;
    int prev_volume = 0, curr_volume = 0;
    int prev_battery = 0, curr_battery = 0;
    int prev_charge = 0, curr_charge = 0;
    int prev_free = 0, curr_free = 0;
    int prev_childlock = 0, curr_childlock = 0;
    int prev_ota = 0, curr_ota = 0;
    int all = 0;

    // 等待通知
    co_sem_wait(_update_thread_run_sem);

    /**
     * 获取存储总容量和剩余容量
     */
    cos_dev_get_storage(&all, &curr_free);
    coapi_devsta_int(NULL, NULL, DEV_STORE_QUERY_TATOL, 0, all);            /* 向数据后台更新存储总容量 */
    coapi_devsta_int(NULL, NULL, DEV_STORE_QUERY_FREE, 0, curr_free);       /* 向数据后台更新剩余容量 */
    coapi_devsta_int(NULL, NULL, DEV_STORE_QUERY_USED, 0, all - curr_free); /* 向数据后台更新使用容量 */

    while (exit == 0) {
        xtrace("update dev sta info to cloud");
        /**
         * 获取当前音量值,判断是否变化
         * 如果变化，更新至数据后台
         */
        curr_volume = cos_dev_get_volume();
        if (prev_volume != curr_volume) {
            coapi_devsta_int(NULL, NULL, DEV_VOLUME_VAL, 0, curr_volume);       /* 向数据后台更新音量 */
            if (curr_volume == MAX_VOLUME) {
                coapi_devsta_int(NULL, NULL, DEV_VOLUME_MAX, 0, curr_volume);   /* 向数据后台更新最大音量 */
            } else if (curr_volume == MIN_VOLUME) {
                coapi_devsta_int(NULL, NULL, DEV_VOLUME_MIN, 0, curr_volume);   /* 向数据后台更新最小音量 */
            }
        }
        prev_volume = curr_volume;

        /**
         * 获取当前电量值,判断是否变化
         * 如果变化，更新至数据后台
         */
        curr_battery = cos_dev_get_battery();
        if (prev_battery != curr_battery) {
            coapi_devsta_int(NULL, NULL, DEV_BATTERY_CHECK, 0, curr_battery); /* 向数据后台更新电量值 */
        }
        prev_battery = curr_battery;

        /**
         * 获取充电状态,判断是否变化
         * 如果变化，更新至数据后台
         */
        curr_charge = cos_dev_get_charge();
        if (prev_charge != curr_charge) {
            coapi_devsta_int(NULL, NULL, DEV_CHARGE_CHECK, 0, curr_charge); /* 向数据后台更新充电状态 */
        }
        prev_charge = curr_charge;

        /**
         * 获取当前剩余容量,判断是否变化
         * 如果变化，更新至数据后台
         */
        cos_dev_get_storage(&all, &curr_free);
        if (prev_free != curr_free) {
            coapi_devsta_int(NULL, NULL, DEV_STORE_QUERY_FREE, 0, curr_free);       /* 向数据后台更新剩余容量 */
            coapi_devsta_int(NULL, NULL, DEV_STORE_QUERY_USED, 0, all - curr_free); /* 向数据后台更新使用容量 */
        }
        prev_free = curr_free;

        /**
         * 获取当前童锁状态,判断是否变化
         * 如果变化，更新至数据后台
         */
        curr_childlock = cos_dev_childlock_status();
        if (prev_childlock != curr_childlock) {
            coapi_devsta_int(NULL, NULL, DEV_CHILDLOCK, 0, curr_childlock); /* 向数据后台更新童锁状态 */
        }
        prev_childlock = curr_childlock;

        /**
         * 获取ota状态,判断是否变化
         * 如果变化，更新至数据后台
         */
        curr_ota = cos_dev_ota_status();
        if (prev_ota != curr_ota) {
            switch (curr_ota) {
            case OTA_SUCCESS:
                coapi_devsta_int(NULL, NULL, DEV_OTA_SUCCESS, 0, curr_ota); /* 向数据后台更新ota成功 */
                break;
            case OTA_FAIL:
                coapi_devsta_int(NULL, NULL, DEV_OTA_FAIL, 0, curr_ota); /* 向数据后台更新ota失败 */
                break;
            case OTA_NONE:
                break;
            default:
                if (curr_ota > 0 && curr_ota <= 100)
                    coapi_devsta_int(NULL, NULL, DEV_OTA_PROGRESS, 0, curr_ota); /* 向数据后台更新ota进度 */
                break;
            }
        }
        prev_ota = curr_ota;

        co_sleep(8); /*轮询时间可以适当调整,默认10s查询一次*/
    }

    co_thread_destroy(&p_dev_status_update_thread);

    return NULL;
}

/**
 * @brief 数据点上报结果回调接口
 * @param dpid
 *        - success 对应的数据点ID
 *        - fail 错误码
   @param data reserve
 * @return void
 *
 */
void cos_devsta_resp(int dpid __attribute__((unused)), char *data __attribute__((unused)), int seq __attribute__((unused)))
{
    return;
}


int cos_dev_ctrl_init(void)
{
    /**
	 * 设备控制数据点下发初始化
	 */
    coapi_devctrl_init(handles, sizeof(handles) / sizeof(handles[0]));

    /**
	 * 子设备控制数据点回调初始化
	 */
    coapi_sub_devctrl_init(cos_sub_dev_ctrl_cbk);

    /**
	 * 设备数据点上报初始化接口
	 */
    coapi_devsta_init(cos_devsta_resp);

    _update_thread_run_sem = co_sem_create(0, 0);
    if(NULL == _update_thread_run_sem) {
        xerror("sem create err");
    }

    /**
	 * 创建数据点上报线程
	 */
    p_dev_status_update_thread = co_thread_create(THREAD_DEV_STA_UPDATE_STACK_PRIO,
                                                  THREAD_DEV_STA_UPDATE_STACK_SIZE,
                                                  (co_thread_fn)cos_dev_status_update_thread,
                                                  NULL,
                                                  THREAD_DEV_STA_UPDATE_STACK_NAME);
    if (p_dev_status_update_thread == NULL) {
        xerror("create dev status update thread failed");
        return -1;
    }

    return 0;
}

int cos_dev_ctrl_deinit(void)
{
    coapi_devsta_deinit();
    coapi_devctrl_deinit();

    if(NULL != _update_thread_run_sem) {
        co_sem_destroy(&_update_thread_run_sem);
    }

    return 0;
}
