#include "coapi_pf_ext.h"
#include "coapi_dev_thread.h"

#include "coapi_common.h"
#include "coapi_devsta.h"
#include "coapi_funchub.h"
#include "coapi_register.h"
#include "coapi_devbind.h"
#include "coapi_tts.h"
#include "coapi_logger.h"

#include "cos_app.h"
#include "cos_network_cfg.h"
#include "cos_player.h"
#include "cos_record.h"
#include "cos_dps.h"

#include "cos_cfg_autoconfig.h"
#include "cos_skills_manager.h"
#include "cos_speech.h"

#include "cos_plush_toy_app.h"
#include "cos_speech_plus.h"
#include "wifi.h"

typedef struct cos_plush_toy_app_arg_s {
    unsigned int   stat_coapi;
    co_mutex_t*    ai_speech_lock;
    ai_res_txt_update_t res_txt_update;
} cos_plush_toy_app_arg_t;

static cos_plush_toy_app_arg_t cos_plush_toy_app_arg_handler = {0};
#define __this  (&cos_plush_toy_app_arg_handler)

extern void cos_dev_bind_cb(int result, char *str, int seq);
static co_thread_t * cos_reg_thd = NULL;

static void (*_on_connected)(bool connected) = NULL;

// 返回0，未就绪；返回1，已就绪
int sys_network_is_ok(void)
{
    if(WIFI_MODE_STATION == wifi_current_mode_get()) {
        wifi_sta_status_t sta_status = WIFI_STA_STATUS_STARTUP;

        wifi_get_sta_status(&sta_status);
        if(sta_status == WIFI_STA_STATUS_CONNECTED) {
            return 1;
        }
    }

    return 0;
}

#ifdef SIMULATE_TRIGGER
#include "osal/osal.h"
#include "utils/debug/log.h"

// 用于模拟触发 AI 对话
static OS_Timer_t g_simulate_trigger_timer;
static void simulate_trigger_do(void *parameter)
{
    (void)(parameter);

	if(sys_network_is_ok() != 1) {
		xdebug("net not ready!");
	}
    cos_plush_toy_app_ai_speech_start(NULL);

    return;
}
#endif

static void* _cos_reg_entry_(void *param)
{
    (void)(param);
    LOG(LOG_LVL_INFO, "_cos_reg_entry_() in\r\n");
    
    // 等待网络连接成功
    while (0 == sys_network_is_ok()) {
        xdebug("Waiting for network connection...");
        co_sleep(1);
    }

    cos_init(NULL, NULL, 0);
    xdebug("cos init ok");

    while (cos_register_status() != AUTH_STATE_AUTH_OK
            && cos_register_status() != AUTH_STATE_HAS_AUTH) {
        xdebug("waite cos regist ok");
        co_sleep(1);
    }
    xdebug("cos regist ok");

    __this->stat_coapi = cos_register_status();

    coapi_devbind_start(cos_dev_bind_cb, 0);;

    /**
     * 技能云端状态重置
     */
    cos_skill_cloud_status_init();
    xdebug("cos cloud status init ok");

    /**
     * 通知上报设备状态
     */
    cos_dev_status_could_update_can_be();
    xdebug("cos start update status to cloud");

    if (_on_connected) _on_connected(true);

#ifdef SIMULATE_TRIGGER
    if(OS_OK != OS_TimerCreate(&g_simulate_trigger_timer, OS_TIMER_PERIODIC, (OS_TimerCallback_t)simulate_trigger_do, NULL, 18000)) {
        LOG(LOG_LVL_INFO, "simulate_trigger_do set err\r\n");
        goto _exit;
    }
    OS_TimerStart(&g_simulate_trigger_timer);
#endif

    co_thread_destroy(&cos_reg_thd);

    LOG(LOG_LVL_INFO, "_cos_reg_entry_() exit\r\n");

    return 0;
}

static void default_ai_res_txt_update(char* txt_str)
{
    if(NULL != txt_str) {
        xdebug("%s", txt_str);
    }

    return;
}

void cos_plush_toy_app_init(void)
{
    LOG(LOG_LVL_INFO, "cos_plush_toy_app_init() in\r\n");

    // 预设 20KB 内存，已在pre-init中初始化
    // co_mem_sandbox_init(20 * 1024);

    //初始化 对话 启动锁
    __this->ai_speech_lock = co_mutex_create();
    if(NULL == __this->ai_speech_lock) {
        xerror("create lock failed");
    }

    cos_reg_thd = co_thread_create(3, 2048, (co_thread_fn)_cos_reg_entry_, NULL, "cos_reg");
    /* 注册cos */
    if (NULL == cos_reg_thd) {
        xerror("thread cos_reg_test create failed");
        return;
    }

    LOG(LOG_LVL_INFO, "cos_plush_toy_app_init() exit\r\n");
    return;
}

int cos_plush_toy_app_ai_speech_start(ai_res_txt_update_t res_txt_update)
{
    xtrace("cos_plush_toy_app_ai_speech_start() in");
    if(sys_network_is_ok() != 1) {
		xdebug("net not ready!");
        goto _out;
	}
    // 上锁
    co_mutex_lock(__this->ai_speech_lock);

    cos_speech_plus_cancel();
    if(NULL != res_txt_update) {
        __this->res_txt_update = res_txt_update;
    } else {
        __this->res_txt_update = default_ai_res_txt_update;
    }

    cos_speech_plus_init(0);
	cos_speech_plus_start();

    // 解锁
    co_mutex_unlock(__this->ai_speech_lock);

_out:
    xtrace("cos_plush_toy_app_ai_speech_start() out");
    return 0;
}

void cos_plush_toy_app_ai_speech_start_res_txt_update(char* str)
{
    if(NULL != __this->res_txt_update && NULL != str) {
        __this->res_txt_update(str);
    }

    return;
}

void cos_plush_toy_app_on_connected(void (*cb)(bool connected)) { _on_connected = cb; }
