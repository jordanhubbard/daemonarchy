/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored stack-protected Linux ELF, with an explicit negative probe.
 * The build enables the compiler's stack protector and GS guard ABI.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_x86_guard_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=BSD";
struct version { unsigned long crc;char name[56]; };
static const struct version versions[] __attribute__((used,section("__versions")))={
    {0xf0fdf6cb,"__stack_chk_fail"},{0x6b790004,"fixture_x86_step"}
};
extern int fixture_x86_step(volatile unsigned char *,unsigned);
extern int fixture_bad_guard(void);
int init_module(void)
{
    volatile unsigned char bytes[64];unsigned i;
    for(i=0;i<sizeof(bytes);i++)bytes[i]=(unsigned char)(i^0xa5);
    if(fixture_x86_step(bytes,sizeof(bytes)))return fixture_bad_guard();
    for(i=0;i<sizeof(bytes);i++)if(bytes[i]!=(unsigned char)(i^0xa5))return -22;
    return 0;
}
void cleanup_module(void)
{
    volatile unsigned char bytes[32];unsigned i;
    for(i=0;i<sizeof(bytes);i++)bytes[i]=(unsigned char)i;
    __asm__ volatile("" : : "r"(bytes) : "memory");
}
/* Controlled guard-slot corruption must reach the native failure handler.
 * This is invoked only in a separate disposable negative-test guest. */
__asm__(
".text\n.globl fixture_bad_guard\n.type fixture_bad_guard,@function\n"
"fixture_bad_guard:\n subq $24,%rsp\n movq %gs:0x28,%rax\n movq %rax,8(%rsp)\n"
" xorq $1,8(%rsp)\n movq 8(%rsp),%rax\n subq %gs:0x28,%rax\n jne 1f\n"
" addq $24,%rsp\n ret\n1:\n call __stack_chk_fail\n ud2\n"
".size fixture_bad_guard,.-fixture_bad_guard\n");
