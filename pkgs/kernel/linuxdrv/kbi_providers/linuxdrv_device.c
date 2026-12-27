/*- SPDX-License-Identifier: BSD-2-Clause
 * Measured Linux device anchors, native metadata/devfs publication and lifetime.
 * The selected T2 modules do not install character file operations. Their
 * native anchor nodes consequently return ENXIO, like Linux without cdev_add.
 */
#include "../include/linuxdrv_core.h"
#include "../include/linuxdrv_device.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/conf.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sx.h>
#include <sys/sysctl.h>
#include <sys/taskqueue.h>
#include <machine/cpufunc.h>
MALLOC_DEFINE(M_LDRV_DEV,"linuxdrv device","Foreign device anchors");
#define ALLOC(n) malloc((n),M_LDRV_DEV,M_WAITOK|M_ZERO)
#define FREE(p) free(p,M_LDRV_DEV)
#define REQUIRE(c) KASSERT((c),("linuxdrv device: " #c))
static struct sx operations;
static struct mtx gate;
static struct task retire_task;
static void enter(void) { sx_xlock(&operations); }
static void leave(void) { sx_xunlock(&operations); }
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static int sleepable(void)
{ return !curthread->td_critnest && !curthread->td_intr_nesting_level && THREAD_CAN_SLEEP() && (read_rflags()&0x200); }
#else
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ALLOC(n) calloc(1,n)
#define FREE(p) free(p)
#define REQUIRE(c) assert(c)
static pthread_mutex_t operations,gate;
static void enter(void) { REQUIRE(!pthread_mutex_lock(&operations)); }
static void leave(void) { REQUIRE(!pthread_mutex_unlock(&operations)); }
static void lock(void) { REQUIRE(!pthread_mutex_lock(&gate)); }
static void unlock(void) { REQUIRE(!pthread_mutex_unlock(&gate)); }
static int sleepable(void) { return 1; }
#endif
struct device_owner {
    struct linuxdrv_callback_ref *identity;
    struct linuxdrv_cleanup *cleanup;
    struct device_owner *next;
};
struct device_entry {
    _Alignas(8) unsigned char image[LDRV_ABI_DEVICE_SIZE];
    struct linuxdrv_device_info info;
    char name[256];
    const void *class_image;
    void *parent,*publication;
    unsigned references;
    int published;
    struct device_owner *owner;
    struct device_entry *next;
};
static struct device_entry *devices;
static struct device_owner *owners;
static unsigned count,owner_count,sequence,external_refs,external_calls;
static int ready;
static const struct linuxdrv_device_backend *backend;
static const struct linuxdrv_device_external_ops *external_ops;
static struct device_entry *find(const void *image)
{ struct device_entry *d;for(d=devices;d && d->image!=image;d=d->next) {}return d; }
static void fatal(int error)
{
#ifdef _KERNEL
    if(error)panic("linuxdrv: device operation failed: %d",error);
#else
    if(error)abort();
#endif
}
#ifdef _KERNEL
SYSCTL_DECL(_compat_linuxdrv);
SYSCTL_NODE(_compat_linuxdrv,OID_AUTO,devices,CTLFLAG_RD|CTLFLAG_MPSAFE,0,"Foreign device anchors");
static int native_count(SYSCTL_HANDLER_ARGS)
{
    unsigned value=__atomic_load_n((unsigned *)arg1,__ATOMIC_ACQUIRE);(void)arg2;
    return sysctl_handle_int(oidp,&value,0,req);
}
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,device_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,&count,0,native_count,"IU","Retained foreign devices");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,device_owner_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,&owner_count,0,native_count,"IU","Device cleanup owners");
struct native_publication {
    struct sysctl_ctx_list context;
    struct cdev *node;
    struct linuxdrv_device_info info;
    char oid[32],number[32];
};
static int anchor_open(struct cdev *dev,int flags,int type,struct thread *td)
{ (void)dev;(void)flags;(void)type;(void)td;return ENXIO; }
static struct cdevsw anchor_cdevsw={.d_version=D_VERSION,.d_open=anchor_open,.d_name="linuxdrv_anchor"};
static int native_withdraw(void *cookie)
{
    struct native_publication *p=cookie;int error=sysctl_ctx_free(&p->context);
    if(error)return -error;
    if(p->node)destroy_dev(p->node);
    FREE(p);return 0;
}
static int native_publish(const struct linuxdrv_device_info *info,void **cookie)
{
    struct native_publication *p=ALLOC(sizeof(*p));struct sysctl_oid *node;int error;
    struct make_dev_args args;
    if(!p)return -12;
    p->info=*info;snprintf(p->oid,sizeof(p->oid),"device%u",info->id);
    snprintf(p->number,sizeof(p->number),"%u:%u",info->number>>20,info->number&0xfffff);
    sysctl_ctx_init(&p->context);
    node=SYSCTL_ADD_NODE(&p->context,SYSCTL_STATIC_CHILDREN(_compat_linuxdrv_devices),OID_AUTO,
        p->oid,CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,"Foreign device");
    if(!node || !SYSCTL_ADD_STRING(&p->context,SYSCTL_CHILDREN(node),OID_AUTO,"name",CTLFLAG_RD|CTLFLAG_MPSAFE,
        (char *)(uintptr_t)info->name,0,"Device name") ||
        !SYSCTL_ADD_STRING(&p->context,SYSCTL_CHILDREN(node),OID_AUTO,"dev",CTLFLAG_RD|CTLFLAG_MPSAFE,p->number,0,"Linux major:minor") ||
        !SYSCTL_ADD_UINT(&p->context,SYSCTL_CHILDREN(node),OID_AUTO,"class_id",CTLFLAG_RD,&p->info.class_id,0,"Class identity") ||
        !SYSCTL_ADD_UINT(&p->context,SYSCTL_CHILDREN(node),OID_AUTO,"parent_id",CTLFLAG_RD,&p->info.parent_id,0,"Anchor parent identity") ||
        !SYSCTL_ADD_UINT(&p->context,SYSCTL_CHILDREN(node),OID_AUTO,"parent_external",CTLFLAG_RD,&p->info.parent_external,0,"Parent belongs to external bus")) {
        fatal(native_withdraw(p));return -12;
    }
    if(info->number>>20) {
        make_dev_args_init(&args);args.mda_flags=MAKEDEV_WAITOK|MAKEDEV_CHECKNAME;
        args.mda_devsw=&anchor_cdevsw;args.mda_uid=0;args.mda_gid=0;args.mda_mode=0600;
        error=make_dev_s(&args,&p->node,"linuxdrv/%s",info->name);
        if(error) { fatal(native_withdraw(p));return -error; }
    }
    *cookie=p;return 0;
}
static const struct linuxdrv_device_backend native_backend={1,sizeof(native_backend),native_publish,native_withdraw};
#endif
/* Calls are reserved under gate so an external KLD cannot withdraw its ops
 * while a lookup/release is running. Outstanding refs also block withdrawal. */
static void *external_get(const void *image)
{
    const struct linuxdrv_device_external_ops *ops;void *result;
    lock();ops=external_ops;if(!ops || external_refs>=UINT32_MAX-external_calls) { unlock();return NULL; }
    external_calls++;unlock();result=ops->get(image);lock();
    if(result)external_refs++;
    REQUIRE(external_calls);external_calls--;unlock();return result;
}
static int external_put(const void *image)
{
    const struct linuxdrv_device_external_ops *ops;int error;
    lock();ops=external_ops;if(!ops || !external_refs) { unlock();return -2; }
    REQUIRE(external_calls!=UINT32_MAX);external_calls++;unlock();error=ops->put(image);lock();
    if(!error) { REQUIRE(external_refs);external_refs--; }
    REQUIRE(external_calls);external_calls--;unlock();return error;
}
static int drop(struct device_entry *d)
{ REQUIRE(d->references);return --d->references==0; }
static void schedule_retirement(void)
{
#ifdef _KERNEL
    taskqueue_enqueue(taskqueue_thread,&retire_task);
#endif
}
static void retire(void)
{
    struct device_entry *d,**p;
    enter();for(;;) {
        lock();for(p=&devices;*p && (*p)->references;p=&(*p)->next) {}
        d=*p;if(d) { REQUIRE(!d->published && !d->parent);*p=d->next;__atomic_sub_fetch(&count,1,__ATOMIC_RELEASE); }
        unlock();if(!d)break;
        linuxdrv_namespace_class_put(d->class_image);FREE(d);
    }leave();
}
#ifdef _KERNEL
static void retire_worker(void *argument,int pending)
{ (void)argument;(void)pending;retire(); }
#endif
void linuxdrv_device_drain(void)
{
    if(!ready)return;
    REQUIRE(sleepable());
#ifdef _KERNEL
    taskqueue_drain(taskqueue_thread,&retire_task);
#endif
    retire();
}
void *linuxdrv_get_device(const void *image)
{
    struct device_entry *d;void *result=NULL;
    if(!image || !ready)return NULL;
    lock();d=find(image);
    if(d && d->references && d->references!=UINT32_MAX) { d->references++;result=d->image; }
    unlock();return d ? result : external_get(image);
}
void linuxdrv_put_device(const void *image)
{
    struct device_entry *d;int dead=0;
    if(!image)return;
    REQUIRE(ready);lock();d=find(image);
    if(d) { REQUIRE(!d->published || d->references>1);dead=drop(d); }
    unlock();if(!d)fatal(external_put(image));
    if(dead)schedule_retirement();
#ifndef _KERNEL
    linuxdrv_device_drain();
#endif
}
static int unregister_device(struct device_entry *d)
{
    struct device_entry *parent;void *image;int error,dead;
    if(!d->published)return 0;
    error=backend->withdraw(d->publication);if(error)return error;
    lock();d->published=0;image=d->parent;d->parent=NULL;
    parent=find(image);if(parent) { (void)drop(parent); }
    dead=drop(d);unlock();
    if(image && !parent)fatal(external_put(image));
    if(dead || parent)schedule_retirement();
    return 0;
}
static void cleanup_owner(void *argument)
{
    struct device_owner *o=argument,**p;struct device_entry *d;
    enter();for(;;) {
        for(d=devices;d && d->owner!=o;d=d->next) {}if(!d)break;
        fatal(unregister_device(d));d->owner=NULL;
        /* Private driver data is not a device lifetime guarantee. */
        memset(d->image+LDRV_ABI_DEVICE_DRIVER_DATA,0,sizeof(void *));
    }
    lock();for(p=&owners;*p!=o;p=&(*p)->next) {}*p=o->next;
    __atomic_sub_fetch(&owner_count,1,__ATOMIC_RELEASE);unlock();leave();
    linuxdrv_cleanup_put(o->cleanup);FREE(o);linuxdrv_device_drain();
}
static int owner_get(const void *site,struct linuxdrv_callback_ref **lease,struct device_owner **out)
{
    struct device_owner *o;int error;*lease=NULL;*out=NULL;
    error=linuxdrv_callback_acquire(site,lease);
    if(error==LINUXDRV_ERR_NOENT)return 0;
    if(error)return error;
    for(o=owners;o && o->identity!=*lease;o=o->next) {}
    if(o) { *out=o;return 0; }
    o=ALLOC(sizeof(*o));if(!o)return -12;o->identity=*lease;
    error=linuxdrv_callback_add_cleanup(*lease,cleanup_owner,o,&o->cleanup);
    if(error) { FREE(o);return error; }
    lock();o->next=owners;owners=o;__atomic_add_fetch(&owner_count,1,__ATOMIC_RELEASE);unlock();*out=o;return 0;
}
static void *create(const void *site,const void *class_image,void *parent_image,uint32_t number,void *data,const char *format,va_list ap)
{
    struct device_entry *d,*p,*parent;struct linuxdrv_class_info ci;
    struct linuxdrv_callback_ref *lease=NULL;struct device_owner *owner;
    char name[LINUXDRV_LOG_MAX];unsigned n;int error;
    if(!ready)return (void *)(intptr_t)-19;
    if(!sleepable())return (void *)(intptr_t)-11;
    if(!class_image || (uintptr_t)class_image>=(uintptr_t)-4095)return (void *)(intptr_t)-19;
    if(!format || format[0]=='\001')return (void *)(intptr_t)-22;
    error=linuxdrv_log_format(name,sizeof(name),format,ap);
    if(error<0)return (void *)(intptr_t)error;
    if(!error)return (void *)(intptr_t)-22;
    if(error>255)return (void *)(intptr_t)-36;
    d=ALLOC(sizeof(*d));if(!d)return (void *)(intptr_t)-12;
    memcpy(d->name,name,(size_t)error+1);
    for(n=0;d->name[n];n++)d->name[n]=d->name[n]=='/' ? '!' : d->name[n];
    if(!strcmp(d->name,".") || !strcmp(d->name,"..")) { FREE(d);return (void *)(intptr_t)-22; }
    enter();if(!backend) { error=-38;goto fail; }
    error=linuxdrv_namespace_class_hold(class_image,&ci);if(error)goto fail;
    d->class_image=class_image;d->info=(struct linuxdrv_device_info){.class_id=ci.id,.number=number,.name=d->name,.image=d->image};
    error=owner_get(site,&lease,&owner);if(error)goto fail;
    for(p=devices;p;p=p->next)if(p->published &&
        ((p->class_image==class_image && !strcmp(p->name,d->name)) || (number>>20 && p->info.number==number)))break;
    if(p) { error=-17;goto fail; }
    if(sequence==UINT32_MAX) { error=-28;goto fail; }
    if(parent_image) {
        lock();parent=find(parent_image);
        if(parent && parent->published && parent->references!=UINT32_MAX) {
            parent->references++;d->parent=parent->image;d->info.parent_id=parent->info.id;
        }
        unlock();
        if(!parent) { d->parent=external_get(parent_image);d->info.parent_external=1; }
        if(!d->parent) { error=-19;goto fail; }
    }
    d->owner=owner;d->references=1;d->info.id=++sequence;
    memcpy(d->image+LDRV_ABI_DEVICE_PARENT,&d->parent,sizeof(void *));
    memcpy(d->image+LDRV_ABI_DEVICE_KOBJECT_NAME,&d->info.name,sizeof(void *));
    memcpy(d->image+LDRV_ABI_DEVICE_DRIVER_DATA,&data,sizeof(data));
    memcpy(d->image+LDRV_ABI_DEVICE_CLASS,&class_image,sizeof(class_image));
    memcpy(d->image+LDRV_ABI_DEVICE_DEVT,&number,sizeof(number));
    lock();d->next=devices;devices=d;__atomic_add_fetch(&count,1,__ATOMIC_RELEASE);unlock();
    error=backend->publish(&d->info,&d->publication);
    if(error) {
        lock();REQUIRE(devices==d);devices=d->next;__atomic_sub_fetch(&count,1,__ATOMIC_RELEASE);unlock();
        goto fail;
    }
    lock();d->published=1;unlock();leave();linuxdrv_callback_release(lease);return d->image;
fail:
    if(d->parent) {
        lock();parent=find(d->parent);if(parent)(void)drop(parent);unlock();
        if(!parent)fatal(external_put(d->parent));else schedule_retirement();
    }
    if(d->class_image)linuxdrv_namespace_class_put(d->class_image);
    leave();linuxdrv_callback_release(lease);FREE(d);
#ifndef _KERNEL
    linuxdrv_device_drain();
#endif
    return (void *)(intptr_t)error;
}
void *linuxdrv_device_create_for(const void *site,const void *class_image,void *parent,uint32_t number,void *data,const char *format,...)
{ void *d;va_list ap;va_start(ap,format);d=create(site,class_image,parent,number,data,format,ap);va_end(ap);return d; }
__attribute__((noinline)) void *linuxdrv_device_create(const void *class_image,void *parent,uint32_t number,void *data,const char *format,...)
{ void *d;va_list ap;va_start(ap,format);d=create(__builtin_return_address(0),class_image,parent,number,data,format,ap);va_end(ap);return d; }
int linuxdrv_device_destroy_checked(const void *class_image,uint32_t number)
{
    struct device_entry *d;int error=0;
    if(!ready)return -19;if(!sleepable())return -11;
    enter();for(d=devices;d;d=d->next)if(d->published && d->class_image==class_image && d->info.number==number)break;
    if(d)error=unregister_device(d);
    leave();
#ifndef _KERNEL
    linuxdrv_device_drain();
#endif
    return error;
}
void linuxdrv_device_destroy(const void *class_image,uint32_t number)
{ fatal(linuxdrv_device_destroy_checked(class_image,number)); }
int linuxdrv_device_info(const void *image,struct linuxdrv_device_info *out)
{
    struct device_entry *d;int error=-2;
    if(!ready)return -19;if(!out)return -22;
    lock();d=find(image);if(d && d->references) { *out=d->info;error=0; }unlock();return error;
}
unsigned linuxdrv_device_count(void)
{ unsigned n;if(!ready)return 0;lock();n=count;unlock();return n; }
unsigned linuxdrv_device_owner_count(void)
{ unsigned n;if(!ready)return 0;lock();n=owner_count;unlock();return n; }
int linuxdrv_device_quiescent(void)
{ int idle;if(!ready)return 1;lock();idle=!count && !owner_count && !external_refs && !external_calls;unlock();return idle; }
int linuxdrv_device_set_backend(const struct linuxdrv_device_backend *value)
{
    if(!ready)return -19;if(!sleepable())return -11;
    if(value && (value->version!=1 || value->size!=sizeof(*value) || !value->publish || !value->withdraw))return -22;
    enter();if(!linuxdrv_device_quiescent()) { leave();return -16; }
#ifdef _KERNEL
    backend=value ? value : &native_backend;
#else
    backend=value;
#endif
    leave();return 0;
}
int linuxdrv_device_set_external_ops(const struct linuxdrv_device_external_ops *value)
{
    int error=0;
    if(!ready)return -19;if(!sleepable())return -11;
    if(value && (value->version!=1 || value->size!=sizeof(*value) || !value->get || !value->put))return -22;
    lock();if(external_refs || external_calls)error=-16;
    else if(value && external_ops && value!=external_ops)error=-17;
    else external_ops=value;
    unlock();return error;
}
int linuxdrv_device_init(void)
{
    if(ready)return 0;
#ifdef _KERNEL
    sx_init(&operations,"linuxdrv device operations");mtx_init(&gate,"linuxdrv device",NULL,MTX_SPIN);
    TASK_INIT(&retire_task,0,retire_worker,NULL);backend=&native_backend;
#else
    REQUIRE(!pthread_mutex_init(&operations,NULL));REQUIRE(!pthread_mutex_init(&gate,NULL));backend=NULL;
#endif
    devices=NULL;owners=NULL;sequence=0;external_ops=NULL;external_refs=external_calls=0;
    __atomic_store_n(&count,0,__ATOMIC_RELEASE);__atomic_store_n(&owner_count,0,__ATOMIC_RELEASE);ready=1;return 0;
}
int linuxdrv_device_fini(void)
{
    if(!ready)return 0;
    linuxdrv_device_drain();enter();if(!linuxdrv_device_quiescent() || external_ops) { leave();return -16; }leave();
#ifdef _KERNEL
    mtx_destroy(&gate);sx_destroy(&operations);
#else
    REQUIRE(!pthread_mutex_destroy(&gate));REQUIRE(!pthread_mutex_destroy(&operations));
#endif
    backend=NULL;ready=0;return 0;
}
