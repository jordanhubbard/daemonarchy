/*- SPDX-License-Identifier: BSD-2-Clause
 * Core-resident native device pager. Counts cover construction and the entire
 * destructor, including return from a facet's final resource callback.
 */
#include "../include/linuxdrv_vm_pager.h"
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/rwlock.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <vm/vm.h>
#include <vm/vm_object.h>
#include <vm/vm_page.h>
#include <vm/vm_pager.h>
#include <vm/pmap.h>
MALLOC_DEFINE(M_LDRV_PAGER,"linuxdrv pager","Owned foreign mapping pagers");
static struct mtx gate;
MTX_SYSINIT(linuxdrv_pager_gate,&gate,"linuxdrv pager dispatcher",MTX_DEF);
static const struct linuxdrv_vm_pager_ops *backend;
static unsigned handles,closing;
struct mapping_handle {
    const struct linuxdrv_vm_pager_ops *ops;
    void *cookie,*address;
    size_t size;
};
int linuxdrv_vm_pager_register(const struct linuxdrv_vm_pager_ops *ops)
{
    int error=0;
    if(!ops || ops->version!=LINUXDRV_VM_PAGER_ABI || ops->size!=sizeof(*ops) || !ops->release)return EINVAL;
    mtx_lock(&gate);if(backend || handles)error=EBUSY;else { backend=ops;closing=0; }mtx_unlock(&gate);return error;
}
int linuxdrv_vm_pager_quiesce(const struct linuxdrv_vm_pager_ops *ops)
{
    int error=0;mtx_lock(&gate);
    if(backend!=ops)error=EINVAL;else if(handles)error=EBUSY;else closing=1;
    mtx_unlock(&gate);return error;
}
int linuxdrv_vm_pager_resume(const struct linuxdrv_vm_pager_ops *ops)
{
    int error=0;mtx_lock(&gate);if(backend!=ops)error=EINVAL;else closing=0;mtx_unlock(&gate);return error;
}
int linuxdrv_vm_pager_unregister(const struct linuxdrv_vm_pager_ops *ops)
{
    int error=0;mtx_lock(&gate);
    if(backend!=ops || !closing)error=EINVAL;else if(handles)error=EBUSY;else { backend=NULL;closing=0; }
    mtx_unlock(&gate);return error;
}
int linuxdrv_vm_pager_busy(void)
{ int value;mtx_lock(&gate);value=backend!=NULL || handles!=0;mtx_unlock(&gate);return value; }
unsigned linuxdrv_vm_pager_references(void)
{ unsigned value;mtx_lock(&gate);value=handles;mtx_unlock(&gate);return value; }
static int pager_ctor(void *cookie,vm_ooffset_t size,vm_prot_t prot,vm_ooffset_t offset,
    struct ucred *credential,u_short *color)
{
    struct mapping_handle *h=cookie;(void)credential;
    if(size!=h->size || offset || (prot&VM_PROT_EXECUTE))return EINVAL;
    *color=0;return 0;
}
/* Release the last count under gate, then tail-transfer the final unlock
 * into resident kernel text. An ordinary C epilogue after mtx_unlock would
 * permit Core unload while its destructor was still returning. musttail is
 * checked by Clang; the one-argument pager entry only adapts the register ABI.
 * No Core instruction remains after the native unlock makes zero visible. */
static void __attribute__((used,noinline))
pager_dtor_tail(volatile uintptr_t *cookie,int opts __unused,
    const char *file __unused,int line __unused)
{
    struct mapping_handle *h=(void *)(uintptr_t)cookie;int error;
    error=h->ops->release(h->cookie);
    if(error)printf("linuxdrv: mapping resource retirement retained for retry (%d)\n",error);
    free(h,M_LDRV_PAGER);
    mtx_lock(&gate);KASSERT(handles,("linuxdrv pager reference underflow"));handles--;
    __attribute__((musttail)) return __mtx_unlock_flags(&gate.mtx_lock,0,NULL,0);
}
static void __attribute__((naked)) pager_dtor(void *cookie __unused)
{
#if defined(__amd64__)
    __asm__ volatile("xorl %esi,%esi; xorl %edx,%edx; xorl %ecx,%ecx; jmp pager_dtor_tail");
#elif defined(__aarch64__)
    __asm__ volatile("mov x1,xzr; mov x2,xzr; mov x3,xzr; b pager_dtor_tail");
#else
#error "Core pager final-unlock trampoline requires a qualified native ABI"
#endif
}
static int pager_fault(vm_object_t object,vm_ooffset_t offset,int prot,vm_page_t *result)
{
    struct mapping_handle *h=object->handle;vm_paddr_t physical;vm_page_t page;(void)prot;
    if(offset>=h->size || (offset&PAGE_MASK))return VM_PAGER_BAD;
    physical=pmap_kextract((vm_offset_t)h->address+(vm_offset_t)offset);
    if(!physical)return VM_PAGER_ERROR;
    if((*result)->flags&PG_FICTITIOUS)vm_page_updatefake(*result,physical,object->memattr);
    else {
        VM_OBJECT_WUNLOCK(object);page=vm_page_getfake(physical,object->memattr);VM_OBJECT_WLOCK(object);
        vm_page_replace(page,object,(*result)->pindex,*result);*result=page;
    }
    (*result)->valid=VM_PAGE_BITS_ALL;return VM_PAGER_OK;
}
static const struct cdev_pager_ops pager_ops={
    .cdev_pg_ctor=pager_ctor,.cdev_pg_dtor=pager_dtor,.cdev_pg_fault=pager_fault,
};
int linuxdrv_vm_pager_create(const struct linuxdrv_vm_pager_ops *ops,void *cookie,void *address,
    size_t size,unsigned mode,unsigned prot,struct vm_object **out)
{
    struct mapping_handle *h;vm_object_t object;vm_memattr_t attr;size_t offset;int error=0;
    if(!out)return EINVAL;
    *out=NULL;
    if(PAGE_SIZE!=4096 || !cookie || !address || !size || ((size|(uintptr_t)address)&PAGE_MASK) ||
        size>UINTPTR_MAX-(uintptr_t)address || !(prot&3U) || (prot&~3U))return EINVAL;
    if(mode==0)attr=VM_MEMATTR_WRITE_BACK;
    else if(mode==1)attr=VM_MEMATTR_WRITE_COMBINING;
    else if(mode==2 || mode==3)attr=VM_MEMATTR_UNCACHEABLE;
    else return EINVAL;
    for(offset=0;offset<size;offset+=PAGE_SIZE)
        if(!pmap_kextract((vm_offset_t)address+offset))return EFAULT;
    h=malloc(sizeof(*h),M_LDRV_PAGER,M_WAITOK|M_ZERO);
    h->ops=ops;h->cookie=cookie;h->address=address;h->size=size;
    mtx_lock(&gate);
    if(backend!=ops || closing || handles==UINT_MAX)error=EBUSY;else handles++;
    mtx_unlock(&gate);if(error) { free(h,M_LDRV_PAGER);return error; }
    object=cdev_pager_allocate(h,OBJT_DEVICE,&pager_ops,size,(vm_prot_t)prot,0,curthread->td_ucred);
    if(!object) {
        free(h,M_LDRV_PAGER);mtx_lock(&gate);handles--;mtx_unlock(&gate);return ENOMEM;
    }
    VM_OBJECT_WLOCK(object);object->memattr=attr;VM_OBJECT_WUNLOCK(object);*out=object;return 0;
}
