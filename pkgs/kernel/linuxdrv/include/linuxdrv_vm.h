/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef DAEMONARCHY_LINUXDRV_VM_H
#define DAEMONARCHY_LINUXDRV_VM_H
#include "linuxdrv_pci.h"
#define LINUXDRV_VM_MAX_BYTES (64U*1024U*1024U)
#define LINUXDRV_VM_READ 1U
#define LINUXDRV_VM_WRITE 2U
#define LINUXDRV_VM_EXEC 4U
struct linuxdrv_vm_mapping;
struct linuxdrv_kbi_provider *linuxdrv_vm_provider_get(void);
int linuxdrv_vm_register_kbi(struct linuxdrv_loader_ctx *);
int linuxdrv_vm_runtime_init(void);
int linuxdrv_vm_runtime_fini(void);
/* Initial non-executable, shared PCI mapping profile. The native frontend
 * binds device/argument/function, and publishes only after successful init.
 * A registered transient Linux VMA is built here, never cast from native VM.
 * Later native mprotect policy remains native; no permanent NX policy implied. */
int linuxdrv_vm_create(const void *,void *,void *,uint64_t,size_t,unsigned,
    struct linuxdrv_vm_mapping **);
int linuxdrv_vm_mapping_get(struct linuxdrv_vm_mapping *);
int linuxdrv_vm_mapping_put(struct linuxdrv_vm_mapping *);
int linuxdrv_vm_mapping_info(struct linuxdrv_vm_mapping *,void **,size_t *,unsigned *);
unsigned linuxdrv_vm_mapping_count(void);
unsigned linuxdrv_vm_owner_count(void);
unsigned linuxdrv_vm_session_count(void);
int linuxdrv_vm_iomap_memory(void *,uint64_t,unsigned long);
int linuxdrv_vm_dma_mmap_attrs(void *,void *,void *,uint64_t,size_t,unsigned long);
#ifdef _KERNEL
struct vm_object;
int linuxdrv_vm_native_map(const void *,void *,void *,uint64_t *,size_t,unsigned,
    struct vm_object **);
#endif
#endif
