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

#include <stdbool.h>
#include <stdio.h>

#include "threads.h"

typedef bool (*test_fun)(void);

static struct timespec in_the_future(long ms) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);

    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (ms % 1000) * 1000000;
    if (ts.tv_nsec >= 1000000000)
    {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000;
    }
    return ts;
}

static struct timespec duration(long ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000;
    return ts;
}

mtx_t lock;

static bool test_timeout_on_main_thread(void)
{
    if (mtx_lock(&lock) != thrd_success)
        return false;

    struct timespec ts = in_the_future(1000);
    int res = mtx_timedlock(&lock, &ts);

    mtx_unlock(&lock);

    return res == thrd_timeout; // Success if timeout occurred
}

static int worker_thread(void *_arg)
{
    (void)_arg;
    struct timespec ts = in_the_future(1000);

    int res = mtx_timedlock(&lock, &ts);

    if (res == thrd_success)
        mtx_unlock(&lock);

    return res;
}

static bool test_timeout_on_worker_thread(void)
{
    thrd_t worker;

    if (mtx_lock(&lock) != thrd_success)
        return false;

    if (thrd_create(&worker, worker_thread, 0) != thrd_success)
        return false;

    int result = 0;
    if (thrd_join(worker, &result) != thrd_success)
        return false;
    if (result != thrd_timeout)
        return false;

    mtx_unlock(&lock);
    return true;
}

static bool test_acquire_lock(void)
{
    if (mtx_lock(&lock) != thrd_success)
        return false;

    thrd_t worker;

    if (thrd_create(&worker, worker_thread, 0) != thrd_success)
        return false;

    // Sleep for a short duration to ensure the worker thread attempts to acquire the lock
    struct timespec ts = duration(250);
    if (thrd_sleep(&ts, NULL) != thrd_success)
        return false;

    if (mtx_unlock(&lock) != thrd_success)
        return false;

    int result = 0;
    if (thrd_join(worker, &result) != thrd_success)
        return false;
    return result == thrd_success;
}

int main(void)
{
    if (mtx_init(&lock, mtx_timed) != thrd_success)
        return 1; // Failure

    test_fun tests[] = {
        test_timeout_on_main_thread,
        test_timeout_on_worker_thread,
        test_acquire_lock,
    };

    const size_t total = sizeof tests / sizeof tests[0];

    for (size_t i = 0; i < total; ++i)
    {
        if (!tests[i]())
        {
            fprintf(stderr, "Test %zu failed\n", i);
            return 1;
        }
    }
    return 0;
}
