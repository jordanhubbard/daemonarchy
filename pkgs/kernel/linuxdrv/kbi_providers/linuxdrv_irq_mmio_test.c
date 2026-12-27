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
struct native_barrier_model { unsigned calls,block,entered,release,irq;int error; };
struct synchronize_operation { unsigned irq,started,done;int error; };
static int model_barrier(void *arg)
{
    struct native_barrier_model *b=arg;
    assert(linuxdrv_irq_callback_count()>0); /* Core gate released on reentry. */
    assert(linuxdrv_irq_synchronize(b->irq)==-35); /* Recursive control refuses. */
    __atomic_add_fetch(&b->calls,1,__ATOMIC_RELAXED);
    if(load(&b->block)) { store(&b->entered,1);await(&b->release); }
    return b->error;
}
static void *synchronize_worker(void *arg)
{
    struct synchronize_operation *o=arg;store(&o->started,1);
    o->error=linuxdrv_irq_synchronize(o->irq);store(&o->done,1);return NULL;
}
static void *unbind_worker(void *arg)
{
    struct operation *o=arg;store(&o->started,1);
    linuxdrv_irq_callback_unbind(o->callback);store(&o->done,1);return NULL;
}
static void test_native_barrier_lifetime(struct linuxdrv_irq_callback *q,
    struct linuxdrv_irq_callback *a,struct linuxdrv_irq_callback **b)
{
    struct native_barrier_model first={.irq=91},second={.irq=91},other={.irq=92};
    struct synchronize_operation sync={.irq=91};struct operation unbind={.callback=q};
    pthread_t control,teardown,detach;
    struct operation detached={0};
    assert(!linuxdrv_irq_native_barrier_available());
    assert(linuxdrv_irq_native_barrier(NULL)==-38);
    assert(linuxdrv_irq_callback_bind(q,91,NULL,&first)==-22);
    assert(linuxdrv_irq_callback_bind(q,91,model_barrier,NULL)==-22);
    assert(!linuxdrv_irq_callback_bind(q,91,model_barrier,&first));
    assert(linuxdrv_irq_callback_bind(q,91,model_barrier,&first)==-16);
    assert(!linuxdrv_irq_callback_bind(a,91,model_barrier,&second));
    assert(!linuxdrv_irq_callback_bind(*b,92,model_barrier,&other));
    assert(!linuxdrv_irq_synchronize(999));
    linuxdrv_synchronize_irq(91);
    assert(load(&first.calls)==1 && load(&second.calls)==1 && !load(&other.calls));
    other.error=-5;assert(linuxdrv_irq_synchronize(92)==-5);other.error=0;
    assert(load(&other.calls)==1);
    store(&first.block,1);
    assert(!pthread_create(&control,NULL,synchronize_worker,&sync));await(&first.entered);
    assert(!pthread_create(&teardown,NULL,unbind_worker,&unbind));await(&unbind.started);
    pause_ms(10);assert(!load(&sync.done) && !load(&unbind.done));
    assert(linuxdrv_irq_callback_bind(q,91,model_barrier,&first)==-16);
    assert(linuxdrv_irq_runtime_fini()==LINUXDRV_ERR_BUSY);
    store(&first.release,1);
    assert(!pthread_join(control,NULL) && !sync.error);
    assert(!pthread_join(teardown,NULL) && load(&unbind.done));
    assert(load(&first.calls)==2 && load(&second.calls)==2);
    /* No foreign callback is active: only the borrowed native cookie keeps
     * destroy blocked. Releasing that cookie permits exactly-once teardown. */
    sync=(struct synchronize_operation){.irq=92};
    unbind=(struct operation){.callback=*b,.kind=2};store(&other.block,1);
    assert(!pthread_create(&control,NULL,synchronize_worker,&sync));await(&other.entered);
    detached.callback=*b;
    assert(!pthread_create(&detach,NULL,unbind_worker,&detached));await(&detached.started);
    pause_ms(10);assert(!load(&detached.done));
    assert(!pthread_create(&teardown,NULL,operate,&unbind));await(&unbind.started);
    pause_ms(10);assert(!load(&sync.done) && !load(&unbind.done));
    assert(linuxdrv_irq_callback_count()==3);
    store(&other.release,1);
    assert(!pthread_join(control,NULL) && !sync.error);
    assert(!pthread_join(teardown,NULL));
    assert(!pthread_join(detach,NULL) && load(&detached.done));*b=NULL;
    assert(linuxdrv_irq_callback_count()==2 && !linuxdrv_irq_synchronize(92));
    linuxdrv_irq_callback_unbind(a);
}
struct control_model {
    struct linuxdrv_irq_callback *q;
    unsigned depth,replays,block,entered,release;
};
static int control_barrier(void *arg)
{
    struct control_model *m=arg;
    linuxdrv_irq_callback_synchronize(m->q);return 0;
}
static int model_control(void *arg,int command)
{
    struct control_model *m=arg;
    assert(linuxdrv_irq_control(93,command)==-35);
    if(load(&m->block)) { store(&m->entered,1);await(&m->release); }
    if(command==LINUXDRV_IRQ_DISABLE) {
        m->depth++;(void)linuxdrv_irq_callback_set_mask(m->q,1);
        linuxdrv_irq_callback_synchronize(m->q);
    } else {
        if(!m->depth)return -22;
        if(!--m->depth && linuxdrv_irq_callback_set_mask(m->q,0))m->replays++;
    }
    return 0;
}
static void *control_worker(void *arg)
{
    struct synchronize_operation *o=arg;store(&o->started,1);
    o->error=linuxdrv_irq_control(o->irq,LINUXDRV_IRQ_DISABLE);store(&o->done,1);return NULL;
}
static void test_mask_control(struct linuxdrv_irq_callback *q,struct linuxdrv_irq_callback *other)
{
    struct control_model m={.q=q};struct native_barrier_model b={.irq=93};
    struct synchronize_operation c={.irq=93};struct operation u={.callback=q};
    pthread_t controller,teardown;unsigned calls=load(&thread_calls);
    assert(!linuxdrv_irq_native_replay_available() && linuxdrv_irq_native_replay(NULL)==-95);
    assert(linuxdrv_irq_control(93,0)==-22 && linuxdrv_irq_control(93,LINUXDRV_IRQ_DISABLE)==-19);
    assert(!linuxdrv_irq_callback_bind(q,93,model_barrier,&b));
    assert(linuxdrv_irq_control(93,LINUXDRV_IRQ_DISABLE)==-95);
    linuxdrv_irq_callback_unbind(q);
    assert(!linuxdrv_irq_callback_bind_control(q,93,control_barrier,model_control,&m));
    assert(linuxdrv_irq_control(93,LINUXDRV_IRQ_ENABLE)==-22);
    assert(!linuxdrv_irq_control(93,LINUXDRV_IRQ_DISABLE));
    assert(!linuxdrv_irq_control(93,LINUXDRV_IRQ_DISABLE));
    assert(linuxdrv_irq_mask_snapshot(93)==1);
    assert(linuxdrv_irq_callback_primary(q,93)==1);
    assert(linuxdrv_irq_mask_snapshot(93)==3);
    assert(!linuxdrv_irq_callback_thread(q,93) && calls==load(&thread_calls));
    assert(!linuxdrv_irq_control(93,LINUXDRV_IRQ_ENABLE) && !m.replays);
    assert(!linuxdrv_irq_callback_thread(q,93));
    assert(!linuxdrv_irq_control(93,LINUXDRV_IRQ_ENABLE) && m.replays==1);
    assert(linuxdrv_irq_mask_snapshot(93)==0);
    assert(linuxdrv_irq_callback_thread(q,93)==1 && load(&thread_calls)==calls+1);
    assert(!linuxdrv_irq_control(93,LINUXDRV_IRQ_DISABLE));
    assert(!linuxdrv_irq_control(93,LINUXDRV_IRQ_ENABLE) && m.replays==1);
    /* Multiple registrations refuse before invoking any backend. */
    assert(!linuxdrv_irq_callback_bind(other,93,model_barrier,&b));
    assert(linuxdrv_irq_control(93,LINUXDRV_IRQ_DISABLE)==-95 && !m.depth);
    assert(linuxdrv_irq_mask_snapshot(93)==-95);
    linuxdrv_irq_callback_unbind(other);
    store(&m.block,1);
    assert(!pthread_create(&controller,NULL,control_worker,&c));await(&m.entered);
    assert(!pthread_create(&teardown,NULL,unbind_worker,&u));await(&u.started);
    pause_ms(10);assert(!load(&c.done) && !load(&u.done));
    store(&m.release,1);assert(!pthread_join(controller,NULL) && !c.error);
    assert(!pthread_join(teardown,NULL) && load(&u.done));
    assert(linuxdrv_irq_control(93,LINUXDRV_IRQ_ENABLE)==-19);
    assert(linuxdrv_irq_mask_snapshot(93)==-19);
    (void)linuxdrv_irq_callback_set_mask(q,0);
}
/* Attach a real Linux modversion record without changing the ELF fixture's
 * relocation or executable code. */
static size_t
add_version(uint8_t *buf, size_t used, const char *name, uint64_t crc)
{
    struct t_ehdr eh;
    struct t_shdr sh[11];
    size_t names, record, table;
    memcpy(&eh, buf, sizeof(eh));
    assert(eh.e_shnum == 10);
    memset(sh, 0, sizeof(sh));
    memcpy(sh, buf + eh.e_shoff, 10 * sizeof(sh[0]));
    names = used;
    memcpy(buf + names, buf + sh[9].sh_offset, sh[9].sh_size);
    memcpy(buf + names + sh[9].sh_size, "__versions", 11);
    sh[10].sh_name = (uint32_t)sh[9].sh_size;
    sh[9].sh_offset = names;
    sh[9].sh_size += 11;
    record = (names + sh[9].sh_size + 7) & ~(size_t)7;
    memset(buf + record, 0, 64);
    memcpy(buf + record, &crc, sizeof(crc));
    assert(strlen(name) < 56);
    memcpy(buf + record + 8, name, strlen(name));
    sh[10].sh_type = 1;
    sh[10].sh_offset = record;
    sh[10].sh_size = 64;
    sh[10].sh_addralign = 8;
    table = record + 64;
    memcpy(buf + table, sh, sizeof(sh));
    eh.e_shoff = table;
    eh.e_shnum = 11;
    memcpy(buf, &eh, sizeof(eh));
    return table + sizeof(sh);
}
static void test_kernel_barrier_refusal_one(const char *name,uint32_t crc)
{
    unsigned char elf[4096];char digest[65];struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_symbol symbol={.name=name,.crc=crc,.addr=(uintptr_t)(void *)primary,.is_func=1};
    struct linuxdrv_kbi_provider provider={.name="barrier refusal",.syms=&symbol,.sym_count=1};
    size_t size=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),
        "irq_barrier_missing","BSD","6.12.6 SMP",name,NULL);
    if(crc)size=add_version(elf,size,name,crc);
    assert(ctx && !linuxdrv_loader_register_provider(ctx,&provider));
    linuxdrv_sha256_hex(elf,size,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    assert(linuxdrv_elf_load_buffer(ctx,elf,size,"",0,&module)==LINUXDRV_ERR_NOSYS && !module);
    assert(!provider.active_modules && !linuxdrv_loader_ctx_destroy(ctx));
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
    mmio_test();test_kernel_barrier_refusal_one("synchronize_irq",0);
    test_kernel_barrier_refusal_one("disable_irq",LDRV_ABI_CRC_disable_irq);
    test_kernel_barrier_refusal_one("enable_irq",LDRV_ABI_CRC_enable_irq);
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
    test_native_barrier_lifetime(q,only_primary,&only_thread);
    test_mask_control(q,only_primary);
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
        assert(!load(&control.done) && linuxdrv_irq_callback_count() == 2);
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
    puts("PASS: nested IRQ mask/pending/cookie borrowing, foreign IRQ leases, native barrier/cookie borrowing, shared dispatch, unbind/destroy races, missing-kernel refusal and MMIO bounds");
    return 0;
}
