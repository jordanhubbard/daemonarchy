/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux ELF, capturable only on QEMU pci-testdev (1b36:0005).
 * Exercises the measured facade; contains no Linux driver implementation.
 */
static const char info[] __attribute__((used,section(".modinfo")))="name=linuxdrv_vm_probe\0license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
#define V(n) {LDRV_ABI_CRC_##n,#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
    V(__pci_register_driver),V(pci_unregister_driver),V(pci_enable_device),V(pci_disable_device),
    V(pci_request_regions),V(pci_release_regions),V(pci_iomap_wc),V(pci_iounmap),
    V(dma_alloc_attrs),V(dma_free_attrs),V(dma_set_mask),V(dma_set_coherent_mask),
    {LDRV_VM_CRC_vm_iomap_memory,"vm_iomap_memory"},{LDRV_VM_CRC_dma_mmap_attrs,"dma_mmap_attrs"},
};
extern int __pci_register_driver(void *,void *,const char *),pci_enable_device(void *),pci_request_regions(void *,const char *);
extern void pci_unregister_driver(void *),pci_disable_device(void *),pci_release_regions(void *),pci_iounmap(void *,void *);
extern void *pci_iomap_wc(void *,int,unsigned long),*dma_alloc_attrs(void *,unsigned long,unsigned long *,unsigned,unsigned long);
extern void dma_free_attrs(void *,unsigned long,void *,unsigned long,unsigned long);
extern int dma_set_mask(void *,unsigned long),dma_set_coherent_mask(void *,unsigned long);
extern int vm_iomap_memory(void *,unsigned long,unsigned long),dma_mmap_attrs(void *,void *,void *,unsigned long,unsigned long,unsigned long);
struct id { unsigned vendor,device,subvendor,subdevice,class_code,class_mask;unsigned long data; };
static const struct id ids[]={{0x1b36,5,~0U,~0U,0,0,0},{0}};
static _Alignas(8) unsigned char driver[LDRV_ABI_PCI_DRIVER_SIZE];
static void *pci_device,*dma_device,*buffer,*bar;
static unsigned long dma,bar_start;
static unsigned exits,removes,retired;
static int probe(void *d,const void *id)
{
    int error;(void)id;
    error=pci_enable_device(d);if(error)return error;
    error=pci_request_regions(d,"VM qualification");if(error)goto disable;
    bar=pci_iomap_wc(d,2,8192);if(!bar) { error=-19;goto release; }
    dma_device=(char *)d+LDRV_ABI_PCI_DEV_DEVICE;
    if(dma_set_mask(dma_device,~0UL) || dma_set_coherent_mask(dma_device,~0UL)) { error=-5;goto unmap; }
    buffer=dma_alloc_attrs(dma_device,8192,&dma,0xcc0,0);
    if(!buffer) { error=-12;goto unmap; }
    bar_start=*(unsigned long *)((char *)d+LDRV_ABI_PCI_DEV_RESOURCES+2*LDRV_ABI_RESOURCE_STRUCT_SIZE);
    pci_device=d;*(volatile unsigned *)buffer=0x1234abcd;*(volatile unsigned *)bar=0x5678abcd;
    __asm__ volatile("mfence":::"memory");return 0;
unmap:pci_iounmap(d,bar);bar=0;
release:pci_release_regions(d);
disable:pci_disable_device(d);return error;
}
static void remove_device(void *d)
{
    removes++;if(!retired && buffer)dma_free_attrs(dma_device,8192,buffer,dma,0);
    buffer=0;pci_iounmap(d,bar);bar=0;pci_release_regions(d);pci_disable_device(d);pci_device=0;
}
int fixture_mmap(void *argument,void *view)
{
    unsigned long kind=(unsigned long)argument;
    if(kind==1) {
        *(unsigned long *)((char *)view+LDRV_VM_PAGE_PROT)|=8;
        return vm_iomap_memory(view,bar_start,8192);
    }
    if(kind==2)*(unsigned long *)((char *)view+LDRV_VM_END)+=4096;
    return dma_mmap_attrs(dma_device,view,buffer,dma,8192,kind==3 ? 1 : 0);
}
unsigned long fixture_control(unsigned command)
{
    volatile unsigned after;
    switch(command) {
    case 0:return (unsigned long)dma_device;
    case 1:return (unsigned long)buffer;
    case 2:return (unsigned long)bar;
    case 3:if(!retired) { dma_free_attrs(dma_device,8192,buffer,dma,0);retired=1; }after=retired;return after;
    case 4:return exits;
    case 5:return removes;
    }
    return ~0UL;
}
int init_module(void)
{
    int error;
    *(const char **)(driver+LDRV_ABI_PCI_DRIVER_NAME)="VM qualification";
    *(const void **)(driver+LDRV_ABI_PCI_DRIVER_IDS)=ids;
    *(void **)(driver+LDRV_ABI_PCI_DRIVER_PROBE)=(void *)&probe;
    *(void **)(driver+LDRV_ABI_PCI_DRIVER_REMOVE)=(void *)&remove_device;
    error=__pci_register_driver(driver,0,"VM qualification");
    if(!error && !pci_device) { pci_unregister_driver(driver);return -19; }
    return error;
}
void cleanup_module(void) { exits++;pci_unregister_driver(driver); }
static const char mmap_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_mmap";
static const char control_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_control";
static const char empty_namespace[] __attribute__((used,section("__ksymtab_strings")))="";
__asm__(".pushsection __ksymtab,\"a\"\n.balign 4\n"
    ".long fixture_mmap - .\n.long mmap_name - .\n.long empty_namespace - .\n"
    ".long fixture_control - .\n.long control_name - .\n.long empty_namespace - .\n.popsection\n");
