/*- SPDX-License-Identifier: BSD-2-Clause
 * Measured x86-64 paravirt IRQ save/disable/conditional-restore profile.
 * No Linux MMU/CPU paravirtualization is implemented by this table.
 */
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/proc.h>
#if defined(__amd64__)
#include <sys/pcpu.h>
#include <sys/smp.h>
#include <machine/cpufunc.h>
#include <machine/psl.h>
DPCPU_DEFINE_STATIC(struct thread *, linuxdrv_pv_owner);
#endif
#else
#include <stdio.h>
#include <stdlib.h>
static _Thread_local unsigned model_masked;
#endif
static unsigned active_masks;
static void rejected(void) __attribute__((noreturn));
static void rejected(void)
{
#ifdef _KERNEL
    panic("linuxdrv: unsupported paravirt operation");
#else
    fputs("linuxdrv: unsupported paravirt operation\n",stderr);abort();
#endif
}
#if defined(_KERNEL) && defined(__amd64__)
static void bad_restore(void) __attribute__((noreturn));
static void bad_restore(void)
{
#ifdef _KERNEL
    panic("linuxdrv: unsupported paravirt IRQ ownership or context");
#else
    fputs("linuxdrv: unsupported paravirt IRQ ownership or context\n",stderr);abort();
#endif
}
#endif
unsigned linuxdrv_pv_active(void)
{
    return __atomic_load_n(&active_masks,__ATOMIC_ACQUIRE);
}
/* Global linkage for the assembly thunks; these are not foreign exports. */
unsigned long linuxdrv_pv_save_helper(void);
void linuxdrv_pv_disable_helper(void);
void linuxdrv_pv_enable_helper(void);
unsigned long linuxdrv_pv_save_helper(void)
{
#if defined(_KERNEL) && defined(__amd64__)
    return read_rflags();
#elif !defined(_KERNEL)
    return model_masked ? 0 : 0x200;
#else
    rejected();
#endif
}
void linuxdrv_pv_disable_helper(void)
{
#if defined(_KERNEL) && defined(__amd64__)
    if(!(read_rflags()&PSL_I))return; /* Idempotent; outer owner stays intact. */
    if(curthread->td_intr_nesting_level)bad_restore();
    critical_enter(); /* Pin this CPU before touching its IRQ ownership. */
    (void)intr_disable();
    if(DPCPU_GET(linuxdrv_pv_owner))bad_restore();
    DPCPU_SET(linuxdrv_pv_owner,curthread);
#elif !defined(_KERNEL)
    if(model_masked)return;
    model_masked=1;
#else
    rejected();
#endif
    __atomic_fetch_add(&active_masks,1,__ATOMIC_ACQ_REL);
}
void linuxdrv_pv_enable_helper(void)
{
#if defined(_KERNEL) && defined(__amd64__)
    if(read_rflags()&PSL_I)return;
    if(!curthread->td_critnest || DPCPU_GET(linuxdrv_pv_owner)!=curthread)bad_restore();
    DPCPU_SET(linuxdrv_pv_owner,NULL);
#elif !defined(_KERNEL)
    if(!model_masked)return;
    model_masked=0;
#else
    rejected();
#endif
    __atomic_fetch_sub(&active_masks,1,__ATOMIC_ACQ_REL);
#if defined(_KERNEL) && defined(__amd64__)
    enable_intr();
    critical_exit();
#endif
}
#if defined(__x86_64__) && !defined(__APPLE__)
/* Nine pushes give the normal C helper a 16-byte aligned caller stack.
 * Save all caller-saved GPRs, unlike a normal C call. Callee-saved GPRs are
 * preserved by the C helper. Only save_fl may replace RAX. Flags may change.
 */
#define SAVE " pushq %rax\n pushq %rcx\n pushq %rdx\n pushq %rsi\n pushq %rdi\n pushq %r8\n pushq %r9\n pushq %r10\n pushq %r11\n"
#define RESTORE " popq %r11\n popq %r10\n popq %r9\n popq %r8\n popq %rdi\n popq %rsi\n popq %rdx\n popq %rcx\n popq %rax\n ret\n int3\n"
#define ENTRY(n) ".p2align 4\n.globl " #n "\n.type " #n ",@function\n" #n ":\n endbr64\n"
#define END(n) ".size " #n ",.-" #n "\n"
__asm__(".text\n"
    ENTRY(linuxdrv_pv_save) SAVE " call linuxdrv_pv_save_helper\n movq %rax,64(%rsp)\n" RESTORE END(linuxdrv_pv_save)
    ENTRY(linuxdrv_pv_disable) SAVE " call linuxdrv_pv_disable_helper\n" RESTORE END(linuxdrv_pv_disable)
    ENTRY(linuxdrv_pv_enable) SAVE " call linuxdrv_pv_enable_helper\n" RESTORE END(linuxdrv_pv_enable));
#else
/* Portable user model, never evidence for the special register convention. */
unsigned long linuxdrv_pv_save(void) { return linuxdrv_pv_save_helper(); }
void linuxdrv_pv_disable(void) { linuxdrv_pv_disable_helper(); }
void linuxdrv_pv_enable(void) { linuxdrv_pv_enable_helper(); }
#endif
/* Every slot is a function pointer in the pinned 664-byte template. Unknown
 * operations fail-stop instead of silently pretending to emulate a Linux VM.
 * The admitted subset is irq.save_fl / irq_disable / irq_enable only.
 */
#define NO (const void *)&rejected
const void *const linuxdrv_pv_ops[83]={
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
    (const void *)&linuxdrv_pv_save,(const void *)&linuxdrv_pv_disable,(const void *)&linuxdrv_pv_enable,
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
    NO,NO,NO,NO,NO,NO,NO,NO,NO,NO,
};
#undef NO
_Static_assert(sizeof(linuxdrv_pv_ops)==664,"pinned paravirt table image");
