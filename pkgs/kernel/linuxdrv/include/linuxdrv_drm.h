/*
 * Daemonarchy Linux Driver KBI — DRM / KMS / DMA-BUF / Scheduler Facet (kbi_drm)
 *
 * Augments FreeBSD linuxkpi + linuxkpi_video (delegating HDMI infoframe and
 * framebuffer aperture helpers directly to linuxkpi_video.ko in _KERNEL) and
 * exposes /dev/dri/card%u and /dev/dri/renderD%u via FreeBSD make_dev_s cdevsw,
 * forwarding DRM_IOCTL_VERSION, DRM_IOCTL_GET_CAP, DRM_IOCTL_SET_CLIENT_CAP,
 * and 0x40..0x9f driver ioctls into loaded Linux 6.12 binary DRM drivers.
 */
#ifndef DAEMONARCHY_LINUXDRV_DRM_H
#define DAEMONARCHY_LINUXDRV_DRM_H

#include "linuxdrv_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_DRM_KBI_VERSION 1

struct linuxdrv_drm_version_info {
    int major;
    int minor;
    int patchlevel;
    char name[32];
    char desc[64];
    uint32_t driver_features;
    uint32_t num_ioctls;
    int card_index;
    int render_index;
};

struct linuxdrv_drm_stats {
    uint32_t drm_device_count;
    uint32_t sched_queue_count;
    uint32_t aperture_handoff_count;
};

struct linuxdrv_drm_device;
struct linuxdrv_drm_driver;
struct linuxdrv_drm_gem_shmem_object;
struct linuxdrv_dma_buf;
struct linuxdrv_dma_fence;
struct linuxdrv_drm_gpu_scheduler;

struct linuxdrv_kbi_provider *linuxdrv_drm_provider_get(void);
int linuxdrv_drm_register_kbi(struct linuxdrv_loader_ctx *ctx);
void linuxdrv_drm_reset_runtime(void);
void linuxdrv_drm_get_stats(struct linuxdrv_drm_stats *out);

void *linuxdrv_drm_find_by_parent(const void *parent_dev);
void *linuxdrv_drm_find_by_name(const char *drv_name);
int linuxdrv_drm_get_version(const void *drm_dev,
                             struct linuxdrv_drm_version_info *out_ver);
int linuxdrv_drm_dispatch_uapi_ioctl(void *drm_dev,
                                     int is_render_node,
                                     size_t ioc_size,
                                     uint8_t nr,
                                     void *arg);

int linuxdrv_drm_dev_register(struct linuxdrv_drm_device *dev, unsigned long flags);
void linuxdrv_drm_dev_unregister(struct linuxdrv_drm_device *dev);
void linuxdrv_drm_dev_put(struct linuxdrv_drm_device *dev);
int linuxdrv_drm_aperture_remove_conflicting_framebuffers(
    uint64_t base, uint64_t size, const struct linuxdrv_drm_driver *req_driver);
int linuxdrv_drm_gem_shmem_init(struct linuxdrv_drm_device *dev,
                                struct linuxdrv_drm_gem_shmem_object *obj,
                                size_t size);
void linuxdrv_drm_gem_shmem_free(struct linuxdrv_drm_gem_shmem_object *obj);
int linuxdrv_drm_sched_init(struct linuxdrv_drm_gpu_scheduler *sched,
                            const void *ops, void *submit_wq,
                            uint32_t num_rqs, uint32_t credit_limit,
                            uint32_t hang_limit, long timeout,
                            void *timeout_wq, void *score,
                            const char *name, struct linuxdrv_device *dev);
void linuxdrv_drm_sched_fini(struct linuxdrv_drm_gpu_scheduler *sched);
uint64_t linuxdrv_dma_fence_context_alloc(unsigned int num);
void linuxdrv_dma_fence_init(struct linuxdrv_dma_fence *fence, const void *ops,
                             void *lock, uint64_t context, uint64_t seqno);
int linuxdrv_dma_fence_signal(struct linuxdrv_dma_fence *fence);

#ifdef __cplusplus
}
#endif

#endif /* DAEMONARCHY_LINUXDRV_DRM_H */
