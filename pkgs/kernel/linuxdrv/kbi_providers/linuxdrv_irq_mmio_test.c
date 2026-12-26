/*- SPDX-License-Identifier: BSD-2-Clause
 * Actual relocated callbacks, registration lifetimes and concurrent drains.
 * MMIO uses guarded ordinary memory here; hardware register effects need a
 * separate native device test.
 */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
static unsigned enabled, primary_calls, thread_calls, block_thread, entered, released;
static unsigned load(unsigned *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
static void store(unsigned *p, unsigned v) { __atomic_store_n(p, v, __ATOMIC_RELEASE); }
static void pause_ms(unsigned n)
{ struct timespec t = { n / 1000, (n % 1000) * 1000000 }; (void)nanosleep(&t, NULL); }
static void await(unsigned *p)
{
    unsigned n;
    for (n = 0; n < 3000 && !load(p); n++) pause_ms(1);
    assert(load(p));
}
static int primary(int n)
{
    assert(n == 42);
    if (!load(&enabled)) return 0;
    __atomic_add_fetch(&primary_calls, 1, __ATOMIC_RELAXED);
    return 2;
}
static int threaded(int n)
{
    assert(n == 42);
    if (!load(&enabled)) return 0;
    __atomic_add_fetch(&thread_calls, 1, __ATOMIC_RELAXED);
    if (load(&block_thread)) {
        store(&entered, 1);
        await(&released);
    }
    return 1;
}
static void module_create(struct linuxdrv_loader_ctx **ctx, struct linuxdrv_loaded_module **module,
    struct linuxdrv_kbi_provider *provider)
{
    uint8_t elf[4096]; char digest[65];
    size_t length = build_synthetic_ko(elf, sizeof(elf), linuxdrv_host_elf_machine(),
        "irq_test", "BSD", "6.12.6 SMP", "irq_hook", NULL);
    *ctx = linuxdrv_loader_ctx_create(12); assert(*ctx);
    assert(linuxdrv_loader_register_provider(*ctx, provider) == 0);
    linuxdrv_sha256_hex(elf, length, digest);
    assert(linuxdrv_loader_allow_sha256(*ctx, digest) == 0);
    assert(linuxdrv_elf_load_buffer(*ctx, elf, length, "", 0, module) == 0);
    assert(linuxdrv_module_init_run(*module) == 0);
}
struct operation { struct linuxdrv_irq_callback *callback; unsigned kind, started, done; };
static void *operate(void *argument)
{
    struct operation *o = argument;
    store(&o->started, 1);
    if (o->kind == 0) assert(linuxdrv_irq_callback_thread(o->callback, 91) == 1);
    else if (o->kind == 1) linuxdrv_irq_callback_synchronize(o->callback);
    else linuxdrv_irq_callback_destroy(o->callback);
    store(&o->done, 1); return NULL;
}
static void mmio_test(void)
{
    unsigned char registers[40], data[40];
    unsigned i;
    memset(registers, 0xa5, sizeof(registers));
    linuxdrv_iowrite32(0x12345678, registers + 4);
    assert(registers[3] == 0xa5 && registers[8] == 0xa5);
    assert(registers[4] == 0x78 && registers[5] == 0x56 && registers[7] == 0x12);
    assert(linuxdrv_ioread32(registers + 4) == 0x12345678);
    /* x86 MMIO also permits an unaligned word; do not invoke C alignment UB. */
    linuxdrv_iowrite32(0x89abcdef, registers + 9);
    assert(linuxdrv_ioread32(registers + 9) == 0x89abcdef);
    for (i = 0; i < sizeof(data); i++) data[i] = (unsigned char)i;
    linuxdrv_memcpy_toio(registers + 1, data + 3, 23);
    assert(registers[0] == 0xa5 && registers[24] == 0xa5);
    memset(data, 0x5a, sizeof(data));
    linuxdrv_memcpy_fromio(data + 2, registers + 1, 23);
    for (i = 0; i < 23; i++) assert(data[i + 2] == i + 3);
    assert(data[1] == 0x5a && data[25] == 0x5a);
    linuxdrv_memcpy_toio(NULL, NULL, 0);
    linuxdrv_memcpy_fromio(NULL, NULL, 0);
}
int main(void)
{
    struct linuxdrv_loader_ctx *a_ctx, *b_ctx;
    struct linuxdrv_loaded_module *a, *b;
    struct linuxdrv_irq_callback *q, *only_primary, *only_thread, *bad;
    struct linuxdrv_symbol a_hook = { .name = "irq_hook", .addr = (uintptr_t)(void *)primary, .is_func = 1 };
    struct linuxdrv_symbol b_hook = { .name = "irq_hook", .addr = (uintptr_t)(void *)threaded, .is_func = 1 };
    struct linuxdrv_kbi_provider ap = { .name = "primary", .syms = &a_hook, .sym_count = 1 };
    struct linuxdrv_kbi_provider bp = { .name = "threaded", .syms = &b_hook, .sym_count = 1 };
    struct operation callback, control;
    pthread_t callback_thread, control_thread;
    void *a_fn, *b_fn;
    unsigned i;
    mmio_test();
    assert(linuxdrv_irq_runtime_init() == 0);
    module_create(&a_ctx, &a, &ap); module_create(&b_ctx, &b, &bp);
    a_fn = (void *)(uintptr_t)a->init_fn; b_fn = (void *)(uintptr_t)b->init_fn;
    assert(linuxdrv_irq_callback_create(NULL, NULL, NULL, &bad) == LINUXDRV_ERR_INVAL && !bad);
    assert(linuxdrv_irq_callback_create(a_fn, (void *)threaded, NULL, &bad) == LINUXDRV_ERR_NOENT && !bad);
    assert(linuxdrv_irq_callback_count() == 0);
    assert(linuxdrv_irq_callback_create(a_fn, b_fn, NULL, &q) == 0);
    assert(linuxdrv_irq_callback_create(a_fn, NULL, NULL, &only_primary) == 0);
    assert(linuxdrv_irq_callback_create(NULL, b_fn, NULL, &only_thread) == 0);
    assert(linuxdrv_irq_callback_count() == 3 && linuxdrv_irq_runtime_fini() == LINUXDRV_ERR_BUSY);
    store(&enabled, 1);
    assert(linuxdrv_irq_callback_primary(q, 91) == 2);
    assert(linuxdrv_irq_callback_thread(q, 91) == 1);
    assert(linuxdrv_irq_callback_primary(only_thread, 91) == 2);
    assert(linuxdrv_irq_callback_thread(only_thread, 91) == 1);
    assert(linuxdrv_irq_callback_primary(only_primary, 91) == 2);
    assert(linuxdrv_irq_callback_thread(only_primary, 91) == 0);
    assert(load(&primary_calls) == 2 && load(&thread_calls) == 2);
    assert(linuxdrv_module_unload(a) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_module_unload(b) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_irq_callback_create(a_fn, NULL, NULL, &bad) == LINUXDRV_ERR_BUSY && !bad);
    /* Registered code remains mapped after exit, until native teardown drains. */
    for (i = 0; i < 2; i++) {
        store(&entered, 0); store(&released, 0); store(&block_thread, 1);
        memset(&callback, 0, sizeof(callback)); callback.callback = q;
        assert(pthread_create(&callback_thread, NULL, operate, &callback) == 0);
        await(&entered);
        memset(&control, 0, sizeof(control)); control.callback = q; control.kind = i + 1;
        assert(pthread_create(&control_thread, NULL, operate, &control) == 0);
        await(&control.started); pause_ms(10);
        assert(!load(&control.done) && linuxdrv_irq_callback_count() == 3);
        store(&released, 1);
        assert(pthread_join(callback_thread, NULL) == 0);
        assert(pthread_join(control_thread, NULL) == 0 && load(&control.done));
    }
    linuxdrv_irq_callback_destroy(only_primary);
    linuxdrv_irq_callback_destroy(only_thread);
    assert(linuxdrv_core_irq_registered_count() == 0);
    assert(linuxdrv_loader_ctx_destroy(a_ctx) == 0);
    assert(linuxdrv_loader_ctx_destroy(b_ctx) == 0);
    assert(ap.active_modules == 0 && bp.active_modules == 0);
    assert(linuxdrv_irq_runtime_fini() == 0);
    puts("PASS: foreign IRQ registration leases, primary/thread dispatch, synchronous teardown and MMIO byte bounds");
    return 0;
}
