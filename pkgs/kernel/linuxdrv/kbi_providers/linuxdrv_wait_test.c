/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
struct head { uint64_t words[3]; };
struct entry { uint64_t words[5]; };
static uint64_t now(void)
{ struct timespec t;assert(!clock_gettime(CLOCK_MONOTONIC,&t));return (uint64_t)t.tv_sec*1000000000ULL+t.tv_nsec; }
static void wait_value(unsigned *p,unsigned value)
{
    uint64_t until=now()+3000000000ULL;
    while(__atomic_load_n(p,__ATOMIC_ACQUIRE)!=value && now()<until)sched_yield();
    assert(__atomic_load_n(p,__ATOMIC_ACQUIRE)==value);
}
static int active(struct head *h)
{ return __atomic_load_n(&h->words[1],__ATOMIC_ACQUIRE)!=(uintptr_t)&h->words[1]; }
static void basics(void)
{
    struct head h,other;struct entry e,second;
    uint64_t begin;long remaining;unsigned rejected;
    linuxdrv_wait_head_init(&h,"head",NULL);linuxdrv_wait_head_init(&other,"other",NULL);
    linuxdrv_wait_entry_init(&e,0);linuxdrv_wait_entry_init(&second,0);
    assert(!active(&h) && !linuxdrv_wait_wake(&h,3,0,NULL));
    assert(!linuxdrv_wait_prepare(&h,&e,2));assert(active(&h));
    assert(!linuxdrv_wait_prepare(&h,&e,2) && linuxdrv_wait_count()==1);
    assert(linuxdrv_wait_prepare(&other,&e,2)==-22);
    assert(linuxdrv_wait_prepare(&other,&second,2)==-16);
    assert(linuxdrv_wait_runtime_fini()==-16);
    assert(!linuxdrv_wait_wake(&h,1,0,NULL) && active(&h));
    assert(!linuxdrv_wait_wake(&h,3,1,NULL) && !active(&h));
    begin=now();remaining=linuxdrv_schedule_timeout(250);
    assert(remaining>200 && remaining<=250 && now()-begin<200000000ULL);
    assert(linuxdrv_wait_count()==1); /* Wake does not release the code lease. */
    linuxdrv_wait_finish(&h,&e);assert(linuxdrv_wait_quiescent());
    assert(!linuxdrv_wait_prepare(&h,&e,2));
    assert(linuxdrv_wait_autoremove(&e,3,0,NULL)==1 && !active(&h));
    assert(linuxdrv_schedule_timeout(LONG_MAX)==LONG_MAX);
    linuxdrv_wait_finish(&h,&e);
    assert(!linuxdrv_wait_prepare(&h,&e,2));
    linuxdrv_wait_wake(&h,3,0,NULL);
    remaining=linuxdrv_schedule_timeout(LONG_MAX-1);
    assert(remaining>LONG_MAX-1000 && remaining<=LONG_MAX-1);
    linuxdrv_wait_finish(&h,&e);
    assert(!linuxdrv_wait_prepare(&h,&e,2));
    begin=now();assert(!linuxdrv_schedule_timeout(2));
    assert(now()-begin>=8000000ULL && now()-begin<2000000000ULL);
    assert(active(&h)); /* Timed-out entries stay linked until finish/reprepare. */
    assert(!linuxdrv_wait_wake(&h,3,0,NULL) && active(&h));
    assert(!linuxdrv_wait_prepare(&h,&e,2));linuxdrv_wait_wake(&h,3,0,NULL);
    assert(linuxdrv_schedule_timeout(250)>200);linuxdrv_wait_finish(&h,&e);
    assert(!active(&h) && linuxdrv_wait_quiescent());
    rejected=linuxdrv_wait_rejections();
    assert(linuxdrv_wait_prepare(&h,&e,1)==-22);
    assert(!linuxdrv_schedule_timeout(-1) && !linuxdrv_schedule_timeout(0));
    assert(linuxdrv_wait_rejections()==rejected+2);
    linuxdrv_schedule();remaining=linuxdrv_schedule_timeout(250);assert(remaining>=0 && remaining<=250);
    linuxdrv_wait_entry_init(&e,2);assert(linuxdrv_wait_prepare(&h,&e,2)==-22);
    assert(linuxdrv_wait_quiescent());
}
struct worker { struct head *head;unsigned flags,started,finished,infinite;long result; };
static void *waiter(void *argument)
{
    struct worker *w=argument;struct entry e;
    linuxdrv_wait_entry_init(&e,(int)w->flags);
    assert(!linuxdrv_wait_prepare(w->head,&e,2));
    __atomic_store_n(&w->started,1,__ATOMIC_RELEASE);
    if(w->infinite) { linuxdrv_schedule();w->result=LONG_MAX; }
    else w->result=linuxdrv_schedule_timeout(500);
    linuxdrv_wait_finish(w->head,&e);
    __atomic_store_n(&w->finished,1,__ATOMIC_RELEASE);return NULL;
}
static void wake_counts(void)
{
    struct head h;struct worker w[4];pthread_t threads[4];unsigned i;
    linuxdrv_wait_head_init(&h,"count",NULL);memset(w,0,sizeof(w));
    for(i=0;i<4;i++) {
        w[i].head=&h;w[i].flags=i>=2;w[i].infinite=i==0;
        assert(!pthread_create(&threads[i],NULL,waiter,&w[i]));wait_value(&w[i].started,1);
    }
    assert(linuxdrv_wait_wake(&h,3,1,NULL)==1);
    for(i=0;i<3;i++)wait_value(&w[i].finished,1);
    assert(!__atomic_load_n(&w[3].finished,__ATOMIC_ACQUIRE) && active(&h));
    assert(linuxdrv_wait_wake(&h,3,0,NULL)==1);
    for(i=0;i<4;i++) { assert(!pthread_join(threads[i],NULL));assert(w[i].result>0); }
    assert(!active(&h) && linuxdrv_wait_quiescent());
}
struct stress { struct head head;unsigned prepared,condition; };
static void *stress_wait(void *arg)
{
    struct stress *s=arg;struct entry e;unsigned i;long timeout;
    linuxdrv_wait_entry_init(&e,0);
    for(i=1;i<=2000;i++) {
        assert(!linuxdrv_wait_prepare(&s->head,&e,2));
        __atomic_store_n(&s->prepared,i,__ATOMIC_RELEASE);timeout=500;
        while(__atomic_load_n(&s->condition,__ATOMIC_ACQUIRE)!=i) {
            timeout=linuxdrv_schedule_timeout(timeout);assert(timeout>0);
            assert(!linuxdrv_wait_prepare(&s->head,&e,2));
        }
        linuxdrv_wait_finish(&s->head,&e);
    }
    return NULL;
}
static void missed_wakeup(void)
{
    struct stress s;pthread_t thread;unsigned i;
    memset(&s,0,sizeof(s));linuxdrv_wait_head_init(&s.head,"race",NULL);
    assert(!pthread_create(&thread,NULL,stress_wait,&s));
    for(i=1;i<=2000;i++) {
        wait_value(&s.prepared,i);__atomic_store_n(&s.condition,i,__ATOMIC_RELEASE);
        linuxdrv_wait_wake(&s.head,3,1,NULL);
    }
    assert(!pthread_join(thread,NULL));assert(linuxdrv_wait_quiescent());
}
static int fixture_hook(int n) { return n; }
static void lifetime(void)
{
    unsigned char elf[4096];char digest[65];
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_symbol hook={"wait_hook",(uintptr_t)fixture_hook,0,1,0,0,0};
    size_t len=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"wait owner","BSD","6.12.6 SMP","wait_hook",NULL);
    struct head h;struct entry e;unsigned pass;
    linuxdrv_sha256_hex(elf,len,digest);assert(ctx && !linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_loader_register_symbols(ctx,&hook,1));
    for(pass=0;pass<2;pass++) {
        assert(!linuxdrv_elf_load_buffer(ctx,elf,len,"",0,&module));
        linuxdrv_wait_head_init(&h,"owned",NULL);linuxdrv_wait_entry_init(&e,0);
        assert(!linuxdrv_wait_prepare_for(module->exec_base,&h,&e,2));
        if(pass)assert(linuxdrv_module_init_run(module)!=0);
        assert(linuxdrv_module_unload(module)==LINUXDRV_ERR_BUSY);
        linuxdrv_wait_wake(&h,3,0,NULL);
        assert(linuxdrv_module_unload(module)==LINUXDRV_ERR_BUSY);
        assert(!linuxdrv_wait_prepare_for(module->exec_base,&h,&e,2)); /* retain existing lease after admission closes */
        linuxdrv_wait_wake(&h,3,0,NULL);linuxdrv_wait_finish(&h,&e);
        assert(linuxdrv_wait_prepare_for(module->exec_base,&h,&e,2)==LINUXDRV_ERR_BUSY);
        assert(!linuxdrv_module_unload(module) && linuxdrv_wait_quiescent());
    }
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
int main(void)
{
    assert(!linuxdrv_wait_runtime_init());basics();wake_counts();missed_wakeup();lifetime();
    assert(!linuxdrv_wait_runtime_fini());assert(!linuxdrv_wait_runtime_init());
    assert(!linuxdrv_wait_runtime_fini());
    puts("PASS: prepared waits, wake-before-sleep, exclusive ordering, timeout/rearm, wake races and unload leases");return 0;
}
