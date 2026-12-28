/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct allocation {void *address;};
static int device,other_device,fail_free;
static unsigned live,frees,ready,go;
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static unsigned char *buffer;
static uint64_t dma_address;
static int mask(void *d,uint64_t m,int c) { (void)d;(void)m;(void)c;return 0; }
static int allocate(void *d,size_t n,unsigned gfp,void **cpu,uint64_t *dma,void **cookie)
{
    struct allocation *a=calloc(1,sizeof(*a));(void)gfp;assert(d==&device && a);
    assert(!posix_memalign(&a->address,4096,n));memset(a->address,0,n);
    *cpu=a->address;*dma=0x12340000;*cookie=a;live++;return 0;
}
static int release(void *cookie)
{
    struct allocation *a=cookie;
    if(fail_free)return -16;
    free(a->address);free(a);live--;frees++;return 0;
}
static int no_map(void *d,void *a,size_t n,int dir,uint64_t *dma,void **cookie)
{ (void)d;(void)a;(void)n;(void)dir;(void)dma;(void)cookie;return -95; }
static int no_sync(void *c,int d) { (void)c;(void)d;return -95; }
static int no_classify(const void *p) { (void)p;return -95; }
static const struct linuxdrv_dma_backend backend={
    .abi_version=LINUXDRV_DMA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_dma_backend),
    .set_mask=mask,.alloc=allocate,.free=release,.map=no_map,.unmap=release,.sync=no_sync,.classify=no_classify,
};
static void *parallel(void *arg)
{
    struct linuxdrv_dma_user_ref *ref;void *mapped;unsigned i=(unsigned)(uintptr_t)arg;
    assert(!linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,0,4096,&ref,&mapped));
    assert(mapped==buffer);pthread_mutex_lock(&gate);ready++;pthread_cond_broadcast(&changed);
    while(!go)pthread_cond_wait(&changed,&gate);
    pthread_mutex_unlock(&gate);
    ((unsigned char *)mapped)[i]=(unsigned char)(i+17);
    assert(!linuxdrv_dma_user_unpin(ref));return NULL;
}
int main(void)
{
    struct linuxdrv_dma_user_ref *one=NULL,*two=NULL,*bad=NULL;void *mapped=NULL;pthread_t threads[8];
    assert(linuxdrv_dma_quiescent() && !linuxdrv_dma_user_mapping_count());
    assert(!linuxdrv_dma_set_backend(&backend));
    buffer=linuxdrv_dma_alloc_attrs(&device,8192,&dma_address,0xcc0,0);assert(buffer && live==1);
    assert(linuxdrv_dma_user_pin(NULL,&other_device,8192,buffer,dma_address,0,4096,&one,&mapped)==-22 && !one);
    assert(linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address+4096,0,4096,&one,&mapped)==-22);
    assert(linuxdrv_dma_user_pin(NULL,&device,4096,buffer,dma_address,0,4096,&one,&mapped)==-22);
    assert(linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,4096,8192,&one,&mapped)==-22);
    assert(linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,1,4096,&one,&mapped)==-22);
    assert(linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,0,0,&one,&mapped)==-22);
    assert(!linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,4096,4096,&one,&mapped) && mapped==buffer+4096);
    assert(!linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,0,4096,&two,&mapped));
    assert(linuxdrv_dma_user_mapping_count()==2 && linuxdrv_dma_set_backend(NULL)==-16);
    assert(!linuxdrv_dma_free_attrs_checked(&device,8192,buffer,dma_address,0));
    assert(live==1 && !frees && !linuxdrv_dma_span_valid(buffer,1));
    assert(linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,0,4096,&bad,&mapped)==-22 && !bad);
    assert(!linuxdrv_dma_user_unpin(two) && live==1);
    fail_free=1;assert(linuxdrv_dma_user_unpin(one)==-16);
    assert(live==1 && !linuxdrv_dma_user_mapping_count() && !linuxdrv_dma_quiescent());
    assert(linuxdrv_dma_drain_retired()==-16 && live==1);
    fail_free=0;assert(!linuxdrv_dma_drain_retired() && !live && frees==1);
    buffer=linuxdrv_dma_alloc_attrs(&device,8192,&dma_address,0xcc0,0);assert(buffer);
    assert(!linuxdrv_dma_user_pin(NULL,&device,8192,buffer,dma_address,0,4096,&one,&mapped));
    assert(!linuxdrv_dma_user_unpin(one) && linuxdrv_dma_span_valid(buffer,8192) && live==1);
    assert(!linuxdrv_dma_free_attrs_checked(&device,8192,buffer,dma_address,0) && !live);
    buffer=linuxdrv_dma_alloc_pool_page(&device,&device,&dma_address);assert(buffer);
    assert(linuxdrv_dma_user_pin(NULL,&device,4096,buffer,dma_address,0,4096,&bad,&mapped)==-22);
    assert(!linuxdrv_dma_free_pool_page(&device,&device,buffer,dma_address) && !live);
    buffer=linuxdrv_dma_alloc_attrs(&device,8192,&dma_address,0xcc0,0);assert(buffer);
    for(unsigned i=0;i<8;i++)assert(!pthread_create(&threads[i],NULL,parallel,(void *)(uintptr_t)i));
    pthread_mutex_lock(&gate);while(ready!=8)pthread_cond_wait(&changed,&gate);
    assert(linuxdrv_dma_user_mapping_count()==8);
    assert(!linuxdrv_dma_free_attrs_checked(&device,8192,buffer,dma_address,0));
    assert(live==1 && !linuxdrv_dma_span_valid(buffer,1));go=1;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&gate);
    for(unsigned i=0;i<8;i++)assert(!pthread_join(threads[i],NULL));
    assert(!live && !linuxdrv_dma_user_mapping_count() && linuxdrv_dma_quiescent());
    assert(!linuxdrv_dma_set_backend(NULL));
    puts("PASS: owned coherent mapping spans, retired-free retention, pending-free failure/retry, pool refusal and eight parallel mapping lifetimes; no user mappings created");return 0;
}
