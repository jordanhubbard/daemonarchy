/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_DEVICE_H
#define LINUXDRV_DEVICE_H
#include "linuxdrv_loader.h"
#ifdef __cplusplus
extern "C" {
#endif
struct linuxdrv_device_info {
    unsigned id,class_id,parent_id,parent_external;
    uint32_t number;
    const char *name;
    const void *image;
};
/* Sleepable publication; callbacks may inspect snapshots, not mutate devices.
 * Backend storage/code must remain loaded until successful replacement. */
struct linuxdrv_device_backend {
    unsigned version,size;
    int (*publish)(const struct linuxdrv_device_info *,void **);
    int (*withdraw)(void *);
};
/* get is non-sleeping and returns a canonical Linux device with one reference.
 * put releases exactly one reference, returns 0 for success, -ENOENT for an
 * unknown pointer. It must be IRQ safe, including deferred native disposal. */
struct linuxdrv_device_external_ops {
    unsigned version,size;
    void *(*get)(const void *);
    int (*put)(const void *);
    /* Sleepable canonical external endpoints; flags are STATELESS=1 or
     * managed=0, with PM_RUNTIME=4 recorded by the always-active profile. */
    int (*link_add)(const void *,const void *,unsigned,void **);
    int (*link_del)(void *);
};
int linuxdrv_device_init(void);
int linuxdrv_device_fini(void);
void linuxdrv_device_drain(void);
int linuxdrv_device_quiescent(void);
unsigned linuxdrv_device_count(void);
unsigned linuxdrv_device_owner_count(void);
int linuxdrv_device_set_backend(const struct linuxdrv_device_backend *);
int linuxdrv_device_set_external_ops(const struct linuxdrv_device_external_ops *);
/* Snapshot pointers remain borrowed from a device reference held by caller. */
int linuxdrv_device_info(const void *,struct linuxdrv_device_info *);
void *linuxdrv_device_create_for(const void *,const void *,void *,uint32_t,void *,const char *,...);
void *linuxdrv_device_create(const void *,void *,uint32_t,void *,const char *,...);
void linuxdrv_device_destroy(const void *,uint32_t);
int linuxdrv_device_destroy_checked(const void *,uint32_t);
void *linuxdrv_get_device(const void *);
void linuxdrv_put_device(const void *);
/* Sleepable: return one retained canonical parent of a published anchor.
 * Uses the native registry, never a parent pointer read from foreign memory.
 * NULL means unknown/withdrawn anchor or no parent; release with put_device. */
void *linuxdrv_device_parent_get(const void *);
/* The selected modules treat the returned link as opaque. Managed return
 * values are borrowed; STATELESS additions each require a matching deletion. */
void *linuxdrv_device_link_add_for(const void *,const void *,const void *,unsigned);
void *linuxdrv_device_link_add(const void *,const void *,unsigned);
void linuxdrv_device_link_del(void *);
int linuxdrv_device_link_del_checked(void *);
int linuxdrv_device_links_purge(const void *);
unsigned linuxdrv_device_link_count(void);
int linuxdrv_device_power_begin(void);
void linuxdrv_device_power_end(void);
int linuxdrv_device_prepare_unload(const struct linuxdrv_loaded_module *);
#ifdef __cplusplus
}
#endif
#endif
