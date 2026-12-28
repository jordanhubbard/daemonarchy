/*- SPDX-License-Identifier: BSD-2-Clause */
#define _DEFAULT_SOURCE
#include "../include/linuxdrv_core.h"
#include <assert.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "linuxdrv_abi_6_12_6_x86_64.h"
struct link { struct link *next,*previous; };
static void parse(const char *s,unsigned base,int error,int expected)
{
    int value=12345;
    assert(linuxdrv_kstrtoint(s,base,&value)==error);
    assert(value==(error ? 12345 : expected));
}
static void bad_list(unsigned which)
{
    struct link head={&head,&head},node={&head,&head},other={&head,&head};
    switch(which) {
    case 0: linuxdrv_list_add_valid(&node,NULL,&head);break;
    case 1: linuxdrv_list_add_valid(&node,&head,NULL);break;
    case 2: linuxdrv_list_add_valid(&head,&head,&head);break;
    case 3: head.next=&other;linuxdrv_list_add_valid(&node,&head,&head);break;
    case 4: head.previous=&other;linuxdrv_list_add_valid(&node,&head,&head);break;
    case 5: node.next=NULL;linuxdrv_list_del_valid(&node);break;
    case 6: node.previous=NULL;linuxdrv_list_del_valid(&node);break;
    case 7: node.next=(void *)(uintptr_t)0xdead000000000100ULL;linuxdrv_list_del_valid(&node);break;
    case 8: node.previous=(void *)(uintptr_t)0xdead000000000122ULL;linuxdrv_list_del_valid(&node);break;
    case 9: head.next=&node;linuxdrv_list_del_valid(&node);break;
    case 10: head.previous=&node;linuxdrv_list_del_valid(&node);break;
    }
    _exit(4);
}
static void bad_sleep(unsigned which)
{
    switch(which) {
    case 0:linuxdrv_usleep_range_state(5000,10000,1);break;
    case 1:linuxdrv_usleep_range_state(10001,10000,2);break;
    case 2:linuxdrv_usleep_range_state(0,60000001,2);break;
    case 3:linuxdrv_usleep_range_state(ULONG_MAX,ULONG_MAX,2);break;
    }
    _exit(99);
}
static uintptr_t scalar_symbol(struct linuxdrv_loader_ctx *ctx,const char *name,uint32_t crc,int gpl)
{
    const struct linuxdrv_symbol *s=linuxdrv_loader_lookup_symbol(ctx,name);
    assert(s && s->addr && s->crc==crc && s->is_func && s->is_gpl==gpl && s->required_machine==LINUXDRV_EM_X86_64);
    return s->addr;
}
static void scalar_memory(char *tail,char *guard)
{
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    void *(*copy)(void *,const void *,size_t);void *(*fill)(void *,int,size_t);
    char *(*pad)(char *,const char *,size_t);int (*compare)(const char *,const char *);
    uint64_t (*clock)(void);char high[]={ (char)0x80,0 },low[]={ 0x7f,0 };size_t i;
    assert(ctx && !linuxdrv_core_register_kbi(ctx));
    copy=(void *(*)(void *,const void *,size_t))scalar_symbol(ctx,"memcpy",LDRV_ABI_CRC_memcpy,0);
    fill=(void *(*)(void *,int,size_t))scalar_symbol(ctx,"memset",LDRV_ABI_CRC_memset,0);
    pad=(char *(*)(char *,const char *,size_t))scalar_symbol(ctx,"strncpy",LDRV_ABI_CRC_strncpy,0);
    compare=(int (*)(const char *,const char *))scalar_symbol(ctx,"strcmp",LDRV_ABI_CRC_strcmp,0);
    clock=(uint64_t (*)(void))scalar_symbol(ctx,"ktime_get",LDRV_ABI_CRC_ktime_get,1);
    (void)scalar_symbol(ctx,"snprintf",LDRV_ABI_CRC_snprintf,0);
    (void)scalar_symbol(ctx,"usleep_range_state",LDRV_ABI_CRC_usleep_range_state,0);
    assert(copy(guard,guard,0)==guard && fill(guard,0,0)==guard && pad(guard,guard,0)==guard);
    assert(fill(tail,0x1a5,17)==tail);
    for(i=0;i<17;i++)assert((unsigned char)tail[i]==0xa5);
    assert(copy(tail,"abcdefghijklmnopq",17)==tail && !memcmp(tail,"abcdefghijklmnopq",17));
    assert(pad(tail,"xy",17)==tail && tail[0]=='x' && tail[1]=='y');
    for(i=2;i<17;i++)assert(!tail[i]);
    assert(pad(tail,"abcdefghijklmnopqr",17)==tail && tail[16]=='q');
    tail[16]=0;assert(!compare(tail,"abcdefghijklmnop"));
    assert(compare(high,low)>0 && compare(low,high)<0 && compare("","x")<0);
    { uint64_t first=clock();
      linuxdrv_usleep_range_state(5000,10000,2);assert(clock()-first>=5000000);
      linuxdrv_usleep_range_state(0,0,2);
    }
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
int main(void)
{
    struct rlimit core={0,0};
    struct link head={&head,&head},node={0},before;
    long page=sysconf(_SC_PAGESIZE);unsigned i;int status;pid_t child;
    char *map=mmap(NULL,(size_t)page*2,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    assert(map!=MAP_FAILED && mprotect(map+page,(size_t)page,PROT_NONE)==0);
    memset(map+page-17,'x',17);
    assert(linuxdrv_strnlen(map+page-17,17)==17);
    map[page-1]=0;assert(linuxdrv_strnlen(map+page-17,17)==16);
    assert(linuxdrv_strnlen(map+page,0)==0);
    linuxdrv_memset_io(map+page-17,0x1a5,17);
    for(i=0;i<17;i++)assert((unsigned char)map[page-17+i]==0xa5);
    linuxdrv_memset_io(map+page,0,0);
    scalar_memory(map+page-17,map+page);
    assert(munmap(map,(size_t)page*2)==0);
    parse("2147483647",10,0,INT_MAX);parse("-2147483648",10,0,INT_MIN);
    parse("+0X7fffffff\n",0,0,INT_MAX);parse("-020000000000",0,0,INT_MIN);
    parse("101011",2,0,43);parse("77",8,0,63);parse("-0",0,0,0);
    parse("2147483648",10,-34,0);parse("-2147483649",10,-34,0);
    parse("2147483648!",10,-22,0);
    parse("18446744073709551616!",10,-34,0);
    parse("18446744073709551615!",10,-22,0);
    parse("-9223372036854775809",10,-34,0);
    { const char *bad[]={"","+","-"," 1","1 ","1\n\n","++1","-+1","0x","09","1x"};
      for(i=0;i<sizeof(bad)/sizeof(bad[0]);i++)parse(bad[i],0,-22,0); }
    parse("1",1,-22,0);parse("1",17,-22,0);parse("g",16,-22,0);
    /* Dense boundary coverage, independently using decimal rendering. */
    for(i=0;i<10000;i++) {
        char text[32];int value=(int)i-5000;
        snprintf(text,sizeof(text),"%d",value);parse(text,10,0,value);
        assert(linuxdrv_msecs_to_jiffies(i)==i/4+(i%4!=0));
    }
    assert(linuxdrv_msecs_to_jiffies(0x7fffffffU)==536870912UL);
    assert(linuxdrv_msecs_to_jiffies(0x80000000U)==0x3ffffffffffffffeUL);
    assert(linuxdrv_msecs_to_jiffies(~0U)==0x3ffffffffffffffeUL);
    before=head;assert(linuxdrv_list_add_valid(&node,&head,&head));
    assert(!memcmp(&head,&before,sizeof(head)));
    head.next=head.previous=&node;node.next=node.previous=&head;
    before=node;assert(linuxdrv_list_del_valid(&node));assert(!memcmp(&node,&before,sizeof(node)));
    assert(setrlimit(RLIMIT_CORE,&core)==0);
    for(i=0;i<4;i++) {
        child=fork();assert(child>=0);if(!child)bad_sleep(i);
        assert(waitpid(child,&status,0)==child);
        assert(WIFSIGNALED(status) && WTERMSIG(status)==SIGABRT);
    }
    for(i=0;i<11;i++) {
        child=fork();assert(child>=0);
        if(!child)bad_list(i);
        assert(waitpid(child,&status,0)==child);
        assert(WIFSIGNALED(status) && WTERMSIG(status)==SIGABRT);
    }
    puts("PASS: utility conversion/error precedence, HZ250 bounds, guarded string/MMIO accesses, unchanged valid lists and 11 fail-stop corruption cases");
    return 0;
}
