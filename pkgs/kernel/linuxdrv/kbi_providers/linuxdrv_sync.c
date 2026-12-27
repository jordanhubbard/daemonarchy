/*- SPDX-License-Identifier: BSD-2-Clause
 * Linux 6.12.6 T2 synchronization. Linux words stay in the foreign object;
 * native hashed gates close the sleep/wakeup race without allocating in IRQs.
 * None of the Linux lock structures is reinterpreted as a native lock.
 */
#ifndef _KERNEL
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#endif
#include "../include/linuxdrv_sync.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/time.h>
#include <machine/cpufunc.h>
#else
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#endif

#define GATES 64U
#define DONE_ALL 0xffffffffU
#define NS_PER_SECOND 1000000000ULL
static unsigned ready, operations, held_mutexes, held_spins;
#ifdef _KERNEL
static struct mtx sleep_gates[GATES], completion_gates[GATES];
#define REQUIRE(x) KASSERT((x), ("linuxdrv synchronization invariant: " #x))
#else
struct host_gate { pthread_mutex_t mutex; pthread_cond_t condition; };
static struct host_gate sleep_gates[GATES], completion_gates[GATES];
static pthread_once_t once = PTHREAD_ONCE_INIT;
#define REQUIRE(x) assert(x)
#endif
static unsigned bucket(const void *p) { return (unsigned)(((uintptr_t)p >> 3) % GATES); }
static void increment(unsigned *v) { (void)__atomic_add_fetch(v, 1, __ATOMIC_ACQ_REL); }
static void decrement(unsigned *v) { (void)__atomic_sub_fetch(v, 1, __ATOMIC_ACQ_REL); }
static void begin(void) { REQUIRE(__atomic_load_n(&ready, __ATOMIC_ACQUIRE)); increment(&operations); }
static void end(void) { decrement(&operations); }
static uint64_t now_ns(void)
{
    struct timespec ts;
#ifdef _KERNEL
    nanouptime(&ts);
#else
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
#endif
    return (uint64_t)ts.tv_sec * NS_PER_SECOND + (uint64_t)ts.tv_nsec;
}
#ifndef _KERNEL
static void host_init(void)
{
    unsigned i;
    pthread_condattr_t attr;
    REQUIRE(pthread_condattr_init(&attr) == 0);
#ifndef __APPLE__
    REQUIRE(pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) == 0);
#endif
    for (i = 0; i < GATES; i++) {
        REQUIRE(pthread_mutex_init(&sleep_gates[i].mutex, NULL) == 0);
        REQUIRE(pthread_mutex_init(&completion_gates[i].mutex, NULL) == 0);
        REQUIRE(pthread_cond_init(&sleep_gates[i].condition, &attr) == 0);
        REQUIRE(pthread_cond_init(&completion_gates[i].condition, &attr) == 0);
    }
    REQUIRE(pthread_condattr_destroy(&attr) == 0);
    __atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
}
#endif
int linuxdrv_sync_runtime_init(void)
{
#ifdef _KERNEL
    unsigned i;
    if (ready) return 0;
    for (i = 0; i < GATES; i++) {
        mtx_init(&sleep_gates[i], "linuxdrv mutex wait", NULL, MTX_DEF);
        mtx_init(&completion_gates[i], "linuxdrv completion", NULL, MTX_SPIN);
    }
    __atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
    return 0;
#else
    return pthread_once(&once, host_init) == 0 ? 0 : -12;
#endif
}
int linuxdrv_sync_quiescent(void)
{
    return __atomic_load_n(&operations, __ATOMIC_ACQUIRE) == 0 &&
        __atomic_load_n(&held_mutexes, __ATOMIC_ACQUIRE) == 0 &&
        __atomic_load_n(&held_spins, __ATOMIC_ACQUIRE) == 0;
}
int linuxdrv_sync_runtime_fini(void)
{
    if (!linuxdrv_sync_quiescent()) return -16;
#ifdef _KERNEL
    if (ready) {
        unsigned i;
        for (i = 0; i < GATES; i++) {
            mtx_destroy(&sleep_gates[i]);
            mtx_destroy(&completion_gates[i]);
        }
        __atomic_store_n(&ready, 0, __ATOMIC_RELEASE);
    }
#endif
    /* Host gates live for the process lifetime; pthread_once stays valid. */
    return 0;
}
static uintptr_t thread_token(void)
{
#ifdef _KERNEL
    return (uintptr_t)curthread;
#else
    static _Thread_local uint64_t anchor;
    return (uintptr_t)&anchor;
#endif
}
void linuxdrv_sync_mutex_init(void *object, const char *name, void *key)
{
    uintptr_t list = (uintptr_t)object + LDRV_ABI_MUTEX_WAIT_LIST;
    (void)name; (void)key;
    begin();
    memset(object, 0, LDRV_ABI_MUTEX_SIZE);
    memcpy((char *)object + LDRV_ABI_MUTEX_WAIT_LIST, &list, sizeof(list));
    memcpy((char *)object + LDRV_ABI_MUTEX_WAIT_LIST + sizeof(list), &list, sizeof(list));
    end();
}
int linuxdrv_sync_mutex_trylock(void *object)
{
    uint64_t empty = 0;
    int locked;
    begin();
    locked = __atomic_compare_exchange_n((uint64_t *)object, &empty,
        thread_token(), 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
    if (locked) increment(&held_mutexes);
    end();
    return locked;
}
void linuxdrv_sync_mutex_lock(void *object)
{
    unsigned b = bucket(object);
    uint64_t empty;
    begin();
#ifdef _KERNEL
    mtx_lock(&sleep_gates[b]);
#else
    REQUIRE(pthread_mutex_lock(&sleep_gates[b].mutex) == 0);
#endif
    for (;;) {
        empty = 0;
        if (__atomic_compare_exchange_n((uint64_t *)object, &empty,
            thread_token(), 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) break;
#ifdef _KERNEL
        (void)msleep(object, &sleep_gates[b], PZERO, "ldrvmtx", 0);
#else
        REQUIRE(pthread_cond_wait(&sleep_gates[b].condition, &sleep_gates[b].mutex) == 0);
#endif
    }
    increment(&held_mutexes);
#ifdef _KERNEL
    mtx_unlock(&sleep_gates[b]);
#else
    REQUIRE(pthread_mutex_unlock(&sleep_gates[b].mutex) == 0);
#endif
    end();
}
void linuxdrv_sync_mutex_unlock(void *object)
{
    unsigned b = bucket(object);
    begin();
#ifdef _KERNEL
    mtx_lock(&sleep_gates[b]);
#else
    REQUIRE(pthread_mutex_lock(&sleep_gates[b].mutex) == 0);
#endif
    REQUIRE(__atomic_load_n((uint64_t *)object, __ATOMIC_RELAXED) == thread_token());
    __atomic_store_n((uint64_t *)object, 0, __ATOMIC_RELEASE);
    decrement(&held_mutexes);
#ifdef _KERNEL
    wakeup(object);
    mtx_unlock(&sleep_gates[b]);
#else
    REQUIRE(pthread_cond_broadcast(&sleep_gates[b].condition) == 0);
    REQUIRE(pthread_mutex_unlock(&sleep_gates[b].mutex) == 0);
#endif
    end();
}
void linuxdrv_sync_swait_init(void *object, const char *name, void *key)
{
    uintptr_t list = (uintptr_t)object + LDRV_ABI_SWAIT_LIST;
    (void)name; (void)key;
    begin();
    memset(object, 0, LDRV_ABI_SWAIT_SIZE);
    memcpy((char *)object + LDRV_ABI_SWAIT_LIST, &list, sizeof(list));
    memcpy((char *)object + LDRV_ABI_SWAIT_LIST + sizeof(list), &list, sizeof(list));
    end();
}
static void completion_lock(unsigned b)
{
#ifdef _KERNEL
    mtx_lock_spin(&completion_gates[b]);
#else
    REQUIRE(pthread_mutex_lock(&completion_gates[b].mutex) == 0);
#endif
}
static void completion_unlock(unsigned b)
{
#ifdef _KERNEL
    mtx_unlock_spin(&completion_gates[b]);
#else
    REQUIRE(pthread_mutex_unlock(&completion_gates[b].mutex) == 0);
#endif
}
static void complete(void *object, int all)
{
    unsigned b = bucket(object);
    uint32_t done;
    begin(); completion_lock(b);
    done = __atomic_load_n((uint32_t *)object, __ATOMIC_RELAXED);
    if (all) done = DONE_ALL;
    else if (done != DONE_ALL) done++;
    __atomic_store_n((uint32_t *)object, done, __ATOMIC_RELEASE);
#ifdef _KERNEL
    if (all) wakeup(object); else wakeup_one(object);
#else
    /* A hash bucket may contain unrelated channels: signal could wake only
     * the wrong channel and strand the intended waiter. */
    REQUIRE(pthread_cond_broadcast(&completion_gates[b].condition) == 0);
#endif
    completion_unlock(b); end();
}
void linuxdrv_sync_complete(void *object) { complete(object, 0); }
void linuxdrv_sync_complete_all(void *object) { complete(object, 1); }
static int consume(void *object)
{
    uint32_t done = __atomic_load_n((uint32_t *)object, __ATOMIC_ACQUIRE);
    if (!done) return 0;
    if (done != DONE_ALL) __atomic_store_n((uint32_t *)object, done - 1, __ATOMIC_RELEASE);
    return 1;
}
int linuxdrv_sync_try_wait(void *object)
{
    unsigned b = bucket(object);
    int result;
    begin(); completion_lock(b); result = consume(object);
    completion_unlock(b); end(); return result;
}
unsigned long linuxdrv_sync_wait_timeout(void *object, unsigned long ticks)
{
    unsigned b = bucket(object);
    int infinite = ticks >= (unsigned long)LONG_MAX;
    uint64_t start = now_ns(), duration, deadline, remaining;
    unsigned long result = 0;
    if (ticks / LDRV_ABI_HZ > UINT64_MAX / NS_PER_SECOND) duration = UINT64_MAX;
    else {
        uint64_t whole = (uint64_t)(ticks / LDRV_ABI_HZ) * NS_PER_SECOND;
        uint64_t fraction = (uint64_t)(ticks % LDRV_ABI_HZ) * NS_PER_SECOND / LDRV_ABI_HZ;
        duration = fraction > UINT64_MAX - whole ? UINT64_MAX : whole + fraction;
    }
    deadline = duration > UINT64_MAX - start ? UINT64_MAX : start + duration;
    begin(); completion_lock(b);
    for (;;) {
        uint64_t now = now_ns();
        if (consume(object)) {
            remaining = now < deadline ? deadline - now : 0;
            result = infinite ? ticks : (unsigned long)((remaining / NS_PER_SECOND) * LDRV_ABI_HZ +
                ((remaining % NS_PER_SECOND) * LDRV_ABI_HZ + NS_PER_SECOND - 1) / NS_PER_SECOND);
            if (!result) result = 1;
            break;
        }
        if (!infinite && now >= deadline) break;
        remaining = infinite ? 0 : deadline - now;
        if (remaining > 60 * NS_PER_SECOND) remaining = 60 * NS_PER_SECOND;
#ifdef _KERNEL
        (void)msleep_spin_sbt(object, &completion_gates[b], "ldrvcomp",
            infinite ? 0 : nstosbt(remaining), 0, C_HARDCLOCK);
#else
        int error;
        if (infinite) error = pthread_cond_wait(&completion_gates[b].condition,
            &completion_gates[b].mutex);
        else {
            struct timespec ts;
#ifdef __APPLE__
            ts.tv_sec = remaining / NS_PER_SECOND;
            ts.tv_nsec = remaining % NS_PER_SECOND;
            error = pthread_cond_timedwait_relative_np(&completion_gates[b].condition,
                &completion_gates[b].mutex, &ts);
#else
            uint64_t until = now_ns() + remaining;
            ts.tv_sec = until / NS_PER_SECOND; ts.tv_nsec = until % NS_PER_SECOND;
            error = pthread_cond_timedwait(&completion_gates[b].condition,
                &completion_gates[b].mutex, &ts);
#endif
        }
        REQUIRE(error == 0 || error == ETIMEDOUT);
#endif
    }
    completion_unlock(b); end(); return result;
}
void linuxdrv_sync_wait(void *object) { (void)linuxdrv_sync_wait_timeout(object, LONG_MAX); }
static void spin_acquire(void *object)
{
    uint32_t empty;
    for (;;) {
        empty = 0;
        if (__atomic_compare_exchange_n((uint32_t *)object, &empty, 1, 0,
            __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) break;
#ifdef _KERNEL
        cpu_spinwait();
#else
        sched_yield();
#endif
    }
    increment(&held_spins);
}
void linuxdrv_sync_spin_lock(void *object)
{
    begin();
#ifdef _KERNEL
    critical_enter();
#endif
    spin_acquire(object); end();
}
void linuxdrv_sync_spin_unlock(void *object)
{
    begin(); __atomic_store_n((uint32_t *)object, 0, __ATOMIC_RELEASE);
    decrement(&held_spins);
#ifdef _KERNEL
    critical_exit();
#endif
    end();
}
unsigned long linuxdrv_sync_spin_lock_irqsave(void *object)
{
    unsigned long flags = 0;
    begin();
#ifdef _KERNEL
    flags = intr_disable(); critical_enter();
#endif
    spin_acquire(object); end(); return flags;
}
int linuxdrv_sync_spin_trylock_irqsave(void *object,unsigned long *flags)
{
    uint32_t empty=0;int acquired;
    begin();*flags=0;
#ifdef _KERNEL
    *flags=intr_disable();critical_enter();
#endif
    acquired=__atomic_compare_exchange_n((uint32_t *)object,&empty,1,0,
        __ATOMIC_ACQUIRE,__ATOMIC_RELAXED);
    if(acquired)increment(&held_spins);
#ifdef _KERNEL
    else { intr_restore(*flags);critical_exit(); }
#endif
    end();return acquired;
}
void linuxdrv_sync_spin_unlock_irqrestore(void *object, unsigned long flags)
{
    begin(); __atomic_store_n((uint32_t *)object, 0, __ATOMIC_RELEASE);
    decrement(&held_spins);
#ifdef _KERNEL
    intr_restore(flags); critical_exit();
#else
    (void)flags;
#endif
    end();
}
