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
    struct irq_running *next;
};
struct linuxdrv_irq_callback {
    void *handler, *thread, *cookie;
    struct linuxdrv_callback_ref *handler_lease, *thread_lease;
    unsigned active, waiters;
    int closing;
};
static struct irq_running *running;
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
    running = NULL; registrations = 0; ready = 1;
    return 0;
}
int linuxdrv_irq_runtime_fini(void)
{
    int busy;
    if (!ready) return 0;
    lock(); busy = registrations != 0 || running != NULL; unlock();
    if (busy) return LINUXDRV_ERR_BUSY;
#ifdef _KERNEL
    mtx_destroy(&gate);
#else
    REQUIRE(pthread_cond_destroy(&condition) == 0);
    REQUIRE(pthread_mutex_destroy(&gate) == 0);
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
    lock(); registrations++; unlock();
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
    function = threaded ? q->thread : q->handler;
    if (function == NULL) {
        unlock(); return threaded ? 0 : 2; /* Default primary wakes the thread. */
    }
    q->active++;
    r.callback = q; r.thread = token(); r.next = running; running = &r;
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
    drain(q);
    while (q->waiters != 0) wait_idle(q);
    REQUIRE(registrations != 0); registrations--;
    unlock();
    linuxdrv_callback_release(q->thread_lease);
    linuxdrv_callback_release(q->handler_lease);
    FREE(q);
}
