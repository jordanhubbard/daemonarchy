/*- SPDX-License-Identifier: BSD-2-Clause
 * Distinct CPU/DMA addresses, fault rollback and concurrent lifetime tests.
 * Real bus_dma/bounce transfers are exercised by the manual QEMU ELF fixture.
 */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define A(n) LDRV_ABI_##n
static int device;
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static unsigned calls,live,cpu_syncs,device_syncs;
static int fail_at,fail_unmap,block_map,entered,proceed;
struct mapping { uint64_t dma; void *cpu; size_t size; int direction; };
static int no_mask(void *d,uint64_t mask,int coherent) { (void)d;(void)mask;(void)coherent;return 0; }
static int no_alloc(void *d,size_t size,unsigned gfp,void **address,uint64_t *dma,void **cookie)
{ (void)d;(void)size;(void)gfp;(void)address;(void)dma;(void)cookie;return -12; }
static int release(void *cookie)
{
    struct mapping *m=cookie;
    pthread_mutex_lock(&gate);
    if(fail_unmap) { pthread_mutex_unlock(&gate);return -16; }
    assert(live);live--;pthread_mutex_unlock(&gate);free(m);return 0;
}
static int map(void *d,void *cpu,size_t size,int direction,uint64_t *dma,void **cookie)
{
    struct mapping *m;
    assert(d==&device && cpu && size && direction>=0 && direction<=2);
    pthread_mutex_lock(&gate);
    if(block_map) { entered=1;pthread_cond_broadcast(&changed);while(!proceed) pthread_cond_wait(&changed,&gate); }
    calls++;
    if(fail_at && calls==(unsigned)fail_at) { pthread_mutex_unlock(&gate);return -12; }
    m=calloc(1,sizeof(*m));assert(m);
    m->dma=0x10000000ULL+(uint64_t)calls*0x10000;m->cpu=cpu;m->size=size;m->direction=direction;
    live++;*dma=m->dma;*cookie=m;pthread_mutex_unlock(&gate);return 0;
}
static int sync_map(void *cookie,int cpu)
{
    assert(cookie);
    pthread_mutex_lock(&gate);if(cpu) cpu_syncs++;else device_syncs++;pthread_mutex_unlock(&gate);return 0;
}
static int classify(const void *p) { return p ? 1 : -22; }
static const struct linuxdrv_dma_backend backend={
    .abi_version=LINUXDRV_DMA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_dma_backend),
    .set_mask=no_mask,.alloc=no_alloc,.free=release,.map=map,.unmap=release,.sync=sync_map,.classify=classify,
};
static unsigned char *buffer;
static void *page(unsigned n) { return linuxdrv_page_encode(buffer+n*4096); }
static void make_sg(void *entry,unsigned n,unsigned length,int last)
{
    memset(entry,0,A(SG_SIZE));ldrv_w64(entry,A(SG_PAGE),(uintptr_t)page(n)|(last ? 2U : 0U));
    ldrv_w32(entry,A(SG_LENGTH),length);
}
struct sg_job { void *head; unsigned result; };
static void *map_sg_worker(void *arg)
{
    struct sg_job *job=arg;
    job->result=linuxdrv_dma_map_sg_attrs(&device,job->head,2,0,0);return NULL;
}
static void *exercise(void *arg)
{
    unsigned i;uintptr_t n=(uintptr_t)arg;
    for(i=0;i<300;i++) {
        uint64_t dma=linuxdrv_dma_map_page_attrs(&device,page((unsigned)n),19,31,0,0);
        assert(dma!=UINT64_MAX);linuxdrv_dma_sync_for_cpu(&device,dma,31,0);
        linuxdrv_dma_sync_for_device(&device,dma,31,0);
        linuxdrv_dma_unmap_page_attrs(&device,dma,31,0,0);
    }
    return NULL;
}
int main(void)
{
    unsigned char table[A(SGT_SIZE)]={0},a[A(SG_SIZE)*2],b[A(SG_SIZE)];
    void *pages[3],*sg;
    uint64_t dma;
    unsigned i,rejected;
    pthread_t threads[4];
    struct sg_job job;
    buffer=aligned_alloc(4096,4096*4);assert(buffer);
    assert(!linuxdrv_page_encode(NULL));
    for(i=0;i<4;i++) assert(linuxdrv_page_address(page(i),17,300)==buffer+i*4096+17);
    assert(!linuxdrv_page_address((char *)page(0)+1,0,4));
    assert(!linuxdrv_page_address(page(0),4096,4));
    assert(!linuxdrv_dma_set_backend(&backend));
    assert(linuxdrv_is_vmalloc_addr(buffer));assert(linuxdrv_vmalloc_to_page(buffer)==page(0));
    assert(linuxdrv_dma_map_page_attrs(&device,page(0),0,10,3,0)==UINT64_MAX);
    assert(linuxdrv_dma_map_page_attrs(&device,page(0),0,10,0,1)==UINT64_MAX);
    dma=linuxdrv_dma_map_page_attrs(&device,page(0),27,300,2,0);assert(dma!=UINT64_MAX);
    assert(live==1 && linuxdrv_dma_stream_count()==1 && !linuxdrv_dma_quiescent());
    assert(linuxdrv_dma_set_backend(NULL)==-16);
    rejected=linuxdrv_dma_rejection_count();
    linuxdrv_dma_unmap_page_attrs(&device,dma,299,2,0);
    linuxdrv_dma_unmap_page_attrs(&device,dma,300,1,0);
    linuxdrv_dma_unmap_page_attrs(NULL,dma,300,2,0);
    assert(linuxdrv_dma_rejection_count()==rejected+3 && live==1);
    linuxdrv_dma_sync_for_cpu(&device,dma,300,2);linuxdrv_dma_sync_for_device(&device,dma,300,2);
    assert(cpu_syncs==1 && device_syncs==1);
    fail_unmap=1;linuxdrv_dma_unmap_page_attrs(&device,dma,300,2,0);assert(live==1);
    fail_unmap=0;linuxdrv_dma_unmap_page_attrs(&device,dma,300,2,0);assert(!live);
    assert(!linuxdrv_sg_alloc_table(table,3,0xcc0));sg=ldrv_ptr(table,A(SGT_SGL));assert(sg);
    for(i=0;i<3;i++) make_sg((char *)sg+i*A(SG_SIZE),i,100+i,i==2);
    fail_at=(int)calls+2;
    assert(!linuxdrv_dma_map_sg_attrs(&device,sg,3,1,0) && !live && !linuxdrv_dma_stream_count());
    fail_at=(int)calls+2;fail_unmap=1;
    assert(!linuxdrv_dma_map_sg_attrs(&device,sg,3,1,0) && live==1 && linuxdrv_dma_stream_count()==1);
    linuxdrv_sg_free_table(table);assert(ldrv_ptr(table,A(SGT_SGL))==sg);
    fail_at=0;fail_unmap=0;linuxdrv_dma_unmap_sg_attrs(&device,sg,3,1,0);assert(!live);
    assert(linuxdrv_dma_map_sg_attrs(&device,sg,3,1,0)==3);
    assert(linuxdrv_dma_map_sg_attrs(&device,sg,3,1,0)==0);
    for(i=0;i<3;i++) {
        void *e=(char *)sg+i*A(SG_SIZE);
        assert(ldrv_u64(e,A(SG_DMA)) && ldrv_u32(e,A(SG_DMA_LENGTH))==100+i && ldrv_u32(e,A(SG_LENGTH))==100+i);
    }
    linuxdrv_sg_free_table(table);assert(ldrv_ptr(table,A(SGT_SGL))==sg);
    linuxdrv_dma_unmap_sg_attrs(&device,sg,2,1,0);assert(live==3);
    linuxdrv_dma_unmap_sg_attrs(&device,sg,3,1,0);assert(!live);
    linuxdrv_sg_free_table(table);assert(!ldrv_ptr(table,A(SGT_SGL)));
    /* External chained lists are valid; the chain slot is not a data entry. */
    make_sg(a,0,511,0);make_sg(b,1,277,1);
    memset(a+A(SG_SIZE),0,A(SG_SIZE));ldrv_w64(a+A(SG_SIZE),A(SG_PAGE),(uintptr_t)b|1U);
    assert(linuxdrv_sg_next(a)==b && !linuxdrv_sg_next(b));
    assert(linuxdrv_dma_map_sg_attrs(&device,a,2,0,0)==2);
    linuxdrv_dma_unmap_sg_attrs(&device,a,2,0,0);assert(!live);
    for(i=0;i<3;i++) pages[i]=page(i);
    assert(!linuxdrv_sg_alloc_table_from_pages_segment(table,pages,3,123,9000,2048,0xcc0));
    assert(ldrv_u32(table,A(SGT_NENTS))==5);
    sg=ldrv_ptr(table,A(SGT_SGL));assert(linuxdrv_dma_map_sg_attrs(&device,sg,5,2,0)==5);
    linuxdrv_dma_unmap_sg_attrs(&device,sg,5,2,0);linuxdrv_sg_free_table(table);
    assert(linuxdrv_dma_quiescent());
    assert(!linuxdrv_sg_alloc_table(table,2,0xcc0));sg=ldrv_ptr(table,A(SGT_SGL));
    make_sg(sg,0,64,0);make_sg((char *)sg+A(SG_SIZE),1,65,1);
    job.head=sg;job.result=0;block_map=1;entered=0;proceed=0;
    assert(!pthread_create(&threads[0],NULL,map_sg_worker,&job));
    pthread_mutex_lock(&gate);while(!entered)pthread_cond_wait(&changed,&gate);pthread_mutex_unlock(&gate);
    linuxdrv_sg_free_table(table);assert(ldrv_ptr(table,A(SGT_SGL))==sg);
    assert(!linuxdrv_dma_map_sg_attrs(&device,sg,2,0,0));
    assert(linuxdrv_dma_set_backend(NULL)==-16);
    pthread_mutex_lock(&gate);block_map=0;proceed=1;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&gate);
    assert(!pthread_join(threads[0],NULL) && job.result==2);
    linuxdrv_dma_unmap_sg_attrs(&device,sg,2,0,0);linuxdrv_sg_free_table(table);
    assert(linuxdrv_dma_quiescent());
    block_map=1;entered=0;proceed=0;assert(!pthread_create(&threads[0],NULL,exercise,NULL));
    pthread_mutex_lock(&gate);while(!entered)pthread_cond_wait(&changed,&gate);pthread_mutex_unlock(&gate);
    assert(linuxdrv_dma_set_backend(NULL)==-16 && !linuxdrv_dma_quiescent());
    pthread_mutex_lock(&gate);block_map=0;proceed=1;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&gate);
    assert(!pthread_join(threads[0],NULL));
    for(i=0;i<4;i++) assert(!pthread_create(&threads[i],NULL,exercise,(void *)(uintptr_t)i));
    for(i=0;i<4;i++) assert(!pthread_join(threads[i],NULL));
    assert(!live && linuxdrv_dma_quiescent() && !linuxdrv_sg_allocation_count());
    assert(!linuxdrv_dma_set_backend(NULL));free(buffer);
    puts("PASS: page-token arithmetic, streaming sync/lifetimes, SG chains/geometry, rollback/retry and concurrent backend teardown");
    return 0;
}
