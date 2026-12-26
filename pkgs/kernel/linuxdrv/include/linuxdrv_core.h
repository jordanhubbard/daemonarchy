/*
 * Daemonarchy Linux Driver KBI — Core Runtime Facet (kbi_core)
 * Target Linux compatibility baseline: 6.12 LTS (amd64, aarch64)
 *
 * Augments FreeBSD sys/compat/linuxkpi (linuxkpi.ko): in _KERNEL, memory,
 * RCU, and firmware operations delegate directly to linuxkpi.ko / FreeBSD
 * kernel primitives rather than duplicating linuxkpi functionality.
 */
#ifndef DAEMONARCHY_LINUXDRV_CORE_H
#define DAEMONARCHY_LINUXDRV_CORE_H

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stddef.h>
#include <stdint.h>
#endif

#include "linuxdrv_loader.h"
#include "linuxdrv_sync.h"
#include "linuxdrv_timer.h"
#include "linuxdrv_workqueue.h"
#include "linuxdrv_irq.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_CORE_KBI_VERSION 1

struct linuxdrv_device;
struct linuxdrv_firmware;

typedef void (*linuxdrv_sleep_poll_hook_fn)(unsigned long min_us);

struct linuxdrv_kbi_provider *linuxdrv_core_provider_get(void);
int linuxdrv_core_register_kbi(struct linuxdrv_loader_ctx *ctx);
void linuxdrv_core_reset_runtime(void);
void linuxdrv_core_set_sleep_poll_hook(linuxdrv_sleep_poll_hook_fn fn);
uint32_t linuxdrv_core_irq_registered_count(void);
uint32_t linuxdrv_ioread32(const volatile void *);
void linuxdrv_iowrite32(uint32_t, volatile void *);
void linuxdrv_memcpy_fromio(void *, const volatile void *, size_t);
void linuxdrv_memcpy_toio(volatile void *, const void *, size_t);
int linuxdrv_core_symbol_is_placeholder(const struct linuxdrv_symbol *);

void *linuxdrv_kmalloc(size_t size, unsigned int gfp_flags);
void linuxdrv_kfree(const void *ptr);
void *linuxdrv_devm_kmalloc(struct linuxdrv_device *dev, size_t size, unsigned int gfp_flags);
int linuxdrv_request_firmware(const struct linuxdrv_firmware **fw, const char *name,
                              struct linuxdrv_device *dev);
void linuxdrv_release_firmware(const struct linuxdrv_firmware *fw);
void linuxdrv_rcu_read_lock(void);
void linuxdrv_rcu_read_unlock(void);
void linuxdrv_synchronize_rcu(void);
/* Coherent DMA uses an owning bus backend. No physical-address fallback.
 * Backend callbacks may allocate/sleep only as permitted by the requested GFP
 * profile; successful allocations hold their device until free completes. */
#define LINUXDRV_DMA_BACKEND_ABI_VERSION 1U
struct linuxdrv_dma_backend {
    unsigned abi_version, struct_size;
    int (*set_mask)(void *, uint64_t, int);
    int (*alloc)(void *, size_t, unsigned, void **, uint64_t *, void **);
    int (*free)(void *);
};
int linuxdrv_dma_set_backend(const struct linuxdrv_dma_backend *);
int linuxdrv_dma_quiescent(void);
unsigned linuxdrv_dma_allocation_count(void);
unsigned linuxdrv_dma_rejection_count(void);
int linuxdrv_dma_set_mask(void *, uint64_t, int);
void *linuxdrv_dma_alloc_attrs(void *, size_t, uint64_t *, unsigned, unsigned long);
void linuxdrv_dma_free_attrs(void *, size_t, void *, uint64_t, unsigned long);
void *linuxdrv_dma_alloc_coherent(struct linuxdrv_device *dev, size_t size,
                                  uint64_t *dma_handle, unsigned int gfp_flags);
void linuxdrv_dma_free_coherent(struct linuxdrv_device *dev, size_t size,
                                void *cpu_addr, uint64_t dma_handle);

#ifdef __cplusplus
}
#endif

#endif /* DAEMONARCHY_LINUXDRV_CORE_H */
