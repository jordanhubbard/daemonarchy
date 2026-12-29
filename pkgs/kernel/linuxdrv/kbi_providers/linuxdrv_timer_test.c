/*- SPDX-License-Identifier: BSD-2-Clause
 * Execute relocated ELF callbacks on real timed workers, including teardown
 * races, cancellation/rearm, self-freeing objects and retained module code.
 */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_timer.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

struct timer_object { uint64_t words[LDRV_ABI_TIMER_SIZE / 8]; };
static struct timer_object timer;
static void *active;
static unsigned mode, calls, entered, release_callback, cancelled, cancel_started;
static unsigned long fired_at;
static int cancel_result;
static unsigned read_word(unsigned *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
static void write_word(unsigned *p, unsigned v) { __atomic_store_n(p, v, __ATOMIC_RELEASE); }
static uint64_t now_ns(void)
{
    struct timespec ts;
    assert(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (uint64_t)ts.tv_sec * 1000000000ULL + ts.tv_nsec;
}
static void sleep_ms(unsigned ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000 };
    (void)nanosleep(&ts, NULL);
}
static void await(unsigned *word, unsigned value)
{
    uint64_t deadline = now_ns() + 2000000000ULL;
    while (read_word(word) < value && now_ns() < deadline) sleep_ms(1);
    assert(read_word(word) >= value);
}
static void await_idle(void)
{
    uint64_t deadline = now_ns() + 2000000000ULL;
    while (!linuxdrv_timer_quiescent() && now_ns() < deadline) sleep_ms(1);
    assert(linuxdrv_timer_quiescent());
}
static void await_published_ticks(unsigned long before,unsigned long count)
{
    uint64_t deadline=now_ns()+2000000000ULL;
    while((long)(__atomic_load_n(&linuxdrv_timer_jiffies,__ATOMIC_ACQUIRE)-before)<(long)count && now_ns()<deadline)
        sleep_ms(1);
    assert((long)(__atomic_load_n(&linuxdrv_timer_jiffies,__ATOMIC_ACQUIRE)-before)>=(long)count);
}
static int pending(void *object)
{
    return __atomic_load_n((uintptr_t *)((char *)object + 8), __ATOMIC_ACQUIRE) != 0;
}
static int timer_hook(int value)
{
    unsigned count, selected = read_word(&mode);
    assert(value == 42);
    if (selected == 0) return 0; /* fixture init */
    count = __atomic_add_fetch(&calls, 1, __ATOMIC_ACQ_REL);
    __atomic_store_n(&fired_at, linuxdrv_timer_now(), __ATOMIC_RELEASE);
    if (selected == 2) {
        write_word(&entered, 1);
        while (!read_word(&release_callback)) sleep_ms(1);
        (void)linuxdrv_timer_mod(active, linuxdrv_timer_now() + 1);
    } else if (selected == 3 && count < 3) {
        assert(linuxdrv_timer_mod(active, linuxdrv_timer_now() + 1) == 0);
    } else if (selected == 5 && count < 3) {
        assert(linuxdrv_timer_mod(active, linuxdrv_timer_now() - 1) == 0);
    } else if (selected == 4) {
        free(active);
        active = NULL;
    }
    return 0;
}
static void *cancel_worker(void *unused)
{
    (void)unused;
    write_word(&cancel_started,1);
    cancel_result = linuxdrv_timer_delete_sync(&timer);
    write_word(&cancelled, 1);
    return NULL;
}
int main(void)
{
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *module;
    struct linuxdrv_symbol symbol = { .name = "timer_hook",
        .addr = (uintptr_t)(const void *)&timer_hook, .is_func = 1 };
    uint8_t elf[4096];
    size_t length;
    char digest[65];
    void *callback;
    unsigned long before, deadline;
    pthread_t canceller;
    assert(linuxdrv_timer_runtime_init() == 0);
    before = linuxdrv_timer_now();
    await_published_ticks(before,2);
    ctx = linuxdrv_loader_ctx_create(12); assert(ctx);
    assert(linuxdrv_loader_register_symbols(ctx, &symbol, 1) == 0);
    length = build_synthetic_ko(elf, sizeof(elf), linuxdrv_host_elf_machine(),
        "timer_test", "BSD", "6.12.6 SMP", "timer_hook", NULL);
    linuxdrv_sha256_hex(elf, length, digest);
    assert(linuxdrv_loader_allow_sha256(ctx, digest) == 0);
    assert(linuxdrv_elf_load_buffer(ctx, elf, length, "", 0, &module) == 0);
    assert(linuxdrv_module_init_run(module) == 0);
    callback = (void *)(uintptr_t)module->init_fn;
    active = &timer;
    linuxdrv_timer_init(&timer, callback, 0, "test", NULL);

    /* Reschedule and delete a pending timer without ever executing it. */
    assert(linuxdrv_timer_mod(&timer, linuxdrv_timer_now() + 100) == 0);
    assert(pending(&timer));
    assert(linuxdrv_timer_mod(&timer, linuxdrv_timer_now() + 150) == 1);
    assert(linuxdrv_timer_runtime_fini() == -16);
    assert(linuxdrv_timer_delete(&timer) == 1);
    assert(!pending(&timer) && linuxdrv_timer_delete(&timer) == 0);

    write_word(&mode, 1);
    deadline = linuxdrv_timer_now() + 2;
    assert(linuxdrv_timer_mod(&timer, deadline) == 0);
    await(&calls, 1);
    (void)linuxdrv_timer_delete_sync(&timer);
    assert((long)(__atomic_load_n(&fired_at, __ATOMIC_ACQUIRE) - deadline) >= 0);

    /* Past deadlines are deferred to a subsequent tick, not called inline. */
    write_word(&calls, 0);
    before = linuxdrv_timer_now();
    assert(linuxdrv_timer_mod(&timer, before - 1) == 0);
    assert(timer.words[LDRV_ABI_TIMER_EXPIRES / 8] == before - 1);
    await(&calls, 1);
    (void)linuxdrv_timer_delete_sync(&timer);
    assert((long)(__atomic_load_n(&fired_at, __ATOMIC_ACQUIRE) - before) >= 1);

    /* The running callback re-arms itself on two more real timer ticks. */
    write_word(&mode, 3); write_word(&calls, 0);
    assert(linuxdrv_timer_mod(&timer, linuxdrv_timer_now() + 1) == 0);
    await(&calls, 3);
    (void)linuxdrv_timer_delete_sync(&timer);
    assert(read_word(&calls) == 3 && !pending(&timer));

    /* Even repeated past-deadline re-arms execute at most once per tick. */
    write_word(&mode, 5); write_word(&calls, 0);
    before = linuxdrv_timer_now();
    assert(linuxdrv_timer_mod(&timer, before - 1) == 0);
    await(&calls, 3);
    (void)linuxdrv_timer_delete_sync(&timer);
    assert((long)(__atomic_load_n(&fired_at, __ATOMIC_ACQUIRE) - before) >= 3);

    /* Synchronous cancellation waits for a running callback, then blocks its
     * attempted re-arm and leaves the object safe for caller destruction. */
    write_word(&mode, 2); write_word(&calls, 0);
    assert(linuxdrv_timer_mod(&timer, linuxdrv_timer_now() + 1) == 0);
    await(&entered, 1);
    assert(linuxdrv_timer_runtime_fini() == -16);
    assert(pthread_create(&canceller, NULL, cancel_worker, NULL) == 0);
    await(&cancel_started,1);
    before = __atomic_load_n(&linuxdrv_timer_jiffies, __ATOMIC_ACQUIRE);
    /* Observe the independent clock instead of assuming that a host thread
     * was scheduled within a fixed 20 ms. This helper never drives the clock. */
    await_published_ticks(before,2);
    assert(!read_word(&cancelled));
    write_word(&release_callback, 1);
    assert(pthread_join(canceller, NULL) == 0);
    assert(read_word(&cancelled) && !pending(&timer));
    assert(cancel_result == 0 || cancel_result == 1);
    await_idle();

    /* shutdown forbids re-arming until a fresh initialization. */
    write_word(&mode, 1);
    assert(linuxdrv_timer_mod(&timer, linuxdrv_timer_now() + 100) == 0);
    assert(linuxdrv_timer_shutdown_sync(&timer) == 1);
    assert(linuxdrv_timer_mod(&timer, linuxdrv_timer_now() + 1) == 0 && !pending(&timer));
    linuxdrv_timer_init(&timer, callback, 0, "reinit", NULL);

    /* A callback may free its containing object before returning. */
    active = calloc(1, sizeof(timer)); assert(active);
    linuxdrv_timer_init(active, callback, 0, "self free", NULL);
    write_word(&mode, 4); write_word(&calls, 0);
    assert(linuxdrv_timer_mod(active, linuxdrv_timer_now() + 1) == 0);
    await(&calls, 1); await_idle();
    assert(active == NULL);

    /* Pending callbacks keep executable module pages alive across unload. */
    active = &timer; write_word(&mode, 1);
    assert(linuxdrv_timer_mod(&timer, linuxdrv_timer_now() + 100) == 0);
    assert(linuxdrv_module_unload(module) == LINUXDRV_ERR_BUSY);
    assert(module->state == LINUXDRV_MOD_UNLOADING);
    assert(linuxdrv_timer_delete_sync(&timer) == 1);
    assert(linuxdrv_loader_ctx_destroy(ctx) == 0);
    await_idle();
    assert(linuxdrv_timer_runtime_fini() == 0);
    assert(linuxdrv_timer_runtime_init() == 0);
    assert(linuxdrv_timer_runtime_fini() == 0);
    puts("PASS: real ELF timer expiry/rearm, cancellation/drain, self-free and module lifetime");
    return 0;
}
