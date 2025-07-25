#ifndef __COAPI_PF_EXT_H__
#define __COAPI_PF_EXT_H__

/**********************************************************
 *
 * platform 头文件
 *
**********************************************************/
#include <ctype.h>     /* 字符类别操作函数 */
#include <errno.h>     /* 错误码 */
//#include <fcntl.h>     /* 文件操作通用头文件 */
#include <float.h>     /* 提供浮点型的范围和精度的宏 */
#include <stdarg.h>    /* 让函数可以接收可变参数 */
#include <stddef.h>    /* 定义了标准c的各种变量和宏 */
#include <stdint.h>    /* 整形数据和宏 */
#include <stdio.h>     /* 标准输入输出 */
#include <stdlib.h>    /* 标准c库 */
#include <string.h>    /* 字符串操作函数 */

#include <assert.h>

#include <limits.h>    /* 没有定义任何函数或者类型，仅定义了一些与整数类型有关的宏,不同平台int型长度不同 */
#include <math.h>      /* 数学函数库 */

#include "osal/osal.h"
#include "lwip/netdb.h"
#include "lwip/if_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/**********************************************************
 *
 * coapi 库版本
 *
**********************************************************/
#define LIBCOAPI_VER "uv_01.12.07_lite_202507141344_test"
/**********************************************************
 * 线程: 优先级/栈空间
 * XXX_PRIO和XXX_ID不可直接修改
**********************************************************/
/* 平台优先级小模式：数字越小、优先级越高（注释该定义则为大模式：数字越大、优先级越高） */
//#define THD_PRIO_MODE_SMALL

/* 平台任任务栈单元大小：比如1 Byte、 4Byte */
#define STACK_UNIT_BYTE (1)

#define COAPI_BASE_THD_PRIO co_get_base_task_prio()

/* soft alrm timer */
#define THD_SOFT_ALRM_PRIO (COAPI_BASE_THD_PRIO)
#define THD_SOFT_ALRM_STACK_SIZE ((1024 + 512) / STACK_UNIT_BYTE)
#define THD_SOFT_ALRM_ID 0
#define THD_SOFT_ALRM_NAME "co_sa"

/* link thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_LLT_PRIO (COAPI_BASE_THD_PRIO + 2)
#else
#define THD_LLT_PRIO (COAPI_BASE_THD_PRIO - 2)
#endif
#define THD_LLT_STACK_SIZE ((2 * 1024) / STACK_UNIT_BYTE)
#define THD_LLT_ID 1
#define THD_LLT_NAME "co_llt"

/* recv thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_RECV_PRIO (COAPI_BASE_THD_PRIO + 2)
#else
#define THD_RECV_PRIO (COAPI_BASE_THD_PRIO - 2)
#endif
#define THD_RECV_STACK_SIZE ((1024 + 256) / STACK_UNIT_BYTE)
#define THD_RECV_ID 2
#define THD_RECV_NAME "co_rec1"

/* netcore thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_NETCORE_PRIO (COAPI_BASE_THD_PRIO + 2)
#else
#define THD_NETCORE_PRIO (COAPI_BASE_THD_PRIO - 2)
#endif
#define THD_NETCORE_STACK_SIZE ((1024 + 256) / STACK_UNIT_BYTE)
#define THD_NETCORE_ID 3
#define THD_NETCORE_NAME "co_nc"

/* stm thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_STM_PRIO (COAPI_BASE_THD_PRIO + 2)
#else
#define THD_STM_PRIO (COAPI_BASE_THD_PRIO - 2)
#endif
#define THD_STM_STACK_SIZE ((2 * 1024) / STACK_UNIT_BYTE)
#define THD_STM_ID 4
#define THD_STM_NAME "co_stm"

/* img thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_IMG_PRIO (COAPI_BASE_THD_PRIO + 2)
#else
#define THD_IMG_PRIO (COAPI_BASE_THD_PRIO - 2)
#endif
#define THD_IMG_STACK_SIZE ((6 * 1024) / STACK_UNIT_BYTE)
#define THD_IMG_ID 5
#define THD_IMG_NAME "co_img"

/* audiowave thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_AW_PRIO (COAPI_BASE_THD_PRIO + 1)
#else
#define THD_AW_PRIO (COAPI_BASE_THD_PRIO - 1)
#endif
#define THD_AW_STACK_SIZE ((3 * 1024) / STACK_UNIT_BYTE)
#define THD_AW_ID 6
#define THD_AW_NAME "co_aw"

/* aysnc thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_ASYNC_PRIO (COAPI_BASE_THD_PRIO + 1)
#else
#define THD_ASYNC_PRIO (COAPI_BASE_THD_PRIO - 1)
#endif
#define THD_ASYNC_STACK_SIZE ((2 * 1024 + 256) / STACK_UNIT_BYTE)
#define THD_ASYNC_ID 7
#define THD_ASYNC_NAME "co_ac"

/* gw tcp accept thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_GW_TCP_ACCEPT_PRIO (COAPI_BASE_THD_PRIO + 3)
#else
#define THD_GW_TCP_ACCEPT_PRIO (COAPI_BASE_THD_PRIO - 3)
#endif
#define THD_GW_TCP_ACCEPT_STACK_SIZE ((3 * 1024) / STACK_UNIT_BYTE)
#define THD_GW_TCP_ACCEPT_ID 8
#define THD_GW_TCP_ACCEPT_NAME "co_gtasv"
/* gw tcp server process thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_GW_TCP_SVR_PROCESS_PRIO_BASE (COAPI_BASE_THD_PRIO + 4)
#else
#define THD_GW_TCP_SVR_PROCESS_PRIO_BASE (COAPI_BASE_THD_PRIO - 4)
#endif
#define THD_GW_TCP_SVR_PROCESS_STACK_SIZE      ((3 * 1024) / STACK_UNIT_BYTE)
#define THD_GW_TCP_SVR_PROCESS_ID 9
#define THD_GW_TCP_SVR_PROCESS_NAME "co_gtps"

/* gw tcp server clent send thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_GW_TCP_SVR_CLIENT_SEND_PRIO_BASE (COAPI_BASE_THD_PRIO + 5)
#else
#define THD_GW_TCP_SVR_CLIENT_SEND_PRIO_BASE (COAPI_BASE_THD_PRIO - 5)
#endif
#define THD_GW_TCP_SVR_CLIENT_SEND_STACK_SIZE      ((3 * 1024) / STACK_UNIT_BYTE)
#define THD_GW_TCP_SVR_CLIENT_SEND_ID 10
#define THD_GW_TCP_SVR_CLIENT_SEND_NAME "co_gtscs"

/* discover server thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_DISCOVER_PRIO (COAPI_BASE_THD_PRIO + 6)
#else
#define THD_DISCOVER_PRIO (COAPI_BASE_THD_PRIO - 6)
#endif
#define THD_DISCOVER_STACK_SIZE ((3 * 1024) / STACK_UNIT_BYTE)
#define THD_DISCOVER_ID 11
#define THD_DISCOVER_NAME "co_ds"

/* discover server process thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_DISCOVER_PROCESS_PRIO_BASE (COAPI_BASE_THD_PRIO + 7)
#else
#define THD_DISCOVER_PROCESS_PRIO_BASE (COAPI_BASE_THD_PRIO - 7)
#endif
#define THD_DISCOVER_PROCESS_STACK_SIZE      ((3 * 1024) / STACK_UNIT_BYTE)
#define THD_DISCOVER_PROCESS_ID 12
#define THD_DISCOVER_PROCESS_NAME "co_dp"

/* ota thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_OTA_PRIO (COAPI_BASE_THD_PRIO + 1)
#else
#define THD_OTA_PRIO (COAPI_BASE_THD_PRIO - 1)
#endif
#define THD_OTA_STACK_SIZE ((2 * 1024) / STACK_UNIT_BYTE)
#define THD_OTA_ID 13
#define THD_OTA_NAME "co_ota"

/* watch dog thread */
#ifdef THD_PRIO_MODE_SMALL
#define THD_SOFT_WATCH_DOG_PRIO (COAPI_BASE_THD_PRIO + 1)
#else
#define THD_SOFT_WATCH_DOG_PRIO (COAPI_BASE_THD_PRIO - 1)
#endif
#define THD_SOFT_WATCH_DOG_STACK_SIZE ((512) / STACK_UNIT_BYTE)
#define THD_SOFT_WATCH_DOG_ID 14
#define THD_SOFT_WATCH_DOG_NAME "co_swd"


/* image 队列最大深度,发送队列最大能缓存的数据个数，设定值不小于64 */
#define MAX_IMAGE_FRAME_QUEUE_LEN (256)
/* image 预分配单帧缓冲区大小 2.5K */
#define IMAGE_LINEAR_FIFO_SPACE_DATA_SIZE_LIMIT (256 * 10) /* 256*4*3 */
/* image 请求响应超时阈值，设定值不小于3000 */
#define IMAGE_RESP_TIMEOUT_LIMT_MS_LIMIT (5000)

/*************************************  预设调整接口 *****************************************/
typedef struct threads_stack_size_s {
    int prio;
    int size;
    int id;
} threads_stack_size_t;

/**
 * 设定coapi任务堆栈大小，在coapi 初始化前调用有效
 * stack_size_list: 堆栈大小列表
 * stack_size_list_len:堆栈大小列表长度
 * return: -1,失败；0,成功
 */
int co_threads_stack_size_set(threads_stack_size_t* stack_size_list,
                              unsigned char stack_size_list_len);
/*获 取coapi基础优先级 */
unsigned char co_get_base_task_prio(void);

/* 设定coapi基础优先级 */
unsigned char co_set_base_task_prio(unsigned char base_prio);
int co_thread_llt_stack_size_get(void);
int co_thread_recv_stack_size_get(void);
int co_thread_netcore_stack_size_get(void);
int co_thread_stm_stack_size_get(void);
int co_thread_img_stack_size_get(void);
int co_thread_audiowave_stack_size_get(void);
int co_thread_async_stack_size_get(void);
int co_thread_ota_stack_size_get(void);

/**
 * gethostbyname 接口类型定义
 * name:域名
 * ip：点分十进制的ip地址缓冲区
 * len：ip缓存区大小
 * 返回0，成功；返回-1，失败
 */
typedef int (*co_gethostbyname_func_t)(const char *name, char *ip, char len);

/**
 * 功能：设置域名解析执行接口
 * user_gethostbyname：用户gethostbyname接口实现,为NULL时，使用默认接口
 * 返回值：返回0，成功
 */
int co_gethostbyname_set(co_gethostbyname_func_t user_gethostbyname);

#ifdef __cplusplus
}
#endif

#endif
