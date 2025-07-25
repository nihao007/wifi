#ifndef __COAPI_LOGGER_H_
#define __COAPI_LOGGER_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <assert.h>

/* 定义日志等级 */
typedef enum {
	ELEVEL_DEBUG = 0,
	ELEVEL_INFO,
	ELEVEL_ERROR,
	ELEVEL_TRACE
} TlogLevel;

/**
 * @brief 用户log输出接口类型
 */
typedef struct printf_itf_s {
    int (*printf_complete)(const char* fmt, const char* time, const char* file, const char* func, unsigned long line, const char* log);// 完整版
    int (*printf_brief)(const char* fmt, const char* log);// 简短版
} printf_itf_t;

/*
 * 根据场景选择合适的打印函数输出
 * xtrace 建议在逻辑追踪时使用，完成后转为其他类型的log输出模式
 **/
#define xtrace(...)		            __xlogger_printf(ELEVEL_TRACE, __FILE__, __FUNCTION__, __LINE__, __VA_ARGS__)
#define xdebug(...)		            __xlogger_printf(ELEVEL_DEBUG, __FILE__, __FUNCTION__, __LINE__, __VA_ARGS__)
#define xinfo(...)		            __xlogger_printf(ELEVEL_INFO, __FILE__, __FUNCTION__, __LINE__, __VA_ARGS__)
#define xerror(...)		            __xlogger_printf(ELEVEL_ERROR, __FILE__, __FUNCTION__, __LINE__, __VA_ARGS__)
#define x_hex_arr(_arr, _size)	    __xlogger_print_hex_array(__FILE__, __FUNCTION__, __LINE__, (_arr), (_size))

#define xassert(e)	{ if(e); else {__xlogger_printf(ELEVEL_ERROR, __FILE__, __FUNCTION__, __LINE__, "assert false, %s", #e); assert(e); } }
void __xlogger_printf(int level, const char* filename, const char* function, unsigned int line, const char* format, ...);
void  __xlogger_print_hex_array(const char* filename, const char* function, unsigned int line, unsigned char* arr, unsigned int size);

#define str_not_null(str) ((str != NULL) && (co_strlen((char *)str) > 0))

void coapi_logger_init(void);
void coapi_logger_deinit(void);

/*
 * @brief 输出调试信息
 * @xlogger_buf_size 设置xlogger的buffer,如果打印显示不全可通过此参数设置buff大小
 */
void coapi_logger_debug(int xlogger_buf_size);

/**
 * @brief 用于设置用户log输出接口，使用后log不会通过系统默认的printf输出
 * @param itf
 * @return const coapi_printf_itf_t* 当前用户log输出接口，
 *         用于coapi log 输出；失败返回NULL
 */
const printf_itf_t* coapi_logger_printf_set(printf_itf_t *itf);

/**
 * @brief 用于获得当前的用户log输出接口配置信息
 * @return const coapi_printf_itf_t* 当前用户log输出接口，
 *         用于coapi log 输出
 */
const printf_itf_t* coapi_logger_printf_get(void);


#ifdef __cplusplus
} /* "C" */
#endif

#endif /* LOGGER_H_ */
