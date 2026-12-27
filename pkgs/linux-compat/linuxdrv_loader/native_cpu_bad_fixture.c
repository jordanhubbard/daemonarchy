/*- SPDX-License-Identifier: BSD-2-Clause
 * Deliberately unsupported field-view access; never initialize this ELF.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_cpu_bad_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version {unsigned long crc;char name[56];};
static const struct version versions[] __attribute__((used,section("__versions")))={{LDRV_ABI_CRC_boot_cpu_data,"boot_cpu_data"}};
/* A raw family load is deliberately outside the admitted comparison profile. */
__asm__(".text\n.globl init_module\n.type init_module,@function\n"
    "init_module:\n endbr64\n movzbl boot_cpu_data+1(%rip),%eax\n xor %eax,%eax\n ret\n int3\n"
    ".size init_module,.-init_module\n");
void cleanup_module(void) {}
