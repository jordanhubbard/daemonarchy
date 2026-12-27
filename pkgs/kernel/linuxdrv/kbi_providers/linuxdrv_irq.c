/*- SPDX-License-Identifier: BSD-2-Clause
 * Native interrupt registrations retain both foreign callback arenas until the
 * native backend stops admission and synchronous teardown finishes. Invocation
 * is allocation-free; it never consults the loader's sleepable context tables.
 */
#include "../include/linuxdrv_irq.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/linker.h>
#include <sys/irq_barrier.h>
#ifdef __amd64__
#include <machine/cpufunc.h>
#endif
MALLOC_DEFINE(M_LDRV_IRQ, "linuxdrv irq", "Foreign interrupt callbacks");
#define ALLOC() malloc(sizeof(struct linuxdrv_irq_callback), M_LDRV_IRQ, M_WAITOK | M_ZERO)
#define FREE(p) free((p), M_LDRV_IRQ)
#define REQUIRE(c) KASSERT((c), ("linuxdrv irq lifetime: " #c))
static struct mtx gate;
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static void wait_idle(void *p) { (void)msleep_spin(p, &gate, "ldrv_irq", 0); }
static void wake(void *p) { wakeup(p); }
static uintptr_t token(void) { return (uintptr_t)curthread; }
#else
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#define ALLOC() calloc(1, sizeof(struct linuxdrv_irq_callback))
#define FREE(p) free(p)
#define REQUIRE(c) assert(c)
static pthread_mutex_t gate;
static pthread_cond_t condition;
static void lock(void) { REQUIRE(pthread_mutex_lock(&gate) == 0); }
static void unlock(void) { REQUIRE(pthread_mutex_unlock(&gate) == 0); }
static void wait_idle(void *p) { (void)p; REQUIRE(pthread_cond_wait(&condition, &gate) == 0); }
static void wake(void *p) { (void)p; REQUIRE(pthread_cond_broadcast(&condition) == 0); }
static uintptr_t token(void) { static _Thread_local unsigned id; return (uintptr_t)&id; }
#endif
struct irq_running {
    uintptr_t thread;
    struct linuxdrv_irq_callback *callback;
    unsigned irq;
    struct irq_running *next;
};
struct linuxdrv_irq_callback {
    void *handler, *thread, *cookie;
    struct linuxdrv_callback_ref *handler_lease, *thread_lease;
    unsigned active, waiters,control_users,unbinders,irq,bound;
    uint64_t binding_sequence;
    int (*barrier)(void *);
    int (*control)(void *,int);
    unsigned masked,pending;
    void *barrier_cookie;
    struct linuxdrv_irq_callback *next;
    int closing;
};
static struct irq_running *running,*controlling;
static struct linuxdrv_irq_callback *callbacks;
static uint64_t binding_sequence;
#ifdef _KERNEL
static const struct intr_barrier_ops *native_barrier;
static const struct intr_replay_ops *native_replay;
#endif
int linuxdrv_irq_native_barrier_available(void)
{
#ifdef _KERNEL
    return native_barrier!=NULL;
#else
    return 0;
#endif
}
int linuxdrv_irq_native_barrier(void *cookie)
{
#ifdef _KERNEL
    int error;
    if(!native_barrier)return -38;
    error=native_barrier->synchronize(cookie);
    if(error==EWOULDBLOCK)return -11;
    if(error==EDEADLK)return -35;
    return -error;
#else
    (void)cookie;return -38;
#endif
}
int linuxdrv_irq_native_replay_available(void)
{
#ifdef _KERNEL
    return native_replay!=NULL;
#else
    return 0;
#endif
}
int linuxdrv_irq_native_replay(void *cookie)
{
#ifdef _KERNEL
    int error;
    if(!native_replay)return -95;
    error=native_replay->schedule(cookie);
    if(error==EOPNOTSUPP)return -95;
    if(error==EWOULDBLOCK)return -11;
    if(error==EDEADLK)return -35;
    return -error;
#else
    (void)cookie;return -95;
#endif
}
static int sleepable(void)
{
#ifdef _KERNEL
    if(curthread->td_critnest || curthread->td_intr_nesting_level || !THREAD_CAN_SLEEP())return 0;
#ifdef __amd64__
    if(!(read_rflags()&0x200))return 0;
#endif
#endif
    return 1;
}
static unsigned registrations;
static int ready;
int linuxdrv_irq_runtime_init(void)
{
    if (ready) return 0;
#ifdef _KERNEL
    mtx_init(&gate, "linuxdrv irq", NULL, MTX_SPIN);
#else
    REQUIRE(pthread_mutex_init(&gate, NULL) == 0);
    REQUIRE(pthread_cond_init(&condition, NULL) == 0);
#endif
#ifdef _KERNEL
    const struct intr_barrier_ops *ops=(const void *)linker_file_lookup_symbol(
        linker_kernel_file,"intr_barrier_ops",0);
    native_barrier=NULL;
    if(ops && ops->magic==INTR_BARRIER_MAGIC && ops->version==INTR_BARRIER_VERSION &&
        ops->size==sizeof(*ops) && ops->flags==INTR_BARRIER_FILTER_ITHREAD && ops->synchronize)
        native_barrier=ops;
    const struct intr_replay_ops *replay=(const void *)linker_file_lookup_symbol(
        linker_kernel_file,"intr_replay_ops",0);
    native_replay=NULL;
    if(replay && replay->magic==INTR_REPLAY_MAGIC && replay->version==INTR_REPLAY_VERSION &&
        replay->size==sizeof(*replay) && replay->flags==INTR_REPLAY_EXCLUSIVE_THREADED && replay->schedule)
        native_replay=replay;
#endif
    running=controlling=NULL;callbacks=NULL;binding_sequence=0;
    registrations=0;ready=1;
    return 0;
}
int linuxdrv_irq_runtime_fini(void)
{
    int busy;
    if (!ready) return 0;
    lock(); busy = registrations != 0 || running != NULL || controlling != NULL; unlock();
    if (busy) return LINUXDRV_ERR_BUSY;
#ifdef _KERNEL
    mtx_destroy(&gate);
#else
    REQUIRE(pthread_cond_destroy(&condition) == 0);
    REQUIRE(pthread_mutex_destroy(&gate) == 0);
#endif
#ifdef _KERNEL
    native_barrier=NULL;native_replay=NULL;
#endif
    ready = 0; return 0;
}
unsigned linuxdrv_irq_callback_count(void)
{
    unsigned count;
    if (!ready) return 0;
    lock(); count = registrations; unlock(); return count;
}
int linuxdrv_irq_callback_create(void *handler, void *thread, void *cookie,
    struct linuxdrv_irq_callback **out)
{
    struct linuxdrv_irq_callback *q;
    int error;
    if (out == NULL) return LINUXDRV_ERR_INVAL;
    *out = NULL;
    if (!ready || (handler == NULL && thread == NULL)) return LINUXDRV_ERR_INVAL;
    q = ALLOC();
    if (q == NULL) return LINUXDRV_ERR_NOMEM;
    q->handler = handler; q->thread = thread; q->cookie = cookie;
    if (handler != NULL) {
        error = linuxdrv_callback_acquire(handler, &q->handler_lease);
        if (error != 0) { FREE(q); return error; }
    }
    if (thread != NULL) {
        error = linuxdrv_callback_acquire(thread, &q->thread_lease);
        if (error != 0) {
            linuxdrv_callback_release(q->handler_lease); FREE(q); return error;
        }
    }
    lock();q->next=callbacks;callbacks=q;registrations++;unlock();
    *out = q; return 0;
}
static unsigned invoke(struct linuxdrv_irq_callback *q, unsigned irq, int threaded)
{
    struct irq_running r, **link;
    void *function;
    unsigned result;
    REQUIRE(ready && q != NULL);
    lock();
    if (q->closing) { unlock(); return 0; }
    if(q->masked) { q->pending=1;unlock();return threaded ? 0 : 1; }
    function = threaded ? q->thread : q->handler;
    if (function == NULL) {
        unlock(); return threaded ? 0 : 2; /* Default primary wakes the thread. */
    }
    q->active++;
    r.callback = q; r.thread = token();r.irq=irq; r.next = running; running = &r;
    unlock();
    result = (unsigned)linuxdrv_call2(function, irq, (uintptr_t)q->cookie);
    lock();
    for (link = &running; *link != &r; link = &(*link)->next) {}
    *link = r.next;
    REQUIRE(q->active != 0); q->active--;
    wake(q); unlock(); return result;
}
unsigned linuxdrv_irq_callback_primary(struct linuxdrv_irq_callback *q, unsigned irq)
{ return invoke(q, irq, 0); }
unsigned linuxdrv_irq_callback_thread(struct linuxdrv_irq_callback *q, unsigned irq)
{ return invoke(q, irq, 1); }
int linuxdrv_irq_callback_bind_control(struct linuxdrv_irq_callback *q,unsigned irq,
    int (*barrier)(void *),int (*control)(void *,int),void *cookie)
{
    int error=0;
    if(!ready || !q || !barrier || !cookie)return -22;
    lock();
    if(q->closing || q->bound || q->control_users || q->unbinders)error=-16;
    else if(binding_sequence==UINT64_MAX)error=-28;
    else {
        q->irq=irq;q->barrier=barrier;q->control=control;q->barrier_cookie=cookie;
        q->binding_sequence=++binding_sequence;q->bound=1;
    }
    unlock();return error;
}
int linuxdrv_irq_callback_bind(struct linuxdrv_irq_callback *q,unsigned irq,
    int (*barrier)(void *),void *cookie)
{ return linuxdrv_irq_callback_bind_control(q,irq,barrier,NULL,cookie); }
int linuxdrv_irq_callback_set_mask(struct linuxdrv_irq_callback *q,int masked)
{
    unsigned pending;
    REQUIRE(ready && q);lock();pending=q->pending;
    q->masked=masked!=0;if(!masked)q->pending=0;unlock();return pending!=0;
}
int linuxdrv_irq_control(unsigned irq,int command)
{
    struct linuxdrv_irq_callback *q,*selected=NULL;
    struct irq_running *r,control,**link;
    int error;
    if(!ready)return -19;
    if(command!=LINUXDRV_IRQ_DISABLE && command!=LINUXDRV_IRQ_ENABLE)return -22;
    if(!sleepable())return -11;
    lock();
    for(r=running;r;r=r->next)if(r->thread==token() && r->irq==irq) { unlock();return -35; }
    for(r=controlling;r;r=r->next)if(r->thread==token() && r->irq==irq) { unlock();return -35; }
    /* Only an exclusive native source has the required single-registration
     * scope. Do not partially disable a shared or unsupported interrupt. */
    for(q=callbacks;q;q=q->next)if(q->bound && !q->closing && q->irq==irq) {
        if(selected || !q->control) { unlock();return -95; }selected=q;
    }
    if(!selected) { unlock();return -19; }
    q=selected;q->control_users++;control.callback=q;control.thread=token();control.irq=irq;
    control.next=controlling;controlling=&control;unlock();
    error=q->control(q->barrier_cookie,command);
    lock();for(link=&controlling;*link!=&control;link=&(*link)->next) {}
    *link=control.next;REQUIRE(q->control_users);q->control_users--;wake(q);unlock();return error;
}
/* Diagnostic snapshot: single native registration, no borrowed pointer. */
int linuxdrv_irq_mask_snapshot(unsigned irq)
{
    struct linuxdrv_irq_callback *q;int result=-19;
    if(!ready)return -19;
    lock();
    for(q=callbacks;q;q=q->next)if(q->bound && !q->closing && q->irq==irq) {
        if(result!=-19 || !q->control) { result=-95;break; }
        result=(q->masked ? 1 : 0)|(q->pending ? 2 : 0);
    }
    unlock();return result;
}
static void control_require(unsigned irq,int command)
{
    int error=linuxdrv_irq_control(irq,command);
#ifdef _KERNEL
    if(error)panic("linuxdrv: IRQ %u control %d failed: %d",irq,command,error);
#else
    REQUIRE(!error);
#endif
}
void linuxdrv_disable_irq(unsigned irq) { control_require(irq,LINUXDRV_IRQ_DISABLE); }
void linuxdrv_enable_irq(unsigned irq) { control_require(irq,LINUXDRV_IRQ_ENABLE); }
static void unbind_locked(struct linuxdrv_irq_callback *q)
{
    struct irq_running *r;
    q->unbinders++;q->bound=0;
    for(r=controlling;r;r=r->next)REQUIRE(r->callback!=q || r->thread!=token());
    while(q->control_users)wait_idle(q);
    q->barrier=NULL;q->control=NULL;q->barrier_cookie=NULL;q->masked=q->pending=0;
    REQUIRE(q->unbinders);q->unbinders--;wake(q);
}
void linuxdrv_irq_callback_unbind(struct linuxdrv_irq_callback *q)
{
    REQUIRE(ready && q);
    lock();unbind_locked(q);unlock();
}
int linuxdrv_irq_synchronize(unsigned irq)
{
    struct linuxdrv_irq_callback *q,*selected;
    struct irq_running *r,control,**link;
    uint64_t upper,visited=0;
    int error;
    if(!ready)return -19;
    if(!sleepable())return -11;
    lock();
    for(r=running;r;r=r->next)
        if(r->thread==token() && r->irq==irq) { unlock();return -35; }
    for(r=controlling;r;r=r->next)
        if(r->thread==token() && r->irq==irq) { unlock();return -35; }
    upper=binding_sequence;unlock();
    for(;;) {
        lock();selected=NULL;
        for(q=callbacks;q;q=q->next)
            if(q->bound && !q->closing && q->irq==irq &&
                q->binding_sequence>visited && q->binding_sequence<=upper &&
                (!selected || q->binding_sequence<selected->binding_sequence))selected=q;
        if(!selected) { unlock();return 0; }
        q=selected;visited=q->binding_sequence;q->control_users++;
        control.callback=q;control.thread=token();control.irq=irq;
        control.next=controlling;controlling=&control;unlock();
        error=q->barrier(q->barrier_cookie);
        lock();for(link=&controlling;*link!=&control;link=&(*link)->next) {}
        *link=control.next;REQUIRE(q->control_users);q->control_users--;wake(q);unlock();
        if(error)return error;
    }
}
void linuxdrv_synchronize_irq(unsigned irq)
{
    int error=linuxdrv_irq_synchronize(irq);
#ifdef _KERNEL
    if(error)panic("linuxdrv: synchronize_irq %u failed: %d",irq,error);
#else
    REQUIRE(!error);
#endif
}
static void drain(struct linuxdrv_irq_callback *q)
{
    struct irq_running *r;
    for (r = running; r != NULL; r = r->next)
        REQUIRE(r->callback != q || r->thread != token());
    while (q->active != 0) wait_idle(q);
}
void linuxdrv_irq_callback_synchronize(struct linuxdrv_irq_callback *q)
{
    REQUIRE(ready && q != NULL);
    lock(); q->waiters++; drain(q); q->waiters--; wake(q); unlock();
}
void linuxdrv_irq_callback_destroy(struct linuxdrv_irq_callback *q)
{
    if (q == NULL) return;
    REQUIRE(ready);
    lock(); REQUIRE(!q->closing); q->closing = 1;
    unbind_locked(q);
    drain(q);
    while (q->waiters != 0 || q->unbinders != 0) wait_idle(q);
    struct linuxdrv_irq_callback **link;
    for(link=&callbacks;*link!=q;link=&(*link)->next) {}
    *link=q->next;
    REQUIRE(registrations != 0); registrations--;
    unlock();
    linuxdrv_callback_release(q->thread_lease);
    linuxdrv_callback_release(q->handler_lease);
    FREE(q);
}
