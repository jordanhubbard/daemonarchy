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
    }
    return NULL;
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
    puts("PASS: bounded Linux severity/numeric/string logging, literal output, truncation, unsupported-format refusal and parallel formatting");
    return 0;
}
