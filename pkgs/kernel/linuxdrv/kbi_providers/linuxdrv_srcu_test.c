/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
struct object { uint64_t words[LDRV_ABI_SRCU_SIZE/8]; };
static struct object object;
static unsigned load(unsigned *p) { return __atomic_load_n(p,__ATOMIC_ACQUIRE); }
static void set(unsigned *p,unsigned n) { __atomic_store_n(p,n,__ATOMIC_RELEASE); }
static uint64_t now(void)
{ struct timespec t;assert(!clock_gettime(CLOCK_MONOTONIC,&t));return (uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec; }
static void pause_one(void) { const struct timespec t={0,1000000};nanosleep(&t,NULL); }
static void await(unsigned *p,unsigned value)
{ uint64_t end=now()+3000000000ULL;while(load(p)!=value && now()<end)pause_one();assert(load(p)==value); }
static void epoch(void *o,unsigned value)
{ uint64_t end=now()+3000000000ULL;while(linuxdrv_srcu_epoch(o)!=value && now()<end)pause_one();assert(linuxdrv_srcu_epoch(o)==value); }
struct gp { void *object;unsigned started,done;int result; };
static void *synchronize(void *p)
{ struct gp *g=p;set(&g->started,1);g->result=linuxdrv_srcu_sync_checked(g->object);set(&g->done,1);return NULL; }
struct reader { void *object;unsigned entered,release; };
static void *reader(void *p)
{
    struct reader *r=p;int idx=linuxdrv_srcu_read_lock(r->object);
    set(&r->entered,1);await(&r->release,1);linuxdrv_srcu_read_unlock(r->object,idx);return NULL;
}
static void bounds(void)
{
    struct object objects[129],copy;
    unsigned i;int idx;
    memset(objects,0x5a,sizeof(objects));copy=objects[0];
    assert(linuxdrv_srcu_init(NULL)==-22);
    for(i=0;i<128;i++)assert(!linuxdrv_srcu_init(&objects[i]));
    assert(linuxdrv_srcu_count()==128 && linuxdrv_srcu_runtime_fini()==-16);
    assert(linuxdrv_srcu_init(&objects[128])==-12);
    assert(linuxdrv_srcu_init(&objects[0])==-22);
    assert(linuxdrv_srcu_read_for(NULL,NULL)==-22);
    idx=linuxdrv_srcu_read_lock(&objects[0]);assert(idx==0);
    assert(linuxdrv_srcu_readers()==1 && linuxdrv_srcu_cleanup_checked(&objects[0])==-16);
    assert(linuxdrv_srcu_sync_checked(&objects[0])==-35);
    assert(linuxdrv_srcu_unlock_checked(&objects[0],2)==-22);
    assert(linuxdrv_srcu_unlock_checked(&objects[1],idx)==-22);
    linuxdrv_srcu_read_unlock(&objects[0],idx);
    assert(linuxdrv_srcu_unlock_checked(&objects[0],idx)==-22);
    for(i=0;i<128;i++) { linuxdrv_srcu_cleanup(&objects[i]);assert(!memcmp(&objects[i],&copy,sizeof(copy))); }
    assert(linuxdrv_srcu_quiescent());
}
static void grace_periods(void)
{
    pthread_t a,b,r;
    struct gp first={&object,0,0,0},second={&object,0,0,0};
    struct reader late={&object,0,0};
    int old,nested;
    assert(!linuxdrv_srcu_init(&object));old=linuxdrv_srcu_read_lock(&object);
    assert(!pthread_create(&a,NULL,synchronize,&first));epoch(&object,1);
    assert(!load(&first.done));
    assert(!pthread_create(&r,NULL,reader,&late));await(&late.entered,1);
    linuxdrv_srcu_read_unlock(&object,old);await(&first.done,1);
    assert(!first.result && !load(&late.release));
    set(&late.release,1);assert(!pthread_join(r,NULL));assert(!pthread_join(a,NULL));
    old=linuxdrv_srcu_read_lock(&object);assert(old==1);
    first=(struct gp){&object,0,0,0};
    assert(!pthread_create(&a,NULL,synchronize,&first));epoch(&object,0);
    assert(!pthread_create(&b,NULL,synchronize,&second));await(&second.started,1);
    nested=linuxdrv_srcu_read_lock(&object);assert(nested==0);
    linuxdrv_srcu_read_unlock(&object,old);await(&first.done,1);epoch(&object,1);
    assert(!load(&second.done));
    linuxdrv_srcu_read_unlock(&object,nested);await(&second.done,1);
    assert(!first.result && !second.result);
    assert(!pthread_join(a,NULL));assert(!pthread_join(b,NULL));
    linuxdrv_srcu_cleanup(&object);assert(linuxdrv_srcu_quiescent());
}
static void *stress_read(void *p)
{
    unsigned i;(void)p;
    for(i=0;i<3000;i++) {
        int a=linuxdrv_srcu_read_lock(&object),b=linuxdrv_srcu_read_lock(&object);
        linuxdrv_srcu_read_unlock(&object,a);linuxdrv_srcu_read_unlock(&object,b);
    }
    return NULL;
}
static void stress(void)
{
    pthread_t workers[4];unsigned i;
    assert(!linuxdrv_srcu_init(&object));
    for(i=0;i<4;i++)assert(!pthread_create(&workers[i],NULL,stress_read,NULL));
    for(i=0;i<500;i++)linuxdrv_srcu_synchronize(&object);
    for(i=0;i<4;i++)assert(!pthread_join(workers[i],NULL));
    assert(!linuxdrv_srcu_readers());linuxdrv_srcu_cleanup(&object);assert(linuxdrv_srcu_quiescent());
}
static int hook(int n) { return n; }
struct unloading { struct linuxdrv_loaded_module *module;unsigned done;int result; };
static void *unload(void *p)
{ struct unloading *u=p;u->result=linuxdrv_module_unload(u->module);set(&u->done,1);return NULL; }
static void lifetime(void)
{
    unsigned char elf[2][4096];char digest[65];size_t len[2];unsigned i,pass;
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *module[2];
    struct linuxdrv_symbol symbol={"srcu_hook",(uintptr_t)hook,0,1,0,0,0};
    struct object *o;
    assert(ctx && !linuxdrv_loader_register_symbols(ctx,&symbol,1));
    for(i=0;i<2;i++) {
        len[i]=build_synthetic_ko(elf[i],sizeof(elf[i]),linuxdrv_host_elf_machine(),i ? "srcu_B" : "srcu_A","BSD","6.12.6 SMP","srcu_hook",NULL);
        linuxdrv_sha256_hex(elf[i],len[i],digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    }
    for(pass=0;pass<3;pass++) {
        int a,b;
        for(i=0;i<2;i++) { int e=linuxdrv_elf_load_buffer(ctx,elf[i],len[i],"",0,&module[i]);if(e)fprintf(stderr,"load pass=%u module=%u error=%d\n",pass,i,e);assert(!e); }
        o=malloc(sizeof(*o));assert(o);memset(o,0x5a,sizeof(*o));
        assert(!linuxdrv_srcu_init_for(module[0]->exec_base,o));
        if(pass==0) {
            a=linuxdrv_srcu_read_for(module[0]->exec_base,o);
            b=linuxdrv_srcu_read_for(module[1]->exec_base,o);assert(a==b && a==0);
            linuxdrv_srcu_read_unlock(o,a);
            assert(linuxdrv_module_unload(module[1])==LINUXDRV_ERR_BUSY);
            linuxdrv_srcu_read_unlock(o,b);assert(!linuxdrv_module_unload(module[1]));
            linuxdrv_srcu_cleanup(o);free(o);assert(!linuxdrv_module_unload(module[0]));
        }else if(pass==1) {
            struct unloading u={module[0],0,0};pthread_t worker;
            uintptr_t key=(uintptr_t)o;uint64_t end;
            a=linuxdrv_srcu_read_for(module[1]->exec_base,o);assert(a==0);
            free(o); /* fallback cleanup cannot dereference the foreign key */
            assert(!pthread_create(&worker,NULL,unload,&u));end=now()+3000000000ULL;
            while(!linuxdrv_srcu_closing((void *)key) && now()<end)pause_one();
            assert(linuxdrv_srcu_closing((void *)key) && !load(&u.done));
            assert(linuxdrv_srcu_read_for(NULL,(void *)key)==-22);
            linuxdrv_srcu_read_unlock((void *)key,a);await(&u.done,1);
            assert(!u.result && !pthread_join(worker,NULL));assert(!linuxdrv_module_unload(module[1]));
        }else {
            assert(linuxdrv_module_init_run(module[0])!=0);
            free(o);assert(!linuxdrv_module_unload(module[0]));assert(!linuxdrv_module_unload(module[1]));
        }
        assert(linuxdrv_srcu_quiescent());
    }
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
int main(void)
{
    assert(!linuxdrv_srcu_runtime_init());bounds();grace_periods();stress();lifetime();
    assert(!linuxdrv_srcu_runtime_fini());assert(!linuxdrv_srcu_runtime_init());assert(!linuxdrv_srcu_runtime_fini());
    puts("PASS: SRCU epoch grace periods, sleeping/nested readers, concurrency, module leases and no-write exit cleanup");return 0;
}
