/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target PCI driver fixture. Numeric layout/CRC facts come
 * from the independently checked profile; no Linux driver source is linked.
 * The physical run uses a mock device. Only QEMU's 1b36:0005 is capturable on
 * the native backend; real T2 functions are never in this ID table.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_pci_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc; char name[56]; };
#define VERSION(n) {LDRV_ABI_CRC_##n,#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(__pci_register_driver),VERSION(pci_enable_device),VERSION(pci_enable_device_mem),
    VERSION(pci_disable_device),VERSION(pci_request_regions),VERSION(pci_release_regions),
    VERSION(pci_iomap),VERSION(pci_iounmap),VERSION(pci_dev_get),VERSION(pci_dev_put),VERSION(pci_get_slot),
    VERSION(pci_set_master),VERSION(ioread32),VERSION(iowrite32),VERSION(memcpy_fromio),VERSION(memcpy_toio),
    {0x6b780001,"fixture_pci_mode"},{0x6b780002,"fixture_pci_init_fail"},{0x6b780003,"fixture_pci_event"},
    {0x6b780004,"fixture_pci_retained_ref"}
};
extern int __pci_register_driver(void *,void *,const char *);
extern int pci_enable_device(void *),pci_enable_device_mem(void *);
extern void pci_disable_device(void *),pci_set_master(void *);
extern int pci_request_regions(void *,const char *);
extern void pci_release_regions(void *),pci_iounmap(void *,void *),pci_dev_put(void *);
extern void *pci_iomap(void *,int,unsigned long),*pci_dev_get(void *),*pci_get_slot(void *,unsigned);
extern unsigned ioread32(const volatile void *);
extern void iowrite32(unsigned,volatile void *);
extern void memcpy_fromio(void *,const volatile void *,unsigned long),memcpy_toio(volatile void *,const void *,unsigned long);
extern int fixture_pci_mode(void),fixture_pci_init_fail(void);
extern void fixture_pci_event(int);
extern void fixture_pci_retained_ref(void *);
struct id { unsigned vendor,device,subvendor,subdevice,class_code,class_mask; unsigned long data; };
static struct id ids[2];
static _Alignas(8) unsigned char driver[LDRV_ABI_PCI_DRIVER_SIZE] __attribute__((used));
static void *mapped,*sibling,*self;
static void drop_reference(void)
{
    if(self) { pci_dev_put(self); self=0; }
    if(sibling) { pci_dev_put(sibling); sibling=0; }
}
static void put_pointer(void *object,unsigned offset,void *p) { *(void **)((char *)object+offset)=p; }
static unsigned word(void *object,unsigned offset) { return *(unsigned *)((char *)object+offset); }
static void *pointer(void *object,unsigned offset) { return *(void **)((char *)object+offset); }
static int probe(void *device,const struct id *id)
{
    unsigned char header[16],zero=0;
    unsigned offset;
    unsigned long size;
    (void)id;
    fixture_pci_event(1);
    if(pci_enable_device_mem(device) || pci_request_regions(device,"foreign pci fixture")) goto fail;
    if(pci_enable_device(device) || word(device,LDRV_ABI_PCI_DEV_ENABLE_COUNT)!=2) goto fail;
    pci_disable_device(device);
    mapped=pci_iomap(device,0,0);
    if(!mapped || word(device,LDRV_ABI_PCI_DEV_ENABLE_COUNT)!=1) goto fail;
    if(fixture_pci_mode()==0) {
        iowrite32(0x12345678,(char *)mapped+32);
        if(ioread32((char *)mapped+32)!=0x12345678) goto fail;
        sibling=pci_get_slot(pointer(device,LDRV_ABI_PCI_DEV_BUS),word(device,LDRV_ABI_PCI_DEV_DEVFN)&~7U);
        if(!sibling || word(sibling,LDRV_ABI_PCI_DEV_VENDOR)!=0x2005106b ||
            pointer(sibling,LDRV_ABI_PCI_DEV_BUS)!=pointer(device,LDRV_ABI_PCI_DEV_BUS)) goto fail;
        pci_set_master(sibling);
    } else {
        /* QEMU pci-testdev test 0 is a byte-write test. Read the descriptor
         * through the MMIO adapter, then verify the device's write counter. */
        memcpy_toio(mapped,&zero,1);
        memcpy_fromio(header,mapped,sizeof(header));
        offset=(unsigned)header[4]|((unsigned)header[5]<<8)|((unsigned)header[6]<<16)|((unsigned)header[7]<<24);
        size=*(unsigned long *)((char *)device+LDRV_ABI_PCI_DEV_RESOURCES+LDRV_ABI_RESOURCE_END)-
            *(unsigned long *)((char *)device+LDRV_ABI_PCI_DEV_RESOURCES+LDRV_ABI_RESOURCE_START)+1;
        if(header[1]!=1 || offset<16 || offset>=size || ioread32((char *)mapped+12)!=0) goto fail;
        memcpy_toio((char *)mapped+offset,header+8,1);
        if(ioread32((char *)mapped+12)!=1) goto fail;
    }
    /* Unmapping must retain the reservation; mapping again must reactivate it. */
    pci_iounmap(device,mapped); mapped=0;
    mapped=pci_iomap(device,0,0); if(!mapped) goto fail;
    if(fixture_pci_mode()!=0 && ioread32((char *)mapped+12)!=1) goto fail;
    /* Releasing the reservation must leave the independent mapping valid. */
    pci_release_regions(device);
    if(pci_request_regions(device,"foreign pci fixture again")) goto fail;
    self=pci_dev_get(device); if(self!=device) goto fail;
    if(fixture_pci_init_fail()==2) {
        /* Force failed-probe cleanup to remain busy until the native test
         * releases this reference, proving the native softc stays alive. */
        fixture_pci_retained_ref(drop_reference);
        fixture_pci_event(6);
        return -5;
    }
    fixture_pci_event(4);
    return 0;
fail:
    if(sibling) { pci_dev_put(sibling); sibling=0; }
    fixture_pci_event(5);
    return -5;
}
static void remove_device(void *device)
{
    fixture_pci_event(2);
    if(sibling) { pci_dev_put(sibling); sibling=0; }
    if(self) { pci_dev_put(self); self=0; }
    if(mapped) { pci_iounmap(device,mapped); mapped=0; }
    pci_release_regions(device);
    pci_disable_device(device);
}
int init_module(void)
{
    void *object;
    int error;
    __asm__ volatile("movq $driver,%0":"=r"(object));
    /* Synthetic vendor ffff must never match a real present PCI function. */
    ids[0].vendor=fixture_pci_mode()==0 ? 0xffff : 0x1b36;
    ids[0].device=fixture_pci_mode()==0 ? 0xff01 : 0x0005;
    ids[0].subvendor=ids[0].subdevice=~0U;
    put_pointer(object,LDRV_ABI_PCI_DRIVER_NAME,"foreign pci fixture");
    put_pointer(object,LDRV_ABI_PCI_DRIVER_IDS,ids);
    put_pointer(object,LDRV_ABI_PCI_DRIVER_PROBE,probe);
    put_pointer(object,LDRV_ABI_PCI_DRIVER_REMOVE,remove_device);
    error=__pci_register_driver(object,0,"foreign pci fixture");
    if(error) return error;
    /* Deliberately leave the registration after failed initialization. */
    return fixture_pci_init_fail()==1 ? -5 : 0;
}
void cleanup_module(void)
{
    /* The provider has already retired devices and registrations before exit. */
    fixture_pci_event(3);
}
