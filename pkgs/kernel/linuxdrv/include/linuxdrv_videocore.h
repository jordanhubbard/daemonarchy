/*
 * Daemonarchy 1.7 Linux VideoCore (vc4 + v3d) Binary Driver Runtime &
 * Raspberry Pi 4 (BCM2711) / Raspberry Pi 5 (BCM2712) ACPI/DT Bridge.
 */
#ifndef DAEMONARCHY_LINUXDRV_VIDEOCORE_H
#define DAEMONARCHY_LINUXDRV_VIDEOCORE_H

#include "linuxdrv_loader.h"

#ifdef __cplusplus
extern "C" {
#endif

enum linuxdrv_rpi_board_id {
    LINUXDRV_RPI_BOARD_NONE = 0,
    LINUXDRV_RPI_BOARD_PI4_BCM2711 = 4, /* V3D 4.2 + VC5 KMS */
    LINUXDRV_RPI_BOARD_PI5_BCM2712 = 5, /* V3D 7.1 + VC6 KMS */
};

/* Standard digest-pinned Raspberry Pi Linux 6.12.96+rpt-rpi-v8 (4K-page arm64) .ko SHA-256s */
#define LINUXDRV_RPI612_DEB_SHA256 \
    "9d6046e827a03d3521116caa6694dd28ebc3ab325fded958abeb72dd2149c821"
#define LINUXDRV_RPI612_DRM_SHMEM_HELPER_SHA256 \
    "26640ecda4c65af04e3bc7ea7ede308dab4afba24de6b96c83cddf5428653ef3"
#define LINUXDRV_RPI612_DRM_DMA_HELPER_SHA256 \
    "2ededf16c051103b945a0ec93c49995ee135f3c55b942a72f2619a26cb275573"
#define LINUXDRV_RPI612_V3D_KO_SHA256 \
    "011c107b9531fd666dd1d1ce87137432a67674c27b56e486d395d791125f91c3"
#define LINUXDRV_RPI612_VC4_KO_SHA256 \
    "fa055f493471d4f3e050a8b72f955d126edecfe9ee905d29ab840858adef3435"

/* Linux 6.12 UAPI DRM V3D GET_PARAM constants (include/uapi/drm/v3d_drm.h). */
#define LINUXDRV_DRM_V3D_PARAM_V3D_UIFCFG             0
#define LINUXDRV_DRM_V3D_PARAM_V3D_HUB_IDENT1         1
#define LINUXDRV_DRM_V3D_PARAM_V3D_HUB_IDENT2         2
#define LINUXDRV_DRM_V3D_PARAM_V3D_HUB_IDENT3         3
#define LINUXDRV_DRM_V3D_PARAM_V3D_CORE0_IDENT0       4
#define LINUXDRV_DRM_V3D_PARAM_V3D_CORE0_IDENT1       5
#define LINUXDRV_DRM_V3D_PARAM_V3D_CORE0_IDENT2       6
#define LINUXDRV_DRM_V3D_PARAM_SUPPORTS_TFU           7
#define LINUXDRV_DRM_V3D_PARAM_SUPPORTS_CSD           8
#define LINUXDRV_DRM_V3D_PARAM_SUPPORTS_CACHE_FLUSH   9
#define LINUXDRV_DRM_V3D_PARAM_SUPPORTS_PERFMON      10
#define LINUXDRV_DRM_V3D_PARAM_SUPPORTS_MULTISYNC_EXT 11
#define LINUXDRV_DRM_V3D_PARAM_SUPPORTS_CPU_QUEUE    12
#define LINUXDRV_DRM_V3D_PARAM_MAX_PERF_COUNTERS     13
#define LINUXDRV_DRM_V3D_PARAM_SUPPORTS_SUPER_PAGES  14

struct linuxdrv_drm_v3d_get_param {
    uint32_t param;
    uint32_t pad;
    uint64_t value;
};

struct linuxdrv_drm_vc4_get_param {
    uint32_t param;
    uint32_t pad;
    uint64_t value;
};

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

struct linuxdrv_videocore_state {
    uint32_t platform_driver_count;
    uint32_t drm_device_count;
    uint32_t sched_queue_count;
    uint32_t irq_registered_count;
    uint32_t clk_enabled_count;
    uint32_t component_driver_count;
    uint32_t component_master_count;
    uint32_t efifb_handoff_count;
};

int linuxdrv_videocore_register_kbi(struct linuxdrv_loader_ctx *ctx);
int linuxdrv_videocore_allow_rpi612_digests(struct linuxdrv_loader_ctx *ctx);
void linuxdrv_videocore_reset_runtime(void);
void linuxdrv_videocore_get_state(struct linuxdrv_videocore_state *out);

int linuxdrv_videocore_has_platform_driver(const char *driver_name);
int linuxdrv_videocore_driver_matches_compatible(const char *driver_name,
                                                 const char *compatible,
                                                 uintptr_t *out_match_data);

/*
 * Synthesize and probe/remove a BCM2711 (Pi 4) or BCM2712 (Pi 5) V3D GPU
 * platform device against a live loaded v3d.ko binary module.
 */
struct linuxdrv_v3d_instance;
int linuxdrv_videocore_probe_v3d(enum linuxdrv_rpi_board_id board,
                                 struct linuxdrv_v3d_instance **out_inst);
int linuxdrv_videocore_v3d_get_version(const struct linuxdrv_v3d_instance *inst,
                                       struct linuxdrv_drm_version_info *out_ver);
int linuxdrv_videocore_v3d_get_param(struct linuxdrv_v3d_instance *inst,
                                     uint32_t param,
                                     uint64_t *out_value);
int linuxdrv_videocore_remove_v3d(struct linuxdrv_v3d_instance *inst);

/*
 * Query DRM driver metadata and dispatch DRM driver ioctls by driver_nr
 * (0x00..num_ioctls-1, corresponding to DRM_IOCTL_BASE + 0x40 + driver_nr).
 */
int linuxdrv_videocore_drm_ioctl_by_name(const char *drm_name,
                                         uint32_t driver_nr,
                                         void *arg);

#ifdef __cplusplus
}
#endif

#endif /* DAEMONARCHY_LINUXDRV_VIDEOCORE_H */
