/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_sync.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

union object { uint64_t alignment; unsigned char bytes[32]; };
static union object mutex_object, start_object;
static uint32_t spin_word, started;
static uint64_t counter;
static int lock_kind;
static uint64_t now_ns(void)
{
    struct timespec t;
    assert(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (uint64_t)t.tv_sec * 1000000000ULL + t.tv_nsec;
}
static void pause_ns(long ns)
{
    struct timespec t = {0, ns};
    (void)nanosleep(&t, NULL);
}
static void init_completion(void *p)
{
    memset(p, 0, LDRV_ABI_COMPLETION_SIZE);
    linuxdrv_sync_swait_init((char *)p + LDRV_ABI_COMPLETION_WAIT, "test", NULL);
}
static void wait_for_count(uint32_t *p, uint32_t value)
{
    uint64_t end = now_ns() + 2000000000ULL;
    while (__atomic_load_n(p, __ATOMIC_ACQUIRE) != value && now_ns() < end)
        pause_ns(1000000);
    assert(__atomic_load_n(p, __ATOMIC_ACQUIRE) == value);
}
static void *counter_worker(void *arg)
{
    unsigned i;
    (void)arg;
    __atomic_add_fetch(&started, 1, __ATOMIC_RELEASE);
    linuxdrv_sync_wait(start_object.bytes);
    for (i = 0; i < 4000; i++) {
        unsigned long flags = 0;
        if (lock_kind == 0) linuxdrv_sync_mutex_lock(mutex_object.bytes);
        else if (lock_kind == 1) linuxdrv_sync_spin_lock(&spin_word);
        else flags = linuxdrv_sync_spin_lock_irqsave(&spin_word);
        counter++;
        if (lock_kind == 0) linuxdrv_sync_mutex_unlock(mutex_object.bytes);
        else if (lock_kind == 1) linuxdrv_sync_spin_unlock(&spin_word);
        else linuxdrv_sync_spin_unlock_irqrestore(&spin_word, flags);
    }
    return NULL;
}
static void contention_test(void)
{
    pthread_t workers[8];
    unsigned i;
    linuxdrv_sync_mutex_init(mutex_object.bytes, "counter", NULL);
    for (lock_kind = 0; lock_kind < 3; lock_kind++) {
        init_completion(start_object.bytes);
        started = 0; spin_word = 0; counter = 0;
        for (i = 0; i < 8; i++) assert(pthread_create(&workers[i], NULL, counter_worker, NULL) == 0);
        wait_for_count(&started, 8);
        linuxdrv_sync_complete_all(start_object.bytes);
        for (i = 0; i < 8; i++) assert(pthread_join(workers[i], NULL) == 0);
        assert(counter == 32000 && spin_word == 0);
        assert(linuxdrv_sync_quiescent());
    }
}
struct waiter { void *object; uint32_t started, finished; unsigned long result; };
static void *waiter_worker(void *arg)
{
    struct waiter *w = arg;
    __atomic_store_n(&w->started, 1, __ATOMIC_RELEASE);
    w->result = linuxdrv_sync_wait_timeout(w->object, LDRV_ABI_HZ * 2);
    __atomic_store_n(&w->finished, 1, __ATOMIC_RELEASE);
    return NULL;
}
static void completion_tests(void)
{
    union object object;
    uint64_t begin, elapsed;
    unsigned i;
    pthread_t threads[8];
    struct waiter waiters[8];
    init_completion(object.bytes);
    assert(!linuxdrv_sync_try_wait(object.bytes));
    assert(!linuxdrv_sync_wait_timeout(object.bytes, 0));
    linuxdrv_sync_complete(object.bytes);
    linuxdrv_sync_complete(object.bytes);
    assert(linuxdrv_sync_wait_timeout(object.bytes, 10) == 10);
    assert(linuxdrv_sync_wait_timeout(object.bytes, 0) == 1);
    assert(!linuxdrv_sync_try_wait(object.bytes));
    begin = now_ns();
    assert(!linuxdrv_sync_wait_timeout(object.bytes, 2));
    elapsed = now_ns() - begin;
    assert(elapsed >= 6000000 && elapsed < 2000000000ULL);
    memset(waiters, 0, sizeof(waiters));
    for (i = 0; i < 8; i++) {
        waiters[i].object = object.bytes;
        assert(pthread_create(&threads[i], NULL, waiter_worker, &waiters[i]) == 0);
        wait_for_count(&waiters[i].started, 1);
    }
    linuxdrv_sync_complete_all(object.bytes);
    for (i = 0; i < 8; i++) {
        assert(pthread_join(threads[i], NULL) == 0);
        assert(waiters[i].result > 0 && waiters[i].result <= LDRV_ABI_HZ * 2);
    }
    assert(linuxdrv_sync_try_wait(object.bytes));
    assert(linuxdrv_sync_try_wait(object.bytes));
    /* Linux reinit_completion only resets done, not an out-of-band count. */
    __atomic_store_n((uint32_t *)object.bytes, 0, __ATOMIC_RELEASE);
    assert(!linuxdrv_sync_try_wait(object.bytes));
}
static void colliding_channels_test(void)
{
    _Alignas(8) unsigned char objects[544];
    struct waiter a = { .object = objects }, b = { .object = objects + 512 };
    pthread_t ta, tb;
    init_completion(a.object); init_completion(b.object);
    assert(pthread_create(&ta, NULL, waiter_worker, &a) == 0);
    assert(pthread_create(&tb, NULL, waiter_worker, &b) == 0);
    wait_for_count(&a.started, 1); wait_for_count(&b.started, 1);
    pause_ns(10000000);
    linuxdrv_sync_complete(b.object);
    wait_for_count(&b.finished, 1);
    assert(!__atomic_load_n(&a.finished, __ATOMIC_ACQUIRE));
    linuxdrv_sync_complete(a.object);
    assert(pthread_join(ta, NULL) == 0 && pthread_join(tb, NULL) == 0);
    assert(a.result && b.result);
}
static void busy_test(void)
{
    union object object;
    struct waiter w = { .object = object.bytes };
    pthread_t thread;
    uint64_t deadline;
    linuxdrv_sync_mutex_init(mutex_object.bytes, "busy", NULL);
    assert(linuxdrv_sync_mutex_trylock(mutex_object.bytes));
    assert(!linuxdrv_sync_mutex_trylock(mutex_object.bytes));
    assert(linuxdrv_sync_runtime_fini() == -16);
    linuxdrv_sync_mutex_unlock(mutex_object.bytes);
    spin_word = 0; linuxdrv_sync_spin_lock(&spin_word);
    assert(linuxdrv_sync_runtime_fini() == -16);
    linuxdrv_sync_spin_unlock(&spin_word);
    init_completion(object.bytes);
    assert(pthread_create(&thread, NULL, waiter_worker, &w) == 0);
    wait_for_count(&w.started, 1);
    deadline = now_ns() + 1000000000ULL;
    while (linuxdrv_sync_quiescent() && now_ns() < deadline) pause_ns(1000000);
    assert(linuxdrv_sync_runtime_fini() == -16);
    linuxdrv_sync_complete(w.object);
    assert(pthread_join(thread, NULL) == 0 && w.result);
    assert(linuxdrv_sync_quiescent());
}
int main(void)
{
    assert(linuxdrv_sync_runtime_init() == 0);
    contention_test(); completion_tests(); colliding_channels_test(); busy_test();
    assert(linuxdrv_sync_runtime_fini() == 0);
    puts("PASS: contended Linux mutex/spin locks, completion tokens/broadcast/timeout, collision and busy lifetime tests");
    return 0;
}
