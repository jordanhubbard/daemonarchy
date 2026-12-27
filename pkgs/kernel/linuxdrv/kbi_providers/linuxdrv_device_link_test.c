/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <pthread.h>
#include <stdlib.h>
static _Alignas(8) unsigned char images[3][LDRV_ABI_DEVICE_SIZE];
static unsigned references[3],adds,dels,active;
static int add_error,init_error,blocked,entered,release_hook,power_done;
static pthread_mutex_t hook_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t hook_condition=PTHREAD_COND_INITIALIZER;
struct edge {const void *consumer,*supplier;unsigned flags;};
static void *get(const void *image)
{ unsigned i;for(i=0;i<3;i++)if(image==images[i]) { references[i]++;return images[i]; }return NULL; }
static int put(const void *image)
{ unsigned i;for(i=0;i<3;i++)if(image==images[i]) { assert(references[i]);references[i]--;return 0; }return -2; }
static int add(const void *c,const void *s,unsigned flags,void **out)
{
    struct edge *e;*out=NULL;
    pthread_mutex_lock(&hook_lock);
    if(blocked) { entered=1;pthread_cond_broadcast(&hook_condition);while(!release_hook)pthread_cond_wait(&hook_condition,&hook_lock); }
    pthread_mutex_unlock(&hook_lock);
    if(add_error)return add_error;
    e=calloc(1,sizeof(*e));assert(e);*e=(struct edge){c,s,flags};*out=e;adds++;active++;return 0;
}
static int del(void *cookie)
{ struct edge *e=cookie;assert(e && active);active--;dels++;free(e);return 0; }
static const struct linuxdrv_device_external_ops external={2,sizeof(external),get,put,add,del};
static int class_publish(const struct linuxdrv_class_info *info,void **out) { *out=(void *)info->image;return 0; }
static int withdraw(void *p) { assert(p);return 0; }
static int device_publish(const struct linuxdrv_device_info *info,void **out) { *out=(void *)info->image;return 0; }
static const struct linuxdrv_namespace_backend class_backend={1,sizeof(class_backend),class_publish,withdraw};
static const struct linuxdrv_device_backend device_backend={1,sizeof(device_backend),device_publish,withdraw};
static void empty(void)
{
    unsigned i;linuxdrv_device_drain();assert(!active && adds==dels && !linuxdrv_device_link_count());
    for(i=0;i<3;i++)assert(!references[i]);
}
static void basic(void)
{
    void *l,*managed;unsigned before=adds;
    assert(!linuxdrv_device_link_add(NULL,images[1],1));
    assert(!linuxdrv_device_link_add(images[0],images[0],1));
    assert(!linuxdrv_device_link_add(images[0],images[1],8));
    assert(!linuxdrv_device_link_add(images[0],images[1],3));
    add_error=-12;assert(!linuxdrv_device_link_add(images[0],images[1],1));add_error=0;empty();
    l=linuxdrv_device_link_add(images[0],images[1],1);assert(l && adds==before+1);
    assert(linuxdrv_device_link_add(images[0],images[1],5)==l && adds==before+1);
    assert(references[0]==1 && references[1]==1);
    assert(linuxdrv_device_set_external_ops(NULL)==-16);
    assert(!linuxdrv_device_power_begin());
    assert(!linuxdrv_device_link_add(images[1],images[2],6));
    assert(linuxdrv_device_link_del_checked(l)==-16 && linuxdrv_device_links_purge(images[0])==-16);
    assert(linuxdrv_device_power_begin()==-16);linuxdrv_device_power_end();
    assert(!linuxdrv_device_link_del_checked(l) && active==1);
    managed=linuxdrv_device_link_add(images[0],images[1],6);assert(managed==l && active==2);
    assert(linuxdrv_device_link_add(images[0],images[1],6)==l && active==2);
    assert(!linuxdrv_device_link_del_checked(l) && active==1);
    assert(linuxdrv_device_link_del_checked(l)==-22);
    assert(!linuxdrv_device_links_purge(images[0]));empty();
    assert(linuxdrv_device_link_del_checked(l)==-2);
    l=linuxdrv_device_link_add(images[0],images[1],1);assert(l);
    managed=linuxdrv_device_link_add(images[1],images[2],6);assert(managed);
    assert(!linuxdrv_device_link_add(images[2],images[0],1));
    assert(!linuxdrv_device_links_purge(images[1]));empty();
}
static void class_consumer(void)
{
    unsigned before=adds;void *c=linuxdrv_class_create("client"),*dev,*l;
    assert((intptr_t)c>0);dev=linuxdrv_device_create(c,images[0],0,NULL,"client");assert((intptr_t)dev>0);
    assert(!linuxdrv_device_link_add(images[0],dev,1));
    assert(!linuxdrv_device_link_add(dev,images[1],1));
    l=linuxdrv_device_link_add(dev,images[1],6);assert(l && adds==before && linuxdrv_device_link_count()==1);
    assert(linuxdrv_get_device(dev)==dev);
    assert(!linuxdrv_device_power_begin());
    assert(linuxdrv_device_destroy_checked(c,0)==-16);
    linuxdrv_device_power_end();linuxdrv_device_destroy(c,0);
    assert(!linuxdrv_device_link_count() && linuxdrv_device_count()==1);
    linuxdrv_class_destroy(c);linuxdrv_put_device(dev);empty();
    assert(!linuxdrv_device_count() && linuxdrv_namespace_quiescent());
}
static void *race(void *anchor)
{
    unsigned i;for(i=0;i<3000;i++) {
        void *l=linuxdrv_device_link_add(images[0],images[1],1);
        assert(l==anchor && !linuxdrv_device_link_del_checked(l));
    }return NULL;
}
static void concurrency(void)
{
    pthread_t threads[4];unsigned i;void *l=linuxdrv_device_link_add(images[0],images[1],1);assert(l);
    for(i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,race,l));
    for(i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    assert(active==1 && !linuxdrv_device_link_del_checked(l));empty();
}
static void *slow_add(void *unused)
{ (void)unused;return linuxdrv_device_link_add(images[0],images[1],1); }
static void *freeze(void *unused)
{ (void)unused;assert(!linuxdrv_device_power_begin());__atomic_store_n(&power_done,1,__ATOMIC_RELEASE);return NULL; }
static void serialized(void)
{
    pthread_t creator,power;void *l;
    blocked=1;entered=release_hook=power_done=0;
    assert(!pthread_create(&creator,NULL,slow_add,NULL));
    pthread_mutex_lock(&hook_lock);while(!entered)pthread_cond_wait(&hook_condition,&hook_lock);pthread_mutex_unlock(&hook_lock);
    assert(linuxdrv_device_set_external_ops(NULL)==-16);
    assert(!pthread_create(&power,NULL,freeze,NULL));
    assert(!__atomic_load_n(&power_done,__ATOMIC_ACQUIRE));
    pthread_mutex_lock(&hook_lock);release_hook=1;pthread_cond_broadcast(&hook_condition);pthread_mutex_unlock(&hook_lock);
    assert(!pthread_join(creator,&l) && l && !pthread_join(power,NULL));
    assert(__atomic_load_n(&power_done,__ATOMIC_ACQUIRE) && linuxdrv_device_link_del_checked(l)==-16);
    linuxdrv_device_power_end();blocked=0;assert(!linuxdrv_device_link_del_checked(l));empty();
}
static int anchor(int value) { assert(value==42);return init_error; }
static void owned(void)
{
    unsigned char elf[4096];char digest[65];unsigned failure;
    struct linuxdrv_symbol symbol={.name="anchor",.addr=(uintptr_t)(void *)anchor,.is_func=1};
    struct linuxdrv_kbi_provider provider={.name="link-owner",.syms=&symbol,.sym_count=1,.prepare_unload=linuxdrv_device_prepare_unload};
    for(failure=0;failure<2;failure++) {
        struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);struct linuxdrv_loaded_module *m=NULL;
        size_t n=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"link_owner","GPL","6.12.6 SMP","anchor",NULL);
        assert(ctx && !linuxdrv_loader_register_provider(ctx,&provider));
        linuxdrv_sha256_hex(elf,n,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
        assert(!linuxdrv_elf_load_buffer(ctx,elf,n,"",0,&m));
        assert(linuxdrv_device_link_add_for((void *)(uintptr_t)m->init_fn,images[0],images[1],1));
        init_error=failure ? -5 : 0;assert(linuxdrv_module_init_run(m)==init_error);
        if(!failure) {
            assert(!linuxdrv_device_power_begin());assert(linuxdrv_module_unload(m)==-16 && m->state==LINUXDRV_MOD_LIVE);linuxdrv_device_power_end();
            assert(!linuxdrv_device_prepare_unload(m));assert(linuxdrv_device_power_begin()==-16);
            assert(!linuxdrv_device_link_add_for((void *)(uintptr_t)m->init_fn,images[1],images[2],1));
            m->exit_fn=0;
        } else m->exit_fn=(void (*)(void))(uintptr_t)1; /* A failed initializer must never call this. */
        assert(!linuxdrv_module_unload(m) && !linuxdrv_device_owner_count());empty();
        assert(!linuxdrv_loader_ctx_destroy(ctx));
    }
}
int main(void)
{
    assert(!linuxdrv_namespace_init() && !linuxdrv_namespace_set_backend(&class_backend));
    assert(!linuxdrv_device_init() && !linuxdrv_device_set_backend(&device_backend));
    assert(!linuxdrv_device_set_external_ops(&external));
    basic();class_consumer();concurrency();serialized();owned();empty();
    assert(!linuxdrv_device_set_external_ops(NULL));
    assert(linuxdrv_device_quiescent() && !linuxdrv_device_fini() && !linuxdrv_namespace_fini());
    puts("PASS: opaque coalesced stateless/managed links, native hooks, canonical references, dormant class clients, cycles, power freeze, concurrent lifetime and owner/failed-init cleanup");
    return 0;
}
