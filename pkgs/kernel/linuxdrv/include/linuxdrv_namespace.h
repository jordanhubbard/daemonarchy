/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_NAMESPACE_H
#define LINUXDRV_NAMESPACE_H
#include "linuxdrv_loader.h"
#ifdef __cplusplus
extern "C" {
#endif
#define LINUXDRV_NAMESPACE_BACKEND_VERSION 1U
struct linuxdrv_class_info {
    unsigned id;
    const char *name;
    const void *image;
};
/* Sleepable publication callbacks. The name/image remain valid until withdraw
 * succeeds. Callbacks may inspect counts, but must not mutate this namespace. */
struct linuxdrv_namespace_backend {
    unsigned version,size;
    int (*publish)(const struct linuxdrv_class_info *,void **);
    int (*withdraw)(void *);
};
int linuxdrv_namespace_init(void);
int linuxdrv_namespace_fini(void);
int linuxdrv_namespace_quiescent(void);
int linuxdrv_namespace_set_backend(const struct linuxdrv_namespace_backend *);
int linuxdrv_namespace_class_info(const void *,struct linuxdrv_class_info *);
/* Device images retain class storage across class unregister/module cleanup. */
int linuxdrv_namespace_class_hold(const void *,struct linuxdrv_class_info *);
void linuxdrv_namespace_class_put(const void *);
unsigned linuxdrv_namespace_classes(void);
unsigned linuxdrv_namespace_regions(void);
unsigned linuxdrv_namespace_owners(void);
/* A native bridge may explicitly bind ownership to a retained foreign site. */
int linuxdrv_namespace_alloc_for(const void *,uint32_t *,unsigned,unsigned,const char *);
void *linuxdrv_namespace_class_for(const void *,const char *);
int linuxdrv_alloc_chrdev_region(uint32_t *,unsigned,unsigned,const char *);
void linuxdrv_unregister_chrdev_region(uint32_t,unsigned);
void *linuxdrv_class_create(const char *);
void linuxdrv_class_destroy(const void *);
/* Checked native entry points expose errors that Linux's void API cannot. */
int linuxdrv_namespace_unregister_checked(uint32_t,unsigned);
int linuxdrv_namespace_destroy_checked(const void *);
#ifdef __cplusplus
}
#endif
#endif
