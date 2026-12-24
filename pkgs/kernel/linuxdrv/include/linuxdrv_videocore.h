/*
 * Daemonarchy 1.7 Raspberry Pi SoC Firmware Mailbox & VideoCore Helper KBI
 * (//pkgs/linux-compat/linuxdrv_rpi_fw).
 *
 * Contains ONLY Raspberry Pi SoC-specific mailbox symbols (rpi_firmware_*) and
 * BCM2711 (Pi 4 V3D 4.2 / VC5) + BCM2712 (Pi 5 V3D 7.1 + SMS / VC6) platform
 * descriptors. All generic Linux 6.12 core, platform/OF/clk/component, and
 * DRM/KMS/scheduler APIs live in linuxdrv_core, linuxdrv_platform_of, and
 * linuxdrv_drm ( zero compiled-in driver SHA-256 digests ).
 */
#ifndef DAEMONARCHY_LINUXDRV_VIDEOCORE_H
#define DAEMONARCHY_LINUXDRV_VIDEOCORE_H

#include "linuxdrv_core.h"
#include "linuxdrv_drm.h"
#include "linuxdrv_platform_of.h"

#ifdef __cplusplus
extern "C" {
#endif

enum linuxdrv_rpi_board_id {
    LINUXDRV_RPI_BOARD_NONE = 0,
    LINUXDRV_RPI_BOARD_PI4_BCM2711 = 4, /* V3D 4.2 + VC5 KMS */
    LINUXDRV_RPI_BOARD_PI5_BCM2712 = 5, /* V3D 7.1 + VC6 KMS */
};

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

struct linuxdrv_videocore_runtime_state {
    uint32_t platform_driver_count;
    uint32_t component_driver_count;
    uint32_t component_master_count;
    uint32_t drm_device_count;
    uint32_t sched_queue_count;
    uint32_t clk_enabled_count;
    uint32_t irq_registered_count;
};

struct linuxdrv_v3d_instance;

struct linuxdrv_kbi_provider *linuxdrv_rpi_fw_provider_get(void);
int linuxdrv_rpi_fw_register_kbi(struct linuxdrv_loader_ctx *ctx);
int linuxdrv_videocore_register_all_providers(struct linuxdrv_loader_ctx *ctx);

void linuxdrv_videocore_reset_runtime(void);
void linuxdrv_videocore_get_state(struct linuxdrv_videocore_runtime_state *out);

int linuxdrv_videocore_has_platform_driver(const char *driver_name);
int linuxdrv_videocore_driver_matches_compatible(const char *driver_name,
                                                 const char *compatible,
                                                 uintptr_t *out_match_data);
int linuxdrv_videocore_probe_v3d(enum linuxdrv_rpi_board_id board,
                                 struct linuxdrv_v3d_instance **out_inst);
void *linuxdrv_videocore_v3d_drm_dev(const struct linuxdrv_v3d_instance *inst);
int linuxdrv_videocore_v3d_get_version(const struct linuxdrv_v3d_instance *inst,
                                       struct linuxdrv_drm_version_info *out_ver);
int linuxdrv_videocore_v3d_get_param(struct linuxdrv_v3d_instance *inst,
                                     uint32_t param,
                                     uint64_t *out_value);
int linuxdrv_videocore_remove_v3d(struct linuxdrv_v3d_instance *inst);

#ifdef __cplusplus
}
#endif

#endif /* DAEMONARCHY_LINUXDRV_VIDEOCORE_H */
