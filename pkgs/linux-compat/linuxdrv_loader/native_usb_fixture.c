/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target virtual HCD on QEMU's dedicated PCI test device.
 * Wire descriptors describe a vendor loopback device; no hardware or Linux
 * driver source is included. All image offsets and imported CRCs are checked
 * independently against the retained Linux headers.
 */
#define A(n) LDRV_ABI_##n
#define U(n) LDRV_USB_##n
static const char module_name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_usb_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
#define VERSION(n) {A(CRC_##n),#n}
#define USB_VERSION(n) {U(CRC_##n),#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(__pci_register_driver),VERSION(pci_unregister_driver),VERSION(pci_enable_device),
    VERSION(pci_disable_device),VERSION(dma_set_mask),VERSION(dma_set_coherent_mask),
    VERSION(class_create),VERSION(class_destroy),VERSION(device_create),VERSION(device_destroy),
    USB_VERSION(usb_create_hcd),USB_VERSION(usb_add_hcd),USB_VERSION(usb_remove_hcd),USB_VERSION(usb_put_hcd),
    USB_VERSION(usb_hcd_link_urb_to_ep),USB_VERSION(usb_hcd_unlink_urb_from_ep),
    USB_VERSION(usb_hcd_check_unlink_urb),USB_VERSION(usb_hcd_giveback_urb),
    {0x6b800001,"fixture_usb_event"},{0x6b800002,"fixture_usb_pause"},
};
extern int __pci_register_driver(void *,void *,const char *),pci_enable_device(void *);
extern void pci_unregister_driver(void *),pci_disable_device(void *);
extern int dma_set_mask(void *,unsigned long long),dma_set_coherent_mask(void *,unsigned long long);
extern void *class_create(const char *),*device_create(void *,void *,unsigned,void *,const char *,...);
extern void class_destroy(void *),device_destroy(void *,unsigned);
extern void *usb_create_hcd(const void *,void *,const char *);
extern int usb_add_hcd(void *,unsigned,unsigned long),usb_hcd_link_urb_to_ep(void *,void *);
extern void usb_remove_hcd(void *),usb_put_hcd(void *),usb_hcd_unlink_urb_from_ep(void *,void *);
extern int usb_hcd_check_unlink_urb(void *,void *,int);
extern void usb_hcd_giveback_urb(void *,void *,int),fixture_usb_event(unsigned),fixture_usb_pause(unsigned);
static const char readd_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_readd";
static const char readd_namespace[] __attribute__((used,section("__ksymtab_strings")))="";
__asm__(".pushsection __ksymtab,\"a\"\n.balign 4\n"
    ".long fixture_readd - .\n.long readd_name - .\n.long readd_namespace - .\n.popsection\n");
static unsigned char pci_driver[A(PCI_DRIVER_SIZE)] __attribute__((aligned(8),used));
static unsigned char ids[64] __attribute__((aligned(8),used));
static unsigned char hc_driver[U(HC_DRIVER_SIZE)] __attribute__((aligned(8),used));
static void *hcd,*pci_device,*held,*device_class;
static unsigned connected_change=1,enabled,power,mode,echo_length,full_speed,seen_descriptor;
static unsigned char echo[256];
static unsigned r32(const void *p,unsigned offset) { return *(const unsigned *)((const char *)p+offset); }
static void w32(void *p,unsigned offset,unsigned value) { *(unsigned *)((char *)p+offset)=value; }
static void *rp(const void *p,unsigned offset) { return *(void *const *)((const char *)p+offset); }
static void wp(void *p,unsigned offset,const void *value) { *(const void **)((char *)p+offset)=value; }
static void copy(void *dest,const void *source,unsigned n)
{ unsigned char *d=dest;const unsigned char *s=source;while(n--)*d++=*s++; }
static unsigned minimum(unsigned a,unsigned b) { return a<b ? a : b; }
static int hc_start(void *h) { (void)h;connected_change=1;enabled=power=mode=seen_descriptor=0;fixture_usb_event(1);return 0; }
static void hc_stop(void *h) { (void)h;if(held)fixture_usb_event(99);fixture_usb_event(2); }
static int hc_status(void *h,void *buffer)
{ (void)h;((unsigned char *)buffer)[0]=connected_change ? 2 : 0;((unsigned char *)buffer)[1]=0;return connected_change ? 2 : 0; }
static int hc_control(void *h,unsigned request,unsigned value,unsigned index,unsigned char *buffer,unsigned length)
{
    unsigned status;
    (void)h;fixture_usb_pause(1);fixture_usb_event(3);
    if(request==0xa006 && value==0x2900 && length>=U(HUB_DESCRIPTOR_SIZE)) {
        for(unsigned i=0;i<U(HUB_DESCRIPTOR_SIZE);i++)buffer[i]=0;
        buffer[0]=U(HUB_DESCRIPTOR_SIZE);buffer[1]=0x29;buffer[2]=9;buffer[3]=9;return 0;
    }
    if(request==0xa000 && length>=4) { for(unsigned i=0;i<4;i++)buffer[i]=0;return 0; }
    if(index<1 || index>9)return -32;
    if(request==0xa300 && length>=4) {
        status=(power&(1U<<index)) ? 0x100 : 0;
        if(index==1)status|=1|(full_speed ? 0 : 0x400)|(enabled ? 2 : 0);
        buffer[0]=status;buffer[1]=status>>8;
        buffer[2]=index==1 ? connected_change : 0;buffer[3]=0;return 0;
    }
    if(request==0x2303) {
        if(value==8)power|=1U<<index;
        else if(value==4 && index==1) { enabled=1;connected_change|=16; }
        else return -32;
        return 0;
    }
    if(request==0x2301) {
        if(value==8)power&=~(1U<<index);
        else if(value==16) { if(index==1)connected_change&=~1U; }
        else if(value==20) { if(index==1)connected_change&=~16U; }
        else if(value!=1 && value!=2 && value!=17 && value!=18 && value!=19)return -32;
        return 0;
    }
    return -32;
}
static void complete(void *h,void *urb,unsigned actual,int status)
{
    w32(urb,U(URB_ACTUAL_LENGTH),actual);usb_hcd_unlink_urb_from_ep(h,urb);
    usb_hcd_giveback_urb(h,urb,status);
}
static const unsigned char device_desc[]={18,1,0,2,0,0,0,64,0xff,0xff,0x44,0x4c,0,1,1,2,0,1};
static const unsigned char config_desc[]={9,2,39,0,1,1,0,0x80,1,
    9,4,0,0,3,0xff,0,0,0,7,5,0x81,2,0,2,0,7,5,2,2,0,2,0,
    7,5,0x83,3,8,0,4};
static const unsigned char vendor_string[]={10,3,'T',0,'e',0,'s',0,'t',0};
static const unsigned char product_string[]={18,3,'L',0,'o',0,'o',0,'p',0,'b',0,'a',0,'c',0,'k',0};
static int hc_enqueue(void *h,void *urb,unsigned gfp)
{
    unsigned char *buffer=rp(urb,U(URB_TRANSFER_BUFFER)),*setup=rp(urb,U(URB_SETUP_PACKET));
    unsigned length=r32(urb,U(URB_TRANSFER_BUFFER_LENGTH)),actual=0,pipe=r32(urb,U(URB_PIPE));
    const unsigned char *source=0;
    int status=0;
    if(gfp!=0xcc0)return -22;
    fixture_usb_pause(1);if(usb_hcd_link_urb_to_ep(h,urb))return -5;
    if(!(r32(urb,U(URB_TRANSFER_FLAGS))&U(URB_NO_TRANSFER_DMA_MAP)) ||
        !rp(urb,U(URB_TRANSFER_DMA)))fixture_usb_event(99);
    if((pipe>>30)==U(PIPE_CONTROL)) {
        const unsigned char *ep=rp(urb,U(URB_EP));
        if((ep[4]|((unsigned)ep[5]<<8))!=(full_speed && seen_descriptor ? 8U : 64U))fixture_usb_event(99);
        if(!setup)status=-22;
        else if(setup[0]==0x40 && setup[1]==0x5a && !length)mode=setup[2];
        else if(setup[0]==0x80 && setup[1]==6) {
            if(setup[3]==1) { source=device_desc;actual=sizeof(device_desc); }
            else if(setup[3]==2) { source=config_desc;actual=sizeof(config_desc); }
            else if(setup[3]==3 && setup[2]==0) { source=(const unsigned char *)"\x04\x03\x09\x04";actual=4; }
            else if(setup[3]==3 && setup[2]==1) { source=vendor_string;actual=sizeof(vendor_string); }
            else if(setup[3]==3 && setup[2]==2) { source=product_string;actual=sizeof(product_string); }
            else status=-32;
        } else if(setup[0]==0x80 && setup[1]==8 && length) { buffer[0]=1;actual=1; }
        else if((setup[0]&0x80) && setup[1]==0 && length==2) { buffer[0]=buffer[1]=0;actual=2; }
        else if(setup[1]!=9 && setup[1]!=11 && setup[1]!=1)status=-32;
        if(source) {
            actual=minimum(actual,length);copy(buffer,source,actual);
            if(source==device_desc && actual>=8) {
                if(full_speed)buffer[7]=8;
                seen_descriptor=1;
            }
            if(source==config_desc && full_speed) {
                if(actual>23) { buffer[22]=64;buffer[23]=0; }
                if(actual>30) { buffer[29]=64;buffer[30]=0; }
            }
        }
        fixture_usb_event(4);
    } else if((pipe>>30)==U(PIPE_BULK) || (pipe>>30)==U(PIPE_INTERRUPT)) {
        if((pipe>>30)==U(PIPE_INTERRUPT)) {
            if(r32(urb,U(URB_INTERVAL))!=(full_speed ? 4U : 8U))fixture_usb_event(99);
            fixture_usb_event(11);
        }
        if(!(pipe&0x80)) { echo_length=minimum(length,sizeof(echo));copy(echo,buffer,echo_length);actual=echo_length; }
        else if(mode==1) {
            if(held) { complete(h,urb,0,-16);return 0; }
            held=urb;fixture_usb_event(8);return 0;
        } else {
            actual=minimum(length,echo_length);
            if(mode==2)actual/=2;
            copy(buffer,echo,actual);
            if(mode==3)actual=length+1;
            if(mode==4) { actual=0;status=-32; }
        }
        fixture_usb_event(5);
    } else status=-95;
    complete(h,urb,actual,status);return 0;
}
static int hc_dequeue(void *h,void *urb,int status)
{
    int error=usb_hcd_check_unlink_urb(h,urb,status);
    if(error)return error;
    if(held!=urb) { fixture_usb_event(99);return -5; }
    fixture_usb_pause(2);held=0;fixture_usb_event(6);complete(h,urb,0,0);return 0;
}
static int enable_device(void *h,void *d)
{
    const unsigned char *ep=(const unsigned char *)d+U(USB_DEVICE_EP0);
    (void)h;
    if((ep[4]|((unsigned)ep[5]<<8))!=64U)fixture_usb_event(99);
    return 0;
}
static void free_device(void *h,void *d) { (void)h;(void)d;fixture_usb_event(7); }
static int address_device(void *h,void *d,unsigned timeout) { (void)h;(void)d;return timeout==1000 ? 0 : -22; }
static void endpoint_reset(void *h,void *ep) { (void)h;(void)ep;fixture_usb_event(10); }
static int probe(void *pci,const void *id)
{
    void *dev=(char *)pci+A(PCI_DEV_DEVICE);
    void *controller;
    int error;
    (void)id;
    error=pci_enable_device(pci);if(error)return error;
    error=dma_set_mask(dev,0xffffffffULL);if(!error)error=dma_set_coherent_mask(dev,0xffffffffULL);
    if(error) { pci_disable_device(pci);return error; }
    controller=device_create(device_class,dev,0,0,"usb-fixture-controller");
    if((unsigned long)controller>=(unsigned long)-4095) { pci_disable_device(pci);return (int)(long)controller; }
    hcd=usb_create_hcd(hc_driver,controller,"native USB fixture");
    if(!hcd) { device_destroy(device_class,0);pci_disable_device(pci);return -12; }
    wp(hcd,U(USB_BUS_SYSDEV),dev);
    error=usb_add_hcd(hcd,0,0);
    if(error) { usb_put_hcd(hcd);hcd=0;device_destroy(device_class,0);pci_disable_device(pci);return error; }
    pci_device=pci;return 0;
}
static void remove_device(void *pci)
{
    if(hcd) { usb_remove_hcd(hcd);usb_put_hcd(hcd);hcd=0; }
    device_destroy(device_class,0);
    pci_device=0;pci_disable_device(pci);
}
int init_module(void)
{
    int error;
    device_class=class_create("usb_fixture");
    if((unsigned long)device_class>=(unsigned long)-4095)return (int)(long)device_class;
    wp(hc_driver,U(HC_DRIVER_START),(const void *)hc_start);wp(hc_driver,U(HC_DRIVER_STOP),(const void *)hc_stop);
    wp(hc_driver,U(HC_DRIVER_HUB_STATUS_DATA),(const void *)hc_status);wp(hc_driver,U(HC_DRIVER_HUB_CONTROL),(const void *)hc_control);
    wp(hc_driver,U(HC_DRIVER_URB_ENQUEUE),(const void *)hc_enqueue);wp(hc_driver,U(HC_DRIVER_URB_DEQUEUE),(const void *)hc_dequeue);
    wp(hc_driver,U(HC_DRIVER_ENABLE_DEVICE),(const void *)enable_device);wp(hc_driver,U(HC_DRIVER_FREE_DEV),(const void *)free_device);
    wp(hc_driver,U(HC_DRIVER_ADDRESS_DEVICE),(const void *)address_device);w32(hc_driver,U(HC_DRIVER_FLAGS),U(HCD_USB2)|U(HCD_DMA));
    wp(hc_driver,U(HC_DRIVER_ENDPOINT_RESET),(const void *)endpoint_reset);
    w32(ids,0,0x1b36);w32(ids,4,5);w32(ids,8,0xffffffffU);w32(ids,12,0xffffffffU);
    wp(pci_driver,A(PCI_DRIVER_NAME),"native USB fixture");wp(pci_driver,A(PCI_DRIVER_IDS),ids);
    wp(pci_driver,A(PCI_DRIVER_PROBE),(const void *)probe);wp(pci_driver,A(PCI_DRIVER_REMOVE),(const void *)remove_device);
    error=__pci_register_driver(pci_driver,0,"linuxdrv_usb_probe");
    if(error)class_destroy(device_class);
    return error;
}
void cleanup_module(void) { pci_unregister_driver(pci_driver);class_destroy(device_class); }
/* Native test invokes this symbol while the ELF owner remains loaded. */
int fixture_readd(void)
{ if(!hcd || !pci_device)return -19;usb_remove_hcd(hcd);full_speed^=1;return usb_add_hcd(hcd,0,0); }
