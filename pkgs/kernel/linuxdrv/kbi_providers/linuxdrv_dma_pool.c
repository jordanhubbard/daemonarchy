/*- SPDX-License-Identifier: BSD-2-Clause
 * Binary DMA pools: opaque handles and a bitmap over coherent bus mappings.
 * Pool construction primes one page, retaining the native device even while
 * empty. Cached allocation/free never calls a native allocator or bus_dma.
 */
#include "../include/linuxdrv_core.h"
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_DMA_POOL
#include "linuxdrv_binary_access.h"
#ifdef _KERNEL
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#if defined(__amd64__)
#include <machine/cpufunc.h>
#endif
MALLOC_DEFINE(M_LINUXDRV_DMA_POOL,"linuxdrv_dma_pool","Linux binary DMA pools");
static struct mtx gate;
MTX_SYSINIT(linuxdrv_pool_gate,&gate,"linuxdrv DMA pools",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static void *metadata(size_t n) { return malloc(n,M_LINUXDRV_DMA_POOL,M_NOWAIT|M_ZERO); }
static int atomic_context(void)
{
    if(curthread->td_critnest || curthread->td_intr_nesting_level)return 1;
#if defined(__amd64__)
    return (read_rflags()&0x200)==0;
#else
    return 0;
#endif
}
#else
#include <pthread.h>
#include <assert.h>
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { int e=pthread_mutex_lock(&gate); if(e)abort(); }
static void unlock(void) { int e=pthread_mutex_unlock(&gate); if(e)abort(); }
static void *metadata(size_t n) { return ldrv_zalloc(n); }
static int atomic_context(void) { return 0; }
#endif
#define PAGE_BYTES 4096U
#define MAX_PAGES 256U
#define MAX_POOLS 128U
#define GFP_ALLOWED (0xce0U|0x100U|0x2000U|0x10000U|0x4000U)
struct pool_page {
    void *address;
    uint64_t dma,used[8];
    struct pool_page *next;
};
struct pool {
    void *device;
    uint64_t generation;
    size_t size,stride,boundary;
    struct pool_page *pages;
    struct linuxdrv_cleanup *cleanup;
    unsigned page_count,active,users;
    int constructing,closing,destroying,growing;
    struct pool *next;
};
static struct pool *pools;
static unsigned pool_count,operations,rejections;
static uint64_t generations;
static struct pool *find(void *object)
{ struct pool *p;for(p=pools;p && p!=object;p=p->next){}return p; }
static void reject(void) { lock();rejections++;unlock(); }
unsigned linuxdrv_dma_pool_count(void)
{ unsigned n;lock();n=pool_count;unlock();return n; }
unsigned linuxdrv_dma_pool_rejection_count(void)
{ unsigned n;lock();n=rejections;unlock();return n; }
int linuxdrv_dma_pool_span_valid(const void *address,size_t length)
{
    struct pool *p;struct pool_page *a;uintptr_t value=(uintptr_t)address,base;
    size_t offset,slot,within;int valid=0;
    if(!length)return 1;
    if(!address || length>UINTPTR_MAX-value)return 0;
    lock();
    for(p=pools;p && !valid;p=p->next)if(!p->constructing && !p->destroying) {
        for(a=p->pages;a && !valid;a=a->next) {
            base=(uintptr_t)a->address;
            if(value<base || value-base>=PAGE_BYTES)continue;
            offset=value-base;slot=offset/p->stride;within=offset%p->stride;
            valid=slot<512 && (a->used[slot/64]&(1ULL<<(slot%64))) &&
                within<p->size && length<=p->size-within && length<=PAGE_BYTES-offset;
        }
    }
    unlock();return valid;
}
int linuxdrv_dma_pool_quiescent(void)
{ int q;lock();q=!pools && !operations;unlock();return q; }
static int power_two(size_t n) { return n && !(n&(n-1)); }
/* Retain even a rejected backend mapping if release fails. Its original
 * identity remains in coherent DMA and pool teardown can retry it. */
static struct pool_page *new_page(struct pool *p)
{
    struct pool_page *a=metadata(sizeof(*a));
    if(!a)return NULL;
    a->address=linuxdrv_dma_alloc_pool_page(p->device,p,&a->dma);
    if(!a->address) { ldrv_free(a);return NULL; }
    return a;
}
static int usable(struct pool_page *a)
{ return !(((uintptr_t)a->address|a->dma)&(PAGE_BYTES-1)) && a->dma<=UINT64_MAX-(PAGE_BYTES-1); }
static void release_pool(void *object,uint64_t generation)
{
    struct pool *p,**link;
    struct pool_page *a;
    int error=0;
    lock();p=find(object);
    if(!p || p->generation!=generation) { unlock();return; }
    p->closing=1;
    if(p->constructing || p->active || p->users || p->destroying || p->cleanup) {
        rejections++;unlock();return;
    }
    p->destroying=1;operations++;unlock();
    while((a=p->pages)!=NULL) {
        error=linuxdrv_dma_free_pool_page(p->device,p,a->address,a->dma);
        if(error)break;
        lock();p->pages=a->next;p->page_count--;unlock();ldrv_free(a);
    }
    lock();operations--;
    if(error) { p->destroying=0;rejections++;unlock();return; }
    for(link=&pools;*link!=p;link=&(*link)->next){}
    *link=p->next;pool_count--;unlock();ldrv_free(p);
}
static void owner_cleanup(void *object)
{
    struct pool *p;
    struct linuxdrv_cleanup *cleanup;
    uint64_t generation;
    lock();p=find(object);
    if(!p) { unlock();return; }
    p->closing=1;cleanup=p->cleanup;p->cleanup=NULL;generation=p->generation;unlock();
    linuxdrv_cleanup_put(cleanup);
    release_pool(object,generation);
}
void *linuxdrv_dma_pool_create_for(const void *site,const char *name,void *device,
    size_t size,size_t align,size_t boundary)
{
    struct linuxdrv_callback_ref *lease=NULL;
    struct pool *p;
    struct pool_page *a;
    uint64_t generation;
    int error;
    if(!name || !device || !size || size>PAGE_BYTES || align>PAGE_BYTES ||
        (align && !power_two(align)) || (boundary && !power_two(boundary)) || atomic_context()) {
        reject();return NULL;
    }
    if(align<8)align=8;
    /* Linux may round a block up beyond the requested payload size. */
    if(size<16)size=16;
    size=(size+align-1)&~(align-1);
    if(boundary && boundary<size) { reject();return NULL; }
    error=linuxdrv_callback_acquire(site,&lease);
    if(error && error!=LINUXDRV_ERR_NOENT) { reject();return NULL; }
    p=metadata(sizeof(*p));
    if(!p) { linuxdrv_callback_release(lease);return NULL; }
    p->device=device;p->size=size;p->stride=size;p->boundary=boundary;
    p->constructing=1;
    lock();
    if(pool_count==MAX_POOLS || generations==UINT64_MAX) { unlock();ldrv_free(p);linuxdrv_callback_release(lease);return NULL; }
    generation=p->generation=++generations;
    p->next=pools;pools=p;pool_count++;operations++;unlock();
    a=new_page(p);
    lock();if(a) { p->pages=a;p->page_count=1; }unlock();
    error=a && usable(a) ? 0 : -12;
    if(!error && lease)error=linuxdrv_callback_add_cleanup(lease,owner_cleanup,p,&p->cleanup);
    lock();p->constructing=0;operations--;unlock();
    if(error) { release_pool(p,generation);p=NULL; }
    linuxdrv_callback_release(lease);return p;
}
__attribute__((noinline)) void *linuxdrv_dma_pool_create(const char *name,void *device,
    size_t size,size_t align,size_t boundary)
{ return linuxdrv_dma_pool_create_for(__builtin_return_address(0),name,device,size,align,boundary); }
/* Caller holds gate. Valid blocks have one exact bitmap position; the
 * boundary check uses the bus address, never a CPU physical-address guess. */
static void *take(struct pool *p,struct pool_page *a,uint64_t *dma)
{
    unsigned i;
    if(!usable(a))return NULL;
    for(i=0;(size_t)i*p->stride+p->size<=PAGE_BYTES;i++) {
        size_t offset=(size_t)i*p->stride;
        uint64_t bus=a->dma+offset,bit=1ULL<<(i%64);
        if(a->used[i/64]&bit)continue;
        if(p->boundary && (bus&~(uint64_t)(p->boundary-1))!=
            ((bus+p->size-1)&~(uint64_t)(p->boundary-1)))continue;
        a->used[i/64]|=bit;p->active++;*dma=bus;
        return (char *)a->address+offset;
    }
    return NULL;
}
void *linuxdrv_dma_pool_alloc(void *object,unsigned gfp,uint64_t *dma)
{
    struct pool *p;
    struct pool_page *a;
    void *result=NULL;
    uint64_t bus=0;
    size_t zero_size=0;
    int may_grow=(gfp&0x400U) && !atomic_context();
    if(!dma || (gfp&~GFP_ALLOWED)) { reject();return NULL; }
    lock();p=find(object);
    if(!p || p->constructing || p->closing) { rejections++;unlock();return NULL; }
    p->users++;operations++;
    for(a=p->pages;a && !result;a=a->next)result=take(p,a,&bus);
    if(!result && may_grow && !p->growing && p->page_count<MAX_PAGES) {
        p->growing=1;unlock();a=new_page(p);lock();p->growing=0;
        if(a) {
            a->next=p->pages;p->pages=a;p->page_count++;
            if(!p->closing)result=take(p,a,&bus);
        }
    }
    if(result && (gfp&0x100U))zero_size=p->size;
    unlock();
    if(zero_size)memset(result,0,zero_size);
    lock();p->users--;operations--;unlock();
    if(result)*dma=bus;
    return result;
}
void linuxdrv_dma_pool_free(void *object,void *address,uint64_t dma)
{
    struct pool *p;
    struct pool_page *a;
    size_t offset;
    unsigned i;
    uint64_t bit;
    lock();p=find(object);
    if(!p || p->constructing || p->destroying || !address) { rejections++;unlock();return; }
    for(a=p->pages;a;a=a->next) {
        offset=(uintptr_t)address-(uintptr_t)a->address;
        if(offset>=PAGE_BYTES || offset%p->stride || p->size>PAGE_BYTES-offset)continue;
        i=(unsigned)(offset/p->stride);bit=1ULL<<(i%64);
        if(dma!=a->dma+offset || !(a->used[i/64]&bit))break;
        a->used[i/64]&=~bit;p->active--;unlock();return;
    }
    rejections++;unlock();
}
static void destroy_pool(void *object,uint64_t expected_generation)
{
    struct pool *p;
    struct linuxdrv_cleanup *cleanup;
    uint64_t generation;
    if(!object)return;
    if(atomic_context()) { reject();return; }
    lock();p=find(object);
    if(!p || p->constructing || (expected_generation && p->generation!=expected_generation)) { rejections++;unlock();return; }
    generation=p->generation;
    p->closing=1;cleanup=p->cleanup;
    if(cleanup)linuxdrv_cleanup_get(cleanup);
    unlock();
    if(cleanup) { linuxdrv_cleanup_run(cleanup);linuxdrv_cleanup_put(cleanup); }
    else release_pool(object,generation);
}
void linuxdrv_dma_pool_destroy(void *object) { destroy_pool(object,0); }
void linuxdrv_dma_pool_drain(void)
{
    struct pool *p;
    struct { void *object;uint64_t generation; } pending[MAX_POOLS];
    unsigned n=0,i;
    if(atomic_context()) { reject();return; }
    lock();
    for(p=pools;p;p=p->next)if(p->closing && !p->constructing) {
        pending[n].object=p;pending[n++].generation=p->generation;
    }
    unlock();
    for(i=0;i<n;i++)destroy_pool(pending[i].object,pending[i].generation);
}
