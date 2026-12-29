/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target PCI power fixture for disposable QEMU devices.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_pm_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
static const struct version versions[] __attribute__((used,section("__versions")))={
    {LDRV_ABI_CRC___pci_register_driver,"__pci_register_driver"},
    {LDRV_ABI_CRC_pci_unregister_driver,"pci_unregister_driver"},
    {0x8b7c0001,"fixture_pm_event"},{0x8b7c0002,"fixture_pm_ready"},{0x8b7c0003,"fixture_pm_exit"}
};
extern int __pci_register_driver(void *,void *,const char *);
extern void pci_unregister_driver(void *);
extern int fixture_pm_event(unsigned,void *),fixture_pm_ready(void *);
extern void fixture_pm_exit(void);
static int probe(void *dev,const void *id) { (void)id;return fixture_pm_event('B',dev); }
static void remove_device(void *dev) { (void)fixture_pm_event('D',dev); }
static int prepare(void *dev) { return fixture_pm_event('P',dev); }
static void complete(void *dev) { (void)fixture_pm_event('C',dev); }
static int suspend_device(void *dev) { return fixture_pm_event('S',dev); }
static int resume_device(void *dev) { return fixture_pm_event('R',dev); }
static void *pm[23]={(void *)prepare,(void *)complete,(void *)suspend_device,(void *)resume_device};
struct id { unsigned vendor,device,subvendor,subdevice,class_code,class_mask;unsigned long data; };
static const struct id ids[]={
    {0x1b36,0x0005,~0U,~0U,0,0,0},{0x1234,0x11e8,~0U,~0U,0,0,0},{0}
};
static void *driver[LDRV_ABI_PCI_DRIVER_SIZE/8]={
    [LDRV_ABI_PCI_DRIVER_NAME/8]=(void *)"linuxdrv_pm_fixture",
    [LDRV_ABI_PCI_DRIVER_IDS/8]=(void *)ids,
    [LDRV_ABI_PCI_DRIVER_PROBE/8]=(void *)probe,
    [LDRV_ABI_PCI_DRIVER_REMOVE/8]=(void *)remove_device,
    [LDRV_ABI_PCI_DRIVER_PM/8]=(void *)pm
};
int init_module(void)
{
    unsigned i;int error=__pci_register_driver(driver,0,"linuxdrv_pm_fixture");
    if(error)return error;
    /* Registration must copy identities and retain the functions' code. */
    for(i=0;i<23;i++)pm[i]=0;
    return fixture_pm_ready(driver);
}
void cleanup_module(void) { pci_unregister_driver(driver);fixture_pm_exit(); }
