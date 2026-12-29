/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_vm.h"
#include "linuxdrv_vm_abi_6_12_6_x86_64.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include "linuxdrv_binary_access.h"
#include "../loader/linuxdrv_test_fixture.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static _Alignas(4096) unsigned char bar[8192];
static unsigned char driver[LDRV_ABI_PCI_DRIVER_SIZE];
static struct linuxdrv_pci_id ids[]={{0x1234,0x5678,UINT32_MAX,UINT32_MAX,0,0,0},{0}};
static struct linuxdrv_pci_dev *device;
static void *dma_device,*dma_cpu;
static uint64_t dma_address;
static unsigned removed,freed,callback_calls;
static int enabled,mapped,reserved;
static int enable(void *d,int on,uint16_t old) { (void)d;(void)old;enabled=on;return 0; }
static int master(void *d,int on) { (void)d;(void)on;return 0; }
static int config_read(void *d,unsigned at,unsigned width,uint32_t *v) { (void)d;(void)at;(void)width;*v=0;return 0; }
static int config_write(void *d,unsigned at,unsigned width,uint32_t v) { (void)d;(void)at;(void)width;(void)v;return 0; }
static int map(void *d,unsigned n,void **p,uint64_t *len) { (void)d;assert(!n && !mapped);mapped=1;*p=bar;*len=sizeof(bar);return 0; }
static int unmap(void *d,unsigned n,void *p) { (void)d;assert(!n && mapped && p==bar);mapped=0;return 0; }
static int reserve(void *d,unsigned n) { (void)d;assert(!n && !reserved);reserved=1;return 0; }
static int release(void *d,unsigned n) { (void)d;assert(!n && reserved);reserved=0;return 0; }
/* Four independently relocated host-ISA call-through entries. The data-only
 * VM import records the real provider dependency for prepare-before-exit. */
static struct linuxdrv_loader_ctx *model_ctx;
static struct linuxdrv_loaded_module *model_module;
static struct linuxdrv_kbi_provider model_provider;
static struct linuxdrv_symbol model_symbols[4],vm_symbols[2];
static const struct linuxdrv_symbol *original_vm_symbols;
static uint16_t original_vm_machine;
static void model_open(void *probe_fn,void *mmap_fn,void *remove_fn,void *allocate_fn)
{
    uint8_t bytes[8192],text[80]={0};char strings[512],digest[65];struct t_ehdr e;
    struct t_shdr sh[11]={0};struct t_sym symbols[10]={0};struct t_rela relocs[5]={0};
    const char *names[]={"model_probe","model_mmap","model_remove","model_allocate"};
    void *functions[]={probe_fn,mmap_fn,remove_fn,allocate_fn};unsigned indices[]={4,6,7,8};
    uint16_t machine=linuxdrv_host_elf_machine();size_t used,strings_length,table,record;uint64_t crc=LDRV_VM_CRC_vm_iomap_memory;
    struct linuxdrv_kbi_provider *vm=linuxdrv_vm_provider_get();
    original_vm_symbols=vm->syms;original_vm_machine=vm->required_machine;
    for(unsigned i=0;i<2;i++) { vm_symbols[i]=vm->syms[i];vm_symbols[i].required_machine=machine; }
    vm->syms=vm_symbols;vm->required_machine=machine; /* Portable ABI model, not x86 execution evidence. */
    used=build_synthetic_ko(bytes,sizeof(bytes),machine,"vm_model","GPL","6.12.6","model_probe",NULL);
    memcpy(&e,bytes,sizeof(e));memcpy(sh,bytes+e.e_shoff,10*sizeof(*sh));memcpy(symbols,bytes+sh[7].sh_offset,6*sizeof(*symbols));
    memcpy(strings,bytes+sh[8].sh_offset,sh[8].sh_size);strings_length=sh[8].sh_size;
    for(unsigned i=0;i<4;i++) {
        unsigned at=i*16;
        model_symbols[i]=(struct linuxdrv_symbol){names[i],(uintptr_t)functions[i],0,1,0,0,0};
        if(i) {
            symbols[indices[i]].st_name=(uint32_t)strings_length;symbols[indices[i]].st_info=0x10;
            strcpy(strings+strings_length,names[i]);strings_length+=strlen(names[i])+1;
        }
        if(machine==LINUXDRV_EM_X86_64) {
            text[at]=0x50;text[at+1]=0xe8;text[at+6]=0x5a;text[at+7]=0xc3;
            relocs[i]=(struct t_rela){at+2,((uint64_t)indices[i]<<32)|4,-4};
        } else {
            const uint32_t words[]={0xa9bf7bfd,0x94000000,0xa8c17bfd,0xd65f03c0};memcpy(text+at,words,sizeof(words));
            relocs[i]=(struct t_rela){at+4,((uint64_t)indices[i]<<32)|283,0};
        }
    }
    symbols[9].st_name=(uint32_t)strings_length;symbols[9].st_info=0x10;
    strcpy(strings+strings_length,"vm_iomap_memory");strings_length+=16;
    relocs[4]=(struct t_rela){64,(9ULL<<32)|(machine==LINUXDRV_EM_X86_64 ? 1U : 257U),0};
    sh[1].sh_offset=used;sh[1].sh_size=sizeof(text);memcpy(bytes+used,text,sizeof(text));used+=sizeof(text);
    sh[2].sh_offset=used;sh[2].sh_size=sizeof(relocs);memcpy(bytes+used,relocs,sizeof(relocs));used+=sizeof(relocs);
    sh[7].sh_offset=used;sh[7].sh_size=sizeof(symbols);memcpy(bytes+used,symbols,sizeof(symbols));used+=sizeof(symbols);
    sh[8].sh_offset=used;sh[8].sh_size=strings_length;memcpy(bytes+used,strings,strings_length);used+=strings_length;
    size_t section_names=used;memcpy(bytes+used,bytes+sh[9].sh_offset,sh[9].sh_size);memcpy(bytes+used+sh[9].sh_size,"__versions",11);
    sh[10].sh_name=(uint32_t)sh[9].sh_size;sh[9].sh_offset=section_names;sh[9].sh_size+=11;
    record=(section_names+sh[9].sh_size+7)&~(size_t)7;memset(bytes+record,0,64);memcpy(bytes+record,&crc,8);memcpy(bytes+record+8,"vm_iomap_memory",16);
    sh[10].sh_type=1;sh[10].sh_offset=record;sh[10].sh_size=64;sh[10].sh_addralign=8;
    table=record+64;memcpy(bytes+table,sh,sizeof(sh));e.e_shoff=table;e.e_shnum=11;memcpy(bytes,&e,sizeof(e));used=table+sizeof(sh);
    model_ctx=linuxdrv_loader_ctx_create(12);assert(model_ctx);
    model_provider=(struct linuxdrv_kbi_provider){.name="VM model call-through",.syms=model_symbols,.sym_count=4,.prepare_unload=linuxdrv_pci_provider_get()->prepare_unload};
    assert(!linuxdrv_loader_register_provider(model_ctx,&model_provider));assert(!linuxdrv_vm_register_kbi(model_ctx));
    linuxdrv_sha256_hex(bytes,used,digest);assert(!linuxdrv_loader_allow_sha256(model_ctx,digest));
    assert(!linuxdrv_elf_load_buffer(model_ctx,bytes,used,"",0,&model_module));
    model_module->init_fn=NULL;model_module->exit_fn=NULL;assert(!linuxdrv_module_init_run(model_module));
}
static void *allocate_buffer(void)
{
    void *(*fn)(void *,size_t,uint64_t *,unsigned,unsigned long)=(void *)(model_module->exec_base+48);
    return fn(dma_device,8192,&dma_address,0xcc0,0);
}
static const void *mapping_function(void) { return model_module->exec_base+16; }
static int probe(void *d,const struct linuxdrv_pci_id *id)
{ (void)id;assert(!linuxdrv_pci_enable_device(d));assert(!linuxdrv_pci_request_regions(d,"VM model"));assert(linuxdrv_pci_iomap(d,0,0)==bar);dma_device=(char *)d+LDRV_ABI_PCI_DEV_DEVICE;dma_cpu=allocate_buffer();assert(dma_cpu);return 0; }
static void remove_device(void *d)
{ removed++;linuxdrv_pci_iounmap(d,bar);linuxdrv_pci_release_regions(d);linuxdrv_pci_disable_device(d); }
static const struct linuxdrv_pci_backend pci_backend={
    .abi_version=LINUXDRV_PCI_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_pci_backend),
    .enable=enable,.master=master,.config_read=config_read,.config_write=config_write,.map=map,.map_wc=map,.unmap=unmap,.reserve=reserve,.release=release,
};
static int dma_mask(void *d,uint64_t mask,int coherent) { (void)d;(void)mask;(void)coherent;return 0; }
static int dma_alloc(void *d,size_t n,unsigned gfp,void **cpu,uint64_t *dma,void **cookie)
{ (void)gfp;assert(d==dma_device && n==8192);assert(!posix_memalign(cpu,4096,n));memset(*cpu,0,n);*dma=0x70000000;*cookie=*cpu;return 0; }
static int dma_free(void *cookie) { free(cookie);freed++;return 0; }
static int no_map(void *d,void *p,size_t n,int dir,uint64_t *dma,void **cookie)
{ (void)d;(void)p;(void)n;(void)dir;(void)dma;(void)cookie;return -95; }
static int no_sync(void *p,int cpu) { (void)p;(void)cpu;return -95; }
static int no_classify(const void *p) { (void)p;return -95; }
static const struct linuxdrv_dma_backend dma_backend={
    .abi_version=LINUXDRV_DMA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_dma_backend),
    .set_mask=dma_mask,.alloc=dma_alloc,.free=dma_free,.map=no_map,.unmap=dma_free,.sync=no_sync,.classify=no_classify,
};
static void put(void *p,unsigned at,uint64_t value) { memcpy((char *)p+at,&value,8); }
static uint64_t get(void *p,unsigned at) { uint64_t value;memcpy(&value,(char *)p+at,8);return value; }
struct other_thread { void *view;int result; };
static void *wrong_thread(void *argument)
{
    struct other_thread *s=argument;s->result=linuxdrv_vm_dma_mmap_attrs(dma_device,s->view,dma_cpu,dma_address,8192,0);return NULL;
}
static int callback(void *argument,void *view)
{
    unsigned mode=(unsigned)(uintptr_t)argument;int error;callback_calls++;
    assert(!get(view,LDRV_VM_START) && !get(view,LDRV_VM_MM));
    if(mode==3)put(view,LDRV_VM_START,4096);
    if(mode==4)put(view,LDRV_VM_END,8192);
    if(mode==5)put(view,LDRV_VM_PGOFF,99);
    if(mode==6)put(view,LDRV_VM_FLAGS,get(view,LDRV_VM_FLAGS)|4);
    if(mode==7)put(view,LDRV_VM_PAGE_PROT,get(view,LDRV_VM_PAGE_PROT)&~(1ULL<<63));
    if(mode==8) {
        struct other_thread state={view,0};pthread_t worker;assert(!pthread_create(&worker,NULL,wrong_thread,&state));
        assert(!pthread_join(worker,NULL) && state.result==-22);
    }
    if(mode==1 || mode==2) {
        put(view,LDRV_VM_PAGE_PROT,get(view,LDRV_VM_PAGE_PROT)|(mode==1 ? 16U : 8U));
        return linuxdrv_vm_iomap_memory(view,0x80000000,8192);
    }
    if(mode==9) { error=linuxdrv_vm_dma_mmap_attrs(dma_device,view,dma_cpu,dma_address,8192,0);assert(!error);(void)linuxdrv_vm_dma_mmap_attrs(dma_device,view,dma_cpu,dma_address,8192,0);return 0; }
    if(mode==10)return linuxdrv_vm_dma_mmap_attrs(dma_device,view,dma_cpu,dma_address,8192,4);
    if(mode==11)return 0; /* A successful foreign return alone creates no map. */
    error=linuxdrv_vm_dma_mmap_attrs(dma_device,view,dma_cpu,dma_address,8192,0);
    if(mode==12 && !error)put(view,LDRV_VM_PAGE_PROT,get(view,LDRV_VM_PAGE_PROT)|2);
    return error;
}
static void basic_mappings(void)
{
    struct linuxdrv_vm_mapping *mapping=NULL;void *cpu=NULL;size_t length=0;unsigned mode=99,before;
    assert(linuxdrv_vm_iomap_memory((void *)1,0,4096)==-22);
    assert(linuxdrv_vm_dma_mmap_attrs(NULL,(void *)1,NULL,0,0,0)==-22);
    assert(linuxdrv_vm_create(mapping_function(),NULL,dma_device,0,4096,7,&mapping)==-22);
    assert(!linuxdrv_vm_create(mapping_function(),NULL,dma_device,4096,4096,3,&mapping));
    assert(linuxdrv_vm_mapping_count()==1 && !linuxdrv_vm_session_count() && linuxdrv_pci_user_mapping_count()==1);
    assert(!linuxdrv_vm_mapping_info(mapping,&cpu,&length,&mode) && cpu==(char *)dma_cpu+4096 && length==4096 && !mode);
    assert(!linuxdrv_vm_mapping_get(mapping));assert(linuxdrv_vm_runtime_fini()==-16);
    assert(linuxdrv_pci_remove_device(device)==-16 && !removed);
    assert(linuxdrv_module_unload(model_module)==-16 && model_module->state==LINUXDRV_MOD_LIVE && !removed);
    assert(!linuxdrv_dma_free_attrs_checked(dma_device,8192,dma_cpu,dma_address,0) && !freed);
    ((unsigned char *)cpu)[0]=71;assert(((unsigned char *)dma_cpu)[4096]==71 && !linuxdrv_dma_span_valid(dma_cpu,1));
    assert(!linuxdrv_vm_mapping_put(mapping) && !freed);
    assert(!linuxdrv_vm_mapping_put(mapping) && freed==1 && !linuxdrv_pci_user_mapping_count());
    dma_cpu=allocate_buffer();assert(dma_cpu);
    for(unsigned n=3;n<=12;n++) {
        before=callback_calls;
        int error=linuxdrv_vm_create(mapping_function(),(void *)(uintptr_t)n,dma_device,0,4096,n==12 ? 1 : 3,&mapping);
        if(n==8) { assert(!error);assert(!linuxdrv_vm_mapping_put(mapping)); }
        else assert(error && !mapping);
        assert(callback_calls==before+1 && !linuxdrv_vm_mapping_count() && !linuxdrv_pci_user_mapping_count() && !linuxdrv_dma_user_mapping_count());
    }
    assert(!linuxdrv_vm_create(mapping_function(),(void *)1,dma_device,4096,4096,3,&mapping));
    assert(!linuxdrv_vm_mapping_info(mapping,&cpu,&length,&mode) && cpu==bar+4096 && mode==2);
    linuxdrv_pci_iounmap(device,bar);assert(mapped);
    assert(!linuxdrv_vm_mapping_put(mapping) && !mapped);
    assert(linuxdrv_pci_iomap_wc(device,0,0)==bar);
    assert(!linuxdrv_vm_create(mapping_function(),(void *)2,dma_device,0,4096,3,&mapping));
    assert(!linuxdrv_vm_mapping_info(mapping,&cpu,&length,&mode) && cpu==bar && mode==1);
    assert(!linuxdrv_vm_mapping_put(mapping));
    linuxdrv_pci_iounmap(device,bar);assert(!mapped);assert(linuxdrv_pci_iomap(device,0,0)==bar);
}
int main(void)
{
    struct linuxdrv_pci_dev_spec spec={0};
    assert(!linuxdrv_vm_runtime_init());
    assert(!linuxdrv_pci_set_backend(&pci_backend));
    assert(!linuxdrv_dma_set_backend(&dma_backend));
    model_open((void *)&probe,(void *)&callback,(void *)&remove_device,(void *)&linuxdrv_dma_alloc_attrs);
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_NAME,"VM model");ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_IDS,ids);
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_PROBE,model_module->exec_base);ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_REMOVE,model_module->exec_base+32);
    assert(!linuxdrv_pci_register_driver((void *)driver));
    spec.vendor=0x1234;spec.device=0x5678;spec.native_device=&spec;spec.bars[0]=(struct linuxdrv_pci_bar){0x80000000,8192,0x2200};
    assert(!linuxdrv_pci_probe_device(&spec,&device));dma_device=(char *)device+LDRV_ABI_PCI_DEV_DEVICE;
    assert(dma_cpu);
    basic_mappings();
    assert(!linuxdrv_dma_free_attrs_checked(dma_device,8192,dma_cpu,dma_address,0));
    assert(!linuxdrv_pci_remove_device(device) && removed==1 && !mapped && !reserved && !enabled);
    linuxdrv_pci_unregister_driver((void *)driver);assert(!linuxdrv_pci_driver_count());
    assert(!linuxdrv_dma_set_backend(NULL) && !linuxdrv_pci_set_backend(NULL));
    assert(linuxdrv_vm_owner_count()==1 && !linuxdrv_vm_mapping_count());
    assert(!linuxdrv_vm_provider_get()->prepare_unload(model_module));
    struct linuxdrv_vm_mapping *rejected=NULL;unsigned before=callback_calls;
    assert(linuxdrv_vm_create(mapping_function(),NULL,dma_device,0,4096,3,&rejected)==-16 && !rejected && callback_calls==before);
    assert(!linuxdrv_module_unload(model_module));assert(!linuxdrv_loader_ctx_destroy(model_ctx));
    linuxdrv_vm_provider_get()->syms=original_vm_symbols;linuxdrv_vm_provider_get()->required_machine=original_vm_machine;
    assert(!linuxdrv_vm_owner_count() && !linuxdrv_vm_runtime_fini());
    puts("PASS: transient VMA ranges/permissions/thread binding, six-argument coherent mapping, retired memory, owned UC/WC BARs and cleanup; host model, no native user mapping");return 0;
}
