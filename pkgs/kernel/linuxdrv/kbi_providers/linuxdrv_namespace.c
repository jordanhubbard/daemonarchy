/*- SPDX-License-Identifier: BSD-2-Clause
 * Selected 6.12 class/character-number namespace. Linux images are independent
 * of native objects; original input pointers are never retained or rewritten
 * during post-exit cleanup. Namespace mutation/publication is sleepable.
 */
#include "../include/linuxdrv_namespace.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sx.h>
#include <sys/sysctl.h>
#ifdef __amd64__
#include <machine/cpufunc.h>
#endif
MALLOC_DEFINE(M_LDRV_NS,"linuxdrv namespace","Foreign class/character namespace");
#define ALLOC(n) malloc((n),M_LDRV_NS,M_WAITOK|M_ZERO)
#define FREE(p) free((p),M_LDRV_NS)
#define REQUIRE(c) KASSERT((c),("linuxdrv namespace: " #c))
static struct sx operations;
static struct mtx gate;
static void enter(void) { sx_xlock(&operations); }
static void leave(void) { sx_xunlock(&operations); }
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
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
static void enter(void) { REQUIRE(!pthread_mutex_lock(&operations)); }
static void leave(void) { REQUIRE(!pthread_mutex_unlock(&operations)); }
static void lock(void) { REQUIRE(!pthread_mutex_lock(&gate)); }
static void unlock(void) { REQUIRE(!pthread_mutex_unlock(&gate)); }
#endif
#define MINOR_BITS 20U
#define MINOR_COUNT (1U<<MINOR_BITS)
#define NAME_MAXIMUM 255U
struct namespace_owner {
    struct linuxdrv_callback_ref *identity;
    struct linuxdrv_cleanup *cleanup;
    struct namespace_owner *next;
};
struct class_entry {
    _Alignas(8) unsigned char image[LDRV_ABI_CLASS_SIZE];
    struct linuxdrv_class_info info;
    char name[NAME_MAXIMUM+1],key[NAME_MAXIMUM+1];
    void *publication;
    struct namespace_owner *owner;
    unsigned devices;
    int registered;
    struct class_entry *next;
};
struct region_entry {
    uint32_t first,count;
    char name[64];
    struct namespace_owner *owner;
    struct region_entry *next;
};
static struct namespace_owner *owners;
static struct class_entry *classes;
static struct region_entry *regions;
static unsigned class_count,region_count,owner_count,sequence;
static int ready;
static const struct linuxdrv_namespace_backend *backend;
static int sleepable(void)
{
#ifdef _KERNEL
    if(curthread->td_critnest || curthread->td_intr_nesting_level || !THREAD_CAN_SLEEP())return 0;
#ifdef __amd64__
    if(!(read_rflags()&0x200))return 0;
#endif
#endif
    return 1;
}
static void fatal(int error)
{
#ifdef _KERNEL
    if(error)panic("linuxdrv: namespace void operation failed: %d",error);
#else
    if(error)abort();
#endif
}
#ifdef _KERNEL
SYSCTL_DECL(_compat_linuxdrv);
SYSCTL_NODE(_compat_linuxdrv,OID_AUTO,classes,CTLFLAG_RD|CTLFLAG_MPSAFE,0,"Foreign class publications");
static int native_count(SYSCTL_HANDLER_ARGS)
{
    (void)arg2;
    unsigned value=__atomic_load_n((unsigned *)arg1,__ATOMIC_ACQUIRE);
    return sysctl_handle_int(oidp,&value,0,req);
}
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,class_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,&class_count,0,native_count,"IU","Foreign classes");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,chrdev_region_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,&region_count,0,native_count,"IU","Reserved Linux character-number ranges");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,namespace_owner_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,&owner_count,0,native_count,"IU","Namespace module cleanup records");
struct native_publication { struct sysctl_ctx_list context;unsigned id;char oid[32]; };
static int native_withdraw(void *cookie)
{
    struct native_publication *p=cookie;
    int error=sysctl_ctx_free(&p->context);
    if(!error)FREE(p);
    return -error;
}
static int native_publish(const struct linuxdrv_class_info *info,void **cookie)
{
    struct native_publication *p=ALLOC(sizeof(*p));struct sysctl_oid *node;
    if(!p)return -12;
    p->id=info->id;snprintf(p->oid,sizeof(p->oid),"class%u",p->id);
    sysctl_ctx_init(&p->context);
    node=SYSCTL_ADD_NODE(&p->context,SYSCTL_STATIC_CHILDREN(_compat_linuxdrv_classes),OID_AUTO,
        p->oid,CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,"Foreign class");
    if(!node || !SYSCTL_ADD_STRING(&p->context,SYSCTL_CHILDREN(node),OID_AUTO,"name",
        CTLFLAG_RD|CTLFLAG_MPSAFE,(char *)(uintptr_t)info->name,0,"Linux class name") ||
        !SYSCTL_ADD_UINT(&p->context,SYSCTL_CHILDREN(node),OID_AUTO,"id",CTLFLAG_RD,&p->id,0,"Namespace identity")) {
        fatal(native_withdraw(p));return -12;
    }
    *cookie=p;return 0;
}
static const struct linuxdrv_namespace_backend native_backend={
    LINUXDRV_NAMESPACE_BACKEND_VERSION,sizeof(struct linuxdrv_namespace_backend),native_publish,native_withdraw
};
#endif
int linuxdrv_namespace_class_info(const void *image,struct linuxdrv_class_info *out)
{
    struct class_entry *c;int error=-2;
    if(!image || !out)return -22;
    if(!ready)return -19;
    lock();for(c=classes;c && c->image!=image;c=c->next) {}
    if(c) { *out=c->info;error=0; }unlock();return error;
}
int linuxdrv_namespace_class_hold(const void *image,struct linuxdrv_class_info *out)
{
    struct class_entry *c;int error=-19;
    if(!image || !out)return -22;
    if(!ready)return -19;if(!sleepable())return -11;
    enter();lock();for(c=classes;c && c->image!=image;c=c->next) {}
    if(c && c->registered && c->devices!=UINT32_MAX) {
        c->devices++;*out=c->info;error=0;
    }
    unlock();leave();return error;
}
unsigned linuxdrv_namespace_classes(void)
{ unsigned n;if(!ready)return 0;lock();n=class_count;unlock();return n; }
unsigned linuxdrv_namespace_regions(void)
{ unsigned n;if(!ready)return 0;lock();n=region_count;unlock();return n; }
unsigned linuxdrv_namespace_owners(void)
{ unsigned n;if(!ready)return 0;lock();n=owner_count;unlock();return n; }
int linuxdrv_namespace_quiescent(void)
{ int idle;if(!ready)return 1;lock();idle=!class_count && !region_count && !owner_count;unlock();return idle; }
int linuxdrv_namespace_init(void)
{
    if(ready)return 0;
#ifdef _KERNEL
    sx_init(&operations,"linuxdrv namespace operations");mtx_init(&gate,"linuxdrv namespace",NULL,MTX_SPIN);
    backend=&native_backend;
#else
    REQUIRE(!pthread_mutex_init(&operations,NULL));REQUIRE(!pthread_mutex_init(&gate,NULL));backend=NULL;
#endif
    owners=NULL;classes=NULL;regions=NULL;__atomic_store_n(&class_count,0,__ATOMIC_RELEASE);__atomic_store_n(&region_count,0,__ATOMIC_RELEASE);__atomic_store_n(&owner_count,0,__ATOMIC_RELEASE);sequence=0;ready=1;return 0;
}
int linuxdrv_namespace_fini(void)
{
    if(!ready)return 0;
    enter();if(!linuxdrv_namespace_quiescent()) { leave();return -16; }leave();
#ifdef _KERNEL
    mtx_destroy(&gate);sx_destroy(&operations);
#else
    REQUIRE(!pthread_mutex_destroy(&gate));REQUIRE(!pthread_mutex_destroy(&operations));
#endif
    backend=NULL;ready=0;return 0;
}
int linuxdrv_namespace_set_backend(const struct linuxdrv_namespace_backend *value)
{
    if(!ready)return -19;
    if(!sleepable())return -11;
    if(value && (value->version!=LINUXDRV_NAMESPACE_BACKEND_VERSION || value->size!=sizeof(*value) ||
        !value->publish || !value->withdraw))return -22;
    enter();if(!linuxdrv_namespace_quiescent()) { leave();return -16; }
#ifdef _KERNEL
    backend=value ? value : &native_backend;
#else
    backend=value;
#endif
    leave();return 0;
}
static void unlink_class(struct class_entry *c)
{
    struct class_entry **p;
    lock();for(p=&classes;*p!=c;p=&(*p)->next) {}*p=c->next;REQUIRE(class_count);__atomic_sub_fetch(&class_count,1,__ATOMIC_RELEASE);unlock();
}
void linuxdrv_namespace_class_put(const void *image)
{
    struct class_entry *c;int retire;
    REQUIRE(ready && sleepable());enter();lock();
    for(c=classes;c && c->image!=image;c=c->next) {}
    REQUIRE(c && c->devices);c->devices--;retire=!c->devices && !c->registered;
    unlock();if(retire) { unlink_class(c);FREE(c); }leave();
}
static int destroy_class(struct class_entry *c)
{
    int error=c->registered ? backend->withdraw(c->publication) : 0;
    if(error)return error;
    lock();c->registered=0;unlock();
    if(!c->devices) { unlink_class(c);FREE(c); }return 0;
}
static void cleanup_owner(void *argument)
{
    struct namespace_owner *o=argument,**ol;struct class_entry *c;struct region_entry **p,*r,*retired=NULL;
    enter();
    for(;;) {
        for(c=classes;c && c->owner!=o;c=c->next) {}if(!c)break;
        c->owner=NULL;fatal(destroy_class(c));
    }
    lock();
    for(p=&regions;*p;) { r=*p;if(r->owner!=o) { p=&r->next;continue; }*p=r->next;__atomic_sub_fetch(&region_count,1,__ATOMIC_RELEASE);r->next=retired;retired=r; }
    for(ol=&owners;*ol!=o;ol=&(*ol)->next) {}*ol=o->next;REQUIRE(owner_count);__atomic_sub_fetch(&owner_count,1,__ATOMIC_RELEASE);unlock();
    leave();while((r=retired)!=NULL) { retired=r->next;FREE(r); }
    linuxdrv_cleanup_put(o->cleanup);FREE(o);
}
/* operations serializes owner creation. The transient lease prevents the
 * module's cleanup running while mutation/publication is in progress. */
static int owner_get(const void *site,struct linuxdrv_callback_ref **lease,struct namespace_owner **out)
{
    struct namespace_owner *o;int error;
    *lease=NULL;*out=NULL;error=linuxdrv_callback_acquire(site,lease);
    if(error==LINUXDRV_ERR_NOENT)return 0;
    if(error)return error;
    for(o=owners;o && o->identity!=*lease;o=o->next) {}
    if(o) { *out=o;return 0; }
    o=ALLOC(sizeof(*o));if(!o)return -12;o->identity=*lease;
    error=linuxdrv_callback_add_cleanup(*lease,cleanup_owner,o,&o->cleanup);
    if(error) { FREE(o);return error; }
    lock();o->next=owners;owners=o;__atomic_add_fetch(&owner_count,1,__ATOMIC_RELEASE);unlock();*out=o;return 0;
}
int linuxdrv_namespace_alloc_for(const void *site,uint32_t *result,unsigned first,unsigned count,const char *name)
{
    struct namespace_owner *o;struct linuxdrv_callback_ref *lease=NULL;struct region_entry *r,*p;
    unsigned major,i;int error=0;
    if(!result || !name || first>=MINOR_COUNT || !count || count>MINOR_COUNT-first)return -22;
    if(!ready)return -19;if(!sleepable())return -11;
    r=ALLOC(sizeof(*r));if(!r)return -12;
    for(i=0;i<sizeof(r->name)-1 && name[i];i++)r->name[i]=name[i];
    enter();error=owner_get(site,&lease,&o);if(error)goto out;
    for(major=254;major>=234;major--) {
        for(p=regions;p && (p->first>>MINOR_BITS)%255!=major;p=p->next) {}
        if(!p)break;
    }
    if(major<234)for(major=511;major>=384;major--) {
        for(p=regions;p && (p->first>>MINOR_BITS)!=major;p=p->next) {}
        if(!p)break;
    }
    if(major<234 || (major<384 && major>254)) { error=-16;goto out; }
    r->first=(major<<MINOR_BITS)|first;r->count=count;r->owner=o;
    lock();r->next=regions;regions=r;__atomic_add_fetch(&region_count,1,__ATOMIC_RELEASE);unlock();*result=r->first;r=NULL;
out:leave();linuxdrv_callback_release(lease);FREE(r);return error;
}
__attribute__((noinline)) int linuxdrv_alloc_chrdev_region(uint32_t *out,unsigned first,unsigned count,const char *name)
{ return linuxdrv_namespace_alloc_for(__builtin_return_address(0),out,first,count,name); }
int linuxdrv_namespace_unregister_checked(uint32_t first,unsigned count)
{
    struct region_entry **p,*r;uint64_t cursor=first,end=cursor+count,next;
    if(!ready)return -19;if(!sleepable())return -11;
    if(end>UINT64_C(0x100000000))return -22;
    enter();
    while(cursor<end) {
        next=((cursor>>MINOR_BITS)+1)<<MINOR_BITS;if(next>end)next=end;
        lock();for(p=&regions;*p;p=&(*p)->next)if((*p)->first==cursor && (*p)->count==next-cursor)break;
        r=*p;if(r) { *p=r->next;__atomic_sub_fetch(&region_count,1,__ATOMIC_RELEASE); }unlock();FREE(r);cursor=next;
    }
    leave();return 0;
}
void linuxdrv_unregister_chrdev_region(uint32_t first,unsigned count)
{ fatal(linuxdrv_namespace_unregister_checked(first,count)); }
void *linuxdrv_namespace_class_for(const void *site,const char *name)
{
    struct class_entry *c,*p;struct namespace_owner *o;struct linuxdrv_callback_ref *lease=NULL;
    const char *image_name;unsigned n;int error=0;
    if(!name || !name[0])return (void *)(intptr_t)-22;
    for(n=0;n<=NAME_MAXIMUM && name[n];n++) {}
    if(n>NAME_MAXIMUM)return (void *)(intptr_t)-36;
    if(!ready)return (void *)(intptr_t)-19;if(!sleepable())return (void *)(intptr_t)-11;
    c=ALLOC(sizeof(*c));if(!c)return (void *)(intptr_t)-12;
    memcpy(c->name,name,n+1);for(n=0;c->name[n];n++)c->key[n]=c->name[n]=='/' ? '!' : c->name[n];
    image_name=c->name;memcpy(c->image+LDRV_ABI_CLASS_NAME,&image_name,sizeof(image_name));
    enter();if(!backend) { error=-38;goto out; }
    error=owner_get(site,&lease,&o);if(error)goto out;
    for(p=classes;p && (!p->registered || strcmp(p->key,c->key));p=p->next) {}
    if(p) { error=-17;goto out; }
    if(sequence==UINT32_MAX) { error=-28;goto out; }
    c->owner=o;c->registered=1;c->info=(struct linuxdrv_class_info){++sequence,c->name,c->image};
    lock();c->next=classes;classes=c;__atomic_add_fetch(&class_count,1,__ATOMIC_RELEASE);unlock();
    error=backend->publish(&c->info,&c->publication);
    if(error) { unlink_class(c);goto out; }
    leave();linuxdrv_callback_release(lease);return c->image;
out:leave();linuxdrv_callback_release(lease);FREE(c);return (void *)(intptr_t)error;
}
__attribute__((noinline)) void *linuxdrv_class_create(const char *name)
{ return linuxdrv_namespace_class_for(__builtin_return_address(0),name); }
int linuxdrv_namespace_destroy_checked(const void *image)
{
    struct class_entry *c;int error=0;
    if(!image || (uintptr_t)image>=(uintptr_t)-4095)return 0;
    if(!ready)return -19;if(!sleepable())return -11;
    enter();for(c=classes;c && c->image!=image;c=c->next) {}
    if(c)error=destroy_class(c);else error=-22;
    leave();return error;
}
void linuxdrv_class_destroy(const void *image) { fatal(linuxdrv_namespace_destroy_checked(image)); }
