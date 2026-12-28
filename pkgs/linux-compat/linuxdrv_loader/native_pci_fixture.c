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
    VERSION(__kmalloc_noprof),VERSION(__kmalloc_cache_noprof),VERSION(__kmalloc_large_noprof),VERSION(kmalloc_caches),
    VERSION(kfree),VERSION(kvfree),VERSION(krealloc_noprof),VERSION(kmemdup_noprof),VERSION(vmalloc_noprof),VERSION(vfree),
    VERSION(vzalloc_noprof),VERSION(__kvmalloc_node_noprof),VERSION(get_free_pages_noprof),VERSION(free_pages),
    VERSION(_raw_spin_lock_irqsave),VERSION(_raw_spin_unlock_irqrestore),
    {0x6b78000a,"fixture_pci_memory_check"},
    VERSION(__pci_register_driver),VERSION(pci_enable_device),VERSION(pci_enable_device_mem),
    VERSION(dev_driver_string),
    VERSION(pci_disable_device),VERSION(pci_request_regions),VERSION(pci_release_regions),
    VERSION(pci_iomap),VERSION(pci_iomap_wc),VERSION(pci_iounmap),VERSION(pci_dev_get),VERSION(pci_dev_put),VERSION(pci_get_slot),
    {0x6b78000e,"fixture_pci_mapping_cache"},{0x6b78000f,"fixture_pci_mapping_lifetimes"},
    VERSION(pci_alloc_irq_vectors),VERSION(pci_free_irq_vectors),VERSION(pci_irq_vector),
    VERSION(pci_request_irq),VERSION(pci_free_irq),VERSION(synchronize_irq),VERSION(disable_irq),VERSION(enable_irq),
    {0x6b78000d,"fixture_pci_mask_snapshot"},{0x6b78000b,"fixture_pci_ithread"},{0x6b78000c,"fixture_pci_control"},
    VERSION(pci_set_master),VERSION(ioread32),VERSION(iowrite32),VERSION(memcpy_fromio),VERSION(memcpy_toio),VERSION(memset_io),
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
    VERSION(dma_pool_create),VERSION(dma_pool_alloc),VERSION(dma_pool_free),VERSION(dma_pool_destroy),
    {0x6b780004,"fixture_pci_retained_ref"},{0x6b780005,"fixture_pci_pause"}
};
extern void *__kmalloc_noprof(unsigned long,unsigned),*__kmalloc_large_noprof(unsigned long,unsigned);
extern void *__kmalloc_cache_noprof(void *,unsigned,unsigned long);
extern void *kmalloc_caches[56];
extern const char *dev_driver_string(const void *);
extern void kfree(const void *),kvfree(const void *),vfree(const void *),free_pages(unsigned long,unsigned);
extern void *vmalloc_noprof(unsigned long),*vzalloc_noprof(unsigned long),*__kvmalloc_node_noprof(unsigned long,void *,unsigned,int);
extern void *krealloc_noprof(const void *,unsigned long,unsigned),*kmemdup_noprof(const void *,unsigned long,unsigned);
extern unsigned long get_free_pages_noprof(unsigned,unsigned),_raw_spin_lock_irqsave(void *);
extern void _raw_spin_unlock_irqrestore(void *,unsigned long);
extern int fixture_pci_memory_check(void *,unsigned long,int),fixture_pci_irqs_enabled(void);
static unsigned memory_spin;
static unsigned char *exit_memory,*leaked_memory;
static unsigned char *atomic_allocations[256];
static int test_memory(void)
{
    unsigned char *p,*q;unsigned n,cycle;unsigned long flags,page;int atomic_error=0;
    /* First allocation is in atomic context: owner and cleanup registration
     * must also avoid native malloc/free. Exhaustion fails without corruption. */
    for(cycle=0;cycle<2;cycle++) {
        flags=_raw_spin_lock_irqsave(&memory_spin);
        for(n=0;n<256;n++) {
            atomic_allocations[n]=__kmalloc_noprof(64,0x920);
            if(!atomic_allocations[n])atomic_error=1;
            else if(atomic_allocations[n][0])atomic_error=1;
            else atomic_allocations[n][0]=71;
        }
        if(__kmalloc_noprof(64,0x920))atomic_error=1;
        for(n=0;n<256;n++)kfree(atomic_allocations[n]);
        _raw_spin_unlock_irqrestore(&memory_spin,flags);
        if(atomic_error)return -101;
    }
    /* Inline IRQ masking has no FreeBSD critical nesting counter. */
    __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
    p=__kmalloc_noprof(64,0x920);
    atomic_error=!p || fixture_pci_irqs_enabled();
    kfree(p);
    __asm__ volatile("pushq %0; popfq"::"r"(flags):"memory","cc");
    if(atomic_error)return -123;
    p=__kmalloc_noprof(64,0xdc0);q=vmalloc_noprof(8192);if(!p || !q)return -102;
    flags=_raw_spin_lock_irqsave(&memory_spin);
    kfree(p);vfree(q); /* Native frees must be deferred to thread context. */
    _raw_spin_unlock_irqrestore(&memory_spin,flags);
    p=__kmalloc_cache_noprof(kmalloc_caches[5],0xdc0,24);
    if(!p || fixture_pci_memory_check(p,24,1))return -103;
    for(n=0;n<24;n++)if(p[n])return -104;
    for(n=0;n<24;n++)p[n]=(unsigned char)(n+31);
    q=krealloc_noprof(p,32768,0xdc0);if(!q || fixture_pci_memory_check(q,32768,1))return -105;
    for(n=0;n<24;n++)if(q[n]!=(unsigned char)(n+31))return -106;
    for(n=24;n<32768;n++)if(q[n])return -107;
    if(krealloc_noprof(q,~0UL,0xcc0))return -108;
    p=kmemdup_noprof(q,32768,0xcc0);if(!p)return -109;
    for(n=0;n<32768;n++)if(p[n]!=q[n])return -110;kfree(p);kfree(q);
    p=__kmalloc_large_noprof(65536,0xdc0);if(!p || fixture_pci_memory_check(p,65536,1))return -111;kfree(p);
    if(__kmalloc_noprof(64,0x8000) || __kmalloc_cache_noprof((void *)1,0xcc0,24) ||
        __kmalloc_cache_noprof(kmalloc_caches[5],0xcc0,64))return -112;
    flags=_raw_spin_lock_irqsave(&memory_spin);
    p=__kmalloc_noprof(64,0x920);
    if(!p || fixture_pci_irqs_enabled())atomic_error=1;
    if(p)for(n=0;n<64;n++)if(p[n])atomic_error=1;
    kfree(p);_raw_spin_unlock_irqrestore(&memory_spin,flags);
    if(atomic_error)return -113;
    p=vmalloc_noprof(12289);if(!p || fixture_pci_memory_check(p,12289,0))return -114;vfree(p);
    p=vzalloc_noprof(8192);if(!p)return -115;for(n=0;n<8192;n++)if(p[n])return -116;kvfree(p);
    p=__kvmalloc_node_noprof(65536,0,0xdc0,-1);if(!p)return -117;kvfree(p);
    if(__kvmalloc_node_noprof(64,(void *)1,0xcc0,-1))return -118;
    page=get_free_pages_noprof(0xdc0,2);if(!page || (page&16383) || fixture_pci_memory_check((void *)page,16384,1))return -119;
    for(n=0;n<16384;n++)if(((unsigned char *)page)[n])return -120;
    /* Mismatched order must retain the allocation and its contents. */
    ((unsigned char *)page)[0]=71;free_pages(page,1);if(((unsigned char *)page)[0]!=71)return -121;free_pages(page,2);
    exit_memory=__kmalloc_noprof(64,0xdc0);leaked_memory=__kmalloc_noprof(64,0xdc0);
    if(!exit_memory || !leaked_memory)return -122;
    exit_memory[0]=0xad;leaked_memory[0]=0x71;
    return 0;
}
extern int __pci_register_driver(void *,void *,const char *);
extern int pci_enable_device(void *),pci_enable_device_mem(void *);
extern void pci_disable_device(void *),pci_set_master(void *);
extern int pci_request_regions(void *,const char *);
extern int pci_alloc_irq_vectors(void *,unsigned,unsigned,unsigned),pci_irq_vector(void *,unsigned);
extern void pci_free_irq_vectors(void *);
extern int fixture_pci_mode(void);
static unsigned word(void *,unsigned);
static int test_irq_delivery(void *,void *,unsigned,unsigned);
static int test_irq_vector(void *device,void *base)
{
    unsigned long flags;int number,error=0,allocated;unsigned legacy=word(device,LDRV_ABI_PCI_DEV_IRQ);unsigned i,kind;
    /* pci-testdev has no interrupt pin. EDU exercises actual native legacy
     * routing followed by MSI; the mock verifies a non-index IRQ identity. */
    if(fixture_pci_mode()==1)return 0;
    for(kind=1;kind<=(fixture_pci_mode()==2 ? 2U : 1U);kind++) {
        if(pci_irq_vector(device,1)!=-22)return -1;
        allocated=pci_alloc_irq_vectors(device,1,1,kind);
        if(allocated!=1)return -1000*(int)kind+allocated;
        number=pci_irq_vector(device,0);
        if(number<=0 || pci_irq_vector(device,1)!=-22)error=-3;
        __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
        for(i=0;i<100;i++)if(pci_irq_vector(device,0)!=number)error=-4;
        __asm__ volatile("pushq %0; popfq"::"r"(flags):"memory","cc");
        if(word(device,LDRV_ABI_PCI_DEV_IRQ)!=(unsigned)number)error=-5;
        if((*((unsigned char *)device+LDRV_ABI_PCI_DEV_MSI_FLAGS)&
            (LDRV_ABI_PCI_DEV_MSI_ENABLED|LDRV_ABI_PCI_DEV_MSIX_ENABLED))!=
            (kind==2 ? LDRV_ABI_PCI_DEV_MSI_ENABLED : 0))error=-7;
        if(kind==1)legacy=(unsigned)number;
        if(!error && fixture_pci_mode()==2)error=test_irq_delivery(device,base,(unsigned)number,kind);
        pci_free_irq_vectors(device);
        if(pci_irq_vector(device,1)!=-22 || word(device,LDRV_ABI_PCI_DEV_IRQ)!=legacy)error=-6;
        if(*((unsigned char *)device+LDRV_ABI_PCI_DEV_MSI_FLAGS)&
            (LDRV_ABI_PCI_DEV_MSI_ENABLED|LDRV_ABI_PCI_DEV_MSIX_ENABLED))error=-8;
        if(error)return -100*(int)kind+error;
    }
    return 0;
}
extern void pci_release_regions(void *),pci_iounmap(void *,void *),pci_dev_put(void *);
extern void *pci_iomap(void *,int,unsigned long),*pci_iomap_wc(void *,int,unsigned long),*pci_dev_get(void *),*pci_get_slot(void *,unsigned);
extern int fixture_pci_mapping_cache(void *,int);
extern unsigned ioread32(const volatile void *);
extern void iowrite32(unsigned,volatile void *);
extern void memset_io(volatile void *,int,unsigned long);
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
    *(unsigned long *)(hw+LDRV_ABI_SND_PCM_HARDWARE_FORMATS)=1UL<<2;*(unsigned *)(hw+LDRV_ABI_SND_PCM_HARDWARE_RATE_MIN)=*(unsigned *)(hw+LDRV_ABI_SND_PCM_HARDWARE_RATE_MAX)=48000;
    *(unsigned *)(hw+LDRV_ABI_SND_PCM_HARDWARE_CHANNELS_MIN)=*(unsigned *)(hw+LDRV_ABI_SND_PCM_HARDWARE_CHANNELS_MAX)=2;*(unsigned long *)(hw+LDRV_ABI_SND_PCM_HARDWARE_BUFFER_BYTES_MAX)=8192;
    *(unsigned long *)(hw+LDRV_ABI_SND_PCM_HARDWARE_PERIOD_BYTES_MIN)=1024;*(unsigned long *)(hw+LDRV_ABI_SND_PCM_HARDWARE_PERIOD_BYTES_MAX)=4096;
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
/* EDU register meanings checked against retained QEMU source. INTx uses a
 * primary only; MSI also exercises FreeBSD's exclusive sleepable ithread. */
extern int pci_request_irq(void *,unsigned,void *,void *,void *,const char *,...);
extern void pci_free_irq(void *,unsigned,void *),synchronize_irq(unsigned),disable_irq(unsigned),enable_irq(unsigned);
extern int fixture_pci_ithread(void),fixture_pci_control(unsigned,int),fixture_pci_mask_snapshot(unsigned);
static void *irq_base,*irq_device;
static unsigned irq_number,irq_kind,irq_failed,irq_primary_calls,irq_thread_calls;
static unsigned edu_primary(unsigned irq,void *cookie)
{
    unsigned status=ioread32((char *)irq_base+0x24);
    if(!status)return 0;
    if(irq!=irq_number || cookie!=irq_device || fixture_pci_irqs_enabled())
        __atomic_store_n(&irq_failed,1,__ATOMIC_RELAXED);
    iowrite32(status,(char *)irq_base+0x64);
    __atomic_add_fetch(&irq_primary_calls,1,__ATOMIC_RELEASE);
    return irq_kind==2 ? 2 : 1;
}
static unsigned edu_thread(unsigned irq,void *cookie)
{
    if(irq!=irq_number || cookie!=irq_device || !fixture_pci_irqs_enabled())
        __atomic_store_n(&irq_failed,1,__ATOMIC_RELAXED);
    fixture_pci_pause();
    __atomic_add_fetch(&irq_thread_calls,1,__ATOMIC_RELEASE);return 1;
}
static unsigned edu_mask_thread(unsigned irq,void *cookie)
{
    unsigned status=ioread32((char *)irq_base+0x24);
    if(irq!=irq_number || cookie!=irq_device || !fixture_pci_irqs_enabled() || !fixture_pci_ithread() ||
        fixture_pci_control(irq,1)!=-35 || fixture_pci_control(irq,2)!=-35)
        __atomic_store_n(&irq_failed,1,__ATOMIC_RELAXED);
    if(status) {
        iowrite32(status,(char *)irq_base+0x64);
        fixture_pci_pause();
        __atomic_add_fetch(&irq_thread_calls,1,__ATOMIC_RELEASE);
    }
    return 1;
}
static int test_msi_mask(void *device,void *base,unsigned number)
{
    unsigned cycle,attempt,before;int error;
    irq_thread_calls=irq_failed=0;
    error=pci_request_irq(device,0,(void *)0,edu_mask_thread,device,"EDU nested MSI mask");
    if(error)return -2300+error;
    for(cycle=0;cycle<4;cycle++) {
        before=__atomic_load_n(&irq_thread_calls,__ATOMIC_ACQUIRE);
        disable_irq(number);disable_irq(number);
        iowrite32(1,(char *)base+0x60);
        /* EDU has no MSI per-vector mask bits: require a witnessed software
         * pending delivery before testing final-enable replay. */
        for(attempt=0;attempt<200 && fixture_pci_mask_snapshot(number)!=3;attempt++)fixture_pci_pause();
        synchronize_irq(number);
        if(attempt==200 || fixture_pci_mask_snapshot(number)!=3 ||
            __atomic_load_n(&irq_thread_calls,__ATOMIC_ACQUIRE)!=before || !ioread32((char *)base+0x24)) {
            error=-2400;enable_irq(number);enable_irq(number);break;
        }
        enable_irq(number);fixture_pci_pause();synchronize_irq(number);
        if(__atomic_load_n(&irq_thread_calls,__ATOMIC_ACQUIRE)!=before) {
            error=-2401;enable_irq(number);break;
        }
        enable_irq(number);
        for(attempt=0;attempt<200 && __atomic_load_n(&irq_thread_calls,__ATOMIC_ACQUIRE)==before;attempt++)
            fixture_pci_pause();
        synchronize_irq(number);
        if(attempt==200 || __atomic_load_n(&irq_thread_calls,__ATOMIC_ACQUIRE)!=before+1 ||
            __atomic_load_n(&irq_failed,__ATOMIC_RELAXED) || ioread32((char *)base+0x24)) { error=-2402;break; }
        /* A live callback must finish before disable returns. */
        iowrite32(1,(char *)base+0x60);
        for(attempt=0;attempt<200 && ioread32((char *)base+0x24);attempt++)fixture_pci_pause();
        disable_irq(number);
        if(attempt==200 || __atomic_load_n(&irq_thread_calls,__ATOMIC_ACQUIRE)!=before+2)error=-2403;
        enable_irq(number);if(error)break;
    }
    iowrite32(~0U,(char *)base+0x64);pci_free_irq(device,0,device);
    synchronize_irq(number);return error;
}
static int test_irq_delivery(void *device,void *base,unsigned number,unsigned kind)
{
    unsigned i,attempt;int error;
    irq_base=base;irq_device=device;irq_number=number;irq_kind=kind;
    irq_failed=irq_primary_calls=irq_thread_calls=0;
    iowrite32(~0U,(char *)base+0x64);
    if(kind==1) {
        error=pci_request_irq(device,0,edu_primary,edu_thread,device,"unsupported threaded INTx");
        if(!error)pci_free_irq(device,0,device);
        if(error!=-95)return -2200+error;
    }
    error=pci_request_irq(device,0,edu_primary,kind==2 ? edu_thread : (void *)0,device,"EDU IRQ fixture");
    if(error)return -2000+error;
    if(fixture_pci_control(number,1)!=-95)error=-2299;
    for(i=0;!error && i<16;i++) {
        iowrite32(1,(char *)base+0x60);
        for(attempt=0;attempt<200 && __atomic_load_n(&irq_primary_calls,__ATOMIC_ACQUIRE)<i+1;attempt++)
            fixture_pci_pause();
        synchronize_irq(number);
        if(attempt==200 || __atomic_load_n(&irq_failed,__ATOMIC_RELAXED) ||
            __atomic_load_n(&irq_primary_calls,__ATOMIC_ACQUIRE)!=i+1 ||
            __atomic_load_n(&irq_thread_calls,__ATOMIC_ACQUIRE)!=(kind==2 ? i+1 : 0) ||
            ioread32((char *)base+0x24)) { error=-2100-(int)i;break; }
    }
    iowrite32(~0U,(char *)base+0x64);pci_free_irq(device,0,device);
    synchronize_irq(number);
    if(!error && kind==2)error=test_msi_mask(device,base,number);
    irq_base=irq_device=0;return error;
}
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
extern void *dma_pool_create(const char *,void *,unsigned long,unsigned long,unsigned long);
extern void *dma_pool_alloc(void *,unsigned,unsigned long *);
extern void dma_pool_free(void *,void *,unsigned long),dma_pool_destroy(void *);
static int test_pool(void *device)
{
    void *pool;
    unsigned char *a,*b;
    unsigned long dma=0,bus=0xdead,flags;
    unsigned i;int error=0;
    pool=dma_pool_create("foreign segment lists",(char *)device+LDRV_ABI_PCI_DEV_DEVICE,4096,4096,0);
    if(!pool)return -130;
    /* First backing page is cached before interrupt masking. No native
     * allocation/free is permitted in these fast paths. */
    __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
    a=dma_pool_alloc(pool,0x920,&dma);
    if(!a || (dma&4095) || fixture_pci_irqs_enabled())error=-131;
    if(dma_pool_alloc(pool,0x820,&bus) || bus!=0xdead)error=-132;
    if(a)dma_pool_free(pool,a,dma);
    __asm__ volatile("pushq %0; popfq"::"r"(flags):"memory","cc");
    if(error) { dma_pool_destroy(pool);return error; }
    a=dma_pool_alloc(pool,0x920,&dma);if(!a)error=-133;
    if(a)for(i=0;i<4096;i++)if(a[i])error=-134;
    b=dma_pool_alloc(pool,0xdc0,&bus);if(!b || bus==dma)error=-135;
    if(!error && fixture_pci_mode()==2) {
        for(i=0;i<1024;i++)a[i]=(unsigned char)(i*7+29);
        if(dma_transfer(dma,0x40000,1) || dma_transfer(0x40000,bus,3))error=-136;
        for(i=0;i<1024;i++)if(b[i]!=(unsigned char)(i*7+29))error=-137;
    }
    /* Destroy refuses in-use pages. Closing the pool prevents new work,
     * while exact frees and another destroy release its native holds. */
    dma_pool_destroy(pool);
    if(dma_pool_alloc(pool,0xcc0,&bus))error=-138;
    if(a)dma_pool_free(pool,a,dma);
    if(b)dma_pool_free(pool,b,bus);
    dma_pool_destroy(pool);
    return error;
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
    if(dev_driver_string((char *)device+LDRV_ABI_PCI_DEV_DEVICE)!=pointer(driver,LDRV_ABI_PCI_DRIVER_NAME))goto fail;
    if(pci_enable_device_mem(device) || pci_request_regions(device,"foreign pci fixture")) goto fail;
    if(pci_enable_device(device) || word(device,LDRV_ABI_PCI_DEV_ENABLE_COUNT)!=2) goto fail;
    pci_disable_device(device);
    mapped=pci_iomap(device,0,0);
    if(!mapped || word(device,LDRV_ABI_PCI_DEV_ENABLE_COUNT)!=1) goto fail;
    if(fixture_pci_mapping_cache(mapped,0) || pci_iomap_wc(device,0,0))goto fail;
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
        memset_io((char *)mapped+offset,header[8],1);
        if(ioread32((char *)mapped+12)!=2) goto fail;
    }
    /* Unmapping must retain the reservation; mapping again must reactivate it. */
    pci_iounmap(device,mapped); mapped=0;
    mapped=pci_iomap_wc(device,0,0);
    if(!mapped || fixture_pci_mapping_cache(mapped,1) || pci_iomap(device,0,0) ||
        pci_iomap_wc(device,0,1)!=mapped)goto fail;
    if(fixture_pci_mode()==1) {
        memcpy_fromio(header,mapped,sizeof(header));
        offset=(unsigned)header[4]|((unsigned)header[5]<<8)|((unsigned)header[6]<<16)|((unsigned)header[7]<<24);
        memcpy_toio((char *)mapped+offset,header+8,1);
        __asm__ volatile("mfence":::"memory");
        if(ioread32((char *)mapped+12)!=3)goto fail;
    } else if(fixture_pci_mode()==2 && ioread32(mapped)!=0x010000ed)goto fail;
    pci_iounmap(device,mapped);mapped=0;
    if(fixture_pci_mode()==1) {
        void *prefetch;
        unsigned long flags=*(unsigned long *)((char *)device+LDRV_ABI_PCI_DEV_RESOURCES+
            2*LDRV_ABI_RESOURCE_STRUCT_SIZE+LDRV_ABI_RESOURCE_FLAGS);
        if((flags&0x102200UL)!=0x102200UL)goto fail;
        prefetch=pci_iomap_wc(device,2,4096);
        if(!prefetch || fixture_pci_mapping_cache(prefetch,1))goto fail;
        iowrite32(0xdec0ad01,prefetch);__asm__ volatile("mfence":::"memory");
        if(ioread32(prefetch)!=0xdec0ad01)goto fail;
        pci_iounmap(device,prefetch);
        fixture_pci_event(7);
    }
    mapped=pci_iomap(device,0,0); if(!mapped) goto fail;
    if(fixture_pci_mapping_cache(mapped,0))goto fail;
    if(fixture_pci_mode()==1 && ioread32((char *)mapped+12)!=3) goto fail;
    /* Releasing the reservation must leave the independent mapping valid. */
    pci_release_regions(device);
    if(pci_request_regions(device,"foreign pci fixture again")) goto fail;
    { int error=test_irq_vector(device,mapped);if(error) { fixture_pci_event(error);goto fail; } }
    if(test_pool(device) || test_alsa(device))goto fail;
    /* The synthetic bus has no physical DMA consumer. Leave one empty pool
     * to verify actual foreign-callsite ownership and post-exit/failed-init
     * fallback cleanup. Real DMA devices must destroy pools before detach. */
    if(fixture_pci_mode()==0 && !dma_pool_create("synthetic exit cleanup",
        (char *)device+LDRV_ABI_PCI_DEV_DEVICE,4096,4096,0))goto fail;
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
extern int fixture_pci_mapping_lifetimes(void *,void **,void *,void **,unsigned long,unsigned long);
int fixture_mapping_lifetimes(void)
{
    if(!self || !mapped)return -22;
    volatile int error=fixture_pci_mapping_lifetimes(self,&mapped,dma_device,&dma_buffer,dma_address,
        *(unsigned long *)((char *)self+LDRV_ABI_PCI_DEV_RESOURCES+LDRV_ABI_RESOURCE_START));
    return error; /* Retain the foreign caller frame for the owner observer. */
}
static const char mapping_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_mapping_lifetimes";
static const char mapping_namespace[] __attribute__((used,section("__ksymtab_strings")))="";
__asm__(".pushsection __ksymtab,\"a\"\n.balign 4\n"
    ".long fixture_mapping_lifetimes - .\n.long mapping_name - .\n.long mapping_namespace - .\n.popsection\n");
int init_module(void)
{
    void *object;
    int error;
    error=test_memory();if(error)return error;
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
    if(!exit_memory || !leaked_memory || exit_memory[0]!=0xad || leaked_memory[0]!=0x71)fixture_pci_event(5);
    kfree(exit_memory);exit_memory=0; /* leaked_memory tests post-exit fallback. */
    /* The provider has already retired devices and registrations before exit. */
    if(fixture_pci_alsa_cards()!=1 || !exit_card)fixture_pci_event(5);
    else if(**(unsigned long **)((char *)exit_card+LDRV_ABI_SND_CARD_PRIVATE_DATA)!=0xadcafe1234UL)
        fixture_pci_event(5);
    if(exit_card) { if(snd_card_free(exit_card))fixture_pci_event(5);exit_card=0; }
    fixture_pci_event(3);
}
