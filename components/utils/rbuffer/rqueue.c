#include "rqueue.h"
#include <string.h>
#include "osal.h"

struct RQueue_ {
    uint32_t front; /*!< 队列头指针位置 */
    uint32_t rear; /*!< 队列尾指针位置 */
    uint32_t count; /*!< 当前队列中的元素数量 */
    uint32_t item_size; /*!< 每个元素的大小（字节） */
    bool auto_increase; /*!< 是否自动扩容 */
    uint8_t *item_array; /*!< 元素数组指针 */
    uint32_t item_array_size; /*!< 元素数组的大小（元素个数） */
    RBufferLockType_e lock_type; /*!< 锁类型 */
    OS_Mutex_t lock; /*!< 互斥锁指针 */
};

RQueue_t *rqueue_create(int item_size, int item_count, bool auto_increase,
                        RBufferLockType_e lock_type) {
    int ret = -1;
    RQueue_t *rq = NULL;

    do {
        rq = (RQueue_t *)OS_Malloc(sizeof(RQueue_t));
        if (rq == NULL) {
            break;
        }

        // set ring queue value
        memset(rq, 0, sizeof(RQueue_t));
        rq->item_size = item_size;
        rq->auto_increase = auto_increase;
        rq->item_array_size = item_count;
        rq->item_array = OS_Malloc(rq->item_size * rq->item_array_size);
        rq->lock_type = lock_type;
        if (rq->item_array == NULL) {
            break;
        }

        // create mutex lock by type
        if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
            if (OS_MutexCreate(&rq->lock) != OS_OK) {
                break;
            }
        }

        ret = 0;
    } while (0);

    if (ret != 0) {
        // failed to create and close pointer
        rqueue_destroy(rq);
        rq = NULL;
    }

    return rq;
}

int rqueue_destroy(RQueue_t *rq) {
    if (rq != NULL) {
        if (rq->item_array != NULL) {
            OS_Free(rq->item_array);
            rq->item_array = NULL;
        }

        if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
            if (OS_MutexIsValid(&rq->lock)) {
                OS_MutexDelete(&rq->lock);
                OS_MutexSetInvalid(&rq->lock);
            }
        }
    }

    return 0;
}

int rqueue_get_capacity(RQueue_t *rq) {
    int ret;
    uint32_t isrm = 0;
    if (rq == NULL) {
        return 0;
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }

    ret = rq->item_array_size;

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }
    return ret;
}

int rqueue_increase_capacity(RQueue_t *rq) {
    int ret;
    uint32_t new_size;
    uint8_t *new_array;
    uint32_t isrm = 0;
    if (rq == NULL) {
        return RQ_ERR_INVALIDPARAM;
    }

    // if mutex lock is used,lock
    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }

    // calculate new queue size
    new_size = rq->item_array_size * 2;
    // allocate memory
    new_array = OS_Malloc(rq->item_size * new_size);
    if (new_array != NULL) {
        ret = RQ_SUCCESS;

        if (rq->count > 0) {
            if (rq->rear > rq->front) {
                memcpy(new_array, rq->item_array + rq->item_size * rq->front,
                       (rq->rear - rq->front) * rq->item_size);
            } else {
                memcpy(new_array, rq->item_array + rq->item_size * rq->front,
                       (rq->item_array_size - rq->front) * rq->item_size);
                if (rq->rear > 0) {
                    memcpy(new_array + rq->item_size *
                                           (rq->item_array_size - rq->front),
                           rq->item_array, rq->rear * rq->item_size);
                }
            }
        }
        // freee old memory
        OS_Free(rq->item_array);
        rq->item_array = new_array;
        rq->item_array_size = new_size;
        rq->front = 0;
        rq->rear = rq->count % rq->item_array_size;
    } else {
        ret = RQ_ERR_OUTOFMEM;
    }

    // unlock
    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }

    return ret;
}

uint32_t rqueue_get_count(RQueue_t *rq) {
    uint32_t ret;
    uint32_t isrm = 0;
    if (rq == NULL) {
        return 0;
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }

    ret = rq->count;

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }

    return ret;
}

bool rqueue_is_empty(RQueue_t *rq) {
    bool ret = false;
    uint32_t isrm = 0;
    if (rq == NULL) {
        return true;
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }

    ret = (rq->count == 0);

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }

    return ret;
}

bool rqueue_is_full(RQueue_t *rq) {
    bool ret = false;
    uint32_t isrm = 0;
    if (rq == NULL) {
        return false;
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }
    ret = (rq->count == rq->item_array_size);
    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }

    return ret;
}

int rqueue_clear(RQueue_t *rq) {
    uint32_t isrm = 0;
    if (rq == NULL) {
        return RQ_ERR_INVALIDPARAM;
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }
    rq->count = 0;
    rq->front = 0;
    rq->rear = 0;
    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }

    return RQ_SUCCESS;
}

int rqueue_push_back(RQueue_t *rq, void *item) {
    int ret = 0;
    uint32_t isrm = 0;
    if (rq == NULL || item == NULL) {
        return RQ_ERR_INVALIDPARAM;
    }

    if (rqueue_is_full(rq)) {
        if (rq->auto_increase) {
            ret = rqueue_increase_capacity(rq);
            if (ret != 0) {
                return ret;
            }
        } else {
            return RQ_ERR_OVERFLOW;
        }
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }
    memcpy(rq->item_array + rq->item_size * rq->rear, item, rq->item_size);
    rq->rear = (rq->rear + 1) % rq->item_array_size;
    rq->count++;
    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }

    return RQ_SUCCESS;
}

int rqueue_pop_front(RQueue_t *rq, void *item) {
    uint32_t isrm = 0;
    if ((rq == NULL || item == NULL)) {
        return RQ_ERR_INVALIDPARAM;
    }

    if (rqueue_is_empty(rq)) {
        return RQ_ERR_NOITEM;
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }
    if (item) {
        memcpy(item, rq->item_array + rq->item_size * rq->front, rq->item_size);
    }
    rq->front = (rq->front + 1) % rq->item_array_size;
    rq->count--;
    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }
    return RQ_SUCCESS;
}

int rqueue_get_front(RQueue_t *rq, void *item) {
    uint32_t isrm = 0;
    if (rq == NULL || item == NULL) {
        return RQ_ERR_INVALIDPARAM;
    }

    if (rqueue_is_empty(rq)) {
        return RQ_ERR_NOITEM;
    }

    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexLock(&rq->lock, OS_WAIT_FOREVER);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        isrm = OS_ENTER_CRITICAL_FROM_ISR();
    }
    memcpy(item, rq->item_array + rq->item_size * rq->front, rq->item_size);
    if (RQ_LOCK_TYPE_MUTEX == rq->lock_type) {
        OS_MutexUnlock(&rq->lock);
    } else if (RQ_LOCK_TYPE_CRITICAL == rq->lock_type) {
        OS_EXIT_CRITICAL_FROM_ISR(isrm);
    }

    return RQ_SUCCESS;
}