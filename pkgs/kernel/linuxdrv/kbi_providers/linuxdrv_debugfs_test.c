/*- SPDX-License-Identifier: BSD-2-Clause
 * Native-publication model and relocated callback ownership, not a filesystem
 * or process-copy qualification. User buffers here are ordinary host memory.
 */
#define _DEFAULT_SOURCE
#include "../include/linuxdrv_debugfs.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_debugfs_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define F(n) LDRV_FS_##n
struct publication { struct publication *parent;void *entry;unsigned children; };
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static unsigned published,withdrawn;
static int publish_error,block_read,read_entered,release_read,block_withdraw,withdraw_entered,release_withdraw;
static void *blocked_entry;
static const char content[]="abcdefghijklmnopqrstuvwxyz0123456789";
static void wp(void *p,unsigned o,const void *v) { memcpy((char *)p+o,&v,sizeof(v)); }
static void *rp(const void *p,unsigned o) { void *v;memcpy(&v,(const char *)p+o,sizeof(v));return v; }
static int64_t pos(const void *p,unsigned o) { int64_t v;memcpy(&v,(const char *)p+o,sizeof(v));return v; }
static int publish(int directory,const char *name,unsigned mode,void *parent,void *entry,void **out)
{
    struct publication *p;
    assert(name && *name && entry && (directory ? mode==0755 : !(mode&~0444U)));
    if(publish_error)return publish_error;
    p=calloc(1,sizeof(*p));assert(p);p->parent=parent;p->entry=entry;
    pthread_mutex_lock(&gate);if(parent)p->parent->children++;published++;pthread_mutex_unlock(&gate);*out=p;return 0;
}
static void withdraw(void *cookie)
{
    struct publication *p=cookie;
    pthread_mutex_lock(&gate);
    if(block_withdraw && p->entry==blocked_entry) {
        withdraw_entered=1;pthread_cond_broadcast(&changed);
        while(!release_withdraw)pthread_cond_wait(&changed,&gate);
    }
    assert(!p->children);if(p->parent) { assert(p->parent->children);p->parent->children--; }
    withdrawn++;pthread_mutex_unlock(&gate);free(p);
}
static const struct linuxdrv_debugfs_backend backend={1,sizeof(backend),publish,withdraw};
static int read_mode;
static int64_t read_data(void *file,void *user,size_t n,int64_t *offset)
{
    const char *data=rp(file,F(FILE_PRIVATE_DATA));size_t left;
    assert(data==content);
    pthread_mutex_lock(&gate);
    if(block_read) {
        read_entered=1;pthread_cond_broadcast(&changed);
        while(!release_read)pthread_cond_wait(&changed,&gate);
    }
    pthread_mutex_unlock(&gate);
    if(read_mode) { *offset=999;return read_mode==1 ? -14 : (int64_t)n+1; }
    if(*offset<0)return -22;
    if((uint64_t)*offset>=sizeof(content)-1)return 0;
    left=sizeof(content)-1-(size_t)*offset;if(n>left)n=left;
    memcpy(user,data+*offset,n);*offset+=(int64_t)n;return (int64_t)n;
}
static void operations(unsigned char *fops,const void *read,unsigned flags)
{
    memset(fops,0,F(FOPS_SIZE));wp(fops,F(FOPS_OPEN),(const void *)linuxdrv_simple_open);
    wp(fops,F(FOPS_LLSEEK),(const void *)linuxdrv_default_llseek);wp(fops,F(FOPS_READ),read);
    memcpy(fops+F(FOPS_FOP_FLAGS),&flags,sizeof(flags));
}
static int error_pointer(const void *p) { return (int)(intptr_t)p; }
static void seek_tests(void)
{
    unsigned char ops[F(FOPS_SIZE)];void *dir,*node,*file,*inode,*bad=(void *)(uintptr_t)1;
    operations(ops,(const void *)read_data,0);
    dir=linuxdrv_debugfs_create_dir("seek",NULL);assert((uintptr_t)dir<(uintptr_t)-4095);
    node=linuxdrv_debugfs_create_file("data",0400,dir,(void *)content,ops);assert((uintptr_t)node<(uintptr_t)-4095);
    assert(!linuxdrv_debugfs_file_open(node,10,&file,&inode));
    assert(!linuxdrv_simple_open(inode,file) && rp(file,F(FILE_PRIVATE_DATA))==content);
    assert(linuxdrv_simple_open(NULL,file)==-22 && linuxdrv_simple_open(file,inode)==-22);
    assert(linuxdrv_default_llseek(file,5,0)==5 && linuxdrv_default_llseek(file,2,1)==7);
    assert(linuxdrv_default_llseek(file,-3,2)==7 && linuxdrv_default_llseek(file,0,1)==7);
    assert(linuxdrv_default_llseek(file,-1,0)==-22 && pos(file,F(FILE_F_POS))==7);
    assert(linuxdrv_default_llseek(file,9,3)==9 && linuxdrv_default_llseek(file,10,3)==-6);
    assert(linuxdrv_default_llseek(file,9,4)==10 && linuxdrv_default_llseek(file,10,4)==-6);
    assert(linuxdrv_default_llseek(file,0,5)==-22 && pos(file,F(FILE_F_POS))==10);
    assert(linuxdrv_default_llseek(file,INT64_MAX,0)==INT64_MAX);
    assert(linuxdrv_default_llseek(file,1,1)==-22 && pos(file,F(FILE_F_POS))==INT64_MAX);
    wp(file,F(FILE_F_INODE),bad);assert(linuxdrv_default_llseek(file,0,0)==-22);wp(file,F(FILE_F_INODE),inode);
    assert(linuxdrv_debugfs_runtime_fini()==-16);
    assert(!linuxdrv_debugfs_file_close(file) && linuxdrv_debugfs_file_close(file)==-22);
    linuxdrv_debugfs_remove(node);
    operations(ops,(const void *)read_data,F(FOP_UNSIGNED_OFFSET));
    node=linuxdrv_debugfs_create_file("unsigned",0400,dir,NULL,ops);assert((uintptr_t)node<(uintptr_t)-4095);
    assert(!linuxdrv_debugfs_file_open(node,10,&file,&inode));
    wp(file,F(FILE_PRIVATE_DATA),content);assert(!linuxdrv_simple_open(inode,file) && rp(file,F(FILE_PRIVATE_DATA))==content);
    assert(linuxdrv_default_llseek(file,INT64_MAX,0)==INT64_MAX);
    assert(linuxdrv_default_llseek(file,1,1)==INT64_MIN && pos(file,F(FILE_F_POS))==INT64_MIN);
    assert(!linuxdrv_debugfs_file_close(file));linuxdrv_debugfs_remove(dir);
}
static void admission_tests(void)
{
    unsigned char ops[F(FOPS_SIZE)];void *dir,*node;char name[130];
    operations(ops,(const void *)read_data,0);
    assert(error_pointer(linuxdrv_debugfs_create_dir("",NULL))==-22);
    assert(error_pointer(linuxdrv_debugfs_create_dir("..",NULL))==-22);
    assert(error_pointer(linuxdrv_debugfs_create_dir("bad/name",NULL))==-22);
    memset(name,'x',sizeof(name));name[129]=0;
    assert(error_pointer(linuxdrv_debugfs_create_dir(name,NULL))==-36);
    publish_error=-12;assert(error_pointer(linuxdrv_debugfs_create_dir("failed",NULL))==-12);publish_error=0;
    assert(!linuxdrv_debugfs_entry_count());
    dir=linuxdrv_debugfs_create_dir("admission",NULL);assert((uintptr_t)dir<(uintptr_t)-4095);
    assert(error_pointer(linuxdrv_debugfs_create_dir("admission",NULL))==-17);
    assert(error_pointer(linuxdrv_debugfs_create_file("write",0600,dir,(void *)content,ops))==-95);
    wp(ops,F(FOPS_WRITE),(const void *)read_data);
    assert(error_pointer(linuxdrv_debugfs_create_file("write",0400,dir,(void *)content,ops))==-95);wp(ops,F(FOPS_WRITE),NULL);
    node=linuxdrv_debugfs_create_file("data",0400,dir,(void *)content,ops);assert((uintptr_t)node<(uintptr_t)-4095);
    { char b[48]={0};int64_t at=2;
      assert(linuxdrv_debugfs_read(node,b,5,&at)==5 && at==7 && !memcmp(b,"cdefg",5));
      assert(linuxdrv_debugfs_read(node,b,0,&at)==0 && at==7);
      read_mode=1;assert(linuxdrv_debugfs_read(node,b,5,&at)==-14 && at==7);
      read_mode=2;assert(linuxdrv_debugfs_read(node,b,5,&at)==-75 && at==7);read_mode=0;
      at=-1;assert(linuxdrv_debugfs_read(node,b,5,&at)==-22);
    }
    linuxdrv_debugfs_remove(dir);linuxdrv_debugfs_remove(dir);linuxdrv_debugfs_remove(NULL);linuxdrv_debugfs_remove((void *)(intptr_t)-19);
    { char b[1];int64_t at=0;assert(linuxdrv_debugfs_read(node,b,1,&at)==-19); }
    assert(!linuxdrv_debugfs_entry_count() && !linuxdrv_debugfs_file_count());
}
static void *reader(void *node)
{ char b[8];int64_t at=0;assert(linuxdrv_debugfs_read(node,b,sizeof(b),&at)==8 && at==8);return NULL; }
static void *remover(void *node) { linuxdrv_debugfs_remove(node);return NULL; }
static void await_zero_entries(void)
{
    struct timespec delay={0,1000000};unsigned rounds;
    for(rounds=0;rounds<5000 && linuxdrv_debugfs_entry_count();rounds++)nanosleep(&delay,NULL);
    assert(!linuxdrv_debugfs_entry_count());
}
static void concurrent_tests(void)
{
    unsigned char ops[F(FOPS_SIZE)];void *dir,*node;pthread_t a,b;
    operations(ops,(const void *)read_data,0);
    dir=linuxdrv_debugfs_create_dir("drain",NULL);node=linuxdrv_debugfs_create_file("data",0400,dir,(void *)content,ops);
    block_read=1;read_entered=release_read=0;assert(!pthread_create(&a,NULL,reader,node));
    pthread_mutex_lock(&gate);while(!read_entered)pthread_cond_wait(&changed,&gate);pthread_mutex_unlock(&gate);
    assert(!pthread_create(&b,NULL,remover,dir));await_zero_entries();assert(linuxdrv_debugfs_file_count()==1);
    pthread_mutex_lock(&gate);release_read=1;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&gate);
    assert(!pthread_join(a,NULL) && !pthread_join(b,NULL));block_read=0;
    dir=linuxdrv_debugfs_create_dir("parallel-remove",NULL);node=linuxdrv_debugfs_create_file("data",0400,dir,(void *)content,ops);
    block_withdraw=1;blocked_entry=node;withdraw_entered=release_withdraw=0;
    assert(!pthread_create(&a,NULL,remover,node));
    pthread_mutex_lock(&gate);while(!withdraw_entered)pthread_cond_wait(&changed,&gate);pthread_mutex_unlock(&gate);
    assert(!pthread_create(&b,NULL,remover,dir));await_zero_entries();
    pthread_mutex_lock(&gate);release_withdraw=1;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&gate);
    assert(!pthread_join(a,NULL) && !pthread_join(b,NULL));block_withdraw=0;
}
static size_t owner_fixture(unsigned char *elf,size_t capacity)
{
    size_t used=build_synthetic_ko(elf,capacity,linuxdrv_host_elf_machine(),"debugfs-owner","GPL v2","6.12.6 SMP","debugfs_create_dir",NULL);
    struct t_ehdr *eh=(void *)elf;struct t_shdr *sh=(void *)(elf+eh->e_shoff);size_t offset=(used+7)&~(size_t)7;
    struct t_rela *relocation=(void *)(elf+sh[2].sh_offset);unsigned char *code=elf+offset;uint64_t address=(uintptr_t)read_data;
    struct t_shdr sections[11];struct t_ehdr header=*eh;size_t names,record,table;uint64_t crc=F(CRC_debugfs_create_dir);
    assert(offset+24<capacity);memset(code,0,24);sh[1].sh_offset=offset;sh[1].sh_size=24;
    relocation->r_offset=16;relocation->r_addend=0;relocation->r_info=(4ULL<<32)|(linuxdrv_host_elf_machine()==LINUXDRV_EM_AARCH64 ? 257ULL : 1ULL);
    if(linuxdrv_host_elf_machine()==LINUXDRV_EM_AARCH64) {
        uint32_t a=0x58000050,b=0xd61f0200;memcpy(code,&a,4);memcpy(code+4,&b,4);memcpy(code+8,&address,8);
    } else { code[0]=0x48;code[1]=0xb8;memcpy(code+2,&address,8);code[10]=0xff;code[11]=0xe0; }
    names=offset+24;memset(sections,0,sizeof(sections));memcpy(sections,sh,10*sizeof(*sh));
    memcpy(elf+names,elf+sections[9].sh_offset,sections[9].sh_size);memcpy(elf+names+sections[9].sh_size,"__versions",11);
    sections[10].sh_name=(uint32_t)sections[9].sh_size;sections[9].sh_offset=names;sections[9].sh_size+=11;
    record=(names+sections[9].sh_size+7)&~(size_t)7;table=record+64;assert(table+sizeof(sections)<capacity);
    memset(elf+record,0,64);memcpy(elf+record,&crc,8);memcpy(elf+record+8,"debugfs_create_dir",19);
    sections[10].sh_type=1;sections[10].sh_offset=record;sections[10].sh_size=64;sections[10].sh_addralign=8;
    memcpy(elf+table,sections,sizeof(sections));header.e_shoff=table;header.e_shnum=11;memcpy(elf,&header,sizeof(header));return table+sizeof(sections);
}
static void managed_owner_test(unsigned remove_first)
{
    unsigned char elf[8192],ops[F(FOPS_SIZE)];char digest[65],b[8];int64_t at=0;
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_kbi_provider model=*linuxdrv_debugfs_provider_get();struct linuxdrv_symbol symbols[5];
    size_t length=owner_fixture(elf,sizeof(elf));void *dir,*node;
    /* Host-machine callback stubs only; this is not a Linux x86 execution claim. */
    memcpy(symbols,model.syms,sizeof(symbols));for(unsigned i=0;i<5;i++)symbols[i].required_machine=linuxdrv_host_elf_machine();
    model.syms=symbols;model.required_machine=linuxdrv_host_elf_machine();model.active_modules=0;
    assert(ctx && !linuxdrv_loader_register_provider(ctx,&model));assert(!linuxdrv_loader_set_unload_priority(&model,120));
    linuxdrv_sha256_hex(elf,length,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_elf_load_buffer(ctx,elf,length,"",0,&module));assert(module && model.active_modules==1);
    operations(ops,module->exec_base,0);
    dir=linuxdrv_debugfs_create_dir_for(module->exec_base,"owned",NULL);assert((uintptr_t)dir<(uintptr_t)-4095);
    node=linuxdrv_debugfs_create_file_for(module->exec_base,"data",0400,dir,(void *)content,ops);assert((uintptr_t)node<(uintptr_t)-4095);
    assert(linuxdrv_debugfs_owner_count()==1 && linuxdrv_debugfs_read(node,b,8,&at)==8 && at==8);
    if(remove_first)linuxdrv_debugfs_remove(dir);
    assert(!linuxdrv_module_unload(module));assert(!model.active_modules && !linuxdrv_debugfs_owner_count() && !linuxdrv_debugfs_entry_count());
    assert(!linuxdrv_loader_ctx_destroy(ctx));assert(!linuxdrv_loader_set_unload_priority(&model,0));
}
int main(void)
{
    assert(!linuxdrv_debugfs_runtime_init(&backend));admission_tests();seek_tests();concurrent_tests();managed_owner_test(0);managed_owner_test(1);
    assert(!linuxdrv_debugfs_entry_count() && !linuxdrv_debugfs_file_count() && !linuxdrv_debugfs_owner_count());
    assert(published==withdrawn);assert(!linuxdrv_debugfs_runtime_fini());
    puts("PASS: read-only debugfs publication/rollback, measured file helpers and offsets, concurrent read/removal and parent/child withdrawal, relocated owner cleanup");return 0;
}
