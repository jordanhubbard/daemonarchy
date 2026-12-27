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
    void *device,*address,*cookie,*pool_owner;
    size_t size;
    uint64_t dma,owner_id;
    unsigned user_refs;
    const struct linuxdrv_dma_backend *backend;
    int freeing;
    struct coherent_allocation *next;
};
static const struct linuxdrv_dma_backend *backend;
static struct coherent_allocation *allocations;
static unsigned operations,allocation_count,rejections,user_mappings;
struct linuxdrv_dma_user_ref { struct coherent_allocation *allocation; };
static int stream_quiescent(void);
static int streams_live(void);
static void reject(void) { lock(); rejections++; unlock(); }
unsigned linuxdrv_dma_allocation_count(void)
{ unsigned n; lock(); n=allocation_count; unlock(); return n; }
int linuxdrv_dma_span_valid(const void *address,size_t length)
{
    struct coherent_allocation *a;uintptr_t p=(uintptr_t)address,base;int valid=0;
    if(!length)return 1;
    if(!address || length>UINTPTR_MAX-p)return 0;
    lock();
    for(a=allocations;a && !valid;a=a->next) {
        base=(uintptr_t)a->address;
        valid=!a->freeing && !a->pool_owner && p>=base && p-base<a->size && length<=a->size-(p-base);
    }
    unlock();return valid;
}
unsigned linuxdrv_dma_rejection_count(void)
{ unsigned n; lock(); n=rejections; unlock(); return n; }
int linuxdrv_dma_quiescent(void)
{ int q; lock(); q=!allocations && !operations && stream_quiescent(); unlock(); return q; }
int linuxdrv_dma_set_backend(const struct linuxdrv_dma_backend *b)
{
    int error=0;
    if(b && (b->abi_version!=LINUXDRV_DMA_BACKEND_ABI_VERSION || b->struct_size!=sizeof(*b) ||
        !b->set_mask || !b->alloc || !b->free || !b->map || !b->unmap || !b->sync || !b->classify)) return -22;
    lock();
    if(allocations || operations || streams_live()) error=-16;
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
static void *alloc_owned(void *device,size_t size,uint64_t *dma,unsigned gfp,unsigned long attrs,void *pool_owner,const void *site)
{
    struct coherent_allocation *a;
    struct linuxdrv_callback_ref *owner=NULL;
    uint64_t owner_id=0;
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
    if(site && !pool_owner) {
        error=linuxdrv_callback_acquire(site,&owner);
        if(error && error!=LINUXDRV_ERR_NOENT) { ldrv_free(a);reject();return NULL; }
        owner_id=linuxdrv_callback_owner_id(owner);
    }
    lock(); b=backend; if(b) operations++; unlock();
    if(!b) { linuxdrv_callback_release(owner);ldrv_free(a); reject(); return NULL; }
    a->device=device; a->size=size; a->backend=b; a->pool_owner=pool_owner; a->owner_id=owner_id;
    error=b->alloc(device,size,gfp,&a->address,&a->dma,&a->cookie);
    lock();
    if(!error) {
        a->next=allocations; allocations=a; allocation_count++;
        *dma=a->dma;
    } else rejections++;
    operations--; unlock();
    linuxdrv_callback_release(owner);
    if(error) { ldrv_free(a); return NULL; }
    return a->address;
}
/* Called without gate, with freeing=2 and one operation reference. */
static int finish_free(struct coherent_allocation *a,int retired)
{
    struct coherent_allocation **link;int error=a->backend->free(a->cookie);
    lock();
    if(!error) {
        for(link=&allocations;*link!=a;link=&(*link)->next) {}
        *link=a->next;allocation_count--;
    } else { a->freeing=retired ? 1 : 0;rejections++; }
    operations--;unlock();if(!error)ldrv_free(a);return error;
}
static int free_owned(void *device,size_t size,void *address,uint64_t dma,unsigned long attrs,void *pool_owner)
{
    struct coherent_allocation *a;
    if(!address)return 0;
    lock();for(a=allocations;a && a->address!=address;a=a->next) {}
    if(!a || a->device!=device || a->size!=size || a->dma!=dma || attrs || a->freeing || a->pool_owner!=pool_owner) {
        rejections++;unlock();return -22;
    }
    if(a->user_refs) { a->freeing=1;unlock();return 0; }
    a->freeing=2;operations++;unlock();return finish_free(a,0);
}
unsigned linuxdrv_dma_user_mapping_count(void)
{ unsigned n;lock();n=user_mappings;unlock();return n; }
int linuxdrv_dma_user_pin(struct linuxdrv_callback_ref *owner,void *device,size_t size,
    void *address,uint64_t dma,size_t offset,size_t length,struct linuxdrv_dma_user_ref **out,void **mapped)
{
    struct coherent_allocation *a;struct linuxdrv_dma_user_ref *ref;int error=0;
    uint64_t identity=linuxdrv_callback_owner_id(owner);
    if(!out || !mapped)return -22;
    *out=NULL;*mapped=NULL;
    if(!device || !address || !size || !length || offset>size || length>size-offset ||
        size>UINTPTR_MAX-(uintptr_t)address ||
        (((uintptr_t)address|dma|size|offset|length)&4095U))return -22;
#ifdef _KERNEL
    if(!identity)return -22;
    ref=malloc(sizeof(*ref),M_LINUXDRV_DMA,M_NOWAIT|M_ZERO);
#else
    ref=ldrv_zalloc(sizeof(*ref));
#endif
    if(!ref)return -12;
    lock();for(a=allocations;a && a->address!=address;a=a->next) {}
    if(!a || a->freeing || a->pool_owner || a->device!=device || a->size!=size || a->dma!=dma || a->owner_id!=identity)error=-22;
    else if(a->user_refs==UINT32_MAX || user_mappings==UINT32_MAX)error=-75;
    else { a->user_refs++;user_mappings++;ref->allocation=a;*out=ref;*mapped=(char *)address+offset; }
    if(error)rejections++;
    unlock();if(error)ldrv_free(ref);return error;
}
int linuxdrv_dma_user_unpin(struct linuxdrv_dma_user_ref *ref)
{
    struct coherent_allocation *a;int finish=0;
    if(!ref)return -22;
    a=ref->allocation;lock();
    /* A mapping cookie is private and is consumed exactly once. */
    a->user_refs--;user_mappings--;
    if(!a->user_refs && a->freeing==1) { a->freeing=2;operations++;finish=1; }
    unlock();ldrv_free(ref);return finish ? finish_free(a,1) : 0;
}
int linuxdrv_dma_drain_retired(void)
{
    struct coherent_allocation *a;int error;
    for(;;) {
        lock();for(a=allocations;a && (a->freeing!=1 || a->user_refs);a=a->next) {}
        if(a) { a->freeing=2;operations++; }
        unlock();if(!a)return 0;
        error=finish_free(a,1);if(error)return error;
    }
}
void *linuxdrv_dma_alloc_attrs(void *device,size_t size,uint64_t *dma,unsigned gfp,unsigned long attrs)
{ return alloc_owned(device,size,dma,gfp,attrs,NULL,__builtin_return_address(0)); }
void linuxdrv_dma_free_attrs(void *device,size_t size,void *address,uint64_t dma,unsigned long attrs)
{ (void)free_owned(device,size,address,dma,attrs,NULL); }
int linuxdrv_dma_free_attrs_checked(void *device,size_t size,void *address,uint64_t dma,unsigned long attrs)
{ return free_owned(device,size,address,dma,attrs,NULL); }
/* Pool pages cannot be released through the ordinary coherent-free ABI. */
void *linuxdrv_dma_alloc_pool_page(void *device,void *owner,uint64_t *dma)
{ return owner ? alloc_owned(device,4096,dma,0xcc0,0,owner,NULL) : NULL; }
int linuxdrv_dma_free_pool_page(void *device,void *owner,void *address,uint64_t dma)
{ return owner ? free_owned(device,4096,address,dma,0,owner) : -22; }
void *linuxdrv_dma_alloc_coherent(struct linuxdrv_device *device,size_t size,uint64_t *dma,unsigned gfp)
{ return alloc_owned(device,size,dma,gfp,0,NULL,__builtin_return_address(0)); }
void linuxdrv_dma_free_coherent(struct linuxdrv_device *device,size_t size,void *address,uint64_t dma)
{ linuxdrv_dma_free_attrs(device,size,address,dma,0); }

/* The pinned T2 module only computes/compares page handles and passes them to
 * DMA/SG APIs: it does not dereference struct page fields. Model its inline
 * x86 page arithmetic as a reversible CPU-virtual page number, never a device
 * address or native vm_page pointer. No Linux physical-PFN interface is implied.
 * High handles may be noncanonical; they must never be dereferenced. */
#include "linuxdrv_abi_6_12_6_x86_64.h"
#define A(n) LDRV_ABI_##n
#define MAX_SG 16384U
const uint64_t linuxdrv_page_offset_base=0;
const uint64_t linuxdrv_vmemmap_base=0xffffea0000000000ULL;
const uint64_t linuxdrv_phys_base=0xffffffff80000000ULL;
struct sg_allocation {
    void *array;
    unsigned count,users;
    struct sg_allocation *next;
};
struct stream_item {
    void *entry,*cpu,*cookie;
    uint64_t dma;
    size_t size;
    struct sg_allocation *sg_owner;
    int mapped;
};
struct stream_mapping {
    void *device,*key;
    const struct linuxdrv_dma_backend *backend;
    unsigned count;
    int scatter,direction,busy;
    struct stream_mapping *next;
    struct stream_item items[];
};
static struct stream_mapping *streams;
static struct sg_allocation *sg_allocations;
static unsigned stream_count,sg_count;
static int streams_live(void) { return streams!=NULL; }
static int stream_quiescent(void) { return !streams && !sg_allocations; }
unsigned linuxdrv_dma_stream_count(void)
{ unsigned n; lock(); n=stream_count; unlock(); return n; }
unsigned linuxdrv_sg_allocation_count(void)
{ unsigned n; lock(); n=sg_count; unlock(); return n; }
static void *allocate_nowait(size_t size)
{
#ifdef _KERNEL
    return malloc(size,M_LINUXDRV_DMA,M_NOWAIT|M_ZERO);
#else
    return ldrv_zalloc(size);
#endif
}
void *linuxdrv_page_encode(const void *address)
{
    uint64_t v=(uintptr_t)address;
    if(v<4096) return NULL;
    return (void *)(uintptr_t)(linuxdrv_vmemmap_base+((v>>12)<<6));
}
void *linuxdrv_page_address(const void *page,size_t offset,size_t size)
{
    uint64_t p=(uintptr_t)page-linuxdrv_vmemmap_base,address;
    if(!page || (p&63) || p>((UINT64_MAX>>12)<<6) || offset>=4096 || !size) return NULL;
    address=((p>>6)<<12)+offset;
    if(address<4096 || size-1>UINT64_MAX-address) return NULL;
    return (void *)(uintptr_t)address;
}
static int classify(const void *address)
{
    const struct linuxdrv_dma_backend *b;
    int result;
    lock(); b=backend; if(b) operations++; unlock();
    if(!b) return -19;
    result=b->classify(address);
    lock(); operations--; unlock(); return result;
}
int linuxdrv_is_vmalloc_addr(const void *address)
{ return classify(address)==1; }
void *linuxdrv_vmalloc_to_page(const void *address)
{ return classify(address)==1 ? linuxdrv_page_encode(address) : NULL; }
void *linuxdrv_sg_next(void *entry)
{
    uintptr_t page;
    if(!entry) return NULL;
    page=(uintptr_t)ldrv_ptr(entry,A(SG_PAGE));
    if(page&2) return NULL;
    entry=(char *)entry+A(SG_SIZE);
    page=(uintptr_t)ldrv_ptr(entry,A(SG_PAGE));
    return (page&1) ? (void *)(page&~(uintptr_t)3) : entry;
}
static struct sg_allocation *sg_owner(void *entry)
{
    struct sg_allocation *a;
    for(a=sg_allocations;a;a=a->next) {
        uintptr_t p=(uintptr_t)entry-(uintptr_t)a->array;
        if(p<(size_t)a->count*A(SG_SIZE) && !(p%A(SG_SIZE))) return a;
    }
    return NULL;
}
int linuxdrv_sg_alloc_table(void *table,unsigned count,unsigned gfp)
{
    struct sg_allocation *a;
    if(table) memset(table,0,A(SGT_SIZE));
    if(!table || !count || count>MAX_SG || (gfp&~0xce0U)) { reject(); return -22; }
    a=allocate_nowait(sizeof(*a));
    if(!a) return -12;
    a->array=allocate_nowait((size_t)count*A(SG_SIZE));
    if(!a->array) { ldrv_free(a); return -12; }
    a->count=count;
    ldrv_w64((char *)a->array+(count-1)*A(SG_SIZE),A(SG_PAGE),2);
    lock(); a->next=sg_allocations; sg_allocations=a; sg_count++; unlock();
    ldrv_wp(table,A(SGT_SGL),a->array);
    ldrv_w32(table,A(SGT_NENTS),count); ldrv_w32(table,A(SGT_ORIG),count);
    return 0;
}
void linuxdrv_sg_free_table(void *table)
{
    struct sg_allocation *a,**link;
    void *array;
    if(!table) return;
    array=ldrv_ptr(table,A(SGT_SGL));
    if(!array) return;
    lock();
    for(link=&sg_allocations;(a=*link)!=NULL;link=&a->next) if(a->array==array) break;
    if(!a || a->users || a->count!=ldrv_u32(table,A(SGT_ORIG))) { rejections++; unlock(); return; }
    *link=a->next; sg_count--;
    memset(table,0,A(SGT_SIZE)); unlock(); ldrv_free(a->array); ldrv_free(a);
}
int linuxdrv_sg_alloc_table_from_pages_segment(void *table,void **pages,unsigned count,
    unsigned offset,unsigned long size,unsigned max_segment,unsigned gfp)
{
    size_t remaining=size;
    unsigned n,i,segments=0;
    int error;
    if(table) memset(table,0,A(SGT_SIZE));
    if(!table || !pages || !count || count>MAX_SG || offset>=4096 || !size || !max_segment ||
        size>(uint64_t)count*4096-offset) { reject(); return -22; }
    /* Deliberately do not merge virtual pages into physical extents. Each
     * entry stays within its page and max_segment; native DMA supplies the
     * actual bus segment later. This preserves the T2 no-merge requirement. */
    for(i=0;remaining;i++) {
        size_t bytes=4096-(i ? 0 : offset);
        if(i>=count || !linuxdrv_page_address(pages[i],i ? 0 : offset,1)) { reject(); return -22; }
        if(bytes>remaining) bytes=remaining;
        n=(unsigned)((bytes+max_segment-1)/max_segment);
        if(n>MAX_SG-segments) { reject(); return -22; }
        segments+=n; remaining-=bytes;
    }
    error=linuxdrv_sg_alloc_table(table,segments,gfp);
    if(error) return error;
    remaining=size; n=0;
    for(i=0;remaining;i++) {
        size_t at=i ? 0 : offset,bytes=4096-at;
        if(bytes>remaining) bytes=remaining;
        remaining-=bytes;
        while(bytes) {
            void *entry=(char *)ldrv_ptr(table,A(SGT_SGL))+n*A(SG_SIZE);
            unsigned length=bytes>max_segment ? max_segment : (unsigned)bytes;
            ldrv_w64(entry,A(SG_PAGE),(uintptr_t)pages[i]|(n==segments-1 ? 2U : 0U));
            ldrv_w32(entry,A(SG_OFFSET),(uint32_t)at); ldrv_w32(entry,A(SG_LENGTH),length);
            at+=length; bytes-=length; n++;
        }
    }
    return 0;
}
static void unlink_stream(struct stream_mapping *s)
{
    struct stream_mapping **link;
    unsigned i;
    for(link=&streams;*link!=s;link=&(*link)->next) {}
    *link=s->next; stream_count--;
    for(i=0;i<s->count;i++) if(s->items[i].sg_owner) s->items[i].sg_owner->users--;
}
static int direction_ok(int direction) { return direction>=0 && direction<=2; }
static struct stream_mapping *allocate_stream(unsigned count)
{
    if(!count || count>MAX_SG) return NULL;
    return allocate_nowait(sizeof(struct stream_mapping)+(size_t)count*sizeof(struct stream_item));
}
static int stream_live_items(struct stream_mapping *s)
{
    unsigned i;
    for(i=0;i<s->count;i++) if(s->items[i].mapped) return 1;
    return 0;
}
uint64_t linuxdrv_dma_map_page_attrs(void *device,void *page,size_t offset,size_t size,int direction,unsigned long attrs)
{
    struct stream_mapping *s;
    void *cpu,*cookie=NULL;
    uint64_t dma=UINT64_MAX;
    int error;
    if(!device || attrs || !direction_ok(direction) || !(cpu=linuxdrv_page_address(page,offset,size))) {
        reject(); return UINT64_MAX;
    }
    s=allocate_stream(1); if(!s) return UINT64_MAX;
    s->device=device; s->direction=direction; s->count=1; s->busy=1;
    s->items[0].cpu=cpu; s->items[0].size=size;
    lock(); s->backend=backend;
    if(!s->backend) { rejections++; unlock(); ldrv_free(s); return UINT64_MAX; }
    s->next=streams; streams=s; stream_count++; operations++; unlock();
    error=s->backend->map(device,cpu,size,direction,&dma,&cookie);
    lock(); operations--; s->busy=0;
    if(error) { rejections++; unlink_stream(s); }
    else { s->items[0].dma=dma; s->items[0].cookie=cookie; s->items[0].mapped=1; }
    unlock();
    if(error) { ldrv_free(s); return UINT64_MAX; }
    return dma;
}
void linuxdrv_dma_unmap_page_attrs(void *device,uint64_t dma,size_t size,int direction,unsigned long attrs)
{
    struct stream_mapping *s;
    int error;
    lock();
    for(s=streams;s;s=s->next) if(!s->scatter && s->device==device &&
        s->items[0].dma==dma && s->items[0].size==size && s->direction==direction) break;
    if(!s || attrs || s->busy) { rejections++; unlock(); return; }
    s->busy=1; operations++; unlock();
    error=s->backend->unmap(s->items[0].cookie);
    lock(); operations--; s->busy=0;
    if(!error) unlink_stream(s); else rejections++;
    unlock(); if(!error) ldrv_free(s);
}
static void sync_page(void *device,uint64_t dma,size_t size,int direction,int for_cpu)
{
    struct stream_mapping *s;
    int error;
    lock();
    for(s=streams;s;s=s->next) if(!s->scatter && s->device==device && s->items[0].dma==dma &&
        s->items[0].size==size && s->direction==direction) break;
    if(!s || s->busy) { rejections++; unlock(); return; }
    s->busy=1; operations++; unlock();
    error=s->backend->sync(s->items[0].cookie,for_cpu);
    lock(); s->busy=0; operations--; if(error) rejections++; unlock();
}
void linuxdrv_dma_sync_for_cpu(void *device,uint64_t dma,size_t size,int direction)
{ sync_page(device,dma,size,direction,1); }
void linuxdrv_dma_sync_for_device(void *device,uint64_t dma,size_t size,int direction)
{ sync_page(device,dma,size,direction,0); }
unsigned linuxdrv_dma_map_sg_attrs(void *device,void *head,int count,int direction,unsigned long attrs)
{
    struct stream_mapping *s,*other;
    void *entry=head;
    unsigned i;
    int error=0;
    if(!device || !head || count<1 || count>(int)MAX_SG || !direction_ok(direction) || attrs) { reject(); return 0; }
    s=allocate_stream((unsigned)count); if(!s) return 0;
    s->device=device; s->key=head; s->scatter=1; s->direction=direction; s->busy=1;
    lock(); s->backend=backend;
    for(other=streams;other;other=other->next) if(other->scatter && other->key==head) break;
    if(!s->backend || other) { rejections++; unlock(); ldrv_free(s); return 0; }
    for(i=0;i<(unsigned)count;i++) {
        uintptr_t page;
        if(!entry) { error=-22; break; }
        s->items[i].entry=entry;
        s->items[i].sg_owner=sg_owner(entry);
        if(s->items[i].sg_owner) s->items[i].sg_owner->users++;
        s->count++;
        page=(uintptr_t)ldrv_ptr(entry,A(SG_PAGE));
        s->items[i].size=ldrv_u32(entry,A(SG_LENGTH));
        s->items[i].cpu=linuxdrv_page_address((void *)(page&~(uintptr_t)3),ldrv_u32(entry,A(SG_OFFSET)),s->items[i].size);
        if((page&1) || ldrv_u32(entry,A(SG_DMA_FLAGS)) || !s->items[i].cpu) { error=-22; break; }
        entry=linuxdrv_sg_next(entry);
    }
    if(error) {
        for(i=0;i<s->count;i++) if(s->items[i].sg_owner) s->items[i].sg_owner->users--;
        rejections++; unlock(); ldrv_free(s); return 0;
    }
    s->next=streams; streams=s; stream_count++; operations++; unlock();
    for(i=0;i<s->count;i++) {
        struct stream_item *p=&s->items[i];
        error=s->backend->map(device,p->cpu,p->size,direction,&p->dma,&p->cookie);
        if(error) break;
        p->mapped=1;
    }
    if(error) {
        while(i) { struct stream_item *p=&s->items[--i]; if(!s->backend->unmap(p->cookie)) p->mapped=0; }
    }
    lock(); s->busy=0; operations--;
    if(!error) for(i=0;i<s->count;i++) {
        ldrv_w64(s->items[i].entry,A(SG_DMA),s->items[i].dma);
        ldrv_w32(s->items[i].entry,A(SG_DMA_LENGTH),(uint32_t)s->items[i].size);
    }
    else rejections++;
    i=stream_live_items(s);
    if(!i) unlink_stream(s);
    unlock(); if(!i) ldrv_free(s);
    return error ? 0 : count;
}
void linuxdrv_dma_unmap_sg_attrs(void *device,void *head,int count,int direction,unsigned long attrs)
{
    struct stream_mapping *s;
    unsigned i;
    int failed=0,live;
    lock();
    for(s=streams;s;s=s->next) if(s->scatter && s->key==head && s->device==device) break;
    if(!s || count!=(int)s->count || direction!=s->direction || attrs || s->busy) { rejections++; unlock(); return; }
    s->busy=1; operations++; unlock();
    for(i=s->count;i-- >0;) if(s->items[i].mapped) {
        if(s->backend->unmap(s->items[i].cookie)) failed=1;
        else s->items[i].mapped=0;
    }
    lock(); s->busy=0; operations--; if(failed) rejections++;
    live=stream_live_items(s); if(!live) unlink_stream(s);
    unlock(); if(!live) ldrv_free(s);
}
