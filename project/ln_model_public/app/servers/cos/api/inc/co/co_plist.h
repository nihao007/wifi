#ifndef __PLIST_H_
#define __PLIST_H_

/*
 * @brief 双向循环链表节点
 * @data: 数据
 * @len: 数据长度
 * @sq: 节点序号
 */
typedef struct co_plist_node_s {
    void *data;
    int sq;
    int len;
    struct co_plist_node_s *next;
    struct co_plist_node_s *prev;
} co_node_t, *co_pnode_t;

/*
 * @brief 双向循环链表
 * @cnt: 节点数量
 * @lock: 锁
 * @head: 节点头
 * @rear: 节点尾
 */
typedef struct {
    int cnt;
    int lock;
    co_node_t *head;
    co_node_t *rear;
} co_plist_t;

/*
 * @brief 创建节点
 **/
co_pnode_t co_plist_node_new(int sq,
                             void *data,
                             int len);

/*
 * @brief 删除节点
 **/
void co_plist_node_free(co_pnode_t p);

/*
 * @brief 往链表尾部插入节点
 **/
void *co_plist_node_put(co_plist_t *p,
                        int sq,
                        void *data,
                        int len);

/*
 * @brief 根据sq序号从小到大的顺序插入节点
 **/
void *co_plist_node_order_put(co_plist_t *p,
                              int sq,
                              void *data,
                              int len);

/*
 * @brief 根据sq获取节点
 **/
co_pnode_t co_plist_node_get(co_plist_t *p, 
                             int sq);

/*
 * @brief 从头部取节点
 **/
co_pnode_t co_plist_node_head(co_plist_t *p);

/*
 * @brief 从尾部取节点
 **/
co_pnode_t co_plist_node_rear(co_plist_t *p);

/*
 * @brief 从链表中根据节点数据查询节点，返回节点sq，不存在返回-1，查询失败返回-99; 注意该接口相对耗时且不保证查询成功，谨慎使用
 * @node_data_comparator: 比较两个指针指向的数据是否一致，一致返回1，不一致返回0
 */
int co_plist_node_find_by_data(co_plist_t *p /* in */,
                               void *node_data /* in */,
                               int (*node_data_comparator)(void *data_left, void *data_right) /* in */);

/*
 * @brief 从链表中根据节点sq查询节点，返回指向节点数据的指针，不存在返回NULL,查询失败 *p_success == -99； 注意该接口相对耗时且不保证查询成功，谨慎使用
 * @node_sq: 要查询的sq
 */
void *co_plist_node_find_by_sq(co_plist_t *p /* in */,
                               int node_sq /* in */,
                               int *p_success /* in out */);
/*
 * @brief 创建链表
 **/
co_plist_t *co_plist_init(void);

/*
 * @brief 删除链表，链表所有节点被销毁，链表本身被销毁
 **/
void co_plist_del(co_plist_t *p);

/*
 * @brief 清空链表，链表所有节点被销毁，链表计数器重置
 **/
void co_plist_clean(co_plist_t *p);
#endif
