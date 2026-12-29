/*- SPDX-License-Identifier: BSD-2-Clause
 * Hardened copies from admitted Linux objects to native process memory.
 * Pin every destination page before writing: a fault returns the entire
 * residual and changes no user bytes. No partial-copy count is guessed from
 * copyout(9)'s errno-only interface, and no arbitrary kernel span is admitted.
 */
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/proc.h>
#include <vm/vm.h>
#include <vm/pmap.h>
#include <vm/vm_map.h>
#include <vm/vm_page.h>
#include <vm/vm_extern.h>
#include <vm/vm_param.h>
#if defined(__amd64__)
#include <machine/cpufunc.h>
#endif
MALLOC_DEFINE(M_LINUXDRV_USERCOPY,"linuxdrv_usercopy","Linux user-copy page vectors");
#else
#include <stdio.h>
#include <stdlib.h>
#endif

int linuxdrv_usercopy_span_valid(const void *address,size_t length,int writing)
{
    uintptr_t p=(uintptr_t)address;
    if(writing!=0 && writing!=1)return 0;
    if(!length)return 1;
    if(!address || length>UINTPTR_MAX-p)return 0;
    if(linuxdrv_memory_span_valid(address,length) || linuxdrv_dma_span_valid(address,length) ||
        linuxdrv_dma_pool_span_valid(address,length) || linuxdrv_module_data_span_valid(address,length,writing))return 1;
#ifdef _KERNEL
    {
        uintptr_t base=(uintptr_t)curthread->td_kstack,frame=(uintptr_t)__builtin_frame_address(0);
        size_t size=(size_t)curthread->td_kstack_pages*PAGE_SIZE;
        if(p>=base && p>=frame && p-base<size && length<=size-(p-base))return 1;
    }
#endif
    return 0;
}

void linuxdrv_check_object_size(const void *address,unsigned long length,bool to_user)
{
    if(linuxdrv_usercopy_span_valid(address,length,to_user ? 0 : 1))return;
#ifdef _KERNEL
    panic("linuxdrv: hardened usercopy rejected %s span size=%lu",to_user ? "read" : "write",length);
#else
    fprintf(stderr,"linuxdrv: hardened usercopy rejected %s span size=%lu\n",to_user ? "read" : "write",length);
    abort();
#endif
}

unsigned long linuxdrv_copy_to_user(void *destination,const void *source,unsigned long length)
{
    if(!length)return 0;
    /* Matches the largest admitted virtual allocation. Refusal writes none. */
    if(length>64UL*1024UL*1024UL)return length;
    linuxdrv_check_object_size(source,length,true);
#if defined(_KERNEL) && defined(__amd64__)
    {
        vm_map_t map;vm_page_t *pages;vm_offset_t address=(vm_offset_t)destination;
        const uint8_t *input=source;size_t left=length,offset,part;void *mapped;
        int capacity,count,i;
        if(curthread->td_critnest || curthread->td_intr_nesting_level ||
            (curthread->td_pflags&TDP_NOFAULTING) || (curproc->p_flag&P_KPROC))return length;
#if defined(__amd64__)
        if(!(read_rflags()&0x200))return length;
#endif
        map=&curproc->p_vmspace->vm_map;
        if(address<vm_map_min(map) || address>=vm_map_max(map) || length>vm_map_max(map)-address)return length;
        offset=address&PAGE_MASK;
        capacity=(int)howmany(offset+length,PAGE_SIZE);
        pages=malloc((size_t)capacity*sizeof(*pages),M_LINUXDRV_USERCOPY,M_NOWAIT|M_ZERO);
        if(!pages)return length;
        count=vm_fault_quick_hold_pages(map,address,length,VM_PROT_WRITE,pages,capacity);
        if(count<0) { free(pages,M_LINUXDRV_USERCOPY);return length; }
        KASSERT(count==capacity,("linuxdrv user-copy page count"));
        for(i=0;i<count;i++) {
            part=PAGE_SIZE-offset;if(part>left)part=left;
            mapped=pmap_quick_enter_page(pages[i]);
            memcpy((uint8_t *)mapped+offset,input,part);
            pmap_quick_remove_page(mapped);
            input+=part;left-=part;offset=0;
        }
        KASSERT(!left,("linuxdrv user-copy residual"));
        vm_page_unhold_pages(pages,count);
        free(pages,M_LINUXDRV_USERCOPY);return 0;
    }
#else
    (void)destination;
    /* Process-memory copying is qualified only for native amd64 kernels. */
    return length;
#endif
}
