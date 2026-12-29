/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_namespace.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static unsigned published,withdrawn;
static int publish_error,withdraw_error,init_error;
static int publish(const struct linuxdrv_class_info *info,void **cookie)
{
    assert(linuxdrv_namespace_classes()>0 && info->name && info->image && info->id);
    assert(!strcmp(*(const char *const *)info->image,info->name));
    if(publish_error)return publish_error;
    *cookie=(void *)info->image;published++;return 0;
}
static int withdraw(void *cookie)
{
    assert(cookie && linuxdrv_namespace_classes()>0);
    if(withdraw_error)return withdraw_error;
    assert(published>withdrawn);withdrawn++;return 0;
}
static const struct linuxdrv_namespace_backend model={1,sizeof(model),publish,withdraw};
static void reset(void)
{
    assert(linuxdrv_namespace_quiescent());
    assert(linuxdrv_namespace_fini()==0 && linuxdrv_namespace_init()==0);
    assert(!linuxdrv_namespace_set_backend(&model));published=withdrawn=0;
}
static void ranges(void)
{
    uint32_t ranges[149],value=0x12345678;unsigned i,j;
    assert(linuxdrv_alloc_chrdev_region(NULL,0,1,"x")==-22);
    assert(linuxdrv_alloc_chrdev_region(&value,1U<<20,1,"x")==-22 && value==0x12345678);
    assert(linuxdrv_alloc_chrdev_region(&value,1,1U<<20,"x")==-22 && value==0x12345678);
    assert(linuxdrv_alloc_chrdev_region(&value,0,0,"x")==-22);
    for(i=0;i<149;i++) {
        assert(!linuxdrv_alloc_chrdev_region(&ranges[i],i,1,"range"));
        assert((ranges[i]&((1U<<20)-1))==i);
        assert((ranges[i]>>20)==(i<21 ? 254-i : 511-(i-21)));
        for(j=0;j<i;j++)assert((ranges[j]>>20)!=(ranges[i]>>20));
    }
    assert(linuxdrv_namespace_regions()==149 && linuxdrv_namespace_fini()==-16);
    assert(linuxdrv_alloc_chrdev_region(&value,0,1,"full")==-16 && value==0x12345678);
    linuxdrv_unregister_chrdev_region(ranges[10],2);assert(linuxdrv_namespace_regions()==149);
    linuxdrv_unregister_chrdev_region(ranges[10],1);
    /* Linux's first dynamic range tests its hash bucket, so major 499
     * keeps the freed major 244 unavailable until both aliases are free. */
    assert(linuxdrv_alloc_chrdev_region(&value,10,1,"aliased")==-16);
    linuxdrv_unregister_chrdev_region(ranges[33],1);
    assert(!linuxdrv_alloc_chrdev_region(&value,10,1,"reuse") && value==ranges[10]);
    assert(!linuxdrv_alloc_chrdev_region(&value,33,1,"extended reuse") && value==ranges[33]);
    assert(linuxdrv_namespace_unregister_checked(UINT32_MAX,2)==-22);
    for(i=0;i<149;i++)linuxdrv_unregister_chrdev_region(ranges[i],1);
    assert(!linuxdrv_namespace_regions());
    assert(!linuxdrv_alloc_chrdev_region(&value,(1U<<20)-1,1,"last minor"));
    linuxdrv_unregister_chrdev_region(value,1);
}
static void class_cases(void)
{
    char long_name[257],mutable_name[]="copied name";void *a,*b;
    assert((intptr_t)linuxdrv_class_create(NULL)==-22 && (intptr_t)linuxdrv_class_create("")==-22);
    memset(long_name,'z',sizeof(long_name));long_name[256]=0;
    assert((intptr_t)linuxdrv_class_create(long_name)==-36);
    a=linuxdrv_class_create(mutable_name);assert((intptr_t)a>0);
    mutable_name[0]='X';assert(!strcmp(*(const char *const *)a,"copied name"));
    assert((intptr_t)linuxdrv_class_create("copied name")==-17);
    b=linuxdrv_class_create("slash/name");assert((intptr_t)b>0);
    assert((intptr_t)linuxdrv_class_create("slash!name")==-17);
    assert(linuxdrv_namespace_set_backend(NULL)==-16 && linuxdrv_namespace_classes()==2);
    withdraw_error=-16;assert(linuxdrv_namespace_destroy_checked(a)==-16);
    assert(linuxdrv_namespace_classes()==2 && published-withdrawn==2);
    withdraw_error=0;linuxdrv_class_destroy(a);linuxdrv_class_destroy(b);
    assert(linuxdrv_namespace_destroy_checked(a)==-22);
    linuxdrv_class_destroy(NULL);linuxdrv_class_destroy((void *)(intptr_t)-12);
    publish_error=-5;assert((intptr_t)linuxdrv_class_create("rollback")==-5);
    publish_error=0;assert(!linuxdrv_namespace_classes() && published==withdrawn);
    assert(!linuxdrv_namespace_set_backend(NULL));
    assert((intptr_t)linuxdrv_class_create("no native publication")==-38);
    assert(linuxdrv_namespace_quiescent());assert(!linuxdrv_namespace_set_backend(&model));
}
struct worker { uint32_t number;int error; };
static void *allocate(void *arg)
{ struct worker *w=arg;w->error=linuxdrv_alloc_chrdev_region(&w->number,3,7,"parallel");return NULL; }
static void concurrent_ranges(void)
{
    pthread_t threads[32];struct worker workers[32]={0};unsigned i,j;
    for(i=0;i<32;i++)assert(!pthread_create(&threads[i],NULL,allocate,&workers[i]));
    for(i=0;i<32;i++)assert(!pthread_join(threads[i],NULL) && !workers[i].error);
    for(i=0;i<32;i++)for(j=0;j<i;j++)assert(workers[i].number!=workers[j].number);
    assert(linuxdrv_namespace_regions()==32);
    for(i=0;i<32;i++)linuxdrv_unregister_chrdev_region(workers[i].number,7);
}
static void *create_shared(void *arg)
{ *(void **)arg=linuxdrv_class_create("concurrent class");return NULL; }
static void concurrent_classes(void)
{
    pthread_t threads[16];void *results[16]={0},*winner=NULL;unsigned i;
    for(i=0;i<16;i++)assert(!pthread_create(&threads[i],NULL,create_shared,&results[i]));
    for(i=0;i<16;i++) {
        assert(!pthread_join(threads[i],NULL));
        if((intptr_t)results[i]==-17)continue;
        assert((intptr_t)results[i]>0 && !winner);winner=results[i];
    }
    assert(winner && linuxdrv_namespace_classes()==1);
    linuxdrv_class_destroy(winner);
}
static int anchor(int argument) { assert(argument==42);return init_error; }
static void owner_cases(void)
{
    unsigned char elf[4096];char hash[65];unsigned failure;
    const struct linuxdrv_symbol symbol={.name="anchor",.addr=(uintptr_t)(void *)anchor,.is_func=1};
    for(failure=0;failure<2;failure++) {
        struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
        struct linuxdrv_loaded_module *module=NULL;void *image;uint32_t number=0;
        size_t length=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"namespace_owner","BSD","6.12.6 SMP","anchor",NULL);
        assert(ctx && !linuxdrv_loader_register_symbols(ctx,&symbol,1));
        linuxdrv_sha256_hex(elf,length,hash);assert(!linuxdrv_loader_allow_sha256(ctx,hash));
        assert(!linuxdrv_elf_load_buffer(ctx,elf,length,"",0,&module));
        assert(!linuxdrv_namespace_alloc_for((void *)(uintptr_t)module->init_fn,&number,0,1,"owner"));
        image=linuxdrv_namespace_class_for((void *)(uintptr_t)module->init_fn,"owner class");
        assert((intptr_t)image>0 && linuxdrv_namespace_owners()==1);
        assert(linuxdrv_namespace_set_backend(&model)==-16);
        init_error=failure ? -5 : 0;
        assert(linuxdrv_module_init_run(module)==(failure ? -5 : 0));
        assert(!linuxdrv_module_unload(module));
        /* The range token is caller storage. Cleanup must not write it. */
        assert(number==(254U<<20) && linuxdrv_namespace_quiescent());
        assert(!linuxdrv_loader_ctx_destroy(ctx));
    }
}
int main(void)
{
    struct linuxdrv_namespace_backend bad=model;bad.version++;
    assert(!linuxdrv_namespace_init());
    assert(linuxdrv_namespace_set_backend(&bad)==-22);
    assert(!linuxdrv_namespace_set_backend(&model));ranges();class_cases();reset();
    concurrent_ranges();concurrent_classes();owner_cases();assert(published==withdrawn);
    assert(!linuxdrv_namespace_fini());
    puts("PASS: character namespace exhaustion/reuse/concurrency, class publication/rollback, checked teardown and normal/failed-init ownership cleanup");
    return 0;
}
