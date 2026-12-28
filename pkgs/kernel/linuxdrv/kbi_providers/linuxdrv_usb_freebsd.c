/*- SPDX-License-Identifier: BSD-2-Clause
 * Native USB bus for the measured Linux virtual USB2 HCD runtime. Foreign
 * setup and cancellation run on a sleepable worker, outside the USB mutex.
 * The USB core retains transfers until giveback and notification drain;
 * inline transfer metadata has exactly the native transfer's lifetime.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/condvar.h>
#include <sys/sx.h>
#include <sys/callout.h>
#include <sys/taskqueue.h>
#include <sys/priority.h>
#include <dev/usb/usb.h>
#include <dev/usb/usbdi.h>
#include <dev/usb/usb_core.h>
#include <dev/usb/usb_busdma.h>
#include <dev/usb/usb_process.h>
#include <dev/usb/usb_transfer.h>
#include <dev/usb/usb_device.h>
#include <dev/usb/usb_hub.h>
#include <dev/usb/usb_util.h>
#include <dev/usb/usb_controller.h>
#include <dev/usb/usb_bus.h>
#include "../include/linuxdrv_usb.h"
#include "../include/linuxdrv_pci.h"
#include "linuxdrv_usb_abi_6_12_6_x86_64.h"
#include "bus_if.h"
#include "device_if.h"

MALLOC_DEFINE(M_LINUXDRV_USBUS,"linuxdrv_usbus","Linux binary native USB bus");
#define NATIVE_DEVICES 128U
#define TD_QUEUED 1U
#define TD_SUBMITTED 2U
struct native_usb_device {
    void *image;
    uint32_t endpoints,reset_mask;
    unsigned retired;
    unsigned char descriptors[32][7];
};
struct native_usb_td {
    struct native_usb_td *next;
    struct usb_xfer *xfer;
    struct linuxdrv_usb_request *request;
    unsigned state,in,frame;
    usb_error_t cancel,error;
    size_t length;
    unsigned char setup[8];
};
struct native_usbus {
    struct usb_bus bus;
    struct usb_device *devices[NATIVE_DEVICES];
    struct native_usb_device foreign[NATIVE_DEVICES];
    struct native_usb_td *transfers;
    device_t dev,parent;
    void *hcd,*system_device;
    struct sx control;
    struct task work;
    struct taskqueue *queue;
    struct callout poll;
    unsigned detaching,bus_allocated;
    unsigned char root_reply[256];
    struct native_usbus *next;
};
static struct native_usbus *controllers;
static driver_t *native_bus_driver;
static devclass_t native_bus_class;
static const struct usb_pipe_methods pipe_methods;
static void native_work(void *,int);
static void native_poll(void *);
static unsigned ep_index(unsigned a) { return (a&15)+((a&0x80) ? 16 : 0); }
static struct native_usbus *from_device(struct usb_device *d)
{ return (struct native_usbus *)d->bus; }
static usb_error_t native_error(int error)
{
    switch(error) {
    case 0:return USB_ERR_NORMAL_COMPLETION;
    case -32:return USB_ERR_STALLED;
    case -104:case -108:case -125:return USB_ERR_CANCELLED;
    case -110:return USB_ERR_TIMEOUT;
    case -12:case -28:return USB_ERR_NOMEM;
    case -121:return USB_ERR_SHORT_XFER;
    default:return USB_ERR_IOERROR;
    }
}
static void schedule(struct native_usbus *n)
{
    int error=taskqueue_enqueue(n->queue,&n->work);
    KASSERT(!error,("linuxdrv USB worker enqueue failed: %d",error));
}
/* Standard root descriptors are native wire bytes. Class operations and the
 * actual port bitmap belong to the foreign HCD, including all six arguments. */
static const unsigned char root_device[]={18,UDESC_DEVICE,0,2,UDCLASS_HUB,0,1,64,
    0,0,0,0,0,1,1,2,0,1};
static const unsigned char root_config[]={9,UDESC_CONFIG,25,0,1,1,0,0xc0,0,
    9,UDESC_INTERFACE,0,0,1,UDCLASS_HUB,0,0,0,
    7,UDESC_ENDPOINT,0x81,UE_INTERRUPT,16,0,12};
static const unsigned char root_qualifier[]={10,UDESC_DEVICE_QUALIFIER,0,2,
    UDCLASS_HUB,0,1,64,1,0};
static usb_error_t root_control(struct usb_device *d,struct usb_device_request *req,
    const void **reply,uint16_t *length)
{
    struct native_usbus *n=from_device(d);
    unsigned value=UGETW(req->wValue),index=UGETW(req->wIndex),len=UGETW(req->wLength),foreign_length;
    const void *data=NULL;
    int error=0;
    USB_BUS_LOCK_ASSERT(&n->bus,MA_OWNED);
    *reply=NULL;*length=0;
    if((req->bmRequestType&0x60)==UT_CLASS) {
        if(len>sizeof(n->root_reply) || (!(req->bmRequestType&UT_READ) && len))return USB_ERR_STALLED;
        USB_BUS_UNLOCK(&n->bus);sx_xlock(&n->control);
        memset(n->root_reply,0,sizeof(n->root_reply));
        /* Linux's hub core asks for its full fixed descriptor. FreeBSD first
         * asks for a short prefix; its length must not make a real HCD reject
         * an otherwise valid descriptor operation. Return only that prefix. */
        foreign_length=(req->bRequest==UR_GET_DESCRIPTOR && (value>>8)==UDESC_HUB) ?
            MAX(len,LDRV_USB_HUB_DESCRIPTOR_SIZE) : len;
        error=linuxdrv_usb_root_control(n->hcd,(req->bmRequestType<<8)|req->bRequest,
            value,index,n->root_reply,foreign_length);
        if(!error && (req->bmRequestType&UT_READ)) {
            if(req->bRequest==UR_GET_DESCRIPTOR)len=MIN(len,n->root_reply[0]);
            else if(req->bRequest==UR_GET_STATUS)len=MIN(len,4U);
            else error=-95;
        } else len=0;
        sx_xunlock(&n->control);USB_BUS_LOCK(&n->bus);
        if(error)return native_error(error);
        *reply=n->root_reply;*length=len;return 0;
    }
    if((req->bmRequestType&0x60)!=UT_STANDARD)return USB_ERR_STALLED;
    switch(req->bRequest) {
    case UR_GET_DESCRIPTOR:
        if(req->bmRequestType!=UT_READ_DEVICE)return USB_ERR_STALLED;
        switch(value>>8) {
        case UDESC_DEVICE:if(value&255)return USB_ERR_STALLED;data=root_device;len=sizeof(root_device);break;
        case UDESC_CONFIG:if(value&255)return USB_ERR_STALLED;data=root_config;len=sizeof(root_config);break;
        case UDESC_DEVICE_QUALIFIER:if(value&255)return USB_ERR_STALLED;data=root_qualifier;len=sizeof(root_qualifier);break;
        case UDESC_STRING:
            if((value&255)==0) { data="\x04\x03\x09\x04";len=4; }
            else if((value&255)<=2) {
                len=usb_make_str_desc(n->root_reply,sizeof(n->root_reply),
                    (value&255)==1 ? "Daemonarchy" : "Linux virtual USB2 bridge");
                data=n->root_reply;
            } else return USB_ERR_STALLED;
            break;
        default:return USB_ERR_STALLED;
        }
        break;
    case UR_GET_CONFIG:
        if(req->bmRequestType!=UT_READ_DEVICE)return USB_ERR_STALLED;
        data="\x01";len=1;break;
    case UR_GET_INTERFACE:
        if(req->bmRequestType!=UT_READ_INTERFACE || index)return USB_ERR_STALLED;
        data="\0";len=1;break;
    case UR_GET_STATUS:
        if(req->bmRequestType==UT_READ_DEVICE)data="\x01\0";
        else if(req->bmRequestType==UT_READ_INTERFACE || req->bmRequestType==UT_READ_ENDPOINT)data="\0\0";
        else return USB_ERR_STALLED;
        len=2;break;
    case UR_SET_ADDRESS:
        if(req->bmRequestType!=UT_WRITE_DEVICE || value!=USB_ROOT_HUB_ADDR)return USB_ERR_STALLED;
        len=0;break;
    case UR_SET_CONFIG:
        if(req->bmRequestType!=UT_WRITE_DEVICE || value>1)return USB_ERR_STALLED;
        len=0;break;
    case UR_SET_INTERFACE:
        if(req->bmRequestType!=UT_WRITE_INTERFACE || value || index)return USB_ERR_STALLED;
        len=0;break;
    default:return USB_ERR_STALLED;
    }
    *reply=data;*length=MIN(len,(unsigned)UGETW(req->wLength));return 0;
}
static usb_error_t device_init(struct usb_device *d)
{
    struct native_usbus *n=from_device(d);
    struct linuxdrv_usb_device_spec spec;
    unsigned speed;
    int error;
    if(!d->parent_hub)return 0;
    if(d->device_index>=NATIVE_DEVICES)return USB_ERR_INVAL;
    switch(d->speed) {
    case USB_SPEED_LOW:speed=1;break;
    case USB_SPEED_FULL:speed=2;break;
    case USB_SPEED_HIGH:speed=3;break;
    default:return USB_ERR_INVAL;
    }
    /* Linux's USB2 hub core probes full/high-speed EP0 at 64 bytes and low
     * speed at 8. Seed that descriptor before enable_device creates firmware
     * endpoints. Native USB subsequently learns and updates the actual MPS. */
    if(d->speed==USB_SPEED_HIGH || d->speed==USB_SPEED_FULL) {
        d->ddesc.bMaxPacketSize=64;USETW(d->ctrl_ep_desc.wMaxPacketSize,64);
    }
    spec=(struct linuxdrv_usb_device_spec){d->device_index,
        d->parent_hub->device_index,d->port_no,speed,d->ddesc.bMaxPacketSize};
    sx_xlock(&n->control);
    if(n->foreign[d->device_index].image)error=-16;
    else error=linuxdrv_usb_device_add(n->hcd,&spec,&n->foreign[d->device_index].image);
    sx_xunlock(&n->control);return native_error(error);
}
/* USB's device_uninit cannot return an error. Preserve failed foreign cleanup
 * independently of the native device storage and retry it before bus removal. */
static int retire_device(struct native_usb_device *d)
{
    unsigned i;
    int error;
    if(!d->image)return 0;
    for(i=1;i<32;i++)if(d->endpoints&(1U<<i)) {
        error=linuxdrv_usb_endpoint_remove(d->image,(i&15)|(i>=16 ? 0x80 : 0));
        if(error)return error;
        d->endpoints&=~(1U<<i);
    }
    error=linuxdrv_usb_device_remove(d->image);
    if(!error)memset(d,0,sizeof(*d));
    return error;
}
static void device_uninit(struct usb_device *d)
{
    struct native_usbus *n=from_device(d);
    struct native_usb_device *f=&n->foreign[d->device_index];
    if(!d->parent_hub)return;
    sx_xlock(&n->control);f->retired=1;(void)retire_device(f);sx_xunlock(&n->control);
    schedule(n);
}
static usb_error_t set_address(struct usb_device *d,struct mtx *mtx,uint16_t address)
{
    struct native_usbus *n=from_device(d);
    int error;
    if(address!=d->device_index || address>=NATIVE_DEVICES)return USB_ERR_INVAL;
    if(!d->parent_hub) { d->address=address;return 0; }
    if(mtx)mtx_unlock(mtx);
    sx_xlock(&n->control);
    error=linuxdrv_usb_device_address(n->foreign[address].image,address);
    sx_xunlock(&n->control);
    if(mtx)mtx_lock(mtx);
    if(!error)d->address=address;
    return native_error(error);
}
static void endpoint_init(struct usb_device *d,struct usb_endpoint_descriptor *desc,
    struct usb_endpoint *ep)
{
    (void)d;
    if((desc->bmAttributes&UE_XFERTYPE)!=UE_ISOCHRONOUS)ep->methods=&pipe_methods;
}
static void clear_stall(struct usb_device *d,struct usb_endpoint *ep)
{
    struct native_usbus *n=from_device(d);
    USB_BUS_LOCK_ASSERT(&n->bus,MA_OWNED);
    if(d->parent_hub) {
        n->foreign[d->device_index].reset_mask|=1U<<ep_index(ep->edesc->bEndpointAddress);
        schedule(n);
    }
}
static void transfer_setup(struct usb_setup_params *p)
{
    struct usb_xfer *x=p->curr_xfer;
    p->hc_max_packet_size=1024;p->hc_max_packet_count=1;
    p->hc_max_frame_size=LINUXDRV_USB_MAX_TRANSFER;
    usbd_transfer_setup_sub(p);
    if(p->err)return;
    if((x->endpoint->edesc->bmAttributes&UE_XFERTYPE)==UE_ISOCHRONOUS) {
        p->err=USB_ERR_INVAL;return;
    }
    x->flags_int.bdma_enable=0;
    p->size[0]+=(-p->size[0])&(USB_HOST_ALIGN-1);
    if(p->buf)x->td_start[0]=USB_ADD_BYTES(p->buf,p->size[0]);
    p->size[0]+=sizeof(struct native_usb_td);
}
static void get_dma_delay(struct usb_device *d,uint32_t *delay)
{ (void)d;*delay=0; } /* giveback precedes native done; no guessed DMA delay */
static void pipe_open(struct usb_xfer *x) { (void)x; }
static void pipe_close(struct usb_xfer *x)
{
    struct native_usbus *n=(struct native_usbus *)x->xroot->bus;
    struct native_usb_td *td=x->td_start[0];
    USB_BUS_LOCK_ASSERT(&n->bus,MA_OWNED);
    if(td && td->state) { td->cancel=USB_ERR_CANCELLED;schedule(n); }
    else usbd_transfer_done(x,USB_ERR_CANCELLED);
}
static void transfer_timeout(void *argument)
{
    struct usb_xfer *x=argument;
    struct native_usb_td *td=x->td_start[0];
    USB_BUS_LOCK_ASSERT(x->xroot->bus,MA_OWNED);
    if(td && td->state) {
        td->cancel=USB_ERR_TIMEOUT;schedule((struct native_usbus *)x->xroot->bus);
    }
}
static void pipe_enter(struct usb_xfer *x) { (void)x; }
static void pipe_start(struct usb_xfer *x)
{
    struct native_usbus *n=(struct native_usbus *)x->xroot->bus;
    struct native_usb_td *td=x->td_start[0];
    USB_BUS_LOCK_ASSERT(&n->bus,MA_OWNED);
    if(n->detaching || !td) { usbd_transfer_done(x,USB_ERR_CANCELLED);return; }
    KASSERT(!td->state,("linuxdrv USB transfer restarted before drain"));
    memset(td,0,sizeof(*td));td->state=TD_QUEUED;td->xfer=x;
    td->next=n->transfers;n->transfers=td;
    x->flags_int.can_cancel_immed=1;
    if(x->timeout)usbd_transfer_timeout_ms(x,transfer_timeout,x->timeout);
    schedule(n);
}
static const struct usb_pipe_methods pipe_methods={pipe_open,pipe_close,pipe_enter,pipe_start,NULL};
static const struct usb_bus_methods bus_methods={
    .roothub_exec=root_control,.endpoint_init=endpoint_init,.xfer_setup=transfer_setup,
    .get_dma_delay=get_dma_delay,.device_init=device_init,.device_uninit=device_uninit,
    .set_address=set_address,.clear_stall=clear_stall,
};
static int endpoint_prepare(struct native_usbus *n,struct usb_xfer *x)
{
    struct usb_device *d=x->xroot->udev;
    struct native_usb_device *f=&n->foreign[d->device_index];
    unsigned char desc[7];
    unsigned i;
    uint32_t reset;
    int error;
    if(!f->image || f->retired)return -19;
    memcpy(desc,x->endpoint->edesc,sizeof(desc));i=ep_index(desc[2]);
    USB_BUS_LOCK(&n->bus);reset=f->reset_mask&(1U<<i);f->reset_mask&=~reset;USB_BUS_UNLOCK(&n->bus);
    if(reset && (!i || (f->endpoints&(1U<<i)))) {
        error=linuxdrv_usb_endpoint_reset(f->image,desc[2]);
        if(error) {
            USB_BUS_LOCK(&n->bus);f->reset_mask|=reset;USB_BUS_UNLOCK(&n->bus);
            return error;
        }
    }
    if(!i)return linuxdrv_usb_endpoint_set(f->image,desc);
    if((f->endpoints&(1U<<i)) && !memcmp(f->descriptors[i],desc,sizeof(desc)))return 0;
    if(f->endpoints&(1U<<i)) {
        error=linuxdrv_usb_endpoint_remove(f->image,desc[2]);
        if(error)return error;
        f->endpoints&=~(1U<<i);
    }
    error=linuxdrv_usb_endpoint_set(f->image,desc);
    if(!error) { f->endpoints|=1U<<i;memcpy(f->descriptors[i],desc,sizeof(desc)); }
    return error;
}
/* The worker holds control, never the bus mutex, while calling Linux. Once a
 * TD is linked, native drain cannot free it until finish_transfer queues done.
 * Completion callbacks can immediately free the xfer; do not use td afterward. */
static void finish_transfer(struct native_usbus *n,struct native_usb_td *td,size_t actual,int status)
{
    struct usb_xfer *x=td->xfer;
    struct native_usb_td **link;
    unsigned frame=td->frame;
    void *buffer=NULL;
    if(td->request)buffer=linuxdrv_usb_request_buffer(td->request,NULL);
    USB_BUS_LOCK(&n->bus);
    if(td->in && actual && buffer)usbd_copy_in(&x->frbuffers[frame],0,buffer,actual);
    if(td->request) {
        int error;
        USB_BUS_UNLOCK(&n->bus);error=linuxdrv_usb_request_release(td->request);
        if(error) { schedule(n);return; }
        USB_BUS_LOCK(&n->bus);td->request=NULL;
    }
    for(link=&n->transfers;*link && *link!=td;link=&(*link)->next){}
    KASSERT(*link==td,("linuxdrv USB lost native transfer"));*link=td->next;
    if(frame) { x->frlengths[0]=8;if(x->nframes>1)x->frlengths[1]=actual; }
    else x->frlengths[0]=actual;
    x->aframes=x->nframes;
    {
        usb_error_t error=td->cancel ? td->cancel : td->error ? td->error : native_error(status);
        td->state=0;td->xfer=NULL;
        usbd_transfer_done(x,error);
    }
    USB_BUS_UNLOCK(&n->bus);
}
static void native_work(void *argument,int pending_count)
{
    struct native_usbus *n=argument;
    struct native_usb_td *td,*next;
    unsigned char bits[16];
    unsigned i;
    int length;
    (void)pending_count;
    sx_xlock(&n->control);
    USB_BUS_LOCK(&n->bus);td=n->transfers;USB_BUS_UNLOCK(&n->bus);
    for(;td;td=next) {
        struct usb_xfer *x=td->xfer;
        struct usb_device *d=x->xroot->udev;
        unsigned type=x->endpoint->edesc->bmAttributes&UE_XFERTYPE;
        unsigned flags=0,interval=0;
        size_t actual=0;
        int status=0,error=0;
        USB_BUS_LOCK(&n->bus);next=td->next;
        if(n->detaching && !td->cancel)td->cancel=USB_ERR_CANCELLED;
        if(td->state==TD_QUEUED) {
            if(td->cancel) { USB_BUS_UNLOCK(&n->bus);finish_transfer(n,td,0,-125);continue; }
            td->frame=type==UE_CONTROL ? 1 : 0;
            if(type==UE_CONTROL) {
                if(!x->flags_int.control_hdr || x->flags.manual_status ||
                    x->frlengths[0]!=8 || x->nframes>2)error=-95;
                else {
                    usbd_copy_out(&x->frbuffers[0],0,td->setup,8);
                    td->in=!!(td->setup[0]&UT_READ);
                    td->length=x->nframes==2 ? x->frlengths[1] : 0;
                    if((td->setup[6]|((unsigned)td->setup[7]<<8))!=td->length)error=-95;
                }
            } else {
                if(x->nframes!=1)error=-95;
                td->in=!!(x->endpointno&UE_DIR_IN);td->length=x->frlengths[0];
            }
            if(td->length>LINUXDRV_USB_MAX_TRANSFER)error=-95;
            if(!x->flags_int.short_xfer_ok)flags|=LINUXDRV_USB_SHORT_NOT_OK;
            if(x->flags.force_short_xfer && !td->in && type==UE_BULK)flags|=LINUXDRV_USB_ZERO_PACKET;
            if(type==UE_INTERRUPT)interval=MAX(1U,x->interval)*(d->speed==USB_SPEED_HIGH ? 8U : 1U);
            USB_BUS_UNLOCK(&n->bus);
            if(!error)error=endpoint_prepare(n,x);
            if(!error) {
                td->request=linuxdrv_usb_request_get(n->foreign[d->device_index].image,
                    x->endpointno,td->length,td);
                if(!td->request)error=-12;
            }
            if(!error) {
                void *buffer=linuxdrv_usb_request_buffer(td->request,NULL);
                KASSERT(buffer,("linuxdrv USB reserved buffer missing"));
                USB_BUS_LOCK(&n->bus);
                if(!td->in && td->length)usbd_copy_out(&x->frbuffers[td->frame],0,buffer,td->length);
                if(td->cancel)error=-125;
                USB_BUS_UNLOCK(&n->bus);
                if(!error)error=linuxdrv_usb_request_submit(td->request,type==UE_CONTROL ? td->setup : NULL,
                    NULL,td->length,flags,interval);
            }
            if(error) {
                td->error=native_error(error);
                if(!td->request || !linuxdrv_usb_request_release(td->request)) {
                    td->request=NULL;finish_transfer(n,td,0,error);continue;
                }
                USB_BUS_LOCK(&n->bus);td->cancel=td->error;USB_BUS_UNLOCK(&n->bus);
            }
            USB_BUS_LOCK(&n->bus);td->state=TD_SUBMITTED;USB_BUS_UNLOCK(&n->bus);
        } else USB_BUS_UNLOCK(&n->bus);
        error=linuxdrv_usb_request_result(td->request,NULL,0,&actual,&status);
        if(!error) {
            finish_transfer(n,td,actual,status);continue;
        }
        if(error==-16)schedule(n); /* notification may still be returning */
        USB_BUS_LOCK(&n->bus);error=td->cancel;USB_BUS_UNLOCK(&n->bus);
        if(error) {
            (void)linuxdrv_usb_request_cancel(td->request,error==USB_ERR_TIMEOUT ? -110 : -125);
            error=linuxdrv_usb_request_result(td->request,NULL,0,&actual,&status);
            if(!error)finish_transfer(n,td,actual,status);
            else if(error==-16)schedule(n);
        }
    }
    for(i=2;i<NATIVE_DEVICES;i++)if(n->foreign[i].retired)(void)retire_device(&n->foreign[i]);
    USB_BUS_LOCK(&n->bus);i=n->detaching;USB_BUS_UNLOCK(&n->bus);
    if(!i) {
        length=linuxdrv_usb_root_status(n->hcd,bits,sizeof(bits));
        if(length>0) {
            USB_BUS_LOCK(&n->bus);uhub_root_intr(&n->bus,bits,length);USB_BUS_UNLOCK(&n->bus);
        }
    }
    sx_xunlock(&n->control);
}
static void native_poll(void *argument)
{
    struct native_usbus *n=argument;
    USB_BUS_LOCK_ASSERT(&n->bus,MA_OWNED);
    if(n->detaching)return;
    schedule(n);callout_reset(&n->poll,MAX(1,hz/10),native_poll,n);
}
static void completed(void *cookie,struct linuxdrv_usb_request *request)
{ (void)request;KASSERT(cookie,("linuxdrv USB completion before publication cookie"));schedule(cookie); }
static int controller_probe(device_t dev)
{
    struct native_usbus *n=device_get_ivars(dev);
    if(!n || !n->hcd)return ENXIO;
    device_set_desc(dev,"Linux binary virtual USB2 controller");return BUS_PROBE_DEFAULT;
}
static int controller_attach(device_t dev)
{
    struct native_usbus *n=device_get_ivars(dev);
    int error;
    n->bus.parent=dev;n->bus.devices=n->devices;n->bus.devices_max=NATIVE_DEVICES;
    n->bus.dma_bits=32;n->bus.usbrev=USB_REV_2_0;n->bus.methods=&bus_methods;
    n->bus.control_ep_quirk=1; /* full USB2 control request fits one Linux URB */
    if(usb_bus_mem_alloc_all(&n->bus,USB_GET_DMA_TAG(dev),NULL))return ENOMEM;
    n->bus_allocated=1;callout_init_mtx(&n->poll,&n->bus.bus_mtx,0);
    n->bus.bdev=device_add_child(dev,"usbus",DEVICE_UNIT_ANY);
    if(!n->bus.bdev)return ENOMEM;
    device_set_ivars(n->bus.bdev,&n->bus);
    error=device_probe_and_attach(n->bus.bdev);
    if(error)return error;
    USB_BUS_LOCK(&n->bus);callout_reset(&n->poll,MAX(1,hz/10),native_poll,n);USB_BUS_UNLOCK(&n->bus);
    return 0;
}
static int controller_detach(device_t dev)
{
    struct native_usbus *n=device_get_ivars(dev);
    unsigned i;
    int error;
    /* Explicit owner removal precedes transport teardown. Arbitrary newbus
     * detach cannot skip foreign queue/DMA/code drain or discard the cookie. */
    if(!n || !n->detaching)return EBUSY;
    if(n->bus.bdev) {
        error=device_delete_children(dev);if(error)return error;
        n->bus.bdev=NULL;
    }
    if(!n->bus_allocated)return 0;
    callout_drain(&n->poll);taskqueue_drain(n->queue,&n->work);
    sx_xlock(&n->control);
    error=0;
    for(i=2;i<NATIVE_DEVICES;i++)if(n->foreign[i].image) {
        n->foreign[i].retired=1;if(retire_device(&n->foreign[i]))error=EBUSY;
    }
    sx_xunlock(&n->control);
    if(error || n->transfers)return EBUSY;
    usb_bus_mem_free_all(&n->bus,NULL);n->bus_allocated=0;return 0;
}
static int controller_suspend(device_t dev)
{ (void)dev;return EOPNOTSUPP; } /* physical power integration remains unqualified */
static device_method_t controller_methods[]={
    DEVMETHOD(device_probe,controller_probe),DEVMETHOD(device_attach,controller_attach),
    DEVMETHOD(device_detach,controller_detach),DEVMETHOD(device_suspend,controller_suspend),
    DEVMETHOD_END
};
static driver_t controller_driver={.name="linuxdrv_usb",.methods=controller_methods,.size=1};
DRIVER_MODULE(linuxdrv_usb_bus,linuxdrv_pci,controller_driver,0,0);
static void dispose(struct native_usbus *n)
{ taskqueue_free(n->queue);sx_destroy(&n->control);free(n,M_LINUXDRV_USBUS); }
static int publish(void *hcd,void **cookie)
{
    struct native_usbus *n;
    device_t parent=linuxdrv_pci_native_device(linuxdrv_usb_system_device(hcd));
    int error,drain_error,detach_error;
    *cookie=NULL;
    if(!parent)return -19;
    n=malloc(sizeof(*n),M_LINUXDRV_USBUS,M_WAITOK|M_ZERO);
    n->hcd=hcd;n->parent=parent;n->system_device=linuxdrv_usb_system_device(hcd);
    sx_init(&n->control,"linuxdrv USB control");TASK_INIT(&n->work,0,native_work,n);
    n->queue=taskqueue_create_fast("linuxdrv USB",M_WAITOK,taskqueue_thread_enqueue,&n->queue);
    error=taskqueue_start_threads(&n->queue,1,PI_DISK,"linuxdrv USB");
    if(error) { dispose(n);return -error; }
    bus_topo_lock();n->dev=device_add_child(parent,"linuxdrv_usb",DEVICE_UNIT_ANY);
    if(!n->dev) { bus_topo_unlock();dispose(n);return -12; }
    device_set_ivars(n->dev,n);
    /* The native explore process may enqueue URBs before attach returns. */
    *cookie=n;
    error=device_probe_and_attach(n->dev);
    if(error) {
        n->detaching=1;
        /* Failed newbus attach does not call detach. Drain its partial state
         * explicitly before deleting its unbound device and publication. */
        /* Both calls are made outside KASSERT: it is empty without INVARIANTS, and then nothing would drain or delete. */
        drain_error=controller_detach(n->dev);
        KASSERT(!drain_error,("linuxdrv USB failed attach could not drain"));
        (void)drain_error;
        detach_error=device_delete_child(parent,n->dev);
        KASSERT(!detach_error,("linuxdrv USB failed attach child retained"));
        (void)detach_error;
        *cookie=NULL;bus_topo_unlock();dispose(n);return -error;
    }
    n->next=controllers;controllers=n;bus_topo_unlock();return 0;
}
static int withdraw(void *cookie)
{
    struct native_usbus *n=cookie,**link;
    int error;
    bus_topo_lock();
    USB_BUS_LOCK(&n->bus);n->detaching=1;USB_BUS_UNLOCK(&n->bus);
    schedule(n);error=device_delete_child(n->parent,n->dev);
    if(!error) {
        for(link=&controllers;*link && *link!=n;link=&(*link)->next){}
        KASSERT(*link==n,("linuxdrv USB native controller missing"));*link=n->next;
    }
    bus_topo_unlock();if(error)return -error;
    dispose(n);return 0;
}
static int pre_remove(void *system_device)
{
    struct native_usbus *n;
    void *hcd;
    int error;
    for(;;) {
        bus_topo_lock();
        for(n=controllers;n && n->system_device!=system_device;n=n->next){}
        hcd=n ? n->hcd : NULL;bus_topo_unlock();
        if(!hcd)return 0;
        error=linuxdrv_usb_remove_hcd_checked(hcd);if(error)return error;
    }
}
static const struct linuxdrv_usb_backend backend={1,sizeof(backend),publish,withdraw,completed};
/* usbus's driver is private to native usb. Reuse its registered class under
 * our controller through newbus's public APIs; the usb KLD dependency keeps
 * its code resident. No native kernel source or private USB internals change. */
static int register_native_bus(void)
{
    static const char *const names[]={"xhci","ehci","ohci","uhci","bce_vhci","dwcotg"};
    driver_t **drivers;
    unsigned i;
    int count,j,error=ENXIO;
    bus_topo_lock();native_bus_class=devclass_create("linuxdrv_usb");
    for(i=0;i<nitems(names) && !native_bus_driver;i++) {
        devclass_t dc=devclass_find(names[i]);
        if(!dc || devclass_get_drivers(dc,&drivers,&count))continue;
        for(j=0;j<count;j++)if(!strcmp(drivers[j]->name,"usbus")) {
            native_bus_driver=drivers[j];break;
        }
        free(drivers,M_TEMP);
    }
    if(native_bus_driver)error=devclass_add_driver(native_bus_class,native_bus_driver,BUS_PASS_DEFAULT,NULL);
    if(error)native_bus_driver=NULL;
    bus_topo_unlock();return error;
}
int linuxdrv_usb_freebsd_init(void)
{
    int error=register_native_bus();
    if(error)return -error;
    error=linuxdrv_pci_register_client(pre_remove);
    if(!error) {
        error=linuxdrv_usb_set_backend(&backend);
        if(error)(void)linuxdrv_pci_unregister_client(pre_remove);
    }
    if(error) {
        bus_topo_lock();(void)devclass_delete_driver(native_bus_class,native_bus_driver);bus_topo_unlock();
        native_bus_driver=NULL;
    }
    return error;
}
int linuxdrv_usb_freebsd_fini(void)
{
    int error;
    if(!linuxdrv_usb_quiescent() || controllers)return -16;
    error=linuxdrv_pci_unregister_client(pre_remove);if(error)return error;
    error=linuxdrv_usb_set_backend(NULL);
    if(!error) {
        bus_topo_lock();error=-devclass_delete_driver(native_bus_class,native_bus_driver);bus_topo_unlock();
    }
    if(error) {
        (void)linuxdrv_usb_set_backend(&backend);
        (void)linuxdrv_pci_register_client(pre_remove);
    } else native_bus_driver=NULL;
    return error;
}
