/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
struct object { uint32_t lock,flags;uintptr_t head; };
static void init(struct object *o) { memset(o,0,sizeof(*o));o->flags=LDRV_ABI_IDA_INIT_FLAGS; }
static int empty(struct object *o) { return !__atomic_load_n(&o->head,__ATOMIC_ACQUIRE); }
static void basics(void)
{
    struct object a,b;int i;unsigned rejected;
    init(&a);init(&b);
    assert(linuxdrv_ida_alloc(NULL,0,1,0xcc0)==-22);
    assert(linuxdrv_ida_alloc(&a,3,2,0xcc0)==-28);
    assert(linuxdrv_ida_alloc(&a,UINT_MAX,UINT_MAX,0xcc0)==-28);
    assert(linuxdrv_ida_alloc(&a,0,5,0x8000)==-22 && empty(&a));
    a.flags=0;assert(linuxdrv_ida_alloc(&a,0,5,0xcc0)==-22);init(&a);
    assert(linuxdrv_ida_alloc(&a,7,7,0x820)==7 && !empty(&a));
    assert(linuxdrv_ida_runtime_fini()==-16);
    assert(linuxdrv_ida_alloc(&a,7,7,0xcc0)==-28);
    rejected=linuxdrv_ida_rejections();
    linuxdrv_ida_free(&b,7);linuxdrv_ida_free(&a,8);linuxdrv_ida_free(&a,UINT_MAX);
    assert(linuxdrv_ida_rejections()==rejected+3 && linuxdrv_ida_id_count()==1);
    linuxdrv_ida_free(&a,7);assert(empty(&a) && linuxdrv_ida_quiescent());
    linuxdrv_ida_free(&a,7);assert(linuxdrv_ida_rejections()==rejected+4);
    for(i=253;i<=258;i++)assert(linuxdrv_ida_alloc(&a,253,258,0xcc0)==i);
    assert(linuxdrv_ida_alloc(&a,253,258,0xcc0)==-28);
    linuxdrv_ida_free(&a,254);linuxdrv_ida_free(&a,256);
    assert(linuxdrv_ida_alloc(&a,253,258,0x820)==254);
    assert(linuxdrv_ida_alloc(&a,253,258,0)==256);
    assert(linuxdrv_ida_alloc(&b,253,258,0xcc0)==253);
    linuxdrv_ida_destroy(&a);linuxdrv_ida_destroy(&b);
    assert(empty(&a) && empty(&b) && linuxdrv_ida_quiescent());
    assert(linuxdrv_ida_alloc(&a,INT_MAX,UINT_MAX,0xcc0)==INT_MAX);
    assert(linuxdrv_ida_alloc(&a,INT_MAX,UINT_MAX,0xcc0)==-28);
    assert(linuxdrv_ida_alloc(&a,0,UINT_MAX,0xcc0)==0);
    assert(linuxdrv_ida_alloc(&a,INT_MAX-1,UINT_MAX,0xcc0)==INT_MAX-1);
    linuxdrv_ida_destroy(&a);assert(empty(&a));
    assert(linuxdrv_ida_alloc(&a,0,0,0x820)==0);
    init(&a);assert(linuxdrv_ida_alloc(&a,0,0,0x820)==-22); /* illegal live reinit does not duplicate IDs */
    linuxdrv_ida_destroy(&a);assert(linuxdrv_ida_quiescent());
}
static void capacity(void)
{
    struct object objects[129],large;unsigned i;
    for(i=0;i<129;i++)init(&objects[i]);
    for(i=0;i<128;i++)assert(linuxdrv_ida_alloc(&objects[i],0,0,0xcc0)==0);
    assert(linuxdrv_ida_alloc(&objects[128],0,0,0xcc0)==-12 && empty(&objects[128]));
    linuxdrv_ida_free(&objects[0],0);
    assert(linuxdrv_ida_alloc(&objects[128],0,0,0xcc0)==0);
    for(i=0;i<129;i++)linuxdrv_ida_destroy(&objects[i]);
    assert(linuxdrv_ida_quiescent());init(&large);
    for(i=0;i<4096;i++)assert(linuxdrv_ida_alloc(&large,i*256,i*256,0x820)==(int)(i*256));
    assert(linuxdrv_ida_alloc(&large,4096*256,4096*256,0xcc0)==-12);
    assert(linuxdrv_ida_id_count()==4096);
    linuxdrv_ida_free(&large,0);
    assert(linuxdrv_ida_alloc(&large,4096*256,4096*256,0xcc0)==4096*256);
    linuxdrv_ida_destroy(&large);assert(empty(&large) && linuxdrv_ida_quiescent());
}
static struct object shared;
static unsigned live[64];
static const void *owner_site;
static void *worker(void *arg)
{
    unsigned n;int id;(void)arg;
    for(n=0;n<1000;n++) {
        do {
            id=owner_site ? linuxdrv_ida_alloc_for(owner_site,&shared,0,63,0x820) : linuxdrv_ida_alloc(&shared,0,63,0x820);
            if(id==-12)sched_yield();
        }while(id==-12);
        assert(id>=0 && id<64 && !__atomic_exchange_n(&live[id],1,__ATOMIC_ACQ_REL));
        assert(__atomic_exchange_n(&live[id],0,__ATOMIC_ACQ_REL));
        linuxdrv_ida_free(&shared,(unsigned)id);
    }
    return NULL;
}
static void threads(void)
{
    pthread_t workers[4];unsigned i;
    unsigned baseline=linuxdrv_ida_id_count();
    init(&shared);memset(live,0,sizeof(live));
    for(i=0;i<4;i++)assert(!pthread_create(&workers[i],NULL,worker,NULL));
    for(i=0;i<4;i++)assert(!pthread_join(workers[i],NULL));
    assert(empty(&shared) && linuxdrv_ida_id_count()==baseline);
}
static int hook(int n) { return n; }
static void owners(void)
{
    unsigned char elf[4096];char digest[65];
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_symbol symbol={"ida_hook",(uintptr_t)hook,0,1,0,0,0};
    size_t len=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"ida owner","BSD","6.12.6 SMP","ida_hook",NULL);
    struct object *o;unsigned pass;
    linuxdrv_sha256_hex(elf,len,digest);assert(ctx && !linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_loader_register_symbols(ctx,&symbol,1));
    for(pass=0;pass<3;pass++) {
        assert(!linuxdrv_elf_load_buffer(ctx,elf,len,"",0,&module));
        o=malloc(sizeof(*o));assert(o);init(o);
        assert(linuxdrv_ida_alloc_for(module->exec_base,o,5,6,0x820)==5);
        assert(!linuxdrv_ida_quiescent());
        if(pass==1)assert(linuxdrv_module_init_run(module)!=0);
        if(pass==2) { owner_site=module->exec_base;threads();owner_site=NULL; }
        free(o); /* consumer storage can die before library-owner GC */
        assert(!linuxdrv_module_unload(module));assert(linuxdrv_ida_quiescent());
    }
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
int main(void)
{
    assert(!linuxdrv_ida_runtime_init());basics();capacity();threads();assert(linuxdrv_ida_quiescent());owners();
    assert(!linuxdrv_ida_runtime_fini());assert(!linuxdrv_ida_runtime_init());assert(!linuxdrv_ida_runtime_fini());
    puts("PASS: sparse IDA inclusive bounds, reuse/empty, exhaustion, concurrency and no-write post-exit cleanup");return 0;
}
