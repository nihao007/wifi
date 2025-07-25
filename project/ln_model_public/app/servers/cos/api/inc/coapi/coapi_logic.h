#ifndef __COAPI_LOGIC__
#define __COAPI_LOGIC__

#ifdef __cplusplus
extern "C" {
#endif

/*
 * @server_host coapi连接服务器类型
 * @svr: 正式服务器,用于生产
 * @gray: 灰度服务器,用于产品开发期间调试测试,不能用于生产!!
 * @dev: 开发服务器,勿用
 * @svr_global: 正式服务器（海外版）,用于生产
 */
enum server_host {
    COAPI_SERVER_SVR = 0,
    COAPI_SERVER_GRAY,
    COAPI_SERVER_DEV,
    COAPI_SERVER_SVR_GLOBAL,
};

/*
 * @unlink 不链接服务器
 * @link 链接服务器
 */
enum link_set {
    COAPI_UNLINK = 0,
    COAPI_LINK,
};

/* 此回调接口为把网络状态返回给用户层,需用户自己实现其内容
 * 参数 status 的值表示如下:
 * 0: 未连接状态
 * 1: 连接中
 * 2: 已连接状态
 * 3: 关闭
 * 4: 网络差，信号弱
 * 5: 重新连接
 * 6: 网络不好，重新发送数据
 * 7: 未知状态
 */
typedef void (*conn_state_cb)(unsigned char status);

/*
 * @brief 获取网络状态，由开发者实现函数体逻辑
 * 0: 网络断开
 * 1: 网络连接
 * 注意事项: 函数体的运行逻辑尽量简单，不能有耗时的操作，运行耗时<5毫秒
 */
typedef int (*net_state_cb)(void);

/**
 * @brief 初始化连接模块
 * @conn: coapi与云端连接状态返回的回调
 * @_net: 通过此回调把网络状态告诉coapi
 * @server_sel 选择要连接的服务器，参考＠server_host
 * @注：此接口建议在设备主程序初始化时调用(必须确保在进行声波配网之前调用)
 */
void coapi_logic_init(conn_state_cb conn, net_state_cb _net, unsigned char server_sel);
void coapi_logic_deinit(void);

/**
 * @brief 判断连接模块是否连接
 * @return 0: 未连接；> 0 连接成功
 */
int coapi_connect_status(void);

/**
 * @brief coapi在使用期间更换服务器
 * @server_sel 选择要连接的服务器，参考＠server_host
 */
void coapi_relink_server(unsigned char server_sel);

/**
 * @brief 设置是否链接服务器
 * @sel 参考＠link_set
 */
void coapi_link_set(unsigned char sel);

/**
 * @brief 重置服务器链接
 */
void coapi_link_reset(void);

/**
 * @brief 清空netcmd,未发送完在队列里面的命令,只有断开网络时执行有效
 */
void coapi_netcmd_clr(void);

typedef struct notice_arg_s {
    unsigned char n_stable;
} notice_arg_t;

typedef void (*notice_func_t)(void *p_arg);

/*
 * @reg 是否已经注册：0，未注册；1，已注册
 * @func 执行函数
 **/
typedef struct notice_handle_s {
    unsigned char reg;
    notice_func_t func;
} notice_handle_t;

/**
 * @brief 注册服务器连接状态通知接口，用于技能/应用及时捕获端云连接状态 
 * return：返回-1，出错；返回0，成功
 */
int coapi_logic_notice_reg(notice_handle_t *p);

#ifdef __cplusplus
} /* "C" */
#endif

#endif /* __COAPI_LOGIC__ */
