/*- SPDX-License-Identifier: BSD-2-Clause
 * Stable Core pager dispatcher. A facet quiesces this dispatcher before
 * unregistering its provider or unloading any callback text.
 */
#ifndef DAEMONARCHY_LINUXDRV_VM_PAGER_H
#define DAEMONARCHY_LINUXDRV_VM_PAGER_H
#include "linuxdrv_core.h"
#define LINUXDRV_VM_PAGER_ABI 1U
struct linuxdrv_vm_pager_ops {
    unsigned version,size;
    int (*release)(void *);
};
#ifdef _KERNEL
struct vm_object;
int linuxdrv_vm_pager_register(const struct linuxdrv_vm_pager_ops *);
int linuxdrv_vm_pager_quiesce(const struct linuxdrv_vm_pager_ops *);
int linuxdrv_vm_pager_resume(const struct linuxdrv_vm_pager_ops *);
int linuxdrv_vm_pager_unregister(const struct linuxdrv_vm_pager_ops *);
int linuxdrv_vm_pager_busy(void);
unsigned linuxdrv_vm_pager_references(void);
int linuxdrv_vm_pager_create(const struct linuxdrv_vm_pager_ops *,void *,void *,
    size_t,unsigned,unsigned,struct vm_object **);
#endif
#endif
