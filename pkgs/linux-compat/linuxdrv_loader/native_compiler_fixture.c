/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux ELF exercising compiler instrumentation and thunks.
 * Build with fentry, external indirect/return thunks and stack protection.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_compiler_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=BSD";
struct version { unsigned long crc;char name[56]; };
static const struct version versions[] __attribute__((used,section("__versions")))={
    {LDRV_ABI_CRC__printk,"_printk"},{LDRV_ABI_CRC_strlen,"strlen"},
    {0xbdfb6dbb,"__fentry__"},{0x5b8239ca,"__x86_return_thunk"},
    {0x65487097,"__x86_indirect_thunk_rax"},{0xe2c17b5d,"__SCT__might_resched"},
    {0xf0fdf6cb,"__stack_chk_fail"},{0x6b790005,"fixture_compiler_event"},
    {LDRV_ABI_CRC__raw_spin_lock_irqsave,"_raw_spin_lock_irqsave"},
    {LDRV_ABI_CRC__raw_spin_unlock_irqrestore,"_raw_spin_unlock_irqrestore"}
};
extern int fixture_compiler_event(unsigned);
extern int _printk(const char *,...);
extern unsigned long strlen(const char *);
extern int __SCT__might_resched(void);
extern unsigned long _raw_spin_lock_irqsave(void *);
extern void _raw_spin_unlock_irqrestore(void *,unsigned long);
extern unsigned long fixture_indirect(unsigned long,unsigned long,unsigned long,unsigned long,unsigned long,unsigned long);
extern unsigned long fixture_fentry_flags(void),fixture_return_flags(void);
__attribute__((noinline)) unsigned long fixture_sum(unsigned long a,unsigned long b,unsigned long c,unsigned long d,unsigned long e,unsigned long f)
{ return (a^b)+(c^d)+(e^f); }
static unsigned spin;
int init_module(void)
{
    unsigned long flags;
    if(fixture_compiler_event(1))return -22;
    if(strlen("linux\0driver")!=5 || strlen(&"test"[2])!=2)return -22;
    if(_printk("\0016linuxdrv compiler logging: %u %lld %.3s\n",17U,-23LL,"abcdef")!=
        sizeof("linuxdrv compiler logging: 17 -23 abc\n")-1)return -22;
    if(fixture_indirect(0x12345678,0x89abcdef,0x11223344,0x55667788,0x10203040,0x50607080)!=
        ((0x12345678UL^0x89abcdefUL)+(0x11223344UL^0x55667788UL)+(0x10203040UL^0x50607080UL)))return -22;
    if(fixture_fentry_flags()!=1 || fixture_return_flags()!=1)return -22;
    if(__SCT__might_resched()&~1)return -22;
    flags=_raw_spin_lock_irqsave(&spin);
    if(__SCT__might_resched()) { _raw_spin_unlock_irqrestore(&spin,flags);return -22; }
    _raw_spin_unlock_irqrestore(&spin,flags);
    return fixture_compiler_event(2);
}
void cleanup_module(void) { (void)fixture_compiler_event(3); }
__asm__(
".text\n.globl fixture_indirect\n.type fixture_indirect,@function\n"
"fixture_indirect:\n endbr64\n leaq fixture_sum(%rip),%rax\n jmp __x86_indirect_thunk_rax\n"
".size fixture_indirect,.-fixture_indirect\n"
".globl fixture_fentry_flags\n.type fixture_fentry_flags,@function\n"
"fixture_fentry_flags:\n endbr64\n subq $8,%rsp\n stc\n call __fentry__\n pushfq\n popq %rax\n"
" addq $8,%rsp\n andq $1,%rax\n jmp __x86_return_thunk\n"
".size fixture_fentry_flags,.-fixture_fentry_flags\n"
".globl fixture_return_flags\n.type fixture_return_flags,@function\n"
"fixture_return_flags:\n endbr64\n subq $8,%rsp\n stc\n call 1f\n pushfq\n popq %rax\n"
" addq $8,%rsp\n andq $1,%rax\n jmp __x86_return_thunk\n1:\n jmp __x86_return_thunk\n"
".size fixture_return_flags,.-fixture_return_flags\n");
