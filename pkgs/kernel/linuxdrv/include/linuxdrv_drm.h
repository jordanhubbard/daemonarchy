/*
 * Daemonarchy Linux Driver KBI — DRM / KMS / DMA-BUF / Scheduler Facet (kbi_drm)
 * Target Linux 6.12 LTS drivers: vc4, v3d, amdgpu, i915, xe, virtio-gpu, nvidia-open.
 */
#ifndef DAEMONARCHY_LINUXDRV_DRM_H
#define DAEMONARCHY_LINUXDRV_DRM_H

#include "linuxdrv_core.h"

#define DAEMONARCHY_LINUXDRV_DRM_KBI_VERSION 1

struct linuxdrv_drm_device;
struct linuxdrv_drm_driver;
struct linuxdrv_dma_buf;
struct linuxdrv_dma_fence;
struct linuxdrv_drm_gpu_scheduler;

struct linuxdrv_drm_device *linuxdrv_drm_dev_alloc(const struct linuxdrv_drm_driver *driver,
                                                   struct linuxdrv_device *parent);
int linuxdrv_drm_dev_register(struct linuxdrv_drm_device *dev, unsigned long flags);
void linuxdrv_drm_dev_unregister(struct linuxdrv_drm_device *dev);
void linuxdrv_drm_dev_put(struct linuxdrv_drm_device *dev);
int linuxdrv_dma_buf_fd(struct linuxdrv_dma_buf *dmabuf, int flags);
struct linuxdrv_dma_buf *linuxdrv_dma_buf_get(int fd);
void linuxdrv_dma_buf_put(struct linuxdrv_dma_buf *dmabuf);
int linuxdrv_dma_fence_signal(struct linuxdrv_dma_fence *fence);
long linuxdrv_dma_fence_wait_timeout(struct linuxdrv_dma_fence *fence, int intr, long timeout);
int linuxdrv_drm_sched_init(struct linuxdrv_drm_gpu_scheduler *sched, unsigned int num_rqs,
                            uint32_t credit_limit, long timeout, const char *name);
void linuxdrv_drm_sched_fini(struct linuxdrv_drm_gpu_scheduler *sched);

#endif /* DAEMONARCHY_LINUXDRV_DRM_H */
