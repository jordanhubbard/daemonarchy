/*- SPDX-License-Identifier: BSD-2-Clause */
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
static const struct linuxdrv_symbol *symbol(const char *name)
{
    struct linuxdrv_kbi_provider *p=linuxdrv_core_provider_get();
    size_t i;
    for(i=0;i<p->sym_count;i++)if(!strcmp(p->syms[i].name,name))return &p->syms[i];
    assert(0);return NULL;
}
static void zeroed(const void *ptr,size_t n)
{ const unsigned char *p=ptr;size_t i;assert(ptr);for(i=0;i<n;i++)assert(!p[i]); }
static void basic(void)
{
    unsigned char *p,*q;
    size_t i;
    unsigned before;
    const size_t sizes[]={1,8,9,24,64,65,96,97,128,129,192,193,8192,8193,65536};
    assert(linuxdrv_memory_quiescent());
    assert(linuxdrv_kmalloc(0,0xcc0)==(void *)16);linuxdrv_kfree((void *)16);
    assert(!linuxdrv_kmalloc(0,0x8000));
    for(i=0;i<sizeof(sizes)/sizeof(sizes[0]);i++) {
        p=linuxdrv_kmalloc(sizes[i],i&1 ? 0xdc0 : 0x820);zeroed(p,sizes[i]);
        assert(!((uintptr_t)p&7));memset(p,0xa5,sizes[i]);linuxdrv_kfree(p);
    }
    assert(!linuxdrv_kmalloc(SIZE_MAX,0xcc0));
    assert(!linuxdrv_kmalloc(4194305,0xcc0));
    assert(!linuxdrv_kmalloc(32,0x8000)); /* NOFAIL cannot become best effort. */
    for(i=1;i<14;i++) {
        size_t sz=(size_t[]){0,96,192,8,16,32,64,128,256,512,1024,2048,4096,8192}[i];
        p=linuxdrv_memory_cache_alloc((void *)linuxdrv_memory_caches[i],0xdc0,sz,NULL);zeroed(p,sz);linuxdrv_kfree(p);
        assert(!linuxdrv_memory_cache_alloc((void *)linuxdrv_memory_caches[i],0xdc0,sz+8192,NULL));
    }
    assert(!linuxdrv_memory_cache_alloc((void *)1,0xcc0,24,NULL));
    assert(!linuxdrv_memory_cache_alloc((void *)linuxdrv_memory_caches[5],0xcc0,64,NULL));
    assert(!linuxdrv_memory_cache_alloc((void *)linuxdrv_memory_caches[19],0xcc0,24,NULL));
    p=linuxdrv_kmalloc(24,0xdc0);assert(p);for(i=0;i<24;i++)p[i]=(unsigned char)(i+31);
    q=linuxdrv_memory_realloc(p,100,0xdc0,NULL);assert(q);for(i=0;i<24;i++)assert(q[i]==i+31);zeroed(q+24,76);
    assert(!linuxdrv_memory_realloc(q,SIZE_MAX,0xcc0,NULL));for(i=0;i<24;i++)assert(q[i]==i+31);
    p=linuxdrv_memory_realloc(q,12,0xcc0,NULL);assert(p);for(i=0;i<12;i++)assert(p[i]==i+31);
    assert(linuxdrv_memory_realloc(p,0,0xcc0,NULL)==(void *)16);
    p=linuxdrv_memory_alloc(8193,0xcc0,LINUXDRV_MEMORY_VIRTUAL,0,NULL);zeroed(p,8193);assert(!((uintptr_t)p&4095));
    before=linuxdrv_memory_rejection_count();linuxdrv_kfree(p);linuxdrv_memory_free(p+1,LINUXDRV_MEMORY_ANY,0);
    assert(linuxdrv_memory_rejection_count()==before+2 && linuxdrv_memory_allocation_count()==1);
    linuxdrv_memory_free(p,LINUXDRV_MEMORY_ANY,0);
    p=linuxdrv_memory_alloc(16384,0xdc0,LINUXDRV_MEMORY_PAGES,2,NULL);zeroed(p,16384);assert(!((uintptr_t)p&16383));
    linuxdrv_memory_free(p,LINUXDRV_MEMORY_PAGES,1);linuxdrv_memory_free(p,LINUXDRV_MEMORY_ANY,0);
    assert(linuxdrv_memory_allocation_count()==1);linuxdrv_memory_free(p,LINUXDRV_MEMORY_PAGES,2);
    assert(!linuxdrv_memory_alloc(4096,0xcc0,LINUXDRV_MEMORY_PAGES,11,NULL));
    assert(!linuxdrv_memory_alloc(4097,0xcc0,LINUXDRV_MEMORY_PAGES,0,NULL));
    assert(linuxdrv_memory_quiescent());
}
static void *worker(void *arg)
{
    unsigned n;uintptr_t salt=(uintptr_t)arg;
    for(n=0;n<1000;n++) {
        unsigned char *p=linuxdrv_kmalloc(17+n%177,0x920),*q;
        assert(p);p[0]=(unsigned char)salt;
        q=linuxdrv_memory_realloc(p,512,0xdc0,NULL);assert(q && q[0]==(unsigned char)salt);linuxdrv_kfree(q);
    }
    return NULL;
}
static void *owner_worker(void *entry)
{
    struct linuxdrv_callback_ref *lease=NULL;
    unsigned i,retries;
    assert(!linuxdrv_callback_acquire(entry,&lease));
    for(i=0;i<100;i++) {
        unsigned char *p=NULL;
        for(retries=0;!p && retries<100000;retries++) {
            p=(void *)linuxdrv_call2(entry,65,0xdc0);
            if(!p)sched_yield(); /* concurrent owner construction may refuse */
        }
        zeroed(p,65);memset(p,71,65);linuxdrv_kfree(p);
    }
    linuxdrv_callback_release(lease);return NULL;
}
static void owner_cleanup(void)
{
    unsigned char elf[4096],*text;char digest[65];
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *m=NULL;
    struct linuxdrv_callback_ref *lease=NULL;
    struct linuxdrv_symbol sym={"alloc_hook",(uintptr_t)linuxdrv_kmalloc,0,1,0,0,0};
    struct linuxdrv_kbi_provider provider={.name="allocation test",.syms=&sym,.sym_count=1};
    uint16_t machine=linuxdrv_host_elf_machine();
    size_t length=build_synthetic_ko(elf,sizeof(elf),machine,"memory","BSD","6.12.6 SMP","alloc_hook",NULL);
    struct t_ehdr *eh=(void *)elf;
    struct t_shdr *sections=(void *)(elf+eh->e_shoff);
    struct t_rela *relocation=(void *)(elf+sections[2].sh_offset);
    void *p;pthread_t threads[4];unsigned i;
    text=elf+sections[1].sh_offset;memset(text,0,32);
    if(machine==LINUXDRV_EM_X86_64) {
        text[0]=0x50;text[1]=0xe8;text[6]=0x5a;text[7]=0xc3;relocation->r_offset=2;
    } else {
        uint32_t ops[]={0xa9bf7bfd,0x94000000,0xa8c17bfd,0xd65f03c0};memcpy(text,ops,sizeof(ops));relocation->r_offset=4;
    }
    assert(ctx && !linuxdrv_loader_register_provider(ctx,&provider));
    linuxdrv_sha256_hex(elf,length,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_elf_load_buffer(ctx,elf,length,"",0,&m));
    for(i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,owner_worker,m->exec_base));
    for(i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    assert(!linuxdrv_memory_allocation_count());
    p=(void *)linuxdrv_call2(m->exec_base,73,0xdc0);zeroed(p,73);
    memset(p,0x71,73);assert(linuxdrv_memory_allocation_count()==1);
    assert(!linuxdrv_callback_acquire(m->exec_base,&lease));
    assert(linuxdrv_module_unload(m)==LINUXDRV_ERR_BUSY);assert(((unsigned char *)p)[0]==0x71);
    assert(!linuxdrv_call2(m->exec_base,64,0xcc0)); /* closed module cannot admit allocations */
    linuxdrv_callback_release(lease);assert(!linuxdrv_module_unload(m));
    assert(linuxdrv_memory_quiescent());assert(!linuxdrv_loader_ctx_destroy(ctx));
}
static void prototypes(void)
{
    void *(*kv)(size_t,void *,unsigned,int)=(void *)symbol("__kvmalloc_node_noprof")->addr;
    void *(*dup)(const void *,size_t,unsigned)=(void *)symbol("kmemdup_noprof")->addr;
    void (*kf)(const void *)=(void *)symbol("kvfree")->addr;
    unsigned char source[]={1,2,3,4},*p;
    assert(symbol("kmalloc_caches")->data_size==448);
    assert(symbol("__kmalloc_cache_noprof")->required_machine==LINUXDRV_EM_X86_64 && symbol("kfree")->crc);
    assert(!kv(64,(void *)1,0xcc0,-1));assert(!kv(64,NULL,0xcc0,0));
    p=kv(64,NULL,0xcc0,-1);zeroed(p,64);kf(p);
    p=dup(source,4,0xdc0);assert(p && !memcmp(p,source,4));kf(p);
    assert(!dup(NULL,4,0xcc0));assert(linuxdrv_memory_quiescent());
}
int main(void)
{
    pthread_t threads[4];unsigned i;
    basic();prototypes();owner_cleanup();
    for(i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,worker,(void *)(uintptr_t)(i+1)));
    for(i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    assert(linuxdrv_memory_quiescent());
    puts("Linux allocation/cache/GFP, realloc preservation, exact frees and owner cleanup: PASS");return 0;
}
