#include <utils/debug/log.h>
#include "coapi_audio.h"
#include "coapi_cmd.h"
#include "coapi_common.h"
#include "coapi_logger.h"
#include "coapi_pf_ext.h"

#include "coapi_bindcode.h"
#include "coapi_devbind.h"
#include "coapi_devbind_wxid.h"
#include "coapi_logic.h"
#include "coapi_register.h"
#include "coapi_timer.h"

#include "cos_cfg_autoconfig.h"
#include "cos_comm.h"
#include "cos_dev.h"
#include "cos_player.h"
#include "cos_network_cfg.h"

/* key组 */
#define APP_KEY    "01746695557680"
#define SECRET_KEY "8771cc9921440b3c8f8887d03969dca4"

/* 默认是COAPI_SERVER_GRAY即灰度服务器, 切记生产时切换到生产服务器,COAPI_SERVER_SVR */
//#define COAPI_SERVER_USE COAPI_SERVER_DEV
#define COAPI_SERVER_USE COAPI_SERVER_GRAY
//#define COAPI_SERVER_USE COAPI_SERVER_SVR

static int reg = -1;
static int coapi_link_status = -1;
static unsigned char boot_completed = 0;

/**
 * @breif 与云端的连接回调
 * 连接上云端后所有coapi的功能才能使用
 * 如需判断是否已经连接上云端使用coapi_logic.h的coapi_connect_status()
 * 函数主动查询,比回调实时性更好
 */
void cos_connect_cb(unsigned char status)
{
    int last_status;
    last_status = coapi_link_status;
    coapi_link_status = status;
    switch (status) {
    case 0:
        //xdebug("未连接 ");
				xdebug("not connected");
        break;
    case 1:
        //xdebug("连接中 ");
				xdebug("connecting");
        break;
    case 2:
        //xdebug("已连接 ");
				xdebug("connected");
        break;
    case 3:
        //xdebug("链接关闭 ");
				xdebug("link close");
        break;
    case 4:
        //xdebug("网络差,信号弱 ");
				xdebug("poor network, weak signal");
        break;
    case 5:
        //xdebug("重新连接 ");
				xdebug("reconnect");
        break;
    case 6:
        //xdebug("网络不好,重发数据 ");
				xdebug("network not good, resend data");
        /* do some notices */
        coapi_link_status = last_status; /* 恢复到上一次的状态 */
        break;
    case 7:
    default:
        //xdebug("未知状态 ");
				xdebug("unknown status");
        break;
    }
}

/*
 * @brief 获取网络状态，由开发者实现函数体逻辑
 * @return 0: 网络断开
 *     1: 网络连接
 * 注意事项: 函数体的运行逻辑尽量简单，不能有耗时的操作，运行耗时控制<10毫秒
 */
int cos_wifi_cb(void)
{
    /* 以下为示例代码，用户需要按要求实现 */
    //int wifi_status = 1;
    //return wifi_status;

    extern int sys_network_is_ok(void);
    return sys_network_is_ok();
}

int cos_link_status(void)
{
    return coapi_link_status;
}

void cos_dev_bindcode_cb(int status, char *url, char *code, int seq)
{
    (void)(status);
    (void)(seq);
    xdebug("bindcode: %s", code);
    cos_dev_player_start(url, NULL, PLAY_TYPE_NET);
}

void cos_dev_wxbind_cb(int result, int seq)
{
    (void)(seq);
    xdebug("wxbind result: %d", result);
}

void dev_wxbind_test(void)
{
    coapi_wxid_devbind_start(cos_dev_wxbind_cb, "your prj appkey", "WX ID");
}

void cos_dev_bind_cb(int result, char *str, int seq)
{
    (void)(seq);
    xinfo("bind result: %d", result);
    switch (result) {
    case DEVBIND_STATE_BIND_OK:
        //xinfo("bind_ok  绑定成功/有用户绑定此设备");
				xinfo("bind_ok");
        break;
    case DEVBIND_STATE_HAS_BIND:
        //xinfo("has_bind 已经绑定过了/有用户绑定此设备");
				xinfo("has_bind");
        break;
    case DEVBIND_STATE_REG_FAIL:
        //xinfo("reg_fail 注册失败了无法绑定/未有用户绑定");
				xinfo("reg_fail");
        break;
    case DEVBIND_STATE_OTHER_FAIL:
        //xinfo("other_fail 其他原因无法绑定");
				xinfo("other_fail");
        break;
    case DEVBIND_STATE_USERINFO:
        //xinfo("userinfo 返回用户信息");
				xinfo("userinfo");
        break;
    case DEVBIND_STATE_DEV_QRCODE:
        //xinfo("dev_qrcode 获取设备绑定二维码");
				xinfo("dev_qrcode");
        break;
    case DEVBIND_STATE_FB_QRCODE:
        //xinfo("fb_qrcode (focus & bind) 获取关注公众号＆设备绑定二维码");
				xinfo("fb_qrcode (focus & bind)");
        break;
    default:
        //xinfo("未定义");
				xinfo("undefined");
        break;
    }
    if (NULL != str) {
        xinfo("%s", str);
    }
}

void cos_dev_register_cb(unsigned char result, char *devid, char *uuid, char *wxid, int seqid)
{
    (void)(seqid);

    network_mode_e cfg_net_mode = COAPI_AUDIOWAVE;

    reg = result;
    if (result != AUTH_STATE_AUTH_OK && result != AUTH_STATE_HAS_AUTH) {
        xerror("coapi register fail !");
        return;
    }
    if (devid != NULL) {
        xdebug("devid: %s", devid);
    }
    if (uuid != NULL) {
        xdebug("uuid: %s", uuid);
    }
    if (wxid != NULL) {
        xdebug("wxid: %s", wxid);
    }

    cfg_net_mode = cos_network_config_mode_get();
    switch (cfg_net_mode) {
    case COAPI_AIRKISS:
        // 针对airkiss配网，通过设备端播放绑定码绑定
        coapi_bindcode_start(cos_dev_bindcode_cb);
        break;
    case COAPI_AUDIOWAVE:
    case COAPI_BLUECONFIG:
        /*
        * 声波配网模式、蓝牙配网模式
        * 设备绑定公众号(客户端发送信息给设备,由设备发起绑定),coapi 内部会自动处理id 参数
        */
        coapi_devbind_start(cos_dev_bind_cb, 0);
        break;
    case COAPI_AP:
    case COAPI_SMARTCONFIG:
        /*
        * AP配网模式、smartconfig 等其他配网模式
        * 设备绑定公众号(客户端发送信息给设备,由设备发起绑定)，其他联网需主动传入id参数
        */
         //coapi_devbind_start(cos_dev_bind_cb, id);

        break;
    default:
        break;
    }

    /* 检查是否有OTA升级 */
    // coapi_ota_check();

    /* 从云端更新最近的TIMER_LOCAL_CNT个闹钟到本地 */
    coapi_timer_req(TIMER_LOCAL_CNT);

    /* 每日推荐开机播放, 根据产品实际需要选择或者删除 */
    /*
    if(boot_completed == 0) {
        coapi_daily_play();
    }
    */
}

void cos_register_status_reset(void)
{
    reg = -1;
}

int cos_register_status(void)
{
    return reg;
}

/*
 * @brief 用于判断机器是否开机完成，用于启动流程初始化的接口调用判断选择
 * @return 0: 未启动完成
 *     1: 启动完成
 */
int cos_boot_completed(void)
{
    boot_completed = 1;
    return boot_completed;
}

#ifdef COAPI_LOG_REDIRECT_OPEN
#include "utils/debug/log.h"

/*
 * 通过定义用户printf可以在需要的时候方便用户将log输出进行重定向
 */
static int my_printf_complete(const char *fmt,
                              const char *time,
                              const char *file,
                              const char *func,
                              unsigned long line,
                              const char *log)
{
    /* 注意此处不能使用coapi logger ,防止死递 */
    log_printf(fmt, time, file, func, line, log);
    return 0;
}

static int my_printf_brief(const char *fmt, const char *log)
{
    /* 注意此处不能使用coapi logger ,防止死递 */
    log_printf(fmt, log);
    return 0;
}
#endif

threads_stack_size_t thd_stack_set[8];
/**
 * 传入设备唯一id,如: MAC/SN/IMEI/..., 可选择云端分配的方式传入NULL, 参考coapi_register.h
 * ssid: wifi名称用于公众号显示
 * nodevid 必须，0： 设备端注册时有devid，无需云端分配id; 1: 设备端没有唯一ID,云端分配ID
 */
void cos_init(char *device_id, char *ssid, int nodevid)
{
    int ret = 0;
    /* 根据产品实际情况修改 */
    dev_comm dev = {
        .devtype = "毛绒玩具",
        .ver = "00.01", /* 需要ota时需配置此版本 */
        .cpu = "nationalchip_ln",
        .ops = "RTOS",
        .name = "小美",
        .vendor = "XVendor",
        .devid = "000",
    };
    co_set_base_task_prio(4);
    /* 导入线程优先级和栈大小 */
    {
    thd_stack_set[0].prio = THD_LLT_PRIO;
    thd_stack_set[0].size = THD_LLT_STACK_SIZE;
    thd_stack_set[0].id = THD_LLT_ID;
    thd_stack_set[1].prio = THD_RECV_PRIO;
    thd_stack_set[1].size = THD_RECV_STACK_SIZE;
    thd_stack_set[1].id = THD_RECV_ID;
    thd_stack_set[2].prio = THD_NETCORE_PRIO;
    thd_stack_set[2].size = THD_NETCORE_STACK_SIZE;
    thd_stack_set[2].id = THD_NETCORE_ID;
    thd_stack_set[3].prio = THD_STM_PRIO;
    thd_stack_set[3].size = THD_STM_STACK_SIZE;
    thd_stack_set[3].id = THD_STM_ID;
    thd_stack_set[4].prio = THD_IMG_PRIO;
    thd_stack_set[4].size = THD_IMG_STACK_SIZE;
    thd_stack_set[4].id = THD_IMG_ID;
    thd_stack_set[5].prio = THD_AW_PRIO;
    thd_stack_set[5].size = THD_AW_STACK_SIZE;
    thd_stack_set[5].id = THD_AW_ID;
    thd_stack_set[6].prio = THD_ASYNC_PRIO;
    thd_stack_set[6].size = THD_ASYNC_STACK_SIZE;
    thd_stack_set[6].id = THD_ASYNC_ID;
    thd_stack_set[7].prio = THD_OTA_PRIO;
    thd_stack_set[7].size = THD_OTA_STACK_SIZE;
    thd_stack_set[7].id = THD_OTA_ID;
    }
    co_threads_stack_size_set(thd_stack_set, (unsigned char)8);
    
    if(device_id != NULL) {
        co_strcpy((char *)dev.devid, (const char *)device_id);
    } else {
#if 0
        extern uint8_t *get_mac_addr(void);
        uint8_t * uuid = get_mac_addr();
#else
        uint8_t uuid[16] = {0};
        extern void hal_flash_read_unique_id(uint8_t *unique_id);
        hal_flash_read_unique_id(uuid);
#endif
        //x_hex_arr(uuid, 6);
        co_sprintf(dev.devid, "%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x", uuid[0], uuid[1], uuid[2], uuid[3],
                                                                                                  uuid[4], uuid[5], uuid[6], uuid[7],
                                                                                                  uuid[8], uuid[9], uuid[10], uuid[11],
                                                                                                  uuid[12], uuid[13], uuid[14], uuid[15]);
        LOG(LOG_LVL_ERROR,"\r\n-----------uuid----devid:%s-----------\r\n", dev.devid);
    }
    /*
     * coapi_dev_init()接口可以在任何地方调用，
     * 但必须在coapi_register_start被调用之前被调用
     */
    coapi_dev_init(&dev);
    /*
     *  coapi_logic_init(void)接口建议在设备主程序初
     *  始化时调用(注意：必须确保在进行声波配网之前调用).
     *  默认是COAPI_SERVER_GRAY即灰度服务器, 切记生产时切换到生产服务器,COAPI_SERVER_SVR
     */
    coapi_logic_init(cos_connect_cb, cos_wifi_cb, COAPI_SERVER_USE);

#if defined(COAPI_MORE_LOG_OPEN) && (COAPI_MORE_LOG_OPEN == 1)
    /* 打开coapi打印并且设置打印缓存为1024*8Bytes，default 128Bytes,量产版本建议关闭 */
    coapi_logger_debug(1024 - 256);
#endif

#ifdef COAPI_LOG_REDIRECT_OPEN
    printf_itf_t my_printf_itf = {
        .printf_complete = my_printf_complete,
        .printf_brief = my_printf_brief
    };
    /* 设置用户自己的log输出函数，可以在相关接口实现中重定向log,不设定的情况下会使用默认的log输出 */
    coapi_logger_printf_set(&my_printf_itf);
#endif

    /*
     *  cos_comm_init(void)接口建议在设备主程序初
     *  始化时调用(注意：尽可能在进行声波配网之前调用)
     */
    cos_comm_init();
    /*
     * coapi_register_start()接口可以在任何地方调用，但是在调用之前必须确保
     * coapi_logic_init(void)、cos_comm_init(void)、coapi_dev_init(dev_comm *dev)已经初始化完毕
     */
    ret = coapi_register_start(cos_dev_register_cb, APP_KEY, SECRET_KEY, ssid, NULL, nodevid);
    xdebug("coapi_register_start()-> %d ", ret);

    return;
}


int cos_deinit(void)
{
    cos_comm_deinit();
    coapi_logic_deinit();
    coapi_dev_deinit();

    return 0;
}


