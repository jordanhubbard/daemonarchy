/*- SPDX-License-Identifier: BSD-2-Clause */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/linker.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "vm_test_protocol.h"
static int fd;
static struct linuxdrv_vm_test_request request(unsigned operation,unsigned which)
{
    struct linuxdrv_vm_test_request r={.operation=operation,.which=which};
    if(ioctl(fd,LINUXDRV_VM_TEST_REQUEST,&r))err(1,"VM ioctl %u",operation);
    if(r.exits || r.removes)errx(1,"foreign exit/remove ran while mapping retained");
    return r;
}
static void refused(off_t offset,size_t length,int prot)
{
    void *p=mmap(NULL,length,prot,MAP_SHARED,fd,offset);
    if(p!=MAP_FAILED)errx(1,"invalid mapping admitted offset=%jd length=%zu prot=%d",(intmax_t)offset,length,prot);
}
int main(void)
{
    volatile unsigned *dma,*bar;int id,pipes[2],status=0;pid_t child;char byte;
    if(sysconf(_SC_PAGESIZE)!=4096)errx(1,"4K pages required");
    fd=open("/dev/linuxdrv_vm_test",O_RDWR);if(fd<0)err(1,"open VM probe");
    refused(0,4096,PROT_READ|PROT_EXEC);refused(8192,4096,PROT_READ|PROT_WRITE);
    refused(0x200000,4096,PROT_READ);refused(0x300000,4096,PROT_READ);
    if(request(3,0).mappings)errx(1,"failed mapping leaked");
    dma=mmap(NULL,8192,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(dma==MAP_FAILED)err(1,"coherent mmap");
    bar=mmap(NULL,4096,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0x100000);
    if(bar==MAP_FAILED)err(1,"WC BAR mmap");
    if(dma[0]!=0x1234abcd || bar[0]!=0x5678abcd)errx(1,"initial native payload");
    dma[0]=0xabcddcba;bar[0]=0x76543210;__asm__ volatile("mfence":::"memory");
    if(request(0,0).value!=dma[0] || request(0,1).value!=bar[0])errx(1,"native/user alias mismatch");
    (void)request(2,0);(void)request(1,0);
    dma[1024]=0x5432abcd;if(dma[1024]!=0x5432abcd)errx(1,"retired coherent page lost");
    refused(0,4096,PROT_READ|PROT_WRITE); /* Retired memory cannot be newly mapped. */
    if(request(3,0).mappings!=2)errx(1,"mapping count before fork");
    id=kldfind("linuxdrv_vm_test");if(id<0)err(1,"kldfind");
    if(close(fd))err(1,"close mapped descriptor");
    if(kldunload(id)==0 || errno!=EBUSY)errx(1,"test KLD unload admitted while mappings retained");
    if(pipe(pipes))err(1,"pipe");child=fork();if(child<0)err(1,"fork");
    if(!child) {
        close(pipes[1]);if(read(pipes[0],&byte,1)!=1)_exit(2);
        if(dma[1024]!=0x5432abcd || bar[0]!=0x76543210)_exit(3);
        dma[0]=0x13572468;bar[0]=0x24681357;__asm__ volatile("mfence":::"memory");
        if(munmap((void *)dma,8192) || munmap((void *)bar,4096))_exit(4);
        _exit(0);
    }
    close(pipes[0]);
    if(munmap((void *)dma,8192) || munmap((void *)bar,4096))err(1,"parent munmap");
    fd=open("/dev/linuxdrv_vm_test",O_RDWR);if(fd<0)err(1,"reopen VM probe");
    if(request(3,0).mappings!=2)errx(1,"fork lost pager references");
    (void)request(2,0);
    if(write(pipes[1],"x",1)!=1)err(1,"release child");close(pipes[1]);
    if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status))errx(1,"child mapping test failed status=%d",status);
    if(request(3,0).mappings)errx(1,"last unmap retained mapping");
    if(close(fd))err(1,"final close");
    if(kldunload(id))err(1,"unload drained VM probe");
    puts("NATIVE_VM_PROCESS_DMA_WC_BAR_CLOSE_FORK_RETIRE_PREEXIT_PASS");return 0;
}
