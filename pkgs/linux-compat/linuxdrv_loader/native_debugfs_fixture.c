/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux ELF, read-only native filesystem qualification only.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_debugfs_fixture";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
#define VERSION(n) {LDRV_FS_CRC_##n,#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(debugfs_create_dir),VERSION(debugfs_create_file),VERSION(debugfs_remove),VERSION(simple_open),VERSION(default_llseek),
    {LDRV_ABI_CRC___check_object_size,"__check_object_size"},{LDRV_ABI_CRC__copy_to_user,"_copy_to_user"},
    {0x6b790009,"fixture_debugfs_mode"},{0x6b79000a,"fixture_debugfs_exit"}
};
extern void *__this_module;
extern void *debugfs_create_dir(const char *,void *),*debugfs_create_file(const char *,unsigned short,void *,void *,const void *);
extern void debugfs_remove(void *);
extern int simple_open(void *,void *),fixture_debugfs_mode(void);
extern long long default_llseek(void *,long long,int);
extern void fixture_debugfs_exit(void),__check_object_size(const void *,unsigned long,_Bool);
extern unsigned long _copy_to_user(void *,const void *,unsigned long);
static void *directory;
static unsigned char bytes[8193];
static long read_bytes(void *file,void *user,unsigned long count,long long *position)
{
    void *inode=*(void **)((char *)file+LDRV_FS_FILE_F_INODE);
    if(simple_open(inode,file) || *(void **)((char *)file+LDRV_FS_FILE_PRIVATE_DATA)!=bytes ||
        default_llseek(file,0,1)!=*position || *position<0)return -22;
    if((unsigned long)*position>=sizeof(bytes))return 0;
    if(count>sizeof(bytes)-(unsigned long)*position)count=sizeof(bytes)-(unsigned long)*position;
    __check_object_size(bytes+*position,count,1);
    if(_copy_to_user(user,bytes+*position,count))return -14;
    *position+=(long long)count;return (long)count;
}
struct ops {
    const void *owner;unsigned flags,padding;
    long long (*seek)(void *,long long,int);
    long (*read)(void *,void *,unsigned long,long long *);
    unsigned char gap[LDRV_FS_FOPS_OPEN-LDRV_FS_FOPS_READ-8];
    int (*open)(void *,void *);
    unsigned char tail[LDRV_FS_FOPS_SIZE-LDRV_FS_FOPS_OPEN-8];
};
_Static_assert(sizeof(struct ops)==LDRV_FS_FOPS_SIZE,"file operations size");
_Static_assert(__builtin_offsetof(struct ops,open)==LDRV_FS_FOPS_OPEN,"file operations open");
static const struct ops operations={.owner=&__this_module,.seek=default_llseek,.read=read_bytes,.open=simple_open};
int init_module(void)
{
    void *file;
    for(unsigned i=0;i<sizeof(bytes);i++)bytes[i]=(unsigned char)(i*17U+3U);
    directory=debugfs_create_dir("t2fs",(void *)0);
    if(!directory || (unsigned long)directory>=(unsigned long)-4095)return -12;
    file=debugfs_create_file("buffer_struct",0400,directory,bytes,&operations);
    if(!file || (unsigned long)file>=(unsigned long)-4095) { debugfs_remove(directory);directory=0;return -12; }
    if(fixture_debugfs_mode())return -5; /* Loader must clean these without exit. */
    return 0;
}
void cleanup_module(void)
{ debugfs_remove(directory);directory=0;fixture_debugfs_exit(); }
