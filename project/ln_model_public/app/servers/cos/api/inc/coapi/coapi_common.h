#ifndef __COAPI_COMMON_H_
#define __COAPI_COMMON_H_

#ifdef __cplusplus
extern "C" {
#endif

enum qos_type {
    QOS_ZERO = 0, /* 只发送一次，不保证100%达到率, 适用于不那么重要的数据,尤其连续高频的上报数据 */
    QOS_ONE, /* 每一个发送都会有云端反馈，没有反馈会接着发,适用于重要不能丢失的数据 */
};

enum dp_type {
   DP_TYPE_INT = 1, /* 整形 */
   DP_TYPE_BOOL,    /* 布尔 */
   DP_TYPE_ENUM,    /* 枚举 */
   DP_TYPE_STRING,  /* 字符 */
   DP_TYPE_FLOAT,   /* 浮点 */
   DP_TYPE_FAULT,   /* 错误 */
   DP_TYPE_BIN,     /* 二进制 */
};

/**
 * @brief 设备基础信息
 * @devid: 设备唯一id
 * @devtype: 设备类型, 0: 故事机/机器人,1:智能灯
 * @devops: android/freertos/mbed/ucos/linux
 * @devcpu: cpu型号
 * @devver: 产品的固件版本, 版本格式：01.00, 主要用于ota升级,高于此版本才会升级
 * @devname: 产品名称
 * @vendor: 厂商名称
 */
typedef struct {
    char devtype[24];
    char ver[24];
    char cpu[24];
    char ops[24];
    char devid[64];
    char name[32];
    char vendor[32];
} dev_comm;

/*
 * coapi_dev_init()接口可以在任何时候调用
 * 但必须在coapi_register_start被调用之前被调用
 */
int coapi_dev_init(dev_comm *dev);

/*
 * coapi_dev_deinit()
 */
int coapi_dev_deinit(void);


#ifdef __cplusplus
} /* "C" */
#endif

#endif
