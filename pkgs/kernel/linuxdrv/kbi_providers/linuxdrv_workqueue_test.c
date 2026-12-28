/*- SPDX-License-Identifier: BSD-2-Clause
 * Actual ELF callbacks and timed pthread races, not fake workqueue callbacks.
 */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_workqueue.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
enum { RECORD, BLOCK, REQUEUE, SELF_FREE, FLUSH_GENERATIONS };
struct work {
    uint64_t words[4];
    void *queue;
    unsigned mode, id, calls, entered, release, release_second, active;
};
struct invocation {
    void *queue;
    struct work *work;
    struct linuxdrv_loaded_module *module;
    unsigned kind, started, done;
    int result;
};
static unsigned order[16], order_count, freed;
static unsigned load(unsigned *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
static void store(unsigned *p, unsigned value) { __atomic_store_n(p, value, __ATOMIC_RELEASE); }
static uint64_t now_ns(void)
{ struct timespec ts; assert(clock_gettime(CLOCK_MONOTONIC, &ts) == 0); return (uint64_t)ts.tv_sec * 1000000000ULL + ts.tv_nsec; }
static void pause_ms(unsigned ms)
{ struct timespec ts = { ms / 1000, (ms % 1000) * 1000000 }; (void)nanosleep(&ts, NULL); }
static void await(unsigned *p, unsigned value)
{
    uint64_t deadline = now_ns() + 3000000000ULL;
    while (load(p) < value && now_ns() < deadline) pause_ms(1);
    assert(load(p) >= value);
}
static void await_waiter(void *q)
{
    uint64_t deadline = now_ns() + 3000000000ULL;
    while (!linuxdrv_workqueue_waiters(q) && now_ns() < deadline) pause_ms(1);
    assert(linuxdrv_workqueue_waiters(q));
}
static int work_hook(int value)
{
    struct work *w = linuxdrv_current_work();
    unsigned count;
    assert(value == 42);
    if (w == NULL) return 0; /* module init */
    assert(__atomic_add_fetch(&w->active, 1, __ATOMIC_ACQ_REL) == 1);
    count = __atomic_add_fetch(&w->calls, 1, __ATOMIC_ACQ_REL);
    if (w->mode == BLOCK) {
        store(&w->entered, 1);
        while (!load(&w->release)) pause_ms(1);
    } else if (w->mode == REQUEUE) {
        if (count < 3) assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, w->queue, w) == 1);
    } else if (w->mode == SELF_FREE) {
        free(w);
        __atomic_add_fetch(&freed, 1, __ATOMIC_RELEASE);
        return 0;
    } else if (w->mode == FLUSH_GENERATIONS) {
        store(&w->entered, count);
        if (count == 1) {
            while (!load(&w->release)) pause_ms(1);
            assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, w->queue, w) == 1);
        } else {
            while (!load(&w->release_second)) pause_ms(1);
        }
    } else {
        unsigned index = __atomic_fetch_add(&order_count, 1, __ATOMIC_RELAXED);
        assert(index < 16); order[index] = w->id;
    }
    __atomic_sub_fetch(&w->active, 1, __ATOMIC_RELEASE);
    return 0;
}
static struct linuxdrv_symbol hook_symbol = { .name = "work_hook",
    .addr = (uintptr_t)(const void *)&work_hook, .is_func = 1 };
static struct linuxdrv_kbi_provider provider = { .name = "work test", .syms = &hook_symbol, .sym_count = 1 };
static void module_create(struct linuxdrv_loader_ctx **ctx, struct linuxdrv_loaded_module **module)
{
    uint8_t elf[4096]; char digest[65];
    size_t length = build_synthetic_ko(elf, sizeof(elf), linuxdrv_host_elf_machine(),
        "work_test", "BSD", "6.12.6 SMP", "work_hook", NULL);
    *ctx = linuxdrv_loader_ctx_create(12); assert(*ctx);
    assert(linuxdrv_loader_register_provider(*ctx, &provider) == 0);
    linuxdrv_sha256_hex(elf, length, digest);
    assert(linuxdrv_loader_allow_sha256(*ctx, digest) == 0);
    assert(linuxdrv_elf_load_buffer(*ctx, elf, length, "", 0, module) == 0);
    assert(linuxdrv_module_init_run(*module) == 0);
}
static void init_work(struct work *w, void *q, const void *callback, unsigned mode)
{
    memset(w, 0, sizeof(*w));
    w->words[0] = LDRV_ABI_WORK_INITIAL_DATA;
    w->words[1] = w->words[2] = (uintptr_t)&w->words[1];
    w->words[3] = (uintptr_t)callback;
    w->queue = q; w->mode = mode;
}
static void *invoke(void *argument)
{
    struct invocation *i = argument;
    store(&i->started, 1);
    switch (i->kind) {
    case 0: linuxdrv_flush_workqueue(i->queue); break;
    case 1: i->result = linuxdrv_cancel_work_sync(i->work); break;
    case 2: linuxdrv_workqueue_destroy(i->queue); break;
    case 3: i->result = linuxdrv_module_unload(i->module); break;
    default: assert(0);
    }
    store(&i->done, 1);
    return NULL;
}
struct observer { struct linuxdrv_loaded_module *module; unsigned calls; };
static void observe_cleanup(void *argument)
{
    struct observer *o = argument;
    volatile unsigned char first;
    assert(provider.active_modules != 0);
    assert(o->module->state == LINUXDRV_MOD_UNLOADING);
    first = o->module->arena_base[0]; (void)first;
    o->calls++;
}
int main(void)
{
    struct linuxdrv_loader_ctx *ctx, *other_ctx;
    struct linuxdrv_loaded_module *module, *other;
    struct linuxdrv_callback_ref *lease;
    struct linuxdrv_cleanup *observer_handle;
    struct observer observer;
    struct work block, items[8], again, *heap;
    struct invocation call, destroy, unload;
    pthread_t thread, destroy_thread, unload_thread;
    void *q, *raceq, *system;
    const void *callback;
    unsigned i;
    assert(linuxdrv_workqueue_runtime_init() == 0);
    assert(linuxdrv_workqueue_count() == 2);
    system = linuxdrv_workqueue_system(0);
    assert(system && system != linuxdrv_workqueue_system(1));
    module_create(&ctx, &module);
    callback = (const void *)(uintptr_t)module->init_fn;
    q = linuxdrv_workqueue_create(callback, "ordered", LDRV_ABI_WQ_UNBOUND | LDRV_ABI_WQ_ORDERED | LDRV_ABI_WQ_MEM_RECLAIM, 1);
    assert(q && linuxdrv_workqueue_count() == 3);
    assert(linuxdrv_workqueue_runtime_fini() == -16);

    /* Ordered FIFO, duplicate admission, pending/running state and cancellation. */
    init_work(&block, q, callback, BLOCK);
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, q, &block) == 1);
    await(&block.entered, 1);
    assert(linuxdrv_work_busy(&block) == 2);
    for (i = 0; i < 8; i++) {
        init_work(&items[i], q, callback, RECORD); items[i].id = i;
        assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, q, &items[i]) == 1);
    }
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, q, &items[0]) == 0);
    assert(linuxdrv_work_busy(&items[0]) == 1);
    assert(linuxdrv_cancel_work(&items[7]) == 1);
    assert(linuxdrv_cancel_work_sync(&items[6]) == 1);
    store(&block.release, 1);
    linuxdrv_flush_workqueue(q);
    assert(load(&order_count) == 6);
    for (i = 0; i < 6; i++) assert(order[i] == i);
    assert(linuxdrv_work_busy(&block) == 0 && linuxdrv_work_busy(&items[0]) == 0);

    /* A requeued item never executes concurrently, even on eight workers. */
    init_work(&again, system, callback, REQUEUE);
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, system, &again) == 1);
    await(&again.calls, 3);
    linuxdrv_drain_workqueue(system);
    assert(load(&again.calls) == 3 && load(&again.active) == 0);

    /* Flush waits for its generation, not indefinitely for subsequent requeues. */
    init_work(&again, q, callback, FLUSH_GENERATIONS);
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, q, &again) == 1);
    await(&again.entered, 1);
    memset(&call, 0, sizeof(call)); call.queue = q;
    assert(pthread_create(&thread, NULL, invoke, &call) == 0);
    await_waiter(q);
    store(&again.release, 1);
    await(&again.entered, 2);
    await(&call.done, 1); /* second invocation is still blocked */
    assert(pthread_join(thread, NULL) == 0);
    store(&again.release_second, 1);
    assert(linuxdrv_flush_work(&again) == 1 || !linuxdrv_work_busy(&again));
    linuxdrv_drain_workqueue(q);

    /* Synchronous cancellation waits for a running callback. */
    init_work(&block, q, callback, BLOCK);
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, q, &block) == 1);
    await(&block.entered, 1);
    memset(&call, 0, sizeof(call)); call.kind = 1; call.work = &block;
    assert(pthread_create(&thread, NULL, invoke, &call) == 0);
    await(&call.started, 1); pause_ms(10); assert(!load(&call.done));
    store(&block.release, 1);
    assert(pthread_join(thread, NULL) == 0 && call.result == 0);
    assert(linuxdrv_work_busy(&block) == 0);

    heap = calloc(1, sizeof(*heap)); assert(heap);
    init_work(heap, q, callback, SELF_FREE);
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, q, heap) == 1);
    linuxdrv_flush_workqueue(q);
    assert(load(&freed) == 1);

    /* A surviving callback pins its module after exit has run. */
    module_create(&other_ctx, &other);
    init_work(&block, system, (const void *)(uintptr_t)other->init_fn, BLOCK);
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, system, &block) == 1);
    await(&block.entered, 1);
    assert(linuxdrv_module_unload(other) == LINUXDRV_ERR_BUSY);
    store(&block.release, 1);
    linuxdrv_flush_workqueue(system);
    assert(linuxdrv_loader_ctx_destroy(other_ctx) == 0);

    /* Resource callbacks run once, while the arena and providers still exist.
     * Explicit queue destroy races the owner's unload while another module's
     * callback is active on the queue: both must wait for that same destroy. */
    memset(&observer, 0, sizeof(observer)); observer.module = module;
    assert(linuxdrv_callback_acquire(callback, &lease) == 0);
    assert(linuxdrv_callback_add_cleanup(lease, observe_cleanup, &observer, &observer_handle) == 0);
    linuxdrv_callback_release(lease);
    raceq = linuxdrv_workqueue_create(callback, "destroy race", LDRV_ABI_WQ_UNBOUND, 1); assert(raceq);
    module_create(&other_ctx, &other);
    init_work(&block, raceq, (const void *)(uintptr_t)other->init_fn, BLOCK);
    assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND, raceq, &block) == 1);
    await(&block.entered, 1);
    memset(&destroy, 0, sizeof(destroy)); destroy.kind = 2; destroy.queue = raceq;
    assert(pthread_create(&destroy_thread, NULL, invoke, &destroy) == 0);
    await_waiter(raceq);
    memset(&unload, 0, sizeof(unload)); unload.kind = 3; unload.module = module;
    assert(pthread_create(&unload_thread, NULL, invoke, &unload) == 0);
    await(&unload.started, 1); pause_ms(10); assert(!load(&unload.done));
    store(&block.release, 1);
    assert(pthread_join(destroy_thread, NULL) == 0);
    assert(pthread_join(unload_thread, NULL) == 0 && unload.result == 0);
    assert(observer.calls == 1 && provider.active_modules == 1);
    linuxdrv_cleanup_run(observer_handle); /* completed handle remains safe */
    assert(observer.calls == 1);
    linuxdrv_cleanup_put(observer_handle);
    assert(linuxdrv_loader_ctx_destroy(ctx) == 0);
    assert(linuxdrv_loader_ctx_destroy(other_ctx) == 0);
    assert(linuxdrv_workqueue_count() == 2 && linuxdrv_workqueue_quiescent());
    assert(linuxdrv_workqueue_rejections() == 0);
    assert(linuxdrv_workqueue_runtime_fini() == 0);
    assert(linuxdrv_workqueue_runtime_init() == 0);
    /* Unsupported profiles must fail before creating resources or reading work. */
    assert(linuxdrv_workqueue_create(NULL, "no owner", LDRV_ABI_WQ_MEM_RECLAIM, 1) == NULL);
    assert(linuxdrv_workqueue_create(NULL, "bound ordered", LDRV_ABI_WQ_ORDERED, 1) == NULL);
    assert(linuxdrv_queue_work(0, linuxdrv_workqueue_system(0), &block) == 0);
    assert(linuxdrv_workqueue_rejections() == 3);
    assert(linuxdrv_workqueue_count() == 2 && linuxdrv_workqueue_quiescent());
    assert(linuxdrv_workqueue_runtime_fini() == 0);
    puts("PASS: real ELF ordered work, cancellation, generation flush, self-free and cleanup/unload races");
    return 0;
}
