#ifndef __COAPI_LIST_H_
#define __COAPI_LIST_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * typedef struct {
 *   coapi_list_t    list_head;
 *   ......
 * } obj_t;
 * 
 */
#define COAPI_INLINE    static __inline

struct coapi_list_node {
    struct coapi_list_node *next;
    struct coapi_list_node *prev;
};
typedef struct coapi_list_node coapi_list_t;

COAPI_INLINE void coapi_list_init(coapi_list_t *l)
{
    l->next = l->prev = l;
}

COAPI_INLINE void coapi_list_insert_after(coapi_list_t *l, coapi_list_t *n)
{
    l->next->prev = n;
    n->next = l->next;
    l->next = n;
    n->prev = l;
}

COAPI_INLINE void coapi_list_insert_before(coapi_list_t *l, coapi_list_t *n)
{
    l->prev->next = n;
    n->prev = l->prev;
    l->prev = n;
    n->next = l;
}

COAPI_INLINE void coapi_list_remove(coapi_list_t *n)
{
    n->next->prev = n->prev;
    n->prev->next = n->next;
    n->next = n->prev = n;
}

COAPI_INLINE coapi_list_t* coapi_list_take(coapi_list_t *l)
{
    coapi_list_t *n;

    if(l->next == l) {
        return NULL;
    }

    n = l->next;
    l->next = n->next;
    n->next->prev = l;

    n->next = NULL;
    n->prev = NULL;

    return n;
}

COAPI_INLINE int coapi_list_is_empty(const coapi_list_t *l)
{
    return l->next == l;
}

COAPI_INLINE int coapi_list_len(const coapi_list_t *l)
{
    int len = 0;
    const coapi_list_t *p = l;

    while (p->next != l) {
        p = p->next;
        len ++;
    }
    return len;
}

#define coapi_container_of(ptr, type, member)                   \
    ((type *)((char *)(ptr) - (unsigned long)(&((type *)0)->member)))

#define coapi_list_obj_init(obj) {&(obj), &(obj)}

#define coapi_list_entry(node, type, member)                \
    coapi_container_of(node, type, member)

#define coapi_list_for_each(pos, head)                      \
    for (pos = (head)->next; pos != (head); pos = pos->next)

#ifdef __cplusplus
}
#endif

#endif
