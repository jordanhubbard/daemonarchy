/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include "linuxdrv_abi_6_12_6_x86_64.h"
static _Alignas(8) unsigned char rate_state[LDRV_ABI_RATELIMIT_SIZE];
static unsigned rate_allowed;
static int32_t counter(unsigned offset)
{ int32_t v;memcpy(&v,rate_state+offset,sizeof(v));return v; }
static void set_counter(unsigned offset,int32_t v)
{ memcpy(rate_state+offset,&v,sizeof(v)); }
static void *rate_worker(void *unused)
{
    unsigned i;(void)unused;
    for(i=0;i<2000;i++)if(linuxdrv_ratelimit(rate_state,"parallel"))
        __atomic_add_fetch(&rate_allowed,1,__ATOMIC_RELAXED);
    return NULL;
}
static void rate_test(void)
{
    pthread_t threads[4];unsigned i;unsigned long start,irq;
    assert(!linuxdrv_sync_runtime_init());assert(!linuxdrv_timer_runtime_init());
    set_counter(0,1);
    assert(linuxdrv_ratelimit(rate_state,"disabled")==1 && counter(0)==1);
    set_counter(LDRV_ABI_RATELIMIT_INTERVAL,60*LDRV_ABI_HZ);
    set_counter(LDRV_ABI_RATELIMIT_BURST,17);
    assert(!linuxdrv_ratelimit(rate_state,"contended") && counter(0)==1);
    set_counter(0,0);
    for(i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,rate_worker,NULL));
    for(i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    assert(rate_allowed==17 && counter(LDRV_ABI_RATELIMIT_PRINTED)==17);
    assert(counter(LDRV_ABI_RATELIMIT_MISSED)>0 && counter(LDRV_ABI_RATELIMIT_MISSED)<=7983);
    start=linuxdrv_timer_now()-60*LDRV_ABI_HZ-1;
    memcpy(rate_state+LDRV_ABI_RATELIMIT_BEGIN,&start,sizeof(start));
    set_counter(LDRV_ABI_RATELIMIT_MISSED,7);
    set_counter(LDRV_ABI_RATELIMIT_FLAGS,1);
    assert(linuxdrv_ratelimit(rate_state,"release") && counter(LDRV_ABI_RATELIMIT_PRINTED)==1);
    assert(counter(LDRV_ABI_RATELIMIT_MISSED)==7);
    memcpy(rate_state+LDRV_ABI_RATELIMIT_BEGIN,&start,sizeof(start));
    set_counter(LDRV_ABI_RATELIMIT_FLAGS,0);
    assert(linuxdrv_ratelimit(rate_state,"window") && counter(LDRV_ABI_RATELIMIT_MISSED)==0);
    set_counter(LDRV_ABI_RATELIMIT_BURST,0);
    assert(!linuxdrv_ratelimit(rate_state,"zero") && counter(LDRV_ABI_RATELIMIT_MISSED)==1);
    set_counter(LDRV_ABI_RATELIMIT_MISSED,2147483647);
    assert(!linuxdrv_ratelimit(rate_state,"saturate") && counter(LDRV_ABI_RATELIMIT_MISSED)==2147483647);
    assert(linuxdrv_sync_spin_trylock_irqsave(rate_state,&irq));
    assert(!linuxdrv_sync_quiescent());
    assert(!linuxdrv_ratelimit(rate_state,"recursive"));
    linuxdrv_sync_spin_unlock_irqrestore(rate_state,irq);
    assert(linuxdrv_sync_quiescent());
    assert(!linuxdrv_timer_runtime_fini());assert(!linuxdrv_sync_runtime_fini());
}
static void put_pointer(unsigned char *bytes,unsigned offset,const void *p)
{ memcpy(bytes+offset,&p,sizeof(p)); }
static void dynamic_test(void)
{
    _Alignas(8) unsigned char device[LDRV_ABI_DEVICE_SIZE]={0},driver[LDRV_ABI_DRIVER_SIZE]={0};
    _Alignas(8) unsigned char bus[LDRV_ABI_BUS_SIZE]={0},class_image[LDRV_ABI_CLASS_SIZE]={0};
    _Alignas(8) unsigned char descriptor[LDRV_ABI_DDEBUG_SIZE]={0};
    const char *name="device%name";uint32_t location=0xffffffU;
    FILE *capture;int save,marker=9876;char text[2048];size_t n;
    assert(!strcmp(linuxdrv_dev_driver_string(NULL),""));
    assert(!strcmp(linuxdrv_dev_driver_string(device),""));
    put_pointer(class_image,0,"class");put_pointer(device,LDRV_ABI_DEVICE_CLASS,class_image);
    assert(!strcmp(linuxdrv_dev_driver_string(device),"class"));
    put_pointer(bus,0,"pci");put_pointer(device,LDRV_ABI_DEVICE_BUS,bus);
    assert(!strcmp(linuxdrv_dev_driver_string(device),"pci"));
    put_pointer(driver,0,"bound");put_pointer(device,LDRV_ABI_DEVICE_DRIVER,driver);
    assert(!strcmp(linuxdrv_dev_driver_string(device),"bound"));
    put_pointer(device,LDRV_ABI_DEVICE_KOBJECT_NAME,name);
    put_pointer(descriptor,LDRV_ABI_DDEBUG_MODNAME,"module%name");
    put_pointer(descriptor,LDRV_ABI_DDEBUG_FUNCTION,"function%name");
    put_pointer(descriptor,LDRV_ABI_DDEBUG_FILENAME,"file%n.c");
    memcpy(descriptor+LDRV_ABI_DDEBUG_LINE_WORD,&location,sizeof(location));
    descriptor[LDRV_ABI_DDEBUG_FLAGS]=63;
    capture=tmpfile();assert(capture);fflush(stderr);save=dup(STDERR_FILENO);assert(save>=0);
    assert(dup2(fileno(capture),STDERR_FILENO)>=0);
    linuxdrv_dynamic_pr_debug(descriptor,"value %d\n",19);
    linuxdrv_dynamic_dev_debug(descriptor,device,"device %u\n",23U);
    linuxdrv_dynamic_pr_debug(descriptor,"%n",&marker);
    descriptor[LDRV_ABI_DDEBUG_FLAGS]=0;
    linuxdrv_dynamic_pr_debug(descriptor,"direct call\n");
    fflush(stderr);assert(dup2(save,STDERR_FILENO)>=0);close(save);rewind(capture);
    n=fread(text,1,sizeof(text)-1,capture);text[n]=0;fclose(capture);
    assert(marker==9876);
    assert(strstr(text,"linuxdrv: debug tid="));
    assert(strstr(text,"module=module%name function=function%name source=file%n.c line=262143 value 19\n"));
    assert(strstr(text,"linuxdrv: debug device%name: tid="));
    assert(strstr(text,"line=262143 device 23\n"));
    assert(strstr(text,"linuxdrv: unsupported printk format (numeric/string profile required)\n"));
    assert(strstr(text,"linuxdrv: debug direct call\n"));
}
static void fatal_test(int fortify)
{
    FILE *capture=tmpfile();char text[256];int status;size_t n;pid_t child;
    assert(capture);fflush(stderr);child=fork();assert(child>=0);
    if(!child) {
        struct rlimit limit={0,0};
        (void)setrlimit(RLIMIT_CORE,&limit);
        if(dup2(fileno(capture),STDERR_FILENO)<0)_exit(99);
        if(fortify)linuxdrv_fortify_panic(255,(size_t)0x100000001ULL,(size_t)0x200000003ULL);
        else linuxdrv_bug();
        _exit(98);
    }
    assert(waitpid(child,&status,0)==child);
    assert(WIFSIGNALED(status) && WTERMSIG(status)==SIGABRT);
    rewind(capture);n=fread(text,1,sizeof(text)-1,capture);text[n]=0;fclose(capture);
    assert(!strcmp(text,fortify ?
        "linuxdrv: Linux fortify failure reason=255 available=4294967297 requested=8589934595\n" :
        "linuxdrv: Linux BUG_func reached\n"));
}
static int format(char *b,size_t n,const char *f,...)
{
    va_list ap;int r;va_start(ap,f);r=linuxdrv_log_format(b,n,f,ap);va_end(ap);return r;
}
static void *parallel(void *arg)
{
    char a[128],b[128];unsigned i,n=(unsigned)(uintptr_t)arg;
    for(i=0;i<3000;i++) {
        int r=snprintf(a,sizeof(a),"%u:%08x:%lld:%.3s",n,i,-(long long)i,"abcdef");
        assert(format(b,sizeof(b),"\0017%u:%08x:%lld:%.3s",n,i,-(long long)i,"abcdef")==r);
        assert(!strcmp(a,b));
        assert(linuxdrv_snprintf(b,sizeof(b),"%u:%08x:%lld:%.3s",n,i,-(long long)i,"abcdef")==r);
        assert(!strcmp(a,b));
    }
    return NULL;
}
static void snprintf_test(void)
{
    char b[32],one=0x55;int marker=1234;
    assert(linuxdrv_snprintf(NULL,0,"VHC1-%i-%02x",-1,0x81)==10);
    assert(linuxdrv_snprintf(&one,0,"abc")==3 && one==0x55);
    assert(linuxdrv_snprintf(&one,1,"abc")==3 && !one);
    assert(linuxdrv_snprintf(b,5,"123456789")==9 && !strcmp(b,"1234"));
    assert(linuxdrv_snprintf(b,sizeof(b),"AppleT2x%d",2)==9 && !strcmp(b,"AppleT2x2"));
    assert(linuxdrv_snprintf(b,sizeof(b),"a%cb",0)==3 && b[0]=='a' && !b[1] && b[2]=='b' && !b[3]);
    assert(linuxdrv_snprintf(b,sizeof(b),"%n",&marker)==-22 && !b[0] && marker==1234);
    assert(linuxdrv_snprintf(b,sizeof(b),"%p",b)==-22 && !b[0]);
    assert(linuxdrv_snprintf(NULL,1,"a")==-22 && linuxdrv_snprintf(b,sizeof(b),NULL)==-22);
    assert(linuxdrv_snprintf(b,sizeof(b),"")==0 && !b[0]);
}
int main(void)
{
    char b[LINUXDRV_LOG_MAX],large[4100];int marker=1234,save,n;size_t i;
    FILE *capture;pthread_t threads[4];
    const char *bad[]={"%n","%p","%px","%pad","%*s","%.*s","%1$d","%f","%ls","%q","%","%513u","%.513s","% d","%+d","%+u","%#X","%#d","%08.3d","%.0u","%03c","%03s","%.3c","\001zbad","abc\0016bad"};
    assert(format(b,sizeof(b),"\0016\001c%d/%u/%#x/%lld/%zu/%td/%hhd/%hu/%%/%c/%s",-7,9U,31U,-19LL,(size_t)42,(ptrdiff_t)-3,127,65535,'Q',"text")>0);
    assert(!strcmp(b,"-7/9/0x1f/-19/42/-3/127/65535/%/Q/text"));
    for(i=0;i<sizeof(bad)/sizeof(*bad);i++) {
        memset(b,'X',sizeof(b));assert(format(b,sizeof(b),bad[i],&marker)==-22);
        assert(b[0]==0 && b[1]=='X' && marker==1234);
    }
    assert(format(b,sizeof(b),"a%cb",0)==-22 && !b[0]);
    assert(format(b,1,"abc")==0 && !b[0]);
    assert(format(b,5,"123456789")==4 && !strcmp(b,"1234"));
    assert(format(b,sizeof(b),"%512u",1U)==512 && b[511]=='1');
    memset(large,'a',sizeof(large));large[sizeof(large)-1]=0;
    assert(format(b,sizeof(b),"%s",large)==LINUXDRV_LOG_MAX-1 && strlen(b)==LINUXDRV_LOG_MAX-1);
    assert(format(b,sizeof(b),large)==-22);
    assert(format(b,0,"a")==-22 && format(NULL,1,"a")==-22 && format(b,sizeof(b),NULL)==-22);
    for(i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,parallel,(void *)(uintptr_t)i));
    for(i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    capture=tmpfile();assert(capture);fflush(stderr);save=dup(STDERR_FILENO);assert(save>=0);
    assert(dup2(fileno(capture),STDERR_FILENO)>=0);
    n=linuxdrv_printk("\0016message %u\n",42U);assert(n==11);
    assert(linuxdrv_printk("%n",&marker)==-22 && marker==1234);
    fflush(stderr);assert(dup2(save,STDERR_FILENO)>=0);close(save);rewind(capture);
    n=(int)fread(b,1,sizeof(b)-1,capture);b[n]=0;fclose(capture);
    assert(!strcmp(b,"message 42\nlinuxdrv: unsupported printk format (numeric/string profile required)\n"));
    {
        unsigned char device[LDRV_ABI_DEVICE_SIZE]={0};
        const char *initial="initial%name",*registered="registered%name";
        capture=tmpfile();assert(capture);fflush(stderr);save=dup(STDERR_FILENO);assert(save>=0);
        assert(dup2(fileno(capture),STDERR_FILENO)>=0);
        linuxdrv_warn_printk("warning %u\n",7U);
        linuxdrv_dev_err(NULL,"failure %d\n",-5);
        linuxdrv_dev_warn(device,"unnamed\n");
        memcpy(device+LDRV_ABI_DEVICE_KOBJECT_NAME,&registered,sizeof(registered));
        linuxdrv_dev_notice(device,"registered\n");
        memcpy(device+LDRV_ABI_DEVICE_INIT_NAME,&initial,sizeof(initial));
        linuxdrv_dev_info(device,"initial %lld\n",-19LL);
        linuxdrv_dev_warn(device,"%n",&marker);
        fflush(stderr);assert(dup2(save,STDERR_FILENO)>=0);close(save);rewind(capture);
        n=(int)fread(b,1,sizeof(b)-1,capture);b[n]=0;fclose(capture);
        assert(marker==1234);
        assert(!strcmp(b,"linuxdrv: warning: warning 7\n"
            "linuxdrv: error (NULL device): failure -5\n"
            "linuxdrv: warning (unnamed): unnamed\n"
            "linuxdrv: notice registered%name: registered\n"
            "linuxdrv: info initial%name: initial -19\n"
            "linuxdrv: unsupported printk format (numeric/string profile required)\n"));
    }
    fatal_test(0);fatal_test(1);
    snprintf_test();
    dynamic_test();
    rate_test();
    puts("PASS: bounded Linux severity/numeric/string logging, literal output, truncation, unsupported-format refusal and parallel formatting");
    return 0;
}
