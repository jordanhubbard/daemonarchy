/*- SPDX-License-Identifier: BSD-2-Clause
 * Measured Linux 6.12 timers. The foreign hlist's next word links pending
 * timers; its private pprev word holds the callback lease (and remains nonzero
 * exactly while timer_pending() must be true). No allocation in IRQ context,
 * and no Linux timer is cast to a native callout or LinuxKPI timer structure.
 */
#ifndef _KERNEL
#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#endif
#include "../include/linuxdrv_timer.h"
#include "../include/linuxdrv_loader.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/callout.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/time.h>
#else
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#endif

#define A(n) LDRV_ABI_##n
#define NS_PER_SECOND 1000000000ULL
#define TICK_NS (NS_PER_SECOND / A(HZ))
struct timer_running {
    void *object;
    uintptr_t thread;
    struct timer_running *next;
};
struct timer_cancel {
    void *object;
    struct timer_cancel *next;
};
static void *pending, *batch;
static struct timer_running *running;
static struct timer_cancel *cancelling;
static int ready, stopping;
unsigned long linuxdrv_timer_jiffies;
#ifdef _KERNEL
static struct mtx gate;
static struct callout ticker, clock_ticker;
#define REQUIRE(x) KASSERT((x), ("linuxdrv timer invariant: " #x))
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static uintptr_t thread_token(void) { return (uintptr_t)curthread; }
static void wake(void *p) { wakeup(p); }
static void wait(void *p) { (void)msleep_spin(p, &gate, "ldrvtimer", 0); }
#else
static pthread_mutex_t gate;
static pthread_cond_t condition;
static pthread_t ticker, clock_ticker;
#define REQUIRE(x) assert(x)
static void lock(void) { REQUIRE(pthread_mutex_lock(&gate) == 0); }
static void unlock(void) { REQUIRE(pthread_mutex_unlock(&gate) == 0); }
static uintptr_t thread_token(void) { static _Thread_local unsigned token; return (uintptr_t)&token; }
static void wake(void *p) { (void)p; REQUIRE(pthread_cond_broadcast(&condition) == 0); }
static void wait(void *p) { (void)p; REQUIRE(pthread_cond_wait(&condition, &gate) == 0); }
#endif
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
static unsigned long update_clock(void)
{
    unsigned long now = (unsigned long)(now_ns() / TICK_NS);
    __atomic_store_n(&linuxdrv_timer_jiffies, now, __ATOMIC_RELEASE);
    return now;
}
unsigned long linuxdrv_timer_now(void)
{
    unsigned long now;
    REQUIRE(ready);
    lock(); now = update_clock(); unlock();
    return now;
}
static void *pointer(const void *object, unsigned offset)
{
    void *p;
    memcpy(&p, (const char *)object + offset, sizeof(p));
    return p;
}
static void put_pointer(void *object, unsigned offset, const void *p)
{
    memcpy((char *)object + offset, &p, sizeof(p));
}
static unsigned long expires(const void *object)
{
    unsigned long value;
    memcpy(&value, (const char *)object + A(TIMER_EXPIRES), sizeof(value));
    return value;
}
static struct linuxdrv_callback_ref *remove_pending(void *object)
{
    void **heads[] = { &pending, &batch };
    unsigned i;
    for (i = 0; i < 2; i++) {
        void *current = *heads[i], *previous = NULL;
        struct linuxdrv_callback_ref *ref;
        while (current != NULL && current != object) {
            previous = current;
            current = pointer(current, A(TIMER_ENTRY));
        }
        if (current == NULL) continue;
        if (previous == NULL) *heads[i] = pointer(current, A(TIMER_ENTRY));
        else put_pointer(previous, A(TIMER_ENTRY), pointer(current, A(TIMER_ENTRY)));
        ref = pointer(current, A(TIMER_ENTRY) + sizeof(void *));
        REQUIRE(ref != NULL);
        put_pointer(current, A(TIMER_ENTRY), NULL);
        __atomic_store_n((uintptr_t *)((char *)current + A(TIMER_ENTRY) + sizeof(void *)), 0, __ATOMIC_RELEASE);
        return ref;
    }
    return NULL;
}
static int is_running(void *object, int self)
{
    struct timer_running *r;
    for (r = running; r != NULL; r = r->next)
        if (r->object == object && (!self || r->thread == thread_token())) return 1;
    return 0;
}
static int is_cancelling(void *object)
{
    struct timer_cancel *c;
    for (c = cancelling; c != NULL; c = c->next) if (c->object == object) return 1;
    return 0;
}
void linuxdrv_timer_init(void *object, void *fn, unsigned flags, const char *name, void *key)
{
    void *p;
    (void)name; (void)key;
    REQUIRE(ready && object != NULL);
    lock();
    for (p = pending; p != NULL; p = pointer(p, A(TIMER_ENTRY))) REQUIRE(p != object);
    for (p = batch; p != NULL; p = pointer(p, A(TIMER_ENTRY))) REQUIRE(p != object);
    REQUIRE(!is_running(object, 0) && !is_cancelling(object));
    memset(object, 0, A(TIMER_SIZE));
    /* This measured T2 profile uses flags=0. CPU-pinned and deferrable timers
     * need their own scheduling qualification; never silently claim them. */
    REQUIRE(flags == 0);
    put_pointer(object, A(TIMER_FN), fn);
    memcpy((char *)object + A(TIMER_FLAGS), &flags, sizeof(flags));
    unlock();
}
int linuxdrv_timer_mod(void *object, unsigned long deadline)
{
    struct linuxdrv_callback_ref *ref, *old;
    void *fn;
    uint32_t armed;
    int was_pending;
    REQUIRE(ready && object != NULL);
    lock();
    fn = pointer(object, A(TIMER_FN));
    if (stopping || is_cancelling(object) || fn == NULL ||
        linuxdrv_callback_acquire(fn, &ref) != 0) { unlock(); return 0; }
    armed = (uint32_t)update_clock();
    old = remove_pending(object);
    was_pending = old != NULL;
    linuxdrv_callback_release(old);
    memcpy((char *)object + A(TIMER_EXPIRES), &deadline, sizeof(deadline));
    /* flags is core-private scheduling state after initialization. This profile
     * accepts flags=0; remember the arm tick so even a past expiry waits for a
     * subsequent tick, while the public expires word retains its exact value. */
    memcpy((char *)object + A(TIMER_FLAGS), &armed, sizeof(armed));
    put_pointer(object, A(TIMER_ENTRY), pending);
    __atomic_store_n((uintptr_t *)((char *)object + A(TIMER_ENTRY) + sizeof(void *)), (uintptr_t)ref, __ATOMIC_RELEASE);
    pending = object;
    wake(&ticker);
    unlock();
    return was_pending;
}
int linuxdrv_timer_delete(void *object)
{
    struct linuxdrv_callback_ref *ref;
    REQUIRE(ready);
    lock(); ref = remove_pending(object); linuxdrv_callback_release(ref); unlock();
    return ref != NULL;
}
static int delete_sync(void *object, int shutdown)
{
    struct timer_cancel cancel, **link;
    struct linuxdrv_callback_ref *ref;
    int removed = 0;
    REQUIRE(ready);
    lock();
    /* Linux forbids synchronously waiting for one's own callback. */
    REQUIRE(!is_running(object, 1));
    cancel.object = object; cancel.next = cancelling; cancelling = &cancel;
    for (;;) {
        ref = remove_pending(object);
        if (ref != NULL) removed = 1;
        linuxdrv_callback_release(ref);
        if (!is_running(object, 0)) break;
        wait(object);
    }
    if (shutdown) put_pointer(object, A(TIMER_FN), NULL);
    for (link = &cancelling; *link != &cancel; link = &(*link)->next) {}
    *link = cancel.next;
    unlock();
    return removed;
}
int linuxdrv_timer_delete_sync(void *object) { return delete_sync(object, 0); }
int linuxdrv_timer_shutdown_sync(void *object) { return delete_sync(object, 1); }
static void process_tick(void)
{
    void *object;
    unsigned long now;
    lock();
    now = update_clock();
    REQUIRE(batch == NULL);
    batch = pending; pending = NULL;
    for (;;) {
        struct timer_running r;
        struct linuxdrv_callback_ref *ref;
        void *fn;
        uint32_t armed;
        object = batch;
        if (object == NULL) break;
        memcpy(&armed, (char *)object + A(TIMER_FLAGS), sizeof(armed));
        if (stopping || (long)(expires(object) - now) > 0 || (uint32_t)now == armed) {
            batch = pointer(object, A(TIMER_ENTRY));
            put_pointer(object, A(TIMER_ENTRY), pending);
            pending = object;
            continue;
        }
        fn = pointer(object, A(TIMER_FN));
        ref = remove_pending(object);
        r.object = object; r.thread = thread_token(); r.next = running; running = &r;
        unlock();
        (void)linuxdrv_call1(fn, (uintptr_t)object);
        lock();
        /* A callback may free its timer. Do not access foreign memory here. */
        REQUIRE(running == &r);
        running = r.next;
        linuxdrv_callback_release(ref);
        wake(object);
    }
    unlock();
}
#ifdef _KERNEL
static void clock_tick(void *unused __unused)
{
    lock();
    if (!stopping) {
        (void)update_clock();
        callout_reset_sbt(&clock_ticker, nstosbt(TICK_NS), 0, clock_tick, NULL,
            C_HARDCLOCK | C_DIRECT_EXEC);
    }
    unlock();
}
static void timer_tick(void *unused __unused)
{
    process_tick();
    lock();
    if (!stopping) callout_reset_sbt(&ticker, nstosbt(TICK_NS), 0, timer_tick, NULL, C_HARDCLOCK);
    unlock();
}
#else
static void *timer_tick(void *unused)
{
    uint64_t next = (now_ns() / TICK_NS + 1) * TICK_NS;
    int clock_only = unused != NULL;
    lock();
    for (;;) {
        while (!stopping) {
            uint64_t observed = now_ns();
            struct timespec ts;
            if (observed >= next) break;
            int error;
#ifdef __APPLE__
            uint64_t remaining = next - observed;
            ts.tv_sec = remaining / NS_PER_SECOND; ts.tv_nsec = remaining % NS_PER_SECOND;
            error = pthread_cond_timedwait_relative_np(&condition, &gate, &ts);
#else
            ts.tv_sec = next / NS_PER_SECOND; ts.tv_nsec = next % NS_PER_SECOND;
            error = pthread_cond_timedwait(&condition, &gate, &ts);
#endif
            REQUIRE(error == 0 || error == ETIMEDOUT);
        }
        if (stopping) break;
        if (clock_only) (void)update_clock();
        else {
            unlock();
            process_tick();
            lock();
        }
        next = (now_ns() / TICK_NS + 1) * TICK_NS;
    }
    unlock();
    return NULL;
}
#endif
int linuxdrv_timer_runtime_init(void)
{
    if (ready) return 0;
    pending = NULL; batch = NULL; running = NULL; cancelling = NULL; stopping = 0;
#ifdef _KERNEL
    mtx_init(&gate, "linuxdrv timers", NULL, MTX_SPIN);
    callout_init(&ticker, 1);
    callout_init(&clock_ticker, 1);
#else
    pthread_condattr_t attr;
    REQUIRE(pthread_mutex_init(&gate, NULL) == 0);
    REQUIRE(pthread_condattr_init(&attr) == 0);
#ifndef __APPLE__
    REQUIRE(pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) == 0);
#endif
    REQUIRE(pthread_cond_init(&condition, &attr) == 0);
    REQUIRE(pthread_condattr_destroy(&attr) == 0);
#endif
    (void)update_clock(); ready = 1;
#ifdef _KERNEL
    callout_reset_sbt(&clock_ticker, nstosbt(TICK_NS), 0, clock_tick, NULL,
        C_HARDCLOCK | C_DIRECT_EXEC);
    callout_reset_sbt(&ticker, nstosbt(TICK_NS), 0, timer_tick, NULL, C_HARDCLOCK);
#else
    REQUIRE(pthread_create(&clock_ticker, NULL, timer_tick, &clock_ticker) == 0);
    REQUIRE(pthread_create(&ticker, NULL, timer_tick, NULL) == 0);
#endif
    return 0;
}
int linuxdrv_timer_quiescent(void)
{
    int idle;
    if (!ready) return 1;
    lock(); idle = pending == NULL && batch == NULL && running == NULL && cancelling == NULL; unlock();
    return idle;
}
int linuxdrv_timer_runtime_fini(void)
{
    if (!ready) return 0;
    lock();
    if (pending != NULL || batch != NULL || running != NULL || cancelling != NULL) { unlock(); return -16; }
    stopping = 1; wake(&ticker); unlock();
#ifdef _KERNEL
    callout_drain(&ticker);
    callout_drain(&clock_ticker);
    mtx_destroy(&gate);
#else
    REQUIRE(pthread_join(ticker, NULL) == 0);
    REQUIRE(pthread_join(clock_ticker, NULL) == 0);
    REQUIRE(pthread_cond_destroy(&condition) == 0);
    REQUIRE(pthread_mutex_destroy(&gate) == 0);
#endif
    ready = 0;
    return 0;
}
