/*- SPDX-License-Identifier: BSD-2-Clause
 * Test-only register sentinels; the foreign fixture is compiled independently.
 */
#ifndef LINUXDRV_PV_PROBE_H
#define LINUXDRV_PV_PROBE_H
#ifndef PV_OPS
#define PV_OPS linuxdrv_pv_ops
#endif
extern const void *const PV_OPS[83];
#if defined(__x86_64__) && !defined(__APPLE__)
#define PV_STRING1(x) #x
#define PV_STRING(x) PV_STRING1(x)
extern int linuxdrv_pv_check_registers(unsigned);
__asm__(
    ".text\n"
    ".globl linuxdrv_pv_check_registers\n"
    ".type linuxdrv_pv_check_registers,@function\n"
    "linuxdrv_pv_check_registers:\n"
    " endbr64\n"
    " pushq %rbx\n"
    " pushq %rbp\n"
    " pushq %r12\n"
    " pushq %r13\n"
    " pushq %r14\n"
    " pushq %r15\n"
    " subq $24,%rsp\n"
    " movl %edi,(%rsp)\n"
    " movl %edi,%eax\n"
    " leaq " PV_STRING(PV_OPS) "(%rip),%rcx\n"
    " movq (%rcx,%rax,8),%rax\n"
    " movq %rax,16(%rsp)\n"
    " movq $17,%rax\n"
    " movq $34,%rcx\n"
    " movq $51,%rdx\n"
    " movq $68,%rsi\n"
    " movq $85,%rdi\n"
    " movq $102,%r8\n"
    " movq $119,%r9\n"
    " movq $136,%r10\n"
    " movq $153,%r11\n"
    " movq $170,%rbx\n"
    " movq $187,%rbp\n"
    " movq $204,%r12\n"
    " movq $221,%r13\n"
    " movq $238,%r14\n"
    " movq $255,%r15\n"
    " call *16(%rsp)\n"
    " cmpl $30,(%rsp)\n"
    " je 1f\n"
    " cmpq $17,%rax\n"
    " jne 2f\n"
    "1:\n"
    " cmpq $34,%rcx\n"
    " jne 2f\n"
    " cmpq $51,%rdx\n"
    " jne 2f\n"
    " cmpq $68,%rsi\n"
    " jne 2f\n"
    " cmpq $85,%rdi\n"
    " jne 2f\n"
    " cmpq $102,%r8\n"
    " jne 2f\n"
    " cmpq $119,%r9\n"
    " jne 2f\n"
    " cmpq $136,%r10\n"
    " jne 2f\n"
    " cmpq $153,%r11\n"
    " jne 2f\n"
    " cmpq $170,%rbx\n"
    " jne 2f\n"
    " cmpq $187,%rbp\n"
    " jne 2f\n"
    " cmpq $204,%r12\n"
    " jne 2f\n"
    " cmpq $221,%r13\n"
    " jne 2f\n"
    " cmpq $238,%r14\n"
    " jne 2f\n"
    " cmpq $255,%r15\n"
    " jne 2f\n"
    " xor %eax,%eax\n"
    " jmp 3f\n"
    "2:\n"
    " movl $1,%eax\n"
    "3:\n"
    " addq $24,%rsp\n"
    " popq %r15\n"
    " popq %r14\n"
    " popq %r13\n"
    " popq %r12\n"
    " popq %rbp\n"
    " popq %rbx\n"
    " ret\n"
    " int3\n"
    ".size linuxdrv_pv_check_registers,.-linuxdrv_pv_check_registers\n"
 );
#else
/* This branch checks model transitions only, not the special assembly ABI. */
static int linuxdrv_pv_check_registers(unsigned slot)
{
    if(slot==30)(void)((unsigned long (*)(void))PV_OPS[slot])();
    else ((void (*)(void))PV_OPS[slot])();
    return 0;
}
#endif
#endif
