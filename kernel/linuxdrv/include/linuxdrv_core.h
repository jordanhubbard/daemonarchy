/*
 * Daemonarchy Linux Driver KBI — Core Runtime Facet (kbi_core)
 * Target Linux compatibility baseline: 6.12 LTS (amd64, aarch64)
 */
#ifndef DAEMONARCHY_LINUXDRV_CORE_H
#define DAEMONARCHY_LINUXDRV_CORE_H

#include <stddef.h>
#include <stdint.h>

#define DAEMONARCHY_LINUXDRV_CORE_KBI_VERSION 1

struct linuxdrv_device;
struct linuxdrv_firmware;

void *linuxdrv_kmalloc(size_t size, unsigned int gfp_flags);
void linuxdrv_kfree(const void *ptr);
void *linuxdrv_devm_kmalloc(struct linuxdrv_device *dev, size_t size, unsigned int gfp_flags);
int linuxdrv_request_firmware(const struct linuxdrv_firmware **fw, const char *name,
                              struct linuxdrv_device *dev);
void linuxdrv_release_firmware(const struct linuxdrv_firmware *fw);
void linuxdrv_rcu_read_lock(void);
void linuxdrv_rcu_read_unlock(void);
void linuxdrv_synchronize_rcu(void);
void *linuxdrv_dma_alloc_coherent(struct linuxdrv_device *dev, size_t size,
                                  uint64_t *dma_handle, unsigned int gfp_flags);
void linuxdrv_dma_free_coherent(struct linuxdrv_device *dev, size_t size,
                                void *cpu_addr, uint64_t dma_handle);

#endif /* DAEMONARCHY_LINUXDRV_CORE_H */
