/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
struct allocation { void *address; };
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static unsigned live,sequence;
static int device,fail_alloc,fail_free,block_alloc,entered,proceed,bad_alignment;
static int mask(void *d,uint64_t m,int c) { (void)d;(void)m;(void)c;return 0; }
static int allocate(void *d,size_t n,unsigned g,void **cpu,uint64_t *dma,void **cookie)
{
    struct allocation *a;
    assert(d==&device && n==4096 && g==0xcc0);
    assert(!pthread_mutex_lock(&gate));
    if(block_alloc) { entered=1;pthread_cond_broadcast(&changed);while(!proceed)pthread_cond_wait(&changed,&gate); }
    if(fail_alloc) { pthread_mutex_unlock(&gate);return -12; }
    a=calloc(1,sizeof(*a));assert(a && !posix_memalign(&a->address,4096,n));
    memset(a->address,0,n);*cpu=a->address;*dma=0x81000000ULL+(++sequence)*8192+bad_alignment;*cookie=a;live++;
    pthread_mutex_unlock(&gate);return 0;
}
static int release(void *cookie)
{
    struct allocation *a=cookie;
    assert(!pthread_mutex_lock(&gate));
    if(fail_free) { pthread_mutex_unlock(&gate);return -16; }
    live--;pthread_mutex_unlock(&gate);free(a->address);free(a);return 0;
}
static int no_map(void *d,void *c,size_t n,int dir,uint64_t *dma,void **cookie)
{ (void)d;(void)c;(void)n;(void)dir;(void)dma;(void)cookie;return -38; }
static int no_sync(void *c,int d) { (void)c;(void)d;return -38; }
static int classify(const void *a) { (void)a;return 0; }
static const struct linuxdrv_dma_backend backend={
    .abi_version=LINUXDRV_DMA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_dma_backend),
    .set_mask=mask,.alloc=allocate,.free=release,.map=no_map,.unmap=release,.sync=no_sync,.classify=classify,
};
static int fixture_hook(int n) { return n; }
static void geometry(void)
{
    void *pool,*p[128],*other,*q;uint64_t dma[128],bus=0xdead;unsigned i,n,rejected;
    assert(!linuxdrv_dma_pool_create("bad",NULL,16,8,0));
    assert(!linuxdrv_dma_pool_create("bad",&device,0,8,0));
    assert(!linuxdrv_dma_pool_create("bad",&device,4097,8,0));
    assert(!linuxdrv_dma_pool_create("bad",&device,32,3,0));
    assert(!linuxdrv_dma_pool_create("bad",&device,32,8192,0));
    assert(!linuxdrv_dma_pool_create("bad",&device,32,8,31));
    assert(!linuxdrv_dma_pool_create("bad",&device,65,8,64));
    fail_alloc=1;assert(!linuxdrv_dma_pool_create("fail",&device,4096,4096,0));fail_alloc=0;
    bad_alignment=fail_free=1;
    assert(!linuxdrv_dma_pool_create("invalid mapping retained",&device,4096,4096,0));
    assert(live==1 && linuxdrv_dma_set_backend(NULL)==-16);
    bad_alignment=fail_free=0;linuxdrv_dma_pool_drain();
    assert(linuxdrv_dma_pool_quiescent() && linuxdrv_dma_quiescent());
    pool=linuxdrv_dma_pool_create("geometry",&device,97,32,256);assert(pool && live==1);
    assert(!linuxdrv_dma_pool_quiescent() && linuxdrv_dma_set_backend(NULL)==-16);
    for(n=0;n<128;n++) {
        dma[n]=0xdead;p[n]=linuxdrv_dma_pool_alloc(pool,0x920,&dma[n]);
        if(!p[n]) { assert(dma[n]==0xdead);break; }
        assert(!((uintptr_t)p[n]&31) && !(dma[n]&31));
        assert((dma[n]&~255ULL)==((dma[n]+96)&~255ULL));
        assert((uintptr_t)p[n]!=dma[n]);
        assert(linuxdrv_dma_pool_span_valid(p[n],128));
        assert(linuxdrv_dma_pool_span_valid((char *)p[n]+127,1));
        assert(!linuxdrv_dma_pool_span_valid((char *)p[n]+127,2));
        assert(!linuxdrv_dma_span_valid(p[n],1));
        for(i=0;i<97;i++)assert(!((unsigned char *)p[n])[i]);
        memset(p[n],0x8b,97);
    }
    assert(n==32 && live==1); /* Cached atomic allocations never grow the pool. */
    assert(!linuxdrv_dma_pool_alloc(pool,0x1000,&bus) && bus==0xdead);
    q=linuxdrv_dma_pool_alloc(pool,0xcc0,&bus);assert(q && live==2);
    linuxdrv_dma_pool_free(pool,q,bus);
    other=linuxdrv_dma_pool_create("other",&device,97,32,256);assert(other);
    rejected=linuxdrv_dma_pool_rejection_count();
    linuxdrv_dma_pool_free(pool,p[0],dma[0]+1);
    linuxdrv_dma_pool_free(pool,(char *)p[0]+1,dma[0]+1);
    linuxdrv_dma_pool_free(other,p[0],dma[0]);
    assert(linuxdrv_dma_pool_rejection_count()==rejected+3);
    for(i=0;i<n;i++)linuxdrv_dma_pool_free(pool,p[i],dma[i]);
    assert(!linuxdrv_dma_pool_span_valid(p[0],1));
    rejected=linuxdrv_dma_pool_rejection_count();linuxdrv_dma_pool_free(pool,p[0],dma[0]);
    assert(linuxdrv_dma_pool_rejection_count()==rejected+1);
    q=linuxdrv_dma_pool_alloc(pool,0x920,&bus);assert(q);
    for(i=0;i<97;i++)assert(!((unsigned char *)q)[i]);
    linuxdrv_dma_pool_free(pool,q,bus);
    linuxdrv_dma_pool_destroy(other);linuxdrv_dma_pool_destroy(pool);
    assert(!live && linuxdrv_dma_pool_quiescent() && linuxdrv_dma_quiescent());
    pool=linuxdrv_dma_pool_create("boundary gaps",&device,65,8,128);assert(pool);
    for(n=0;n<128;n++) {
        p[n]=linuxdrv_dma_pool_alloc(pool,0x820,&dma[n]);if(!p[n])break;
        assert((dma[n]&~127ULL)==((dma[n]+64)&~127ULL));
    }
    assert(n>1 && n<4096/72); /* Some potential slots cross a bus boundary. */
    for(i=0;i<n;i++)linuxdrv_dma_pool_free(pool,p[i],dma[i]);
    linuxdrv_dma_pool_destroy(pool);assert(!live);
}
static void teardown(void)
{
    void *pool=linuxdrv_dma_pool_create("T2 pages",&device,4096,4096,0),*a,*b;
    uint64_t dma,bus=0xdead;unsigned rejected;
    assert(pool);a=linuxdrv_dma_pool_alloc(pool,0x920,&dma);assert(a && !(dma&4095));
    assert(!linuxdrv_dma_pool_alloc(pool,0x820,&bus) && bus==0xdead);
    rejected=linuxdrv_dma_rejection_count();
    linuxdrv_dma_free_attrs(&device,4096,a,dma,0);
    assert(linuxdrv_dma_rejection_count()==rejected+1 && live==1);
    b=linuxdrv_dma_pool_alloc(pool,0xdc0,&bus);assert(b && live==2 && b!=a);
    linuxdrv_dma_pool_destroy(pool);assert(linuxdrv_dma_pool_count()==1 && live==2);
    assert(!linuxdrv_dma_pool_alloc(pool,0xcc0,&bus));
    linuxdrv_dma_pool_free(pool,a,dma);linuxdrv_dma_pool_free(pool,b,bus);
    fail_free=1;linuxdrv_dma_pool_destroy(pool);
    assert(live==2 && !linuxdrv_dma_pool_quiescent() && linuxdrv_dma_set_backend(NULL)==-16);
    fail_free=0;linuxdrv_dma_pool_drain();
    assert(!live && linuxdrv_dma_pool_quiescent() && linuxdrv_dma_quiescent());
}
static void *worker(void *pool)
{
    unsigned i;uint64_t dma;void *p;
    for(i=0;i<1000;i++) {
        p=linuxdrv_dma_pool_alloc(pool,0xdc0,&dma);assert(p);
        memset(p,0xa6,64);linuxdrv_dma_pool_free(pool,p,dma);
    }
    return NULL;
}
static void *grow(void *pool)
{
    uint64_t dma=0xdead;
    assert(!linuxdrv_dma_pool_alloc(pool,0xcc0,&dma) && dma==0xdead);
    return NULL;
}
static void *creator(void *argument)
{
    unsigned i;void *pool;(void)argument;
    for(i=0;i<300;i++) {
        pool=linuxdrv_dma_pool_create("drain race",&device,64,64,0);assert(pool);
        linuxdrv_dma_pool_destroy(pool);
    }
    return NULL;
}
static void *drainer(void *argument)
{
    unsigned i;(void)argument;
    for(i=0;i<2000;i++)linuxdrv_dma_pool_drain();
    return NULL;
}
static void races(void)
{
    void *pool,*p;uint64_t dma;pthread_t threads[4];unsigned i;
    pool=linuxdrv_dma_pool_create("threads",&device,64,64,0);assert(pool);
    for(i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,worker,pool));
    for(i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    linuxdrv_dma_pool_destroy(pool);assert(!live);
    pool=linuxdrv_dma_pool_create("growth",&device,4096,4096,0);assert(pool);
    p=linuxdrv_dma_pool_alloc(pool,0x820,&dma);assert(p);
    block_alloc=1;entered=proceed=0;
    assert(!pthread_create(&threads[0],NULL,grow,pool));
    pthread_mutex_lock(&gate);while(!entered)pthread_cond_wait(&changed,&gate);pthread_mutex_unlock(&gate);
    linuxdrv_dma_pool_destroy(pool);
    assert(!linuxdrv_dma_pool_quiescent() && linuxdrv_dma_set_backend(NULL)==-16);
    pthread_mutex_lock(&gate);proceed=1;block_alloc=0;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&gate);
    assert(!pthread_join(threads[0],NULL));
    linuxdrv_dma_pool_free(pool,p,dma);linuxdrv_dma_pool_drain();assert(!live);
    for(i=0;i<2;i++)assert(!pthread_create(&threads[i],NULL,creator,NULL));
    for(i=2;i<4;i++)assert(!pthread_create(&threads[i],NULL,drainer,NULL));
    for(i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    linuxdrv_dma_pool_drain();assert(!live && linuxdrv_dma_pool_quiescent());
}
static void owners(void)
{
    unsigned char elf[4096];char digest[65];
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_symbol hook={"pool_hook",(uintptr_t)fixture_hook,0,1,0,0,0};
    size_t len=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"pool owner","BSD","6.12.6 SMP","pool_hook",NULL);
    void *pool,*p;uint64_t dma;
    linuxdrv_sha256_hex(elf,len,digest);assert(ctx && !linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_loader_register_symbols(ctx,&hook,1));
    assert(!linuxdrv_elf_load_buffer(ctx,elf,len,"",0,&module));
    pool=linuxdrv_dma_pool_create_for(module->exec_base,"owned",&device,4096,4096,0);assert(pool);
    assert(!linuxdrv_module_unload(module)); /* post-exit cleanup of empty pool */
    assert(!live && linuxdrv_dma_pool_quiescent());
    assert(!linuxdrv_elf_load_buffer(ctx,elf,len,"",0,&module));
    pool=linuxdrv_dma_pool_create_for(module->exec_base,"busy owner",&device,4096,4096,0);assert(pool);
    p=linuxdrv_dma_pool_alloc(pool,0x820,&dma);assert(p);
    assert(!linuxdrv_module_unload(module)); /* retain an orphaned active mapping */
    assert(live==1 && !linuxdrv_dma_pool_quiescent());
    assert(!linuxdrv_dma_pool_alloc(pool,0xcc0,&dma));
    linuxdrv_dma_pool_free(pool,p,dma);linuxdrv_dma_pool_drain();assert(!live);
    assert(!linuxdrv_elf_load_buffer(ctx,elf,len,"",0,&module));
    pool=linuxdrv_dma_pool_create_for(module->exec_base,"failed initializer",&device,4096,4096,0);assert(pool);
    assert(linuxdrv_module_init_run(module)!=0);
    assert(!linuxdrv_module_unload(module));
    assert(!live && linuxdrv_dma_pool_quiescent());
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
int main(void)
{
    assert(!linuxdrv_dma_set_backend(&backend));geometry();teardown();races();owners();
    assert(linuxdrv_dma_pool_quiescent() && linuxdrv_dma_quiescent());
    assert(!linuxdrv_dma_set_backend(NULL));
    puts("PASS: DMA pool geometry, atomic cache, zeroing, ownership, teardown retry, races and module cleanup");return 0;
}
