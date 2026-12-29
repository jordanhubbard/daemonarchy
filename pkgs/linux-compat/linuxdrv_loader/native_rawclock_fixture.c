/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored minimal Linux ELF testing the raw-clock return ABI.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_rawclock_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=BSD";
struct version { unsigned long crc;char name[56]; };
static const struct version versions[] __attribute__((used,section("__versions")))={
    {LDRV_ABI_CRC_ktime_get_raw,"ktime_get_raw"},{0x6b790006,"fixture_raw_step"}
};
extern unsigned long long ktime_get_raw(void);
extern int fixture_raw_step(unsigned long long);
int init_module(void)
{
    unsigned long long first=ktime_get_raw();
    if(!first || fixture_raw_step(first))return -22;
    return ktime_get_raw()>first ? 0 : -22;
}
void cleanup_module(void) {}
