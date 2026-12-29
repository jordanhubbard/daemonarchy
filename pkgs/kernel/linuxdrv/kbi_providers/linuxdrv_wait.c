/*- SPDX-License-Identifier: BSD-2-Clause
 * Prepared Linux waits over native sleep channels. The foreign list remains
 * visible to inline waitqueue_active(), while native records carry state and
 * code leases. No Linux task_struct is cast to a FreeBSD thread.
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
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/priority.h>
#include <sys/time.h>
#if defined(__amd64__)
#include <machine/cpufunc.h>
#endif
static struct mtx gate;
MTX_SYSINIT(linuxdrv_wait_gate,&gate,"linuxdrv waits",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
#else
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t condition;
static pthread_once_t once=PTHREAD_ONCE_INIT;
#define CHECK(x) do { if(!(x))abort(); } while(0)
static void lock(void) { CHECK(!pthread_mutex_lock(&gate)); }
static void unlock(void) { CHECK(!pthread_mutex_unlock(&gate)); }
#endif
#define A(n) LDRV_ABI_##n
#define WAIT_SLOTS 1024U
#define NS 1000000000ULL
#define TICK_NS (NS/A(HZ))
_Static_assert(NS%A(HZ)==0,"integral profile tick");
struct wait_slot {
    void *entry,*head;
    uintptr_t thread;
    struct linuxdrv_callback_ref *lease;
    struct wait_slot *previous,*next;
    unsigned state;
    int queued;
};
static struct wait_slot slots[WAIT_SLOTS],*first,*last;
static unsigned ready,records,operations,sleepers,rejections;
static void *ptr(const void *p,size_t offset)
{ return (void *)__atomic_load_n((const uintptr_t *)((const char *)p+offset),__ATOMIC_ACQUIRE); }
static void store(void *p,size_t offset,const void *value)
{ __atomic_store_n((uintptr_t *)((char *)p+offset),(uintptr_t)value,__ATOMIC_RELEASE); }
static uintptr_t current(void)
{
#ifdef _KERNEL
    return (uintptr_t)curthread;
#else
    static _Thread_local unsigned anchor;
    return (uintptr_t)&anchor;
#endif
}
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
static uint64_t now_ns(void)
{
    struct timespec t;
#ifdef _KERNEL
    nanouptime(&t);
#else
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
#endif
    return (uint64_t)t.tv_sec*NS+(uint64_t)t.tv_nsec;
}
#ifndef _KERNEL
static void host_init(void)
{
    pthread_condattr_t attr;
    CHECK(!pthread_condattr_init(&attr));
#ifndef __APPLE__
    CHECK(!pthread_condattr_setclock(&attr,CLOCK_MONOTONIC));
#endif
    CHECK(!pthread_cond_init(&condition,&attr));
    CHECK(!pthread_condattr_destroy(&attr));
}
#endif
int linuxdrv_wait_runtime_init(void)
{
#ifndef _KERNEL
    if(pthread_once(&once,host_init))return -12;
#endif
    lock();ready=1;unlock();return 0;
}
int linuxdrv_wait_quiescent(void)
{ int q;lock();q=!records && !operations && !sleepers;unlock();return q; }
int linuxdrv_wait_runtime_fini(void)
{
    int error=0;
    lock();if(records || operations || sleepers)error=-16;else ready=0;unlock();return error;
}
unsigned linuxdrv_wait_count(void) { unsigned n;lock();n=records;unlock();return n; }
unsigned linuxdrv_wait_sleepers(void) { unsigned n;lock();n=sleepers;unlock();return n; }
unsigned linuxdrv_wait_rejections(void) { unsigned n;lock();n=rejections;unlock();return n; }
static struct wait_slot *find_entry(void *entry)
{ unsigned i;for(i=0;i<WAIT_SLOTS;i++)if(slots[i].entry==entry)return &slots[i];return NULL; }
static struct wait_slot *find_thread(uintptr_t thread)
{ unsigned i;for(i=0;i<WAIT_SLOTS;i++)if(slots[i].entry && slots[i].thread==thread)return &slots[i];return NULL; }
static void list_init(void *node) { store(node,0,node);store(node,8,node); }
static void *node(struct wait_slot *w) { return (char *)w->entry+A(WAIT_ENTRY_LIST); }
static void unlink_slot(struct wait_slot *w)
{
    void *n,*prev,*next;
    if(!w->queued)return;
    n=node(w);next=ptr(n,0);prev=ptr(n,8);
    store(prev,0,next);store(next,8,prev);list_init(n);
    if(w->previous)w->previous->next=w->next;else first=w->next;
    if(w->next)w->next->previous=w->previous;else last=w->previous;
    w->next=w->previous=NULL;w->queued=0;
}
static void link_slot(struct wait_slot *w)
{
    void *head=(char *)w->head+A(WAIT_HEAD_LIST),*n=node(w),*prev,*next;
    int exclusive=__atomic_load_n((unsigned *)w->entry,__ATOMIC_RELAXED)&1U;
    if(w->queued)return;
    prev=exclusive ? ptr(head,8) : head;next=exclusive ? head : ptr(head,0);
    store(n,0,next);store(n,8,prev);store(next,8,n);store(prev,0,n);
    if(exclusive) {
        w->previous=last;w->next=NULL;if(last)last->next=w;else first=w;last=w;
    } else {
        w->next=first;w->previous=NULL;if(first)first->previous=w;else last=w;first=w;
    }
    w->queued=1;
}
void linuxdrv_wait_head_init(void *head,const char *name,void *key)
{
    struct wait_slot *w;
    (void)name;(void)key;
    lock();
    if(!ready || !head) { rejections++;unlock();return; }
    for(w=first;w;w=w->next)if(w->head==head) { rejections++;unlock();return; }
    memset(head,0,A(WAIT_HEAD_SIZE));list_init((char *)head+A(WAIT_HEAD_LIST));unlock();
}
void linuxdrv_wait_entry_init(void *entry,int flags)
{
    lock();
    if(!ready || !entry || find_entry(entry)) { rejections++;unlock();return; }
    memset(entry,0,A(WAIT_ENTRY_SIZE));
    if(flags&~1)rejections++;
    else {
        __atomic_store_n((unsigned *)entry,(unsigned)flags,__ATOMIC_RELAXED);
        store(entry,A(WAIT_ENTRY_PRIVATE),(void *)current());
        store(entry,A(WAIT_ENTRY_FUNC),(void *)(uintptr_t)linuxdrv_wait_autoremove);
    }
    list_init((char *)entry+A(WAIT_ENTRY_LIST));unlock();
}
/* Removal transfers the lease to the caller, which drops it outside gate. */
static struct linuxdrv_callback_ref *retire(struct wait_slot *w)
{
    struct linuxdrv_callback_ref *lease=w->lease;
    unlink_slot(w);memset(w,0,sizeof(*w));records--;return lease;
}
static void put_lease(struct linuxdrv_callback_ref *lease)
{
    linuxdrv_callback_release(lease);
    lock();operations--;unlock();
}
long linuxdrv_wait_prepare_for(const void *site,void *head,void *entry,int state)
{
    struct wait_slot *w;
    struct linuxdrv_callback_ref *lease=NULL;
    uintptr_t thread=current();
    unsigned i;
    int error;
    lock();
    if(!ready || !head || !entry || state!=2 ||
        ptr(entry,A(WAIT_ENTRY_PRIVATE))!=(void *)thread ||
        ptr(entry,A(WAIT_ENTRY_FUNC))!=(void *)(uintptr_t)linuxdrv_wait_autoremove ||
        (__atomic_load_n((unsigned *)entry,__ATOMIC_RELAXED)&~1U) ||
        !ptr(head,A(WAIT_HEAD_LIST)) || !ptr(head,A(WAIT_HEAD_LIST)+8)) {
        rejections++;unlock();return -22;
    }
    w=find_entry(entry);
    if(w && (w->thread!=thread || w->head!=head)) { rejections++;unlock();return -22; }
    if(!w && find_thread(thread)) { rejections++;unlock();return -16; }
    if(!w) {
        operations++;unlock();error=linuxdrv_callback_acquire(site,&lease);lock();
        if(error && error!=LINUXDRV_ERR_NOENT) {
            rejections++;unlock();put_lease(lease);return error;
        }
        for(i=0;i<WAIT_SLOTS && slots[i].entry;i++){}
        if(i==WAIT_SLOTS || find_entry(entry) || find_thread(thread) ||
            ptr(entry,A(WAIT_ENTRY_PRIVATE))!=(void *)thread ||
            ptr(entry,A(WAIT_ENTRY_FUNC))!=(void *)(uintptr_t)linuxdrv_wait_autoremove) {
            rejections++;unlock();put_lease(lease);return -12;
        }
        w=&slots[i];w->entry=entry;w->head=head;w->thread=thread;w->lease=lease;
        records++;operations--;
    }
    w->state=(unsigned)state;link_slot(w);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);unlock();return 0;
}
__attribute__((noinline)) long linuxdrv_wait_prepare(void *head,void *entry,int state)
{ return linuxdrv_wait_prepare_for(__builtin_return_address(0),head,entry,state); }
void linuxdrv_wait_finish(void *head,void *entry)
{
    struct wait_slot *w;
    struct linuxdrv_callback_ref *lease;
    lock();w=entry ? find_entry(entry) : NULL;
    if(!ready || !head || !entry || (w && (w->head!=head || w->thread!=current()))) {
        rejections++;unlock();return;
    }
    if(!w) { unlock();return; }
    lease=retire(w);operations++;unlock();put_lease(lease);
}
static int wake_slot(struct wait_slot *w,unsigned mode)
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if(!(w->state&mode))return 0;
    w->state=0;unlink_slot(w);
#ifdef _KERNEL
    wakeup(w);
#else
    CHECK(!pthread_cond_broadcast(&condition));
#endif
    return 1;
}
int linuxdrv_wait_autoremove(void *entry,unsigned mode,int flags,void *key)
{
    struct wait_slot *w;
    int result=0;
    (void)flags;(void)key;
    lock();w=entry ? find_entry(entry) : NULL;
    if(ready && w)result=wake_slot(w,mode);else rejections++;
    unlock();return result;
}
int linuxdrv_wait_wake(void *head,unsigned mode,int exclusive,void *key)
{
    struct wait_slot *w,*next;
    int count=0;
    (void)key;
    lock();
    if(!ready || !head || exclusive<0) { rejections++;unlock();return 0; }
    for(w=first;w;w=next) {
        unsigned flags;
        next=w->next;if(w->head!=head)continue;
        if(ptr(w->entry,A(WAIT_ENTRY_FUNC))!=(void *)(uintptr_t)linuxdrv_wait_autoremove) {
            rejections++;continue;
        }
        flags=__atomic_load_n((unsigned *)w->entry,__ATOMIC_RELAXED);
        if(wake_slot(w,mode) && (flags&1U)) {
            count++;if(exclusive && count==exclusive)break;
        }
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);unlock();return count;
}
static void yield_thread(void)
{
#ifdef _KERNEL
    kern_yield(PRI_UNCHANGED);
#else
    sched_yield();
#endif
}
long linuxdrv_schedule_timeout(long timeout)
{
    struct wait_slot *w;
    uint64_t start,elapsed,ticks,remaining,duration;
    long result=timeout;
    int infinite=timeout==LONG_MAX,atomic=atomic_context();
    lock();
    if(!ready || atomic) { rejections++;unlock();return 0; }
    w=find_thread(current());
    if(timeout<0) { rejections++;timeout=result=0; }
    if(!w) {
        operations++;start=now_ns();unlock();yield_thread();lock();operations--;
        ticks=(now_ns()-start)/TICK_NS;
        result=infinite ? timeout : (ticks>=(uint64_t)timeout ? 0 : timeout-(long)ticks);
        unlock();return result;
    }
    operations++;start=now_ns();
    while(w->state && timeout>0) {
        elapsed=now_ns()-start;
        ticks=elapsed/TICK_NS;
        if(!infinite && ticks>=(uint64_t)timeout) { result=0;break; }
        remaining=infinite ? 0 : (uint64_t)timeout-ticks;
        duration=remaining>A(HZ)*60U ? NS*60U : remaining*TICK_NS;
        if(!infinite)duration-=elapsed%TICK_NS;
        sleepers++;
#ifdef _KERNEL
        {
            int error=msleep_spin_sbt(w,&gate,"ldrvwait",infinite ? 0 : nstosbt(duration),0,C_HARDCLOCK);
            /* The selected T2 macros use TASK_UNINTERRUPTIBLE. Other task
             * states require the separate foreign task/signal bridge. */
            (void)error;
        }
#else
        if(infinite)CHECK(!pthread_cond_wait(&condition,&gate));
        else {
            struct timespec t;int error;
#ifdef __APPLE__
            t.tv_sec=duration/NS;t.tv_nsec=duration%NS;
            error=pthread_cond_timedwait_relative_np(&condition,&gate,&t);
#else
            uint64_t until=now_ns()+duration;t.tv_sec=until/NS;t.tv_nsec=until%NS;
            error=pthread_cond_timedwait(&condition,&gate,&t);
#endif
            CHECK(!error || error==ETIMEDOUT);
        }
#endif
        sleepers--;
    }
    if(result && !infinite) {
        ticks=(now_ns()-start)/TICK_NS;
        result=ticks>=(uint64_t)timeout ? 0 : timeout-(long)ticks;
    }
    w->state=0;operations--;unlock();return result;
}
void linuxdrv_schedule(void) { (void)linuxdrv_schedule_timeout(LONG_MAX); }
