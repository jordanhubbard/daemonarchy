/*- SPDX-License-Identifier: BSD-2-Clause
 * Measured x86 compiler helpers. The loader admits their Linux callers only
 * with SHA-bound execution metadata and a native Intel IBRS policy lease.
 * Function tracing is inactive; no Linux trace activation API is provided.
 */
#ifndef _KERNEL
#define _POSIX_C_SOURCE 200809L
#endif
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/proc.h>
#include <sys/priority.h>
#if defined(__amd64__)
#include <machine/cpufunc.h>
#endif
#else
#include <sched.h>
#include <stdlib.h>
#endif
#if defined(__x86_64__) && !defined(__APPLE__)
/* No C prologue: fentry is called before the foreign function saves registers.
 * Retpoline matches the native kernel's external R11 thunk, using RAX without
 * clobbering any other register or flags. IBRS is required for the RET paths.
 */
__asm__(
".text\n.p2align 4\n.globl linuxdrv_x86_fentry\n.type linuxdrv_x86_fentry,@function\n"
"linuxdrv_x86_fentry:\n endbr64\n ret\n int3\n"
".size linuxdrv_x86_fentry,.-linuxdrv_x86_fentry\n"
".p2align 4\n.globl linuxdrv_x86_return\n.type linuxdrv_x86_return,@function\n"
"linuxdrv_x86_return:\n endbr64\n ret\n int3\n"
".size linuxdrv_x86_return,.-linuxdrv_x86_return\n"
".p2align 4\n.globl linuxdrv_x86_indirect_rax\n.type linuxdrv_x86_indirect_rax,@function\n"
"linuxdrv_x86_indirect_rax:\n endbr64\n call 2f\n1:\n pause\n lfence\n jmp 1b\n"
"2:\n movq %rax,(%rsp)\n ret\n int3\n"
".size linuxdrv_x86_indirect_rax,.-linuxdrv_x86_indirect_rax\n");
#else
static void unsupported(void)
{
#ifdef _KERNEL
    panic("linuxdrv x86 compiler helper on unsupported machine");
#else
    abort();
#endif
}
void linuxdrv_x86_fentry(void) { unsupported(); }
void linuxdrv_x86_return(void) { unsupported(); }
void linuxdrv_x86_indirect_rax(void) { unsupported(); }
#endif
int linuxdrv_x86_might_resched(void)
{
#ifdef _KERNEL
    if(curthread->td_critnest || curthread->td_intr_nesting_level)return 0;
#if defined(__amd64__)
    if(!(read_rflags()&0x200))return 0;
#endif
    if(!should_yield())return 0;
    kern_yield(PRI_UNCHANGED);return 1;
#else
    return sched_yield()==0 ? 1 : 0;
#endif
}
