/*
 * Copyright (c) 2016 cocheer.
 * All rights reserved.
 */

#ifndef CO_DEV_THREAD_H_
#define CO_DEV_THREAD_H_

#ifdef __cplusplus
extern "C" {
#endif

/******************************线程接口************************************/
typedef struct co_thread_t co_thread_t;

typedef void* (*co_thread_fn)(void *);


/**创建线程 - malloc from heap
 * @param priority 0-系统默认值
 * @param stack_size 线程需要使用的栈大小
 * @param fn 线程的执行函数体
 * @param arg fn函数传入参数
 *
 * @return 线程（句柄）标记
 */
co_thread_t *co_thread_create(int priority,
                              int stack_size,
							  co_thread_fn fn,
                              void* arg,
                              char *name);

/**销毁线程句柄*/
void co_thread_destroy(co_thread_t **thread);

/*****************************timer接口**********************************/
typedef struct co_timer_t co_timer_t;
typedef void (*co_timer_fn)(void *arg);

/*
 * @brief 创建定时器
 * @fn 定时器回调函数
 * @type 1: 采用tick绝对计时(自1970-1-1起的tick数),需要系统支持,linux/unix/timeval settimeofday
 *       0: 采用系统启动相对计时
 * @arg 参数
 * @msec 定时毫秒数
 *
 **/
co_timer_t *co_timer_create(co_timer_fn fn,
                            int type,
                            void *arg,
                            int msec,
                            char *name);

void co_timer_destroy(co_timer_t **timer);
int co_timer_start(co_timer_t *timer);
int co_timer_stop(co_timer_t *timer);

int co_timer_set(int tick);
int co_timer_get(void);

/******************************mutex接口**********************************/
typedef struct co_mutex_t co_mutex_t;

/* create mutex - malloc from heap */
co_mutex_t *co_mutex_create(void);
/* destroy mutex */
void co_mutex_destroy(co_mutex_t **mutex);
/**
 * 获取锁mutex
 * 成功 1; 失败 0
 */
int co_mutex_lock(co_mutex_t *mutex);
/**
 * 尝试获取锁mutex
 * 成功 1; 失败 0
 */
int co_mutex_trylock(co_mutex_t *mutex);
/**
 * 解锁mutex
 * 成功 1; 失败 0
 */
int co_mutex_unlock(co_mutex_t *mutex);

/*****************************信号量接口**********************************/
typedef struct co_sem_t co_sem_t;
/**
 * share：共享类型；为0，线程间同步；大于0，进程间同步
 * initcnt：信号量初始值
 */
co_sem_t *co_sem_create(int share, int initcnt);
/* 销毁信号量 */
void co_sem_destroy(co_sem_t **sem);
/* 等待信号量（减1） */
int co_sem_wait(co_sem_t *sem);
/**
 * 等待信号量（减1）, 超时时间为 ms; 如果ms == 0 ,等价于co_sem_wait(); 正常返回0; 
 */
int co_sem_timedwait(co_sem_t *sem, unsigned int ms);
/* 发送信号量（加1） */
int co_sem_post(co_sem_t *sem);

/******************************** 消息队列接口 ***********************************/
typedef struct co_mq_t co_mq_t;
/**
 * @brief 创建消息队列（线程间通信，FIFO模式）
 * @param msg_size_limit 消息大小限制（字节数）
 * @param mq_cap 消息队列容量
 * @param mq_name 消息队列名称
 * @return co_mq_t* 成功返回指向co_mq_t对象的地址，失败返回NULL
 */
co_mq_t* co_mq_create(unsigned int msg_size_limit, unsigned int mq_cap, char* mq_name);
/**
 * @brief 销毁消息队列
 * @param co_mq co_mq_t*指针的地址
 * @return int 成功返回0；失败返回-1
 */
int co_mq_destroy(co_mq_t** co_mq);
/**
 * @brief 发送消息到消息队列
 * @param co_mq 消息队列的地址
 * @param msg 消息地址
 * @param size 消息大小
 * @param timeout_ms 最长等待时间（为0，不等待）
 * @return int 成功返回0；失败返回-1
 */
int co_mq_send(co_mq_t* co_mq, const void *msg, unsigned int size, unsigned int  timeout_ms);
/**
 * @brief 发送紧急消息到消息队列（头插）
 * @param co_mq 消息队列的地址
 * @param msg 消息地址
 * @param size 消息大小
 * @param timeout_ms 最长等待时间（为0，不等待）
 * @return int 成功返回0；失败返回-1
 */
int co_mq_urgent_send(co_mq_t* co_mq, const void *msg, unsigned int size, unsigned int  timeout_ms);
/**
 * @brief 从消息队列获取消息
 * @param co_mq 消息队列的地址
 * @param msg 消息保存
 * @param size 消息大小
 * @param timeout_ms 最长等待时间（为0，不等待）
 * @return int 成功返回0；失败返回-1
 */
int co_mq_recv(co_mq_t* co_mq, void *msg, unsigned int size, unsigned int  timeout_ms);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* COAPI_DEV_THREAD_H_ */
