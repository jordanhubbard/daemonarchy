/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_core.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>

/* Independent native fixture for the header-measured foreign descriptor. */
struct descriptor {
    const char *name;
    void *module;
    const void *ops;
    uint16_t permissions;
    int8_t level;
    uint8_t flags;
    void *argument;
};
_Static_assert(sizeof(struct descriptor)==40,"measured descriptor size");
static const struct linuxdrv_param_ops *binding(const char *name,uint32_t crc)
{
    struct linuxdrv_kbi_provider *p=linuxdrv_core_provider_get();
    size_t i;
    for(i=0;i<p->sym_count;i++)if(!strcmp(p->syms[i].name,name)) {
        const struct linuxdrv_symbol *s=&p->syms[i];
        assert(s->crc==crc && !s->is_gpl && !s->is_func);
        assert(s->required_machine==LINUXDRV_EM_X86_64 && s->data_size==32);
        assert(!linuxdrv_core_symbol_is_placeholder(s));
        return (const void *)s->addr;
    }
    assert(!"parameter binding missing");return NULL;
}
static void check_rejected(const struct linuxdrv_param_ops *ops,
    struct descriptor *d,void *storage,size_t length,const char *text,int error)
{
    unsigned char before[16];
    assert(length<=sizeof(before));memcpy(before,storage,length);
    assert(ops->set(text,d)==error && !memcmp(before,storage,length));
}
static void *string_worker(void *unused)
{
    char *value="literal";char buffer[4096];unsigned n;
    struct descriptor d={.name="id",.argument=&value};
    (void)unused;
    for(n=0;n<500;n++) {
        assert(!linuxdrv_param_ops_charp.set("thread-owned",&d));
        assert(linuxdrv_param_ops_charp.get(buffer,&d)==13 && !strcmp(buffer,"thread-owned\n"));
        linuxdrv_param_ops_charp.release(&value);value="literal";
    }
    return NULL;
}
static void strings_test(void)
{
    const struct linuxdrv_param_ops *ops=binding("param_ops_charp",0x3ae69458U);
    char *value="literal-default",*slots[256];
    char buffer[4096],long_value[1026];
    struct descriptor d={.name="id",.argument=&value};
    unsigned n,count=0,baseline=linuxdrv_memory_allocation_count();
    pthread_t threads[4];
    assert(!linuxdrv_memory_runtime_init() && !linuxdrv_param_allocation_count());
    assert(!ops->flags && ops->release);
    ops->release(&value);assert(!strcmp(value,"literal-default"));
    assert(!ops->set("owned string",&d) && linuxdrv_param_allocation_count()==1);
    assert(ops->get(buffer,&d)==13 && !strcmp(buffer,"owned string\n"));
    assert(!ops->set("",&d) && linuxdrv_param_allocation_count()==1);
    assert(ops->get(buffer,&d)==1 && !strcmp(buffer,"\n"));
    memset(long_value,'a',sizeof(long_value));long_value[1024]=0;
    assert(!ops->set(long_value,&d) && strlen(value)==1024);
    long_value[1024]='a';long_value[1025]=0;
    assert(ops->set(long_value,&d)==-28 && strlen(value)==1024);
    assert(ops->set(NULL,&d)==-22 && strlen(value)==1024);
    value=(void *)(uintptr_t)0xdeaddead;ops->release(&value);
    assert(!linuxdrv_param_allocation_count());
    value=NULL;assert(ops->get(buffer,&d)==7 && !strcmp(buffer,"(null)\n"));
    /* Metadata exhaustion returns an allocation error without leaking. */
    for(n=0;n<256;n++) {
        int error;slots[n]="default";d.argument=&slots[n];error=ops->set("budget",&d);
        if(error) { assert(error==-12 && !slots[n]);break; }
        count++;
    }
    assert(count>0 && count<256 && linuxdrv_param_allocation_count()==count);
    for(n=0;n<count;n++)ops->release(&slots[n]);
    assert(!linuxdrv_param_allocation_count());
    for(n=0;n<4;n++)assert(!pthread_create(&threads[n],NULL,string_worker,NULL));
    for(n=0;n<4;n++)assert(!pthread_join(threads[n],NULL));
    assert(!linuxdrv_param_allocation_count() && linuxdrv_memory_allocation_count()==baseline);
    assert(!linuxdrv_memory_runtime_fini());
}
int main(void)
{
    const struct linuxdrv_param_ops *u=binding("param_ops_ushort",0x93c90ab6U);
    const struct linuxdrv_param_ops *i=binding("param_ops_int",0xca0659f7U);
    const struct linuxdrv_param_ops *b=binding("param_ops_bool",0x49acb44fU);
    struct descriptor d={.name="vhci_port_mask",.permissions=0444,.level=-1};
    unsigned char storage[12],expected[12];
    char text[64],result[64],rendered[64];
    unsigned n,j;
    assert(!u->flags && !i->flags && b->flags==1);
    assert(!u->release && !i->release && !b->release);
    /* Deliberately unaligned storage and surrounding bytes detect writes with
     * the wrong scalar width, independently of allocator red zones. */
    d.argument=storage+3;
    for(n=0;n<=65535;n++) {
        uint16_t narrow=(uint16_t)n;
        memset(storage,0xa5,sizeof(storage));memcpy(expected,storage,sizeof(expected));
        memcpy(expected+3,&narrow,sizeof(narrow));
        snprintf(text,sizeof(text),n%3==0 ? "%u" : n%3==1 ? "0x%x" : "0%o",n);
        assert(!u->set(text,&d) && !memcmp(storage,expected,sizeof(storage)));
        snprintf(rendered,sizeof(rendered),"%u\n",n);
        assert(u->get(result,&d)==(int)strlen(rendered) && !strcmp(result,rendered));
    }
    { const char *bad[]={"-0","-1"," 1","1 ","0x","09","1\n\n","","+","65536!","18446744073709551615!"};
      for(j=0;j<sizeof(bad)/sizeof(bad[0]);j++)check_rejected(u,&d,storage,sizeof(storage),bad[j],-22); }
    { const char *range[]={"65536","0x10000","4294967295","18446744073709551615","18446744073709551616!"};
      for(j=0;j<sizeof(range)/sizeof(range[0]);j++)check_rejected(u,&d,storage,sizeof(storage),range[j],-34); }
    assert(!u->set("+0Xffff\n",&d));
    check_rejected(u,&d,storage,sizeof(storage),NULL,-22);
    { const int values[]={INT_MIN,INT_MAX,-1,0,1,65536};
      for(j=0;j<sizeof(values)/sizeof(values[0]);j++) {
        memset(storage,0xa5,sizeof(storage));memcpy(expected,storage,sizeof(expected));
        memcpy(expected+3,&values[j],sizeof(values[j]));
        snprintf(text,sizeof(text),"%d",values[j]);
        assert(!i->set(text,&d) && !memcmp(storage,expected,sizeof(storage)));
        snprintf(rendered,sizeof(rendered),"%d\n",values[j]);
        assert(i->get(result,&d)==(int)strlen(rendered) && !strcmp(result,rendered));
      } }
    check_rejected(i,&d,storage,sizeof(storage),"2147483648",-34);
    check_rejected(i,&d,storage,sizeof(storage),"-2147483649",-34);
    check_rejected(i,&d,storage,sizeof(storage),"2147483648!",-22);
    check_rejected(i,&d,storage,sizeof(storage),NULL,-22);
    { const char *yes[]={NULL,"Y","yes","t","TRUE","1","10","on","ONmore"};
      const char *no[]={"N","no","f","FALSE","0","01","off","OFmore"};
      const char *bad[]={"","2","o","ox","enabled","disabled"," true"," true\n"};
      for(n=0;n<2;n++)for(j=0;j<(n ? sizeof(yes)/sizeof(yes[0]) : sizeof(no)/sizeof(no[0]));j++) {
        memset(storage,0xa5,sizeof(storage));memcpy(expected,storage,sizeof(expected));expected[3]=(unsigned char)n;
        assert(!b->set(n ? yes[j] : no[j],&d) && !memcmp(storage,expected,sizeof(storage)));
        assert(b->get(result,&d)==2 && !strcmp(result,n ? "Y\n" : "N\n"));
      }
      for(j=0;j<sizeof(bad)/sizeof(bad[0]);j++)check_rejected(b,&d,storage,sizeof(storage),bad[j],-22);
    }
    for(n=0;n<3;n++) {
        const struct linuxdrv_param_ops *ops=n==0 ? u : n==1 ? i : b;
        assert(ops->set("1",NULL)==-22 && ops->get(result,NULL)==-22);
        assert(ops->get(NULL,&d)==-22);
        d.argument=NULL;assert(ops->set("1",&d)==-22 && ops->get(result,&d)==-22);d.argument=storage+3;
    }
    strings_test();
    puts("PASS: owned charp limits/replacement/budget/concurrency/poisoned cleanup and CRC-bound scalar parameter tables, all 65536 ushort values, signed limits, Boolean conventions, parse errors and exact-width guarded writes");
    return 0;
}
