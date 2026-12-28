/*- SPDX-License-Identifier: BSD-2-Clause
 * Independently implemented USB2 HCD bridge. Linux images are measured byte
 * layouts; native USB, device and DMA structures never alias those images.
 * Native setup/cancel operations are worker-serialized. HCD list/giveback paths
 * use only the short registry gate and preallocated request metadata.
 */
#include "../include/linuxdrv_usb.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include "linuxdrv_usb_abi_6_12_6_x86_64.h"
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_USB
#include "linuxdrv_binary_access.h"
#ifdef _KERNEL
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <machine/cpufunc.h>
MALLOC_DEFINE(M_LINUXDRV_USB,"linuxdrv_usb","Binary USB HCD bridge");
static struct mtx gate;
MTX_SYSINIT(linuxdrv_usb_gate,&gate,"linuxdrv USB",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
#define REQUIRE(c) KASSERT((c),("linuxdrv USB invariant: " #c))
static int sleepable(void)
{
    if(curthread->td_critnest || curthread->td_intr_nesting_level || !THREAD_CAN_SLEEP())return 0;
#ifdef __amd64__
    if(!(read_rflags()&0x200))return 0;
#endif
    return 1;
}
#else
#include <pthread.h>
#include <assert.h>
#include <stdio.h>
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { assert(!pthread_mutex_lock(&gate)); }
static void unlock(void) { assert(!pthread_mutex_unlock(&gate)); }
#define REQUIRE(c) assert(c)
static int sleepable(void) { return 1; }
#endif
#define U(n) LDRV_USB_##n
#define MAX_HCD 8U
#define MAX_DEVICES 128U
#define NEW 0U
#define STARTING 1U
#define LIVE 2U
#define CLOSING 3U
#define STOPPED 4U
#define REQ_IDLE 0U
#define REQ_RESERVED 1U
#define REQ_PENDING 2U
#define REQ_DONE 3U
static const unsigned callback_offsets[]={
 U(HC_DRIVER_RESET),U(HC_DRIVER_START),U(HC_DRIVER_STOP),U(HC_DRIVER_GET_FRAME_NUMBER),
 U(HC_DRIVER_URB_ENQUEUE),U(HC_DRIVER_URB_DEQUEUE),U(HC_DRIVER_ENDPOINT_DISABLE),
 U(HC_DRIVER_ENDPOINT_RESET),U(HC_DRIVER_HUB_STATUS_DATA),U(HC_DRIVER_HUB_CONTROL),
 U(HC_DRIVER_BUS_SUSPEND),U(HC_DRIVER_BUS_RESUME),U(HC_DRIVER_ALLOC_DEV),
 U(HC_DRIVER_FREE_DEV),U(HC_DRIVER_ADD_ENDPOINT),U(HC_DRIVER_DROP_ENDPOINT),
 U(HC_DRIVER_CHECK_BANDWIDTH),U(HC_DRIVER_RESET_BANDWIDTH),U(HC_DRIVER_ADDRESS_DEVICE),
 U(HC_DRIVER_ENABLE_DEVICE)
};
#define CALLBACKS (sizeof(callback_offsets)/sizeof(callback_offsets[0]))
struct usb_hcd_entry;
struct usb_endpoint_entry {
    struct usb_device_entry *device;
    void *image;
    unsigned address,active,requests;
};
struct usb_device_entry {
    struct usb_hcd_entry *hcd;
    unsigned address,parent_address,operations,closing,enabled;
    _Alignas(8) unsigned char image[U(USB_DEVICE_SIZE)];
    char name[48];
    struct usb_endpoint_entry endpoints[32];
    unsigned char endpoint_images[31][U(USB_ENDPOINT_SIZE)];
    struct usb_device_entry *next;
};
struct linuxdrv_usb_request {
    struct usb_hcd_entry *hcd;
    struct usb_device_entry *device;
    struct usb_endpoint_entry *endpoint;
    unsigned state,linked,calls,notifications,capacity,notified;
    size_t length,actual;
    int status;
    void *cookie,*buffer,*dma_device;
    uint64_t dma;
    unsigned coherent,buffer_failed;
    _Alignas(8) unsigned char image[U(URB_SIZE)];
    struct linuxdrv_usb_request *next;
};
struct usb_owner {
    uintptr_t site;
    struct linuxdrv_callback_ref *identity;
    struct linuxdrv_cleanup *cleanup;
    unsigned closing;
    struct usb_owner *next;
};
struct usb_hcd_entry {
    void *image,*controller,*cookie;
    unsigned controller_pinned,state,closing,operations,started,private_size;
    char name[64];
    unsigned char ops[U(HC_DRIVER_SIZE)];
    struct linuxdrv_callback_ref *leases[CALLBACKS],*identity_lease;
    struct usb_owner *owner;
    const struct linuxdrv_usb_backend *backend;
    struct usb_device_entry *root,*devices;
    struct linuxdrv_usb_request *requests;
    struct usb_hcd_entry *next;
};
static struct usb_hcd_entry *controllers;
static struct usb_owner *owners;
static const struct linuxdrv_usb_backend *backend;
static unsigned count,pending,operations,rejections;
static int request_cache_free(struct usb_hcd_entry *);
static void owner_cleanup(void *);
static unsigned ep_index(unsigned address) { return (address&15) ? (address&15)+((address&0x80) ? 16 : 0) : 0; }
static int signed_result(uintptr_t value) { return (int)(int32_t)value; }
static void *op(struct usb_hcd_entry *h,unsigned offset) { return ldrv_ptr(h->ops,offset); }
static struct usb_hcd_entry *find_hcd(const void *image)
{ struct usb_hcd_entry *h;for(h=controllers;h && h->image!=image;h=h->next){}return h; }
static struct usb_device_entry *find_device(const void *image)
{
    struct usb_hcd_entry *h;struct usb_device_entry *d;
    for(h=controllers;h;h=h->next)for(d=h->devices;d;d=d->next)if(d->image==image)return d;
    return NULL;
}
static struct usb_hcd_entry *hold(void *image,int closing_ok)
{
    struct usb_hcd_entry *h;
    lock();h=find_hcd(image);
    if(h && (h->state==STARTING || h->state==LIVE || (closing_ok && h->state==CLOSING)) &&
        (!h->closing || closing_ok))h->operations++;else h=NULL;
    unlock();return h;
}
static void drop(struct usb_hcd_entry *h)
{ lock();REQUIRE(h->operations);h->operations--;unlock(); }
static struct usb_device_entry *device_hold(void *image,int closing_ok)
{
    struct usb_device_entry *d;
    lock();d=find_device(image);
    if(d && (!d->closing || closing_ok) &&
        ((d->hcd->state==LIVE || d->hcd->state==STARTING) ? (!d->hcd->closing || closing_ok) :
         (closing_ok && d->hcd->state==CLOSING))) { d->operations++;d->hcd->operations++; }
    else d=NULL;
    unlock();return d;
}
static void device_drop(struct usb_device_entry *d)
{ lock();REQUIRE(d->operations && d->hcd->operations);d->operations--;d->hcd->operations--;unlock(); }
static void list_init(void *node) { ldrv_wp(node,0,node);ldrv_wp(node,8,node); }
static void endpoint_init(struct usb_device_entry *d,unsigned address,const unsigned char *descriptor)
{
    struct usb_endpoint_entry *e=&d->endpoints[ep_index(address)];
    memset(e->image,0,U(USB_ENDPOINT_SIZE));memcpy(e->image,descriptor,7);
    list_init((char *)e->image+U(USB_ENDPOINT_URB_LIST));
    ldrv_w32(e->image,U(USB_ENDPOINT_ENABLED),1);e->address=address;e->device=d;
}
static struct usb_device_entry *device_allocate(struct usb_hcd_entry *h,
    const struct linuxdrv_usb_device_spec *s,struct usb_device_entry *parent)
{
    struct usb_device_entry *d=ldrv_zalloc(sizeof(*d));unsigned i,slot=0;
    unsigned char descriptor[7]={7,5,0,0,0,0,0};
    if(!d)return NULL;
    d->hcd=h;d->address=s->address;d->parent_address=s->parent_address;
    d->endpoints[0].image=d->image+U(USB_DEVICE_EP0);
    for(i=1;i<32;i++)d->endpoints[i].image=d->endpoint_images[slot++];
    descriptor[4]=(unsigned char)s->max_packet;descriptor[5]=(unsigned char)(s->max_packet>>8);
    endpoint_init(d,0,descriptor);d->endpoints[0].active=1;
    snprintf(d->name,sizeof(d->name),"linuxdrv-usb-%u-%u",ldrv_u32(h->image,U(USB_BUS_BUSNUM)),s->address);
    memcpy(d->image+U(USB_DEVICE_DEVPATH),"0",2);
    ldrv_w32(d->image,U(USB_DEVICE_STATE),U(USB_STATE_POWERED));
    ldrv_w32(d->image,U(USB_DEVICE_SPEED),s->speed);
    ldrv_wp(d->image,U(USB_DEVICE_BUS),h->image);
    ldrv_wp(d->image,U(USB_DEVICE_PARENT),parent ? parent->image : NULL);
    ldrv_wp(d->image,U(USB_DEVICE_EP_IN),d->endpoints[0].image);
    ldrv_wp(d->image,U(USB_DEVICE_EP_OUT),d->endpoints[0].image);
    d->image[U(USB_DEVICE_PORTNUM)]=(unsigned char)s->port;
    d->image[U(USB_DEVICE_LEVEL)]=parent ? parent->image[U(USB_DEVICE_LEVEL)]+1 : 0;
    ldrv_wp(d->image+U(USB_DEVICE_DEV),LDRV_ABI_DEVICE_KOBJECT_NAME,d->name);
    ldrv_wp(d->image+U(USB_DEVICE_DEV),LDRV_ABI_DEVICE_PARENT,
        parent ? parent->image+U(USB_DEVICE_DEV) : h->controller);
    return d;
}
static void leases_release(struct usb_hcd_entry *h)
{
    unsigned i;
    for(i=0;i<CALLBACKS;i++) { linuxdrv_callback_release(h->leases[i]);h->leases[i]=NULL; }
    linuxdrv_callback_release(h->identity_lease);h->identity_lease=NULL;
}
static int owner_get(struct linuxdrv_callback_ref *identity,uintptr_t site,struct usb_owner **out)
{
    struct usb_owner *o,*fresh;struct linuxdrv_cleanup *cleanup;int error;
    *out=NULL;
    lock();for(o=owners;o && o->identity!=identity;o=o->next){}
    error=o && o->closing ? -16 : 0;unlock();
    if(o) { if(error)return error;*out=o;return 0; }
    fresh=ldrv_zalloc(sizeof(*fresh));if(!fresh)return -12;
    fresh->site=site;fresh->identity=identity;
    error=linuxdrv_callback_add_cleanup(identity,owner_cleanup,fresh,&fresh->cleanup);
    if(error) { ldrv_free(fresh);return error; }
    lock();for(o=owners;o && o->identity!=identity;o=o->next){}
    if(!o) { fresh->next=owners;owners=fresh;o=fresh; }
    error=o->closing ? -16 : 0;unlock();
    if(o!=fresh) { cleanup=fresh->cleanup;linuxdrv_cleanup_run(cleanup); }
    if(!error)*out=o;return error;
}
void *linuxdrv_usb_create_hcd_for(const void *site,const void *driver,void *controller,const char *name)
{
    struct usb_hcd_entry *h;struct linuxdrv_usb_device_spec root={1,0,0,U(USB_SPEED_HIGH),64};
    unsigned i,j,flags;size_t length;int error;
    if(!sleepable() || !driver || !controller || !name || sizeof(void *)!=8)return NULL;
    length=linuxdrv_strnlen(name,64);if(!length || length>=64)return NULL;
    h=ldrv_zalloc(sizeof(*h));if(!h)return NULL;
    memcpy(h->ops,driver,sizeof(h->ops));
    h->private_size=(unsigned)ldrv_u64(h->ops,U(HC_DRIVER_HCD_PRIV_SIZE));
    if(ldrv_u64(h->ops,U(HC_DRIVER_HCD_PRIV_SIZE))>65536)goto fail;
    flags=ldrv_u32(h->ops,U(HC_DRIVER_FLAGS));
    if((flags&~U(HCD_DMA))!=U(HCD_USB2) || op(h,U(HC_DRIVER_IRQ)) ||
        !op(h,U(HC_DRIVER_START)) || !op(h,U(HC_DRIVER_STOP)) ||
        !op(h,U(HC_DRIVER_URB_ENQUEUE)) || !op(h,U(HC_DRIVER_URB_DEQUEUE)) ||
        !op(h,U(HC_DRIVER_HUB_CONTROL)) || !op(h,U(HC_DRIVER_HUB_STATUS_DATA)))goto fail;
    for(i=40;i<U(HC_DRIVER_SIZE);i+=8)if(op(h,i)) {
        for(j=0;j<CALLBACKS && callback_offsets[j]!=i;j++){}
        if(j==CALLBACKS)goto fail; /* No silent PCI/streams/USB3 callback omission. */
    }
    if(site) {
        error=linuxdrv_callback_acquire(site,&h->identity_lease);if(error)goto fail;
        error=owner_get(h->identity_lease,(uintptr_t)site,&h->owner);if(error)goto fail;
        for(i=0;i<CALLBACKS;i++)if(op(h,callback_offsets[i])) {
            error=linuxdrv_callback_acquire(op(h,callback_offsets[i]),&h->leases[i]);if(error)goto fail;
        }
        h->controller=linuxdrv_get_device(controller);
        if(h->controller!=controller) { if(h->controller)linuxdrv_put_device(h->controller);goto fail; }
        h->controller_pinned=1;
    } else h->controller=controller; /* Explicit native API: caller owns callback/device code. */
    memcpy(h->name,name,length+1);h->image=ldrv_zalloc(U(HCD_SIZE)+h->private_size);
    if(!h->image)goto fail;
    ldrv_wp(h->image,U(HCD_DRIVER),driver);ldrv_w32(h->image,U(HCD_KREF),1);
    ldrv_w32(h->image,U(HCD_SPEED),U(HCD_USB2));ldrv_w32(h->image,U(HCD_DEV_POLICY),1);
    ldrv_wp(h->image,U(USB_BUS_CONTROLLER),controller);ldrv_wp(h->image,U(USB_BUS_SYSDEV),controller);
    ldrv_wp(h->image,U(USB_BUS_BUS_NAME),h->name);
    h->root=device_allocate(h,&root,NULL);if(!h->root)goto fail;
    ldrv_w32(h->root->image,U(USB_DEVICE_DEVNUM),1);
    ldrv_w32(h->root->image,U(USB_DEVICE_STATE),U(USB_STATE_CONFIGURED));
    ldrv_wp(h->image,U(USB_BUS_ROOT_HUB),h->root->image);
    lock();
    if(count==MAX_HCD || (h->owner && h->owner->closing)) { unlock();goto fail; }
    h->backend=backend;h->next=controllers;controllers=h;count++;
    for(i=1;;i++) {
        struct usb_hcd_entry *other;
        for(other=controllers;other;other=other->next)if(other!=h && ldrv_u32(other->image,U(USB_BUS_BUSNUM))==i)break;
        if(!other)break;
    }
    ldrv_w32(h->image,U(USB_BUS_BUSNUM),i);unlock();return h->image;
fail:
    if(h->controller_pinned)linuxdrv_put_device(h->controller);
    leases_release(h);ldrv_free(h->root);ldrv_free(h->image);ldrv_free(h);return NULL;
}
__attribute__((noinline)) void *linuxdrv_usb_create_hcd(const void *driver,void *controller,const char *name)
{ return linuxdrv_usb_create_hcd_for(__builtin_return_address(0),driver,controller,name); }
int linuxdrv_usb_add_hcd(void *image,unsigned irq,unsigned long flags)
{
    struct usb_hcd_entry *h;int error=0;
    if(!sleepable())return -11;
    if(irq || flags)return -95; /* Virtual HCDs use their transport's IRQs. */
    lock();h=find_hcd(image);
    if(!h)error=-19;
    else if((h->state!=NEW && h->state!=STOPPED) || h->operations ||
        (h->owner && h->owner->closing) ||
        (h->state==NEW && h->closing))error=-16;
    else if(!h->backend)error=-38;
    else if(ldrv_u32(h->image,U(HCD_SPEED))!=U(HCD_USB2))error=-95;
    if(error) { unlock();return error; }
    h->closing=0;h->state=STARTING;h->operations++;unlock();
    if(op(h,U(HC_DRIVER_RESET)))error=signed_result(linuxdrv_call1(op(h,U(HC_DRIVER_RESET)),(uintptr_t)image));
    if(!error)error=signed_result(linuxdrv_call1(op(h,U(HC_DRIVER_START)),(uintptr_t)image));
    if(!error) {
        h->started=1;ldrv_w32(image,U(HCD_STATE),U(HC_STATE_RUNNING));ldrv_w64(image,U(HCD_FLAGS),0xa5);
        error=h->backend->publish(image,&h->cookie);
        if(error) {
            REQUIRE(!h->cookie); /* Native publication is transactional on failure. */
            (void)linuxdrv_call1(op(h,U(HC_DRIVER_STOP)),(uintptr_t)image);h->started=0;
        }
    }
    lock();REQUIRE(h->operations);h->operations--;h->state=error ? NEW : LIVE;
    if(error) { ldrv_w32(image,U(HCD_STATE),U(HC_STATE_HALT));ldrv_w64(image,U(HCD_FLAGS),0); }
    unlock();return error;
}
int linuxdrv_usb_remove_hcd_checked(void *image)
{
    struct usb_hcd_entry *h;int error=0;
    if(!sleepable())return -11;
    lock();h=find_hcd(image);
    if(!h) { unlock();return -19; }
    if(h->state==STOPPED) { unlock();return 0; }
    h->closing=1;
    if(h->operations || h->state==STARTING) { unlock();return -16; }
    h->state=CLOSING;h->operations++;unlock();
    if(h->cookie) {
        error=h->backend->withdraw(h->cookie);
        if(!error)h->cookie=NULL;
    }
    lock();
    if(!error && (h->devices || h->operations!=1))error=-16;
    unlock();
    if(!error)error=request_cache_free(h);
    lock();
    if(!error && h->operations!=1)error=-16;
    if(!error)h->state=STOPPED; /* Close every new callback before dropping code leases. */
    unlock();
    if(!error && h->started) {
        (void)linuxdrv_call1(op(h,U(HC_DRIVER_STOP)),(uintptr_t)image);h->started=0;
    }
    if(!error) {
        ldrv_w32(image,U(HCD_STATE),U(HC_STATE_HALT));ldrv_w64(image,U(HCD_FLAGS),0);
        /* Ordinary remove may be followed by add on this same HCD (the T2
         * no-state resume path). Keep its snapshotted callback code until put
         * or provider unload preparation permanently closes this owner. */
    }
    lock();REQUIRE(h->operations);h->operations--;if(!error)h->state=STOPPED;unlock();return error;
}
void linuxdrv_usb_remove_hcd(void *image)
{ int e=linuxdrv_usb_remove_hcd_checked(image);if(e)printf("linuxdrv USB: HCD removal retained, error %d\n",e); }
int linuxdrv_usb_put_hcd_checked(void *image)
{
    struct usb_hcd_entry *h,**link;
    int error;
    if(!sleepable())return -11;
    lock();h=find_hcd(image);
    if(!h) { unlock();return -19; }
    if(h->state==NEW && !h->operations) {
        unlock();error=linuxdrv_usb_remove_hcd_checked(image);if(error)return error;
        lock();h=find_hcd(image);if(!h) { unlock();return -19; }
    }
    if(h->state!=STOPPED || h->operations || h->requests || h->devices) { unlock();return -16; }
    for(link=&controllers;*link && *link!=h;link=&(*link)->next){}
    REQUIRE(*link==h && count);*link=h->next;count--;operations++;unlock();
    leases_release(h);
    if(h->controller_pinned)linuxdrv_put_device(h->controller);
    ldrv_free(h->root);ldrv_free(h->image);ldrv_free(h);
    lock();operations--;unlock();return 0;
}
void linuxdrv_usb_put_hcd(void *image)
{ int e=linuxdrv_usb_put_hcd_checked(image);if(e)printf("linuxdrv USB: HCD reference retained, error %d\n",e); }
static void owner_cleanup(void *argument)
{
    struct usb_owner *o=argument,**link;
    struct linuxdrv_cleanup *cleanup=o->cleanup;
    for(;;) {
        struct usb_hcd_entry *h;void *image;
        lock();for(h=controllers;h && h->owner!=o;h=h->next){}image=h ? h->image : NULL;unlock();
        if(!image)break;
        { int rc=linuxdrv_usb_put_hcd_checked(image);REQUIRE(!rc);(void)rc; }
    }
    lock();for(link=&owners;*link && *link!=o;link=&(*link)->next){}
    if(*link)*link=o->next;unlock();linuxdrv_cleanup_put(cleanup);ldrv_free(o);
}
int linuxdrv_usb_set_backend(const struct linuxdrv_usb_backend *b)
{
    if(!sleepable())return -11;
    if(b && (b->version!=LINUXDRV_USB_BACKEND_ABI || b->size!=sizeof(*b) ||
        !b->publish || !b->withdraw || !b->completed))return -22;
    lock();if(controllers || operations) { unlock();return -16; }backend=b;unlock();return 0;
}
int linuxdrv_usb_quiescent(void)
{ int idle;lock();idle=!controllers && !owners && !operations && !pending;unlock();return idle; }
unsigned linuxdrv_usb_controller_count(void) { unsigned n;lock();n=count;unlock();return n; }
unsigned linuxdrv_usb_pending_count(void) { unsigned n;lock();n=pending;unlock();return n; }
unsigned linuxdrv_usb_rejections(void) { unsigned n;lock();n=rejections;unlock();return n; }
void *linuxdrv_usb_system_device(void *image)
{ struct usb_hcd_entry *h;void *p=NULL;lock();h=find_hcd(image);if(h)p=ldrv_ptr(h->image,U(USB_BUS_SYSDEV));unlock();return p; }
int linuxdrv_usb_root_control(void *image,unsigned request,unsigned value,unsigned index,void *buffer,unsigned length)
{
    struct usb_hcd_entry *h;int error;
    if(!sleepable())return -11;
    if(request>65535 || value>65535 || index>65535 || length>256 || (length && !buffer))return -22;
    h=hold(image,1);if(!h)return -19;
    error=signed_result(linuxdrv_call6(op(h,U(HC_DRIVER_HUB_CONTROL)),(uintptr_t)image,request,value,index,(uintptr_t)buffer,length));
    drop(h);return error;
}
int linuxdrv_usb_root_status(void *image,void *buffer,unsigned capacity)
{
    struct usb_hcd_entry *h;unsigned char bits[16]={0};int n;
    if(!sleepable())return -11;
    if(!buffer || capacity<sizeof(bits))return -22;
    h=hold(image,0);if(!h)return -19;
    n=signed_result(linuxdrv_call2(op(h,U(HC_DRIVER_HUB_STATUS_DATA)),(uintptr_t)image,(uintptr_t)bits));
    if(n>(int)sizeof(bits))n=-75;
    if(n>0)memcpy(buffer,bits,(size_t)n);drop(h);return n;
}
int linuxdrv_usb_device_add(void *image,const struct linuxdrv_usb_device_spec *s,void **out)
{
    struct usb_hcd_entry *h;struct usb_device_entry *d,*parent,*other;int error=0;
    if(out)*out=NULL;
    if(!sleepable())return -11;
    if(!s || !out || s->address<2 || s->address>=MAX_DEVICES || !s->parent_address ||
        s->parent_address>=MAX_DEVICES || !s->port || s->port>127 ||
        s->speed<U(USB_SPEED_LOW) || s->speed>U(USB_SPEED_HIGH) ||
        (s->max_packet!=8 && s->max_packet!=16 && s->max_packet!=32 && s->max_packet!=64))return -22;
    h=hold(image,0);if(!h)return -19;
    lock();parent=h->root;
    if(s->parent_address!=1)for(parent=h->devices;parent && parent->address!=s->parent_address;parent=parent->next){}
    for(other=h->devices;other && other->address!=s->address;other=other->next){}
    if(!parent || parent->closing || other)error=other ? -17 : -19;
    unlock();if(error) { drop(h);return error; }
    d=device_allocate(h,s,parent);if(!d) { drop(h);return -12; }
    /* Native worker serializes enumeration and device lifecycle. */
    if(op(h,U(HC_DRIVER_ALLOC_DEV))) {
        error=signed_result(linuxdrv_call2(op(h,U(HC_DRIVER_ALLOC_DEV)),(uintptr_t)image,(uintptr_t)d->image));
        error=error>0 ? 0 : (error ? error : -12);
    }
    if(!error && op(h,U(HC_DRIVER_ENABLE_DEVICE)))
        error=signed_result(linuxdrv_call2(op(h,U(HC_DRIVER_ENABLE_DEVICE)),(uintptr_t)image,(uintptr_t)d->image));
    if(error) {
        if(op(h,U(HC_DRIVER_FREE_DEV))) (void)linuxdrv_call2(op(h,U(HC_DRIVER_FREE_DEV)),(uintptr_t)image,(uintptr_t)d->image);
        ldrv_free(d);drop(h);return error;
    }
    d->enabled=1;lock();d->next=h->devices;h->devices=d;unlock();*out=d->image;drop(h);return 0;
}
int linuxdrv_usb_device_address(void *image,unsigned address)
{
    struct usb_device_entry *d;struct usb_hcd_entry *h;int error=0;
    if(!sleepable())return -11;
    d=device_hold(image,0);if(!d)return -19;h=d->hcd;
    if(address!=d->address) { device_drop(d);return -22; }
    ldrv_w32(image,U(USB_DEVICE_DEVNUM),address);d->image[U(USB_DEVICE_DEVADDR)]=(unsigned char)address;
    if(op(h,U(HC_DRIVER_ADDRESS_DEVICE)))error=signed_result(linuxdrv_call3(op(h,U(HC_DRIVER_ADDRESS_DEVICE)),(uintptr_t)h->image,(uintptr_t)image,1000));
    if(!error)ldrv_w32(image,U(USB_DEVICE_STATE),U(USB_STATE_ADDRESS));
    device_drop(d);return error;
}
int linuxdrv_usb_endpoint_set(void *image,const unsigned char desc[7])
{
    struct usb_device_entry *d;struct usb_hcd_entry *h;struct usb_endpoint_entry *e;
    unsigned address,type;int error=0;
    if(!sleepable())return -11;
    if(!desc || desc[0]<7 || desc[1]!=5 || (desc[2]&0x70) || !(desc[4] || desc[5]))return -22;
    address=desc[2];type=desc[3]&3;
    if(type==1 || (type==0 && (address&15)) || (type!=0 && !(address&15)))return -95;
    d=device_hold(image,0);if(!d)return -19;h=d->hcd;e=&d->endpoints[ep_index(address)];
    if(!(address&15)) {
        if(e->requests)error=-16;
        else memcpy(e->image,desc,7);
        device_drop(d);return error;
    }
    if(e->active || e->requests) { device_drop(d);return -16; }
    endpoint_init(d,address,desc);
    if(op(h,U(HC_DRIVER_ADD_ENDPOINT)))error=signed_result(linuxdrv_call3(op(h,U(HC_DRIVER_ADD_ENDPOINT)),(uintptr_t)h->image,(uintptr_t)image,(uintptr_t)e->image));
    if(!error && op(h,U(HC_DRIVER_CHECK_BANDWIDTH))) {
        error=signed_result(linuxdrv_call2(op(h,U(HC_DRIVER_CHECK_BANDWIDTH)),(uintptr_t)h->image,(uintptr_t)image));
        if(error && op(h,U(HC_DRIVER_RESET_BANDWIDTH)))
            (void)linuxdrv_call2(op(h,U(HC_DRIVER_RESET_BANDWIDTH)),(uintptr_t)h->image,(uintptr_t)image);
        else if(error && op(h,U(HC_DRIVER_DROP_ENDPOINT)))
            (void)linuxdrv_call3(op(h,U(HC_DRIVER_DROP_ENDPOINT)),(uintptr_t)h->image,(uintptr_t)image,(uintptr_t)e->image);
    }
    if(!error) {
        e->active=1;ldrv_wp(image,(address&0x80 ? U(USB_DEVICE_EP_IN) : U(USB_DEVICE_EP_OUT))+8*(address&15),e->image);
        ldrv_w32(image,U(USB_DEVICE_STATE),U(USB_STATE_CONFIGURED));
    } else ldrv_w32(e->image,U(USB_ENDPOINT_ENABLED),0);
    device_drop(d);return error;
}
int linuxdrv_usb_endpoint_remove(void *image,unsigned address)
{
    struct usb_device_entry *d;struct usb_hcd_entry *h;struct usb_endpoint_entry *e;int error=0;
    if(!sleepable())return -11;
    if(address>255 || (address&0x70) || !(address&15))return -22;
    d=device_hold(image,1);if(!d)return -19;h=d->hcd;e=&d->endpoints[ep_index(address)];
    if(e->requests) { device_drop(d);return -16; }
    if(e->active && op(h,U(HC_DRIVER_DROP_ENDPOINT)))
        error=signed_result(linuxdrv_call3(op(h,U(HC_DRIVER_DROP_ENDPOINT)),(uintptr_t)h->image,(uintptr_t)image,(uintptr_t)e->image));
    if(!error && e->active && op(h,U(HC_DRIVER_CHECK_BANDWIDTH)))
        error=signed_result(linuxdrv_call2(op(h,U(HC_DRIVER_CHECK_BANDWIDTH)),(uintptr_t)h->image,(uintptr_t)image));
    if(!error) {
        if(e->active && op(h,U(HC_DRIVER_ENDPOINT_DISABLE)))
            (void)linuxdrv_call2(op(h,U(HC_DRIVER_ENDPOINT_DISABLE)),(uintptr_t)h->image,(uintptr_t)e->image);
        e->active=0;ldrv_w32(e->image,U(USB_ENDPOINT_ENABLED),0);
        ldrv_wp(image,(address&0x80 ? U(USB_DEVICE_EP_IN) : U(USB_DEVICE_EP_OUT))+8*(address&15),NULL);
    }
    device_drop(d);return error;
}
int linuxdrv_usb_endpoint_reset(void *image,unsigned address)
{
    struct usb_device_entry *d;struct usb_endpoint_entry *e;
    if(!sleepable())return -11;
    if(address>255 || (address&0x70))return -22;
    d=device_hold(image,0);if(!d)return -19;e=&d->endpoints[ep_index(address)];
    if(!e->active || e->requests) { device_drop(d);return -16; }
    if(op(d->hcd,U(HC_DRIVER_ENDPOINT_RESET)))
        (void)linuxdrv_call2(op(d->hcd,U(HC_DRIVER_ENDPOINT_RESET)),(uintptr_t)d->hcd->image,(uintptr_t)e->image);
    device_drop(d);return 0;
}
int linuxdrv_usb_device_remove(void *image)
{
    struct usb_device_entry *d,*other,**link;struct usb_hcd_entry *h;unsigned i;
    if(!sleepable())return -11;
    lock();d=find_device(image);if(!d) { unlock();return -19; }h=d->hcd;d->closing=1;
    for(other=h->devices;other;other=other->next)if(other->parent_address==d->address)break;
    if(d->operations || other) { unlock();return -16; }
    for(i=0;i<32;i++)if(d->endpoints[i].requests) { unlock();return -16; }
    h->operations++;unlock();
    if(op(h,U(HC_DRIVER_FREE_DEV))) (void)linuxdrv_call2(op(h,U(HC_DRIVER_FREE_DEV)),(uintptr_t)h->image,(uintptr_t)image);
    lock();for(link=&h->devices;*link && *link!=d;link=&(*link)->next){}
    REQUIRE(*link==d);*link=d->next;unlock();ldrv_free(d);drop(h);return 0;
}
/* A request image is accepted only if it belongs to our controller cache.
 * HCD private pointers and completion lengths never identify native objects. */
static struct linuxdrv_usb_request *find_request(const void *key,int image)
{
    struct usb_hcd_entry *h;struct linuxdrv_usb_request *r;
    for(h=controllers;h;h=h->next)for(r=h->requests;r;r=r->next)
        if((image ? (const void *)r->image : (const void *)r)==key)return r;
    return NULL;
}
static int request_buffer_free(struct linuxdrv_usb_request *r)
{
    int error;
    if(!r->buffer)return 0;
    if(r->coherent) {
        error=linuxdrv_dma_free_attrs_checked(r->dma_device,r->capacity+8,r->buffer,r->dma,0);
        if(error) { r->buffer_failed=1;return error; }
    }
    else ldrv_free(r->buffer);
    r->buffer=NULL;r->capacity=0;r->dma=0;r->buffer_failed=0;return 0;
}
static int request_cache_free(struct usb_hcd_entry *h)
{
    struct linuxdrv_usb_request *r;int error;
    lock();
    for(r=h->requests;r;r=r->next)if(r->state!=REQ_IDLE || r->calls || r->notifications || r->linked) {
        unlock();return -16;
    }
    unlock();
    for(;;) {
        lock();r=h->requests;unlock();if(!r)break;
        error=request_buffer_free(r);if(error)return error;
        lock();REQUIRE(h->requests==r);h->requests=r->next;unlock();ldrv_free(r);
    }
    return 0;
}
struct linuxdrv_usb_request *linuxdrv_usb_request_get(void *image,unsigned address,size_t capacity,void *cookie)
{
    struct usb_device_entry *d;struct usb_endpoint_entry *e;
    struct usb_hcd_entry *h;struct linuxdrv_usb_request *r,*fresh=NULL;
    unsigned used=0,coherent;void *buffer,*dma_device;uint64_t dma=0;int error=0;
    if(!sleepable() || capacity>LINUXDRV_USB_MAX_TRANSFER || address>255 || (address&0x70))return NULL;
    d=device_hold(image,0);if(!d)return NULL;h=d->hcd;e=&d->endpoints[ep_index(address)];
    lock();
    if(!e->active || d->closing || h->closing) { unlock();device_drop(d);return NULL; }
    for(r=h->requests;r;r=r->next)if(r->state==REQ_IDLE)break;
    if(r)r->state=REQ_RESERVED;
    else for(r=h->requests;r;r=r->next)used++;
    unlock();
    if(!r) {
        if(used>=LINUXDRV_USB_MAX_REQUESTS) { device_drop(d);return NULL; }
        fresh=ldrv_zalloc(sizeof(*fresh));if(!fresh) { device_drop(d);return NULL; }
        lock();used=0;for(r=h->requests;r;r=r->next)used++;
        if(used>=LINUXDRV_USB_MAX_REQUESTS || h->closing || d->closing)error=-16;
        else { fresh->next=h->requests;h->requests=fresh;fresh->hcd=h;fresh->state=REQ_RESERVED; }
        unlock();if(error) { ldrv_free(fresh);device_drop(d);return NULL; }r=fresh;
    }
    lock();r->device=d;r->endpoint=e;r->cookie=cookie;e->requests++;unlock();
    coherent=(ldrv_u32(h->ops,U(HC_DRIVER_FLAGS))&U(HCD_DMA))!=0;
    dma_device=ldrv_ptr(h->image,U(USB_BUS_SYSDEV));
    if(!r->buffer || r->buffer_failed || r->capacity<capacity || r->coherent!=coherent || r->dma_device!=dma_device) {
        error=request_buffer_free(r);
        if(!error) {
            buffer=coherent ? linuxdrv_dma_alloc_attrs(dma_device,capacity+8,&dma,0xcc0,0) : ldrv_zalloc(capacity+8);
            if(!buffer)error=-12;
            else { r->buffer=buffer;r->dma=dma;r->coherent=coherent;
            r->dma_device=dma_device;r->capacity=(unsigned)capacity;
            }
        }
    }
    lock();if(h->closing || d->closing)error=-19;unlock();
    if(error) { int rc=linuxdrv_usb_request_release(r);REQUIRE(!rc);(void)rc;r=NULL; }
    device_drop(d);return r;
}
static void urb_complete(void *image)
{
    struct linuxdrv_usb_request *r;
    const struct linuxdrv_usb_backend *b;void *cookie;
    lock();r=find_request(image,1);
    if(!r || r->state!=REQ_DONE || r->notified) { rejections++;unlock();return; }
    r->notified=1;r->notifications++;b=r->hcd->backend;cookie=r->hcd->cookie;unlock();
    /* Native completion just schedules work; no mutex, allocation or foreign
     * callback is permitted here. The notification pin prevents recycling. */
    b->completed(cookie,r);
    lock();REQUIRE(r->notifications);r->notifications--;unlock();
}
int linuxdrv_usb_request_submit(struct linuxdrv_usb_request *key,const unsigned char *setup,
    const void *out,size_t length,unsigned flags,unsigned interval)
{
    struct linuxdrv_usb_request *r;struct usb_endpoint_entry *e;struct usb_hcd_entry *h;
    unsigned type,in,pipe,number;int error;
    static const unsigned pipe_type[4]={U(PIPE_CONTROL),U(PIPE_ISOCHRONOUS),U(PIPE_BULK),U(PIPE_INTERRUPT)};
    if(!sleepable())return -11;
    if(flags&~(LINUXDRV_USB_SHORT_NOT_OK|LINUXDRV_USB_ZERO_PACKET) || interval>32768)return -95;
    lock();r=find_request(key,0);
    if(!r || r->state!=REQ_RESERVED || r->calls || r->hcd->closing || r->device->closing) {
        unlock();return -19;
    }
    e=r->endpoint;h=r->hcd;type=((unsigned char *)e->image)[3]&3;
    if(length>r->capacity || (type==0 && (!setup || (((unsigned)setup[6]|((unsigned)setup[7]<<8))!=length))) ||
        (type!=0 && setup) || (type==3 && !interval)) { unlock();return -22; }
    in=type==0 ? setup[0]&0x80 : e->address&0x80;
    if((flags&LINUXDRV_USB_ZERO_PACKET) && (type!=2 || in)) { unlock();return -95; }
    r->calls++;h->operations++;unlock();
    if(type==0)memcpy(r->buffer,setup,8);
    if(!in && out && length)memcpy((char *)r->buffer+8,out,length);
    memset(r->image,0,sizeof(r->image));
    list_init(r->image+U(URB_URB_LIST));list_init(r->image+U(URB_ANCHOR_LIST));
    ldrv_w32(r->image,U(URB_KREF),1);ldrv_w32(r->image,U(URB_USE_COUNT),1);
    ldrv_wp(r->image,U(URB_DEV),r->device->image);ldrv_wp(r->image,U(URB_EP),e->image);
    number=ldrv_u32(r->device->image,U(USB_DEVICE_DEVNUM));
    pipe=(pipe_type[type]<<30)|(number<<8)|((e->address&15)<<15)|in;
    ldrv_w32(r->image,U(URB_PIPE),pipe);ldrv_w32(r->image,U(URB_STATUS),(uint32_t)-115);
    ldrv_w32(r->image,U(URB_TRANSFER_FLAGS),flags|(r->coherent ? U(URB_NO_TRANSFER_DMA_MAP) : 0));
    ldrv_wp(r->image,U(URB_TRANSFER_BUFFER),(char *)r->buffer+8);
    ldrv_w64(r->image,U(URB_TRANSFER_DMA),r->coherent ? r->dma+8 : 0);
    ldrv_w32(r->image,U(URB_TRANSFER_BUFFER_LENGTH),(unsigned)length);
    if(type==0) { ldrv_wp(r->image,U(URB_SETUP_PACKET),r->buffer);ldrv_w64(r->image,U(URB_SETUP_DMA),r->dma); }
    ldrv_w32(r->image,U(URB_INTERVAL),interval);
    ldrv_wp(r->image,U(URB_CONTEXT),r);ldrv_wp(r->image,U(URB_COMPLETE),(const void *)urb_complete);
    lock();r->length=length;r->actual=0;r->status=-115;r->notified=0;r->linked=0;
    r->state=REQ_PENDING;pending++;unlock();
    error=signed_result(linuxdrv_call3(op(h,U(HC_DRIVER_URB_ENQUEUE)),(uintptr_t)h->image,(uintptr_t)r->image,0xcc0));
    lock();REQUIRE(r->calls && h->operations);r->calls--;h->operations--;
    if(error && r->state==REQ_PENDING && !r->linked) {
        REQUIRE(pending);pending--;r->state=REQ_RESERVED;ldrv_w32(r->image,U(URB_USE_COUNT),0);
    } else if(error && r->state==REQ_DONE) {
        rejections++;r->status=error;ldrv_w32(r->image,U(URB_STATUS),(uint32_t)error);error=0;
    }
    unlock();return error;
}
int linuxdrv_usb_request_cancel(struct linuxdrv_usb_request *key,int status)
{
    struct linuxdrv_usb_request *r;struct usb_hcd_entry *h;int error;
    if(!sleepable())return -11;if(status>=0 || status==-115)return -22;
    lock();r=find_request(key,0);
    if(!r) { unlock();return -19; }
    if(r->state==REQ_DONE) { unlock();return 0; }
    if(r->state!=REQ_PENDING || r->calls) { unlock();return -16; }
    r->calls++;h=r->hcd;h->operations++;unlock();
    error=signed_result(linuxdrv_call3(op(h,U(HC_DRIVER_URB_DEQUEUE)),(uintptr_t)h->image,(uintptr_t)r->image,(uintptr_t)(intptr_t)status));
    lock();REQUIRE(r->calls && h->operations);r->calls--;h->operations--;unlock();return error;
}
int linuxdrv_usb_request_result(struct linuxdrv_usb_request *key,void *destination,size_t capacity,size_t *actual,int *status)
{
    struct linuxdrv_usb_request *r;
    if(!actual || !status || (capacity && !destination))return -22;
    lock();r=find_request(key,0);
    if(!r || r->state!=REQ_DONE) { unlock();return -19; }
    if(r->calls || r->notifications) { unlock();return -16; }
    if(destination && capacity<r->actual) { unlock();return -28; }
    *actual=r->actual;*status=r->status;
    r->calls++;unlock();
    if(destination && r->actual)memcpy(destination,(char *)r->buffer+8,r->actual);
    lock();REQUIRE(r->calls);r->calls--;unlock();return 0;
}
void *linuxdrv_usb_request_buffer(struct linuxdrv_usb_request *key,size_t *capacity)
{
    struct linuxdrv_usb_request *r;void *buffer=NULL;
    lock();r=find_request(key,0);
    if(r && (r->state==REQ_RESERVED || r->state==REQ_DONE) && !r->calls && !r->notifications) {
        buffer=(char *)r->buffer+8;if(capacity)*capacity=r->capacity;
    }
    unlock();return buffer;
}
void *linuxdrv_usb_request_cookie(struct linuxdrv_usb_request *key)
{ struct linuxdrv_usb_request *r;void *cookie=NULL;lock();r=find_request(key,0);if(r && r->state!=REQ_IDLE)cookie=r->cookie;unlock();return cookie; }
int linuxdrv_usb_request_release(struct linuxdrv_usb_request *key)
{
    struct linuxdrv_usb_request *r;
    lock();r=find_request(key,0);
    if(!r) { unlock();return -19; }
    if((r->state!=REQ_DONE && r->state!=REQ_RESERVED) || r->linked || r->calls || r->notifications) {
        unlock();return -16;
    }
    REQUIRE(r->endpoint->requests);r->endpoint->requests--;
    r->device=NULL;r->endpoint=NULL;r->cookie=NULL;r->state=REQ_IDLE;
    ldrv_wp(r->image,U(URB_DEV),NULL);ldrv_wp(r->image,U(URB_EP),NULL);unlock();return 0;
}
/* A validated endpoint chain may contain only this endpoint's head and our
 * own pending URB nodes. An admitted driver that corrupts it gets the same
 * fatal list invariant as the selected Linux DEBUG_LIST profile. */
static int known_node(struct usb_endpoint_entry *e,void *node)
{
    struct linuxdrv_usb_request *r;
    if(node==(char *)e->image+U(USB_ENDPOINT_URB_LIST))return 1;
    for(r=e->device->hcd->requests;r;r=r->next)
        if(r->endpoint==e && r->linked && node==r->image+U(URB_URB_LIST))return 1;
    return 0;
}
int linuxdrv_usb_hcd_link_urb(void *hcd,void *urb)
{
    struct linuxdrv_usb_request *r;void *head,*tail,*node;int error=0;
    lock();r=find_request(urb,1);
    if(!r || r->hcd->image!=hcd || r->state!=REQ_PENDING)error=-19;
    else if(r->linked || ldrv_u32(urb,U(URB_REJECT)))error=-1;
    else if(r->device->closing || r->hcd->closing || !r->endpoint->active)error=-108;
    if(error) { rejections++;unlock();return error; }
    head=(char *)r->endpoint->image+U(USB_ENDPOINT_URB_LIST);tail=ldrv_ptr(head,8);node=r->image+U(URB_URB_LIST);
    REQUIRE(known_node(r->endpoint,tail) && ldrv_ptr(tail,0)==head);
    REQUIRE(ldrv_ptr(node,0)==node && ldrv_ptr(node,8)==node);
    ldrv_wp(node,0,head);ldrv_wp(node,8,tail);ldrv_wp(tail,0,node);ldrv_wp(head,8,node);
    r->linked=1;ldrv_w32(urb,U(URB_UNLINKED),0);unlock();return 0;
}
void linuxdrv_usb_hcd_unlink_urb(void *hcd,void *urb)
{
    struct linuxdrv_usb_request *r;void *previous,*next,*node;
    lock();r=find_request(urb,1);
    if(!r || r->hcd->image!=hcd || r->state!=REQ_PENDING || !r->linked) { rejections++;unlock();return; }
    node=r->image+U(URB_URB_LIST);previous=ldrv_ptr(node,8);next=ldrv_ptr(node,0);
    REQUIRE(known_node(r->endpoint,previous) && known_node(r->endpoint,next));
    REQUIRE(ldrv_ptr(previous,0)==node && ldrv_ptr(next,8)==node);
    ldrv_wp(previous,0,next);ldrv_wp(next,8,previous);list_init(node);r->linked=0;unlock();
}
int linuxdrv_usb_hcd_check_unlink(void *hcd,void *urb,int status)
{
    struct linuxdrv_usb_request *r;int error=0;
    if(status>=0 || status==-115)return -22;
    lock();r=find_request(urb,1);
    if(!r || r->hcd->image!=hcd || r->state!=REQ_PENDING || !r->linked)error=-43;
    else if(ldrv_u32(urb,U(URB_UNLINKED)))error=-16;
    else ldrv_w32(urb,U(URB_UNLINKED),(uint32_t)status);
    unlock();return error;
}
void linuxdrv_usb_hcd_giveback(void *hcd,void *urb,int status)
{
    struct linuxdrv_usb_request *r;unsigned actual;int unlinked;
    lock();r=find_request(urb,1);
    if(!r || r->hcd->image!=hcd || r->state!=REQ_PENDING || r->linked) { rejections++;unlock();return; }
    actual=ldrv_u32(urb,U(URB_ACTUAL_LENGTH));unlinked=(int32_t)ldrv_u32(urb,U(URB_UNLINKED));
    if(unlinked)status=unlinked;
    if(actual>r->length) { actual=(unsigned)r->length;status=-75;rejections++; }
    else if(!status && actual<r->length && (ldrv_u32(urb,U(URB_TRANSFER_FLAGS))&U(URB_SHORT_NOT_OK)))status=-121;
    r->actual=actual;r->status=status;r->state=REQ_DONE;
    ldrv_w32(urb,U(URB_STATUS),(uint32_t)status);ldrv_w32(urb,U(URB_ACTUAL_LENGTH),actual);
    ldrv_w32(urb,U(URB_USE_COUNT),0);REQUIRE(pending);pending--;unlock();urb_complete(urb);
}
static int prepare_unload(const struct linuxdrv_loaded_module *module)
{
    struct usb_owner *o;struct usb_hcd_entry *h;void *image;int error;
    uintptr_t base=(uintptr_t)module->exec_base;
    if(!sleepable())return -11;
    lock();for(o=owners;o;o=o->next)if(o->site>=base && o->site-base<module->exec_size)o->closing=1;unlock();
    for(;;) {
        lock();image=NULL;
        for(h=controllers;h;h=h->next)if(h->owner && h->owner->closing &&
            h->owner->site>=base && h->owner->site-base<module->exec_size &&
            (h->state!=STOPPED || h->identity_lease)) {
            image=h->image;break;
        }
        unlock();if(!image)return 0;
        error=linuxdrv_usb_remove_hcd_checked(image);if(error)return error;
        lock();h=find_hcd(image);REQUIRE(h && h->state==STOPPED);h->operations++;unlock();
        leases_release(h);drop(h);
    }
}
#define USB_FN(n,f) {#n,(uintptr_t)(const void *)&f,U(CRC_##n),1,1,0,LINUXDRV_EM_X86_64}
static const struct linuxdrv_symbol symbols[]={
 USB_FN(usb_create_hcd,linuxdrv_usb_create_hcd),USB_FN(usb_add_hcd,linuxdrv_usb_add_hcd),
 USB_FN(usb_remove_hcd,linuxdrv_usb_remove_hcd),USB_FN(usb_put_hcd,linuxdrv_usb_put_hcd),
 USB_FN(usb_hcd_link_urb_to_ep,linuxdrv_usb_hcd_link_urb),USB_FN(usb_hcd_unlink_urb_from_ep,linuxdrv_usb_hcd_unlink_urb),
 USB_FN(usb_hcd_check_unlink_urb,linuxdrv_usb_hcd_check_unlink),USB_FN(usb_hcd_giveback_urb,linuxdrv_usb_hcd_giveback)
};
static struct linuxdrv_kbi_provider provider={.name="linuxdrv_usb",.syms=symbols,
 .sym_count=sizeof(symbols)/sizeof(symbols[0]),.required_machine=LINUXDRV_EM_X86_64,.prepare_unload=prepare_unload};
struct linuxdrv_kbi_provider *linuxdrv_usb_provider_get(void) { return &provider; }
int linuxdrv_usb_register_kbi(struct linuxdrv_loader_ctx *ctx) { return linuxdrv_loader_register_provider(ctx,&provider); }
