/*- SPDX-License-Identifier: BSD-2-Clause
 * DMA adapter tests use distinct CPU/DMA addresses and injected free errors;
 * hardware transfer evidence comes from the manual native PCI EDU fixture.
 */
#include "../include/linuxdrv_core.h"
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
struct allocation { void *address; uint64_t dma; };
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static unsigned live,frees;
static int fail_alloc,fail_free,block_alloc,entered,proceed;
static int device;
static int mask(void *d,uint64_t m,int c) { assert(d==&device); assert(m>=UINT32_MAX); assert(c==0 || c==1); return 0; }
static int alloc(void *d,size_t size,unsigned gfp,void **address,uint64_t *dma,void **cookie)
{
    struct allocation *a;
    assert(d==&device); (void)gfp;
    assert(!pthread_mutex_lock(&gate));
    if(block_alloc) { entered=1; pthread_cond_broadcast(&changed); while(!proceed) pthread_cond_wait(&changed,&gate); }
    if(fail_alloc) { pthread_mutex_unlock(&gate); return -12; }
    a=calloc(1,sizeof(*a)); assert(a);
    a->address=calloc(1,size); assert(a->address);
    a->dma=0x70000000ULL+(++live)*0x10000;
    *address=a->address; *dma=a->dma; *cookie=a;
    assert(!pthread_mutex_unlock(&gate)); return 0;
}
static int release(void *cookie)
{
    struct allocation *a=cookie;
    assert(!pthread_mutex_lock(&gate));
    if(fail_free) { pthread_mutex_unlock(&gate); return -16; }
    frees++; live--;
    assert(!pthread_mutex_unlock(&gate)); free(a->address); free(a); return 0;
}
static int no_map(void *d,void *cpu,size_t n,int direction,uint64_t *dma,void **cookie)
{ (void)d;(void)cpu;(void)n;(void)direction;(void)dma;(void)cookie; return -38; }
static int no_sync(void *cookie,int cpu) { (void)cookie;(void)cpu;return -38; }
static int no_classify(const void *address) { (void)address;return -22; }
static const struct linuxdrv_dma_backend backend={
    .abi_version=LINUXDRV_DMA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_dma_backend),
    .set_mask=mask,.alloc=alloc,.free=release,
    .map=no_map,.unmap=release,.sync=no_sync,.classify=no_classify,
};
static void *exercise(void *arg)
{
    unsigned i; (void)arg;
    for(i=0;i<500;i++) {
        uint64_t dma;
        unsigned char *p=linuxdrv_dma_alloc_attrs(&device,8193,&dma,0xcc0,0);
        assert(p && p[0]==0 && p[8192]==0 && (uintptr_t)p!=dma);
        memset(p,0xab,8193);
        linuxdrv_dma_free_attrs(&device,8193,p,dma,0);
    }
    return NULL;
}
int main(void)
{
    struct linuxdrv_dma_backend invalid=backend;
    uint64_t dma=0xdead;
    unsigned char *p;
    unsigned count;
    pthread_t threads[4];
    assert(linuxdrv_dma_quiescent());
    assert(!linuxdrv_dma_alloc_attrs(&device,4096,&dma,0xcc0,0) && dma==0xdead);
    invalid.abi_version++; assert(linuxdrv_dma_set_backend(&invalid)==-22);
    invalid=backend; invalid.struct_size--; assert(linuxdrv_dma_set_backend(&invalid)==-22);
    assert(!linuxdrv_dma_set_backend(&backend));
    assert(linuxdrv_dma_set_mask(NULL,UINT32_MAX,0)==-22);
    assert(linuxdrv_dma_set_mask(&device,0x100000000,0)==-22);
    assert(linuxdrv_dma_set_mask(&device,0xfffffff,0)==-22);
    assert(!linuxdrv_dma_set_mask(&device,0x1fffffffff,0));
    assert(!linuxdrv_dma_set_mask(&device,UINT64_MAX,1));
    assert(!linuxdrv_dma_alloc_attrs(&device,0,&dma,0xcc0,0));
    assert(!linuxdrv_dma_alloc_attrs(&device,SIZE_MAX,&dma,0xcc0,0));
    assert(!linuxdrv_dma_alloc_attrs(&device,4096,&dma,0xcc0,1));
    assert(!linuxdrv_dma_alloc_attrs(&device,4096,&dma,0x1000,0));
    fail_alloc=1; assert(!linuxdrv_dma_alloc_attrs(&device,4096,&dma,0xcc0,0)); fail_alloc=0;
    p=linuxdrv_dma_alloc_attrs(&device,8193,&dma,0xcc0,0); assert(p);
    assert(linuxdrv_dma_span_valid(p,8193));
    assert(linuxdrv_dma_span_valid((char *)p+8192,1));
    assert(!linuxdrv_dma_span_valid((char *)p+8192,2));
    assert(!linuxdrv_dma_span_valid(p,8194));
    assert(!linuxdrv_dma_quiescent() && linuxdrv_dma_allocation_count()==1);
    assert(linuxdrv_dma_set_backend(NULL)==-16);
    count=linuxdrv_dma_rejection_count();
    linuxdrv_dma_free_attrs(&device,8192,p,dma,0);
    linuxdrv_dma_free_attrs(&device,8193,p,dma+1,0);
    linuxdrv_dma_free_attrs(NULL,8193,p,dma,0);
    linuxdrv_dma_free_attrs(&device,8193,p,dma,1);
    assert(linuxdrv_dma_rejection_count()==count+4 && live==1 && frees==0);
    fail_free=1; linuxdrv_dma_free_attrs(&device,8193,p,dma,0);
    assert(live==1 && frees==0 && linuxdrv_dma_set_backend(NULL)==-16);
    fail_free=0; linuxdrv_dma_free_attrs(&device,8193,p,dma,0);
    assert(live==0 && frees==1);
    linuxdrv_dma_free_attrs(&device,8193,p,dma,0); assert(frees==1);
    block_alloc=1;
    assert(!pthread_create(&threads[0],NULL,exercise,NULL));
    pthread_mutex_lock(&gate); while(!entered) pthread_cond_wait(&changed,&gate); pthread_mutex_unlock(&gate);
    assert(!linuxdrv_dma_quiescent() && linuxdrv_dma_set_backend(NULL)==-16);
    pthread_mutex_lock(&gate); proceed=1; block_alloc=0; pthread_cond_broadcast(&changed); pthread_mutex_unlock(&gate);
    assert(!pthread_join(threads[0],NULL));
    for(count=0;count<4;count++) assert(!pthread_create(&threads[count],NULL,exercise,NULL));
    for(count=0;count<4;count++) assert(!pthread_join(threads[count],NULL));
    assert(live==0 && linuxdrv_dma_allocation_count()==0 && linuxdrv_dma_quiescent());
    assert(!linuxdrv_dma_set_backend(NULL));
    puts("PASS: coherent DMA ownership, distinct bus addresses, profile rejection, free retry and backend/unload races");
    return 0;
}
