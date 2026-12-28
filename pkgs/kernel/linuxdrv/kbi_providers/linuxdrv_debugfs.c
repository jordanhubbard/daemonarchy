/*- SPDX-License-Identifier: BSD-2-Clause
 * Read-only foreign debugfs with native publication and owned file images.
 * Never hold operations across backend withdrawal: it drains foreign readers.
 */
#include "../include/linuxdrv_debugfs.h"
#include "linuxdrv_debugfs_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/condvar.h>
#include <sys/sx.h>
#include <sys/proc.h>
#ifdef __amd64__
#include <machine/cpufunc.h>
#endif
MALLOC_DEFINE(M_LDRV_DEBUGFS,"linuxdrv debugfs","Foreign read-only filesystem objects");
#define ALLOC(n) malloc((n),M_LDRV_DEBUGFS,M_WAITOK|M_ZERO)
#define FREE(p) free((p),M_LDRV_DEBUGFS)
#define REQUIRE(c) KASSERT((c),("linuxdrv debugfs: " #c))
static struct sx operations;
static struct mtx gate;
static struct cv changed;
#define INODE_LOCK struct sx
#define INODE_INIT(p) sx_init(p,"linuxdrv debugfs inode")
#define INODE_FINI(p) sx_destroy(p)
#define INODE_ENTER(p) sx_xlock(p)
#define INODE_LEAVE(p) sx_xunlock(p)
static void enter(void) { sx_xlock(&operations); }
static void leave(void) { sx_xunlock(&operations); }
static void lock(void) { mtx_lock(&gate); }
static void unlock(void) { mtx_unlock(&gate); }
static void wait_changed(void) { cv_wait(&changed,&gate); }
static void wake_changed(void) { cv_broadcast(&changed); }
#else
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ALLOC(n) calloc(1,(n))
#define FREE(p) free(p)
#define REQUIRE(c) assert(c)
static pthread_mutex_t operations,gate;
static pthread_cond_t changed;
#define INODE_LOCK pthread_mutex_t
#define INODE_INIT(p) REQUIRE(!pthread_mutex_init(p,NULL))
#define INODE_FINI(p) REQUIRE(!pthread_mutex_destroy(p))
#define INODE_ENTER(p) REQUIRE(!pthread_mutex_lock(p))
#define INODE_LEAVE(p) REQUIRE(!pthread_mutex_unlock(p))
static void enter(void) { REQUIRE(!pthread_mutex_lock(&operations)); }
static void leave(void) { REQUIRE(!pthread_mutex_unlock(&operations)); }
static void lock(void) { REQUIRE(!pthread_mutex_lock(&gate)); }
static void unlock(void) { REQUIRE(!pthread_mutex_unlock(&gate)); }
static void wait_changed(void) { REQUIRE(!pthread_cond_wait(&changed,&gate)); }
static void wake_changed(void) { REQUIRE(!pthread_cond_broadcast(&changed)); }
#endif
#define FS(n) LDRV_FS_##n
#define ACTIVE 1U
#define CLOSING 2U
#define CLOSED 3U
struct fs_owner {
    struct linuxdrv_callback_ref *identity;
    struct linuxdrv_cleanup *cleanup;
    uintptr_t site;
    unsigned closing;
    struct fs_owner *next;
};
struct fs_entry {
    char name[LINUXDRV_DEBUGFS_NAME_MAX+1];
    struct fs_entry *parent,*next,*closing_next;
    struct fs_owner *owner;
    void *publication,*retiring,*data;
    const void *fops,*read;
    unsigned state,directory,mode,depth,active,views,flags;
    INODE_LOCK inode;
};
struct fs_file {
    _Alignas(8) unsigned char file[FS(FILE_SIZE)],inode[FS(INODE_SIZE)];
    struct fs_entry *entry;
    unsigned references,closing;
    struct fs_file *next;
};
static struct fs_owner *owners;
static struct fs_entry *entries;
static struct fs_file *files;
static const struct linuxdrv_debugfs_backend *backend;
static unsigned ready,entry_count,owner_count,file_count;
static int sleepable(void)
{
#ifdef _KERNEL
    if(cold || curthread->td_critnest || curthread->td_intr_nesting_level)return 0;
#ifdef __amd64__
    if(!(read_rflags()&0x200))return 0;
#endif
#endif
    return 1;
}
static void fatal(void)
{
#ifdef _KERNEL
    panic("linuxdrv: debugfs removal outside the admitted profile");
#else
    fputs("linuxdrv: debugfs removal outside the admitted profile\n",stderr);abort();
#endif
}
static void *get_pointer(const void *p,unsigned offset)
{ void *v;memcpy(&v,(const unsigned char *)p+offset,sizeof(v));return v; }
static void put_pointer(void *p,unsigned offset,const void *v)
{ memcpy((unsigned char *)p+offset,&v,sizeof(v)); }
static uint32_t get_u32(const void *p,unsigned offset)
{ uint32_t v;memcpy(&v,(const unsigned char *)p+offset,sizeof(v));return v; }
static int64_t get_i64(const void *p,unsigned offset)
{ int64_t v;memcpy(&v,(const unsigned char *)p+offset,sizeof(v));return v; }
static void put_i64(void *p,unsigned offset,int64_t v)
{ memcpy((unsigned char *)p+offset,&v,sizeof(v)); }
static struct fs_entry *find_entry(const void *token)
{ struct fs_entry *e;for(e=entries;e && e!=token;e=e->next) {}return e; }
static int descendant(const struct fs_entry *e,const struct fs_entry *root)
{ for(;e;e=e->parent)if(e==root)return 1;return 0; }
static int copy_name(char *to,const char *from)
{
    unsigned i;if(!from || !from[0])return -22;
    for(i=0;i<=LINUXDRV_DEBUGFS_NAME_MAX;i++) {
        unsigned char c=(unsigned char)from[i];
        if(!c) { to[i]=0;return (!strcmp(to,".") || !strcmp(to,"..")) ? -22 : 0; }
        if(c=='/' || c<0x20 || c>=0x7f)return -22;
        to[i]=(char)c;
    }
    return -36;
}
unsigned linuxdrv_debugfs_entry_count(void) { return __atomic_load_n(&entry_count,__ATOMIC_ACQUIRE); }
unsigned linuxdrv_debugfs_owner_count(void) { return __atomic_load_n(&owner_count,__ATOMIC_ACQUIRE); }
unsigned linuxdrv_debugfs_file_count(void) { return __atomic_load_n(&file_count,__ATOMIC_ACQUIRE); }
int linuxdrv_debugfs_runtime_init(const struct linuxdrv_debugfs_backend *b)
{
    if(ready)return -16;
    if(!b || b->version!=LINUXDRV_DEBUGFS_BACKEND_ABI || b->size!=sizeof(*b) || !b->publish || !b->withdraw)return -22;
#ifdef _KERNEL
    sx_init(&operations,"linuxdrv debugfs operations");mtx_init(&gate,"linuxdrv debugfs state",NULL,MTX_DEF);cv_init(&changed,"ldrvfs");
#else
    REQUIRE(!pthread_mutex_init(&operations,NULL));REQUIRE(!pthread_mutex_init(&gate,NULL));REQUIRE(!pthread_cond_init(&changed,NULL));
#endif
    backend=b;ready=1;return 0;
}
int linuxdrv_debugfs_runtime_fini(void)
{
    struct fs_entry *e,*next;
    if(!ready || !sleepable())return -11;
    enter();lock();
    if(entry_count || owner_count || file_count || linuxdrv_debugfs_provider_get()->active_modules) {
        unlock();leave();return -16;
    }
    for(e=entries;e;e=e->next)if(e->state!=CLOSED || e->active || e->views || e->owner) {
        unlock();leave();return -16;
    }
    e=entries;entries=NULL;backend=NULL;ready=0;unlock();leave();
    while(e) { next=e->next;INODE_FINI(&e->inode);FREE(e);e=next; }
#ifdef _KERNEL
    cv_destroy(&changed);mtx_destroy(&gate);sx_destroy(&operations);
#else
    REQUIRE(!pthread_cond_destroy(&changed));REQUIRE(!pthread_mutex_destroy(&gate));REQUIRE(!pthread_mutex_destroy(&operations));
#endif
    return 0;
}
/* Mark under operations, then release it before a backend drains readers.
 * Closed handles remain tombstones until owner cleanup, including through exit. */
static void close_tree(struct fs_entry *root)
{
    struct fs_entry *e,*list=NULL;unsigned depth;
    enter();lock();
    while(root->state==CLOSING) { unlock();leave();lock();while(root->state==CLOSING)wait_changed();unlock();enter();lock(); }
    if(root->state!=ACTIVE) { unlock();leave();return; }
    for(e=entries;e;e=e->next)if(e->state==ACTIVE && descendant(e,root)) {
        e->state=CLOSING;e->retiring=e->publication;e->publication=NULL;e->closing_next=list;list=e;
        REQUIRE(entry_count);__atomic_sub_fetch(&entry_count,1,__ATOMIC_RELEASE);
    }
    unlock();leave();
    for(depth=LINUXDRV_DEBUGFS_MAX_DEPTH;depth;depth--)for(e=list;e;e=e->closing_next)if(e->depth==depth) {
        struct fs_entry *child;
        /* A concurrent remover may already own a descendant's withdrawal.
         * Its native publication must disappear before this parent does. */
        lock();
        for(;;) {
            for(child=entries;child;child=child->next)if(child!=e && descendant(child,e) && child->state!=CLOSED)break;
            if(!child)break;
            wait_changed();
        }
        unlock();
        if(e->retiring)backend->withdraw(e->retiring);
        lock();e->retiring=NULL;while(e->active || e->views)wait_changed();e->state=CLOSED;wake_changed();unlock();
    }
}
static void owner_cleanup(void *argument)
{
    struct fs_owner *o=argument,**p;struct fs_entry **at,*e,*retired=NULL;
    for(;;) {
        lock();for(e=entries;e && (e->owner!=o || e->state==CLOSED);e=e->next) {}unlock();
        if(!e)break;close_tree(e);
    }
    enter();lock();
    for(at=&entries;*at;) {
        e=*at;if(e->owner!=o) { at=&e->next;continue; }
        REQUIRE(e->state==CLOSED && !e->active && !e->views);*at=e->next;e->next=retired;retired=e;
    }
    for(p=&owners;*p!=o;p=&(*p)->next) {}*p=o->next;REQUIRE(owner_count);__atomic_sub_fetch(&owner_count,1,__ATOMIC_RELEASE);
    unlock();leave();
    while(retired) { e=retired;retired=e->next;INODE_FINI(&e->inode);FREE(e); }
    linuxdrv_cleanup_put(o->cleanup);FREE(o);
}
static int get_owner(const void *site,struct linuxdrv_callback_ref **lease,struct fs_owner **out)
{
    struct fs_owner *o;int error;
    *out=NULL;*lease=NULL;error=linuxdrv_callback_acquire(site,lease);
    if(error==LINUXDRV_ERR_NOENT) {
#ifdef _KERNEL
        return -22;
#else
        return 0;
#endif
    }
    if(error)return error;
    lock();for(o=owners;o && o->identity!=*lease;o=o->next) {}unlock();
    if(o) { if(o->closing)return -16;*out=o;return 0; }
    o=ALLOC(sizeof(*o));if(!o)return -12;o->identity=*lease;o->site=(uintptr_t)site;
    error=linuxdrv_callback_add_cleanup(*lease,owner_cleanup,o,&o->cleanup);
    if(error) { FREE(o);return error; }
    lock();o->next=owners;owners=o;__atomic_add_fetch(&owner_count,1,__ATOMIC_RELEASE);unlock();*out=o;return 0;
}
static int read_operations(const void *fops,struct fs_owner *owner,const void **read)
{
    unsigned i;struct linuxdrv_callback_ref *ref=NULL;int error;
    if(!fops)return -22;
#ifdef _KERNEL
    if(!linuxdrv_module_data_span_valid(fops,FS(FOPS_SIZE),0))return -22;
#endif
    if(get_u32(fops,FS(FOPS_FOP_FLAGS))&~FS(FOP_UNSIGNED_OFFSET))return -95;
    if(get_pointer(fops,FS(FOPS_OPEN))!=(const void *)&linuxdrv_simple_open ||
        get_pointer(fops,FS(FOPS_LLSEEK))!=(const void *)&linuxdrv_default_llseek)return -95;
    for(i=0;i<FS(FOPS_SIZE);i++) {
        if(i<8 || (i>=FS(FOPS_FOP_FLAGS) && i<FS(FOPS_FOP_FLAGS)+4) ||
            (i>=FS(FOPS_LLSEEK) && i<FS(FOPS_READ)+8) || (i>=FS(FOPS_OPEN) && i<FS(FOPS_OPEN)+8))continue;
        if(((const unsigned char *)fops)[i])return -95;
    }
    *read=get_pointer(fops,FS(FOPS_READ));if(!*read)return -22;
    error=linuxdrv_callback_acquire(*read,&ref);
    if(error==LINUXDRV_ERR_NOENT && !owner)error=0;
    else if(!error && (!owner || ref!=owner->identity))error=-22;
    linuxdrv_callback_release(ref);return error;
}
static void *create(const void *site,const char *name,unsigned mode,void *parent,void *data,const void *fops,int directory)
{
    struct fs_entry *e,*p,*other;struct fs_owner *owner=NULL;
    struct linuxdrv_callback_ref *lease=NULL;int error;const void *read=NULL;
    if(!ready)return (void *)(intptr_t)-19;
    if(!sleepable())return (void *)(intptr_t)-11;
    if(!directory && (!(mode&0444U) || (mode&~0444U)))return (void *)(intptr_t)-95;
    e=ALLOC(sizeof(*e));if(!e)return (void *)(intptr_t)-12;
    error=copy_name(e->name,name);if(error) { FREE(e);return (void *)(intptr_t)error; }
    INODE_INIT(&e->inode);enter();error=get_owner(site,&lease,&owner);if(error)goto fail;
    if(!directory) { error=read_operations(fops,owner,&read);if(error)goto fail; }
    lock();p=parent ? find_entry(parent) : NULL;
    if(parent && (!p || p->state!=ACTIVE || !p->directory || p->owner!=owner))error=-2;
    else if(p && p->depth>=LINUXDRV_DEBUGFS_MAX_DEPTH)error=-36;
    else for(other=entries;other;other=other->next)if(other->state==ACTIVE && other->parent==p && !strcmp(other->name,e->name)) { error=-17;break; }
    if(error) { unlock();goto fail; }
    e->parent=p;e->depth=p ? p->depth+1 : 1;e->owner=owner;e->mode=mode;e->directory=directory;
    e->data=data;e->fops=fops;e->read=read;e->flags=fops ? get_u32(fops,FS(FOPS_FOP_FLAGS)) : 0;
    e->state=ACTIVE;e->next=entries;entries=e;__atomic_add_fetch(&entry_count,1,__ATOMIC_RELEASE);unlock();
    error=backend->publish(directory,e->name,mode,p ? p->publication : NULL,e,&e->publication);
    if(error) {
        struct fs_entry **at;lock();for(at=&entries;*at!=e;at=&(*at)->next) {}*at=e->next;
        REQUIRE(entry_count && !e->active && !e->views && !e->publication);__atomic_sub_fetch(&entry_count,1,__ATOMIC_RELEASE);unlock();goto fail;
    }
    REQUIRE(e->publication);leave();linuxdrv_callback_release(lease);return e;
fail:leave();linuxdrv_callback_release(lease);INODE_FINI(&e->inode);FREE(e);return (void *)(intptr_t)error;
}
void *linuxdrv_debugfs_create_dir_for(const void *site,const char *name,void *parent)
{ return create(site,name,0755,parent,NULL,NULL,1); }
void *linuxdrv_debugfs_create_file_for(const void *site,const char *name,unsigned short mode,void *parent,void *data,const void *fops)
{ return create(site,name,mode,parent,data,fops,0); }
void *linuxdrv_debugfs_create_dir(const char *name,void *parent)
{ return linuxdrv_debugfs_create_dir_for(__builtin_return_address(0),name,parent); }
void *linuxdrv_debugfs_create_file(const char *name,unsigned short mode,void *parent,void *data,const void *fops)
{ return linuxdrv_debugfs_create_file_for(__builtin_return_address(0),name,mode,parent,data,fops); }
void linuxdrv_debugfs_remove(void *token)
{
    struct fs_entry *e;
    if(!token || (uintptr_t)token>=UINTPTR_MAX-4094U)return;
    if(!ready || !sleepable()) { fatal();return; }
    lock();e=find_entry(token);unlock();if(!e) { fatal();return; }close_tree(e);
}
static struct fs_file *file_get(void *file,void *inode)
{
    struct fs_file *f;
    lock();for(f=files;f && f->file!=file;f=f->next) {}
    if(f && (f->closing || (inode && f->inode!=inode) || get_pointer(f->file,FS(FILE_F_INODE))!=f->inode ||
        get_pointer(f->file,FS(FILE_F_OP))!=f->entry->fops))f=NULL;
    if(f)f->references++;unlock();return f;
}
static void file_put(struct fs_file *f)
{ lock();REQUIRE(f->references);f->references--;wake_changed();unlock(); }
int linuxdrv_debugfs_file_open(void *token,int64_t size,void **file,void **inode)
{
    struct fs_entry *e;struct fs_file *f;uint32_t mode=FS(FMODE_READ)|FS(FMODE_LSEEK)|FS(FMODE_PREAD);
    if(!file || !inode || size<0)return -22;*file=NULL;*inode=NULL;
    if(!ready || !sleepable())return -11;
    f=ALLOC(sizeof(*f));if(!f)return -12;
    lock();e=find_entry(token);
    if(!e || e->state!=ACTIVE || e->directory) { unlock();FREE(f);return -19; }
    f->entry=e;e->views++;put_pointer(f->file,FS(FILE_F_INODE),f->inode);put_pointer(f->file,FS(FILE_F_OP),e->fops);
    memcpy(f->file+FS(FILE_F_MODE),&mode,sizeof(mode));put_pointer(f->inode,FS(INODE_I_PRIVATE),e->data);put_i64(f->inode,FS(INODE_I_SIZE),size);
    f->next=files;files=f;__atomic_add_fetch(&file_count,1,__ATOMIC_RELEASE);unlock();*file=f->file;*inode=f->inode;return 0;
}
int linuxdrv_debugfs_file_close(void *file)
{
    struct fs_file *f,**at;
    if(!ready || !sleepable())return -11;
    lock();for(at=&files;*at && (*at)->file!=file;at=&(*at)->next) {}
    f=*at;if(!f || f->closing) { unlock();return -22; }f->closing=1;while(f->references)wait_changed();
    /* Another view may have been inserted while waiting. */
    for(at=&files;*at!=f;at=&(*at)->next) {}*at=f->next;
    REQUIRE(f->entry->views && file_count);f->entry->views--;__atomic_sub_fetch(&file_count,1,__ATOMIC_RELEASE);wake_changed();unlock();FREE(f);return 0;
}
int linuxdrv_simple_open(void *inode,void *file)
{
    struct fs_file *f;void *data;
    if(!inode || !file)return -22;
    if(!ready || !sleepable())return -11;
    f=file_get(file,inode);if(!f)return -22;
    INODE_ENTER(&f->entry->inode);data=get_pointer(f->inode,FS(INODE_I_PRIVATE));
    if(data)put_pointer(f->file,FS(FILE_PRIVATE_DATA),data);
    INODE_LEAVE(&f->entry->inode);file_put(f);return 0;
}
int64_t linuxdrv_default_llseek(void *file,int64_t offset,int whence)
{
    struct fs_file *f;int64_t position,size,result=-22;uint64_t bits;
    if(!ready || !sleepable())return -11;
    f=file_get(file,NULL);if(!f)return -22;
    INODE_ENTER(&f->entry->inode);position=get_i64(f->file,FS(FILE_F_POS));size=get_i64(f->inode,FS(INODE_I_SIZE));
    if(size<0 || whence<0 || whence>4)goto out;
    if(whence==1 && !offset) { result=position;goto out; }
    if(whence==2 || whence==1) {
        bits=(uint64_t)offset+(uint64_t)(whence==2 ? size : position);memcpy(&offset,&bits,sizeof(offset));
    } else if(whence==3 || whence==4) {
        if(offset>=size) { result=-6;goto out; }
        if(whence==4)offset=size;
    }
    if(offset>=0 || (f->entry->flags&FS(FOP_UNSIGNED_OFFSET))) {
        put_i64(f->file,FS(FILE_F_POS),offset);result=offset;
    }
out:INODE_LEAVE(&f->entry->inode);file_put(f);return result;
}
int64_t linuxdrv_debugfs_read(void *token,void *user,size_t length,int64_t *position)
{
    struct fs_entry *e;struct linuxdrv_callback_ref *lease=NULL;const void *read;
    void *file=NULL,*inode=NULL;int error;int64_t result;
    if(!position || *position<0 || length>64U*1024U*1024U)return -22;
    if(!ready || !sleepable())return -11;
    lock();e=find_entry(token);
    if(!e || e->state!=ACTIVE || e->directory || (e->owner && e->owner->closing)) { unlock();return -19; }
    e->active++;read=e->read;unlock();error=linuxdrv_callback_acquire(read,&lease);
#ifndef _KERNEL
    if(error==LINUXDRV_ERR_NOENT)error=0;
#endif
    if(!error)error=linuxdrv_debugfs_file_open(e,0,&file,&inode);
    if(!error)error=linuxdrv_simple_open(inode,file);
    if(!error) { result=linuxdrv_default_llseek(file,*position,0);if(result<0)error=(int)result; }
    if(error)result=error;
    else {
        int64_t before=*position,after=before;
        result=(int64_t)linuxdrv_call6(read,(uintptr_t)file,(uintptr_t)user,length,(uintptr_t)&after,0,0);
        if(result>0 && ((uint64_t)result>length || after<before))result=-75;
        else if(result>=0)*position=after;
    }
    if(file) { int rc=linuxdrv_debugfs_file_close(file);REQUIRE(!rc);(void)rc; }linuxdrv_callback_release(lease);
    lock();REQUIRE(e->active);e->active--;wake_changed();unlock();return result;
}
static int prepare_unload(const struct linuxdrv_loaded_module *module)
{
    struct fs_owner *o;struct fs_entry *e;uintptr_t base=(uintptr_t)module->exec_base;
    if(!ready)return 0;if(!sleepable())return -11;
    enter();lock();for(o=owners;o;o=o->next)if(o->site>=base && o->site-base<module->exec_size)o->closing=1;unlock();leave();
    for(;;) {
        lock();
        for(e=entries;e;e=e->next) {
            if(e->owner && e->owner->closing && e->owner->site>=base &&
                e->owner->site-base<module->exec_size && e->state!=CLOSED)break;
        }
        unlock();
        if(!e)return 0;close_tree(e);
    }
}
#define FS_FN(n,f,g) {#n,(uintptr_t)(const void *)&f,FS(CRC_##n),1,g,0,LINUXDRV_EM_X86_64}
static const struct linuxdrv_symbol symbols[]={
    FS_FN(debugfs_create_dir,linuxdrv_debugfs_create_dir,1),FS_FN(debugfs_create_file,linuxdrv_debugfs_create_file,1),
    FS_FN(debugfs_remove,linuxdrv_debugfs_remove,1),FS_FN(simple_open,linuxdrv_simple_open,0),FS_FN(default_llseek,linuxdrv_default_llseek,0)
};
static struct linuxdrv_kbi_provider provider={.name="linuxdrv_debugfs",.syms=symbols,.sym_count=sizeof(symbols)/sizeof(symbols[0]),
    .required_machine=LINUXDRV_EM_X86_64,.prepare_unload=prepare_unload};
struct linuxdrv_kbi_provider *linuxdrv_debugfs_provider_get(void) { return &provider; }
int linuxdrv_debugfs_register_kbi(struct linuxdrv_loader_ctx *ctx) { return linuxdrv_loader_register_provider(ctx,&provider); }
