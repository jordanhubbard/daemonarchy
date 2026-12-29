/*- SPDX-License-Identifier: BSD-2-Clause
 * Owned, transient Linux VMA facade backed by retained native PCI/DMA spans.
 * Native pager objects are in linuxdrv_vm_freebsd.c. No Linux VM is emulated.
 */
#include "../include/linuxdrv_vm.h"
#include "linuxdrv_vm_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#ifdef __amd64__
#include <machine/cpufunc.h>
#endif
MALLOC_DEFINE(M_LDRV_VM,"linuxdrv vm","Foreign VM views and mapping resources");
#define ALLOC(n) malloc((n),M_LDRV_VM,M_WAITOK|M_ZERO)
#define FREE(p) free((p),M_LDRV_VM)
#define REQUIRE(c) KASSERT((c),("linuxdrv vm: " #c))
static struct mtx gate;
MTX_SYSINIT(linuxdrv_vm_gate,&gate,"linuxdrv VM views",MTX_DEF);
static void lock(void) { mtx_lock(&gate); }
static void unlock(void) { mtx_unlock(&gate); }
static uintptr_t thread_token(void) { return (uintptr_t)curthread; }
#else
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#define ALLOC(n) calloc(1,(n))
#define FREE(p) free(p)
#define REQUIRE(c) assert(c)
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { REQUIRE(!pthread_mutex_lock(&gate)); }
static void unlock(void) { REQUIRE(!pthread_mutex_unlock(&gate)); }
static uintptr_t thread_token(void) { static _Thread_local unsigned token;return (uintptr_t)&token; }
#endif
#define PAGE_BYTES 4096U
#define CACHE_BITS 0x98ULL
#define NX_BIT (1ULL<<63)
#define VM_SHARED_FLAGS 0xc8ULL /* SHARED, MAYEXEC and MAYSHARE; native future protections. */
#define LIMIT 1024U
struct vm_owner {
    uint64_t identity;
    struct linuxdrv_cleanup *cleanup;
    unsigned closing,constructing,resources;
    struct vm_owner *next;
};
struct linuxdrv_vm_mapping {
    _Alignas(8) unsigned char image[LDRV_VM_VMA_SIZE];
    struct linuxdrv_callback_ref *lease;
    struct vm_owner *owner;
    struct linuxdrv_pci_user_ref *pci;
    struct linuxdrv_dma_user_ref *dma;
    void *device,*cpu;
    size_t length;
    uint64_t offset,initial_prot,initial_flags;
    uintptr_t thread;
    unsigned refs,active,prepared,calls,mode;
    struct linuxdrv_vm_mapping *next;
};
static struct vm_owner *owners;
static struct linuxdrv_vm_mapping *mappings;
static unsigned ready,owner_count,mapping_count,session_count;
static struct linuxdrv_kbi_provider provider;
static uint64_t word(const void *p,unsigned at)
{ uint64_t v;memcpy(&v,(const char *)p+at,8);return v; }
static void put_word(void *p,unsigned at,uint64_t v)
{ memcpy((char *)p+at,&v,8); }
static int sleepable(void)
{
#ifdef _KERNEL
    if(cold || curthread->td_critnest || curthread->td_intr_nesting_level || !THREAD_CAN_SLEEP())return 0;
#ifdef __amd64__
    if(!(read_rflags()&0x200))return 0;
#endif
#endif
    return 1;
}
unsigned linuxdrv_vm_mapping_count(void) { unsigned n;lock();n=mapping_count;unlock();return n; }
unsigned linuxdrv_vm_owner_count(void) { unsigned n;lock();n=owner_count;unlock();return n; }
unsigned linuxdrv_vm_session_count(void) { unsigned n;lock();n=session_count;unlock();return n; }
static void cleanup_owner(void *arg)
{
    struct vm_owner *o=arg,**link;
    lock();REQUIRE(!o->resources && !o->constructing);
    for(link=&owners;*link!=o;link=&(*link)->next) {}
    *link=o->next;owner_count--;unlock();linuxdrv_cleanup_put(o->cleanup);FREE(o);
}
/* Caller holds a code lease through publication/counting or prepare. The
 * construction marker makes concurrent owner creation/prepare fail BUSY. */
static int owner_get(struct linuxdrv_callback_ref *lease,struct vm_owner **out)
{
    struct vm_owner *o,*fresh;uint64_t identity=linuxdrv_callback_owner_id(lease);int error;
    *out=NULL;if(!identity)return 0;
    if(!linuxdrv_callback_uses_provider(lease,&provider))return -95;
    lock();for(o=owners;o && o->identity!=identity;o=o->next) {}
    if(o) { error=o->constructing ? -16 : 0;*out=o;unlock();return error; }
    unlock();fresh=ALLOC(sizeof(*fresh));if(!fresh)return -12;
    fresh->identity=identity;fresh->constructing=1;
    lock();for(o=owners;o && o->identity!=identity;o=o->next) {}
    if(o) { error=o->constructing ? -16 : 0;*out=o;unlock();FREE(fresh);return error; }
    if(owner_count==LIMIT || !ready) { unlock();FREE(fresh);return -16; }
    fresh->next=owners;owners=fresh;owner_count++;unlock();
    error=linuxdrv_callback_add_cleanup(lease,cleanup_owner,fresh,&fresh->cleanup);
    lock();
    if(error) {
        struct vm_owner **link;for(link=&owners;*link!=fresh;link=&(*link)->next) {}
        *link=fresh->next;owner_count--;
    } else { fresh->constructing=0;*out=fresh; }
    unlock();if(error)FREE(fresh);return error;
}
static int prepare_owner(const struct linuxdrv_loaded_module *module)
{
    struct linuxdrv_callback_ref *lease=NULL;struct vm_owner *owner=NULL;int error;
    if(!sleepable())return -11;
    if(!module->exec_size)return 0;
    error=linuxdrv_callback_acquire(module->exec_base,&lease);if(error)return error;
    error=owner_get(lease,&owner);
    if(!error) {
        lock();
        if(owner->resources)error=-16;
        else owner->closing=1; /* Covers the owner's first mapping racing unload. */
        unlock();
    }
    linuxdrv_callback_release(lease);return error;
}
int linuxdrv_vm_runtime_init(void)
{
    int error=0;
    lock();if(ready || owners || mappings) { unlock();return -16; }unlock();
    if(!provider.active_modules)error=linuxdrv_loader_set_unload_priority(&provider,127);
    if(error)return error;
    lock();ready=1;unlock();return 0;
}
int linuxdrv_vm_runtime_fini(void)
{
    int error=0;lock();if(owners || mappings || owner_count || mapping_count || session_count)error=-16;
    else ready=0;unlock();return error;
}
static struct linuxdrv_vm_mapping *active_view(void *view)
{
    struct linuxdrv_vm_mapping *m;
    for(m=mappings;m;m=m->next)
        if(m->image==view && m->active && m->thread==thread_token())return m;
    return NULL;
}
static int view_valid(struct linuxdrv_vm_mapping *m)
{
    uint64_t flags=word(m->image,LDRV_VM_FLAGS),prot=word(m->image,LDRV_VM_PAGE_PROT);
    return word(m->image,LDRV_VM_START)==0 && word(m->image,LDRV_VM_END)==m->length &&
        !word(m->image,LDRV_VM_MM) && word(m->image,LDRV_VM_PGOFF)==(m->offset>>12) &&
        (flags&~LDRV_VM_EXTRA_FLAGS)==m->initial_flags &&
        (prot&~CACHE_BITS)==m->initial_prot;
}
/* Only the invoking thread can use this view; a code lease and resource count
 * keep it alive while helpers briefly drop gate for the PCI/DMA operations. */
static int begin_view(void *view,struct linuxdrv_vm_mapping **out)
{
    struct linuxdrv_vm_mapping *m;int error=0;*out=NULL;
    if(!sleepable())return -11;
    lock();m=active_view(view);
    if(!m || !view_valid(m))error=-22;
    else if(++m->calls!=1 || m->prepared)error=-16;
    else *out=m;
    unlock();return error;
}
int linuxdrv_vm_iomap_memory(void *view,uint64_t start,unsigned long length)
{
    struct linuxdrv_vm_mapping *m;uint64_t padded,pages,page,offset;void *cpu=NULL;unsigned mode;int error;
    error=begin_view(view,&m);if(error)return error;
    if(!length || length>UINT64_MAX-start || length>UINT64_MAX-(start&4095U))return -22;
    padded=(uint64_t)length+(start&4095U);
    if(padded>UINT64_MAX-4095U)return -22;
    pages=(padded+4095U)>>12;page=start>>12;offset=m->offset>>12;
    if(pages>UINT64_MAX-page || offset>pages || (m->length>>12)>pages-offset ||
        page+offset>(UINT64_MAX>>12))return -22;
    mode=linuxdrv_pgprot_cachemode(word(view,LDRV_VM_PAGE_PROT));
    error=linuxdrv_pci_user_bar_pin(m->pci,m->lease,(page+offset)<<12,m->length,mode,&cpu);
    if(error)return error;
    lock();m->cpu=cpu;m->mode=mode;m->prepared=1;
    put_word(view,LDRV_VM_FLAGS,word(view,LDRV_VM_FLAGS)|LDRV_VM_EXTRA_FLAGS);unlock();return 0;
}
int linuxdrv_vm_dma_mmap_attrs(void *device,void *view,void *cpu,uint64_t dma,size_t size,unsigned long attrs)
{
    struct linuxdrv_vm_mapping *m;struct linuxdrv_dma_user_ref *ref=NULL;void *mapped=NULL;int error;
    error=begin_view(view,&m);if(error)return error;
    if(attrs || device!=m->device || linuxdrv_pgprot_cachemode(word(view,LDRV_VM_PAGE_PROT))!=0)return -22;
    error=linuxdrv_dma_user_pin(m->lease,device,size,cpu,dma,m->offset,m->length,&ref,&mapped);
    if(error)return error;
    lock();m->dma=ref;m->cpu=mapped;m->mode=0;m->prepared=1;
    put_word(view,LDRV_VM_FLAGS,word(view,LDRV_VM_FLAGS)|LDRV_VM_EXTRA_FLAGS);unlock();return 0;
}
int linuxdrv_vm_create(const void *fn,void *argument,void *device,uint64_t offset,size_t length,unsigned prot,
    struct linuxdrv_vm_mapping **out)
{
    struct linuxdrv_vm_mapping *m;struct linuxdrv_callback_ref *lease=NULL;struct vm_owner *owner=NULL;int error,cleanup;
    if(!out)return -22;
    *out=NULL;
    if(!fn || !device || !length || length>LINUXDRV_VM_MAX_BYTES || ((offset|length)&4095U) ||
        offset>UINT64_MAX-length || !(prot&3U) || (prot&~3U))return -22;
    if(!sleepable())return -11;
    error=linuxdrv_callback_acquire(fn,&lease);
#ifdef _KERNEL
    if(error)return error;
#else
    if(error!=LINUXDRV_ERR_NOENT && error)return error;
#endif
    error=owner_get(lease,&owner);if(error) { linuxdrv_callback_release(lease);return error; }
    m=ALLOC(sizeof(*m));if(!m) { linuxdrv_callback_release(lease);return -12; }
    m->lease=lease;m->owner=owner;m->device=device;m->offset=offset;m->length=length;m->refs=1;m->thread=thread_token();
    m->initial_prot=NX_BIT|0x25ULL|((prot&2U) ? 0x42ULL : 0);
    m->initial_flags=VM_SHARED_FLAGS|prot|((uint64_t)prot<<4);
    put_word(m->image,LDRV_VM_END,length);put_word(m->image,LDRV_VM_PAGE_PROT,m->initial_prot);
    put_word(m->image,LDRV_VM_FLAGS,m->initial_flags);put_word(m->image,LDRV_VM_PGOFF,offset>>12);
    lock();
    if(!ready || mapping_count==LIMIT || (owner && (owner->closing || owner->constructing)))error=-16;
    else {
        if(owner)owner->resources++;
        m->active=1;m->next=mappings;mappings=m;mapping_count++;session_count++;error=0;
    }
    unlock();if(error) { FREE(m);linuxdrv_callback_release(lease);return error; }
    error=linuxdrv_pci_user_hold(device,&m->pci);
    if(!error)error=(int)(int32_t)linuxdrv_call2(fn,(uintptr_t)argument,(uintptr_t)m->image);
    lock();m->active=0;session_count--;
    if(!error && (!m->prepared || m->calls!=1 || !view_valid(m)))error=-22;
    unlock();
    if(error) { cleanup=linuxdrv_vm_mapping_put(m);(void)cleanup;return error; }
    *out=m;return 0;
}
int linuxdrv_vm_mapping_get(struct linuxdrv_vm_mapping *m)
{
    int error=0;if(!m)return -22;
    lock();if(!m->refs || m->refs==UINT32_MAX)error=-75;else m->refs++;unlock();return error;
}
int linuxdrv_vm_mapping_info(struct linuxdrv_vm_mapping *m,void **cpu,size_t *length,unsigned *mode)
{
    int error=0;if(!m || !cpu || !length || !mode)return -22;
    lock();if(!m->refs || m->active || !m->prepared)error=-16;
    else { *cpu=m->cpu;*length=m->length;*mode=m->mode; }unlock();return error;
}
int linuxdrv_vm_mapping_put(struct linuxdrv_vm_mapping *m)
{
    struct linuxdrv_vm_mapping **link;int error=0,cleanup;struct linuxdrv_callback_ref *lease;
    if(!m || !sleepable())return -22;
    lock();REQUIRE(m->refs && !m->active);
    if(--m->refs) { unlock();return 0; }
    unlock();
    if(m->dma)error=linuxdrv_dma_user_unpin(m->dma);
    if(m->pci) { cleanup=linuxdrv_pci_user_release(m->pci);if(!error)error=cleanup; }
    lock();
    for(link=&mappings;*link!=m;link=&(*link)->next) {}
    *link=m->next;mapping_count--;if(m->owner) { REQUIRE(m->owner->resources);m->owner->resources--; }
    unlock();lease=m->lease;FREE(m);linuxdrv_callback_release(lease);return error;
}
static const struct linuxdrv_symbol symbols[]={
    {"vm_iomap_memory",(uintptr_t)(const void *)&linuxdrv_vm_iomap_memory,LDRV_VM_CRC_vm_iomap_memory,1,0,0,LINUXDRV_EM_X86_64},
    {"dma_mmap_attrs",(uintptr_t)(const void *)&linuxdrv_vm_dma_mmap_attrs,LDRV_VM_CRC_dma_mmap_attrs,1,0,0,LINUXDRV_EM_X86_64},
};
static struct linuxdrv_kbi_provider provider={
    .name="linuxdrv_vm",.syms=symbols,.sym_count=sizeof(symbols)/sizeof(*symbols),
    .prepare_unload=prepare_owner,.required_machine=LINUXDRV_EM_X86_64,
};
struct linuxdrv_kbi_provider *linuxdrv_vm_provider_get(void) { return &provider; }
int linuxdrv_vm_register_kbi(struct linuxdrv_loader_ctx *ctx)
{
    return linuxdrv_loader_register_provider(ctx,&provider);
}
