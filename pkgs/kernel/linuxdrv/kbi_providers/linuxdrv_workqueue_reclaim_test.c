/*- SPDX-License-Identifier: BSD-2-Clause
 * Queue-private forward progress with every bridge allocation forced to fail.
 * Native FreeBSD userspace test; actual callbacks execute from a Linux ELF.
 */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_workqueue.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <time.h>
void *__real_malloc(size_t);
void *__real_calloc(size_t,size_t);
void *__real_realloc(void *,size_t);
void *__wrap_malloc(size_t);
void *__wrap_calloc(size_t,size_t);
void *__wrap_realloc(void *,size_t);
static atomic_uint deny_allocations,allocation_attempts;
static int deny(void)
{
    if(!atomic_load(&deny_allocations))return 0;
    atomic_fetch_add(&allocation_attempts,1);return 1;
}
void *__wrap_malloc(size_t n) { return deny() ? NULL : __real_malloc(n); }
void *__wrap_calloc(size_t n,size_t size) { return deny() ? NULL : __real_calloc(n,size); }
void *__wrap_realloc(void *p,size_t n) { return deny() ? NULL : __real_realloc(p,n); }
struct work { uint64_t words[4];unsigned block,calls; };
static atomic_uint entered,release_blockers;
static void pause_ms(void)
{ struct timespec t={0,1000000};(void)nanosleep(&t,NULL); }
static uint64_t now(void)
{ struct timespec t;assert(!clock_gettime(CLOCK_MONOTONIC,&t));return (uint64_t)t.tv_sec*1000000000ULL+t.tv_nsec; }
static void await(atomic_uint *p,unsigned n)
{
    uint64_t deadline=now()+3000000000ULL;
    while(atomic_load(p)<n && now()<deadline)pause_ms();
    assert(atomic_load(p)>=n);
}
static int hook(int value)
{
    struct work *w=linuxdrv_current_work();assert(value==42);
    if(!w)return 0;
    if(w->block) {
        atomic_fetch_add(&entered,1);
        while(!atomic_load(&release_blockers))pause_ms();
    }
    w->calls++;return 0;
}
static void init_work(struct work *w,const void *callback,unsigned block)
{
    memset(w,0,sizeof(*w));w->words[0]=LDRV_ABI_WORK_INITIAL_DATA;
    w->words[1]=w->words[2]=(uintptr_t)&w->words[1];w->words[3]=(uintptr_t)callback;w->block=block;
}
int main(void)
{
    uint8_t elf[4096];char digest[65];struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *module;struct work blocked[8],item;
    struct linuxdrv_symbol symbol={.name="reclaim_hook",.addr=(uintptr_t)(const void *)&hook,.is_func=1};
    struct linuxdrv_kbi_provider provider={.name="reclaim pressure test",.syms=&symbol,.sym_count=1};
    size_t len=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"reclaim_test","BSD","6.12.6 SMP","reclaim_hook",NULL);
    const void *callback;void *busy,*reclaim;unsigned i;
    assert(!linuxdrv_workqueue_runtime_init());ctx=linuxdrv_loader_ctx_create(12);assert(ctx);
    assert(!linuxdrv_loader_register_provider(ctx,&provider));linuxdrv_sha256_hex(elf,len,digest);
    assert(!linuxdrv_loader_allow_sha256(ctx,digest));assert(!linuxdrv_elf_load_buffer(ctx,elf,len,"",0,&module));
    assert(!linuxdrv_module_init_run(module));callback=(const void *)(uintptr_t)module->init_fn;
    busy=linuxdrv_workqueue_create(callback,"saturated ordinary workers",LDRV_ABI_WQ_UNBOUND,8);assert(busy);
    reclaim=linuxdrv_workqueue_create(callback,"reserved ordered reclaim",LDRV_ABI_WQ_UNBOUND|LDRV_ABI_WQ_ORDERED|LDRV_ABI_WQ_MEM_RECLAIM,1);assert(reclaim);
    for(i=0;i<8;i++) { init_work(&blocked[i],callback,1);assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND,busy,&blocked[i])==1); }
    await(&entered,8);init_work(&item,callback,0);
    atomic_store(&deny_allocations,1);
    for(i=0;i<128;i++) {
        assert(linuxdrv_queue_work(LDRV_ABI_WORK_CPU_UNBOUND,reclaim,&item)==1);
        linuxdrv_flush_workqueue(reclaim);assert(item.calls==i+1);
    }
    atomic_store(&deny_allocations,0);
    assert(!atomic_load(&allocation_attempts));assert(!atomic_load(&release_blockers));
    atomic_store(&release_blockers,1);linuxdrv_drain_workqueue(busy);
    for(i=0;i<8;i++)assert(blocked[i].calls==1);
    linuxdrv_workqueue_destroy(reclaim);linuxdrv_workqueue_destroy(busy);
    assert(!linuxdrv_module_unload(module));assert(!linuxdrv_loader_ctx_destroy(ctx));
    assert(!linuxdrv_workqueue_runtime_fini());
    puts("RECLAIM_PRIVATE_WORKER_PROGRESS_WITH_SATURATED_OTHER_QUEUE_AND_ZERO_ALLOCATIONS_PASS");return 0;
}
