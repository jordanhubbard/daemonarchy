/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target PCI driver fixture. Numeric layout/CRC facts come
 * from the independently checked profile; no Linux driver source is linked.
 * The physical run uses a mock device. Only QEMU test devices 1b36:0005 and 1234:11e8 are capturable on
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
    VERSION(snd_card_new),VERSION(snd_card_register),VERSION(snd_card_free),VERSION(snd_pcm_new),VERSION(snd_pcm_set_ops),
    VERSION(_snd_pcm_stream_lock_irqsave),VERSION(snd_pcm_stream_unlock_irqrestore),
    {0x6b780008,"fixture_pci_irqs_enabled"},{0x6b780009,"fixture_pci_alsa_cards"},
    VERSION(dma_map_page_attrs),VERSION(dma_unmap_page_attrs),VERSION(dma_map_sg_attrs),VERSION(dma_unmap_sg_attrs),
    VERSION(__dma_sync_single_for_cpu),VERSION(__dma_sync_single_for_device),
    VERSION(sg_alloc_table),VERSION(sg_free_table),VERSION(sg_next),VERSION(sg_alloc_table_from_pages_segment),
    VERSION(page_offset_base),VERSION(vmemmap_base),VERSION(phys_base),VERSION(is_vmalloc_addr),VERSION(vmalloc_to_page),
    {0x6b780006,"fixture_pci_stream_buffer"},{0x6b780007,"fixture_pci_stream_seen"},
    VERSION(dma_alloc_attrs),VERSION(dma_free_attrs),VERSION(dma_set_mask),VERSION(dma_set_coherent_mask),
    {0x6b780004,"fixture_pci_retained_ref"},{0x6b780005,"fixture_pci_pause"}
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
extern void fixture_pci_pause(void);
extern int dma_set_mask(void *,unsigned long),dma_set_coherent_mask(void *,unsigned long);
extern void *dma_alloc_attrs(void *,unsigned long,unsigned long *,unsigned,unsigned long);
extern void dma_free_attrs(void *,unsigned long,void *,unsigned long,unsigned long);
extern unsigned long page_offset_base,vmemmap_base,phys_base;
extern void *fixture_pci_stream_buffer(void);
extern int fixture_pci_stream_seen(unsigned long);
extern unsigned long dma_map_page_attrs(void *,void *,unsigned long,unsigned long,int,unsigned long);
extern void dma_unmap_page_attrs(void *,unsigned long,unsigned long,int,unsigned long);
extern void __dma_sync_single_for_cpu(void *,unsigned long,unsigned long,int);
extern void __dma_sync_single_for_device(void *,unsigned long,unsigned long,int);
extern unsigned dma_map_sg_attrs(void *,void *,int,int,unsigned long);
extern void dma_unmap_sg_attrs(void *,void *,int,int,unsigned long);
extern int sg_alloc_table(void *,unsigned,unsigned),sg_alloc_table_from_pages_segment(void *,void **,unsigned,unsigned,unsigned long,unsigned,unsigned);
extern void sg_free_table(void *),*sg_next(void *),*vmalloc_to_page(const void *);
extern _Bool is_vmalloc_addr(const void *);
static _Alignas(8) unsigned char stream_table[LDRV_ABI_SGT_SIZE];
static void *stream_head;
static unsigned stream_entries;
extern int snd_card_new(void *,int,const char *,void *,int,void **),snd_card_register(void *),snd_card_free(void *);
extern int snd_pcm_new(void *,const char *,int,int,int,void **);
extern void snd_pcm_set_ops(void *,int,const void *);
extern unsigned long _snd_pcm_stream_lock_irqsave(void *);
extern void snd_pcm_stream_unlock_irqrestore(void *,unsigned long);
extern int fixture_pci_irqs_enabled(void);
extern unsigned fixture_pci_alsa_cards(void);
static void *alsa_card,*exit_card;
static int alsa_nonatomic;
static _Alignas(8) unsigned char pcm_buffer[8192];
static int alsa_open(void *substream)
{
    unsigned char *runtime=*(void **)((char *)substream+LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
    unsigned char *hw=runtime+LDRV_ABI_SND_PCM_RUNTIME_HW;
    *(unsigned long *)(hw+8)=1UL<<2;*(unsigned *)(hw+20)=*(unsigned *)(hw+24)=48000;
    *(unsigned *)(hw+28)=*(unsigned *)(hw+32)=2;*(unsigned long *)(hw+40)=8192;
    *(unsigned long *)(hw+48)=1024;*(unsigned long *)(hw+56)=4096;
    return 0;
}
static int alsa_close(void *substream) { (void)substream;return 0; }
static int alsa_params(void *substream,void *params)
{
    char *runtime=*(void **)((char *)substream+LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
    (void)params;*(void **)(runtime+LDRV_ABI_SND_PCM_RUNTIME_DMA_AREA)=pcm_buffer;
    *(unsigned long *)(runtime+LDRV_ABI_SND_PCM_RUNTIME_DMA_ADDR)=0x123000;
    *(unsigned long *)(runtime+LDRV_ABI_SND_PCM_RUNTIME_DMA_BYTES)=8192;return 0;
}
static int alsa_trigger(void *substream,int command)
{
    (void)substream;
    if(command!=0 && command!=1)return -22;
    if(fixture_pci_irqs_enabled()!=alsa_nonatomic)return -5;
    if(alsa_nonatomic)fixture_pci_pause();
    return 0;
}
static unsigned long alsa_pointer(void *substream) { (void)substream;return 256; }
static int test_alsa(void *device)
{
    void *pcm,*stream;
    void *pcm_ops[9]={alsa_open,alsa_close,0,alsa_params,alsa_close,alsa_close,alsa_trigger,0,alsa_pointer};
    unsigned long flags;
    alsa_nonatomic=fixture_pci_init_fail()&1;
    if(snd_card_new((char *)device+LDRV_ABI_PCI_DEV_DEVICE,-1,"fixture",0,0,&alsa_card) ||
        snd_pcm_new(alsa_card,"silent fixture",0,1,0,&pcm))return -5;
    *((unsigned char *)pcm+LDRV_ABI_SND_PCM_NONATOMIC)=(unsigned char)alsa_nonatomic;
    snd_pcm_set_ops(pcm,0,pcm_ops);
    if(snd_card_register(alsa_card))return -5;
    stream=*(void **)((char *)pcm+LDRV_ABI_SND_PCM_STREAMS+LDRV_ABI_SND_PCM_STR_SUBSTREAM);
    flags=_snd_pcm_stream_lock_irqsave(stream);
    if(fixture_pci_irqs_enabled()!=alsa_nonatomic)return -5;
    if(snd_card_free(alsa_card)!=-16)return -5;
    snd_pcm_stream_unlock_irqrestore(stream,flags);
    if(!fixture_pci_irqs_enabled())return -5;
    return 0;
}
struct id { unsigned vendor,device,subvendor,subdevice,class_code,class_mask; unsigned long data; };
static struct id ids[2];
static _Alignas(8) unsigned char driver[LDRV_ABI_PCI_DRIVER_SIZE] __attribute__((used));
static void *mapped,*sibling,*self,*dma_device,*dma_buffer;
static unsigned long dma_address;
static void write64(unsigned offset,unsigned long value)
{
    iowrite32((unsigned)value,(char *)mapped+offset);
    iowrite32((unsigned)(value>>32),(char *)mapped+offset+4);
}
static int dma_transfer(unsigned long source,unsigned long destination,unsigned command)
{
    unsigned n;
    write64(0x80,source); write64(0x88,destination); write64(0x90,1024);
    iowrite32(command,(char *)mapped+0x98);
    for(n=0;n<200;n++) {
        if(!(ioread32((char *)mapped+0x98)&1)) return 0;
        fixture_pci_pause();
    }
    return -5;
}
static int test_dma(void *device)
{
    unsigned n;
    unsigned char *data;
    dma_device=(char *)device+LDRV_ABI_PCI_DEV_DEVICE;
    if(*(unsigned long *)((char *)dma_device+LDRV_ABI_DEVICE_COHERENT_DMA_MASK)!=0xffffffffUL ||
        **(unsigned long **)((char *)dma_device+LDRV_ABI_DEVICE_DMA_MASK)!=0xffffffffUL) return -5;
    if(dma_set_mask(dma_device,0x1fffffffffUL) || dma_set_coherent_mask(dma_device,0xffffffffUL)) return -5;
    if(*(unsigned long *)((char *)dma_device+LDRV_ABI_DEVICE_COHERENT_DMA_MASK)!=0xffffffffUL ||
        **(unsigned long **)((char *)dma_device+LDRV_ABI_DEVICE_DMA_MASK)!=0x1fffffffffUL) return -5;
    if(dma_set_mask(dma_device,0xffffffffUL)) return -5;
    dma_buffer=dma_alloc_attrs(dma_device,8192,&dma_address,0xcc0,0);
    if(!dma_buffer || (dma_address&4095) || dma_address>0xffffffffUL-8191) return -5;
    if(dma_set_coherent_mask(dma_device,0x1fffffffffUL)!=-16) return -5;
    data=dma_buffer;
    for(n=0;n<8192;n++) if(data[n]) return -5;
    for(n=0;n<1024;n++) data[n]=(unsigned char)(n*17+31);
    pci_set_master(device);
    if(dma_transfer(dma_address,0x40000,1) || dma_transfer(0x40000,dma_address+4096,3)) return -5;
    for(n=0;n<1024;n++) if(data[4096+n]!=(unsigned char)(n*17+31)) return -5;
    /* Invalid frees must retain the DMA hold and leave the mapping usable. */
    dma_free_attrs(dma_device,8191,dma_buffer,dma_address,0);
    if(dma_set_coherent_mask(dma_device,0xffffffffUL)!=-16) return -5;
    return 0;
}
static void *inline_page(const void *address)
{
    /* Match the compiled module's __phys_addr_nodebug branches. phys_base is
     * the virtual-page encoding bias; no value here goes to hardware. */
    unsigned long va=(unsigned long)address,physical;
    if(va>=0xffffffff80000000UL) physical=va-0xffffffff80000000UL+phys_base;
    else physical=va-page_offset_base;
    return (void *)(vmemmap_base+((physical>>12)<<6));
}
static int test_stream(void)
{
    unsigned char *cpu=fixture_pci_stream_buffer();
    void *pages[2],*entry;
    unsigned long dma;
    unsigned i;
    if(!cpu) return -5;
    pages[0]=inline_page(cpu);pages[1]=inline_page(cpu+4096);
    if(is_vmalloc_addr(cpu) && vmalloc_to_page(cpu)!=pages[0]) return -5;
    /* The native buffer is physically above 4 GiB and the device mask is 32
     * bits. The native helper checks this independently of the foreign view. */
    for(i=0;i<1024;i++) { cpu[37+i]=(unsigned char)(i*19+7);cpu[4096+53+i]=0; }
    dma=dma_map_page_attrs(dma_device,pages[0],37,1024,1,0);
    if(dma==~0UL || fixture_pci_stream_seen(dma) || dma_transfer(dma,0x40000,1)) return -5;
    dma_unmap_page_attrs(dma_device,dma,1024,1,0);
    dma=dma_map_page_attrs(dma_device,pages[1],53,1024,2,0);
    if(dma==~0UL || fixture_pci_stream_seen(dma) || dma_transfer(0x40000,dma,3)) return -5;
    dma_unmap_page_attrs(dma_device,dma,1024,2,0);
    for(i=0;i<1024;i++) if(cpu[4096+53+i]!=(unsigned char)(i*19+7)) return -5;
    /* Bidirectional mappings can hand ownership back and forth explicitly. */
    dma=dma_map_page_attrs(dma_device,pages[0],37,1024,0,0);
    if(dma==~0UL || fixture_pci_stream_seen(dma)) return -5;
    __dma_sync_single_for_cpu(dma_device,dma,1024,0);
    for(i=0;i<1024;i++) cpu[37+i]=(unsigned char)(i*23+11);
    __dma_sync_single_for_device(dma_device,dma,1024,0);
    if(dma_transfer(dma,0x40000,1)) return -5;
    dma_unmap_page_attrs(dma_device,dma,1024,0,0);
    if(sg_alloc_table(stream_table,2,0xcc0)) return -5;
    stream_head=*(void **)(stream_table+LDRV_ABI_SGT_SGL);entry=stream_head;
    for(i=0;i<2;i++) {
        *(unsigned long *)((char *)entry+LDRV_ABI_SG_PAGE)=(unsigned long)pages[i]|(i ? 2UL : 0UL);
        *(unsigned *)((char *)entry+LDRV_ABI_SG_OFFSET)=i ? 53 : 37;
        *(unsigned *)((char *)entry+LDRV_ABI_SG_LENGTH)=1024;
        entry=sg_next(entry);
    }
    stream_entries=dma_map_sg_attrs(dma_device,stream_head,2,0,0);
    if(stream_entries!=2) return -5;
    entry=stream_head;
    for(i=0;i<2;i++) {
        unsigned long address=*(unsigned long *)((char *)entry+LDRV_ABI_SG_DMA);
        if(*(unsigned *)((char *)entry+LDRV_ABI_SG_DMA_LENGTH)!=1024 || fixture_pci_stream_seen(address) ||
            dma_transfer(i ? 0x40000 : address,i ? address : 0x40000,i ? 3 : 1)) return -5;
        entry=sg_next(entry);
    }
    /* In-flight SG ownership refuses table destruction. */
    sg_free_table(stream_table);
    if(*(void **)(stream_table+LDRV_ABI_SGT_SGL)!=stream_head) return -5;
    if(fixture_pci_init_fail()==3) return 0; /* hold this mapping for unload */
    dma_unmap_sg_attrs(dma_device,stream_head,2,0,0);stream_entries=0;
    sg_free_table(stream_table);stream_head=0;
    for(i=0;i<1024;i++) if(cpu[4096+53+i]!=(unsigned char)(i*23+11)) return -5;
    /* Exercise the seven-argument page-array constructor through ELF calls. */
    if(sg_alloc_table_from_pages_segment(stream_table,pages,2,37,5000,4096,0xcc0)) return -5;
    stream_head=*(void **)(stream_table+LDRV_ABI_SGT_SGL);
    stream_entries=dma_map_sg_attrs(dma_device,stream_head,2,1,0);
    if(stream_entries!=2) return -5;
    dma_unmap_sg_attrs(dma_device,stream_head,2,1,0);stream_entries=0;
    sg_free_table(stream_table);stream_head=0;
    return 0;
}
static void drop_reference(void)
{
    if(alsa_card) { if(snd_card_free(alsa_card))fixture_pci_event(5);alsa_card=0; }
    if(stream_entries) { dma_unmap_sg_attrs(dma_device,stream_head,(int)stream_entries,0,0);stream_entries=0; }
    if(stream_head) { sg_free_table(stream_table);stream_head=0; }
    if(dma_buffer) { dma_free_attrs(dma_device,8192,dma_buffer,dma_address,0); dma_buffer=0; }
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
    } else if(fixture_pci_mode()==2) {
        if(ioread32(mapped)!=0x010000ed || test_dma(device) || test_stream()) goto fail;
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
    if(fixture_pci_mode()==1 && ioread32((char *)mapped+12)!=1) goto fail;
    /* Releasing the reservation must leave the independent mapping valid. */
    pci_release_regions(device);
    if(pci_request_regions(device,"foreign pci fixture again")) goto fail;
    if(test_alsa(device))goto fail;
    self=pci_dev_get(device); if(self!=device) goto fail;
    if(fixture_pci_init_fail()>=2) {
        /* Force failed-probe cleanup to remain busy until the native test
         * releases this reference, proving the native softc stays alive. */
        /* EDU must be retained by DMA alone, not the ordinary self reference. */
        if(fixture_pci_mode()==2) {
            pci_dev_put(self); self=0;
            if(fixture_pci_init_fail()==3) {
                dma_free_attrs(dma_device,8192,dma_buffer,dma_address,0);dma_buffer=0;
            }
        }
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
    drop_reference();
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
    ids[0].vendor=fixture_pci_mode()==0 ? 0xffff : fixture_pci_mode()==2 ? 0x1234 : 0x1b36;
    ids[0].device=fixture_pci_mode()==0 ? 0xff01 : fixture_pci_mode()==2 ? 0x11e8 : 0x0005;
    ids[0].subvendor=ids[0].subdevice=~0U;
    put_pointer(object,LDRV_ABI_PCI_DRIVER_NAME,"foreign pci fixture");
    put_pointer(object,LDRV_ABI_PCI_DRIVER_IDS,ids);
    put_pointer(object,LDRV_ABI_PCI_DRIVER_PROBE,probe);
    put_pointer(object,LDRV_ABI_PCI_DRIVER_REMOVE,remove_device);
    error=__pci_register_driver(object,0,"foreign pci fixture");
    if(error) return error;
    if(snd_card_new(0,-1,"exit lifetime",0,16,&exit_card))return -5;
    *(unsigned long *)(*(char **)((char *)exit_card+LDRV_ABI_SND_CARD_PRIVATE_DATA))=0xadcafe1234UL;
    /* Deliberately leave the registration after failed initialization. */
    return fixture_pci_init_fail()==1 ? -5 : 0;
}
void cleanup_module(void)
{
    /* The provider has already retired devices and registrations before exit. */
    if(fixture_pci_alsa_cards()!=1 || !exit_card)fixture_pci_event(5);
    else if(**(unsigned long **)((char *)exit_card+LDRV_ABI_SND_CARD_PRIVATE_DATA)!=0xadcafe1234UL)
        fixture_pci_event(5);
    if(exit_card) { if(snd_card_free(exit_card))fixture_pci_event(5);exit_card=0; }
    fixture_pci_event(3);
}
