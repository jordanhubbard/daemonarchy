/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux ELF exercising the measured opaque T2 link profile.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_link_fixture";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
static const struct version versions[] __attribute__((used,section("__versions")))={
    {LDRV_ABI_CRC___pci_register_driver,"__pci_register_driver"},
    {LDRV_ABI_CRC_pci_unregister_driver,"pci_unregister_driver"},
    {LDRV_ABI_CRC_pci_dev_put,"pci_dev_put"},
    {LDRV_ABI_CRC_class_create,"class_create"},{LDRV_ABI_CRC_class_destroy,"class_destroy"},
    {LDRV_ABI_CRC_device_create,"device_create"},{LDRV_ABI_CRC_device_destroy,"device_destroy"},
    {LDRV_ABI_CRC_device_link_add,"device_link_add"},{LDRV_ABI_CRC_device_link_del,"device_link_del"},
    {0x8b8c0001,"fixture_link_event"},{0x8b8c0002,"fixture_link_ready"},
    {0x8b8c0003,"fixture_link_exit"},{0x8b8c0004,"fixture_link_mode"},{0x8b8c0005,"fixture_link_supplier"}
};
extern int __pci_register_driver(void *,void *,const char *);
extern void pci_unregister_driver(void *);
extern void pci_dev_put(void *);
extern void *fixture_link_supplier(void);
extern void *device_link_add(void *,void *,unsigned);
extern void device_link_del(void *);
extern int fixture_link_event(unsigned,void *),fixture_link_ready(void *,void *,void *,void *),fixture_link_mode(void);
extern void fixture_link_exit(void);
extern void *class_create(const char *);
extern void class_destroy(void *);
extern void *device_create(const void *,void *,unsigned,void *,const char *,...);
extern void device_destroy(const void *,unsigned);
static void *devices[2],*link,*class_image,*class_device;
static int mode;
static void *image(unsigned n) { return (char *)devices[n]+LDRV_ABI_PCI_DEV_DEVICE; }
static int probe(void *dev,const void *id)
{
    int n;(void)id;n=fixture_link_event('B',dev);if(n<0 || n>1)return -5;devices[n]=dev;
    if(mode==4 && n==1) {
        link=device_link_add(image(0),image(1),6);
        return link ? -5 : -22;
    }
    return 0;
}
static void remove_device(void *dev)
{
    (void)fixture_link_event('D',dev);
    if(dev==devices[0]) {
        if(mode==0 || mode==2) { device_link_del(link);device_link_del(link);link=0; }
        if(mode==0 || mode==5)pci_dev_put(devices[1]);
    }
    /* A driverless VHCI-style anchor is destroyed by the supplier itself,
     * after its own callbacks stop, not by an invented native driver unbind. */
    if(mode==7 && dev==devices[1]) { device_destroy(class_image,0);class_destroy(class_image);class_device=0;class_image=0; }
}
static int prepare(void *dev) { return fixture_link_event('P',dev); }
static void complete(void *dev) { (void)fixture_link_event('C',dev); }
static int suspend_device(void *dev) { return fixture_link_event('S',dev); }
static int resume_device(void *dev) { return fixture_link_event('R',dev); }
static void *pm[23]={(void *)prepare,(void *)complete,(void *)suspend_device,(void *)resume_device};
struct id { unsigned vendor,device,subvendor,subdevice,class_code,class_mask;unsigned long data; };
static const struct id consumer_ids[]={{0x1b36,0x0005,~0U,~0U,0,0,0},{0}};
static const struct id ids[]={{0x1b36,0x0005,~0U,~0U,0,0,0},{0x1234,0x11e8,~0U,~0U,0,0,0},{0}};
static void *driver[LDRV_ABI_PCI_DRIVER_SIZE/8]={
    [LDRV_ABI_PCI_DRIVER_NAME/8]=(void *)"linuxdrv_link_fixture",[LDRV_ABI_PCI_DRIVER_IDS/8]=(void *)ids,
    [LDRV_ABI_PCI_DRIVER_PROBE/8]=(void *)probe,[LDRV_ABI_PCI_DRIVER_REMOVE/8]=(void *)remove_device,
    [LDRV_ABI_PCI_DRIVER_PM/8]=(void *)pm
};
int init_module(void)
{
    unsigned i;int error;mode=fixture_link_mode();
    if(mode==0 || mode==5)driver[LDRV_ABI_PCI_DRIVER_IDS/8]=(void *)consumer_ids;
    error=__pci_register_driver(driver,0,"linuxdrv_link_fixture");if(error)return error;
    for(i=0;i<23;i++)pm[i]=0;
    if(mode==0 || mode==5) { devices[1]=fixture_link_supplier();if(!devices[1])return -5; }
    if(mode!=4) {
        unsigned flags=(mode==0 || mode==2 || mode==5) ? 1U : 6U;
        if(mode==7) {
            class_image=class_create("linuxdrv_link_client");if((unsigned long)class_image>=(unsigned long)-4095)return -5;
            class_device=device_create(class_image,image(1),0,0,"linuxdrv_link_client");
            if((unsigned long)class_device>=(unsigned long)-4095)return -5;
        }
        link=device_link_add(mode==7 ? class_device : image(0),image(1),flags);if(!link)return -5;
        if(device_link_add(mode==7 ? class_device : image(0),image(1),flags)!=link)return -5;
        if(mode==2 && device_link_add(image(0),image(1),6)!=link)return -5;
    }
    error=fixture_link_ready(driver,mode==4 ? 0 : link,mode==4 ? 0 : (mode==7 ? class_device : image(0)),mode==4 ? 0 : image(1));return error ? error : (mode==3 ? -5 : 0);
}
void cleanup_module(void)
{
    pci_unregister_driver(driver);fixture_link_exit();
}
