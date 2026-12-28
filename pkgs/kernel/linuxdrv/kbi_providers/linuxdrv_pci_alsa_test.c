/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include "../loader/linuxdrv_test_fixture.h"
#include "../include/linuxdrv_alsa.h"
#include "../include/linuxdrv_pci.h"
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"

/* Relocated pass-through entries preserve native C callback arguments. Driver
 * objects and mock resources remain native-owned; executable entries are real
 * foreign module arenas, so the loader can test registration-held lifetimes. */
struct callback_owner {
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *module;
    struct linuxdrv_symbol symbol;
    struct linuxdrv_kbi_provider provider;
};
static void callback_open(struct callback_owner *owner, void *function)
{
    uint8_t elf[4096]; char digest[65];
    uint16_t machine = linuxdrv_host_elf_machine();
    size_t length = build_synthetic_ko(elf, sizeof(elf), machine, "pci_callbacks", "BSD", "6.12.6 SMP", "pci_hook", NULL);
    struct t_ehdr *eh = (void *)elf;
    struct t_shdr *sections = (void *)(elf + eh->e_shoff);
    uint8_t *text = elf + sections[1].sh_offset;
    struct t_rela *relocation = (void *)(elf + sections[2].sh_offset);
    memset(text, 0, 32);
    if (machine == LINUXDRV_EM_X86_64) {
        text[0] = 0x50; text[1] = 0xe8; text[6] = 0x5a; text[7] = 0xc3;
        relocation->r_offset = 2;
    } else {
        uint32_t instructions[] = { 0xa9bf7bfd, 0x94000000, 0xa8c17bfd, 0xd65f03c0 };
        memcpy(text, instructions, sizeof(instructions)); relocation->r_offset = 4;
    }
    memset(owner, 0, sizeof(*owner));
    owner->symbol.name = "pci_hook"; owner->symbol.addr = (uintptr_t)function; owner->symbol.is_func = 1;
    owner->provider.name = "pci callback owner"; owner->provider.syms = &owner->symbol; owner->provider.sym_count = 1;
    owner->provider.prepare_unload = linuxdrv_pci_provider_get()->prepare_unload;
    owner->ctx = linuxdrv_loader_ctx_create(12); assert(owner->ctx);
    assert(linuxdrv_loader_register_provider(owner->ctx, &owner->provider) == 0);
    linuxdrv_sha256_hex(elf, length, digest);
    assert(linuxdrv_loader_allow_sha256(owner->ctx, digest) == 0);
    assert(linuxdrv_elf_load_buffer(owner->ctx, elf, length, "", 0, &owner->module) == 0);
}

static int publish_error, unpublish_error, publications, periods, starts, stops;
static unsigned char dma[8192];
static uint64_t hw_position;
static unsigned pointer_calls;
static int hw_free_error,close_error,reenter_period;
static unsigned faults,last_fault,suspend_triggers,sync_stops;
static int pcm_syncstop(void *s) { (void)s;sync_stops++;return 0; }
static unsigned fault_block,fault_entered,fault_release;
static unsigned pointer_block,pointer_entered,pointer_release;
static int pcm_hwfree(void *s) { (void)s;return hw_free_error; }
static int pcm_open(void *s)
{
    void *r = ldrv_ptr(s,LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
    void *hw = (uint8_t *)r + LDRV_ABI_SND_PCM_RUNTIME_HW;
    assert(ldrv_ptr(s,LDRV_ABI_SND_PCM_SUBSTREAM_PRIVATE_DATA) == (void *)(uintptr_t)0x1234);
    ldrv_w32(hw,LDRV_ABI_SND_PCM_HARDWARE_SUBFORMATS,1); ldrv_w32(hw,LDRV_ABI_SND_PCM_HARDWARE_RATES,128);
    ldrv_w64(hw,LDRV_ABI_SND_PCM_HARDWARE_FORMATS,1ULL<<2); ldrv_w32(hw,LDRV_ABI_SND_PCM_HARDWARE_RATE_MIN,48000); ldrv_w32(hw,LDRV_ABI_SND_PCM_HARDWARE_RATE_MAX,48000);
    ldrv_w32(hw,LDRV_ABI_SND_PCM_HARDWARE_CHANNELS_MIN,2); ldrv_w32(hw,LDRV_ABI_SND_PCM_HARDWARE_CHANNELS_MAX,2); ldrv_w64(hw,LDRV_ABI_SND_PCM_HARDWARE_BUFFER_BYTES_MAX,sizeof(dma));
    ldrv_w64(hw,LDRV_ABI_SND_PCM_HARDWARE_PERIOD_BYTES_MIN,256); ldrv_w64(hw,LDRV_ABI_SND_PCM_HARDWARE_PERIOD_BYTES_MAX,4096);
    return 0;
}
static int pcm_close(void *s) { (void)s; return close_error; }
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
{ (void)s; if(command==1) starts++; else if(command==0) stops++; else { if(command==5)suspend_triggers++;return -22; } return 0; }
static uint64_t pcm_pointer(void *s)
{
    (void)s;__atomic_add_fetch(&pointer_calls,1,__ATOMIC_RELAXED);
    if(__atomic_load_n(&pointer_block,__ATOMIC_ACQUIRE)) {
        __atomic_store_n(&pointer_entered,1,__ATOMIC_RELEASE);
        while(!__atomic_load_n(&pointer_release,__ATOMIC_ACQUIRE)) { struct timespec pause={0,1000000};nanosleep(&pause,NULL); }
    }
    return hw_position;
}
static void *ops[15];
static int publish(void *c,void *parent)
{ assert(parent==(void *)(uintptr_t)7); assert(linuxdrv_alsa_card_stream_count(c)==2); if(publish_error) return publish_error; publications++; return 0; }
static int unpublish(void *c) { (void)c; if(unpublish_error) return unpublish_error; if(publications)publications--; return 0; }
static void period(struct linuxdrv_alsa_stream *s,void *cookie)
{ assert(s); assert(cookie==(void *)(uintptr_t)9); periods++;
    if(reenter_period) { uint64_t pos;unsigned calls=__atomic_load_n(&pointer_calls,__ATOMIC_RELAXED);assert(!linuxdrv_alsa_stream_period_position(s,&pos) && pos==hw_position);assert(calls==__atomic_load_n(&pointer_calls,__ATOMIC_RELAXED));assert(!linuxdrv_alsa_stream_position(s,&pos)); } }

static void stream_fault(struct linuxdrv_alsa_stream *s,void *cookie,unsigned event)
{
    assert(cookie==(void *)(uintptr_t)9);
    assert(event==LINUXDRV_ALSA_FAULT_XRUN || event==LINUXDRV_ALSA_FAULT_SUSPEND);
    assert(linuxdrv_alsa_stream_fault(s)==event);
    /* Reentry requires data/operation locks and foreign lock admission gone. */
    assert(linuxdrv_alsa_stream_trigger(s,1)==(event==LINUXDRV_ALSA_FAULT_XRUN ? -32 : -86));
    faults++;last_fault=event;
    if(__atomic_load_n(&fault_block,__ATOMIC_ACQUIRE)) {
        __atomic_store_n(&fault_entered,1,__ATOMIC_RELEASE);
        while(!__atomic_load_n(&fault_release,__ATOMIC_ACQUIRE)) { struct timespec delay={0,1000000};nanosleep(&delay,NULL); }
    }
}

static unsigned jack_changes,jack_block,jack_entered,jack_release;
static void jack_changed(struct linuxdrv_alsa_jack *j,void *cookie)
{
    unsigned state,type;uint64_t generation;
    assert(cookie==(void *)(uintptr_t)11);
    assert(!linuxdrv_alsa_jack_state(j,&state,&type,&generation));
    assert(type==1 && state<=1 && generation);jack_changes++;
    assert(!linuxdrv_alsa_jack_retain(j));linuxdrv_alsa_jack_release(j);
    if(__atomic_load_n(&jack_block,__ATOMIC_ACQUIRE)) {
        __atomic_store_n(&jack_entered,1,__ATOMIC_RELEASE);
        while(!__atomic_load_n(&jack_release,__ATOMIC_ACQUIRE)) { struct timespec delay={0,1000000};nanosleep(&delay,NULL); }
    }
}
static void *jack_report_worker(void *jack)
{ linuxdrv_snd_jack_report(jack,0);return NULL; }
static void test_pcm(void)
{
    struct linuxdrv_alsa_backend b={LINUXDRV_ALSA_BACKEND_ABI_VERSION,sizeof(struct linuxdrv_alsa_backend),publish,unpublish,period,stream_fault,jack_changed};
    struct linuxdrv_pcm_params p={2,48000,2,16,256,2048};
    struct linuxdrv_pcm_caps caps;
    struct linuxdrv_alsa_stream *s;
    void *card,*pcm,*address,*jack;
    struct linuxdrv_alsa_jack *native_jack;
    uint64_t physical,position;
    size_t bytes;
    struct callback_owner owners[5];
    unsigned i;
    void *functions[]={ (void *)pcm_open,(void *)pcm_close,(void *)pcm_params,(void *)pcm_trigger,(void *)pcm_pointer };
    for(i=0;i<5;i++)callback_open(&owners[i],functions[i]);
    ops[0]=owners[0].module->exec_base;ops[1]=owners[1].module->exec_base;ops[3]=owners[2].module->exec_base;
    ops[4]=ops[5]=ops[1];ops[6]=owners[3].module->exec_base;ops[8]=owners[4].module->exec_base;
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
    assert(linuxdrv_snd_card_free(card)==0);
    publish_error=0;
    assert(linuxdrv_snd_card_new((void *)(uintptr_t)7,-1,"test",NULL,0,&card)==0);
    assert(linuxdrv_snd_pcm_new(card,"playback",0,1,1,&pcm)==0);
    ldrv_wp(pcm,LDRV_ABI_SND_PCM_PRIVATE_DATA,(void *)(uintptr_t)0x1234);
    linuxdrv_snd_pcm_set_ops(pcm,0,ops);linuxdrv_snd_pcm_set_ops(pcm,1,ops);
    assert(linuxdrv_snd_jack_new(card,"Codec Output",2,&jack,1,0)==-95 && !jack);
    assert(linuxdrv_snd_jack_new(card,"Codec Output",1,&jack,0,0)==-95 && !jack);
    assert(linuxdrv_snd_jack_new(card,"Codec Output",1,&jack,1,1)==-95 && !jack);
    assert(!linuxdrv_snd_jack_new(card,"Codec Output",1,&jack,1,0));
    assert(linuxdrv_alsa_card_jack_count(card)==1);
    native_jack=linuxdrv_alsa_card_jack(card,0);assert(native_jack);
    assert(!strcmp(linuxdrv_alsa_jack_name(native_jack),"Codec Output"));
    assert(ldrv_u32(jack,LDRV_ABI_SND_JACK_TYPE)==1);
    assert(ldrv_ptr(jack,LDRV_ABI_SND_JACK_CARD)==card);
    linuxdrv_alsa_jack_set_cookie(native_jack,(void *)(uintptr_t)11);
    linuxdrv_snd_jack_report(jack,1);assert(jack_changes==0);
    ldrv_wp(jack,LDRV_ABI_SND_JACK_PRIVATE_FREE,(void *)(uintptr_t)1);
    assert(linuxdrv_snd_card_register(card)==-38);
    ldrv_wp(jack,LDRV_ABI_SND_JACK_PRIVATE_FREE,NULL);
    assert(linuxdrv_snd_card_register(card)==0 && publications==1);
    assert(*((unsigned char *)jack+LDRV_ABI_SND_JACK_REGISTERED)==1);
    linuxdrv_snd_jack_report(jack,0);assert(jack_changes==2);
    linuxdrv_snd_jack_report(jack,0);assert(jack_changes==2);
    linuxdrv_snd_jack_report(jack,2);assert(jack_changes==2);
    assert(ldrv_u32(jack,LDRV_ABI_SND_JACK_STATUS)==0);
    linuxdrv_snd_jack_report(jack,1);assert(jack_changes==3);
    {
        pthread_t thread;
        __atomic_store_n(&jack_block,1,__ATOMIC_RELEASE);
        assert(!pthread_create(&thread,NULL,jack_report_worker,jack));
        while(!__atomic_load_n(&jack_entered,__ATOMIC_ACQUIRE)) { struct timespec delay={0,1000000};nanosleep(&delay,NULL); }
        assert(linuxdrv_snd_card_free(card)==-16);
        assert(linuxdrv_module_unload(owners[0].module)==-16);
        __atomic_store_n(&jack_release,1,__ATOMIC_RELEASE);
        assert(!pthread_join(thread,NULL));
        __atomic_store_n(&jack_block,0,__ATOMIC_RELEASE);
    }
    assert(!linuxdrv_alsa_jack_retain(native_jack));
    assert(linuxdrv_snd_card_free(card)==-16);
    linuxdrv_alsa_jack_release(native_jack);
    ldrv_wp(jack,LDRV_ABI_SND_JACK_PRIVATE_FREE,(void *)(uintptr_t)1);
    assert(linuxdrv_snd_card_free(card)==-38);
    ldrv_wp(jack,LDRV_ABI_SND_JACK_PRIVATE_FREE,NULL);
    s=linuxdrv_alsa_card_stream(card,0);
    assert(s);
    assert(linuxdrv_alsa_stream_open(s,&caps)==0);
    assert(caps.channels_min==2 && caps.rate_max==48000);
    assert(linuxdrv_alsa_stream_trigger(s,1)==-22);
    p.rate=44100; assert(linuxdrv_alsa_stream_configure(s,&p)==-22); p.rate=48000;
    assert(linuxdrv_alsa_stream_configure(s,&p)==0);
    assert(linuxdrv_alsa_stream_buffer(s,&address,&physical,&bytes)==0);
    assert(address==dma && physical==0x123000 && bytes==8192);
    assert(linuxdrv_alsa_stream_commit(s,UINT64_MAX)==-22);
    assert(linuxdrv_alsa_stream_commit(s,2049)==0);
    assert(linuxdrv_alsa_stream_commit(s,2048)==0);
    assert(linuxdrv_alsa_stream_trigger(s,1)==0 && starts==1);
    assert(linuxdrv_snd_card_free(card)==-16);
    linuxdrv_alsa_stream_set_cookie(s,(void *)(uintptr_t)9);
    linuxdrv_snd_pcm_period_elapsed(linuxdrv_alsa_stream_linux_object(s)); assert(periods==1);
    hw_position=128; assert(linuxdrv_alsa_stream_position(s,&position)==0 && position==128);
    hw_position=2048; assert(linuxdrv_alsa_stream_position(s,&position)==-5);
    assert(linuxdrv_alsa_stream_close(s)==0 && stops==1);
    unpublish_error=LINUXDRV_ALSA_UNPUBLISH_BUSY;
    assert(linuxdrv_snd_card_free(card)==-16);
    assert(linuxdrv_alsa_stream_open(s,&caps)==0);
    assert(linuxdrv_alsa_stream_configure(s,&p)==0);
    assert(linuxdrv_alsa_stream_trigger(s,1)==0);
    assert(linuxdrv_alsa_stream_close(s)==0);
    unpublish_error=-16; assert(linuxdrv_snd_card_free(card)==-16);
    unpublish_error=0; assert(linuxdrv_snd_card_free(card)==0 && publications==0);
    for(i=0;i<5;i++)assert(linuxdrv_loader_ctx_destroy(owners[i].ctx)==0);
    assert(linuxdrv_alsa_reset_runtime()==0);
}

struct alsa_operation { struct linuxdrv_alsa_stream *stream; int stop,error;uint64_t position;unsigned done; };
static void *alsa_operation_worker(void *arg)
{
    struct alsa_operation *o=arg;
    o->error=o->stop ? linuxdrv_alsa_stream_trigger(o->stream,0) : linuxdrv_alsa_stream_position(o->stream,&o->position);
    __atomic_store_n(&o->done,1,__ATOMIC_RELEASE);return NULL;
}
static unsigned locked_counter;
static void *alsa_lock_worker(void *arg)
{
    unsigned i;void *object=arg;
    for(i=0;i<1000;i++) { unsigned long flags=linuxdrv_snd_pcm_stream_lock_irqsave(object);locked_counter++;
        linuxdrv_snd_pcm_stream_unlock_irqrestore(object,flags); }
    return NULL;
}
static void *locked_fault_worker(void *object)
{
    unsigned long flags=linuxdrv_snd_pcm_stream_lock_irqsave(object);
    linuxdrv_snd_pcm_period_elapsed_locked(object);
    linuxdrv_snd_pcm_stream_unlock_irqrestore(object,flags);return NULL;
}
static void test_alsa_lifetime(void)
{
    int mode;
    for(mode=0;mode<2;mode++) {
        struct callback_owner owners[7];
        struct linuxdrv_alsa_backend b={LINUXDRV_ALSA_BACKEND_ABI_VERSION,sizeof(b),publish,unpublish,period,stream_fault,jack_changed},bad=b;
        struct linuxdrv_alsa_stream *stream;
        struct linuxdrv_pcm_caps caps;
        struct linuxdrv_pcm_params params={2,48000,2,16,256,2048};
        void *card,*pcm,*runtime,*status,*foreign;
        void *functions[]={ (void *)pcm_open,(void *)pcm_close,(void *)pcm_params,(void *)pcm_trigger,(void *)pcm_pointer,(void *)pcm_hwfree,(void *)pcm_syncstop };
        pthread_t threads[2];unsigned i;
        publications=periods=starts=stops=0;hw_position=0;
        bad.abi_version--;assert(linuxdrv_alsa_set_backend(&bad)==-22);
        assert(!linuxdrv_alsa_set_backend(&b));
        for(i=0;i<7;i++) { callback_open(&owners[i],functions[i]);owners[i].provider.prepare_unload=linuxdrv_alsa_provider_get()->prepare_unload; }
        ops[0]=owners[0].module->exec_base;ops[1]=owners[1].module->exec_base;ops[3]=owners[2].module->exec_base;
        ops[4]=owners[5].module->exec_base;ops[5]=ops[1];ops[7]=owners[6].module->exec_base;ops[6]=owners[3].module->exec_base;ops[8]=owners[4].module->exec_base;
        assert(!linuxdrv_snd_card_new((void *)(uintptr_t)7,-1,"lifetime",NULL,16,&card));
        assert(!linuxdrv_snd_pcm_new(card,"lifetime",0,1,1,&pcm));
        *((uint8_t *)pcm+LDRV_ABI_SND_PCM_NONATOMIC)=(uint8_t)mode;
        ldrv_wp(pcm,LDRV_ABI_SND_PCM_PRIVATE_DATA,(void *)(uintptr_t)0x1234);
        linuxdrv_snd_pcm_set_ops(pcm,0,ops);linuxdrv_snd_pcm_set_ops(pcm,1,ops);
        assert(!linuxdrv_snd_card_register(card));stream=linuxdrv_alsa_card_stream(card,0);assert(stream);
        assert(!linuxdrv_alsa_stream_open(stream,&caps));assert(!linuxdrv_alsa_stream_configure(stream,&params));
        foreign=linuxdrv_alsa_stream_linux_object(stream);runtime=ldrv_ptr(foreign,LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
        status=ldrv_ptr(runtime,LDRV_ABI_SND_PCM_RUNTIME_STATUS);
        assert(ldrv_u32(runtime,LDRV_ABI_SND_PCM_RUNTIME_STATE)==2);
        assert(ldrv_u64(runtime,LDRV_ABI_SND_PCM_RUNTIME_BOUNDARY)>params.buffer_frames);
        locked_counter=0;
        for(i=0;i<2;i++)assert(!pthread_create(&threads[i],NULL,alsa_lock_worker,foreign));
        for(i=0;i<2;i++)assert(!pthread_join(threads[i],NULL));assert(locked_counter==2000);
        {
            unsigned long flags=linuxdrv_snd_pcm_stream_lock_irqsave(foreign);
            assert(linuxdrv_snd_card_free(card)==-16);
            linuxdrv_snd_pcm_stream_unlock_irqrestore(foreign,flags);
        }
        assert(!linuxdrv_alsa_stream_trigger(stream,1));linuxdrv_alsa_stream_set_cookie(stream,(void *)(uintptr_t)9);
        assert(linuxdrv_module_unload(owners[0].module)==-16);
        {
            void *late=NULL;
            assert(linuxdrv_snd_card_new((void *)(uintptr_t)7,-1,"late",owners[0].module->arena_base,0,&late)==-16 && !late);
        }
        reenter_period=1;hw_position=512;linuxdrv_snd_pcm_period_elapsed(foreign);
        assert(periods==1 && ldrv_u64(status,LDRV_ABI_SND_PCM_STATUS_HW_PTR)==512);
        hw_position=256;linuxdrv_snd_pcm_period_elapsed(foreign);reenter_period=0;
        assert(periods==2 && ldrv_u64(status,LDRV_ABI_SND_PCM_STATUS_HW_PTR)==2304);
        {
            unsigned before=(unsigned)periods,rejected=linuxdrv_alsa_rejection_count();
            unsigned long flags;
            linuxdrv_snd_pcm_period_elapsed_locked(foreign);
            assert(linuxdrv_alsa_rejection_count()==rejected+1);
            flags=linuxdrv_snd_pcm_stream_lock_irqsave(foreign);
            hw_position=768;reenter_period=1;
            linuxdrv_snd_pcm_period_elapsed_locked(foreign);
            assert((unsigned)periods==before && ldrv_u64(status,LDRV_ABI_SND_PCM_STATUS_HW_PTR)==2816);
            hw_position=1024;linuxdrv_snd_pcm_period_elapsed_locked(foreign);
            assert((unsigned)periods==before && ldrv_u64(status,LDRV_ABI_SND_PCM_STATUS_HW_PTR)==3072);
            assert(linuxdrv_snd_pcm_suspend_all(pcm)==-16);
            linuxdrv_snd_pcm_period_elapsed(foreign); /* reject recursive normal entry */
            linuxdrv_snd_pcm_stream_unlock_irqrestore(foreign,flags);
            assert((unsigned)periods==before+1);reenter_period=0;
            faults=last_fault=0;hw_position=UINT64_MAX;
            flags=linuxdrv_snd_pcm_stream_lock_irqsave(foreign);
            linuxdrv_snd_pcm_period_elapsed_locked(foreign);
            assert(!faults && ldrv_u32(status,LDRV_ABI_SND_PCM_STATUS_STATE)==4);
            linuxdrv_snd_pcm_stream_unlock_irqrestore(foreign,flags);
            assert(faults==1 && last_fault==LINUXDRV_ALSA_FAULT_XRUN);
            assert(linuxdrv_alsa_stream_trigger(stream,1)==-32);
            hw_position=0;assert(!linuxdrv_alsa_stream_prepare(stream));
            assert(!linuxdrv_alsa_stream_fault(stream));
            assert(!linuxdrv_alsa_stream_trigger(stream,1));
            assert(!linuxdrv_snd_pcm_suspend_all(NULL));
            assert(!linuxdrv_snd_pcm_suspend_all(pcm));
            assert(faults==2 && last_fault==LINUXDRV_ALSA_FAULT_SUSPEND);
            assert(ldrv_u32(runtime,LDRV_ABI_SND_PCM_RUNTIME_STATE)==7);
            assert(ldrv_u32(runtime,LDRV_ABI_SND_PCM_RUNTIME_SUSPENDED_STATE)==3);
            assert(ldrv_u32(status,LDRV_ABI_SND_PCM_STATUS_SUSPENDED_STATE)==3);
            assert(!linuxdrv_snd_pcm_suspend_all(pcm) && faults==2);
            assert(linuxdrv_alsa_stream_trigger(stream,1)==-86);
            assert(!linuxdrv_alsa_stream_prepare(stream));
            assert(!linuxdrv_alsa_stream_trigger(stream,1));
            assert(sync_stops>0);
            {
                unsigned before=(unsigned)periods;uint64_t pos;
                /* A firmware notification need not occur between real cursor
                 * samples. Polling must update hw_ptr, coalesce unchanged
                 * positions and retain normal wrapping/reentrant callbacks. */
                hw_position=0;assert(!linuxdrv_alsa_stream_refresh(stream));
                assert((unsigned)periods==before);
                hw_position=512;reenter_period=1;
                assert(!linuxdrv_alsa_stream_refresh(stream));
                assert((unsigned)periods==before+1 && ldrv_u64(status,LDRV_ABI_SND_PCM_STATUS_HW_PTR)==512);
                assert(!linuxdrv_alsa_stream_period_position(stream,&pos) && pos==512);
                assert(!linuxdrv_alsa_stream_refresh(stream) && (unsigned)periods==before+1);
                hw_position=256;assert(!linuxdrv_alsa_stream_refresh(stream));
                assert((unsigned)periods==before+2 && ldrv_u64(status,LDRV_ABI_SND_PCM_STATUS_HW_PTR)==2304);
                reenter_period=0;
                assert(!linuxdrv_alsa_stream_trigger(stream,0));
                hw_position=768;assert(!linuxdrv_alsa_stream_refresh(stream));
                assert((unsigned)periods==before+2 && ldrv_u64(status,LDRV_ABI_SND_PCM_STATUS_HW_PTR)==2304);
                assert(!linuxdrv_alsa_stream_prepare(stream));hw_position=0;
                assert(!linuxdrv_alsa_stream_trigger(stream,1));
            }
        }
        {
            struct timespec delay={0,1000000};
            hw_position=UINT64_MAX;fault_entered=fault_release=0;
            __atomic_store_n(&fault_block,1,__ATOMIC_RELEASE);
            assert(!pthread_create(&threads[0],NULL,locked_fault_worker,foreign));
            while(!__atomic_load_n(&fault_entered,__ATOMIC_ACQUIRE))nanosleep(&delay,NULL);
            assert(linuxdrv_snd_card_free(card)==-16);
            assert(linuxdrv_module_unload(owners[0].module)==-16);
            hw_position=0;assert(!linuxdrv_alsa_stream_prepare(stream));
            assert(!linuxdrv_alsa_stream_trigger(stream,1));
            __atomic_store_n(&fault_release,1,__ATOMIC_RELEASE);
            assert(!pthread_join(threads[0],NULL));
            __atomic_store_n(&fault_block,0,__ATOMIC_RELEASE);
        }
        if(mode) {
            struct alsa_operation position={0},stop={0};struct timespec delay={0,10000000};
            __atomic_store_n(&pointer_block,1,__ATOMIC_RELEASE);pointer_entered=pointer_release=0;
            position.stream=stream;stop.stream=stream;stop.stop=1;
            assert(!pthread_create(&threads[0],NULL,alsa_operation_worker,&position));
            while(!__atomic_load_n(&pointer_entered,__ATOMIC_ACQUIRE))nanosleep(&delay,NULL);
            assert(linuxdrv_snd_card_free(card)==-16);
            assert(!pthread_create(&threads[1],NULL,alsa_operation_worker,&stop));nanosleep(&delay,NULL);
            assert(!__atomic_load_n(&stop.done,__ATOMIC_ACQUIRE));
            __atomic_store_n(&pointer_release,1,__ATOMIC_RELEASE);
            assert(!pthread_join(threads[0],NULL) && !position.error);
            assert(!pthread_join(threads[1],NULL) && !stop.error);
            __atomic_store_n(&pointer_block,0,__ATOMIC_RELEASE);
        } else assert(!linuxdrv_alsa_stream_trigger(stream,0));
        hw_free_error=-5;assert(linuxdrv_alsa_stream_close(stream)==-5);
        hw_free_error=0;close_error=-5;assert(linuxdrv_alsa_stream_close(stream)==-5);
        close_error=0;assert(!linuxdrv_alsa_stream_close(stream));
        unpublish_error=-16;assert(linuxdrv_module_unload(owners[0].module)==-16);
        unpublish_error=0;
        assert(!linuxdrv_module_unload(owners[0].module));assert(!linuxdrv_alsa_card_count() && !publications);
        for(i=0;i<7;i++)assert(!linuxdrv_loader_ctx_destroy(owners[i].ctx));
        assert(!linuxdrv_alsa_reset_runtime() && linuxdrv_sync_quiescent());
    }
}

static int mappings, enabled, mastered, irq_count, probes, removes, probe_error, irq_free_error;
static unsigned reserved, reserve_fail, release_fail, lookup_holds, lookup_calls;
static uint32_t config_value;
static uint32_t native_command = 0x406;
static unsigned lookup_delay, lookup_entered, lookup_release, lookup_mismatch;
static void await_word(unsigned *);
static struct linuxdrv_pci_dev_spec spec;
static void *self_reference;
static int take_self_reference, allocate_probe_irq,probe_wc;
static int short_mapping, null_mapping, unmap_error;
static unsigned wc_maps;
static int rescan(void) { return 0; }
static int enable(void *d,int mode,uint16_t original)
{
    assert(d == (void *)(uintptr_t)3 || d == (void *)(uintptr_t)4);
    uint32_t *value = d == (void *)(uintptr_t)4 ? &native_command : &config_value;
    *value = mode ? *value | (mode == 2 ? 2 : 3) : (*value & ~3U) | (original & 3);
    if (d == (void *)(uintptr_t)3) enabled = (config_value & 3) != 0;
    return 0;
}
static int master(void *d,int yes)
{ if (d == (void *)(uintptr_t)3) mastered = yes; else assert(d == (void *)(uintptr_t)4 && yes); return 0; }
static int config_read(void *d,unsigned o,unsigned w,uint32_t *v)
{ assert(o==4 && (w==2 || w==4)); *v=d == (void *)(uintptr_t)4 ? native_command : config_value; return 0; }
static int config_write(void *d,unsigned o,unsigned w,uint32_t v)
{ (void)d; assert(o==4 && w==4); config_value=v; return 0; }
static int map(void *d,unsigned bar,void **p,uint64_t *n)
{ (void)d; assert(bar==0); *p=null_mapping ? NULL : dma; *n=short_mapping ? 8 : sizeof(dma); mappings++; return 0; }
static int unmap(void *d,unsigned b,void *p)
{ (void)d; assert(b==0 && p==(null_mapping ? NULL : dma)); if(unmap_error) return unmap_error; mappings--; return 0; }
static int map_wc(void *d,unsigned bar,void **p,uint64_t *n)
{ wc_maps++;return map(d,bar,p,n); }
static int reserve_bar(void *d,unsigned bar)
{
    (void)d; assert(bar == 0 || bar == 2);
    if (reserve_fail & (1U << bar)) return -16;
    assert(!(reserved & (1U << bar))); reserved |= 1U << bar; return 0;
}
static int release_bar(void *d,unsigned bar)
{
    (void)d; assert(reserved & (1U << bar));
    if (release_fail & (1U << bar)) return -16;
    reserved &= ~(1U << bar); return 0;
}
static int alloc_irq(void *d,unsigned lo,unsigned hi,unsigned flags)
{ (void)d; assert(((lo==1 && hi==1) || (lo==2 && hi==2)) && (flags==2 || flags==4)); irq_count=1; return 1; }
static int vector_queries,vector_error;
static unsigned irq_type=2;
static int irq_vector(void *d,unsigned vector,unsigned *type)
{ (void)d;assert(irq_count && vector==0);*type=irq_type;vector_queries++;return vector_error ? vector_error : 73; }
static int free_irq(void *d)
{ (void)d; if(irq_free_error) return irq_free_error; irq_count=0; return 0; }
static int lookup_device(uint32_t domain,uint8_t bus,uint8_t slot,uint8_t function,struct linuxdrv_pci_dev_spec *s)
{
    __atomic_add_fetch(&lookup_calls, 1, __ATOMIC_RELAXED);
    if (domain != 17 || bus != 4 || slot != 2 || function > 1) return -19;
    *s = spec; s->function = function;
    if (function == 0) { s->device = 0x2005; s->already_owned = 1; s->native_device = (void *)(uintptr_t)4; }
    __atomic_add_fetch(&lookup_holds, 1, __ATOMIC_RELAXED);
    if (__atomic_load_n(&lookup_delay, __ATOMIC_ACQUIRE)) {
        __atomic_add_fetch(&lookup_entered, 1, __ATOMIC_RELEASE);
        await_word(&lookup_release);
    }
    if (lookup_mismatch) s->domain++;
    return 0;
}
static void put_device(void *d)
{ assert(d == (void *)(uintptr_t)4 || d == (void *)(uintptr_t)3); assert(__atomic_fetch_sub(&lookup_holds, 1, __ATOMIC_RELAXED) != 0); }
static unsigned block_probe, probe_entered, release_probe;
static void pause_ms(unsigned ms)
{ struct timespec t = { ms / 1000, (ms % 1000) * 1000000 }; (void)nanosleep(&t, NULL); }
static void await_word(unsigned *p)
{
    unsigned n;
    for (n = 0; n < 3000 && !__atomic_load_n(p, __ATOMIC_ACQUIRE); n++) pause_ms(1);
    assert(__atomic_load_n(p, __ATOMIC_ACQUIRE));
}
static int probe(void *d,const struct linuxdrv_pci_id *id)
{
    int error;
    assert(id->vendor==0x106b); probes++;
    if (__atomic_load_n(&block_probe, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&probe_entered, 1, __ATOMIC_RELEASE); await_word(&release_probe);
    }
    assert(linuxdrv_pci_enable_device(d)==0);
    error = linuxdrv_pci_request_regions(d, "test regions");
    if (error) return error;
    linuxdrv_pci_set_master(d);
    if (!(probe_wc ? linuxdrv_pci_iomap_wc(d,0,0) : linuxdrv_pci_iomap(d,0,0))) return -5;
    if (allocate_probe_irq) { int n=linuxdrv_pci_alloc_irq_vectors(d,1,1,2);if(n<0)return n;assert(n==1); }
    if (!probe_error && take_self_reference) self_reference = linuxdrv_pci_dev_get(d);
    return probe_error;
}
static void *irq_lookup_during_remove(void *d)
{ assert(linuxdrv_pci_irq_vector(d,0)==73);return NULL; }
static void remove_driver(void *d)
{
    assert(d); removes++;
    if(irq_count) {
        pthread_t reader;
        assert(!pthread_create(&reader,NULL,irq_lookup_during_remove,d));
        assert(!pthread_join(reader,NULL));
    }
    if (self_reference) { linuxdrv_pci_dev_put(self_reference); self_reference = NULL; }
}
static struct linuxdrv_pci_backend test_backend = {
    .abi_version=LINUXDRV_PCI_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_pci_backend),
    .rescan=rescan,.enable=enable,.master=master,.config_read=config_read,.config_write=config_write,
    .map=map,.unmap=unmap,.map_wc=map_wc,.irq_alloc=alloc_irq,.irq_free=free_irq,.irq_vector=irq_vector,
    .reserve=reserve_bar,.release=release_bar,.lookup=lookup_device,.put=put_device,
};
static void *lookup_worker(void *argument)
{
    void *expected = argument;
    unsigned i;
    for (i = 0; i < 100; i++) {
        struct linuxdrv_pci_dev *d = linuxdrv_pci_get_domain_bus_and_slot(17,4,16);
        assert(d == expected && linuxdrv_pci_dev_get(d) == d);
        linuxdrv_pci_dev_put(d); linuxdrv_pci_dev_put(d);
    }
    return NULL;
}
struct lookup_race { void *result; unsigned done; };
static unsigned release_lookup_refs;
static void *lookup_once(void *argument)
{
    struct lookup_race *r = argument;
    r->result = linuxdrv_pci_get_domain_bus_and_slot(17,4,16);
    __atomic_store_n(&r->done, 1, __ATOMIC_RELEASE);
    await_word(&release_lookup_refs);
    linuxdrv_pci_dev_put(r->result);
    return NULL;
}
static void test_pci(void)
{
    struct linuxdrv_pci_backend invalid = test_backend;
    struct linuxdrv_pci_id ids[]={{0x106b,0x1803,UINT32_MAX,UINT32_MAX,0,0,42},{0}};
    struct linuxdrv_pci_dev *dev, *sibling, *again;
    struct callback_owner p, r;
    pthread_t readers[4];
    struct lookup_race races[4] = {{0}};
    uint8_t driver[LDRV_ABI_PCI_DRIVER_SIZE]={0}, late_driver[LDRV_ABI_PCI_DRIVER_SIZE];
    unsigned i;
    invalid.abi_version = LINUXDRV_PCI_BACKEND_ABI_VERSION-1; assert(linuxdrv_pci_set_backend(&invalid)==-22);
    invalid = test_backend; invalid.struct_size--; assert(linuxdrv_pci_set_backend(&invalid)==-22);
    assert(linuxdrv_pci_set_backend(&test_backend)==0);
    callback_open(&p, (void *)probe); callback_open(&r, (void *)remove_driver);
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_IDS,ids); ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_PROBE,(void *)(uintptr_t)p.module->init_fn);
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_REMOVE,(void *)(uintptr_t)r.module->init_fn);
    assert(linuxdrv_pci_register_driver((void *)driver)==0);
    assert(linuxdrv_pci_register_driver((void *)driver)==-17);
    memset(&spec,0,sizeof(spec)); spec.domain=17; spec.bus=4; spec.slot=2; spec.function=1;
    spec.vendor=0x106b; spec.device=0x1803; spec.native_device=(void *)(uintptr_t)3;
    spec.bars[0].address=0x123000; spec.bars[0].size=8192; spec.bars[0].flags=0x102200;
    spec.bars[2].address=0x456000; spec.bars[2].size=4096; spec.bars[2].flags=0x100;
    spec.already_owned=1; assert(linuxdrv_pci_probe_device(&spec,&dev)==-16);
    spec.already_owned=0; spec.device=1; assert(linuxdrv_pci_probe_device(&spec,&dev)==-19);
    spec.device=0x1803; reserve_fail=1U<<2;
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-16 && !dev);
    assert(!reserved && !mappings && !enabled && !mastered);
    release_fail=1; /* first BAR stays reserved if rollback itself fails */
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-16 && dev);
    assert(reserved==1 && !mappings);
    release_fail=0; assert(linuxdrv_pci_remove_device(dev)==0 && !reserved && !enabled);
    reserve_fail=0; probe_error=-5;
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-5 && !dev);
    assert(!reserved && !mappings && !enabled && !mastered);
    short_mapping=1; unmap_error=-16;
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-5 && dev && mappings==1);
    unmap_error=0; assert(linuxdrv_pci_remove_device(dev)==0 && !mappings && !reserved);
    short_mapping=0; null_mapping=1; unmap_error=-16;
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-5 && dev && mappings==1);
    unmap_error=0; assert(linuxdrv_pci_remove_device(dev)==0 && !mappings && !reserved);
    null_mapping=0;
    probe_wc=1;
    for(unsigned failure=0;failure<2;failure++) {
        short_mapping=!failure;null_mapping=failure;unmap_error=-16;
        assert(linuxdrv_pci_probe_device(&spec,&dev)==-5 && dev && mappings==1);
        assert(linuxdrv_pci_iomap_wc(dev,0,0)==NULL && linuxdrv_pci_iomap(dev,0,0)==NULL);
        unmap_error=0;assert(!linuxdrv_pci_remove_device(dev) && !mappings && !reserved);
    }
    probe_wc=short_mapping=null_mapping=0;
    /* A failed probe with busy native cleanup keeps its object and binding. */
    allocate_probe_irq=1;irq_free_error=-16;vector_error=-5;
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-5 && dev);
    assert(irq_count==1 && linuxdrv_pci_failed_probe_count()==1);
    assert(linuxdrv_pci_irq_vector(dev,0)==-19);
    assert(linuxdrv_pci_remove_device(dev)==-16);
    irq_free_error=vector_error=0;
    assert(!linuxdrv_pci_remove_device(dev) && !irq_count);
    allocate_probe_irq=1; irq_free_error=-16;
    assert(linuxdrv_pci_probe_device(&spec,&dev)==-5 && dev);
    assert(linuxdrv_pci_failed_probe_count()==1 && mappings==1 && irq_count==1 && reserved==5);
    irq_free_error=0;
    assert(linuxdrv_pci_remove_device(dev)==0);
    assert(!reserved && !mappings && !enabled && !mastered && !irq_count);
    allocate_probe_irq=0; probe_error=0; take_self_reference=1;
    again=linuxdrv_pci_get_domain_bus_and_slot(17,4,17); assert(again && lookup_holds==1);
    assert(linuxdrv_pci_probe_device(&spec,&dev)==0 && dev);
    assert(dev==again && !lookup_holds); linuxdrv_pci_dev_put(again);
    {
        void *owner, *native, *foreign=(char *)dev+LDRV_ABI_PCI_DEV_DEVICE;
        uint64_t mask;
        assert(linuxdrv_pci_dma_set_mask(foreign,0x1fffffffffULL,0)==0);
        assert(linuxdrv_pci_dma_set_mask(foreign,UINT32_MAX,1)==0);
        assert(*(uint64_t *)ldrv_ptr(dev,LDRV_ABI_PCI_DEV_DEVICE+LDRV_ABI_DEVICE_DMA_MASK)==0x1fffffffffULL);
        assert(linuxdrv_pci_dma_acquire(foreign,&owner,&native,&mask)==0 && native==spec.native_device && mask==UINT32_MAX);
        assert(linuxdrv_pci_dma_set_mask(foreign,UINT64_MAX,1)==-16);
        linuxdrv_pci_dma_release(owner);
        assert(linuxdrv_pci_dma_set_mask(foreign,UINT64_MAX,1)==0);
    }
    assert(linuxdrv_pci_native_device(dev)==spec.native_device && mappings==1 && reserved==5);
    assert(ldrv_u64((char *)dev+LDRV_ABI_PCI_DEV_RESOURCES,LDRV_ABI_RESOURCE_FLAGS)==0x102200);
    {
        unsigned calls=wc_maps;
        assert(linuxdrv_pci_iomap_wc(dev,0,0)==NULL && wc_maps==calls);
        linuxdrv_pci_iounmap(dev,dma);assert(!mappings && reserved==5);
        assert(linuxdrv_pci_iomap_wc(dev,-1,0)==NULL);
        assert(linuxdrv_pci_iomap_wc(dev,6,0)==NULL);
        assert(linuxdrv_pci_iomap_wc(dev,1,0)==NULL);
        assert(linuxdrv_pci_iomap_wc(dev,2,0)==NULL); /* I/O BAR */
        assert(wc_maps==calls);
        assert(linuxdrv_pci_iomap_wc(dev,0,8)==dma && wc_maps==calls+1);
        assert(linuxdrv_pci_iomap_wc(dev,0,0)==dma && wc_maps==calls+1);
        assert(linuxdrv_pci_iomap(dev,0,0)==NULL && mappings==1);
        linuxdrv_pci_iounmap(dev,dma);assert(!mappings && reserved==5);
        assert(linuxdrv_pci_iomap(dev,0,0)==dma && mappings==1);
    }

    {
        struct linuxdrv_pci_user_ref *hold,*extra;struct linuxdrv_callback_ref *owner,*wrong;
        void *mapped=NULL;unsigned before=(unsigned)removes;
        assert(!linuxdrv_callback_acquire((void *)(uintptr_t)p.module->init_fn,&owner));
        assert(!linuxdrv_callback_acquire((void *)(uintptr_t)r.module->init_fn,&wrong));
        assert(!linuxdrv_pci_user_hold(dev,&hold) && linuxdrv_pci_user_mapping_count()==1);
        assert(linuxdrv_pci_remove_device(dev)==-16 && (unsigned)removes==before);
        assert(linuxdrv_pci_pm_prepare_all()==-16 && !linuxdrv_pci_pm_active());
        assert(linuxdrv_pci_user_bar_pin(hold,wrong,spec.bars[0].address,4096,2,&mapped)==-16);
        assert(linuxdrv_pci_user_bar_pin(hold,owner,spec.bars[0].address,4096,1,&mapped)==-22);
        assert(linuxdrv_pci_user_bar_pin(hold,owner,spec.bars[0].address+4096,8192,2,&mapped)==-22);
        assert(linuxdrv_pci_user_bar_pin(hold,owner,spec.bars[2].address,4096,2,&mapped)==-22);
        assert(!linuxdrv_pci_user_bar_pin(hold,owner,spec.bars[0].address,4096,2,&mapped) && mapped==dma);
        linuxdrv_pci_iounmap(dev,dma);assert(mappings==1);
        assert(!linuxdrv_pci_user_hold(dev,&extra));
        assert(linuxdrv_pci_user_bar_pin(extra,owner,spec.bars[0].address,4096,2,&mapped)==-22);
        assert(!linuxdrv_pci_user_release(extra) && mappings==1);
        assert(!linuxdrv_pci_user_release(hold) && !mappings && !linuxdrv_pci_user_mapping_count());
        assert(linuxdrv_pci_iomap(dev,0,0)==dma && mappings==1);
        assert(!linuxdrv_pci_user_hold(dev,&hold));
        assert(!linuxdrv_pci_user_bar_pin(hold,owner,spec.bars[0].address,4096,3,&mapped));
        linuxdrv_pci_iounmap(dev,dma);assert(mappings==1);
        assert(linuxdrv_pci_iomap(dev,0,0)==dma && mappings==1);
        assert(!linuxdrv_pci_user_release(hold) && mappings==1);
        linuxdrv_callback_release(wrong);linuxdrv_callback_release(owner);
    }

    assert(linuxdrv_pci_request_regions(dev,"duplicate")==-16);
    linuxdrv_pci_release_regions(dev); assert(!reserved && mappings==1);
    assert(linuxdrv_pci_request_regions(dev,"again")==0 && reserved==5);
    sibling=linuxdrv_pci_get_slot(ldrv_ptr(dev,LDRV_ABI_PCI_DEV_BUS),16); assert(sibling);
    assert(ldrv_u32(sibling,LDRV_ABI_PCI_DEV_VENDOR)==0x2005106b);
    again=linuxdrv_pci_get_domain_bus_and_slot(17,4,16); assert(again==sibling);
    assert(ldrv_ptr(sibling,LDRV_ABI_PCI_DEV_BUS)==ldrv_ptr(dev,LDRV_ABI_PCI_DEV_BUS));
    assert(linuxdrv_pci_native_device(sibling)==(void *)(uintptr_t)4 && lookup_holds==1);
    assert(linuxdrv_pci_request_regions(sibling,"native owner")==-19);
    assert(linuxdrv_pci_iomap(sibling,0,0)==NULL);
    assert(linuxdrv_pci_iomap_wc(sibling,0,0)==NULL);
    {
        void *owner,*native; uint64_t mask;
        assert(linuxdrv_pci_dma_set_mask(sibling,UINT32_MAX,1)==-19);
        assert(linuxdrv_pci_dma_acquire(sibling,&owner,&native,&mask)==-19);
    }
    linuxdrv_pci_set_master(sibling); /* its put must never disable native DMA */
    assert(linuxdrv_pci_enable_device_mem(sibling)==0 && native_command==0x406);
    assert(linuxdrv_pci_enable_device(sibling)==0 && native_command==0x407);
    linuxdrv_pci_disable_device(sibling); assert(native_command==0x407);
    linuxdrv_pci_disable_device(sibling); assert(native_command==0x406);
    for(i=0;i<4;i++) assert(pthread_create(&readers[i],NULL,lookup_worker,sibling)==0);
    for(i=0;i<4;i++) assert(pthread_join(readers[i],NULL)==0);
    assert(lookup_holds==1 && lookup_calls==2);
    linuxdrv_pci_dev_put(again); linuxdrv_pci_dev_put(sibling);
    assert(!lookup_holds && linuxdrv_pci_device_count()==1);
    /* Concurrent first lookup must commit one canonical object and balance all
     * duplicate native references, including allocation outside the gate. */
    __atomic_store_n(&lookup_delay,1,__ATOMIC_RELEASE);
    for(i=0;i<4;i++) assert(pthread_create(&readers[i],NULL,lookup_once,&races[i])==0);
    for(i=0;i<3000 && __atomic_load_n(&lookup_entered,__ATOMIC_ACQUIRE)<4;i++) pause_ms(1);
    assert(__atomic_load_n(&lookup_entered,__ATOMIC_ACQUIRE)==4);
    __atomic_store_n(&lookup_release,1,__ATOMIC_RELEASE);
    for(i=0;i<4;i++) await_word(&races[i].done);
    for(i=0;i<4;i++) assert(races[i].result && races[i].result==races[0].result);
    assert(lookup_holds==1);
    __atomic_store_n(&release_lookup_refs,1,__ATOMIC_RELEASE);
    for(i=0;i<4;i++) assert(pthread_join(readers[i],NULL)==0);
    __atomic_store_n(&lookup_delay,0,__ATOMIC_RELEASE);
    assert(!lookup_holds && linuxdrv_pci_device_count()==1);
    lookup_mismatch=1;
    assert(linuxdrv_pci_get_domain_bus_and_slot(17,4,16)==NULL && !lookup_holds);
    lookup_mismatch=0;
    assert(linuxdrv_pci_get_domain_bus_and_slot(18,4,16)==NULL);
    assert(linuxdrv_pci_get_slot((void *)(uintptr_t)123,16)==NULL);
    assert(linuxdrv_pci_irq_vector(dev,0)==0);
    assert(linuxdrv_pci_irq_vector(dev,1)==-22);
    /* MSI-X preserves the legacy dev->irq and both mode updates preserve
     * adjacent Linux bitfields. All numeric masks are header-measured. */
    *((uint8_t *)dev+LDRV_ABI_PCI_DEV_MSI_FLAGS)=0x80;
    irq_type=4;
    assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,4)==1);
    assert(linuxdrv_pci_irq_vector(dev,0)==73 && !ldrv_u32(dev,LDRV_ABI_PCI_DEV_IRQ));
    assert(*((uint8_t *)dev+LDRV_ABI_PCI_DEV_MSI_FLAGS)==(0x80|LDRV_ABI_PCI_DEV_MSIX_ENABLED));
    linuxdrv_pci_free_irq_vectors(dev);
    assert(*((uint8_t *)dev+LDRV_ABI_PCI_DEV_MSI_FLAGS)==0x80 && !linuxdrv_pci_irq_vector(dev,0));
    assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,2)==-5 && !irq_count);
    irq_type=8;assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,2)==-5 && !irq_count);
    irq_type=2;
    assert(linuxdrv_pci_alloc_irq_vectors(dev,2,2,2)==-28 && !irq_count);
    vector_error=-5;
    assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,2)==-5 && !irq_count);
    vector_error=0;
    assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,2)==1);
    { int calls=vector_queries;
      for(i=0;i<100;i++)assert(linuxdrv_pci_irq_vector(dev,0)==73);
      assert(vector_queries==calls && linuxdrv_pci_irq_vector(dev,1)==-22);
      assert(ldrv_u32(dev,LDRV_ABI_PCI_DEV_IRQ)==73);
      assert(*((uint8_t *)dev+LDRV_ABI_PCI_DEV_MSI_FLAGS)==(0x80|LDRV_ABI_PCI_DEV_MSI_ENABLED)); }

    assert(linuxdrv_pci_alloc_irq_vectors(dev,1,1,2)==-22);
    assert(linuxdrv_pci_reset_runtime()==-16);
    irq_free_error=-16;
    linuxdrv_pci_free_irq_vectors(dev); assert(irq_count==1);
    assert(linuxdrv_pci_irq_vector(dev,0)==73);
    assert(linuxdrv_pci_remove_device(dev)==-16);
    assert(linuxdrv_pci_irq_vector(dev,0)==73);
    assert(!self_reference && mappings==1 && irq_count==1 && linuxdrv_pci_native_device(dev)==spec.native_device);
    irq_free_error=0;
    /* External references delay final removal; module unload closes admission
     * without freeing either registered callback arena or repeating remove. */
    assert(linuxdrv_pci_dev_get(dev)==dev);
    assert(linuxdrv_module_unload(p.module)==-16);
    memcpy(late_driver,driver,sizeof(driver));
    assert(linuxdrv_pci_register_driver((void *)late_driver)==-16);
    assert(mappings==1 && removes==1 && linuxdrv_pci_driver_count()==1);
    linuxdrv_pci_dev_put(dev);
    linuxdrv_pci_unregister_driver((void *)driver);
    assert(!reserved && !mappings && !irq_count && !enabled && !mastered && removes==1 && probes==10);
    assert(linuxdrv_pci_device_count()==0 && linuxdrv_pci_driver_count()==0);
    assert(linuxdrv_loader_ctx_destroy(p.ctx)==0);
    assert(linuxdrv_loader_ctx_destroy(r.ctx)==0);
    assert(linuxdrv_pci_reset_runtime()==0);
}
static unsigned removed_ids[4], removed_count;
static int identity_probe(void *dev, const struct linuxdrv_pci_id *id)
{
    assert(dev && id);
    if (__atomic_load_n(&block_probe,__ATOMIC_ACQUIRE)) {
        __atomic_store_n(&probe_entered,1,__ATOMIC_RELEASE); await_word(&release_probe);
    }
    return 0;
}
static void identity_remove(void *dev)
{
    assert(removed_count < 4);
    removed_ids[removed_count++] = ldrv_u32(dev,LDRV_ABI_PCI_DEV_VENDOR) >> 16;
}
struct probe_operation {
    struct linuxdrv_pci_dev_spec spec;
    struct linuxdrv_pci_dev *result;
    struct linuxdrv_loaded_module *module;
    unsigned started, done;
    int error, unload;
};
static void *probe_or_unload(void *argument)
{
    struct probe_operation *o = argument;
    __atomic_store_n(&o->started,1,__ATOMIC_RELEASE);
    o->error = o->unload ? linuxdrv_module_unload(o->module) : linuxdrv_pci_probe_device(&o->spec,&o->result);
    __atomic_store_n(&o->done,1,__ATOMIC_RELEASE);
    return NULL;
}
static void test_registration_cleanup(void)
{
    struct callback_owner p,r;
    struct linuxdrv_pci_id a_ids[]={{0x106b,0x1801,UINT32_MAX,UINT32_MAX,0,0,0},{0}};
    struct linuxdrv_pci_id b_ids[]={{0x106b,0x1803,UINT32_MAX,UINT32_MAX,0,0,0},{0}};
    uint8_t a[LDRV_ABI_PCI_DRIVER_SIZE], b[LDRV_ABI_PCI_DRIVER_SIZE];
    struct linuxdrv_pci_backend empty = {
        .abi_version=LINUXDRV_PCI_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_pci_backend),.rescan=rescan
    };
    struct linuxdrv_pci_dev_spec first = {.domain=17,.bus=4,.slot=2,.function=1,
        .vendor=0x106b,.device=0x1801,.native_device=(void *)(uintptr_t)3};
    struct linuxdrv_pci_dev_spec second = first;
    struct linuxdrv_pci_dev *device;
    struct probe_operation probing,unloading;
    pthread_t probe_thread,unload_thread;
    unsigned scenario;
    second.function=3; second.device=0x1803; second.native_device=(void *)(uintptr_t)5;
    for(scenario=0;scenario<3;scenario++) {
        removed_count=0;
        assert(linuxdrv_pci_set_backend(&empty)==0);
        callback_open(&p,(void *)identity_probe); callback_open(&r,(void *)identity_remove);
        memset(a,0,sizeof(a)); memset(b,0,sizeof(b));
        ldrv_wp(a,LDRV_ABI_PCI_DRIVER_IDS,a_ids); ldrv_wp(b,LDRV_ABI_PCI_DRIVER_IDS,b_ids);
        ldrv_wp(a,LDRV_ABI_PCI_DRIVER_PROBE,(void *)(uintptr_t)p.module->init_fn);
        ldrv_wp(b,LDRV_ABI_PCI_DRIVER_PROBE,(void *)(uintptr_t)p.module->init_fn);
        ldrv_wp(a,LDRV_ABI_PCI_DRIVER_REMOVE,(void *)(uintptr_t)r.module->init_fn);
        ldrv_wp(b,LDRV_ABI_PCI_DRIVER_REMOVE,(void *)(uintptr_t)r.module->init_fn);
        assert(linuxdrv_pci_register_driver((void *)a)==0);
        if(scenario==0) {
            assert(linuxdrv_pci_probe_device(&first,&device)==0);
            assert(linuxdrv_pci_register_driver((void *)b)==0);
            assert(linuxdrv_pci_probe_device(&second,&device)==0);
            /* Transport registered first, audio second: retire audio first. */
            assert(linuxdrv_module_unload(p.module)==0);
            assert(removed_count==2 && removed_ids[0]==0x1803 && removed_ids[1]==0x1801);
        } else if(scenario==1) {
            /* A failed/uninitialized module can leave a registration with no
             * matching devices. Its retained probe lease must still release. */
            assert(linuxdrv_module_unload(p.module)==0);
            assert(removed_count==0);
        } else {
            __atomic_store_n(&block_probe,1,__ATOMIC_RELEASE);
            memset(&probing,0,sizeof(probing)); probing.spec=first;
            assert(pthread_create(&probe_thread,NULL,probe_or_unload,&probing)==0);
            await_word(&probe_entered);
            memset(&unloading,0,sizeof(unloading)); unloading.unload=1; unloading.module=p.module;
            assert(pthread_create(&unload_thread,NULL,probe_or_unload,&unloading)==0);
            await_word(&unloading.started); pause_ms(10);
            assert(!__atomic_load_n(&unloading.done,__ATOMIC_ACQUIRE));
            __atomic_store_n(&release_probe,1,__ATOMIC_RELEASE);
            assert(pthread_join(probe_thread,NULL)==0 && probing.error==0);
            assert(pthread_join(unload_thread,NULL)==0 && unloading.error==0);
            __atomic_store_n(&block_probe,0,__ATOMIC_RELEASE);
            assert(removed_count==1 && removed_ids[0]==0x1801);
        }
        assert(linuxdrv_pci_device_count()==0 && linuxdrv_pci_driver_count()==0);
        assert(linuxdrv_loader_ctx_destroy(p.ctx)==0);
        assert(linuxdrv_loader_ctx_destroy(r.ctx)==0);
        assert(linuxdrv_pci_reset_runtime()==0);
    }
}
int main(void)
{
    assert(linuxdrv_sync_runtime_init()==0);
    test_pcm(); test_alsa_lifetime(); test_pci(); test_registration_cleanup();
    assert(linuxdrv_sync_quiescent());
    puts("PCI/ALSA ownership, regions, sibling references, cleanup/unload races and PCM callbacks: PASS");
    return 0;
}
