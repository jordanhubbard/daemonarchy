/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_core.h"
#include <assert.h>
#include <stdio.h>
#if defined(__x86_64__) && !defined(__APPLE__)
static uint64_t target(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e,uint64_t f)
{ return (a^b)+(c^d)+(e^f); }
extern uint64_t indirect(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,void *);
extern unsigned fentry_flags(void),return_flags(void);
__asm__(
".text\n.globl indirect\n.type indirect,@function\n"
"indirect:\n movq 8(%rsp),%rax\n jmp linuxdrv_x86_indirect_rax\n"
".size indirect,.-indirect\n"
".globl fentry_flags\n.type fentry_flags,@function\n"
"fentry_flags:\n subq $8,%rsp\n stc\n call linuxdrv_x86_fentry\n pushfq\n popq %rax\n"
" addq $8,%rsp\n andq $1,%rax\n ret\n.size fentry_flags,.-fentry_flags\n"
".globl return_flags\n.type return_flags,@function\n"
"return_flags:\n subq $8,%rsp\n stc\n call 1f\n pushfq\n popq %rax\n"
" addq $8,%rsp\n andq $1,%rax\n ret\n1:\n jmp linuxdrv_x86_return\n.size return_flags,.-return_flags\n");
#endif
int main(void)
{
#if defined(__x86_64__) && !defined(__APPLE__)
    unsigned i;
    assert(fentry_flags()==1 && return_flags()==1);
    for(i=0;i<10000;i++) {
        uint64_t a=0x1234567800000000ULL+i,b=0x10203040,c=0xffff000000000012ULL,d=7,e=13,f=0x1213141516ULL;
        assert(indirect(a,b,c,d,e,f,(void *)(uintptr_t)target)==target(a,b,c,d,e,f));
    }
    linuxdrv_x86_fentry();
    assert(linuxdrv_x86_might_resched()==1);
    puts("PASS: native x86 fentry/return flags, RAX indirect target/arguments/results and reschedule ABI (user-space functionality only)");
#else
    puts("SKIP: executable x86 compiler ABI requires an ELF x86-64 worker");
#endif
    return 0;
}
