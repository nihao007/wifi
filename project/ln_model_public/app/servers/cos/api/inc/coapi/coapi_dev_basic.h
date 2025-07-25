/*
 * Copyright (c) 2016 cocheer.
 * All rights reserved.
 */

/************************************************************************
 API依赖的最基本平台功能，此文件内的每个接口必须实现，否则链接找不到对象
************************************************************************/

#ifndef CO_DEV_BASIC_H_
#define CO_DEV_BASIC_H_

#include "coapi_pf_ext.h"

#ifdef __cplusplus
extern "C" {
#endif

/******************************功能宏********************************/
#define CO_DBL_EPSILON      DBL_EPSILON
#define CO_INT_MAX          INT_MAX
#define CO_INT_MIN          INT_MIN

/******************************基本操作类接口********************************/

/**
 * 初始化内存沙箱
 * size: 内存沙箱的 大小（字节数）
 * retuen 0,已经创建过；非0，实际大小
 */
int co_mem_sandbox_init(unsigned int size);

/**
 * 反初始化内存沙箱
 * 返回0，成功；非0，异常
 */
int co_mem_sandbox_deinit(void);

/**
 * 用户内存操作类型
 * 
 */
typedef struct co_user_mem_opt_s {
    void *(*co_user_malloc)(unsigned int size);
    void *(*co_user_calloc)(unsigned int nitems, unsigned int size);
    void *(*co_user_realloc)(void *ptr, unsigned int size);
    void (*co_user_free)(void *p);
} co_user_mem_opt_t;

/**
 * 用户内存操作注册接口,用户注册了的相关内存操作，会优先使用用户注册的接口
 * user_mem_opt：@co_user_mem_opt_t
 */
const co_user_mem_opt_t* co_user_mem_opt_reg(co_user_mem_opt_t* user_mem_opt);

void *co_malloc(unsigned int size);
void *co_calloc(unsigned int nitems, unsigned int size);
void *co_realloc(void *ptr, unsigned int size);
void co_free(void *p);

void *co_memcpy(void *dst, const void *src, unsigned int n);
void *co_memmove(void *str1, const void *str2, size_t n);
void *co_memset(void *p, int c, unsigned int n);
int  co_memcmp(const void *p1, const void *p2, unsigned int n);
void co_bzero(void *s, int n);

int co_strlen(char *str);
int co_strncmp(const char *str1, const char *str2, unsigned int n);
int co_strcmp(const char *str1, const char *str2);
char *co_strcpy(char* dest, const char *src);
char *co_strdup(const char *s);
char *co_strstr(const char *src, const char *needle);
char *co_strncpy(char *dest, const char *src, unsigned int n);
char *co_strchr(const char *str, int c);
char *co_strrchr(const char *filename, char ch);
int co_atoi(const char *str);
long int co_strtol(const char *str, char** endptr, int base);
int co_tolower(int c);
char co_little_endian(void);

/*
功能：
    格式化输出成字符串
返回：
    失败，则返回一个负数;成功，则返回写入的字符总数，不包括字符串追加在字符串末尾的空字符。
*/
int co_sprintf(char *str, const char *format, ...);
int co_snprintf(char *str, size_t size, const char *format, ...);

double co_fabs(double x);
double co_pow(double x, double y);
double co_floor(double x);
/*
功能：
    格式化读取
返回：
    成功，该函数返回成功匹配和赋值的个数；如果到达文件末尾或发生读错误，则返回 EOF
*/
int co_sscanf(const char *str, const char *format, ...);
/* 获得当前系统时钟时间，相对开机时的系统时钟-单位秒 */
unsigned int co_get_tick_count(void);
/* 获取时间戳 */
void co_get_timestamp(char *val, unsigned int val_len);
/* 获取时间戳10ms级别 */
void co_get_timestamp_10ms(char *val, unsigned int val_len);
/* sleep当前线程，不需要指定线程id，跟linux下的sleep功能（用法）一样 */
int co_sleep(unsigned int seconds);
int co_msleep(unsigned int msecs);


/******************************tcp socket接口 ***************************/
/*
 * socket接口，可以是tcp socket或者SSL socket, 当在初始化接口中flag为1时，该部分实现必须为ssl; flag为0时，该部分实现必须为普通tcp socket
 * SDK不关心socket的实现是阻塞或非阻塞
 * 注意：SDK内部只会调用一次co_tcp_socket_create来创建维持TCP长连接的socket，
 * 如果连接失败或者断开连接（包括recv和send失败），SDK会先调用co_tcp_disconnect，然后再调用co_tcp_connect继续连接
 */

/*厂商需要实现 struct co_socket_t 结构体的定义*/
typedef struct co_socket_t {
    int sockfd;
} co_socket_t;

typedef struct timeval co_timeval;
#define co_fd_set fd_set
#define CO_FD_ZERO FD_ZERO
#define CO_FD_SET  FD_SET

/*创建 tcp socket句柄  malloc from heap*/
co_socket_t *co_tcp_socket_create(void);

/*销毁tcp socket句柄*/
void co_tcp_socket_destroy(co_socket_t **sock);

/* 创建co_socket */
co_socket_t *co_socket_create(void);
/* 关闭co_socket */
void co_socket_close(co_socket_t *sock);
/* 销毁co_socket */
void co_socket_destroy(co_socket_t **sock);

/**连接服务器，保持tcp长连接
 * @param sock tcp socket句柄
 * @param ip 服务器的IP字符串地址，如"192.168.1.1"
 * @param port 服务器的端口号，此处为本机字节序，使用时需转成网络字节序
 * @param timeout_ms 超时时间，单位：毫秒
 *
 * @return 0 表示连接成功
 *         -1 表示连接失败
 */
int co_tcp_connect(co_socket_t *sock,
                   unsigned char *ip,
                   unsigned short port,
                   unsigned int timeout_ms);

/**tcp 服务端绑定、监听socket
 * @param sock tcp co_socket句柄
 * @param port 监听端口号
 * @param backlog 侦听队列的长度
 * @return 0 表示创建监听成功
 *         -1 表示创建监听失败
 */
int co_tcp_listen(co_socket_t *sock,
                  unsigned short port,
                  int backlog);

/**tcp 服务端等待客户端连接
 * @param server_sock tcp co_socket句柄
 * @param client_sock 新连接的客户端的socket
 * @param ip_buff     新连接的客户端的ip缓存区地址
 * @param ip_buf_len  新连接的客户端的ip缓存区长度
 * @return 0 表示执行正常
 *         -1 表示执行异常
 */
int co_tcp_accept(co_socket_t *server_sock/* in */,
                  co_socket_t *client_sock/* in out */,
                  char* ip_buff,
                  unsigned char ip_buf_len);
/**断开连接
 * @note 不要释放socket handler
 * @param sock tcp socket句柄
 *
 * @return  0 表示成功
 *         -1 表示失败
 */
int co_tcp_disconnect(co_socket_t *sock);

int co_select(co_socket_t *sock, fd_set *readset, fd_set *writeset, fd_set *exceptset, struct timeval *tv);

/**发送数据
 * @param sock tcp socket句柄
 * @param buf 待发送数据的首地址
 * @param len 待发送数据的大小（字节数）
 * @param timeout_ms 超时时间，单位：毫秒
 *
 * @return -1 表示发生错误，SDK在发现返回-1后会调用co_tcp_disconnect, 然后再调用co_tcp_connect保持长连接
 *         -2 表示再timeout_ms时间内没有将数据发送出去
 *         正数 表示发送成功的字节数
 */
int co_tcp_send(co_socket_t *sock,
                unsigned char *buf,
                unsigned int len,
                unsigned int timeout_ms);


/**接收数据
 * @param sock tcp socket句柄
 * @param buf 接收缓冲区的首地址
 * @param size 接收缓冲区buf的大小
 * @param timeout_ms 超时时间，单位：毫秒
 *
 * @return -1 表示发生错误，SDK在发现返回-1后会调用txd_tcp_disconnect，, 然后再调用co_tcp_connect保持长连接
 *         0 表示在timeout_ms时间内没有收到数据，属于正常情况
 *         正数 表示收到的字节数
 */
int co_tcp_recv(co_socket_t *sock,
                unsigned char *buf,
                unsigned int size,
                unsigned int timeout_ms);

/**DNS解析
 * @param name - domain hostname.
 * @param ip - an IPv4 address in standard dot notation, 比如192.168.0.1
 * @param len - buffsize to store ip.
 *
 * @return -1 失败
 * 			0   成功
 */
int co_gethostbyname(const char *name,
                     char *ip,
                     char len);

/** 发送udp包
 * @param ip - an IPv4 address in standard dot notation, 比如192.168.0.1
 * @param port 服务器的端口号，此处为本机字节序，使用时需转成网络字节序
 * @param data - 需要发送的数据,只能发送字符串
 *
 * @return -1 失败
 * 			0 成功
 */
int co_udp_send(char *ip,
                unsigned int port,
                char *data);

/*
功能：
    dup 多播监听绑定

返回值：
    成功，返回0； 失败，返回负数
*/
int co_udp_multicast_listen_bind(co_socket_t *sock,
                                 unsigned char *ip,
                                 unsigned short port);
/*
功能：
    dup 发送字节流数据

返回值：

*/
int co_udp_send_bytes(char *ip,
                      unsigned int port,
                      char *data,
                      unsigned int deta_len);
/*
功能：
    从co_socket 中 recv数据并返回对端 ip和端口
参数：
    sock        指向co_socket类型数据的指针
    buff        接收数据缓冲区起始地址
    buff_len    接收数据缓冲区大小
    ip          对端ip
    port        对端端口
返回值:
    成功,返回接收到的字符数;失败,返回-1。
*/
int co_socket_recvfrom(co_socket_t* sock/*in out*/,
                       char* buff/*in out*/,
                       unsigned int buff_len/*in*/,
                       char* ip/*in out*/,
                       unsigned short *port/*in out*/);
/*
* 功能：
*   关闭co_socket 读写
* 参数：
*   sock co_socket
* 返回:
*   参见 linx shutdown()
*/
int co_socket_shutdown(co_socket_t *sock/*in*/);
#ifdef __cplusplus
} /* "C" */
#endif

#endif /* COAPI_DEV_BASIC */
