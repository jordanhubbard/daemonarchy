/*- SPDX-License-Identifier: BSD-2-Clause */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../include/linuxdrv_alsa.h"
#include "../include/linuxdrv_pci.h"
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"

static int publish_error, unpublish_error, publications, periods, starts, stops;
static unsigned char dma[8192];
static uint64_t hw_position;
static int pcm_open(void *s)
{
    void *r = ldrv_ptr(s,LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
    void *hw = (uint8_t *)r + LDRV_ABI_SND_PCM_RUNTIME_HW;
    assert(ldrv_ptr(s,LDRV_ABI_SND_PCM_SUBSTREAM_PRIVATE_DATA) == (void *)(uintptr_t)0x1234);
    ldrv_w64(hw,8,1ULL<<2); ldrv_w32(hw,20,48000); ldrv_w32(hw,24,48000);
    ldrv_w32(hw,28,2); ldrv_w32(hw,32,2); ldrv_w64(hw,40,sizeof(dma));
    ldrv_w64(hw,48,256); ldrv_w64(hw,56,4096);
    return 0;
}
static int pcm_close(void *s) { (void)s; return 0; }
static int pcm_params(void *s, const void *p)
{
    void *r = ldrv_ptr(s,LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
    assert(ldrv_u32(p,260 + (11-8)*12) == 48000);
    assert(ldrv_u32(r,LDRV_ABI_SND_PCM_RUNTIME_CHANNELS) == 2);
    ldrv_wp(r,LDRV_ABI_SND_PCM_RUNTIME_DMA_AREA,dma);
    ldrv_w64(r,LDRV_ABI_SND_PCM_RUNTIME_DMA_ADDR,0x123000);
    ldrv_w64(r,LDRV_ABI_SND_PCM_RUNTIME_DMA_BYTES,sizeof(dma));
    return 0;
}
static int pcm_trigger(void *s, int command)
{ (void)s; if(command==0) starts++; else if(command==1) stops++; else return -22; return 0; }
static uint64_t pcm_pointer(void *s) { (void)s; return hw_position; }
static void *ops[15];
static int publish(void *c,void *parent)
{ assert(parent==(void *)(uintptr_t)7); assert(linuxdrv_alsa_card_stream_count(c)==2); if(publish_error) return publish_error; publications++; return 0; }
static int unpublish(void *c) { (void)c; if(unpublish_error) return unpublish_error; publications--; return 0; }
static void period(struct linuxdrv_alsa_stream *s,void *cookie)
{ assert(s); assert(cookie==(void *)(uintptr_t)9); periods++; }

static void test_pcm(void)
{
    struct linuxdrv_alsa_backend b={publish,unpublish,period};
    struct linuxdrv_pcm_params p={2,48000,2,16,256,2048};
    struct linuxdrv_pcm_caps caps;
    struct linuxdrv_alsa_stream *s;
    void *card,*pcm,*address;
    uint64_t physical,position;
    size_t bytes;
    ops[0]=(void *)pcm_open; ops[1]=(void *)pcm_close; ops[3]=(void *)pcm_params;
    ops[4]=(void *)pcm_close; ops[5]=(void *)pcm_close; ops[6]=(void *)pcm_trigger; ops[8]=(void *)pcm_pointer;
    assert(linuxdrv_snd_card_new((void *)(uintptr_t)7,-1,"test",NULL,32,&card)==0);
    assert(linuxdrv_snd_pcm_new(card,"playback",0,1,1,&pcm)==0);
    assert(linuxdrv_snd_card_register(card)==-38); /* no OS backend: never fake success */
    assert(linuxdrv_alsa_set_backend(&b)==-16);
    assert(linuxdrv_snd_card_free(card)==0);
    assert(linuxdrv_alsa_set_backend(&b)==0);
    assert(linuxdrv_snd_card_new((void *)(uintptr_t)7,-1,"test",NULL,0,&card)==0);
    assert(linuxdrv_snd_pcm_new(card,"playback",0,1,1,&pcm)==0);
    ldrv_wp(pcm,LDRV_ABI_SND_PCM_PRIVATE_DATA,(void *)(uintptr_t)0x1234);
    linuxdrv_snd_pcm_set_ops(pcm,0,ops); linuxdrv_snd_pcm_set_ops(pcm,1,ops);
    publish_error=-5;
    assert(linuxdrv_snd_card_register(card)==-5);
    publish_error=0;
    assert(linuxdrv_snd_card_register(card)==0 && publications==1);
    s=linuxdrv_alsa_card_stream(card,0);
    assert(s);
    assert(linuxdrv_alsa_stream_open(s,&caps)==0);
    assert(caps.channels_min==2 && caps.rate_max==48000);
    assert(linuxdrv_alsa_stream_trigger(s,1)==-22);
    p.rate=44100; assert(linuxdrv_alsa_stream_configure(s,&p)==-22); p.rate=48000;
    assert(linuxdrv_alsa_stream_configure(s,&p)==0);
    assert(linuxdrv_alsa_stream_buffer(s,&address,&physical,&bytes)==0);
    assert(address==dma && physical==0x123000 && bytes==8192);
    assert(linuxdrv_alsa_stream_commit(s,2049)==-22);
    assert(linuxdrv_alsa_stream_commit(s,2048)==0);
    assert(linuxdrv_alsa_stream_trigger(s,1)==0 && starts==1);
    assert(linuxdrv_snd_card_free(card)==-16);
    linuxdrv_alsa_stream_set_cookie(s,(void *)(uintptr_t)9);
    linuxdrv_snd_pcm_period_elapsed(linuxdrv_alsa_stream_linux_object(s)); assert(periods==1);
    hw_position=128; assert(linuxdrv_alsa_stream_position(s,&position)==0 && position==128);
    hw_position=2048; assert(linuxdrv_alsa_stream_position(s,&position)==-5);
    assert(linuxdrv_alsa_stream_close(s)==0 && stops==1);
    unpublish_error=-16; assert(linuxdrv_snd_card_free(card)==-16);
    unpublish_error=0; assert(linuxdrv_snd_card_free(card)==0 && publications==0);
    assert(linuxdrv_alsa_reset_runtime()==0);
}

static int mappings, enabled, mastered, irq_count, probes, removes, probe_error, irq_free_error;
static uint32_t config_value;
static int rescan(void) { return 0; }
static int enable(void *d,int yes) { assert(d==(void *)(uintptr_t)3); enabled=yes; return 0; }
static int master(void *d,int yes) { assert(d==(void *)(uintptr_t)3); mastered=yes; return 0; }
static int config_read(void *d,unsigned o,unsigned w,uint32_t *v) { (void)d; assert(o==4 && w==4); *v=config_value; return 0; }
static int config_write(void *d,unsigned o,unsigned w,uint32_t v) { (void)d; assert(o==4 && w==4); config_value=v; return 0; }
static int map(void *d,unsigned bar,void **p,uint64_t *n) { (void)d; assert(bar==0); *p=dma; *n=sizeof(dma); mappings++; return 0; }
static void unmap(void *d,unsigned b,void *p) { (void)d; assert(b==0 && p==dma); mappings--; }
static int alloc_irq(void *d,unsigned lo,unsigned hi,unsigned flags) { (void)d; assert(lo==1 && hi==1 && flags==2); irq_count=1; return 1; }
static int free_irq(void *d) { (void)d; if(irq_free_error) return irq_free_error; irq_count=0; return 0; }
static int probe(void *d,const struct linuxdrv_pci_id *id)
{
    assert(id->vendor==0x106b); probes++;
    assert(linuxdrv_pci_enable_device(d)==0);
    linuxdrv_pci_set_master(d);
    assert(linuxdrv_pci_iomap(d,0,0)==dma);
    return probe_error;
}
static void remove_driver(void *d) { assert(d); removes++; }
static void test_pci(void)
{
    struct linuxdrv_pci_backend b={rescan,enable,master,config_read,config_write,map,unmap,alloc_irq,free_irq,NULL,NULL,NULL};
    struct linuxdrv_pci_id ids[]={{0x106b,0x1803,UINT32_MAX,UINT32_MAX,0,0,42},{0}};
    struct linuxdrv_pci_dev_spec spec={0};
    struct linuxdrv_pci_dev *dev;
    uint8_t driver[LDRV_ABI_PCI_DRIVER_SIZE]={0};
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_IDS,ids); ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_PROBE,(void *)probe);
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_REMOVE,(void *)remove_driver);
    assert(linuxdrv_pci_set_backend(&b)==0);
    assert(linuxdrv_pci_register_driver((void *)driver)==0);
    assert(linuxdrv_pci_register_driver((void *)driver)==-17);
    spec.vendor=0x106b; spec.device=0x1803; spec.native_device=(void *)(uintptr_t)3;
    spec.bars[0].address=0x123000; spec.bars[0].size=8192; spec.bars[0].flags=0x200;
    spec.already_owned=1; assert(linuxdrv_pci_probe_device(&spec,&dev)==-16);
    spec.already_owned=0; spec.device=1; assert(linuxdrv_pci_probe_device(&spec,&dev)==-19);
    spec.device=0x1803; probe_error=-5;
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-5 && !dev);
    assert(!mappings && !enabled && !mastered);
    probe_error=0; assert(linuxdrv_pci_probe_device(&spec,&dev)==0);
    assert(linuxdrv_pci_native_device(dev)==spec.native_device && mappings==1);
    assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,2)==1);
    assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,2)==-22);
    assert(linuxdrv_pci_reset_runtime()==-16);
    irq_free_error=-16;
    linuxdrv_pci_free_irq_vectors(dev);
    assert(irq_count==1);
    /* Failed teardown must retain MMIO and device identity for a later retry. */
    assert(linuxdrv_pci_remove_device(dev)==-16);
    assert(mappings==1 && irq_count==1 && linuxdrv_pci_native_device(dev)==spec.native_device);
    irq_free_error=0;
    linuxdrv_pci_unregister_driver((void *)driver);
    assert(!mappings && !irq_count && !enabled && !mastered && removes==1 && probes==2);
    assert(linuxdrv_pci_reset_runtime()==0);
}
int main(void) { test_pcm(); test_pci(); puts("PCI/ALSA lifecycle, rollback and PCM callbacks: PASS"); return 0; }
