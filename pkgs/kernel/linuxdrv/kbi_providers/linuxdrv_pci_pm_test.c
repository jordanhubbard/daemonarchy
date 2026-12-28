/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../loader/linuxdrv_test_fixture.h"
#include "../include/linuxdrv_pci.h"
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
struct callback_owner {
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *module;
    struct linuxdrv_symbol symbol;
    struct linuxdrv_kbi_provider provider;
};
static void callback_open(struct callback_owner *o,void *fn)
{
    unsigned char elf[4096];char hash[65];uint16_t machine=linuxdrv_host_elf_machine();
    size_t length=build_synthetic_ko(elf,sizeof(elf),machine,"pm_callbacks","BSD","6.12.6 SMP","pm_hook",NULL);
    struct t_ehdr *e=(void *)elf;struct t_shdr *sections=(void *)(elf+e->e_shoff);
    unsigned char *text=elf+sections[1].sh_offset;struct t_rela *r=(void *)(elf+sections[2].sh_offset);
    memset(text,0,32);
    if(machine==LINUXDRV_EM_X86_64) {
        text[0]=0x50;text[1]=0xe8;text[6]=0x5a;text[7]=0xc3;r->r_offset=2;
    } else {
        uint32_t code[]={0xa9bf7bfd,0x94000000,0xa8c17bfd,0xd65f03c0};memcpy(text,code,sizeof(code));r->r_offset=4;
    }
    memset(o,0,sizeof(*o));o->symbol=(struct linuxdrv_symbol){.name="pm_hook",.addr=(uintptr_t)fn,.is_func=1};
    o->provider=(struct linuxdrv_kbi_provider){.name="PM owner",.syms=&o->symbol,.sym_count=1,.prepare_unload=linuxdrv_pci_provider_get()->prepare_unload};
    o->ctx=linuxdrv_loader_ctx_create(12);assert(o->ctx && !linuxdrv_loader_register_provider(o->ctx,&o->provider));
    linuxdrv_sha256_hex(elf,length,hash);assert(!linuxdrv_loader_allow_sha256(o->ctx,hash));
    assert(!linuxdrv_elf_load_buffer(o->ctx,elf,length,"",0,&o->module));
}
static struct linuxdrv_pci_dev *devices[3];
static const unsigned functions[]={0,1,3};
static char events[256];static unsigned used,removes;
static int prepare_error=-1,suspend_error=-1,resume_error=-1,prepare_value;
static unsigned block_prepare,prepare_entered,prepare_release;
static unsigned number(const void *image)
{
    unsigned i;for(i=0;i<3;i++)if((const char *)devices[i]+LDRV_ABI_PCI_DEV_DEVICE==image)return functions[i];
    assert(0);return 99;
}
static void event(char phase,unsigned n)
{ assert(used+2<sizeof(events));events[used++]=phase;events[used++]=(char)('0'+n);events[used]=0; }
static int probe(void *device,const void *id) { assert(device && id);return 0; }
static void remove_device(void *device) { assert(device);removes++; }
static int prepare(void *image)
{
    unsigned n=number(image);assert(linuxdrv_pci_pm_active());event('P',n);
    assert(linuxdrv_pci_pm_prepare_all()==-16 && linuxdrv_pci_pm_complete_all()==-16);
    if(__atomic_load_n(&block_prepare,__ATOMIC_ACQUIRE)) {
        __atomic_store_n(&prepare_entered,1,__ATOMIC_RELEASE);
        while(!__atomic_load_n(&prepare_release,__ATOMIC_ACQUIRE))sched_yield();
    }
    return prepare_error==(int)n ? -5 : prepare_value;
}
static void complete(void *image)
{ event('C',number(image));assert(linuxdrv_pci_pm_active() && linuxdrv_pci_pm_complete_all()==-16); }
static int suspend_device(void *image)
{ unsigned n=number(image);event('S',n);assert(linuxdrv_pci_pm_active());return suspend_error==(int)n ? -5 : 0; }
static int resume_device(void *image)
{ unsigned n=number(image);event('R',n);return resume_error==(int)n ? -5 : 0; }
static const struct linuxdrv_pci_backend backend={.abi_version=LINUXDRV_PCI_BACKEND_ABI_VERSION,.struct_size=sizeof(backend)};
static unsigned char driver[LDRV_ABI_PCI_DRIVER_SIZE];
static void probe_all(void)
{
    unsigned index,order[]={2,0,1};
    for(index=0;index<3;index++) {
        unsigned i=order[index];struct linuxdrv_pci_dev_spec s={.bus=1,.slot=4,.function=functions[i],.vendor=0x1234,.device=0x5678};
        assert(!linuxdrv_pci_probe_device(&s,&devices[i]));
    }
}
static void remove_all(void)
{ unsigned i;for(i=0;i<3;i++) { assert(!linuxdrv_pci_remove_device(devices[i]));devices[i]=NULL; } }
static void reset_events(void) { used=0;events[0]=0; }
static void expect(const char *value) { if(strcmp(events,value))fprintf(stderr,"events got=%s expected=%s\n",events,value);assert(!strcmp(events,value)); }
static void success_cycle(void)
{
    assert(!linuxdrv_pci_pm_prepare_all());expect("P0P1P3");
    assert(linuxdrv_pci_pm_prepare_all()==-16 && linuxdrv_pci_remove_device(devices[0])==-16);
    assert(!linuxdrv_pci_pm_suspend(devices[2]) && !linuxdrv_pci_pm_suspend(devices[1]) && !linuxdrv_pci_pm_suspend(devices[0]));
    assert(linuxdrv_pci_pm_complete_all()==-16 && linuxdrv_pci_pm_active());
    assert(!linuxdrv_pci_pm_resume(devices[0]) && !linuxdrv_pci_pm_resume(devices[1]) && !linuxdrv_pci_pm_resume(devices[2]));
    assert(!linuxdrv_pci_pm_complete_all() && !linuxdrv_pci_pm_active());
    expect("P0P1P3S3S1S0R0R1R3C3C1C0");
}
static void *transition(void *argument)
{ (void)argument;success_cycle();return NULL; }
int main(void)
{
    struct callback_owner o[6];unsigned i;pthread_t thread;void *pm[23]={0};
    struct linuxdrv_pci_id ids[]={{0x1234,0x5678,UINT32_MAX,UINT32_MAX,0,0,0},{0}};
    void *callbacks[]={(void *)probe,(void *)remove_device,(void *)prepare,(void *)complete,(void *)suspend_device,(void *)resume_device};
    for(i=0;i<6;i++)callback_open(&o[i],callbacks[i]);
    assert(!linuxdrv_pci_set_backend(&backend));
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_IDS,ids);ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_PROBE,o[0].module->exec_base);
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_REMOVE,o[1].module->exec_base);ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_PM,pm);
    for(i=0;i<4;i++)pm[i]=o[i+2].module->exec_base;
    ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_LEGACY_SUSPEND,o[4].module->exec_base);
    assert(linuxdrv_pci_register_driver((void *)driver)==-95);ldrv_wp(driver,LDRV_ABI_PCI_DRIVER_LEGACY_SUSPEND,NULL);
    for(i=4;i<23;i++) { pm[i]=pm[0];assert(linuxdrv_pci_register_driver((void *)driver)==-95);pm[i]=NULL; }
    pm[3]=(void *)1;assert(linuxdrv_pci_register_driver((void *)driver)==LINUXDRV_ERR_NOENT);pm[3]=o[5].module->exec_base;
    assert(!linuxdrv_pci_register_driver((void *)driver));probe_all();
    /* Descriptors may change, but the retained callback identity must not. */
    memset(pm,0,sizeof(pm));reset_events();success_cycle();
    reset_events();prepare_value=1;success_cycle();prepare_value=0;
    reset_events();assert(!linuxdrv_pci_pm_prepare_all());assert(!linuxdrv_pci_pm_complete_all());expect("P0P1P3C3C1C0");
    reset_events();prepare_error=1;assert(linuxdrv_pci_pm_prepare_all()==-5 && !linuxdrv_pci_pm_active());expect("P0P1C0");prepare_error=-1;
    reset_events();suspend_error=1;assert(!linuxdrv_pci_pm_prepare_all());
    assert(!linuxdrv_pci_pm_suspend(devices[2]) && linuxdrv_pci_pm_suspend(devices[1])==-5);
    assert(!linuxdrv_pci_pm_resume(devices[2]) && linuxdrv_pci_pm_complete_all()==-5);
    expect("P0P1P3S3S1R3C3C1C0");suspend_error=-1;
    reset_events();resume_error=0;assert(!linuxdrv_pci_pm_prepare_all());
    for(i=3;i>0;i--)assert(!linuxdrv_pci_pm_suspend(devices[i-1]));
    assert(linuxdrv_pci_pm_resume(devices[0])==-5 && !linuxdrv_pci_pm_resume(devices[1]) && !linuxdrv_pci_pm_resume(devices[2]));
    assert(linuxdrv_pci_pm_complete_all()==-5);expect("P0P1P3S3S1S0R0R1R3C3C1C0");
    assert(linuxdrv_pci_pm_prepare_all()==-16);resume_error=-1;remove_all();probe_all();
    reset_events();__atomic_store_n(&block_prepare,1,__ATOMIC_RELEASE);
    assert(!pthread_create(&thread,NULL,transition,NULL));
    while(!__atomic_load_n(&prepare_entered,__ATOMIC_ACQUIRE))sched_yield();
    assert(linuxdrv_pci_remove_device(devices[0])==-16 && linuxdrv_pci_pm_suspend(devices[0])==-16 && linuxdrv_pci_pm_complete_all()==-16);
    assert(linuxdrv_module_unload(o[3].module)==LINUXDRV_ERR_BUSY); /* Only complete callback belongs to this ELF. */
    assert(o[3].module->state==LINUXDRV_MOD_RELOCATED && linuxdrv_pci_driver_count()==1);
    __atomic_store_n(&prepare_release,1,__ATOMIC_RELEASE);assert(!pthread_join(thread,NULL));
    assert(!linuxdrv_module_unload(o[3].module));o[3].module=NULL;
    assert(!linuxdrv_pci_driver_count() && !linuxdrv_pci_device_count() && removes==6);
    for(i=0;i<6;i++) {
        if(o[i].module)assert(!linuxdrv_module_unload(o[i].module));
        assert(!linuxdrv_loader_ctx_destroy(o[i].ctx));
    }
    assert(!linuxdrv_pci_set_backend(NULL) && !linuxdrv_pci_pm_complete_all());
    puts("PASS: measured PCI PM callbacks/leases, prepare-before-suspend phases, positive prepare, abort/unwind, resume failure and concurrent unload/removal refusal");
    return 0;
}
