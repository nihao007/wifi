#ifndef ring_buffer_h
#define ring_buffer_h

#ifdef __cplusplus
extern "C" {
#endif
/**
 * 有锁环形缓冲区
 * 支持多人读、多人写同时操作
 * 通过指定元素池构造器与元素池析构器，支持动态和静态创建环形缓冲区的元素池
 * 通过指定元素大小可以操作指定大小的元素对象(单位byte)，如：char、int、long、bool、struct、point等
 * 
 * zpf - 20210312
 */

/* 环形缓冲区类型 */
typedef struct co_rbuf_s {
    unsigned int    elm_size;               /* 元素大小，单位：byte */
    unsigned char*  elm_pool;               /* 元素池 */
    unsigned int    elm_pool_cap;           /* 元素池容量 */

    unsigned int    elm_r_num;              /* 元素可读数量 */
    volatile unsigned char   elm_r_lock;    /* 元素读取锁 */
    unsigned int    elm_r_index;            /* 元素读取索引 */

    unsigned int    elm_w_num;              /* 元素可写数量 */
    volatile unsigned char   elm_w_lock;    /* 元素写入锁 */
    unsigned int    elm_w_index;            /* 元素写入索引 */
}co_rbuf_t;

/*元素池构造器类型*/
typedef unsigned char* (*elm_pool_ctor_t)(unsigned int elm_size,
                                          unsigned int elm_pool_cap,
                                          void*        other_arg);
/*元素池析构器类型*/
typedef void (*elm_pool_dtor_t)(unsigned char*  elm_pool_addr);

/**
 * 环形缓冲区构造器
 * elm_size：元素大小，单位 byte
 * elm_pool_cap：元素存储池容量
 * elm_pool_ctor：环形缓冲区元素存储池构造器，为NULL，采用默认方式构造，需要与elm_pool_dtor匹配
 * other_arg：环形缓冲区元素存储池构造器的第三参数
 */
co_rbuf_t* co_rbuf_ctor(unsigned int    elm_size,
                        unsigned int    elm_pool_cap,
                        elm_pool_ctor_t elm_pool_ctor,
                        void*           other_arg);
/**
 * 环形缓冲区析构构器
 * p_rbuf：环形缓冲区指针
 * elm_pool_dtor：环形缓冲区元素存储池析构器，为NULL，采用默认方式析构，需要与elm_pool_ctor匹配
 * */
void co_rbuf_dtor(co_rbuf_t* p_rbuf,
                  elm_pool_dtor_t elm_pool_dtor);

/**
 * 清空环形缓冲区
 * p_rbuf：环形缓冲区指针
 */
void co_rbuf_clear(co_rbuf_t* p_rbuf);

/**
 * 写数据进环形缓冲区,返回实际写入元素数量
 * p_rbuf: 环形缓冲区指针
 * p_elms_saddr: 元素起始地址
 * elms_num: 元素数量
 * time_out: 超时时间，单位 ms
 * exec_err_p: 执行错误描述信息（输入输出参数）：返回0，正常；返回-1，输入参数异常；-2,超时
 */
unsigned int co_rbuf_write_elms(co_rbuf_t *p_rbuf,
                                void *p_elms_saddr,
                                unsigned int elms_num,
                                unsigned int time_out,
                                int *exec_err_p);

/**
 * 自环形缓冲区读取数据，返回实际读取元素数量
 * p_rbuf: 环形缓冲区指针
 * p_elms_save_saddr: 元素存放起始地址
 * elms_num: 元素数量
 * time_out: 超时时间，单位 ms
 * exec_err_p: 执行错误描述信息（输入输出参数）：返回0，正常；返回-1,输入参数异常；-2,超时
 */
unsigned int co_rbuf_read_elms(co_rbuf_t *p_rbuf,
                               void *p_elms_save_saddr,
                               unsigned int elms_num,
                               unsigned int time_out,
                               int *exec_err_p);
/**
 * 获取环形缓冲区容量
 * p_rbuf：环形缓冲区指针
 */
unsigned int co_rbuf_cap_get(co_rbuf_t *p_rbuf);

/**
 * 获取环形缓冲区可读元素数量
 * p_rbuf：环形缓冲区指针
 */
unsigned int co_rbuf_could_r_num_get(co_rbuf_t *p_rbuf);

/**
 * 获取环形缓冲区可写元素数量
 * p_rbuf：环形缓冲区指针
 */
unsigned int co_rbuf_could_w_num_get(co_rbuf_t *p_rbuf);

#ifdef __cplusplus
} /* "C" */
#endif

#endif /* ring_buffer_h */
