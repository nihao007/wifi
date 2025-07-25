#ifndef __CO_WATCH_DOG_EXT_H__
#define __CO_WATCH_DOG_EXT_H__

/**
 * @brief 软件实现的看门狗
 *        基于10Hz（100ms）精度
 *        更高精度需求使用定时器
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 狗状态
 * 存活
 * 死亡
 * 不存在
 */
typedef enum {
    WATCH_DOG_STA_ALIVE = 0,
    WATCH_DOG_STA_DEATH = 1,
    WATCH_DOG_STA_NODOG = 2,
    WATCH_DOG_STA_END = 3
} watch_dog_sta;

/**
 * @brief 狗咬函数
 */
typedef void (*co_watch_dog_exec_t)(void *arg);

/**
 * @brief 狗对象类型
 */
typedef struct co_watch_dog_handle_s co_watch_dog_handle_t;

/**
 * @brief 狗注册
 * @param watch_count       狗计数次数（单位100ms）
 * @param watch_dog_exec    狗咬函数
 * @return co_watch_dog_handle_t* 成功返回handle指针；失败，返回NULL
 */
co_watch_dog_handle_t* co_watch_dog_reg(int watch_count,
                                        co_watch_dog_exec_t watch_dog_exec);

/**
 * @brief 喂狗；喂狗一次，相当于狗计数重置一次
 * @param handle 指向狗对象类型的指针
 * @return int 成功，返回0;失败，返回-1
 */
int co_watch_dog_feed(co_watch_dog_handle_t* handle);

/**
 * @brief 弃狗
 * @param handle  指向狗对象类型的指针
 * @return int 成功，返回0；失败，返回-1
 */
int co_watch_dog_throw(co_watch_dog_handle_t** handle);

/**
 * @brief 狗状态查询
 * @param handle 指向狗对象类型的指针
 * @return watch_dog_sta 存活，返回WATCH_DOG_STA_ALIVE;死亡，返回 WATCH_DOG_STA_DEATH
 */
watch_dog_sta co_watch_dog_sta_chk(co_watch_dog_handle_t* handle);

#ifdef __cplusplus
}
#endif

#endif