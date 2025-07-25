#ifndef __COAPI_NETWORK_LOGIC_H__
#define	__COAPI_NETWORK_LOGIC_H__

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    COAPI_AUDIOWAVE   = 0,     /* 声波配网模式 */
	COAPI_SMARTCONFIG = 1,     /* smartconfig 配网模式 */
	COAPI_AP          = 2,     /* AP配网模式 */
	COAPI_BLUECONFIG  = 3,     /* 蓝牙配网模式 */
	COAPI_AIRKISS     = 4      /* airkiss配网模式 */
} network_mode_e;

typedef struct _network_info {
	char *ssid;
	char *passwd;
} network_info_t;

/* 此回调接口为把解析出来的wifi的ssid和password返回给用户层 */
typedef void (*coapi_network_cb)(network_info_t *nt_info);

typedef struct _network_interaction {
	unsigned char* data;
	int data_len;
} network_interaction_t;

/* 此回调接口为部分配网过程中的交互数据反馈用户层，用户层需要酌情处理（如转发给对端设备等） */
typedef int (*coapi_network_interaction_cb)(network_interaction_t *nt_interaction);

/**
 * @brief 初始化解析ssid&passwd信息模块
 * @mode 配网方式选择
 * @network_cb 解析结果完成后回调函数
 * @interaction_cb 交互回调，部分配网模式需要（如 COAPI_BLUECONFIG ），不需要的时候可以传入NULL
 * @return: 0: succuss, -1: fail
 * 
 * @注：此接口在调用之前必须确保 coapi_logic_init(void)和cos_comm_init(void)已经被完毕
 */
int coapi_network_init(network_mode_e mode, coapi_network_cb network_cb, coapi_network_interaction_cb interaction_cb);

/**
 * @brief 反初始化解析ssid&passwd信息模块
 * @mode 联网方式选择
*  @return: 0: succuss, -1: fail
 */
int coapi_network_deinit(network_mode_e mode);

/**
 * @brief 配网数据处理
 * 
 * @param data 数据起始地址
 *                1. 声波配网时，data地址存放 PCM 数据,参数要求：采样率44.1KHZ, 16bit,单声道；或者采样率16KHZ, 16bit,单声道
 *                2. 蓝牙配网时，data地址存放BLE数据
 * @param size 数据长度
 *                1. 声波配网时，表示 PCM 数据长度，1024的整数倍；当为16KHz采样率时，必须是744的整数倍
 *                2. 蓝牙配网时，表示 BLE 数据长度 
 * @param endflag 结束标志符, 由使用者来决定是否结束配网,一般是两种条件结束:
*                 1. 解码完成，ssid与passwd已经回调回去,使用者收到后结束
*                 2. 使用认为配网超时了
 */
void coapi_network_data_process(char *data, int size, int endflag);

/**
 * @brief 配网数据处理（扩展接口）
 * 
 * @param mode 配网方式选择，参考@network_mode_e
 * @param data 数据起始地址
 *                1. 声波配网时，data地址存放 PCM 数据,参数要求：采样率44.1KHZ, 16bit,单声道；或者采样率16KHZ, 16bit,单声道
 *                2. 蓝牙配网时，data地址存放BLE数据
 * @param size 数据长度
 *                1. 声波配网时，表示 PCM 数据长度，1024的整数倍；当为16KHz采样率时，必须是744的整数倍
 *                2. 蓝牙配网时，表示 BLE 数据长度 
 * @param endflag 结束标志符, 由使用者来决定是否结束配网,一般是两种条件结束:
*                 1. 解码完成，ssid与passwd已经回调回去,使用者收到后结束
*                 2. 使用认为配网超时了
 */
void coapi_network_data_process_ex(network_mode_e mode, char *data, int size, int endflag);

/*
* @brief 主要用smartconfg、ap配网解析ssid&passwd
* @info：返回的网络信息
* @data：接收到的数据
* @size：数据长度
* @return: 0: succuss, -1: fail
* 注意事项: 调用此接口后info->ssid, info->passwd 的内存如果不是NLLL则需手动释放
*/
int coapi_network_info(network_info_t *info, unsigned char *data, int size);

#ifdef __cplusplus
} /* "C" */
#endif


#endif /*__COAPI_NETWORK_LOGIC_H__*/
