/*- SPDX-License-Identifier: BSD-2-Clause
 * Measured Linux allocation profile. No Linux GFP word reaches a native
 * allocator. Heap/page buffers are physically contiguous in the kernel;
 * vmalloc buffers are wired virtual memory. Page handles remain opaque.
 */
#ifndef _KERNEL
#define _POSIX_C_SOURCE 200809L
#endif
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/priority.h>
#include <sys/taskqueue.h>
#include <vm/vm.h>
#include <vm/vm_extern.h>
#include <vm/vm_param.h>
#include <vm/pmap.h>
#if defined(__amd64__)
#include <machine/cpufunc.h>
#endif
MALLOC_DEFINE(M_LINUXDRV_MEMORY,"linuxdrv_memory","Linux binary allocations");
static struct mtx gate;
MTX_SYSINIT(linuxdrv_memory_gate,&gate,"linuxdrv memory",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
#define REQUIRE(x) KASSERT((x),("linuxdrv memory invariant: " #x))
static void *metadata(size_t n) { return malloc(n,M_LINUXDRV_MEMORY,M_NOWAIT|M_ZERO); }
static void metadata_free(void *p) { free(p,M_LINUXDRV_MEMORY); }
#else
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { assert(!pthread_mutex_lock(&gate)); }
static void unlock(void) { assert(!pthread_mutex_unlock(&gate)); }
#define REQUIRE(x) assert(x)
static void *metadata(size_t n) { return calloc(1,n); }
static void metadata_free(void *p) { free(p); }
#endif
#define PAGE_BYTES 4096U
#define HEAP_LIMIT (4U*1024U*1024U)
#define VIRTUAL_LIMIT (64U*1024U*1024U)
#define ZERO_SIZE ((void *)(uintptr_t)16)
#define GFP_ZERO 0x100U
/* Reclaim/IO/FS/HIGH are permission or priority hints. NOWAIT native
 * allocation may fail early even for reclaim-capable requests. NOFAIL,
 * zone/node/accounted/movable/compound-page requests are not supported. */
#define GFP_ALLOWED (0xce0U|GFP_ZERO|0x2000U|0x10000U|0x4000U)
struct memory_owner {
    struct linuxdrv_callback_ref *identity;
    struct linuxdrv_cleanup *cleanup;
    int constructing,in_use;
    struct memory_owner *next;
};
struct allocation {
    void *address,*storage;
    size_t size,capacity;
    unsigned kind,order,busy,pooled;
    struct memory_owner *owner;
    struct allocation *next;
};
static struct memory_owner *owners;
static struct allocation *allocations;
static unsigned transactions,rejections;
#define OWNER_SLOTS 128U
static struct memory_owner owner_pool[OWNER_SLOTS];
#ifdef _KERNEL
#define ATOMIC_SLOTS 256U
static struct allocation atomic_pool[ATOMIC_SLOTS];
static unsigned char atomic_pool_used[ATOMIC_SLOTS];
static void *atomic_buffers;
static struct allocation *retired;
static struct taskqueue *free_queue;
static struct task free_task;
static int atomic_context(void)
{
    if(curthread->td_critnest || curthread->td_intr_nesting_level)return 1;
#if defined(__amd64__)
    return (read_rflags()&0x200)==0;
#else
    return 0;
#endif
}
#endif
static struct memory_owner *owner_allocate(void)
{
    unsigned i;struct memory_owner *o=NULL;
    lock();for(i=0;i<OWNER_SLOTS;i++)if(!owner_pool[i].in_use) {
        o=&owner_pool[i];memset(o,0,sizeof(*o));o->in_use=1;break;
    }
    unlock();return o;
}
static void owner_deallocate(struct memory_owner *o)
{ lock();REQUIRE(o->in_use);o->in_use=0;unlock(); }

/* kmalloc_caches[4][14], only the normal (unaccounted, non-DMA) row is
 * supported. Handles are opaque tokens accepted by cache allocation only;
 * no Linux kmem_cache fields may be dereferenced. */
static const size_t bucket_sizes[14]={0,96,192,8,16,32,64,128,256,512,1024,2048,4096,8192};
#define B(i) (&bucket_sizes[i])
const void *const linuxdrv_memory_caches[56]={0,B(1),B(2),B(3),B(4),B(5),B(6),B(7),B(8),B(9),B(10),B(11),B(12),B(13)};
#undef B
static void reject(void) { lock();rejections++;unlock(); }
unsigned linuxdrv_memory_rejection_count(void) { unsigned n;lock();n=rejections;unlock();return n; }
unsigned linuxdrv_memory_allocation_count(void)
{ unsigned n=0;struct allocation *a;lock();for(a=allocations;a;a=a->next)n++;unlock();return n; }
int linuxdrv_memory_span_valid(const void *address,size_t length)
{
    struct allocation *a;uintptr_t p=(uintptr_t)address,base;int valid=0;
    if(!length)return 1;
    if(!address || length>UINTPTR_MAX-p)return 0;
    lock();
    for(a=allocations;a && !valid;a=a->next) {
        base=(uintptr_t)a->address;
        valid=!a->busy && p>=base && p-base<a->size && length<=a->size-(p-base);
    }
    unlock();return valid;
}
int linuxdrv_memory_quiescent(void) { int q;lock();q=!allocations && !owners && !transactions;
#ifdef _KERNEL
    q=q && !retired;
#endif
    unlock();return q; }
static void release_buffer(struct allocation *a)
{
#ifdef _KERNEL
    if(a->pooled) {
        size_t i=(size_t)(a-atomic_pool);
        lock();REQUIRE(i<ATOMIC_SLOTS && atomic_pool_used[i]);atomic_pool_used[i]=0;unlock();return;
    }
    if(atomic_context()) {
        lock();a->next=retired;retired=a;unlock();
        REQUIRE(free_queue);taskqueue_enqueue(free_queue,&free_task);return;
    }
    if(a->kind==LINUXDRV_MEMORY_VIRTUAL)kmem_free(a->address,a->capacity);
    else if(a->kind==LINUXDRV_MEMORY_HEAP && a->capacity<=PAGE_BYTES)free(a->storage,M_LINUXDRV_MEMORY);
    else contigfree(a->storage,a->capacity,M_LINUXDRV_MEMORY);
#else
    free(a->address);
#endif
    metadata_free(a);
}
#ifdef _KERNEL
static void free_retired(void *arg,int pending)
{
    struct allocation *a;
    (void)arg;(void)pending;
    for(;;) {
        lock();a=retired;if(a) { retired=a->next;transactions++; }unlock();
        if(!a)return;
        release_buffer(a);lock();transactions--;unlock();
    }
}
#endif
void linuxdrv_memory_drain(void)
{
#ifdef _KERNEL
    REQUIRE(!atomic_context());if(free_queue)taskqueue_drain(free_queue,&free_task);
#endif
}
int linuxdrv_memory_runtime_init(void)
{
#ifdef _KERNEL
    if(atomic_buffers)return 0;
    atomic_buffers=kmem_malloc(ATOMIC_SLOTS*PAGE_BYTES,M_WAITOK|M_ZERO);
    if(!atomic_buffers)return -12;
    TASK_INIT(&free_task,0,free_retired,NULL);
    free_queue=taskqueue_create_fast("linuxdrv frees",M_WAITOK,taskqueue_thread_enqueue,&free_queue);
    if(!free_queue || taskqueue_start_threads(&free_queue,1,PI_SOFT+4,"linuxdrv frees")) {
        if(free_queue)taskqueue_free(free_queue);free_queue=NULL;
        kmem_free(atomic_buffers,ATOMIC_SLOTS*PAGE_BYTES);atomic_buffers=NULL;return -12;
    }
#endif
    return 0;
}
int linuxdrv_memory_runtime_fini(void)
{
    linuxdrv_memory_drain();if(!linuxdrv_memory_quiescent())return -16;
#ifdef _KERNEL
    if(free_queue)taskqueue_free(free_queue);free_queue=NULL;
    if(atomic_buffers)kmem_free(atomic_buffers,ATOMIC_SLOTS*PAGE_BYTES);atomic_buffers=NULL;
#endif
    return 0;
}
static void cleanup_owner(void *arg)
{
    struct memory_owner *o=arg,**owner_link;
    struct allocation *retired=NULL,**link,*a;
    lock();
    REQUIRE(!o->constructing);
    for(link=&allocations;*link;) {
        a=*link;
        if(a->owner!=o) { link=&a->next;continue; }
        REQUIRE(!a->busy);
        *link=a->next;a->next=retired;retired=a;
    }
    for(owner_link=&owners;*owner_link!=o;owner_link=&(*owner_link)->next) {}
    *owner_link=o->next;transactions++;unlock();
    while((a=retired)!=NULL) { retired=a->next;release_buffer(a); }
    linuxdrv_cleanup_put(o->cleanup);owner_deallocate(o);
    lock();transactions--;unlock();
}
static int owner_get(const void *site,struct linuxdrv_callback_ref **lease,struct memory_owner **result)
{
    struct memory_owner *o,*fresh;
    int error;
    *result=NULL;*lease=NULL;
    error=linuxdrv_callback_acquire(site,lease);
    if(error==LINUXDRV_ERR_NOENT)return 0; /* Native C clients own their buffers. */
    if(error)return error;
    lock();for(o=owners;o && o->identity!=*lease;o=o->next) {}
    if(o) { error=o->constructing ? -16 : 0;*result=o;unlock();return error; }
    unlock();fresh=owner_allocate();if(!fresh)return -12;
    fresh->identity=*lease;fresh->constructing=1;
    lock();for(o=owners;o && o->identity!=*lease;o=o->next) {}
    if(o) { error=o->constructing ? -16 : 0;*result=o;unlock();owner_deallocate(fresh);return error; }
    fresh->next=owners;owners=fresh;unlock();
    error=linuxdrv_callback_add_cleanup(*lease,cleanup_owner,fresh,&fresh->cleanup);
    lock();
    if(error) {
        struct memory_owner **link;
        for(link=&owners;*link!=fresh;link=&(*link)->next) {} *link=fresh->next;
    } else { fresh->constructing=0;*result=fresh; }
    unlock();if(error)owner_deallocate(fresh);return error;
}
static size_t heap_capacity(size_t size)
{
    size_t capacity=8;
    if(size>64 && size<=96)return 96;
    if(size>128 && size<=192)return 192;
    while(capacity<size)capacity*=2;
    return capacity;
}
void *linuxdrv_memory_alloc(size_t size,unsigned gfp,unsigned kind,unsigned order,const void *site)
{
    struct linuxdrv_callback_ref *lease=NULL;
    struct memory_owner *owner=NULL;
    struct allocation *a=NULL;
    size_t capacity,alignment;
    void *result;
    int error;
    if((gfp & ~GFP_ALLOWED) || kind>LINUXDRV_MEMORY_PAGES ||
        (kind==LINUXDRV_MEMORY_PAGES && (order>10 || size!=((size_t)PAGE_BYTES<<order))) ||
        (kind!=LINUXDRV_MEMORY_PAGES && order) ||
        size>(kind==LINUXDRV_MEMORY_VIRTUAL ? VIRTUAL_LIMIT : HEAP_LIMIT)) { reject();return NULL; }
    if(!size)return kind==LINUXDRV_MEMORY_HEAP ? ZERO_SIZE : NULL;
    capacity=kind==LINUXDRV_MEMORY_HEAP ? heap_capacity(size) : (size+PAGE_BYTES-1)&~(size_t)(PAGE_BYTES-1);
    /* SLUB's 96/192 buckets guarantee 32/64-byte alignment respectively. */
    alignment=8;while(alignment<capacity)alignment*=2;
    if(alignment<PAGE_BYTES && kind!=LINUXDRV_MEMORY_HEAP)alignment=PAGE_BYTES;
    lock();transactions++;unlock();
    error=owner_get(site,&lease,&owner);
    if(error)goto out;
#ifdef _KERNEL
    if(atomic_context() || !(gfp&0x400U)) {
        unsigned i;
        if(!atomic_buffers || kind==LINUXDRV_MEMORY_VIRTUAL || capacity>PAGE_BYTES)goto out;
        lock();for(i=0;i<ATOMIC_SLOTS;i++)if(!atomic_pool_used[i]) {
            atomic_pool_used[i]=1;a=&atomic_pool[i];memset(a,0,sizeof(*a));a->pooled=1;
            a->address=(char *)atomic_buffers+i*PAGE_BYTES;break;
        }
        unlock();
    } else
#endif
        a=metadata(sizeof(*a));
    if(!a)goto out;
    a->size=size;a->capacity=capacity;a->kind=kind;a->order=order;a->owner=owner;
#ifdef _KERNEL
    if(a->pooled)memset(a->address,0,capacity);
    else if(kind==LINUXDRV_MEMORY_HEAP && capacity<=PAGE_BYTES) {
        a->storage=malloc(capacity+alignment-1,M_LINUXDRV_MEMORY,M_NOWAIT|M_ZERO);
        if(a->storage)a->address=(void *)(((uintptr_t)a->storage+alignment-1)&~(uintptr_t)(alignment-1));
    } else if(!curthread->td_critnest && !curthread->td_intr_nesting_level) {
        if(kind==LINUXDRV_MEMORY_VIRTUAL)a->address=kmem_malloc(capacity,M_NOWAIT|M_ZERO);
        else {
            a->storage=contigmalloc(capacity,M_LINUXDRV_MEMORY,M_NOWAIT|M_ZERO,0,~(vm_paddr_t)0,alignment,0);
            /* contigmalloc aligns physical memory, but its KVA mapping only
             * has page alignment. The amd64 direct alias preserves both the
             * CPU and physical order alignment required by Linux. */
#if defined(__amd64__)
            if(a->storage)a->address=(void *)PHYS_TO_DMAP(pmap_kextract((vm_offset_t)a->storage));
#else
            a->address=a->storage;
#endif
        }
    }
#else
    if(posix_memalign(&a->address,alignment,capacity))a->address=NULL;
    if(a->address)memset(a->address,0,capacity);
#endif
    if(!a->address) { metadata_free(a);a=NULL;goto out; }
    lock();a->next=allocations;allocations=a;unlock();
out:
    result=a ? a->address : NULL;
    linuxdrv_callback_release(lease);
    lock();transactions--;unlock();return result;
}
void *linuxdrv_memory_cache_alloc(void *cache,unsigned gfp,size_t size,const void *site)
{
    unsigned i;
    if(!size)return linuxdrv_memory_alloc(0,gfp,LINUXDRV_MEMORY_HEAP,0,site);
    if(size>8192) { reject();return NULL; }
    for(i=1;i<14;i++)if(cache==linuxdrv_memory_caches[i] && heap_capacity(size)==bucket_sizes[i])
        return linuxdrv_memory_alloc(size,gfp,LINUXDRV_MEMORY_HEAP,0,site);
    reject();return NULL;
}
void linuxdrv_memory_free(const void *address,unsigned kind,unsigned order)
{
    struct allocation **link,*a;
    if(!address || address==ZERO_SIZE)return;
    lock();for(link=&allocations;*link && (*link)->address!=address;link=&(*link)->next) {}
    a=*link;
    /* kvfree accepts heap or virtual memory. Page allocations require an
     * exact free_pages order; kfree never releases an unrelated page buffer. */
    if(!a || a->busy || (kind!=LINUXDRV_MEMORY_ANY && a->kind!=kind) ||
        (kind==LINUXDRV_MEMORY_ANY && a->kind==LINUXDRV_MEMORY_PAGES) ||
        (a->kind==LINUXDRV_MEMORY_PAGES && a->order!=order)) { rejections++;unlock();return; }
    *link=a->next;transactions++;unlock();release_buffer(a);
    lock();transactions--;unlock();
}
void *linuxdrv_memory_realloc(const void *address,size_t size,unsigned gfp,const void *site)
{
    struct allocation *a;
    struct linuxdrv_callback_ref *lease=NULL;
    struct memory_owner *owner=NULL;
    void *next=NULL;
    size_t copy;
    int error;
    if(!address || address==ZERO_SIZE)return linuxdrv_memory_alloc(size,gfp,LINUXDRV_MEMORY_HEAP,0,site);
    if(gfp & ~GFP_ALLOWED) { reject();return NULL; }
    error=owner_get(site,&lease,&owner);
    if(error) { linuxdrv_callback_release(lease);return NULL; }
    lock();for(a=allocations;a && a->address!=address;a=a->next) {}
    if(!a || a->busy || a->kind!=LINUXDRV_MEMORY_HEAP || a->owner!=owner) {
        rejections++;unlock();linuxdrv_callback_release(lease);return NULL;
    }
    if(!size) { unlock();linuxdrv_memory_free(address,LINUXDRV_MEMORY_HEAP,0);next=ZERO_SIZE;goto out; }
    a->busy=1;copy=a->size<size ? a->size : size;unlock();
    next=linuxdrv_memory_alloc(size,gfp,LINUXDRV_MEMORY_HEAP,0,site);
    if(next)memcpy(next,address,copy);
    lock();a->busy=0;unlock();
    if(next)linuxdrv_memory_free(address,LINUXDRV_MEMORY_HEAP,0);
out:
    linuxdrv_callback_release(lease);return next;
}
