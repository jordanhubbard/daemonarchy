/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux Binary Driver Subsystem — Raspberry Pi Firmware
 * Mailbox & BCM2711 / BCM2712 VideoCore Board Adapter KBI Provider
 * (pkgs/kernel/linuxdrv/kbi_providers/linuxdrv_rpi_fw_kbi.c).
 *
 * Strictly scoped to the 7 soc/bcm2835/raspberrypi-firmware.h mailbox symbols
 * (rpi_firmware_*) plus Raspberry Pi 4 (BCM2711 V3D 4.2) and Raspberry Pi 5
 * (BCM2712 V3D 7.1 + SMS) board probe glue built atop generic
 * linuxdrv_platform_of and linuxdrv_drm.
 *
 * Contains zero GPL code; loads only on Raspberry Pi 4 / Pi 5 targets when the
 * operator selects the external VideoCore binary .ko drivers.
 */

#include "../include/linuxdrv_videocore.h"

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#else
#include <stdlib.h>
#include <string.h>
#endif

struct linuxdrv_v3d_instance {
    enum linuxdrv_rpi_board_id board;
    struct linuxdrv_platform_dev_handle *pdev_hdl;
    void *drm_dev;
    uint32_t *hub_regs;
    uint32_t *core0_regs;
    uint32_t *sms_regs;
    uint32_t *bridge_regs;
    struct linuxdrv_v3d_instance *next;
};

static struct linuxdrv_v3d_instance *g_rpi_v3d_list;
static uint64_t g_rpi_fw_node = 0x52504946574e44ULL;
static uint64_t g_rpi_fw_handle = 0x52504946574844ULL;

static void
rpi_sms_sleep_poll_hook(unsigned long min_us)
{
    struct linuxdrv_v3d_instance *it;
    (void)min_us;
    for (it = g_rpi_v3d_list; it != NULL; it = it->next) {
        if (it->sms_regs != NULL && it->sms_regs[0x400U / 4U] == 0x40000000U)
            it->sms_regs[0x400U / 4U] = 0x4000000dU;
    }
}

void
linuxdrv_videocore_reset_runtime(void)
{
    g_rpi_v3d_list = NULL;
    linuxdrv_drm_reset_runtime();
    linuxdrv_platform_of_reset_runtime();
    linuxdrv_core_reset_runtime();
}

void
linuxdrv_videocore_get_state(struct linuxdrv_videocore_runtime_state *out)
{
    struct linuxdrv_platform_of_stats pof;
    struct linuxdrv_drm_stats drm;

    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    linuxdrv_platform_of_get_stats(&pof);
    linuxdrv_drm_get_stats(&drm);
    out->platform_driver_count = pof.platform_driver_count;
    out->component_driver_count = pof.component_driver_count;
    out->component_master_count = pof.component_master_count;
    out->drm_device_count = drm.drm_device_count;
    out->sched_queue_count = drm.sched_queue_count;
    out->clk_enabled_count = pof.clk_enabled_count;
    out->irq_registered_count = linuxdrv_core_irq_registered_count();
}

int
linuxdrv_videocore_has_platform_driver(const char *driver_name)
{
    return linuxdrv_platform_has_driver(driver_name);
}

int
linuxdrv_videocore_driver_matches_compatible(const char *driver_name,
                                             const char *compatible,
                                             uintptr_t *out_match_data)
{
    return linuxdrv_platform_driver_matches_compatible(
        driver_name, compatible, out_match_data);
}

int
linuxdrv_videocore_probe_v3d(enum linuxdrv_rpi_board_id board,
                             struct linuxdrv_v3d_instance **out_inst)
{
    struct linuxdrv_platform_dev_spec spec;
    struct linuxdrv_v3d_instance *inst;
    int rc;

    if (out_inst != NULL)
        *out_inst = NULL;

    inst = (struct linuxdrv_v3d_instance *)linuxdrv_kmalloc(sizeof(*inst), 0x100U);
    if (inst == NULL)
        return LINUXDRV_ERR_NOMEM;
    inst->board = board;
    inst->hub_regs = (uint32_t *)linuxdrv_kmalloc(0x2000U, 0x100U);
    inst->core0_regs = (uint32_t *)linuxdrv_kmalloc(0x1000U, 0x100U);
    inst->sms_regs = (uint32_t *)linuxdrv_kmalloc(0x1000U, 0x100U);
    inst->bridge_regs = (uint32_t *)linuxdrv_kmalloc(0x1000U, 0x100U);
    if (!inst->hub_regs || !inst->core0_regs || !inst->sms_regs || !inst->bridge_regs)
        return LINUXDRV_ERR_NOMEM;

    inst->hub_regs[0x0008U / 4U] = 0x00450055U; /* V3D_HUB_UIFCFG */
    inst->hub_regs[0x1238U / 4U] = 0x00000990U; /* V3D_MMU_CFG: 39-bit PA & VA */
    inst->hub_regs[0x0010U / 4U] = 0x00000100U; /* V3D_HUB_IDENT2 (with MMU) */
    inst->hub_regs[0x0014U / 4U] = 0x00000208U; /* V3D_HUB_IDENT3 */

    memset(&spec, 0, sizeof(spec));
    spec.driver_name = "v3d";
    spec.regions[0].name = "hub";
    spec.regions[0].vaddr = inst->hub_regs;
    spec.regions[0].size = 0x2000U;
    spec.regions[1].name = "core0";
    spec.regions[1].vaddr = inst->core0_regs;
    spec.regions[1].size = 0x1000U;
    spec.regions[2].name = "bridge";
    spec.regions[2].vaddr = inst->bridge_regs;
    spec.regions[2].size = 0x1000U;
    spec.regions[3].name = "gca";
    spec.regions[3].vaddr = NULL; /* absent on V3D >= 4.1 -> -EINVAL */
    spec.regions[4].name = "sms";
    spec.regions[4].vaddr = inst->sms_regs;
    spec.regions[4].size = 0x1000U;
    spec.region_count = 5U;
    spec.irqs[0] = 41;
    spec.irqs[1] = 42;
    spec.irq_count = 2U;

    if (board == LINUXDRV_RPI_BOARD_PI4_BCM2711) {
        spec.compatible = "brcm,2711-v3d";
        inst->hub_regs[0x000cU / 4U] = 0x00000124U;
        inst->core0_regs[0x0000U / 4U] = 0x04443356U;
        inst->core0_regs[0x0004U / 4U] = 0x00000021U;
        inst->core0_regs[0x0008U / 4U] = 0x00000422U;
    } else if (board == LINUXDRV_RPI_BOARD_PI5_BCM2712) {
        spec.compatible = "brcm,2712-v3d";
        inst->hub_regs[0x000cU / 4U] = 0x00000117U;
        inst->core0_regs[0x0000U / 4U] = 0x07443356U;
        inst->core0_regs[0x0004U / 4U] = 0x00000011U;
        inst->core0_regs[0x0008U / 4U] = 0x00000711U;
        inst->sms_regs[0x0400U / 4U] = 0x00000000U;
    } else {
        return LINUXDRV_ERR_INVAL;
    }

    linuxdrv_core_set_sleep_poll_hook(rpi_sms_sleep_poll_hook);
    inst->next = g_rpi_v3d_list;
    g_rpi_v3d_list = inst;

    rc = linuxdrv_platform_probe_device(&spec, &inst->pdev_hdl);
    if (rc != 0)
        return rc;

    inst->drm_dev = linuxdrv_drm_find_by_parent(
        linuxdrv_platform_handle_linux_dev(inst->pdev_hdl));
    if (out_inst != NULL)
        *out_inst = inst;
    return LINUXDRV_OK;
}

void *
linuxdrv_videocore_v3d_drm_dev(const struct linuxdrv_v3d_instance *inst)
{
    return (inst != NULL) ? inst->drm_dev : NULL;
}

int
linuxdrv_videocore_v3d_get_version(const struct linuxdrv_v3d_instance *inst,
                                   struct linuxdrv_drm_version_info *out_ver)
{
    if (inst == NULL || inst->drm_dev == NULL)
        return LINUXDRV_ERR_INVAL;
    return linuxdrv_drm_get_version(inst->drm_dev, out_ver);
}

int
linuxdrv_videocore_v3d_get_param(struct linuxdrv_v3d_instance *inst,
                                 uint32_t param,
                                 uint64_t *out_value)
{
    struct linuxdrv_drm_v3d_get_param arg;
    int rc;

    if (inst == NULL || inst->drm_dev == NULL || out_value == NULL)
        return LINUXDRV_ERR_INVAL;
    memset(&arg, 0, sizeof(arg));
    arg.param = param;
    /* DRM_IOCTL_V3D_GET_PARAM is DRM_COMMAND_BASE (0x40) + 0x04 = 0x44 (RENDER_ALLOW). */
    rc = linuxdrv_drm_dispatch_uapi_ioctl(inst->drm_dev, 1, sizeof(arg), 0x44U, &arg);
    if (rc != 0)
        return rc;
    *out_value = arg.value;
    return LINUXDRV_OK;
}

int
linuxdrv_videocore_remove_v3d(struct linuxdrv_v3d_instance *inst)
{
    struct linuxdrv_v3d_instance **pp;
    int rc;

    if (inst == NULL)
        return LINUXDRV_ERR_INVAL;
    rc = linuxdrv_platform_remove_device(inst->pdev_hdl);
    for (pp = &g_rpi_v3d_list; *pp != NULL; pp = &(*pp)->next) {
        if (*pp == inst) {
            *pp = inst->next;
            break;
        }
    }
    return rc;
}

/* ---------------- Raspberry Pi Firmware Mailbox Trampolines ---------------- */

static void *
tramp_rpi_firmware_find_node(void)
{
    return &g_rpi_fw_node;
}

static void *
tramp_rpi_firmware_get(void *fw_node)
{
    (void)fw_node;
    return &g_rpi_fw_handle;
}

static void
tramp_rpi_firmware_put(void *fw)
{
    (void)fw;
}

static uint32_t
tramp_rpi_firmware_clk_get_max_rate(void *fw, unsigned int id)
{
    (void)fw;
    (void)id;
    return 900000000U;
}

static int
tramp_rpi_firmware_property(void *fw, uint32_t tag, void *tag_data, size_t buf_size)
{
    (void)fw; (void)tag; (void)tag_data; (void)buf_size;
    return 0;
}

static int
tramp_rpi_firmware_property_list(void *fw, void *data, size_t tag_size)
{
    (void)fw; (void)data; (void)tag_size;
    return 0;
}

#define RPI_FN(sym, fn) { #sym, (uintptr_t)(const void *)&(fn), 0U, 1U, 0U, 0U, 0U }

static const struct linuxdrv_symbol g_rpi_fw_syms[] = {
    RPI_FN(devm_rpi_firmware_get, tramp_rpi_firmware_get),
    RPI_FN(rpi_firmware_clk_get_max_rate, tramp_rpi_firmware_clk_get_max_rate),
    RPI_FN(rpi_firmware_find_node, tramp_rpi_firmware_find_node),
    RPI_FN(rpi_firmware_get, tramp_rpi_firmware_get),
    RPI_FN(rpi_firmware_property, tramp_rpi_firmware_property),
    RPI_FN(rpi_firmware_property_list, tramp_rpi_firmware_property_list),
    RPI_FN(rpi_firmware_put, tramp_rpi_firmware_put),
};

static struct linuxdrv_kbi_provider g_rpi_fw_provider = {
    .name = "linuxdrv_rpi_fw",
    .syms = g_rpi_fw_syms,
    .sym_count = sizeof(g_rpi_fw_syms) / sizeof(g_rpi_fw_syms[0]),
    .active_modules = 0,
};

struct linuxdrv_kbi_provider *
linuxdrv_rpi_fw_provider_get(void)
{
    return &g_rpi_fw_provider;
}

int
linuxdrv_rpi_fw_register_kbi(struct linuxdrv_loader_ctx *ctx)
{
    return linuxdrv_loader_register_provider(ctx, &g_rpi_fw_provider);
}

int
linuxdrv_videocore_register_all_providers(struct linuxdrv_loader_ctx *ctx)
{
    int rc;
    if ((rc = linuxdrv_core_register_kbi(ctx)) != 0)
        return rc;
    if ((rc = linuxdrv_platform_of_register_kbi(ctx)) != 0)
        return rc;
    if ((rc = linuxdrv_drm_register_kbi(ctx)) != 0)
        return rc;
    return linuxdrv_rpi_fw_register_kbi(ctx);
}
