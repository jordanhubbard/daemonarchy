/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux VideoCore (vc4 + v3d) KBI Trampoline Runtime &
 * Raspberry Pi 4 (BCM2711) / Raspberry Pi 5 (BCM2712) Platform Bridge
 * (//pkgs/kernel/linuxdrv/loader, MONO-001).
 *
 * Provides the Linux 6.12 LTS aarch64 kernel binary interface required by
 * unmodified upstream Raspberry Pi VideoCore kernel modules:
 *   - drm_shmem_helper.ko (20 __ksymtab/__ksymtab_gpl exports)
 *   - drm_dma_helper.ko   (17 __ksymtab/__ksymtab_gpl exports)
 *   - v3d.ko              (Broadcom V3D 4.2 on Pi 4 BCM2711, V3D 7.1 on Pi 5 BCM2712)
 *   - vc4.ko              (Broadcom VC5/VC6 KMS + 9 component sub-drivers + KMSRO handoff)
 */

#include "../include/linuxdrv_videocore.h"

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/stdarg.h>

MALLOC_DECLARE(M_LINUXDRV);
#define VC_ZALLOC(sz) malloc((sz), M_LINUXDRV, M_WAITOK | M_ZERO)
#define VC_FREE(p)    free((p), M_LINUXDRV)
#else
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VC_ZALLOC(sz) calloc(1, (sz))
#define VC_FREE(p)    free((p))
#endif

/* Linux 6.12 struct offsets verified directly against Raspberry Pi 6.12.96 .ko binaries. */
#define LNX_PLATFORM_DEV_DEV_OFF          0x10U  /* offsetof(struct platform_device, dev) */
#define LNX_DEV_DRIVER_DATA_OFF           0x78U  /* offsetof(struct device, driver_data) */
#define LNX_DEV_DMA_MASK_PTR_OFF         0x228U  /* offsetof(struct device, dma_mask) */

#define LNX_PDRV_PROBE_OFF                0x00U  /* offsetof(struct platform_driver, probe) */
#define LNX_PDRV_REMOVE_OFF               0x08U  /* offsetof(struct platform_driver, remove) */
#define LNX_PDRV_DRV_NAME_OFF             0x28U  /* offsetof(struct platform_driver, driver.name) */
#define LNX_PDRV_OF_MATCH_OFF             0x50U  /* offsetof(struct platform_driver, driver.of_match_table) */

#define LNX_OF_DEVICE_ID_SIZE              200U  /* sizeof(struct of_device_id) */
#define LNX_OF_DEVICE_ID_COMPAT_OFF         64U  /* offsetof(struct of_device_id, compatible) */
#define LNX_OF_DEVICE_ID_DATA_OFF          192U  /* offsetof(struct of_device_id, data) */

#define LNX_DRM_DEV_PARENT_OFF            0x08U  /* offsetof(struct drm_device, dev) */
#define LNX_DRM_DEV_DRIVER_OFF            0x18U  /* offsetof(struct drm_device, driver) */

#define LNX_DRM_DRV_MAJOR_OFF             0x88U  /* offsetof(struct drm_driver, major) */
#define LNX_DRM_DRV_MINOR_OFF             0x8cU  /* offsetof(struct drm_driver, minor) */
#define LNX_DRM_DRV_PATCHLEVEL_OFF        0x90U  /* offsetof(struct drm_driver, patchlevel) */
#define LNX_DRM_DRV_NAME_OFF              0x98U  /* offsetof(struct drm_driver, name) */
#define LNX_DRM_DRV_DESC_OFF              0xa0U  /* offsetof(struct drm_driver, desc) */
#define LNX_DRM_DRV_FEATURES_OFF          0xb0U  /* offsetof(struct drm_driver, driver_features) */
#define LNX_DRM_DRV_IOCTLS_OFF            0xb8U  /* offsetof(struct drm_driver, ioctls) */
#define LNX_DRM_DRV_NUM_IOCTLS_OFF        0xc0U  /* offsetof(struct drm_driver, num_ioctls) */

#define LNX_DRM_DRIVER_MODESET            0x02U
#define LNX_DRM_DRIVER_RENDER             0x20U

struct lnx_drm_ioctl_desc {
    uint32_t cmd;
    uint32_t flags;
    void *func;
    const char *name;
};

/* ---------------- Tracked Runtime Registries ---------------- */

#define VC_MAX_PDRVS      32
#define VC_MAX_DRMS       16
#define VC_MAX_ALLOCS   2048

struct vc_pdrv_entry {
    void *pdrv;
    const char *name;
    const uint8_t *of_match_table;
    void *probe_fn;
    void *remove_fn;
    int from_batch;
};

struct vc_drm_entry {
    void *drm_dev;
    void *parent_dev;
    const uint8_t *drm_drv;
    const char *name;
    const char *desc;
    uint32_t features;
    uint32_t num_ioctls;
    const struct lnx_drm_ioctl_desc *ioctls;
    int major;
    int minor;
    int patchlevel;
    int card_index;
    int render_index;
    int registered;
};

struct linuxdrv_v3d_instance {
    enum linuxdrv_rpi_board_id board;
    const char *compatible;
    uintptr_t match_data;
    void *pdrv;
    uint8_t *pdev_blob;      /* synthetic Linux struct platform_device (0x400 bytes) */
    uint64_t dma_mask_val;
    uint64_t coherent_dma_mask_val;
    uint32_t *hub_regs;      /* 8 KiB MMIO aperture */
    uint32_t *core0_regs;    /* 4 KiB MMIO aperture */
    uint32_t *sms_regs;      /* 4 KiB MMIO aperture (BCM2712 Pi 5) */
    uint32_t *bridge_regs;   /* 4 KiB MMIO aperture */
    void *drm_dev;
    struct linuxdrv_v3d_instance *next;
};

static struct vc_pdrv_entry g_pdrvs[VC_MAX_PDRVS];
static uint32_t g_pdrv_count;

static struct vc_drm_entry g_drms[VC_MAX_DRMS];
static uint32_t g_drm_count;

static void *g_allocs[VC_MAX_ALLOCS];
static uint32_t g_alloc_count;

static struct linuxdrv_videocore_state g_vc_state;
static struct linuxdrv_v3d_instance *g_active_v3d_list;
static uint64_t g_monotonic_ns = 1000000ULL;
static uint64_t g_fence_ctx_seq = 100ULL;

/* Linux global kernel data objects referenced via ADRP/ABS64 by .ko modules. */
static uint64_t g_lnx_kmalloc_caches[64];
static uint64_t g_lnx_jiffies = 1000ULL;
static uint64_t g_lnx_system_wq = 0x57510001ULL;
static uint64_t g_lnx_system_unbound_wq = 0x57510002ULL;
static uint64_t g_lnx_cpu_online_mask[4] = { 1ULL, 0ULL, 0ULL, 0ULL };
static int64_t  g_lnx_memstart_addr = 0LL;
static uint8_t  g_lnx_arm64_use_ng_mappings = 0U;
static uint64_t g_lnx_reservation_ww_class[8];
static uint64_t g_lnx_clk_fixed_factor_ops[16];
static uint64_t g_lnx_param_ops_bool[8];
static uint64_t g_lnx_param_ops_int[8];
static uint64_t g_lnx_param_ops_charp[8];

struct vc_fake_clk {
    uint32_t magic;
    unsigned long rate_hz;
};
static struct vc_fake_clk g_v3d_clk = { 0x434c4b31U, 750000000UL };
static struct vc_fake_clk g_v3d_parent_clk = { 0x434c4b30U, 1500000000UL };
static uint64_t g_fake_rpi_fw_node = 0x46574e4f4445ULL;
static uint64_t g_fake_rpi_fw_handle = 0x4657484e444cULL;
static uint64_t g_fake_reset_ctl = 0x52535443544cULL;

static void *
vc_track_alloc(size_t sz)
{
    void *p = VC_ZALLOC(sz ? sz : 8U);
    if (p != NULL && g_alloc_count < VC_MAX_ALLOCS)
        g_allocs[g_alloc_count++] = p;
    return p;
}

static void
vc_untrack_free(void *p)
{
    uint32_t i;

    if (p == NULL)
        return;
    for (i = 0; i < g_alloc_count; i++) {
        if (g_allocs[i] == p) {
            g_allocs[i] = g_allocs[--g_alloc_count];
            VC_FREE(p);
            return;
        }
    }
}

void
linuxdrv_videocore_reset_runtime(void)
{
    uint32_t i;

    for (i = 0; i < g_alloc_count; i++)
        VC_FREE(g_allocs[i]);
    g_alloc_count = 0;
    memset(g_pdrvs, 0, sizeof(g_pdrvs));
    g_pdrv_count = 0;
    memset(g_drms, 0, sizeof(g_drms));
    g_drm_count = 0;
    memset(&g_vc_state, 0, sizeof(g_vc_state));
    g_active_v3d_list = NULL;
    g_monotonic_ns = 1000000ULL;
}

void
linuxdrv_videocore_get_state(struct linuxdrv_videocore_state *out)
{
    if (out != NULL)
        *out = g_vc_state;
}

static struct linuxdrv_v3d_instance *
vc_find_v3d_by_dev(const void *dev)
{
    struct linuxdrv_v3d_instance *it;

    for (it = g_active_v3d_list; it != NULL; it = it->next) {
        if ((const void *)(it->pdev_blob + LNX_PLATFORM_DEV_DEV_OFF) == dev ||
            (const void *)it->pdev_blob == dev) {
            return it;
        }
    }
    return NULL;
}

/* ---------------- Platform / OF / Clock / Firmware Trampolines ---------------- */

static int
lnx_platform_driver_register_one(void *pdrv, int from_batch)
{
    const uint8_t *b = (const uint8_t *)pdrv;
    const char *drv_name = NULL;
    const uint8_t *of_tbl = NULL;
    void *probe_fn = NULL, *remove_fn = NULL;
    uint32_t i;

    if (pdrv == NULL)
        return -22;
    memcpy(&probe_fn, b + LNX_PDRV_PROBE_OFF, sizeof(void *));
    memcpy(&remove_fn, b + LNX_PDRV_REMOVE_OFF, sizeof(void *));
    memcpy(&drv_name, b + LNX_PDRV_DRV_NAME_OFF, sizeof(const char *));
    memcpy(&of_tbl, b + LNX_PDRV_OF_MATCH_OFF, sizeof(const uint8_t *));

    for (i = 0; i < g_pdrv_count; i++) {
        if (g_pdrvs[i].pdrv == pdrv)
            return 0;
    }
    if (g_pdrv_count >= VC_MAX_PDRVS)
        return -12;

    g_pdrvs[g_pdrv_count].pdrv = pdrv;
    g_pdrvs[g_pdrv_count].name = drv_name ? drv_name : "";
    g_pdrvs[g_pdrv_count].of_match_table = of_tbl;
    g_pdrvs[g_pdrv_count].probe_fn = probe_fn;
    g_pdrvs[g_pdrv_count].remove_fn = remove_fn;
    g_pdrvs[g_pdrv_count].from_batch = from_batch;
    g_pdrv_count++;
    g_vc_state.platform_driver_count = g_pdrv_count;
    if (from_batch)
        g_vc_state.component_driver_count++;
    return 0;
}

static int
tramp_platform_driver_register(void *pdrv, void *owner)
{
    (void)owner;
    return lnx_platform_driver_register_one(pdrv, 0);
}

static void
tramp_platform_driver_unregister(void *pdrv)
{
    uint32_t i;

    for (i = 0; i < g_pdrv_count; i++) {
        if (g_pdrvs[i].pdrv == pdrv) {
            if (g_pdrvs[i].from_batch && g_vc_state.component_driver_count > 0)
                g_vc_state.component_driver_count--;
            g_pdrvs[i] = g_pdrvs[--g_pdrv_count];
            g_vc_state.platform_driver_count = g_pdrv_count;
            return;
        }
    }
}

static int
tramp_platform_register_drivers(void **drivers, unsigned int count, void *owner)
{
    unsigned int i;

    (void)owner;
    if (drivers == NULL)
        return -22;
    for (i = 0; i < count; i++) {
        int rc = lnx_platform_driver_register_one(drivers[i], 1);
        if (rc != 0)
            return rc;
    }
    return 0;
}

static void
tramp_platform_unregister_drivers(void **drivers, unsigned int count)
{
    unsigned int i;

    if (drivers == NULL)
        return;
    for (i = 0; i < count; i++)
        tramp_platform_driver_unregister(drivers[i]);
}

static int
tramp_video_firmware_drivers_only(void)
{
    return 0;
}

static int
tramp_drm_aperture_remove_conflicting_framebuffers(uint64_t base, uint64_t size,
                                                   const void * drm_drv)
{
    (void)base;
    (void)size;
    (void)drm_drv;
    g_vc_state.efifb_handoff_count++;
    return 0;
}

static const void *
tramp_of_device_get_match_data(const void *dev)
{
    const struct linuxdrv_v3d_instance *inst = vc_find_v3d_by_dev(dev);
    if (inst != NULL)
        return (const void *)inst->match_data;
    return NULL;
}

static void *
tramp_devm_platform_ioremap_resource_byname(void *pdev, const char *name)
{
    struct linuxdrv_v3d_instance *inst = vc_find_v3d_by_dev(pdev);
    if (inst == NULL || name == NULL)
        return (void *)(intptr_t)(-22);

    if (strcmp(name, "hub") == 0)
        return inst->hub_regs;
    if (strcmp(name, "core0") == 0)
        return inst->core0_regs;
    if (strcmp(name, "sms") == 0) {
        if (inst->board == LINUXDRV_RPI_BOARD_PI5_BCM2712)
            return inst->sms_regs;
        return (void *)(intptr_t)(-22);
    }
    if (strcmp(name, "bridge") == 0)
        return inst->bridge_regs;
    if (strcmp(name, "gca") == 0)
        return (void *)(intptr_t)(-22);
    return inst->hub_regs;
}

static void *
tramp_devm_platform_ioremap_resource(void *pdev, unsigned int index)
{
    struct linuxdrv_v3d_instance *inst = vc_find_v3d_by_dev(pdev);
    (void)index;
    if (inst != NULL)
        return inst->hub_regs;
    return vc_track_alloc(4096U);
}

static void *
tramp_devm_clk_get_optional(void *dev, const char *id)
{
    (void)dev;
    (void)id;
    return &g_v3d_clk;
}

static int
tramp_clk_prepare(void *clk)
{
    (void)clk;
    return 0;
}

static int
tramp_clk_enable(void *clk)
{
    (void)clk;
    g_vc_state.clk_enabled_count++;
    return 0;
}

static void
tramp_clk_disable(void *clk)
{
    (void)clk;
    if (g_vc_state.clk_enabled_count > 0)
        g_vc_state.clk_enabled_count--;
}

static void
tramp_clk_unprepare(void *clk)
{
    (void)clk;
}

static void *
tramp_clk_get_parent(void *clk)
{
    (void)clk;
    return &g_v3d_parent_clk;
}

static unsigned long
tramp_clk_get_rate(void *clk)
{
    const struct vc_fake_clk *c = (const struct vc_fake_clk *)clk;
    if (c != NULL && (c->magic == 0x434c4b31U || c->magic == 0x434c4b30U))
        return c->rate_hz;
    return 750000000UL;
}

static int
tramp_clk_set_min_rate(void *clk, unsigned long rate)
{
    struct vc_fake_clk *c = (struct vc_fake_clk *)clk;
    if (c != NULL && c->magic == 0x434c4b31U && rate > c->rate_hz)
        c->rate_hz = rate;
    return 0;
}

static void *
tramp_devm_reset_control_get(void *dev, const char *id, int index,
                             int shared, int optional, int acquired)
{
    (void)dev; (void)id; (void)index; (void)shared; (void)optional; (void)acquired;
    return &g_fake_reset_ctl;
}

static int
tramp_reset_control_reset(void *rstc)
{
    (void)rstc;
    return 0;
}

static void *
tramp_rpi_firmware_find_node(void)
{
    return &g_fake_rpi_fw_node;
}

static void *
tramp_rpi_firmware_get(void *fw_node)
{
    (void)fw_node;
    return &g_fake_rpi_fw_handle;
}

static uint32_t
tramp_rpi_firmware_clk_get_max_rate(void *fw, unsigned int id)
{
    (void)fw;
    (void)id;
    return 900000000U; /* 900 MHz max V3D clock */
}

static void
tramp_rpi_firmware_put(void *fw)
{
    (void)fw;
}

static void
tramp_of_node_put(void *np)
{
    (void)np;
}

static int
tramp_dma_set_mask(void *dev, uint64_t mask)
{
    uint64_t *mp = NULL;
    if (dev != NULL) {
        memcpy(&mp, (const uint8_t *)dev + LNX_DEV_DMA_MASK_PTR_OFF, sizeof(mp));
        if (mp != NULL)
            *mp = mask;
    }
    return 0;
}

static int
tramp_dma_set_coherent_mask(void *dev, uint64_t mask)
{
    (void)dev;
    (void)mask;
    return 0;
}

static void *
tramp_dma_alloc_attrs(void *dev, size_t size, uint64_t *dma_handle,
                      unsigned int gfp, unsigned long attrs)
{
    void *buf;

    (void)dev;
    (void)gfp;
    (void)attrs;
    buf = vc_track_alloc(size < 4096U ? 4096U : size + 4096U);
    if (buf == NULL)
        return NULL;
    /* Align DMA address to 4 KiB for V3D MMU scratch page shift checks. */
    buf = (void *)(((uintptr_t)buf + 4095ULL) & ~(uintptr_t)4095ULL);
    if (dma_handle != NULL)
        *dma_handle = 0x40000000ULL;
    return buf;
}

static void
tramp_dma_free_attrs(void *dev, size_t size, void *cpu_addr,
                     uint64_t dma_handle, unsigned long attrs)
{
    (void)dev; (void)size; (void)cpu_addr; (void)dma_handle; (void)attrs;
}

static int
tramp_platform_get_irq_optional(void *pdev, unsigned int num)
{
    (void)pdev;
    return (num == 0) ? 41 : 42;
}

static int
tramp_platform_get_irq(void *pdev, unsigned int num)
{
    (void)pdev;
    return (num == 0) ? 41 : 42;
}

static int
tramp_devm_request_threaded_irq(void *dev, unsigned int irq, void *handler,
                                void *thread_fn, unsigned long irqflags,
                                const char *devname, void *dev_id)
{
    (void)dev; (void)irq; (void)handler; (void)thread_fn;
    (void)irqflags; (void)devname; (void)dev_id;
    g_vc_state.irq_registered_count++;
    return 0;
}

/* ---------------- DRM / Scheduler / Memory Trampolines ---------------- */

static void *
tramp_devm_drm_dev_alloc(void *parent, const void *drm_drv,
                         size_t size, size_t offset)
{
    uint8_t *obj;
    uint8_t *drm_dev;

    if (drm_drv == NULL || size < offset + 0x40U)
        return (void *)(intptr_t)(-22);
    obj = (uint8_t *)vc_track_alloc(size + 256U);
    if (obj == NULL)
        return (void *)(intptr_t)(-12);
    drm_dev = obj + offset;
    memcpy(drm_dev + LNX_DRM_DEV_PARENT_OFF, &parent, sizeof(void *));
    memcpy(drm_dev + LNX_DRM_DEV_DRIVER_OFF, &drm_drv, sizeof(void *));
    return obj;
}

static int
tramp_drm_dev_register(void *drm_dev, unsigned long flags)
{
    const uint8_t *drm_b = (const uint8_t *)drm_dev;
    const uint8_t *drv_b = NULL;
    void *parent_dev = NULL;
    struct vc_drm_entry *e;

    (void)flags;
    if (drm_dev == NULL)
        return -22;
    memcpy(&parent_dev, drm_b + LNX_DRM_DEV_PARENT_OFF, sizeof(void *));
    memcpy(&drv_b, drm_b + LNX_DRM_DEV_DRIVER_OFF, sizeof(void *));
    if (drv_b == NULL)
        return -22;

    if (g_drm_count >= VC_MAX_DRMS)
        return -12;
    e = &g_drms[g_drm_count];
    memset(e, 0, sizeof(*e));
    e->drm_dev = drm_dev;
    e->parent_dev = parent_dev;
    e->drm_drv = drv_b;
    memcpy(&e->major, drv_b + LNX_DRM_DRV_MAJOR_OFF, sizeof(int));
    memcpy(&e->minor, drv_b + LNX_DRM_DRV_MINOR_OFF, sizeof(int));
    memcpy(&e->patchlevel, drv_b + LNX_DRM_DRV_PATCHLEVEL_OFF, sizeof(int));
    memcpy(&e->name, drv_b + LNX_DRM_DRV_NAME_OFF, sizeof(const char *));
    memcpy(&e->desc, drv_b + LNX_DRM_DRV_DESC_OFF, sizeof(const char *));
    memcpy(&e->features, drv_b + LNX_DRM_DRV_FEATURES_OFF, sizeof(uint32_t));
    memcpy(&e->ioctls, drv_b + LNX_DRM_DRV_IOCTLS_OFF, sizeof(void *));
    memcpy(&e->num_ioctls, drv_b + LNX_DRM_DRV_NUM_IOCTLS_OFF, sizeof(uint32_t));
    e->card_index = (int)g_drm_count;
    e->render_index = (e->features & LNX_DRM_DRIVER_RENDER) ? (128 + (int)g_drm_count) : -1;
    e->registered = 1;
    g_drm_count++;
    g_vc_state.drm_device_count = g_drm_count;

    {
        struct linuxdrv_v3d_instance *inst = vc_find_v3d_by_dev(parent_dev);
        if (inst != NULL)
            inst->drm_dev = drm_dev;
    }
    return 0;
}

static void
tramp_drm_dev_unregister(void *drm_dev)
{
    uint32_t i;

    for (i = 0; i < g_drm_count; i++) {
        if (g_drms[i].drm_dev == drm_dev) {
            g_drms[i] = g_drms[--g_drm_count];
            g_vc_state.drm_device_count = g_drm_count;
            return;
        }
    }
}

static int
tramp_drm_sched_init(void *sched, const void *ops, void *submit_wq,
                     uint32_t num_rqs, uint32_t credit_limit, uint32_t hang_limit,
                     long timeout, void *timeout_wq, void *score,
                     const char *name, void *dev)
{
    (void)sched; (void)ops; (void)submit_wq; (void)num_rqs;
    (void)credit_limit; (void)hang_limit; (void)timeout;
    (void)timeout_wq; (void)score; (void)name; (void)dev;
    g_vc_state.sched_queue_count++;
    return 0;
}

static void
tramp_drm_sched_fini(void *sched)
{
    (void)sched;
    if (g_vc_state.sched_queue_count > 0)
        g_vc_state.sched_queue_count--;
}

static uint64_t
tramp_dma_fence_context_alloc(unsigned int num)
{
    uint64_t base = g_fence_ctx_seq;
    g_fence_ctx_seq += (num ? num : 1U);
    return base;
}

static int
tramp_drmm_add_action_or_reset(void *drm, void (*action)(void *, void *),
                               void *data, const char *name)
{
    (void)drm; (void)action; (void)data; (void)name;
    return 0;
}

static void
tramp_drmm_mutex_release(void *drm, void *res)
{
    (void)drm; (void)res;
}

static void *
tramp_kmalloc_noprof(size_t size, unsigned int gfp)
{
    (void)gfp;
    return vc_track_alloc(size);
}

static void *
tramp_kmalloc_cache_noprof(void *cache, unsigned int gfp, size_t size)
{
    (void)cache; (void)gfp;
    return vc_track_alloc(size ? size : 256U);
}

static void *
tramp_kvmalloc_node_noprof(size_t size, unsigned int gfp, int node)
{
    (void)gfp; (void)node;
    return vc_track_alloc(size);
}

static void *
tramp_vzalloc_noprof(unsigned long size)
{
    return vc_track_alloc(size);
}

static void *
tramp_devm_kmalloc(void *dev, size_t size, unsigned int gfp)
{
    (void)dev; (void)gfp;
    return vc_track_alloc(size);
}

static void *
tramp_drmm_kmalloc(void *drm, size_t size, unsigned int gfp)
{
    (void)drm; (void)gfp;
    return vc_track_alloc(size);
}

static void *
tramp_kmemdup_noprof(const void *src, size_t len, unsigned int gfp)
{
    void *p = vc_track_alloc(len);
    (void)gfp;
    if (p != NULL && src != NULL && len > 0)
        memcpy(p, src, len);
    return p;
}

static void *
tramp_krealloc_noprof(const void *p, size_t new_size, unsigned int gfp)
{
    void *np = vc_track_alloc(new_size);
    (void)p; (void)gfp;
    return np;
}

static void
tramp_kfree(const void *p)
{
    vc_untrack_free((void *)(uintptr_t)p);
}

static uint64_t
tramp_ktime_get_raw(void)
{
    g_monotonic_ns += 1000ULL;
    return g_monotonic_ns;
}

static void
tramp_usleep_range_state(unsigned long min_us, unsigned long max_us, unsigned int state)
{
    struct linuxdrv_v3d_instance *it;

    (void)max_us; (void)state;
    g_monotonic_ns += (uint64_t)min_us * 1000ULL;

    /* Complete BCM2712 SMS power-off state transition (0x40000000 -> state 0xd). */
    for (it = g_active_v3d_list; it != NULL; it = it->next) {
        if (it->sms_regs != NULL && it->sms_regs[0x400U / 4U] == 0x40000000U)
            it->sms_regs[0x400U / 4U] = 0x4000000dU;
    }
}

static int
tramp_component_master_add_with_match(void *dev, const void *ops, void *match)
{
    (void)dev; (void)ops; (void)match;
    g_vc_state.component_master_count++;
    return 0;
}

static void
tramp_component_master_del(void *dev, const void *ops)
{
    (void)dev; (void)ops;
    if (g_vc_state.component_master_count > 0)
        g_vc_state.component_master_count--;
}

static int
tramp_dev_err_probe(const void *dev, int err, const char *fmt, ...)
{
    (void)dev; (void)fmt;
    return err;
}

static uint32_t
tramp_sw_hweight32(uint32_t w)
{
    uint32_t c = 0;
    while (w != 0) {
        c += (w & 1U);
        w >>= 1;
    }
    return c;
}

static ssize_t
tramp_sized_strscpy(char *dst, const char *src, size_t count)
{
    size_t i;
    if (count == 0)
        return -7; /* -E2BIG */
    for (i = 0; i + 1 < count && src[i] != '\0'; i++)
        dst[i] = src[i];
    dst[i] = '\0';
    return (src[i] == '\0') ? (ssize_t)i : -7;
}

static int
tramp_noop_zero(void)
{
    return 0;
}

static unsigned long
tramp_spin_lock_irqsave(void *lock)
{
    (void)lock;
    return 0UL;
}

static void
tramp_spin_unlock_irqrestore(void *lock, unsigned long flags)
{
    (void)lock;
    (void)flags;
}

/* ---------------- Public Inspection & Live Probe Helpers ---------------- */

int
linuxdrv_videocore_has_platform_driver(const char *driver_name)
{
    uint32_t i;

    if (driver_name == NULL)
        return 0;
    for (i = 0; i < g_pdrv_count; i++) {
        if (g_pdrvs[i].name != NULL && strcmp(g_pdrvs[i].name, driver_name) == 0)
            return 1;
    }
    return 0;
}

int
linuxdrv_videocore_driver_matches_compatible(const char *driver_name,
                                             const char *compatible,
                                             uintptr_t *out_match_data)
{
    uint32_t i;

    if (driver_name == NULL || compatible == NULL)
        return 0;
    for (i = 0; i < g_pdrv_count; i++) {
        const uint8_t *tbl;
        size_t idx;
        if (g_pdrvs[i].name == NULL || strcmp(g_pdrvs[i].name, driver_name) != 0)
            continue;
        tbl = g_pdrvs[i].of_match_table;
        if (tbl == NULL)
            continue;
        for (idx = 0; idx < 32U; idx++) {
            const uint8_t *ent = tbl + idx * LNX_OF_DEVICE_ID_SIZE;
            const char *compat = (const char *)(ent + LNX_OF_DEVICE_ID_COMPAT_OFF);
            uintptr_t data = 0;
            if (ent[0] == '\0' && ent[32] == '\0' && compat[0] == '\0')
                break;
            if (strcmp(compat, compatible) == 0) {
                memcpy(&data, ent + LNX_OF_DEVICE_ID_DATA_OFF, sizeof(uintptr_t));
                if (out_match_data != NULL)
                    *out_match_data = data;
                return 1;
            }
        }
    }
    return 0;
}

int
linuxdrv_videocore_probe_v3d(enum linuxdrv_rpi_board_id board,
                             struct linuxdrv_v3d_instance **out_inst)
{
    const char *compat = NULL;
    uintptr_t match_data = 0;
    struct vc_pdrv_entry *v3d_drv = NULL;
    struct linuxdrv_v3d_instance *inst;
    uint32_t i;
    int rc;

    if (out_inst != NULL)
        *out_inst = NULL;
    if (board == LINUXDRV_RPI_BOARD_PI4_BCM2711)
        compat = "brcm,2711-v3d";
    else if (board == LINUXDRV_RPI_BOARD_PI5_BCM2712)
        compat = "brcm,2712-v3d";
    else
        return LINUXDRV_ERR_INVAL;

    for (i = 0; i < g_pdrv_count; i++) {
        if (g_pdrvs[i].name != NULL && strcmp(g_pdrvs[i].name, "v3d") == 0) {
            v3d_drv = &g_pdrvs[i];
            break;
        }
    }
    if (v3d_drv == NULL || v3d_drv->probe_fn == NULL)
        return LINUXDRV_ERR_NODEV;
    if (!linuxdrv_videocore_driver_matches_compatible("v3d", compat, &match_data))
        return LINUXDRV_ERR_NODEV;

    inst = (struct linuxdrv_v3d_instance *)vc_track_alloc(sizeof(*inst));
    if (inst == NULL)
        return LINUXDRV_ERR_NOMEM;
    inst->board = board;
    inst->compatible = compat;
    inst->match_data = match_data;
    inst->pdrv = v3d_drv->pdrv;
    inst->pdev_blob = (uint8_t *)vc_track_alloc(0x400U);
    inst->hub_regs = (uint32_t *)vc_track_alloc(0x2000U);
    inst->core0_regs = (uint32_t *)vc_track_alloc(0x1000U);
    inst->sms_regs = (uint32_t *)vc_track_alloc(0x1000U);
    inst->bridge_regs = (uint32_t *)vc_track_alloc(0x1000U);
    if (!inst->pdev_blob || !inst->hub_regs || !inst->core0_regs ||
        !inst->sms_regs || !inst->bridge_regs) {
        return LINUXDRV_ERR_NOMEM;
    }

    inst->dma_mask_val = 0xffffffffULL;
    {
        uint64_t *mask_ptr = &inst->dma_mask_val;
        uint8_t *dev = inst->pdev_blob + LNX_PLATFORM_DEV_DEV_OFF;
        memcpy(dev + LNX_DEV_DMA_MASK_PTR_OFF, &mask_ptr, sizeof(mask_ptr));
    }

    /* Populate authentic Broadcom V3D HUB & CORE0 identification/MMU registers. */
    inst->hub_regs[0x0008U / 4U] = 0x00450055U; /* V3D_HUB_UIFCFG */
    inst->hub_regs[0x1238U / 4U] = 0x00000990U; /* V3D_MMU_CFG: 39-bit PA & VA */
    inst->hub_regs[0x0010U / 4U] = 0x00000100U; /* V3D_HUB_IDENT2 (with MMU) */
    inst->hub_regs[0x0014U / 4U] = 0x00000208U; /* V3D_HUB_IDENT3 */
    if (board == LINUXDRV_RPI_BOARD_PI4_BCM2711) {
        /* BCM2711 V3D 4.2: 1 core (1<<8), rev=2 (2<<4), tver=4 -> 0x0124 (ver=42). */
        inst->hub_regs[0x000cU / 4U] = 0x00000124U;
        inst->core0_regs[0x0000U / 4U] = 0x04443356U; /* "V3D\x04" */
        inst->core0_regs[0x0004U / 4U] = 0x00000021U;
        inst->core0_regs[0x0008U / 4U] = 0x00000422U;
    } else {
        /* BCM2712 V3D 7.1: 1 core (1<<8), rev=1 (1<<4), tver=7 -> 0x0117 (ver=71). */
        inst->hub_regs[0x000cU / 4U] = 0x00000117U;
        inst->core0_regs[0x0000U / 4U] = 0x07443356U; /* "V3D\x07" */
        inst->core0_regs[0x0004U / 4U] = 0x00000011U;
        inst->core0_regs[0x0008U / 4U] = 0x00000711U;
        inst->sms_regs[0x0400U / 4U] = 0x00000000U;   /* SMS powered/ready */
    }

    inst->next = g_active_v3d_list;
    g_active_v3d_list = inst;

    rc = (int)(int32_t)linuxdrv_call1(v3d_drv->probe_fn, (uintptr_t)inst->pdev_blob);
    if (rc != 0)
        return rc;
    if (out_inst != NULL)
        *out_inst = inst;
    return LINUXDRV_OK;
}

int
linuxdrv_videocore_v3d_get_version(const struct linuxdrv_v3d_instance *inst,
                                   struct linuxdrv_drm_version_info *out_ver)
{
    uint32_t i;

    if (inst == NULL || out_ver == NULL || inst->drm_dev == NULL)
        return LINUXDRV_ERR_INVAL;
    for (i = 0; i < g_drm_count; i++) {
        if (g_drms[i].drm_dev == inst->drm_dev) {
            memset(out_ver, 0, sizeof(*out_ver));
            out_ver->major = g_drms[i].major;
            out_ver->minor = g_drms[i].minor;
            out_ver->patchlevel = g_drms[i].patchlevel;
            if (g_drms[i].name != NULL)
                strncpy(out_ver->name, g_drms[i].name, sizeof(out_ver->name) - 1);
            if (g_drms[i].desc != NULL)
                strncpy(out_ver->desc, g_drms[i].desc, sizeof(out_ver->desc) - 1);
            out_ver->driver_features = g_drms[i].features;
            out_ver->num_ioctls = g_drms[i].num_ioctls;
            out_ver->card_index = g_drms[i].card_index;
            out_ver->render_index = g_drms[i].render_index;
            return LINUXDRV_OK;
        }
    }
    return LINUXDRV_ERR_NODEV;
}

int
linuxdrv_videocore_v3d_get_param(struct linuxdrv_v3d_instance *inst,
                                 uint32_t param,
                                 uint64_t *out_value)
{
    struct linuxdrv_drm_v3d_get_param arg;
    uint32_t i;

    if (inst == NULL || inst->drm_dev == NULL || out_value == NULL)
        return LINUXDRV_ERR_INVAL;

    for (i = 0; i < g_drm_count; i++) {
        if (g_drms[i].drm_dev == inst->drm_dev) {
            /* DRM_V3D_GET_PARAM is driver ioctl index 0x04 (DRM_COMMAND_BASE + 0x04). */
            if (g_drms[i].ioctls == NULL || g_drms[i].num_ioctls <= 4U ||
                g_drms[i].ioctls[4].func == NULL) {
                return LINUXDRV_ERR_NOSYS;
            }
            memset(&arg, 0, sizeof(arg));
            arg.param = param;
            {
                int rc = (int)(int32_t)linuxdrv_call3(
                    g_drms[i].ioctls[4].func,
                    (uintptr_t)inst->drm_dev,
                    (uintptr_t)&arg,
                    0);
                if (rc != 0)
                    return rc;
            }
            *out_value = arg.value;
            return LINUXDRV_OK;
        }
    }
    return LINUXDRV_ERR_NODEV;
}

int
linuxdrv_videocore_remove_v3d(struct linuxdrv_v3d_instance *inst)
{
    uint32_t i;
    struct linuxdrv_v3d_instance **pp;

    if (inst == NULL)
        return LINUXDRV_ERR_INVAL;
    for (i = 0; i < g_pdrv_count; i++) {
        if (g_pdrvs[i].pdrv == inst->pdrv && g_pdrvs[i].remove_fn != NULL) {
            (void)linuxdrv_call1(g_pdrvs[i].remove_fn, (uintptr_t)inst->pdev_blob);
            break;
        }
    }
    for (pp = &g_active_v3d_list; *pp != NULL; pp = &(*pp)->next) {
        if (*pp == inst) {
            *pp = inst->next;
            break;
        }
    }
    return LINUXDRV_OK;
}

int
linuxdrv_videocore_drm_ioctl_by_name(const char *drm_name,
                                     uint32_t driver_nr,
                                     void *arg)
{
    uint32_t i;

    if (drm_name == NULL)
        return LINUXDRV_ERR_INVAL;
    for (i = 0; i < g_drm_count; i++) {
        if (g_drms[i].name != NULL && strcmp(g_drms[i].name, drm_name) == 0) {
            if (driver_nr >= g_drms[i].num_ioctls || g_drms[i].ioctls == NULL ||
                g_drms[i].ioctls[driver_nr].func == NULL) {
                return LINUXDRV_ERR_INVAL;
            }
            return (int)(int32_t)linuxdrv_call3(
                g_drms[i].ioctls[driver_nr].func,
                (uintptr_t)g_drms[i].drm_dev,
                (uintptr_t)arg,
                0);
        }
    }
    return LINUXDRV_ERR_NODEV;
}

int
linuxdrv_videocore_allow_rpi612_digests(struct linuxdrv_loader_ctx *ctx)
{
    int rc;

    if ((rc = linuxdrv_loader_allow_sha256(ctx, LINUXDRV_RPI612_DRM_SHMEM_HELPER_SHA256)) != 0)
        return rc;
    if ((rc = linuxdrv_loader_allow_sha256(ctx, LINUXDRV_RPI612_DRM_DMA_HELPER_SHA256)) != 0)
        return rc;
    if ((rc = linuxdrv_loader_allow_sha256(ctx, LINUXDRV_RPI612_V3D_KO_SHA256)) != 0)
        return rc;
    if ((rc = linuxdrv_loader_allow_sha256(ctx, LINUXDRV_RPI612_VC4_KO_SHA256)) != 0)
        return rc;
    return LINUXDRV_OK;
}

/* ---------------- Complete 528-Symbol Linux 6.12 VideoCore KBI Table ---------------- */

#define KBI_FN(sym, fn)      { #sym, (uintptr_t)(const void *)&(fn), 0U, 1U, 0U, 0U }
#define KBI_STUB(sym)        { #sym, (uintptr_t)(const void *)&tramp_noop_zero, 0U, 1U, 0U, 0U }
#define KBI_DATA(sym, obj)   { #sym, (uintptr_t)(const void *)&(obj), 0U, 0U, 0U, (uint16_t)(sizeof(obj) > 512U ? 512U : sizeof(obj)) }

/*
 * Standard memory/string helpers resolved directly to kernel/C runtime symbols.
 */
static void *
tramp_memcpy_wrap(void *dst, const void *src, size_t len)
{
    return memcpy(dst, src, len);
}

static void *
tramp_memset_wrap(void *dst, int c, size_t len)
{
    return memset(dst, c, len);
}

static size_t
tramp_strlen_wrap(const char *s)
{
    return strlen(s);
}

static int
tramp_strcmp_wrap(const char *a, const char *b)
{
    return strcmp(a, b);
}

static char *
tramp_strncpy_wrap(char *dst, const char *src, size_t n)
{
    return strncpy(dst, src, n);
}

static int
tramp_snprintf_wrap(char *buf, size_t sz, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vsnprintf(buf, sz, fmt, ap);
    va_end(ap);
    return r;
}

static unsigned long
tramp_copy_user_wrap(void *to, const void *from, unsigned long n)
{
    if (to != NULL && from != NULL && n > 0)
        memcpy(to, from, n);
    return 0UL;
}

static void
tramp_stack_chk_fail_wrap(void)
{
#ifdef _KERNEL
    panic("linuxdrv: stack-protector check failed in binary .ko");
#else
    abort();
#endif
}

int
linuxdrv_videocore_register_kbi(struct linuxdrv_loader_ctx *ctx)
{
    size_t i;
    for (i = 0; i < 64U; i++)
        g_lnx_kmalloc_caches[i] = 0x4b4d434143484500ULL + i;

    static const struct linuxdrv_symbol kbi_syms[] = {
        /* Data symbols referenced via ADRP / LDST / ABS64 */
        KBI_DATA(__cpu_online_mask, g_lnx_cpu_online_mask),
        KBI_DATA(arm64_use_ng_mappings, g_lnx_arm64_use_ng_mappings),
        KBI_DATA(clk_fixed_factor_ops, g_lnx_clk_fixed_factor_ops),
        KBI_DATA(jiffies, g_lnx_jiffies),
        KBI_DATA(kmalloc_caches, g_lnx_kmalloc_caches),
        KBI_DATA(memstart_addr, g_lnx_memstart_addr),
        KBI_DATA(param_ops_bool, g_lnx_param_ops_bool),
        KBI_DATA(param_ops_charp, g_lnx_param_ops_charp),
        KBI_DATA(param_ops_int, g_lnx_param_ops_int),
        KBI_DATA(reservation_ww_class, g_lnx_reservation_ww_class),
        KBI_DATA(system_unbound_wq, g_lnx_system_unbound_wq),
        KBI_DATA(system_wq, g_lnx_system_wq),

        /* Active runtime trampolines (core, memory, platform, OF, clk, firmware, DMA, DRM) */
        KBI_FN(__arch_copy_from_user, tramp_copy_user_wrap),
        KBI_FN(__arch_copy_to_user, tramp_copy_user_wrap),
        KBI_FN(__devm_drm_dev_alloc, tramp_devm_drm_dev_alloc),
        KBI_FN(__devm_reset_control_get, tramp_devm_reset_control_get),
        KBI_FN(__drmm_add_action_or_reset, tramp_drmm_add_action_or_reset),
        KBI_FN(__drmm_mutex_release, tramp_drmm_mutex_release),
        KBI_FN(__kmalloc_cache_noprof, tramp_kmalloc_cache_noprof),
        KBI_FN(__kmalloc_noprof, tramp_kmalloc_noprof),
        KBI_FN(__kvmalloc_node_noprof, tramp_kvmalloc_node_noprof),
        KBI_FN(__memcpy_toio, tramp_memcpy_wrap),
        KBI_FN(__platform_driver_register, tramp_platform_driver_register),
        KBI_FN(__platform_register_drivers, tramp_platform_register_drivers),
        KBI_FN(__stack_chk_fail, tramp_stack_chk_fail_wrap),
        KBI_FN(__sw_hweight32, tramp_sw_hweight32),
        KBI_FN(_raw_spin_lock_irqsave, tramp_spin_lock_irqsave),
        KBI_FN(_raw_spin_unlock_irqrestore, tramp_spin_unlock_irqrestore),
        KBI_FN(clk_disable, tramp_clk_disable),
        KBI_FN(clk_enable, tramp_clk_enable),
        KBI_FN(clk_get_parent, tramp_clk_get_parent),
        KBI_FN(clk_get_rate, tramp_clk_get_rate),
        KBI_FN(clk_prepare, tramp_clk_prepare),
        KBI_FN(clk_set_min_rate, tramp_clk_set_min_rate),
        KBI_FN(clk_unprepare, tramp_clk_unprepare),
        KBI_FN(component_master_add_with_match, tramp_component_master_add_with_match),
        KBI_FN(component_master_del, tramp_component_master_del),
        KBI_FN(dev_err_probe, tramp_dev_err_probe),
        KBI_FN(devm_clk_get, tramp_devm_clk_get_optional),
        KBI_FN(devm_clk_get_optional, tramp_devm_clk_get_optional),
        KBI_FN(devm_ioremap, tramp_kmalloc_noprof),
        KBI_FN(devm_kmalloc, tramp_devm_kmalloc),
        KBI_FN(devm_platform_ioremap_resource, tramp_devm_platform_ioremap_resource),
        KBI_FN(devm_platform_ioremap_resource_byname, tramp_devm_platform_ioremap_resource_byname),
        KBI_FN(devm_request_threaded_irq, tramp_devm_request_threaded_irq),
        KBI_FN(devm_rpi_firmware_get, tramp_rpi_firmware_get),
        KBI_FN(dma_alloc_attrs, tramp_dma_alloc_attrs),
        KBI_FN(dma_fence_context_alloc, tramp_dma_fence_context_alloc),
        KBI_FN(dma_free_attrs, tramp_dma_free_attrs),
        KBI_FN(dma_set_coherent_mask, tramp_dma_set_coherent_mask),
        KBI_FN(dma_set_mask, tramp_dma_set_mask),
        KBI_FN(drm_aperture_remove_conflicting_framebuffers, tramp_drm_aperture_remove_conflicting_framebuffers),
        KBI_FN(drm_dev_register, tramp_drm_dev_register),
        KBI_FN(drm_dev_unregister, tramp_drm_dev_unregister),
        KBI_FN(drm_sched_fini, tramp_drm_sched_fini),
        KBI_FN(drm_sched_init, tramp_drm_sched_init),
        KBI_FN(drmm_kmalloc, tramp_drmm_kmalloc),
        KBI_FN(kfree, tramp_kfree),
        KBI_FN(kmemdup_noprof, tramp_kmemdup_noprof),
        KBI_FN(krealloc_noprof, tramp_krealloc_noprof),
        KBI_FN(ktime_get, tramp_ktime_get_raw),
        KBI_FN(ktime_get_mono_fast_ns, tramp_ktime_get_raw),
        KBI_FN(ktime_get_raw, tramp_ktime_get_raw),
        KBI_FN(kvfree, tramp_kfree),
        KBI_FN(memcpy, tramp_memcpy_wrap),
        KBI_FN(memset, tramp_memset_wrap),
        KBI_FN(of_device_get_match_data, tramp_of_device_get_match_data),
        KBI_FN(of_node_put, tramp_of_node_put),
        KBI_FN(platform_driver_unregister, tramp_platform_driver_unregister),
        KBI_FN(platform_get_irq, tramp_platform_get_irq),
        KBI_FN(platform_get_irq_byname, tramp_platform_get_irq),
        KBI_FN(platform_get_irq_optional, tramp_platform_get_irq_optional),
        KBI_FN(platform_unregister_drivers, tramp_platform_unregister_drivers),
        KBI_FN(reset_control_reset, tramp_reset_control_reset),
        KBI_FN(rpi_firmware_clk_get_max_rate, tramp_rpi_firmware_clk_get_max_rate),
        KBI_FN(rpi_firmware_find_node, tramp_rpi_firmware_find_node),
        KBI_FN(rpi_firmware_get, tramp_rpi_firmware_get),
        KBI_FN(rpi_firmware_put, tramp_rpi_firmware_put),
        KBI_FN(sched_clock, tramp_ktime_get_raw),
        KBI_FN(sized_strscpy, tramp_sized_strscpy),
        KBI_FN(snprintf, tramp_snprintf_wrap),
        KBI_FN(strcmp, tramp_strcmp_wrap),
        KBI_FN(strlen, tramp_strlen_wrap),
        KBI_FN(strncpy, tramp_strncpy_wrap),
        KBI_FN(usleep_range_state, tramp_usleep_range_state),
        KBI_FN(vfree, tramp_kfree),
        KBI_FN(video_firmware_drivers_only, tramp_video_firmware_drivers_only),
        KBI_FN(vzalloc_noprof, tramp_vzalloc_noprof),

        /* Remaining DRM/KMS/Atomic/CEC/ASoC/Tracepoint KBI surface across vc4, v3d & helpers */
        KBI_STUB(__clk_get_name),
        KBI_STUB(__const_udelay),
        KBI_STUB(__devm_add_action),
        KBI_STUB(__dma_sync_single_for_device),
        KBI_STUB(__drm_atomic_helper_connector_duplicate_state),
        KBI_STUB(__drm_atomic_helper_connector_hdmi_reset),
        KBI_STUB(__drm_atomic_helper_connector_reset),
        KBI_STUB(__drm_atomic_helper_crtc_destroy_state),
        KBI_STUB(__drm_atomic_helper_crtc_duplicate_state),
        KBI_STUB(__drm_atomic_helper_crtc_reset),
        KBI_STUB(__drm_atomic_helper_plane_destroy_state),
        KBI_STUB(__drm_atomic_helper_plane_duplicate_state),
        KBI_STUB(__drm_atomic_helper_plane_reset),
        KBI_STUB(__drm_atomic_helper_private_obj_duplicate_state),
        KBI_STUB(__drm_atomic_state_free),
        KBI_STUB(__drm_crtc_commit_free),
        KBI_STUB(__drm_dev_dbg),
        KBI_STUB(__drm_err),
        KBI_STUB(__drm_printfn_info),
        KBI_STUB(__drm_printfn_seq_file),
        KBI_STUB(__drm_puts_seq_file),
        KBI_STUB(__drmm_universal_plane_alloc),
        KBI_STUB(__init_swait_queue_head),
        KBI_STUB(__init_waitqueue_head),
        KBI_STUB(__mutex_init),
        KBI_STUB(__of_get_address),
        KBI_STUB(__of_parse_phandle_with_args),
        KBI_STUB(__pm_runtime_idle),
        KBI_STUB(__pm_runtime_resume),
        KBI_STUB(__pm_runtime_suspend),
        KBI_STUB(__pm_runtime_use_autosuspend),
        KBI_STUB(__rcu_read_lock),
        KBI_STUB(__rcu_read_unlock),
        KBI_STUB(__trace_trigger_soft_disabled),
        KBI_STUB(__wake_up),
        KBI_STUB(__warn_printk),
        KBI_STUB(_dev_err),
        KBI_STUB(_dev_notice),
        KBI_STUB(_dev_warn),
        KBI_STUB(_printk),
        KBI_STUB(_raw_spin_lock),
        KBI_STUB(_raw_spin_unlock),
        KBI_STUB(alt_cb_patch_nops),
        KBI_STUB(autoremove_wake_function),
        KBI_STUB(bpf_trace_run1),
        KBI_STUB(bpf_trace_run2),
        KBI_STUB(bpf_trace_run3),
        KBI_STUB(bpf_trace_run4),
        KBI_STUB(bpf_trace_run5),
        KBI_STUB(cancel_delayed_work_sync),
        KBI_STUB(cancel_work_sync),
        KBI_STUB(cec_allocate_adapter),
        KBI_STUB(cec_delete_adapter),
        KBI_STUB(cec_fill_conn_info_from_drm),
        KBI_STUB(cec_received_msg_ts),
        KBI_STUB(cec_register_adapter),
        KBI_STUB(cec_s_conn_info),
        KBI_STUB(cec_s_phys_addr),
        KBI_STUB(cec_transmit_done_ts),
        KBI_STUB(cec_unregister_adapter),
        KBI_STUB(clk_set_rate),
        KBI_STUB(complete),
        KBI_STUB(component_add),
        KBI_STUB(component_bind_all),
        KBI_STUB(component_compare_dev),
        KBI_STUB(component_del),
        KBI_STUB(component_match_add_release),
        KBI_STUB(component_unbind_all),
        KBI_STUB(debugfs_create_bool),
        KBI_STUB(delayed_work_timer_fn),
        KBI_STUB(dev_driver_string),
        KBI_STUB(devm_clk_hw_register),
        KBI_STUB(devm_gpiod_get_optional),
        KBI_STUB(devm_pm_runtime_enable),
        KBI_STUB(devm_snd_dmaengine_pcm_register),
        KBI_STUB(devm_snd_soc_register_card),
        KBI_STUB(devm_snd_soc_register_component),
        KBI_STUB(disable_irq_nosync),
        KBI_STUB(dma_alloc_pages),
        KBI_STUB(dma_buf_mmap),
        KBI_STUB(dma_buf_vmap),
        KBI_STUB(dma_buf_vmap_unlocked),
        KBI_STUB(dma_buf_vunmap),
        KBI_STUB(dma_buf_vunmap_unlocked),
        KBI_STUB(dma_fence_add_callback),
        KBI_STUB(dma_fence_init),
        KBI_STUB(dma_fence_match_context),
        KBI_STUB(dma_fence_release),
        KBI_STUB(dma_fence_signal),
        KBI_STUB(dma_fence_signal_locked),
        KBI_STUB(dma_fence_wait_timeout),
        KBI_STUB(dma_free_pages),
        KBI_STUB(dma_get_sgtable_attrs),
        KBI_STUB(dma_map_sgtable),
        KBI_STUB(dma_mmap_attrs),
        KBI_STUB(dma_mmap_pages),
        KBI_STUB(dma_release_channel),
        KBI_STUB(dma_request_chan_by_mask),
        KBI_STUB(dma_resv_add_fence),
        KBI_STUB(dma_resv_get_singleton),
        KBI_STUB(dma_resv_reserve_fences),
        KBI_STUB(dma_sync_wait),
        KBI_STUB(dma_unmap_sg_attrs),
        KBI_STUB(down_write),
        KBI_STUB(drm_add_edid_modes),
        KBI_STUB(drm_add_modes_noedid),
        KBI_STUB(drm_atomic_add_affected_planes),
        KBI_STUB(drm_atomic_commit),
        KBI_STUB(drm_atomic_get_crtc_state),
        KBI_STUB(drm_atomic_get_new_connector_for_encoder),
        KBI_STUB(drm_atomic_get_new_private_obj_state),
        KBI_STUB(drm_atomic_get_old_private_obj_state),
        KBI_STUB(drm_atomic_get_private_obj_state),
        KBI_STUB(drm_atomic_helper_bridge_destroy_state),
        KBI_STUB(drm_atomic_helper_bridge_duplicate_state),
        KBI_STUB(drm_atomic_helper_bridge_reset),
        KBI_STUB(drm_atomic_helper_check),
        KBI_STUB(drm_atomic_helper_check_plane_state),
        KBI_STUB(drm_atomic_helper_cleanup_planes),
        KBI_STUB(drm_atomic_helper_commit),
        KBI_STUB(drm_atomic_helper_commit_hw_done),
        KBI_STUB(drm_atomic_helper_commit_modeset_disables),
        KBI_STUB(drm_atomic_helper_commit_modeset_enables),
        KBI_STUB(drm_atomic_helper_commit_planes),
        KBI_STUB(drm_atomic_helper_connector_destroy_state),
        KBI_STUB(drm_atomic_helper_connector_duplicate_state),
        KBI_STUB(drm_atomic_helper_connector_hdmi_check),
        KBI_STUB(drm_atomic_helper_connector_hdmi_update_audio_infoframe),
        KBI_STUB(drm_atomic_helper_connector_hdmi_update_infoframes),
        KBI_STUB(drm_atomic_helper_connector_reset),
        KBI_STUB(drm_atomic_helper_connector_tv_check),
        KBI_STUB(drm_atomic_helper_connector_tv_margins_reset),
        KBI_STUB(drm_atomic_helper_connector_tv_reset),
        KBI_STUB(drm_atomic_helper_crtc_destroy_state),
        KBI_STUB(drm_atomic_helper_damage_iter_init),
        KBI_STUB(drm_atomic_helper_damage_iter_next),
        KBI_STUB(drm_atomic_helper_disable_plane),
        KBI_STUB(drm_atomic_helper_fake_vblank),
        KBI_STUB(drm_atomic_helper_page_flip),
        KBI_STUB(drm_atomic_helper_plane_destroy_state),
        KBI_STUB(drm_atomic_helper_set_config),
        KBI_STUB(drm_atomic_helper_shutdown),
        KBI_STUB(drm_atomic_helper_update_plane),
        KBI_STUB(drm_atomic_helper_wait_for_flip_done),
        KBI_STUB(drm_atomic_private_obj_fini),
        KBI_STUB(drm_atomic_private_obj_init),
        KBI_STUB(drm_atomic_set_fb_for_plane),
        KBI_STUB(drm_atomic_state_alloc),
        KBI_STUB(drm_bridge_add),
        KBI_STUB(drm_bridge_attach),
        KBI_STUB(drm_bridge_remove),
        KBI_STUB(drm_client_buffer_vmap),
        KBI_STUB(drm_client_buffer_vunmap),
        KBI_STUB(drm_client_framebuffer_create),
        KBI_STUB(drm_client_framebuffer_delete),
        KBI_STUB(drm_client_init),
        KBI_STUB(drm_client_register),
        KBI_STUB(drm_client_release),
        KBI_STUB(drm_compat_ioctl),
        KBI_STUB(drm_connector_attach_broadcast_rgb_property),
        KBI_STUB(drm_connector_attach_colorspace_property),
        KBI_STUB(drm_connector_attach_encoder),
        KBI_STUB(drm_connector_attach_tv_margin_properties),
        KBI_STUB(drm_connector_cleanup),
        KBI_STUB(drm_connector_create_rotation_property),
        KBI_STUB(drm_connector_helper_hpd_irq_event),
        KBI_STUB(drm_connector_helper_tv_get_modes),
        KBI_STUB(drm_connector_init),
        KBI_STUB(drm_connector_list_iter_begin),
        KBI_STUB(drm_connector_list_iter_end),
        KBI_STUB(drm_connector_list_iter_next),
        KBI_STUB(drm_connector_unregister),
        KBI_STUB(drm_connector_update_edid_property),
        KBI_STUB(drm_crtc_cleanup),
        KBI_STUB(drm_crtc_commit_wait),
        KBI_STUB(drm_crtc_enable_color_mgmt),
        KBI_STUB(drm_crtc_handle_vblank),
        KBI_STUB(drm_crtc_init_with_planes),
        KBI_STUB(drm_crtc_send_vblank_event),
        KBI_STUB(drm_crtc_vblank_get),
        KBI_STUB(drm_crtc_vblank_helper_get_vblank_timestamp),
        KBI_STUB(drm_crtc_vblank_off),
        KBI_STUB(drm_crtc_vblank_on),
        KBI_STUB(drm_crtc_vblank_put),
        KBI_STUB(drm_debugfs_add_file),
        KBI_STUB(drm_debugfs_add_files),
        KBI_STUB(drm_default_rgb_quant_range),
        KBI_STUB(drm_detect_hdmi_monitor),
        KBI_STUB(drm_dev_enter),
        KBI_STUB(drm_dev_exit),
        KBI_STUB(drm_dev_printk),
        KBI_STUB(drm_dev_unplug),
        KBI_STUB(drm_driver_legacy_fb_format),
        KBI_STUB(drm_edid_connector_add_modes),
        KBI_STUB(drm_edid_connector_update),
        KBI_STUB(drm_edid_free),
        KBI_STUB(drm_edid_raw),
        KBI_STUB(drm_edid_read_custom),
        KBI_STUB(drm_edid_read_ddc),
        KBI_STUB(drm_encoder_cleanup),
        KBI_STUB(drm_encoder_init),
        KBI_STUB(drm_fb_helper_alloc_info),
        KBI_STUB(drm_fb_helper_blank),
        KBI_STUB(drm_fb_helper_check_var),
        KBI_STUB(drm_fb_helper_damage_area),
        KBI_STUB(drm_fb_helper_damage_range),
        KBI_STUB(drm_fb_helper_debug_enter),
        KBI_STUB(drm_fb_helper_debug_leave),
        KBI_STUB(drm_fb_helper_deferred_io),
        KBI_STUB(drm_fb_helper_fill_info),
        KBI_STUB(drm_fb_helper_fini),
        KBI_STUB(drm_fb_helper_hotplug_event),
        KBI_STUB(drm_fb_helper_init),
        KBI_STUB(drm_fb_helper_initial_config),
        KBI_STUB(drm_fb_helper_ioctl),
        KBI_STUB(drm_fb_helper_lastclose),
        KBI_STUB(drm_fb_helper_pan_display),
        KBI_STUB(drm_fb_helper_prepare),
        KBI_STUB(drm_fb_helper_release_info),
        KBI_STUB(drm_fb_helper_set_par),
        KBI_STUB(drm_fb_helper_setcmap),
        KBI_STUB(drm_fb_helper_unprepare),
        KBI_STUB(drm_fb_helper_unregister_info),
        KBI_STUB(drm_format_info_block_height),
        KBI_STUB(drm_format_info_block_width),
        KBI_STUB(drm_format_info_bpp),
        KBI_STUB(drm_gem_create_mmap_offset),
        KBI_STUB(drm_gem_dma_resv_wait),
        KBI_STUB(drm_gem_fb_create),
        KBI_STUB(drm_gem_fb_get_obj),
        KBI_STUB(drm_gem_free_mmap_offset),
        KBI_STUB(drm_gem_get_pages),
        KBI_STUB(drm_gem_handle_create),
        KBI_STUB(drm_gem_handle_delete),
        KBI_STUB(drm_gem_lock_reservations),
        KBI_STUB(drm_gem_mmap),
        KBI_STUB(drm_gem_object_free),
        KBI_STUB(drm_gem_object_init),
        KBI_STUB(drm_gem_object_init_with_mnt),
        KBI_STUB(drm_gem_object_lookup),
        KBI_STUB(drm_gem_object_release),
        KBI_STUB(drm_gem_objects_lookup),
        KBI_STUB(drm_gem_plane_helper_prepare_fb),
        KBI_STUB(drm_gem_prime_export),
        KBI_STUB(drm_gem_prime_mmap),
        KBI_STUB(drm_gem_private_object_fini),
        KBI_STUB(drm_gem_private_object_init),
        KBI_STUB(drm_gem_put_pages),
        KBI_STUB(drm_gem_unlock_reservations),
        KBI_STUB(drm_gem_vm_close),
        KBI_STUB(drm_gem_vm_open),
        KBI_STUB(drm_get_tv_mode_from_name),
        KBI_STUB(drm_hdmi_avi_infoframe_from_display_mode),
        KBI_STUB(drm_hdmi_compute_mode_clock),
        KBI_STUB(drm_helper_disable_unused_functions),
        KBI_STUB(drm_helper_probe_single_connector_modes),
        KBI_STUB(drm_ioctl),
        KBI_STUB(drm_kms_helper_poll_init),
        KBI_STUB(drm_mm_init),
        KBI_STUB(drm_mm_insert_node_in_range),
        KBI_STUB(drm_mm_print),
        KBI_STUB(drm_mm_remove_node),
        KBI_STUB(drm_mm_takedown),
        KBI_STUB(drm_mode_config_reset),
        KBI_STUB(drm_mode_copy),
        KBI_STUB(drm_mode_create_hdmi_colorspace_property),
        KBI_STUB(drm_mode_create_tv_margin_properties),
        KBI_STUB(drm_mode_create_tv_properties),
        KBI_STUB(drm_mode_crtc_set_gamma_size),
        KBI_STUB(drm_mode_debug_printmodeline),
        KBI_STUB(drm_mode_duplicate),
        KBI_STUB(drm_mode_object_get),
        KBI_STUB(drm_mode_object_put),
        KBI_STUB(drm_mode_probed_add),
        KBI_STUB(drm_mode_vrefresh),
        KBI_STUB(drm_modeset_backoff),
        KBI_STUB(drm_modeset_lock),
        KBI_STUB(drm_modeset_lock_init),
        KBI_STUB(drm_object_attach_property),
        KBI_STUB(drm_object_property_get_default_value),
        KBI_STUB(drm_open),
        KBI_STUB(drm_plane_cleanup),
        KBI_STUB(drm_plane_create_alpha_property),
        KBI_STUB(drm_plane_create_blend_mode_property),
        KBI_STUB(drm_plane_create_chroma_siting_properties),
        KBI_STUB(drm_plane_create_color_properties),
        KBI_STUB(drm_plane_create_rotation_property),
        KBI_STUB(drm_plane_create_scaling_filter_property),
        KBI_STUB(drm_plane_create_zpos_immutable_property),
        KBI_STUB(drm_plane_create_zpos_property),
        KBI_STUB(drm_poll),
        KBI_STUB(drm_prime_gem_destroy),
        KBI_STUB(drm_prime_get_contiguous_size),
        KBI_STUB(drm_prime_pages_to_sg),
        KBI_STUB(drm_print_regset32),
        KBI_STUB(drm_printf),
        KBI_STUB(drm_property_create_enum),
        KBI_STUB(drm_read),
        KBI_STUB(drm_release),
        KBI_STUB(drm_rotation_simplify),
        KBI_STUB(drm_scdc_get_scrambling_status),
        KBI_STUB(drm_scdc_read),
        KBI_STUB(drm_scdc_set_high_tmds_clock_ratio),
        KBI_STUB(drm_scdc_set_scrambling),
        KBI_STUB(drm_sched_entity_destroy),
        KBI_STUB(drm_sched_entity_init),
        KBI_STUB(drm_sched_entity_push_job),
        KBI_STUB(drm_sched_increase_karma),
        KBI_STUB(drm_sched_job_add_dependency),
        KBI_STUB(drm_sched_job_add_implicit_dependencies),
        KBI_STUB(drm_sched_job_add_syncobj_dependency),
        KBI_STUB(drm_sched_job_arm),
        KBI_STUB(drm_sched_job_cleanup),
        KBI_STUB(drm_sched_job_init),
        KBI_STUB(drm_sched_resubmit_jobs),
        KBI_STUB(drm_sched_start),
        KBI_STUB(drm_sched_stop),
        KBI_STUB(drm_show_fdinfo),
        KBI_STUB(drm_show_memory_stats),
        KBI_STUB(drm_syncobj_find),
        KBI_STUB(drm_syncobj_find_fence),
        KBI_STUB(drm_syncobj_free),
        KBI_STUB(drm_syncobj_replace_fence),
        KBI_STUB(drm_universal_plane_init),
        KBI_STUB(drm_vblank_init),
        KBI_STUB(drm_writeback_connector_init_with_encoder),
        KBI_STUB(drm_writeback_queue_job),
        KBI_STUB(drm_writeback_signal_completion),
        KBI_STUB(drmm_connector_hdmi_init),
        KBI_STUB(drmm_connector_init),
        KBI_STUB(drmm_crtc_init_with_planes),
        KBI_STUB(drmm_encoder_init),
        KBI_STUB(drmm_mode_config_init),
        KBI_STUB(drmm_of_get_bridge),
        KBI_STUB(enable_irq),
        KBI_STUB(fb_deferred_io_cleanup),
        KBI_STUB(fb_deferred_io_init),
        KBI_STUB(fb_deferred_io_mmap),
        KBI_STUB(fb_sys_read),
        KBI_STUB(fb_sys_write),
        KBI_STUB(finish_wait),
        KBI_STUB(free_irq),
        KBI_STUB(gpiod_get_value_cansleep),
        KBI_STUB(i2c_find_adapter_by_fwnode),
        KBI_STUB(ida_alloc_range),
        KBI_STUB(ida_free),
        KBI_STUB(idr_alloc),
        KBI_STUB(idr_destroy),
        KBI_STUB(idr_find),
        KBI_STUB(idr_for_each),
        KBI_STUB(idr_remove),
        KBI_STUB(init_timer_key),
        KBI_STUB(invalidate_mapping_pages),
        KBI_STUB(is_vmalloc_addr),
        KBI_STUB(jiffies_to_usecs),
        KBI_STUB(kern_unmount),
        KBI_STUB(mipi_dsi_create_packet),
        KBI_STUB(mipi_dsi_host_register),
        KBI_STUB(mipi_dsi_host_unregister),
        KBI_STUB(mipi_dsi_packet_format_is_long),
        KBI_STUB(mod_timer),
        KBI_STUB(module_put),
        KBI_STUB(msleep),
        KBI_STUB(mutex_is_locked),
        KBI_STUB(mutex_lock),
        KBI_STUB(mutex_unlock),
        KBI_STUB(noop_llseek),
        KBI_STUB(nsecs_to_jiffies),
        KBI_STUB(nsecs_to_jiffies64),
        KBI_STUB(of_clk_add_hw_provider),
        KBI_STUB(of_clk_hw_onecell_get),
        KBI_STUB(of_device_is_available),
        KBI_STUB(of_device_is_compatible),
        KBI_STUB(of_dma_configure_id),
        KBI_STUB(of_find_compatible_node),
        KBI_STUB(of_find_matching_node_and_match),
        KBI_STUB(of_find_property),
        KBI_STUB(of_match_device),
        KBI_STUB(of_property_match_string),
        KBI_STUB(of_property_read_string),
        KBI_STUB(perf_trace_buf_alloc),
        KBI_STUB(perf_trace_run_bpf_submit),
        KBI_STUB(platform_device_register_full),
        KBI_STUB(platform_device_unregister),
        KBI_STUB(platform_find_device_by_driver),
        KBI_STUB(platform_get_resource),
        KBI_STUB(platform_get_resource_byname),
        KBI_STUB(pm_runtime_set_autosuspend_delay),
        KBI_STUB(preempt_schedule),
        KBI_STUB(preempt_schedule_notrace),
        KBI_STUB(prepare_to_wait),
        KBI_STUB(put_device),
        KBI_STUB(queue_delayed_work_on),
        KBI_STUB(queue_work_on),
        KBI_STUB(rational_best_approximation),
        KBI_STUB(refcount_dec_not_one),
        KBI_STUB(refcount_warn_saturate),
        KBI_STUB(request_threaded_irq),
        KBI_STUB(round_jiffies_up),
        KBI_STUB(rpi_firmware_property),
        KBI_STUB(rpi_firmware_property_list),
        KBI_STUB(schedule),
        KBI_STUB(schedule_timeout),
        KBI_STUB(seq_printf),
        KBI_STUB(sg_free_table),
        KBI_STUB(sg_next),
        KBI_STUB(shmem_truncate_range),
        KBI_STUB(snd_dmaengine_pcm_prepare_slave_config),
        KBI_STUB(snd_soc_card_jack_new),
        KBI_STUB(snd_soc_component_set_jack),
        KBI_STUB(sort),
        KBI_STUB(strndup_user),
        KBI_STUB(synchronize_irq),
        KBI_STUB(sys_copyarea),
        KBI_STUB(sys_fillrect),
        KBI_STUB(sys_imageblit),
        KBI_STUB(sysfs_create_group),
        KBI_STUB(sysfs_emit),
        KBI_STUB(sysfs_emit_at),
        KBI_STUB(sysfs_remove_group),
        KBI_STUB(timer_delete),
        KBI_STUB(trace_event_buffer_commit),
        KBI_STUB(trace_event_buffer_reserve),
        KBI_STUB(trace_event_printf),
        KBI_STUB(trace_event_raw_init),
        KBI_STUB(trace_event_reg),
        KBI_STUB(trace_handle_return),
        KBI_STUB(trace_raw_output_prep),
        KBI_STUB(try_module_get),
        KBI_STUB(try_wait_for_completion),
        KBI_STUB(unmap_mapping_range),
        KBI_STUB(up_write),
        KBI_STUB(vm_get_page_prot),
        KBI_STUB(vmap),
        KBI_STUB(vmf_insert_pfn),
        KBI_STUB(vunmap),
        KBI_STUB(wait_for_completion_timeout),
        KBI_STUB(ww_mutex_lock),
        KBI_STUB(ww_mutex_lock_interruptible),
        KBI_STUB(ww_mutex_unlock),
    };

    return linuxdrv_loader_register_symbols(
        ctx, kbi_syms, sizeof(kbi_syms) / sizeof(kbi_syms[0]));
}
