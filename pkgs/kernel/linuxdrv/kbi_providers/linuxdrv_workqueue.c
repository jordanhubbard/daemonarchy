/*- SPDX-License-Identifier: BSD-2-Clause
 * Linux 6.12 unbound/ordered workqueues. Foreign link words carry pending work
 * and its callback lease; data carries the pending bit and a flush sequence.
 * Queueing requires no allocation, and a callback may free its work object.
 */
#ifndef _KERNEL
#define _POSIX_C_SOURCE 200809L
#endif
#include "../include/linuxdrv_workqueue.h"
#include "../include/linuxdrv_loader.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/priority.h>
#include <sys/proc.h>
#include <sys/stdarg.h>
#include <sys/taskqueue.h>
MALLOC_DEFINE(M_LDRV_WORK, "linuxdrv work", "Foreign workqueues");
#define ALLOC(n) malloc((n), M_LDRV_WORK, M_WAITOK | M_ZERO)
#define FREE(p) free((p), M_LDRV_WORK)
#define REQUIRE(x) KASSERT((x), ("linuxdrv workqueue invariant: " #x))
#else
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ALLOC(n) calloc(1, (n))
#define FREE(p) free(p)
#define REQUIRE(x) assert(x)
#endif
#define A(n) LDRV_ABI_##n
#define WORKERS 8U
#define SEQ_MASK 0x00ffffffffffffffULL
struct queue;
struct worker {
    struct queue *queue;
#ifdef _KERNEL
    struct task task;
#else
    pthread_t thread;
#endif
};
struct queue {
    void *head, *tail;
    char name[64];
    struct queue *next;
    struct linuxdrv_cleanup *cleanup;
    struct worker workers[WORKERS];
    uint64_t sequence;
    unsigned worker_count, references, draining;
    int stopping, system;
#ifdef _KERNEL
    struct taskqueue *backend;
#endif
};
struct running_work {
    void *object;
    struct queue *queue;
    uintptr_t thread;
    uint64_t sequence;
    struct running_work *next;
};
struct cancel_work { void *object; struct cancel_work *next; };
static struct queue *queues, *systems[2];
static struct running_work *running;
static struct cancel_work *cancelling;
static unsigned long rejections;
static int ready;
#ifdef _KERNEL
static struct mtx gate;
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static void work_wait(void *p) { (void)msleep_spin(p, &gate, "ldrvwork", 0); }
static void wake(void *p) { wakeup(p); }
static uintptr_t thread_token(void) { return (uintptr_t)curthread; }
#else
static pthread_mutex_t gate;
static pthread_cond_t condition;
static void lock(void) { REQUIRE(pthread_mutex_lock(&gate) == 0); }
static void unlock(void) { REQUIRE(pthread_mutex_unlock(&gate) == 0); }
static void work_wait(void *p) { (void)p; REQUIRE(pthread_cond_wait(&condition, &gate) == 0); }
static void wake(void *p) { (void)p; REQUIRE(pthread_cond_broadcast(&condition) == 0); }
static uintptr_t thread_token(void) { static _Thread_local unsigned token; return (uintptr_t)&token; }
#endif
static void reject(void) { __atomic_add_fetch(&rejections, 1, __ATOMIC_RELAXED); }
unsigned long linuxdrv_workqueue_rejections(void) { return __atomic_load_n(&rejections, __ATOMIC_RELAXED); }
static void *pointer(const void *object, unsigned offset)
{ void *p; memcpy(&p, (const char *)object + offset, sizeof(p)); return p; }
static void put_pointer(void *object, unsigned offset, const void *p)
{ memcpy((char *)object + offset, &p, sizeof(p)); }
static uint64_t data(const void *object)
{ return __atomic_load_n((const uint64_t *)object, __ATOMIC_ACQUIRE); }
static void put_data(void *object, uint64_t value)
{ __atomic_store_n((uint64_t *)object, value, __ATOMIC_RELEASE); }
static struct queue *find_queue(const void *object)
{
    struct queue *q;
    for (q = queues; q != NULL; q = q->next) if (q == object) return q;
    return NULL;
}
static int on_queue(struct queue *q)
{
    struct running_work *r;
    for (r = running; r != NULL; r = r->next) if (r->queue == q) return 1;
    return 0;
}
static int chained(struct queue *q)
{
    struct running_work *r;
    for (r = running; r != NULL; r = r->next)
        if (r->queue == q && r->thread == thread_token()) return 1;
    return 0;
}
static int executing(void *object)
{
    struct running_work *r;
    for (r = running; r != NULL; r = r->next) if (r->object == object) return 1;
    return 0;
}
static struct linuxdrv_callback_ref *unlink_work(struct queue *q, void *object, void *previous)
{
    void *next = pointer(object, A(WORK_LIST));
    struct linuxdrv_callback_ref *lease = pointer(object, A(WORK_LIST) + 8);
    if (previous == NULL) q->head = next; else put_pointer(previous, A(WORK_LIST), next);
    if (q->tail == object) q->tail = previous;
    put_pointer(object, A(WORK_LIST), (char *)object + A(WORK_LIST));
    put_pointer(object, A(WORK_LIST) + 8, (char *)object + A(WORK_LIST));
    put_data(object, A(WORK_INITIAL_DATA));
    return lease;
}
static int cancel_pending(void *object)
{
    struct queue *q;
    for (q = queues; q != NULL; q = q->next) {
        void *p, *previous = NULL;
        for (p = q->head; p != NULL; previous = p, p = pointer(p, A(WORK_LIST))) if (p == object) {
            linuxdrv_callback_release(unlink_work(q, p, previous));
            wake(object); wake(q); return 1;
        }
    }
    return 0;
}
static void kick(struct queue *q)
{
#ifdef _KERNEL
    unsigned i;
    for (i = 0; i < q->worker_count; i++) taskqueue_enqueue(q->backend, &q->workers[i].task);
#else
    (void)q; wake(q);
#endif
}
static int run_one(struct queue *q)
{
    struct running_work r, **link;
    struct linuxdrv_callback_ref *lease;
    struct queue *other;
    void *object, *previous = NULL, *fn;
    for (object = q->head; object != NULL; previous = object, object = pointer(object, A(WORK_LIST)))
        if (!executing(object)) break;
    if (object == NULL || q->stopping) return 0;
    r.object = object; r.queue = q; r.thread = thread_token(); r.sequence = data(object) >> 8;
    fn = pointer(object, A(WORK_FN));
    lease = unlink_work(q, object, previous);
    r.next = running; running = &r;
    unlock();
    (void)linuxdrv_call1(fn, (uintptr_t)object);
    lock();
    /* Neither function nor data may be read from object after callback return. */
    for (link = &running; *link != &r; link = &(*link)->next) {}
    *link = r.next;
    linuxdrv_callback_release(lease);
    wake(object); wake(q);
    for (other = queues; other != NULL; other = other->next) if (other->head != NULL) kick(other);
    return 1;
}
#ifdef _KERNEL
static void worker_run(void *argument, int pending __unused)
{
    struct worker *worker = argument;
    lock(); while (run_one(worker->queue)) {} unlock();
}
#else
static void *worker_run(void *argument)
{
    struct worker *worker = argument;
    lock();
    for (;;) {
        while (run_one(worker->queue)) {}
        if (worker->queue->stopping) break;
        work_wait(worker->queue);
    }
    unlock(); return NULL;
}
#endif
static void backend_stop(struct queue *q)
{
#ifdef _KERNEL
    if (q->backend != NULL) taskqueue_free(q->backend);
#else
    unsigned i;
    for (i = 0; i < q->worker_count; i++) REQUIRE(pthread_join(q->workers[i].thread, NULL) == 0);
#endif
}
static int backend_start(struct queue *q, const char *name, unsigned flags)
{
    unsigned i, count = q->worker_count;
#ifdef _KERNEL
    q->backend = taskqueue_create_fast(name, M_WAITOK, taskqueue_thread_enqueue, &q->backend);
    if (q->backend == NULL) return -12;
    for (i = 0; i < count; i++) {
        q->workers[i].queue = q;
        TASK_INIT(&q->workers[i].task, 0, worker_run, &q->workers[i]);
    }
    if (taskqueue_start_threads(&q->backend, count, flags & A(WQ_HIGHPRI) ? PI_SOFT : PI_SOFT + 4,
        "%s", name) != 0) { backend_stop(q); return -12; }
#else
    (void)name; (void)flags;
    for (i = 0; i < count; i++) {
        q->workers[i].queue = q;
        if (pthread_create(&q->workers[i].thread, NULL, worker_run, &q->workers[i]) != 0) {
            lock(); q->stopping = 1; wake(q); unlock();
            q->worker_count = i; backend_stop(q); return -12;
        }
    }
#endif
    return 0;
}
static void destroy_queue(void *argument)
{
    struct queue *q = argument, **link;
    struct linuxdrv_cleanup *cleanup;
    lock();
    REQUIRE(find_queue(q) == q && !chained(q));
    q->draining++;
    kick(q);
    while (q->head != NULL || on_queue(q) || q->references != 0) work_wait(q);
    for (link = &queues; *link != q; link = &(*link)->next) {}
    *link = q->next;
    q->stopping = 1; wake(q);
    cleanup = q->cleanup;
    unlock();
    backend_stop(q);
    linuxdrv_cleanup_put(cleanup); /* queue's handle reference */
    FREE(q);
}
static void *create_queue(const void *owner, const char *name, unsigned flags, int max_active, int system)
{
    struct queue *q;
    struct linuxdrv_callback_ref *lease = NULL;
    /* Each queue reserves its own resident workers and task objects before
     * publication. Queueing, execution and callback leases allocate nothing.
     * Unlike a shared worker pool, this backend needs no on-demand rescuer:
     * an admitted MEM_RECLAIM queue already owns an execution context. */
    unsigned valid = A(WQ_UNBOUND) | A(WQ_HIGHPRI) | A(WQ_ORDERED) | A(WQ_MEM_RECLAIM);
    if (name == NULL || max_active < 0 || (flags & ~valid) ||
        ((flags & A(WQ_ORDERED)) && !(flags & A(WQ_UNBOUND)))) { reject(); return NULL; }
    if (!system && linuxdrv_callback_acquire(owner, &lease) != 0) { reject(); return NULL; }
    q = ALLOC(sizeof(*q));
    if (q == NULL) { linuxdrv_callback_release(lease); return NULL; }
    q->worker_count = flags & A(WQ_ORDERED) ? 1 :
        (max_active > 0 && max_active < (int)WORKERS ? (unsigned)max_active : WORKERS);
    q->system = system;
    (void)snprintf(q->name, sizeof(q->name), "%s", name);
    if (backend_start(q, q->name, flags) != 0) { FREE(q); linuxdrv_callback_release(lease); return NULL; }
    if (!system && linuxdrv_callback_add_cleanup(lease, destroy_queue, q, &q->cleanup) != 0) {
        lock(); q->stopping = 1; wake(q); unlock();
        backend_stop(q); FREE(q); linuxdrv_callback_release(lease); return NULL;
    }
    lock(); q->next = queues; queues = q; unlock();
    linuxdrv_callback_release(lease);
    return q;
}
void *linuxdrv_workqueue_create(const void *owner, const char *name, unsigned flags, int max_active)
{ REQUIRE(ready); return create_queue(owner, name, flags, max_active, 0); }
__attribute__((noinline)) void *linuxdrv_workqueue_alloc(const char *format, unsigned flags, int max_active, ...)
{
    char name[64]; va_list args;
    const void *owner = __builtin_return_address(0);
    va_start(args, max_active); vsnprintf(name, sizeof(name), format, args); va_end(args);
    return linuxdrv_workqueue_create(owner, name, flags, max_active);
}
void linuxdrv_workqueue_destroy(void *object)
{
    struct queue *q;
    struct linuxdrv_cleanup *cleanup;
    REQUIRE(ready);
    lock(); q = find_queue(object);
    if (q == NULL || q->system || chained(q)) { reject(); unlock(); return; }
    cleanup = q->cleanup; linuxdrv_cleanup_get(cleanup);
    unlock();
    linuxdrv_cleanup_run(cleanup); linuxdrv_cleanup_put(cleanup);
}
int linuxdrv_queue_work(int cpu, void *queue, void *object)
{
    struct queue *q;
    struct cancel_work *c;
    struct linuxdrv_callback_ref *lease;
    void *fn;
    REQUIRE(ready && object != NULL);
    lock(); q = find_queue(queue);
    if (q == NULL || cpu != (int)A(WORK_CPU_UNBOUND)) { reject(); unlock(); return 0; }
    if ((q->draining && !chained(q)) || (data(object) & 1)) { unlock(); return 0; }
    for (c = cancelling; c != NULL; c = c->next) if (c->object == object) { unlock(); return 0; }
    fn = pointer(object, A(WORK_FN));
    if (linuxdrv_callback_acquire(fn, &lease) != 0) { reject(); unlock(); return 0; }
    q->sequence = (q->sequence + 1) & SEQ_MASK;
    put_pointer(object, A(WORK_LIST), NULL);
    put_pointer(object, A(WORK_LIST) + 8, lease);
    put_data(object, (q->sequence << 8) | 1);
    if (q->tail != NULL) put_pointer(q->tail, A(WORK_LIST), object); else q->head = object;
    q->tail = object;
    kick(q); unlock(); return 1;
}
int linuxdrv_cancel_work(void *object)
{ int result; REQUIRE(ready); lock(); result = cancel_pending(object); unlock(); return result; }
int linuxdrv_cancel_work_sync(void *object)
{
    struct cancel_work c, **link;
    struct running_work *r;
    int result;
    REQUIRE(ready); lock();
    for (r = running; r != NULL; r = r->next)
        REQUIRE(r->object != object || r->thread != thread_token());
    c.object = object; c.next = cancelling; cancelling = &c;
    result = cancel_pending(object);
    while (executing(object)) work_wait(object);
    for (link = &cancelling; *link != &c; link = &(*link)->next) {}
    *link = c.next;
    unlock(); return result;
}
static int before(uint64_t sequence, uint64_t barrier)
{ return (int64_t)((sequence - barrier) << 8) <= 0; }
static int queue_before(struct queue *q, uint64_t barrier)
{
    struct running_work *r;
    void *p;
    for (p = q->head; p != NULL; p = pointer(p, A(WORK_LIST))) if (before(data(p) >> 8, barrier)) return 1;
    for (r = running; r != NULL; r = r->next) if (r->queue == q && before(r->sequence, barrier)) return 1;
    return 0;
}
static void flush_queue(void *object, int drain)
{
    struct queue *q;
    uint64_t barrier;
    REQUIRE(ready); lock(); q = find_queue(object);
    if (q == NULL || chained(q)) { reject(); unlock(); return; }
    q->references++; barrier = q->sequence;
    if (drain) q->draining++;
    while (drain ? q->head != NULL || on_queue(q) : queue_before(q, barrier)) work_wait(q);
    if (drain) q->draining--;
    q->references--; wake(q); unlock();
}
void linuxdrv_flush_workqueue(void *object) { flush_queue(object, 0); }
void linuxdrv_drain_workqueue(void *object) { flush_queue(object, 1); }
int linuxdrv_flush_work(void *object)
{
    struct { struct queue *queue; uint64_t sequence; } snapshots[2];
    struct queue *q;
    struct running_work *r;
    void *p;
    unsigned count = 0, i;
    int busy;
    REQUIRE(ready); lock();
    for (r = running; r != NULL; r = r->next) if (r->object == object) {
        REQUIRE(r->thread != thread_token());
        snapshots[count].queue = r->queue; snapshots[count++].sequence = r->sequence;
    }
    for (q = queues; q != NULL; q = q->next)
        for (p = q->head; p != NULL; p = pointer(p, A(WORK_LIST))) if (p == object) {
            REQUIRE(count < 2); snapshots[count].queue = q; snapshots[count++].sequence = data(p) >> 8;
        }
    for (i = 0; i < count; i++) snapshots[i].queue->references++;
    do {
        busy = 0;
        for (i = 0; i < count; i++) {
            q = snapshots[i].queue;
            for (p = q->head; p != NULL; p = pointer(p, A(WORK_LIST)))
                if (p == object && data(p) >> 8 == snapshots[i].sequence) busy = 1;
            for (r = running; r != NULL; r = r->next)
                if (r->object == object && r->queue == q && r->sequence == snapshots[i].sequence) busy = 1;
        }
        if (busy) work_wait(object);
    } while (busy);
    for (i = 0; i < count; i++) { snapshots[i].queue->references--; wake(snapshots[i].queue); }
    unlock(); return count != 0;
}
unsigned linuxdrv_work_busy(void *object)
{
    unsigned result = 0;
    struct queue *q; void *p;
    REQUIRE(ready); lock();
    for (q = queues; q != NULL; q = q->next)
        for (p = q->head; p != NULL; p = pointer(p, A(WORK_LIST))) if (p == object) result |= 1;
    if (executing(object)) result |= 2;
    unlock(); return result;
}
void *linuxdrv_current_work(void)
{
    struct running_work *r;
    void *object = NULL;
    REQUIRE(ready); lock();
    for (r = running; r != NULL; r = r->next) if (r->thread == thread_token()) { object = r->object; break; }
    unlock(); return object;
}
unsigned linuxdrv_workqueue_count(void)
{ unsigned count = 0; struct queue *q; if (!ready) return 0; lock(); for (q = queues; q != NULL; q = q->next) count++; unlock(); return count; }
unsigned linuxdrv_workqueue_waiters(void *object)
{
    struct queue *q; unsigned count = 0;
    if (!ready) return 0;
    lock(); q = find_queue(object);
    if (q != NULL) count = q->references + q->draining;
    unlock(); return count;
}
int linuxdrv_workqueue_quiescent(void)
{
    struct queue *q; int idle;
    if (!ready) return 1;
    lock(); idle = running == NULL && cancelling == NULL;
    for (q = queues; q != NULL; q = q->next) if (!q->system || q->head != NULL || q->references) idle = 0;
    unlock(); return idle;
}
void *linuxdrv_workqueue_system(int unbound) { return ready ? systems[!!unbound] : NULL; }
int linuxdrv_workqueue_runtime_init(void)
{
    if (ready) return 0;
#ifdef _KERNEL
    mtx_init(&gate, "linuxdrv work", NULL, MTX_SPIN);
#else
    REQUIRE(pthread_mutex_init(&gate, NULL) == 0);
    REQUIRE(pthread_cond_init(&condition, NULL) == 0);
#endif
    queues = NULL; running = NULL; cancelling = NULL; rejections = 0; ready = 1;
    systems[0] = create_queue(NULL, "linuxdrv system", 0, 0, 1);
    systems[1] = create_queue(NULL, "linuxdrv unbound", A(WQ_UNBOUND), 0, 1);
    if (systems[0] == NULL || systems[1] == NULL) {
        if (systems[0] != NULL) destroy_queue(systems[0]);
        if (systems[1] != NULL) destroy_queue(systems[1]);
#ifdef _KERNEL
        mtx_destroy(&gate);
#else
        REQUIRE(pthread_cond_destroy(&condition) == 0);
        REQUIRE(pthread_mutex_destroy(&gate) == 0);
#endif
        ready = 0; return -12;
    }
    return 0;
}
int linuxdrv_workqueue_runtime_fini(void)
{
    if (!ready) return 0;
    if (!linuxdrv_workqueue_quiescent()) return -16;
    destroy_queue(systems[0]); destroy_queue(systems[1]);
    systems[0] = NULL; systems[1] = NULL;
#ifdef _KERNEL
    mtx_destroy(&gate);
#else
    REQUIRE(pthread_cond_destroy(&condition) == 0);
    REQUIRE(pthread_mutex_destroy(&gate) == 0);
#endif
    ready = 0; return 0;
}
