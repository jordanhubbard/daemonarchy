/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_USB_H
#define LINUXDRV_USB_H
#include "linuxdrv_core.h"
#ifdef __cplusplus
extern "C" {
#endif

#define LINUXDRV_USB_BACKEND_ABI 1U
#define LINUXDRV_USB_MAX_TRANSFER (1024U*1024U)
#define LINUXDRV_USB_MAX_REQUESTS 32U
#define LINUXDRV_USB_SHORT_NOT_OK 1U
#define LINUXDRV_USB_ZERO_PACKET 64U
struct linuxdrv_usb_request;
/* Publish/withdraw are sleepable. Publish may synchronously enumerate devices
 * through the controller APIs. A failed withdraw retains its cookie and bus;
 * no HCD stop, descriptor release or callback-code release follows it.
 * completed is allocation-free and IRQ safe; it only schedules native work.
 * Code/storage of an installed backend must outlive every controller. */
struct linuxdrv_usb_backend {
    unsigned version,size;
    int (*publish)(void *hcd,void **cookie);
    int (*withdraw)(void *cookie);
    void (*completed)(void *cookie,struct linuxdrv_usb_request *);
};
struct linuxdrv_usb_device_spec {
    unsigned address,parent_address,port,speed,max_packet;
};
int linuxdrv_usb_set_backend(const struct linuxdrv_usb_backend *);
int linuxdrv_usb_quiescent(void);
unsigned linuxdrv_usb_controller_count(void);
unsigned linuxdrv_usb_pending_count(void);
unsigned linuxdrv_usb_rejections(void);
struct linuxdrv_kbi_provider *linuxdrv_usb_provider_get(void);
int linuxdrv_usb_register_kbi(struct linuxdrv_loader_ctx *);
void *linuxdrv_usb_create_hcd_for(const void *site,const void *driver,void *controller,const char *);
void *linuxdrv_usb_create_hcd(const void *,void *,const char *);
int linuxdrv_usb_add_hcd(void *,unsigned,unsigned long);
void linuxdrv_usb_remove_hcd(void *);
int linuxdrv_usb_remove_hcd_checked(void *);
void linuxdrv_usb_put_hcd(void *);
int linuxdrv_usb_put_hcd_checked(void *);
/* Root operations run sleepably outside the native USB bus mutex. Device,
 * endpoint and request setup/cancel calls are serialized by the native bus's
 * worker; foreign giveback and the HCD list helpers may run on other CPUs. */
int linuxdrv_usb_root_control(void *,unsigned,unsigned,unsigned,void *,unsigned);
int linuxdrv_usb_root_status(void *,void *,unsigned);
int linuxdrv_usb_device_add(void *,const struct linuxdrv_usb_device_spec *,void **);
int linuxdrv_usb_device_address(void *,unsigned);
int linuxdrv_usb_device_remove(void *);
int linuxdrv_usb_endpoint_set(void *,const unsigned char descriptor[7]);
int linuxdrv_usb_endpoint_remove(void *,unsigned);
int linuxdrv_usb_endpoint_reset(void *,unsigned);
void *linuxdrv_usb_system_device(void *);
/* Requests and coherent buffers are cached by the controller, not by native
 * usb_xfer objects. release returns an idle slot only after HCD calls and
 * completion notifications return. No in-flight request can be recycled. */
struct linuxdrv_usb_request *linuxdrv_usb_request_get(void *,unsigned,size_t,void *);
int linuxdrv_usb_request_submit(struct linuxdrv_usb_request *,const unsigned char *,const void *,size_t,unsigned,unsigned);
int linuxdrv_usb_request_cancel(struct linuxdrv_usb_request *,int);
int linuxdrv_usb_request_result(struct linuxdrv_usb_request *,void *,size_t,size_t *,int *);
int linuxdrv_usb_request_release(struct linuxdrv_usb_request *);
void *linuxdrv_usb_request_cookie(struct linuxdrv_usb_request *);
void *linuxdrv_usb_request_buffer(struct linuxdrv_usb_request *,size_t *);
int linuxdrv_usb_hcd_link_urb(void *,void *);
void linuxdrv_usb_hcd_unlink_urb(void *,void *);
int linuxdrv_usb_hcd_check_unlink(void *,void *,int);
void linuxdrv_usb_hcd_giveback(void *,void *,int);
#ifdef _KERNEL
int linuxdrv_usb_freebsd_init(void);
int linuxdrv_usb_freebsd_fini(void);
#endif
#ifdef __cplusplus
}
#endif
#endif
