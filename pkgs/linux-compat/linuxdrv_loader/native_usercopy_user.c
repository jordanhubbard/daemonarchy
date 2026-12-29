/*- SPDX-License-Identifier: BSD-2-Clause */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/linker.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "usercopy_test_protocol.h"

static int fd;
static size_t page_size;
static unsigned char expected(unsigned kind,size_t index)
{
    if(kind==0)return (unsigned char)(index*17U+11U);
    if(kind==1)return (unsigned char)(index*29U+7U);
    if(kind==2)return index==0 ? 0x52 : index==8192 ? 0xa7 : 0;
    return (unsigned char)(index*3U+0x33U);
}
static void invoke(void *target,size_t length,unsigned kind,unsigned flags,uint64_t residual)
{
    struct linuxdrv_usercopy_request r={.address=(uintptr_t)target,.length=length,
        .residual=UINT64_MAX,.kind=kind,.flags=flags};
    if(ioctl(fd,LINUXDRV_USERCOPY_REQUEST,&r))err(1,"user-copy ioctl");
    if(r.residual!=residual)errx(1,"residual %ju, expected %ju",(uintmax_t)r.residual,(uintmax_t)residual);
}
static unsigned char *mapping(void)
{
    void *p=mmap(NULL,page_size*5,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    if(p==MAP_FAILED)err(1,"mmap");return p;
}
static void check(const unsigned char *p,size_t n,unsigned kind)
{ for(size_t i=0;i<n;i++)if(p[i]!=expected(kind,i))errx(1,"payload kind=%u offset=%zu",kind,i); }
static void unchanged(const unsigned char *p,size_t n)
{ for(size_t i=0;i<n;i++)if(p[i]!=0xa5)errx(1,"failed/atomic copy changed offset=%zu",i); }
static void *worker(void *unused)
{
    unsigned char *p=mapping(),*target=p+page_size-17;size_t n;unsigned kind;
    (void)unused;
    for(unsigned round=0;round<16;round++) {
        kind=round%4;n=kind==3 ? 128 : 8193;
        memset(p,0xa5,page_size*5);invoke(target,n,kind,0,0);check(target,n,kind);
        unchanged(target-16,16);unchanged(target+n,16);
    }
    if(munmap(p,page_size*5))err(1,"munmap");return NULL;
}
int main(void)
{
    unsigned char *p,*target;pthread_t threads[4];pid_t child;int status,id;size_t n;
    page_size=(size_t)sysconf(_SC_PAGESIZE);if(page_size!=4096)errx(1,"test requires 4K pages");
    fd=open("/dev/linuxdrv_usercopy_test",O_RDWR);if(fd<0)err(1,"open user-copy test");
    for(unsigned i=0;i<4;i++)if(pthread_create(&threads[i],NULL,worker,NULL))errx(1,"pthread_create");
    for(unsigned i=0;i<4;i++)if(pthread_join(threads[i],NULL))errx(1,"pthread_join");
    p=mapping();target=p+page_size-16;
    memset(p,0xa5,page_size*5);
    invoke(target,128,3,LINUXDRV_USERCOPY_ATOMIC,128);unchanged(target,128);
    invoke(NULL,0,0,0,0);invoke(NULL,32,0,0,32);
    invoke((void *)(UINTPTR_MAX-15),32,0,0,32);
    if(mprotect(p+page_size,page_size,PROT_READ))err(1,"mprotect read-only");
    invoke(target,32,0,0,32);unchanged(target,32);
    if(mprotect(p+page_size,page_size,PROT_READ|PROT_WRITE))err(1,"mprotect restore");
    if(munmap(p+page_size,page_size))err(1,"unmap fault page");
    invoke(target,32,1,0,32);unchanged(target,16);
    if(mmap(p+page_size,page_size,PROT_READ|PROT_WRITE,MAP_FIXED|MAP_PRIVATE|MAP_ANON,-1,0)!=(void *)(p+page_size))err(1,"restore fault page");
    memset(p,0xa5,page_size*5);n=8193;
    child=fork();if(child<0)err(1,"fork");
    if(!child) {
        /* No write to the inherited mapping before ioctl: the native page
         * fault/pin path must resolve COW for the foreign kernel copy. */
        invoke(target,n,0,0,0);check(target,n,0);close(fd);_exit(0);
    }
    if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status))errx(1,"child copy failed");
    unchanged(p,page_size*5);
    id=kldfind("linuxdrv_usercopy_test.ko");if(id<0)err(1,"kldfind");
    errno=0;if(kldunload(id)!=-1 || errno!=EBUSY)errx(1,"open descriptor did not retain test KLD");
    invoke(target,128,3,0,0);check(target,128,3);
    if(munmap(p,page_size*5) || close(fd))err(1,"user-copy cleanup");
    puts("NATIVE_USERCOPY_LINUX_ELF_REAL_PROCESS_HEAP_RO_RW_STACK_UNALIGNED_FAULT_READONLY_COW_ATOMIC_PARALLEL_AND_BUSY_UNLOAD_PASS");
    return 0;
}
