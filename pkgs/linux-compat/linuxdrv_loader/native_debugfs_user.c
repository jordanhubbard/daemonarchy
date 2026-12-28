/*- SPDX-License-Identifier: BSD-2-Clause
 * Native read-only filesystem client; no Linux userspace emulation.
 */
#include <sys/types.h>
#include <sys/uio.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/linker.h>
#include <sys/sysctl.h>
#include <assert.h>
#include <errno.h>
#include <err.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int descriptor;
static void verify(const unsigned char *p,size_t size,size_t offset)
{ for(size_t i=0;i<size;i++)if(p[i]!=(unsigned char)((i+offset)*17U+3U))errx(1,"foreign filesystem data mismatch at %zu",offset+i); }
static unsigned counter(const char *name)
{ unsigned v;size_t n=sizeof(v);if(sysctlbyname(name,&v,&n,NULL,0) || n!=sizeof(v))err(1,"filesystem counter %s",name);return v; }
static void *parallel(void *argument)
{
    unsigned char bytes[8200];unsigned id=(unsigned)(uintptr_t)argument;
    for(unsigned i=0;i<16;i++) {
        size_t offset=(i*19U+id*37U)%1024U,n=8193-offset;
        memset(bytes,0xa5,sizeof(bytes));
        if(pread(descriptor,bytes+1,n,(off_t)offset)!=(ssize_t)n)err(1,"foreign parallel pread");
        verify(bytes+1,n,offset);if(bytes[0]!=0xa5 || bytes[n+1]!=0xa5)errx(1,"foreign read guard changed");
    }
    return NULL;
}
static void mapped_fault(void)
{
    long page=sysconf(_SC_PAGESIZE);unsigned char *p;
    if(page<=0)errx(1,"page size");
    p=mmap(NULL,(size_t)page*2,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);if(p==MAP_FAILED)err(1,"mmap");
    memset(p,0xa5,(size_t)page*2);
    if(mprotect(p+page,(size_t)page,PROT_READ))err(1,"mprotect");
    errno=0;if(pread(descriptor,p+page-17,64,0)!=-1 || errno!=EFAULT)errx(1,"read-only destination not refused");
    for(size_t i=0;i<(size_t)page*2;i++)if(p[i]!=0xa5)errx(1,"faulted filesystem read changed bytes");
    if(munmap(p,(size_t)page*2))err(1,"munmap");
}
static void busy_mount(void)
{
    int id=kldfind("linuxdrv_debugfs.ko");if(id<0)err(1,"find filesystem module");
    errno=0;if(kldunload(id)!=-1 || errno!=EBUSY)errx(1,"mounted filesystem module unload not refused");
}
int main(int argc,char **argv)
{
    const char *mountpoint="/debugfs";struct iovec options[6];char file[256];int empty,fixture;
    pthread_t threads[4];struct stat st;unsigned char first[1003],second[900];struct iovec read_vectors[3];
    if(argc!=2 || (strcmp(argv[1],"--empty") && strcmp(argv[1],"--read")))errx(1,"usage: native_debugfs_user --empty|--read");
    empty=!strcmp(argv[1],"--empty");
    if(mkdir(mountpoint,0700) && errno!=EEXIST)err(1,"mkdir");
    options[0]=(struct iovec){"fstype",7};options[1]=(struct iovec){"ldrvdebugfs",sizeof("ldrvdebugfs")};
    options[2]=(struct iovec){"fspath",7};options[3]=(struct iovec){(void *)mountpoint,strlen(mountpoint)+1};
    options[4]=(struct iovec){"from",5};options[5]=(struct iovec){"ldrvdebugfs",sizeof("ldrvdebugfs")};
    if(nmount(options,6,MNT_RDONLY|MNT_NOSUID|MNT_NOEXEC))err(1,"mount native driver filesystem");
    if(!empty) {
        if(snprintf(file,sizeof(file),"%s/t2fs/buffer_struct",mountpoint)>=(int)sizeof(file))errx(1,"path too long");
        descriptor=open(file,O_RDONLY);if(descriptor<0)err(1,"open relocated Linux file");
        if(fstat(descriptor,&st) || (st.st_mode&0777)!=0400 || st.st_uid!=0 || !S_ISREG(st.st_mode))errx(1,"file metadata mismatch");
        for(unsigned i=0;i<4;i++)if(pthread_create(&threads[i],NULL,parallel,(void *)(uintptr_t)i))errx(1,"pthread_create");
        for(unsigned i=0;i<4;i++)if(pthread_join(threads[i],NULL))errx(1,"pthread_join");
        if(lseek(descriptor,7,SEEK_SET)!=7 || read(descriptor,first,523)!=523)err(1,"seek/read");verify(first,523,7);
        if(lseek(descriptor,0,SEEK_SET))err(1,"rewind");
        read_vectors[0]=(struct iovec){first,sizeof(first)};read_vectors[1]=(struct iovec){NULL,0};read_vectors[2]=(struct iovec){second,sizeof(second)};
        if(readv(descriptor,read_vectors,3)!=(ssize_t)(sizeof(first)+sizeof(second)))err(1,"readv");
        verify(first,sizeof(first),0);verify(second,sizeof(second),sizeof(first));mapped_fault();
        fixture=kldfind("linuxdrv_debugfs_test.ko");if(fixture<0 || kldunload(fixture))err(1,"unload foreign filesystem fixture");
        errno=0;if(pread(descriptor,first,1,0)!=-1 || (errno!=ENXIO && errno!=EIO && errno!=EBADF && errno!=ENOENT))errx(1,"removed foreign file not revoked");
        if(close(descriptor))err(1,"close revoked file");
    }
    if(counter("compat.linuxdrv.debugfs_entry_count") || counter("compat.linuxdrv.debugfs_owner_count") || counter("compat.linuxdrv.debugfs_file_count"))errx(1,"filesystem objects retained");
    busy_mount();if(unmount(mountpoint,0))err(1,"unmount");
    puts(empty ? "NATIVE_DEBUGFS_EMPTY_MOUNT_BUSY_REFUSAL_AND_UNMOUNT_PASS" :
        "NATIVE_DEBUGFS_REAL_PROCESS_UNALIGNED_PARALLEL_READV_SEEK_FAULT_REVOCATION_AND_MOUNT_BUSY_PASS");return 0;
}
