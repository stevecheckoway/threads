/*
 * Copyright (c) 2025 Stephen Checkoway
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#include <errno.h>
#include <stdlib.h>
#include <sched.h>

#include "threads.h"

void call_once(once_flag *flag, void (*fun)(void))
{
    // This API lacks the ability to return an error.
    if (pthread_once(flag, fun))
        abort();
}

int cnd_broadcast(cnd_t *cnd)
{
    return pthread_cond_broadcast(cnd) ? thrd_error : thrd_success;
}

void cnd_destroy(cnd_t *cnd)
{
    // This API lacks the ability to return an error.
    if (pthread_cond_destroy(cnd))
        abort();
}

int cnd_init(cnd_t *cnd)
{
    switch (pthread_cond_init(cnd, NULL))
    {
    case 0:
        return thrd_success;
    case ENOMEM:
        return thrd_nomem;
    default:
        return thrd_error;
    }
}

int cnd_signal(cnd_t *cnd)
{
    return pthread_cond_signal(cnd) ? thrd_error : thrd_success;
}

int cnd_timedwait(cnd_t *__restrict cnd, mtx_t *__restrict mtx, const struct timespec *__restrict ts)
{
    switch (pthread_cond_timedwait(cnd, &mtx->mutex, ts))
    {
    case 0:
        return thrd_success;
    case ETIMEDOUT:
        return thrd_timeout;
    default:
        return thrd_error;
    }
}

int cnd_wait(cnd_t *cnd, mtx_t *mtx)
{
    switch (pthread_cond_wait(cnd, &mtx->mutex))
    {
    case 0:
        return thrd_success;
    case ETIMEDOUT:
        return thrd_timeout;
    default:
        return thrd_error;
    }
}

struct time_lock
{
    pthread_mutex_t mutex;
    pthread_cond_t cond;
};

void mtx_destroy(mtx_t *mtx)
{
    // This API lacks the ability to return an error.
    if (pthread_mutex_destroy(&mtx->mutex))
        abort();
    if (mtx->timed)
    {
        struct time_lock *tl = mtx->timed;
        if (pthread_mutex_destroy(&tl->mutex))
            abort();
        if (pthread_cond_destroy(&tl->cond))
            abort();
        free(mtx->timed);
    }
}

int mtx_init(mtx_t *mtx, int type)
{
    int res;
    pthread_mutexattr_t attr;

    res = pthread_mutexattr_init(&attr);
    if (res != 0)
        return thrd_error;

    if (type & mtx_recursive)
        res = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    if (res != 0)
    {
        pthread_mutexattr_destroy(&attr);
        return thrd_error;
    }

    res = pthread_mutex_init(&mtx->mutex, &attr);
    pthread_mutexattr_destroy(&attr);
    if (res != 0)
        return thrd_error;

    mtx->timed = NULL;
    if (type & mtx_timed)
    {
        // Allocate and initialize the timed lock structure.
        struct time_lock *tl = malloc(sizeof *tl);
        if (!tl)
        {
            pthread_mutex_destroy(&mtx->mutex);
            // POSIX says this function returns thrd_error on failure.
            // It does not say thrd_nomem is acceptable.
            return thrd_error;
        }

        if (pthread_mutex_init(&tl->mutex, NULL) != 0)
        {
            free(tl);
            pthread_mutex_destroy(&mtx->mutex);
            return thrd_error;
        }

        if (pthread_cond_init(&tl->cond, NULL) != 0)
        {
            pthread_cond_destroy(&tl->cond);
            free(tl);
            pthread_mutex_destroy(&mtx->mutex);
            return thrd_error;
        }
        mtx->timed = tl;
    }

    return thrd_success;
}

int mtx_lock(mtx_t *mtx)
{
    return pthread_mutex_lock(&mtx->mutex) ? thrd_error : thrd_success;
}

int mtx_timedlock(mtx_t *__restrict mtx, const struct timespec *__restrict ts)
{
    if (!mtx->timed)
        return thrd_error;

    struct time_lock *tl = (struct time_lock *)mtx->timed;

    int res = pthread_mutex_lock(&tl->mutex);
    if (res != 0)
        return thrd_error;

    while ((res = pthread_mutex_trylock(&mtx->mutex)) == EBUSY)
    {
        res = pthread_cond_timedwait(&tl->cond, &tl->mutex, ts);
        if (res == ETIMEDOUT)
        {
            pthread_mutex_unlock(&tl->mutex);
            return thrd_timeout;
        }
        else if (res != 0)
        {
            pthread_mutex_unlock(&tl->mutex);
            return thrd_error;
        }
    }

    pthread_mutex_unlock(&tl->mutex);
    return res == 0 ? thrd_success : thrd_error;
}

int mtx_trylock(mtx_t *mtx)
{
    switch (pthread_mutex_trylock(&mtx->mutex))
    {
    case 0:
        return thrd_success;
    case EBUSY:
        return thrd_busy;
    default:
        return thrd_error;
    }
}

int mtx_unlock(mtx_t *mtx)
{
    int res = pthread_mutex_unlock(&mtx->mutex);
    if (res != 0)
        return thrd_error;

    if (mtx->timed)
    {
        struct time_lock *tl = (struct time_lock *)mtx->timed;
        pthread_mutex_lock(&tl->mutex);
        pthread_cond_signal(&tl->cond);
        pthread_mutex_unlock(&tl->mutex);
    }

    return thrd_success;
}

struct thread_trampoline
{
    thrd_start_t fun;
    void *arg;
};

static void *thread_start_trampoline(void *tramp_arg)
{
    struct thread_trampoline *tramp = (struct thread_trampoline *)tramp_arg;
    int (*fun)(void *) = tramp->fun;
    void *arg = tramp->arg;

    free(tramp_arg);
    return (void *)(intptr_t)fun(arg);
}

static void *thread_start_trampoline_null(void *arg)
{
    int (*fun)(void *) = arg;
    return (void *)(intptr_t)fun(NULL);
}

int thrd_create(thrd_t *thr, thrd_start_t fun, void *arg)
{
    // pthread_create expects a function returning void * but fun returns an
    // int. Casting fun to the expected type would lead to undefined behavior.
    //
    // Instead, use a trampoline function with the appropriate type.
    void *(*trampoline)(void *);
    void *trampoline_arg;
    if (arg == NULL)
    {
        // If `arg` is NULL, avoid allocating memory for the trampoline struct.
        trampoline = thread_start_trampoline_null;
        trampoline_arg = fun;
    } else {
        struct thread_trampoline *tramp = malloc(sizeof *tramp);
        if (!tramp)
            return thrd_nomem;
        tramp->fun = fun;
        tramp->arg = arg;
        trampoline = thread_start_trampoline;
        trampoline_arg = tramp;
    }

    return pthread_create(thr, NULL, trampoline, trampoline_arg) ? thrd_error : thrd_success;
}

thrd_t thrd_current(void)
{
    return pthread_self();
}

int thrd_detach(thrd_t thr)
{
    return pthread_detach(thr) ? thrd_error : thrd_success;
}

int thrd_equal(thrd_t thr0, thrd_t thr1)
{
    return pthread_equal(thr0, thr1);
}

_Noreturn void thrd_exit(int res)
{
    pthread_exit((void *)(intptr_t)res);
}

int thrd_join(thrd_t thr, int *res)
{
    void *thread_res;
    int ret = pthread_join(thr, &thread_res);
    if (ret != 0)
        return thrd_error;

    if (res)
        *res = (int)(intptr_t)thread_res;

    return thrd_success;
}

int thrd_sleep(const struct timespec *duration, struct timespec *remaining)
{
    return nanosleep(duration, remaining);
}

void thrd_yield(void)
{
    sched_yield();
}

int tss_create(tss_t *key, tss_dtor_t dtor)
{
    return pthread_key_create(key, dtor) ? thrd_error : thrd_success;
}

void tss_delete(tss_t key)
{
    // This API lacks the ability to return an error.
    if (pthread_key_delete(key))
        abort();
}

void *tss_get(tss_t key)
{
    return pthread_getspecific(key);
}

int tss_set(tss_t key, void *val)
{
    return pthread_setspecific(key, val) ? thrd_error : thrd_success;
}
