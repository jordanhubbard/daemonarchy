/*- SPDX-License-Identifier: BSD-2-Clause
 * Measured monotonic Linux hrtimers over native high-resolution callouts.
 * Reserved native records carry pending/running leases; foreign objects never
 * become native callouts, and NORESTART callbacks may free their own storage.
 */
#ifndef _KERNEL
#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#endif
#include "../include/linuxdrv_core.h"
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
#if defined(__amd64__)
#include <machine/cpufunc.h>
#endif
#define REQUIRE(x) do { if(!(x))panic("linuxdrv hrtimer invariant: " #x); } while(0)
static struct mtx gate;
MTX_SYSINIT(linuxdrv_hrtimer_gate,&gate,"linuxdrv hrtimers",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static void wake(void *p) { wakeup(p); }
static void wait_for(void *p) { (void)msleep_spin(p,&gate,"ldrvhr",0); }
static uintptr_t thread(void) { return (uintptr_t)curthread; }
#else
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define REQUIRE(x) do { if(!(x))abort(); } while(0)
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed;
static pthread_once_t once=PTHREAD_ONCE_INIT;
static pthread_t workers[4];
static void lock(void) { REQUIRE(!pthread_mutex_lock(&gate)); }
static void unlock(void) { REQUIRE(!pthread_mutex_unlock(&gate)); }
static void wake(void *p) { (void)p;REQUIRE(!pthread_cond_broadcast(&changed)); }
static void wait_for(void *p) { (void)p;REQUIRE(!pthread_cond_wait(&changed,&gate)); }
static uintptr_t thread(void) { static _Thread_local unsigned token;return (uintptr_t)&token; }
#endif
#define A(n) LDRV_ABI_##n
#define TIMER_LIMIT 128U
#define NS 1000000000ULL
#define MAX_TIME ((int64_t)0x7fffffffffffffffLL)
struct timer {
    uintptr_t key,runner;
    struct linuxdrv_callback_ref *lease;
    void *function;
    int64_t soft;
    unsigned pending,cancellers;
#ifdef _KERNEL
    struct callout callout;
#endif
};
static struct timer timers[TIMER_LIMIT];
static const uintptr_t monotonic_base;
static unsigned ready,operations,rejections;
static int stopping;
static int64_t now_ns(void)
{
    struct timespec t;
#ifdef _KERNEL
    nanouptime(&t);
#else
    REQUIRE(!clock_gettime(CLOCK_MONOTONIC,&t));
#endif
    return (int64_t)t.tv_sec*(int64_t)NS+(int64_t)t.tv_nsec;
}
int64_t linuxdrv_hrtimer_now(void) { return now_ns(); }
static int atomic_context(void)
{
#ifdef _KERNEL
    if(curthread->td_critnest || curthread->td_intr_nesting_level)return 1;
#if defined(__amd64__)
    if(!(read_rflags()&0x200))return 1;
#endif
#endif
    return 0;
}
static uintptr_t pointer(void *o,unsigned off)
{ return __atomic_load_n((uintptr_t *)((char *)o+off),__ATOMIC_ACQUIRE); }
static int64_t value(void *o,unsigned off)
{ return __atomic_load_n((int64_t *)((char *)o+off),__ATOMIC_ACQUIRE); }
static void state(void *o,unsigned char n)
{ __atomic_store_n((unsigned char *)o+A(HRTIMER_STATE),n,__ATOMIC_RELEASE); }
static int valid(void *o)
{ return o && !((uintptr_t)o&7) && pointer(o,A(HRTIMER_BASE))==(uintptr_t)&monotonic_base; }
static struct timer *find(void *o)
{ unsigned i;for(i=0;i<TIMER_LIMIT;i++)if(timers[i].key==(uintptr_t)o)return &timers[i];return NULL; }
static void release_slot(struct timer *t)
{
    if(!t->pending && !t->runner && !t->cancellers) {
        REQUIRE(!t->lease);t->key=0;t->function=NULL;t->soft=0;
    }
}
static void fire(void *);
static void arm_native(struct timer *t)
{
#ifdef _KERNEL
    int64_t now=now_ns(),delta=t->soft>now ? t->soft-now : 1;
    /* Recheck very distant deadlines in bounded chunks; never overflow sbintime
     * or fire early merely because Linux ktime has a larger time horizon. */
    if(delta<1)delta=1;
    if(delta>(int64_t)(86400*NS))delta=(int64_t)(86400*NS);
    sbintime_t when=sbinuptime(),step=nstosbt((uint64_t)delta);
    when=when>SBT_MAX-step ? SBT_MAX : when+step;
    /* An absolute callout preserves explicit zero precision and avoids the
     * native relative-callout hardclock threshold/default coalescing policy. */
    callout_reset_sbt(&t->callout,when,0,fire,t,C_DIRECT_EXEC|C_ABSOLUTE);
#else
    wake(t);
#endif
}
static void stop_native(struct timer *t)
{
#ifdef _KERNEL
    (void)callout_stop(&t->callout);
#else
    wake(t);
#endif
}
static int drop_pending(struct timer *t)
{
    struct linuxdrv_callback_ref *lease;
    if(!t->pending)return 0;
    state((void *)t->key,0);t->pending=0;lease=t->lease;t->lease=NULL;
    linuxdrv_callback_release(lease);stop_native(t);return 1;
}
static int invoke(void *fn,void *object)
{
    int result;
#ifdef _KERNEL
#if defined(__amd64__)
    register_t flags;
#endif
    critical_enter();
#if defined(__amd64__)
    flags=intr_disable();
#endif
#endif
    result=(int)(int32_t)linuxdrv_call1(fn,(uintptr_t)object);
#ifdef _KERNEL
#if defined(__amd64__)
    intr_restore(flags);
#endif
    critical_exit();
#endif
    return result;
}
/* Enter with gate held, return with gate held. */
static void execute(struct timer *t)
{
    struct linuxdrv_callback_ref *lease;
    void *object,*fn;
    int restart;
    REQUIRE(t->pending && !t->runner);
    object=(void *)t->key;fn=t->function;lease=t->lease;
    t->pending=0;t->lease=NULL;t->runner=thread();state(object,0);operations++;
    unlock();restart=invoke(fn,object);lock();
    REQUIRE(restart==0 || restart==1);
    if(restart && !t->cancellers) {
        /* RESTART promises that storage remains live and the callback moved
         * its expiry. A NORESTART callback is never dereferenced here. */
        REQUIRE(!t->pending && valid(object) && pointer(object,A(HRTIMER_FN))==(uintptr_t)fn);
        t->soft=value(object,A(HRTIMER_SOFT));
        REQUIRE(value(object,A(HRTIMER_EXPIRES))>=t->soft);
        t->pending=1;t->lease=lease;lease=NULL;state(object,1);
    }
    t->runner=0;
    if(t->pending && !t->cancellers)arm_native(t);
    release_slot(t);wake(t);unlock();linuxdrv_callback_release(lease);lock();operations--;
}
static void fire(void *argument)
{
    struct timer *t=argument;
    lock();
    if(ready && t->pending && !t->runner) {
        if(t->cancellers)(void)drop_pending(t);
        else if(t->soft>now_ns())arm_native(t);
        else execute(t);
    }
    unlock();
}
#ifndef _KERNEL
static void host_init(void)
{
    pthread_condattr_t attr;
    REQUIRE(!pthread_condattr_init(&attr));
#ifndef __APPLE__
    REQUIRE(!pthread_condattr_setclock(&attr,CLOCK_MONOTONIC));
#endif
    REQUIRE(!pthread_cond_init(&changed,&attr));REQUIRE(!pthread_condattr_destroy(&attr));
}
static void *worker(void *argument)
{
    unsigned i;(void)argument;lock();
    while(!stopping) {
        struct timer *next=NULL;
        for(i=0;i<TIMER_LIMIT;i++)if(timers[i].pending && !timers[i].runner &&
            (!next || timers[i].soft<next->soft))next=&timers[i];
        if(!next)wait_for(&timers);
        else if(next->soft<=now_ns()) { unlock();fire(next);lock(); }
        else {
            int error;struct timespec deadline;int64_t ns=next->soft;
#ifdef __APPLE__
            ns-=now_ns();if(ns<1)ns=1;
#endif
            deadline.tv_sec=(time_t)(ns/(int64_t)NS);deadline.tv_nsec=(long)(ns%(int64_t)NS);
#ifdef __APPLE__
            error=pthread_cond_timedwait_relative_np(&changed,&gate,&deadline);
#else
            error=pthread_cond_timedwait(&changed,&gate,&deadline);
#endif
            REQUIRE(!error || error==ETIMEDOUT);
        }
    }
    unlock();return NULL;
}
#endif
int linuxdrv_hrtimer_runtime_init(void)
{
    unsigned i;
#ifndef _KERNEL
    if(pthread_once(&once,host_init))return -12;
#endif
    lock();if(ready) { unlock();return 0; }
    REQUIRE(!operations);
    for(i=0;i<TIMER_LIMIT;i++)REQUIRE(!timers[i].key);
    stopping=0;ready=1;
#ifdef _KERNEL
    for(i=0;i<TIMER_LIMIT;i++)callout_init(&timers[i].callout,1);
#else
    for(i=0;i<4;i++)REQUIRE(!pthread_create(&workers[i],NULL,worker,NULL));
#endif
    unlock();return 0;
}
static int busy(void)
{ unsigned i;if(operations)return 1;for(i=0;i<TIMER_LIMIT;i++)if(timers[i].key)return 1;return 0; }
int linuxdrv_hrtimer_quiescent(void) { int q;lock();q=!busy();unlock();return q; }
unsigned linuxdrv_hrtimer_count(void)
{ unsigned i,n=0;lock();for(i=0;i<TIMER_LIMIT;i++)if(timers[i].key)n++;unlock();return n; }
unsigned linuxdrv_hrtimer_cancellers(void *object)
{ struct timer *t;unsigned n=0;lock();t=object ? find(object) : NULL;if(t)n=t->cancellers;unlock();return n; }
unsigned linuxdrv_hrtimer_rejections(void) { unsigned n;lock();n=rejections;unlock();return n; }
int linuxdrv_hrtimer_runtime_fini(void)
{
    unsigned i;lock();
    if(busy()) { unlock();return -16; }
    if(!ready) { unlock();return 0; }
    ready=0;stopping=1;wake(&timers);unlock();
#ifdef _KERNEL
    for(i=0;i<TIMER_LIMIT;i++)callout_drain(&timers[i].callout);
#else
    for(i=0;i<4;i++)REQUIRE(!pthread_join(workers[i],NULL));
#endif
    return 0;
}
int linuxdrv_hrtimer_init_checked(void *object,int clock,int mode)
{
    int error=0;
    if(!object || ((uintptr_t)object&7) || clock!=1 || (mode!=0 && mode!=1))return -22;
    lock();
    if(!ready)error=-22;
    else if(find(object))error=-16;
    else {
        memset(object,0,A(HRTIMER_SIZE));
        __atomic_store_n((uintptr_t *)((char *)object+A(HRTIMER_BASE)),(uintptr_t)&monotonic_base,__ATOMIC_RELEASE);
    }
    if(error)rejections++;unlock();return error;
}
void linuxdrv_hrtimer_init(void *object,int clock,int mode)
{ REQUIRE(!linuxdrv_hrtimer_init_checked(object,clock,mode)); }
static int64_t add_time(int64_t a,int64_t b)
{ int64_t result;if(__builtin_add_overflow(a,b,&result))return b>0 ? MAX_TIME : (-MAX_TIME-1);return result; }
int linuxdrv_hrtimer_start_checked(void *object,int64_t when,uint64_t range,int mode)
{
    struct linuxdrv_callback_ref *lease=NULL;
    struct timer *t;
    void *fn;
    int error;
    unsigned i;
    int64_t soft,hard;
    lock();
    if(!ready || !valid(object) || (mode!=0 && mode!=1)) { rejections++;unlock();return -22; }
    fn=(void *)pointer(object,A(HRTIMER_FN));
    error=fn ? linuxdrv_callback_acquire(fn,&lease) : -22;
    /* Only registered foreign executable callbacks are accepted. */
    if(error) { rejections++;unlock();return error; }
    t=find(object);
    if(!t)for(i=0;i<TIMER_LIMIT;i++)if(!timers[i].key) { t=&timers[i];break; }
    if(!t) { rejections++;unlock();linuxdrv_callback_release(lease);return -12; }
    soft=mode==1 ? add_time(now_ns(),when) : when;
    hard=range>(uint64_t)MAX_TIME ? MAX_TIME : add_time(soft,(int64_t)range);
    (void)drop_pending(t);t->key=(uintptr_t)object;t->function=fn;t->soft=soft;t->lease=lease;t->pending=1;
    __atomic_store_n((int64_t *)((char *)object+A(HRTIMER_SOFT)),soft,__ATOMIC_RELEASE);
    __atomic_store_n((int64_t *)((char *)object+A(HRTIMER_EXPIRES)),hard,__ATOMIC_RELEASE);
    state(object,1);arm_native(t);unlock();return 0;
}
void linuxdrv_hrtimer_start(void *object,int64_t when,uint64_t range,int mode)
{ REQUIRE(!linuxdrv_hrtimer_start_checked(object,when,range,mode)); }
int linuxdrv_hrtimer_cancel_checked(void *object)
{
    struct timer *t;int active=0;
    if(!object || atomic_context())return -22;
    lock();t=find(object);
    if(!ready) { unlock();return -22; }
    if(!t) { unlock();return 0; }
    if(t->runner==thread()) { unlock();return -35; }
    t->cancellers++;operations++;
    for(;;) {
        active|=drop_pending(t);
        if(!t->runner)break;
        wait_for(t);
    }
    t->cancellers--;release_slot(t);operations--;unlock();return active;
}
int linuxdrv_hrtimer_cancel(void *object)
{ int result=linuxdrv_hrtimer_cancel_checked(object);REQUIRE(result>=0);return result; }
