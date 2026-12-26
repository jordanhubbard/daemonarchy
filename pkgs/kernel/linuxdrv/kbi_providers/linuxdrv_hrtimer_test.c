/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define NS 1000000000LL
struct object { uint64_t words[LDRV_ABI_HRTIMER_SIZE/8];unsigned mode,calls,entered,release;int self_cancel;int64_t fired; };
static void *callback;
static unsigned freed;
static unsigned load(unsigned *p) { return __atomic_load_n(p,__ATOMIC_ACQUIRE); }
static void set(unsigned *p,unsigned n) { __atomic_store_n(p,n,__ATOMIC_RELEASE); }
static void pause_one(void) { const struct timespec t={0,1000000};nanosleep(&t,NULL); }
static void await(unsigned *p,unsigned n)
{ int64_t end=linuxdrv_hrtimer_now()+3*NS;while(load(p)<n && linuxdrv_hrtimer_now()<end)pause_one();assert(load(p)>=n); }
static void idle(void)
{ int64_t end=linuxdrv_hrtimer_now()+3*NS;while(!linuxdrv_hrtimer_quiescent() && linuxdrv_hrtimer_now()<end)pause_one();assert(linuxdrv_hrtimer_quiescent()); }
static int queued(struct object *o) { return __atomic_load_n((unsigned char *)o+LDRV_ABI_HRTIMER_STATE,__ATOMIC_ACQUIRE)&1; }
static void init(struct object *o)
{
    memset(o,0,sizeof(*o));linuxdrv_hrtimer_init(o,1,1);
    *(void **)((char *)o+LDRV_ABI_HRTIMER_FN)=callback;
}
static int hook(struct object *o)
{
    unsigned n=__atomic_add_fetch(&o->calls,1,__ATOMIC_ACQ_REL);
    assert(!queued(o));
    o->fired=linuxdrv_hrtimer_now();
    if(o->mode==1 && n<3)linuxdrv_hrtimer_start(o,2000000,200000000,1);
    if(o->mode==2) {
        o->self_cancel=linuxdrv_hrtimer_cancel_checked(o);
        set(&o->entered,1);await(&o->release,1);
        if(n==1)linuxdrv_hrtimer_start(o,NS,0,1); /* cancel must remove this rearm */
    }
    if(o->mode==3) { free(o);set(&freed,1);return 0; }
    if(o->mode==4 && n<3) {
        int64_t next=linuxdrv_hrtimer_now()+2000000;
        __atomic_store_n((int64_t *)((char *)o+LDRV_ABI_HRTIMER_SOFT),next,__ATOMIC_RELEASE);
        __atomic_store_n((int64_t *)((char *)o+LDRV_ABI_HRTIMER_EXPIRES),next,__ATOMIC_RELEASE);
        return 1;
    }
    return 0;
}
struct cancelling { struct object *o;unsigned started,done;int result; };
static void *cancel(void *p)
{ struct cancelling *c=p;set(&c->started,1);c->result=linuxdrv_hrtimer_cancel(c->o);set(&c->done,1);return NULL; }
static void basics(void)
{
    struct object o,*heap;
    int64_t before,soft,hard;
    init(&o);
    assert(linuxdrv_hrtimer_init_checked(NULL,1,1)==-22);
    assert(linuxdrv_hrtimer_init_checked(&o,0,1)==-22);
    assert(linuxdrv_hrtimer_init_checked(&o,1,3)==-22);
    assert(linuxdrv_hrtimer_start_checked(&o,1,0,4)==-22);
    before=linuxdrv_hrtimer_now();linuxdrv_hrtimer_start(&o,2000000,200000000,1);
    soft=*(int64_t *)((char *)&o+LDRV_ABI_HRTIMER_SOFT);hard=*(int64_t *)((char *)&o+LDRV_ABI_HRTIMER_EXPIRES);
    assert(soft>=before+2000000 && hard-soft==200000000);
    assert(linuxdrv_hrtimer_init_checked(&o,1,1)==-16);
    await(&o.calls,1);idle();assert(!queued(&o) && o.fired>=soft);
    init(&o);o.mode=1;linuxdrv_hrtimer_start(&o,1000000,0,1);await(&o.calls,3);idle();
    init(&o);o.mode=4;linuxdrv_hrtimer_start(&o,1000000,0,1);await(&o.calls,3);idle();
    init(&o);linuxdrv_hrtimer_start(&o,NS,0,1);assert(queued(&o));
    assert(linuxdrv_hrtimer_runtime_fini()==-16);
    linuxdrv_hrtimer_start(&o,2*NS,0,1);assert(linuxdrv_hrtimer_count()==1);
    assert(linuxdrv_hrtimer_cancel(&o)==1 && !queued(&o));assert(!linuxdrv_hrtimer_cancel(&o));idle();
    init(&o);linuxdrv_hrtimer_start(&o,0x7fffffffffffffffLL,~0ULL,1);
    assert(*(int64_t *)((char *)&o+LDRV_ABI_HRTIMER_SOFT)==0x7fffffffffffffffLL);
    assert(*(int64_t *)((char *)&o+LDRV_ABI_HRTIMER_EXPIRES)==0x7fffffffffffffffLL);
    assert(linuxdrv_hrtimer_cancel(&o)==1);idle();
    init(&o);linuxdrv_hrtimer_start(&o,(-0x7fffffffffffffffLL-1),0,0);await(&o.calls,1);idle();
    heap=malloc(sizeof(*heap));assert(heap);init(heap);heap->mode=3;
    set(&freed,0);linuxdrv_hrtimer_start(heap,1000000,0,1);await(&freed,1);idle();
}
static void cancellation(void)
{
    struct object blocked,independent;
    struct cancelling c[2];pthread_t workers[2];unsigned i;
    init(&blocked);blocked.mode=2;init(&independent);
    linuxdrv_hrtimer_start(&blocked,1000000,0,1);await(&blocked.entered,1);
    assert(blocked.self_cancel==-35);
    for(i=0;i<2;i++) {
        c[i]=(struct cancelling){&blocked,0,0,0};assert(!pthread_create(&workers[i],NULL,cancel,&c[i]));await(&c[i].started,1);
    }
    {
        int64_t end=linuxdrv_hrtimer_now()+3*NS;
        while(linuxdrv_hrtimer_cancellers(&blocked)!=2 && linuxdrv_hrtimer_now()<end)pause_one();
        assert(linuxdrv_hrtimer_cancellers(&blocked)==2);
    }
    linuxdrv_hrtimer_start(&independent,1000000,0,1);await(&independent.calls,1);
    assert(!load(&c[0].done) && !load(&c[1].done));
    set(&blocked.release,1);
    for(i=0;i<2;i++) { assert(!pthread_join(workers[i],NULL));assert(c[i].result>=0); }
    idle();assert(blocked.calls==1 && !queued(&blocked));
}
static void capacity(void)
{
    struct object objects[129];unsigned i;
    for(i=0;i<129;i++)init(&objects[i]);
    for(i=0;i<128;i++)linuxdrv_hrtimer_start(&objects[i],3600*NS,0,1);
    assert(linuxdrv_hrtimer_start_checked(&objects[128],NS,0,1)==-12);
    assert(!queued(&objects[128]) && linuxdrv_hrtimer_count()==128);
    assert(linuxdrv_hrtimer_cancel(&objects[0])==1);
    assert(!linuxdrv_hrtimer_start_checked(&objects[128],3600*NS,0,1));
    for(i=0;i<129;i++)(void)linuxdrv_hrtimer_cancel(&objects[i]);idle();
}
static struct object shared;
static void *racer(void *p)
{
    unsigned i;uintptr_t n=(uintptr_t)p;
    for(i=0;i<500;i++) {
        if(n&1)(void)linuxdrv_hrtimer_cancel(&shared);
        else linuxdrv_hrtimer_start(&shared,3600*NS,0,1);
    }
    return NULL;
}
static void races(void)
{
    pthread_t workers[4];unsigned i;
    init(&shared);
    for(i=0;i<4;i++)assert(!pthread_create(&workers[i],NULL,racer,(void *)(uintptr_t)i));
    for(i=0;i<4;i++)assert(!pthread_join(workers[i],NULL));
    (void)linuxdrv_hrtimer_cancel(&shared);idle();
}
int main(void)
{
    unsigned char elf[4096];char digest[65];size_t len;
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_symbol symbol={"hr_hook",(uintptr_t)hook,0,1,0,0,0};
    struct t_ehdr *eh=(struct t_ehdr *)elf;struct t_shdr *sections;unsigned char *text;
    struct object pending;
    assert(!linuxdrv_hrtimer_runtime_init());
    len=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"hrtimer_fixture","BSD","6.12.6 SMP","hr_hook",NULL);
    sections=(struct t_shdr *)(elf+eh->e_shoff);text=elf+sections[1].sh_offset;
    /* Preserve the callback argument instead of the fixture's literal 42. */
    if(linuxdrv_host_elf_machine()==LINUXDRV_EM_AARCH64) { uint32_t nop=0xd503201fU;memcpy(text+5*4,&nop,4); }
    else memset(text+1,0x90,5);
    linuxdrv_sha256_hex(elf,len,digest);assert(ctx && !linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_loader_register_symbols(ctx,&symbol,1));
    assert(!linuxdrv_elf_load_buffer(ctx,elf,len,"",0,&module));callback=module->exec_base;
    basics();cancellation();capacity();races();
    init(&pending);linuxdrv_hrtimer_start(&pending,3600*NS,0,1);
    assert(linuxdrv_module_unload(module)==LINUXDRV_ERR_BUSY);
    assert(linuxdrv_hrtimer_cancel(&pending)==1);idle();assert(!linuxdrv_module_unload(module));
    assert(!linuxdrv_loader_ctx_destroy(ctx));assert(!linuxdrv_hrtimer_runtime_fini());
    assert(!linuxdrv_hrtimer_runtime_init());assert(!linuxdrv_hrtimer_runtime_fini());
    puts("PASS: high-resolution deadlines/restart, parallel callbacks, cancel/rearm races, self-free, capacity and module leases");return 0;
}
