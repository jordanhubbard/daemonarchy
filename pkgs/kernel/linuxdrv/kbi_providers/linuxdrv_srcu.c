/*- SPDX-License-Identifier: BSD-2-Clause
 * Sleepable reader domains for the measured SRCU call ABI. Native epoch
 * counters replace Linux per-CPU arrays; no foreign field is a native lock.
 * New readers enter the current epoch without waiting for a grace period.
 */
#ifndef _KERNEL
#define _POSIX_C_SOURCE 200809L
#endif
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#if defined(__amd64__)
#include <machine/cpufunc.h>
#endif
static struct mtx gate;
MTX_SYSINIT(linuxdrv_srcu_gate,&gate,"linuxdrv SRCU",MTX_SPIN);
#define REQUIRE(x) do { if(!(x))panic("linuxdrv SRCU invariant: " #x); } while(0)
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static void wait_for(void *p) { (void)msleep_spin(p,&gate,"ldrvsrcu",0); }
static void wake(void *p) { wakeup(p); }
static uintptr_t thread(void) { return (uintptr_t)curthread; }
#else
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
#define REQUIRE(x) do { if(!(x))abort(); } while(0)
static void lock(void) { REQUIRE(!pthread_mutex_lock(&gate)); }
static void unlock(void) { REQUIRE(!pthread_mutex_unlock(&gate)); }
static void wait_for(void *p) { (void)p;REQUIRE(!pthread_cond_wait(&changed,&gate)); }
static void wake(void *p) { (void)p;REQUIRE(!pthread_cond_broadcast(&changed)); }
static uintptr_t thread(void) { static _Thread_local unsigned token;return (uintptr_t)&token; }
#endif
#define DOMAIN_LIMIT 128U
#define GROUP_LIMIT 1024U
#define LEASE_LIMIT 4096U
struct domain {
    uintptr_t key;
    struct linuxdrv_cleanup *cleanup;
    unsigned constructing,closing,epoch,readers[2],users,gp;
};
struct held_lease;
struct group {
    struct domain *domain;
    uintptr_t thread;
    unsigned active[2],releasing;
    struct held_lease *leases;
};
struct held_lease { struct group *group;struct linuxdrv_callback_ref *lease;struct held_lease *next; };
static struct domain domains[DOMAIN_LIMIT];
static struct group groups[GROUP_LIMIT];
static struct held_lease leases[LEASE_LIMIT];
static unsigned ready,domain_count,group_count,reader_count,operations;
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
static struct domain *find(void *object)
{ unsigned i;for(i=0;i<DOMAIN_LIMIT;i++)if(domains[i].key==(uintptr_t)object)return &domains[i];return NULL; }
static struct group *find_group(struct domain *d,uintptr_t token)
{ unsigned i;for(i=0;i<GROUP_LIMIT;i++)if(groups[i].domain==d && !groups[i].releasing && groups[i].thread==token)return &groups[i];return NULL; }
static void cleanup_domain(void *argument)
{
    struct domain *d=argument;
    struct linuxdrv_cleanup *cleanup;
    lock();REQUIRE(d->key && !d->constructing);d->closing=1;operations++;
    /* Fallback cleanup owns only native metadata. An outstanding native
     * synchronizer or a reader from another module can still be finishing.
     * Close admission, then drain without touching the consumer's storage. */
    while(d->users || d->readers[0] || d->readers[1])wait_for(d);
    cleanup=d->cleanup;memset(d,0,sizeof(*d));domain_count--;unlock();
    linuxdrv_cleanup_put(cleanup);
    lock();operations--;unlock();
}
int linuxdrv_srcu_runtime_init(void) { lock();ready=1;unlock();return 0; }
int linuxdrv_srcu_quiescent(void)
{ int q;lock();q=!domain_count && !group_count && !reader_count && !operations;unlock();return q; }
int linuxdrv_srcu_runtime_fini(void)
{ int e=0;lock();if(domain_count || group_count || reader_count || operations)e=-16;else ready=0;unlock();return e; }
unsigned linuxdrv_srcu_count(void) { unsigned n;lock();n=domain_count;unlock();return n; }
unsigned linuxdrv_srcu_readers(void) { unsigned n;lock();n=reader_count;unlock();return n; }
unsigned linuxdrv_srcu_closing(void *object)
{ struct domain *d;unsigned n;lock();d=object ? find(object) : NULL;n=d ? d->closing : 0;unlock();return n; }
unsigned linuxdrv_srcu_epoch(void *object)
{ struct domain *d;unsigned n=2;lock();d=object ? find(object) : NULL;if(d)n=d->epoch;unlock();return n; }
int linuxdrv_srcu_init_for(const void *site,void *object)
{
    struct domain *d=NULL;
    struct linuxdrv_callback_ref *lease=NULL;
    unsigned i;
    int error;
    if(!object || ((uintptr_t)object&7) || atomic_context())return -22;
    lock();
    if(!ready || find(object)) { unlock();return -22; }
    for(i=0;i<DOMAIN_LIMIT;i++)if(!domains[i].key) { d=&domains[i];break; }
    if(!d) { unlock();return -12; }
    d->key=(uintptr_t)object;d->constructing=1;domain_count++;operations++;unlock();
    error=linuxdrv_callback_acquire(site,&lease);
    if(error==LINUXDRV_ERR_NOENT)error=0;
    if(!error && lease)error=linuxdrv_callback_add_cleanup(lease,cleanup_domain,d,&d->cleanup);
    lock();
    if(error) { memset(d,0,sizeof(*d));domain_count--; }
    else d->constructing=0;
    unlock();linuxdrv_callback_release(lease);lock();operations--;unlock();return error;
}
__attribute__((noinline)) int linuxdrv_srcu_init(void *object)
{ return linuxdrv_srcu_init_for(__builtin_return_address(0),object); }
int linuxdrv_srcu_read_for(const void *site,void *object)
{
    struct linuxdrv_callback_ref *lease=NULL;
    struct domain *d;
    struct group *g;
    unsigned i,slot=LEASE_LIMIT,epoch;
    int error;
    lock();d=object ? find(object) : NULL;
    if(!ready || !d || d->constructing || d->closing) { unlock();return -22; }
    g=find_group(d,thread());
    if(!g) {
        for(i=0;i<GROUP_LIMIT;i++)if(!groups[i].domain) { g=&groups[i];break; }
        if(!g) { unlock();return -12; }
    }
    error=linuxdrv_callback_acquire(site,&lease);
    if(error==LINUXDRV_ERR_NOENT)error=0;
    if(error) { unlock();return error; }
    if(lease) {
        for(i=0;i<LEASE_LIMIT;i++) {
            if(leases[i].group==g && leases[i].lease==lease)break;
            if(!leases[i].group && slot==LEASE_LIMIT)slot=i;
        }
        if(i==LEASE_LIMIT && slot==LEASE_LIMIT) {
            unlock();linuxdrv_callback_release(lease);return -12;
        }
        if(i==LEASE_LIMIT) { leases[slot].group=g;leases[slot].lease=lease;leases[slot].next=g->leases;g->leases=&leases[slot];lease=NULL; }
    }
    if(!g->domain) { g->domain=d;g->thread=thread();group_count++; }
    epoch=d->epoch;
    REQUIRE(g->active[epoch]!=~0U && d->readers[epoch]!=~0U && reader_count!=~0U);
    g->active[epoch]++;d->readers[epoch]++;reader_count++;operations++;
    unlock();linuxdrv_callback_release(lease);lock();operations--;unlock();return (int)epoch;
}
__attribute__((noinline)) int linuxdrv_srcu_read_lock(void *object)
{
    int idx=linuxdrv_srcu_read_for(__builtin_return_address(0),object);
    /* Linux's ABI cannot report admission/capacity errors through an index.
     * Never turn failure into a successful but unprotected critical section. */
    REQUIRE(idx==0 || idx==1);return idx;
}
int linuxdrv_srcu_unlock_checked(void *object,int idx)
{
    struct domain *d;
    struct group *g;
    struct linuxdrv_callback_ref *lease;
    struct held_lease *held,*next;
    lock();d=object ? find(object) : NULL;g=d ? find_group(d,thread()) : NULL;
    if(!ready || !g || idx<0 || idx>1 || !g->active[idx]) { unlock();return -22; }
    g->active[idx]--;d->readers[idx]--;reader_count--;wake(d);
    if(g->active[0] || g->active[1]) { unlock();return 0; }
    /* Keep every participating module leased until this thread's complete
     * nested group finishes. Equal epoch indices need not unlock in LIFO
     * order, so releasing an arbitrary caller's lease early is unsafe. */
    g->releasing=1;held=g->leases;operations++;unlock();
    while(held) {
        lock();lease=held->lease;next=held->next;memset(held,0,sizeof(*held));unlock();
        linuxdrv_callback_release(lease);held=next;
    }
    lock();memset(g,0,sizeof(*g));group_count--;operations--;unlock();return 0;
}
void linuxdrv_srcu_read_unlock(void *object,int idx)
{ REQUIRE(!linuxdrv_srcu_unlock_checked(object,idx)); }
int linuxdrv_srcu_sync_checked(void *object)
{
    struct domain *d;
    unsigned old;
    if(atomic_context())return -22;
    lock();d=object ? find(object) : NULL;
    if(!ready || !d || d->constructing || d->closing) { unlock();return -22; }
    if(find_group(d,thread())) { unlock();return -35; }
    d->users++;
    while(d->gp)wait_for(d);
    d->gp=1;old=d->epoch;d->epoch^=1;wake(d);
    while(d->readers[old])wait_for(d);
    d->gp=0;d->users--;wake(d);unlock();return 0;
}
void linuxdrv_srcu_synchronize(void *object)
{ REQUIRE(!linuxdrv_srcu_sync_checked(object)); }
int linuxdrv_srcu_cleanup_checked(void *object)
{
    struct domain *d;
    struct linuxdrv_cleanup *cleanup;
    if(atomic_context())return -22;
    lock();d=object ? find(object) : NULL;
    if(!ready || !d || d->constructing || d->closing) { unlock();return -22; }
    if(d->users || d->readers[0] || d->readers[1]) { unlock();return -16; }
    d->closing=1;cleanup=d->cleanup;
    if(cleanup)linuxdrv_cleanup_get(cleanup);
    operations++;unlock();
    if(cleanup) { linuxdrv_cleanup_run(cleanup);linuxdrv_cleanup_put(cleanup); }
    else cleanup_domain(d);
    lock();operations--;unlock();return 0;
}
void linuxdrv_srcu_cleanup(void *object)
{ REQUIRE(!linuxdrv_srcu_cleanup_checked(object)); }
