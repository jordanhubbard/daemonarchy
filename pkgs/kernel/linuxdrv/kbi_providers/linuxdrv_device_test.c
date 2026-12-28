/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_pci.h"
#include "../include/linuxdrv_alsa.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
static unsigned publications,withdrawals,pciputs,pcilookups;
static int publish_error,withdraw_error,init_error;
static int class_publish(const struct linuxdrv_class_info *info,void **out)
{ assert(info->id && info->name);*out=(void *)info->image;return 0; }
static int class_withdraw(void *cookie) { assert(cookie);return 0; }
static const struct linuxdrv_namespace_backend classes={1,sizeof(classes),class_publish,class_withdraw};
static int publish(const struct linuxdrv_device_info *info,void **out)
{
    struct linuxdrv_device_info snapshot;
    assert(info->id && info->class_id && info->name && info->image);
    assert(!linuxdrv_device_info(info->image,&snapshot) && snapshot.id==info->id);
    if(publish_error)return publish_error;
    publications++;*out=(void *)info->image;return 0;
}
static int withdraw(void *cookie)
{
    assert(cookie && publications>withdrawals);
    if(withdraw_error)return withdraw_error;
    withdrawals++;return 0;
}
static const struct linuxdrv_device_backend model={1,sizeof(model),publish,withdraw};
static void *ptr(const void *image,unsigned offset)
{ void *v;memcpy(&v,(const char *)image+offset,sizeof(v));return v; }
static void basic(void)
{
    void *c=linuxdrv_class_create("anchors"),*d,*child,*replacement;
    struct linuxdrv_device_info info;unsigned value=42;char large[300];
    assert((intptr_t)c>0);
    assert((intptr_t)linuxdrv_device_create(NULL,NULL,1,NULL,"bad")==-19);
    assert((intptr_t)linuxdrv_device_create(c,NULL,1,NULL,"")==-22);
    assert((intptr_t)linuxdrv_device_create(c,NULL,1,NULL,"%p",c)==-22);
    memset(large,'a',sizeof(large)-1);large[sizeof(large)-1]=0;
    assert((intptr_t)linuxdrv_device_create(c,NULL,1,NULL,"%s",large)==-36);
    assert((intptr_t)linuxdrv_device_create(c,NULL,1,NULL,"..")==-22);
    d=linuxdrv_device_create(c,NULL,254U<<20,&value,"anchor/%u",3U);assert((intptr_t)d>0);
    assert(!linuxdrv_device_info(d,&info) && !strcmp(info.name,"anchor!3"));
    assert(ptr(d,LDRV_ABI_DEVICE_CLASS)==c && ptr(d,LDRV_ABI_DEVICE_DRIVER_DATA)==&value);
    assert(ptr(d,LDRV_ABI_DEVICE_KOBJECT_NAME)==info.name && !ptr(d,LDRV_ABI_DEVICE_INIT_NAME));
    assert(!memcmp((char *)d+LDRV_ABI_DEVICE_DEVT,&info.number,sizeof(info.number)));
    assert((intptr_t)linuxdrv_device_create(c,NULL,0,NULL,"anchor!3")==-17);
    assert((intptr_t)linuxdrv_device_create(c,NULL,254U<<20,NULL,"duplicate number")==-17);
    assert((intptr_t)linuxdrv_device_create(c,(void *)0xdead,0,NULL,"bad parent")==-19);
    child=linuxdrv_device_create(c,d,0,NULL,"child");assert((intptr_t)child>0);
    assert(!linuxdrv_device_info(child,&info) && info.parent_id && !info.parent_external);
    assert(ptr(child,LDRV_ABI_DEVICE_PARENT)==d);
    assert(linuxdrv_device_parent_get(child)==d);linuxdrv_put_device(d);
    assert(!linuxdrv_device_parent_get(d) && !linuxdrv_device_parent_get((void *)0xdead));
    { /* Foreign writes cannot redirect the authoritative parent chain. */
        void *bad=(void *)0xdead;
        memcpy((char *)child+LDRV_ABI_DEVICE_PARENT,&bad,sizeof(bad));
        assert(linuxdrv_device_parent_get(child)==d);linuxdrv_put_device(d);
    }
    assert(linuxdrv_get_device(d)==d);
    withdraw_error=-16;assert(linuxdrv_device_destroy_checked(c,254U<<20)==-16);
    assert(linuxdrv_device_count()==2);withdraw_error=0;
    linuxdrv_device_destroy(c,254U<<20);assert(linuxdrv_device_count()==2);
    assert(!linuxdrv_device_parent_get(d));
    assert((intptr_t)linuxdrv_device_create(c,d,0,NULL,"removed parent")==-19);
    linuxdrv_put_device(d);assert(linuxdrv_device_count()==2);
    linuxdrv_device_destroy(c,0);assert(!linuxdrv_device_count());
    linuxdrv_device_destroy(c,0);linuxdrv_put_device(NULL);assert(!linuxdrv_get_device(NULL));
    publish_error=-5;assert((intptr_t)linuxdrv_device_create(c,NULL,0,NULL,"rollback")==-5);
    publish_error=0;assert(!linuxdrv_device_count());
    d=linuxdrv_device_create(c,NULL,0,NULL,"retained");assert((intptr_t)d>0);
    assert(linuxdrv_get_device(d)==d);linuxdrv_device_destroy(c,0);
    linuxdrv_class_destroy(c);assert(linuxdrv_namespace_classes()==1);
    assert((intptr_t)linuxdrv_device_create(c,NULL,0,NULL,"retired class")==-19);
    replacement=linuxdrv_class_create("anchors");assert((intptr_t)replacement>0);
    assert(!strcmp(*(const char *const *)c,"anchors"));
    linuxdrv_put_device(d);assert(linuxdrv_namespace_classes()==1);
    linuxdrv_class_destroy(replacement);assert(linuxdrv_namespace_quiescent());
}
static int lookup(uint32_t domain,uint8_t bus,uint8_t slot,uint8_t function,struct linuxdrv_pci_dev_spec *out)
{
    if(domain || bus!=3 || slot!=4 || function!=1)return -19;
    *out=(struct linuxdrv_pci_dev_spec){.bus=3,.slot=4,.function=1,.vendor=0x1234,.device=0x5678,.native_device=(void *)0x1234};
    pcilookups++;return 0;
}
static void pci_put(void *native) { assert(native==(void *)0x1234);pciputs++; }
static const struct linuxdrv_pci_backend pci={.abi_version=LINUXDRV_PCI_BACKEND_ABI_VERSION,.struct_size=sizeof(pci),.lookup=lookup,.put=pci_put};
static void *expected_pcm_parent;
static unsigned pcm_published;
static int pcm_publish(void *card,void *parent)
{ assert(parent==expected_pcm_parent && linuxdrv_alsa_card_stream_count(card)==1);pcm_published++;return 0; }
static int pcm_unpublish(void *card) { assert(card && pcm_published);pcm_published--;return 0; }
static void pcm_period(struct linuxdrv_alsa_stream *s,void *cookie) { (void)s;(void)cookie; }
static void pcm_fault(struct linuxdrv_alsa_stream *s,void *cookie,unsigned event) { (void)s;(void)cookie;(void)event; }
static void pcm_jack(struct linuxdrv_alsa_jack *j,void *cookie) { (void)j;(void)cookie; }
static int pcm_hook(int value) { assert(value==42);return 0; }
static void pci_parent(void)
{
    void *c,*d,*image,*child,*card,*pcm,*ops[9]={0};unsigned i;
    struct linuxdrv_pci_dev *p;struct linuxdrv_device_info info;
    uint8_t elf[4096];char digest[65];struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *module;
    struct linuxdrv_symbol symbol={.name="pcm_parent_hook",.addr=(uintptr_t)(void *)&pcm_hook,.is_func=1};
    struct linuxdrv_kbi_provider provider={.name="PCM parent test",.syms=&symbol,.sym_count=1};
    struct linuxdrv_alsa_backend audio={LINUXDRV_ALSA_BACKEND_ABI_VERSION,sizeof(audio),pcm_publish,pcm_unpublish,pcm_period,pcm_fault,pcm_jack};
    size_t length=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"pcm_parent","BSD","6.12.6 SMP","pcm_parent_hook",NULL);
    assert(!linuxdrv_pci_set_backend(&pci));
    assert(!linuxdrv_device_set_external_ops(linuxdrv_pci_device_ops()));
    p=linuxdrv_pci_get_domain_bus_and_slot(0,3,(4U<<3)|1U);assert(p);
    image=(char *)p+LDRV_ABI_PCI_DEV_DEVICE;
    assert(!linuxdrv_get_device(p)); /* PCI struct is not its embedded device. */
    assert(linuxdrv_get_device(image)==image);
    assert(linuxdrv_device_set_external_ops(NULL)==-16);
    linuxdrv_put_device(image);
    c=linuxdrv_class_create("pci child");assert((intptr_t)c>0);
    d=linuxdrv_device_create(c,image,0,NULL,"pci child");assert((intptr_t)d>0);
    assert(linuxdrv_device_parent_get(d)==image);linuxdrv_put_device(image);
    assert(!linuxdrv_device_info(d,&info) && info.parent_external && !info.parent_id);
    /* The real T2 driver passes a class anchor to snd_card_new, not pci_dev.
     * Follow two authoritative parent edges and publish under canonical PCI. */
    child=linuxdrv_device_create(c,d,1,NULL,"audio child");assert((intptr_t)child>0);
    assert(!linuxdrv_alsa_set_backend(&audio));expected_pcm_parent=p;
    ctx=linuxdrv_loader_ctx_create(12);assert(ctx);
    assert(!linuxdrv_loader_register_provider(ctx,&provider));linuxdrv_sha256_hex(elf,length,digest);
    assert(!linuxdrv_loader_allow_sha256(ctx,digest));assert(!linuxdrv_elf_load_buffer(ctx,elf,length,"",0,&module));
    for(i=0;i<9;i++)if(i!=2 && i!=7)ops[i]=module->exec_base;
    assert(!linuxdrv_snd_card_new(child,-1,"nested parent",NULL,0,&card));
    assert(!linuxdrv_snd_pcm_new(card,"nested PCM",0,1,0,&pcm));
    linuxdrv_snd_pcm_set_ops(pcm,0,ops);
    assert(!linuxdrv_snd_card_register(card) && pcm_published==1);
    linuxdrv_pci_dev_put(p);assert(!pciputs && linuxdrv_pci_set_backend(NULL)==-16);
    assert(linuxdrv_device_set_external_ops(NULL)==-16);
    linuxdrv_device_destroy(c,1);linuxdrv_device_destroy(c,0);linuxdrv_class_destroy(c);
    assert(!pciputs && linuxdrv_pci_set_backend(NULL)==-16);
    assert(!linuxdrv_snd_card_free(card) && !pcm_published);
    assert(!linuxdrv_alsa_reset_runtime());
    assert(!linuxdrv_module_unload(module) && !linuxdrv_loader_ctx_destroy(ctx));
    assert(pcilookups==1 && pciputs==1 && !linuxdrv_pci_device_count());
    assert(!linuxdrv_device_set_external_ops(NULL));assert(!linuxdrv_pci_set_backend(NULL));
}
static void *references(void *d)
{ unsigned i;for(i=0;i<10000;i++) { assert(linuxdrv_get_device(d)==d);linuxdrv_put_device(d); }return NULL; }
static void concurrent(void)
{
    pthread_t threads[8];unsigned i;void *c=linuxdrv_class_create("parallel"),*d;
    assert((intptr_t)c>0);d=linuxdrv_device_create(c,NULL,0,NULL,"parallel");assert((intptr_t)d>0);
    assert(linuxdrv_get_device(d)==d);
    for(i=0;i<8;i++)assert(!pthread_create(&threads[i],NULL,references,d));
    linuxdrv_device_destroy(c,0);linuxdrv_class_destroy(c);
    for(i=0;i<8;i++)assert(!pthread_join(threads[i],NULL));
    assert(linuxdrv_device_count()==1 && linuxdrv_namespace_classes()==1);
    linuxdrv_put_device(d);
}
static unsigned char external_anchor;
static int external_entered,external_release;
static void *blocked_get(const void *image)
{
    if(image!=&external_anchor)return NULL;
    __atomic_store_n(&external_entered,1,__ATOMIC_RELEASE);
    while(!__atomic_load_n(&external_release,__ATOMIC_ACQUIRE))sched_yield();
    return &external_anchor;
}
static int blocked_put(const void *image) { return image==&external_anchor ? 0 : -2; }
static const struct linuxdrv_device_external_ops blocked_ops={2,sizeof(blocked_ops),blocked_get,blocked_put,NULL,NULL};
static void *external_lookup(void *argument) { return linuxdrv_get_device(argument); }
static void external_withdrawal(void)
{
    pthread_t thread;void *result=NULL;
    assert(!linuxdrv_device_set_external_ops(&blocked_ops));
    assert(!pthread_create(&thread,NULL,external_lookup,&external_anchor));
    while(!__atomic_load_n(&external_entered,__ATOMIC_ACQUIRE))sched_yield();
    /* No completed reference yet: the callback itself must protect its KLD. */
    assert(linuxdrv_device_set_external_ops(NULL)==-16);
    __atomic_store_n(&external_release,1,__ATOMIC_RELEASE);
    assert(!pthread_join(thread,&result) && result==&external_anchor);
    assert(linuxdrv_device_set_external_ops(NULL)==-16);
    linuxdrv_put_device(result);assert(!linuxdrv_device_set_external_ops(NULL));
}
static int anchor(int value) { assert(value==42);return init_error; }
static void module_owner(void)
{
    unsigned char elf[4096];char hash[65];unsigned failure;
    const struct linuxdrv_symbol symbol={.name="anchor",.addr=(uintptr_t)(void *)anchor,.is_func=1};
    for(failure=0;failure<2;failure++) {
        struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
        struct linuxdrv_loaded_module *m=NULL;void *c,*d;int data=42;
        size_t length=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"device_owner","BSD","6.12.6 SMP","anchor",NULL);
        assert(ctx && !linuxdrv_loader_register_symbols(ctx,&symbol,1));
        linuxdrv_sha256_hex(elf,length,hash);assert(!linuxdrv_loader_allow_sha256(ctx,hash));
        assert(!linuxdrv_elf_load_buffer(ctx,elf,length,"",0,&m));
        c=linuxdrv_namespace_class_for((void *)(uintptr_t)m->init_fn,"module class");assert((intptr_t)c>0);
        d=linuxdrv_device_create_for((void *)(uintptr_t)m->init_fn,c,NULL,0,&data,"module device");assert((intptr_t)d>0);
        assert(linuxdrv_get_device(d)==d && linuxdrv_device_owner_count()==1);
        init_error=failure ? -5 : 0;assert(linuxdrv_module_init_run(m)==init_error);
        assert(!linuxdrv_module_unload(m));
        assert(!linuxdrv_device_owner_count() && !linuxdrv_namespace_owners());
        assert(linuxdrv_device_count()==1 && linuxdrv_namespace_classes()==1);
        assert(!ptr(d,LDRV_ABI_DEVICE_DRIVER_DATA));
        assert(!strcmp(ptr(d,LDRV_ABI_DEVICE_KOBJECT_NAME),"module device"));
        assert(!strcmp(*(const char *const *)c,"module class"));
        linuxdrv_put_device(d);assert(linuxdrv_device_quiescent() && linuxdrv_namespace_quiescent());
        assert(!linuxdrv_loader_ctx_destroy(ctx));
    }
}
int main(void)
{
    assert(!linuxdrv_sync_runtime_init());
    assert(!linuxdrv_namespace_init() && !linuxdrv_namespace_set_backend(&classes));
    assert(!linuxdrv_device_init() && !linuxdrv_device_set_backend(&model));
    basic();pci_parent();concurrent();external_withdrawal();module_owner();
    assert(publications==withdrawals && linuxdrv_device_quiescent());
    assert(!linuxdrv_device_set_backend(NULL));
    { void *c=linuxdrv_class_create("absent");assert((intptr_t)c>0);
      assert((intptr_t)linuxdrv_device_create(c,NULL,0,NULL,"absent")==-38);linuxdrv_class_destroy(c); }
    assert(!linuxdrv_device_fini() && !linuxdrv_namespace_fini());
    assert(linuxdrv_sync_quiescent());
    puts("PASS: real device images/publication, retained class/parent lifetime, PCI canonical parent holds, rollback, concurrency and module-exit/failed-init cleanup");
    return 0;
}
