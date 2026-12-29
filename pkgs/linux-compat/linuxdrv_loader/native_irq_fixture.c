/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target IRQ fixture; no Linux source or physical devices.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_irq_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc; char name[56]; };
static const struct version versions[] __attribute__((used,section("__versions")))={
    {LDRV_ABI_CRC_synchronize_irq,"synchronize_irq"},
    {0x6b7b0001,"fixture_irq_publish"},{0x6b7b0002,"fixture_irq_observe"}
};
extern void synchronize_irq(unsigned);
extern int fixture_irq_publish(void *,void *,void *);
extern void fixture_irq_observe(unsigned);
static unsigned primary(unsigned irq,void *cookie)
{
    if(irq!=917 || cookie!=(void *)0x917)fixture_irq_observe(0);
    fixture_irq_observe(1);return 2;
}
static unsigned thread(unsigned irq,void *cookie)
{
    if(irq!=917 || cookie!=(void *)0x917)fixture_irq_observe(0);
    fixture_irq_observe(2);return 1;
}
static void synchronize(unsigned irq) { synchronize_irq(irq); }
int init_module(void) { return fixture_irq_publish(primary,thread,synchronize); }
void cleanup_module(void) {}
