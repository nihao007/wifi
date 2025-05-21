/*
 *   Copyright (c) 2014 - 2019 Oleh Kulykov <info@resident.name>
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a copy
 *   of this software and associated documentation files (the "Software"), to deal
 *   in the Software without restriction, including without limitation the rights
 *   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *   copies of the Software, and to permit persons to whom the Software is
 *   furnished to do so, subject to the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included in
 *   all copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 *   THE SOFTWARE.
 */


#include "librws.h"
#include "rws_thread.h"
#include "rws_memory.h"
#include "rws_common.h"


rws_thread rws_thread_create(rws_thread_funct thread_function, void * user_object)
{
#define WS_TASK_PRIORITY      (OS_PRIORITY_NORMAL)
#define WS_TASK_STACK_SIZE    (2048*2)

    if (!thread_function) {
        return NULL;
    }
    rws_thread t = (rws_thread)rws_malloc_zero(sizeof(struct rws_thread_struct));
    t->user_object = user_object;
    t->thread_function = thread_function;

    if (OS_OK != OS_ThreadCreate(&(t->thread_hdl), "websocket", (OS_ThreadEntry_t)(t->thread_function), t->user_object, WS_TASK_PRIORITY, WS_TASK_STACK_SIZE)) {
        DBG("Create <websocket> thread_hdl failed.\r\n");
        return NULL;
    }

    return t;
}

void rws_thread_delete(rws_thread thread)
{
    if (thread) {
        OS_ThreadDelete(&((thread)->thread_hdl));
    }
}

void rws_thread_sleep(const unsigned int millisec)
{
    OS_MsDelay(millisec);
}


rws_mutex rws_mutex_create_recursive(void)
{
    OS_Mutex_t *mutex = rws_malloc_zero(sizeof(OS_Mutex_t));

    if (mutex) {
        OS_MutexCreate(mutex);
        return (rws_mutex)mutex;
    }

    return NULL;
}

void rws_mutex_lock(rws_mutex mutex)
{
    if (mutex) {
        OS_MutexLock((OS_Mutex_t *)mutex, 0xFFFFFFFF);
    }
}

void rws_mutex_unlock(rws_mutex mutex)
{
    if (mutex) {
        OS_MutexUnlock((OS_Mutex_t *)mutex);
    }
}

void rws_mutex_delete(rws_mutex mutex)
{
    if(mutex) {
        OS_MutexDelete((OS_Mutex_t *)mutex);
        OS_Free(mutex);
        mutex = NULL;
    }
}

