/*- SPDX-License-Identifier: BSD-2-Clause
 * Checked coherent DMA ownership. CPU virtual addresses and device DMA
 * addresses are distinct; only the bus backend may produce the latter.
 */
#include "../include/linuxdrv_core.h"
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_DMA
#include "linuxdrv_binary_access.h"
#ifdef _KERNEL
#include <sys/lock.h>
#include <sys/mutex.h>
MALLOC_DEFINE(M_LINUXDRV_DMA,"linuxdrv_dma","Linux binary coherent DMA");
static struct mtx gate;
MTX_SYSINIT(linuxdrv_dma_gate,&gate,"linuxdrv dma",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
#else
#include <pthread.h>
#include <assert.h>
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { assert(!pthread_mutex_lock(&gate)); }
static void unlock(void) { assert(!pthread_mutex_unlock(&gate)); }
#endif
struct coherent_allocation {
    void *device,*address,*cookie;
    size_t size;
    uint64_t dma;
    const struct linuxdrv_dma_backend *backend;
    int freeing;
    struct coherent_allocation *next;
};
static const struct linuxdrv_dma_backend *backend;
static struct coherent_allocation *allocations;
static unsigned operations,allocation_count,rejections;
static void reject(void) { lock(); rejections++; unlock(); }
unsigned linuxdrv_dma_allocation_count(void)
{ unsigned n; lock(); n=allocation_count; unlock(); return n; }
unsigned linuxdrv_dma_rejection_count(void)
{ unsigned n; lock(); n=rejections; unlock(); return n; }
int linuxdrv_dma_quiescent(void)
{ int q; lock(); q=!allocations && !operations; unlock(); return q; }
int linuxdrv_dma_set_backend(const struct linuxdrv_dma_backend *b)
{
    int error=0;
    if(b && (b->abi_version!=LINUXDRV_DMA_BACKEND_ABI_VERSION || b->struct_size!=sizeof(*b) ||
        !b->set_mask || !b->alloc || !b->free)) return -22;
    lock();
    if(allocations || operations) error=-16;
    else backend=b;
    unlock(); return error;
}
int linuxdrv_dma_set_mask(void *device,uint64_t mask,int coherent)
{
    const struct linuxdrv_dma_backend *b;
    int error;
    /* The selected PCI profile supports contiguous masks of at least 32 bits. */
    if(!device || mask<UINT32_MAX || (mask & (mask+1)) || (coherent!=0 && coherent!=1)) {
        reject(); return -22;
    }
    lock(); b=backend; if(b) operations++; unlock();
    if(!b) { reject(); return -19; }
    error=b->set_mask(device,mask,coherent);
    lock(); operations--; if(error) rejections++; unlock(); return error;
}
void *linuxdrv_dma_alloc_attrs(void *device,size_t size,uint64_t *dma,unsigned gfp,unsigned long attrs)
{
    struct coherent_allocation *a;
    const struct linuxdrv_dma_backend *b;
    int error;
    /* GFP_KERNEL=0xcc0, GFP_ATOMIC=0x820 and their subsets. Metadata and
     * backend allocation never wait; reclaim-capable requests may fail early.
     * NOFAIL, user/highmem/node and DMA attributes require separate support. */
    if(!device || !size || size>SIZE_MAX-4095 || !dma || attrs || (gfp & ~0xce0U)) {
        reject(); return NULL;
    }
    #ifdef _KERNEL
    a=malloc(sizeof(*a),M_LINUXDRV_DMA,M_NOWAIT|M_ZERO);
#else
    a=ldrv_zalloc(sizeof(*a));
#endif
    if(!a) return NULL;
    lock(); b=backend; if(b) operations++; unlock();
    if(!b) { ldrv_free(a); reject(); return NULL; }
    a->device=device; a->size=size; a->backend=b;
    error=b->alloc(device,size,gfp,&a->address,&a->dma,&a->cookie);
    lock();
    if(!error) {
        a->next=allocations; allocations=a; allocation_count++;
        *dma=a->dma;
    } else rejections++;
    operations--; unlock();
    if(error) { ldrv_free(a); return NULL; }
    return a->address;
}
void linuxdrv_dma_free_attrs(void *device,size_t size,void *address,uint64_t dma,unsigned long attrs)
{
    struct coherent_allocation *a,**link;
    int error;
    if(!address) return;
    lock();
    for(a=allocations;a && a->address!=address;a=a->next) {}
    if(!a || a->device!=device || a->size!=size || a->dma!=dma || attrs || a->freeing) {
        rejections++; unlock(); return;
    }
    a->freeing=1; operations++; unlock();
    error=a->backend->free(a->cookie);
    lock();
    if(!error) {
        for(link=&allocations;*link!=a;link=&(*link)->next) {}
        *link=a->next; allocation_count--;
    } else { a->freeing=0; rejections++; }
    operations--; unlock();
    if(!error) ldrv_free(a);
}
void *linuxdrv_dma_alloc_coherent(struct linuxdrv_device *device,size_t size,uint64_t *dma,unsigned gfp)
{ return linuxdrv_dma_alloc_attrs(device,size,dma,gfp,0); }
void linuxdrv_dma_free_coherent(struct linuxdrv_device *device,size_t size,void *address,uint64_t dma)
{ linuxdrv_dma_free_attrs(device,size,address,dma,0); }
