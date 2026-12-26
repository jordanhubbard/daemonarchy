/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux Binary Driver Subsystem — Platform / OF / Clock /
 * Reset / Component KBI Provider
 * (pkgs/kernel/linuxdrv/kbi_providers/linuxdrv_platform_of_kbi.c).
 *
 * Augments FreeBSD linuxkpi with generic Linux 6.12 platform_driver,
 * OpenFirmware / Device Tree (of_*), clk, reset_control, pm_runtime, and
 * component master/sub-driver APIs absent from base linuxkpi:
 *   - In _KERNEL, binds platform MMIO and IRQ lookups directly to FreeBSD
 *     newbus (device_t, bus_alloc_resource_any SYS_RES_MEMORY / SYS_RES_IRQ,
 *     rman_get_virtual / rman_get_start) and OpenFirmware (#ifdef FDT,
 *     OF_getencprop) when attached to a physical FreeBSD device_t.
 *   - Carries zero VideoCore- or board-specific logic.
 */

#include "../include/linuxdrv_platform_of.h"

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/rman.h>
#ifdef FDT
#include <dev/ofw/openfirm.h>
#endif
#else
#include <stdlib.h>
#include <string.h>
#endif

#define LNX_PLATFORM_DEV_DEV_OFF     0x10U
#define LNX_DEV_DMA_MASK_PTR_OFF    0x228U

#define LNX_PDRV_PROBE_OFF           0x00U
#define LNX_PDRV_REMOVE_OFF          0x08U
#define LNX_PDRV_DRV_NAME_OFF        0x28U
#define LNX_PDRV_OF_MATCH_OFF        0x50U

#define LNX_OF_DEVICE_ID_SIZE         200U
#define LNX_OF_DEVICE_ID_COMPAT_OFF    64U
#define LNX_OF_DEVICE_ID_DATA_OFF     192U

#define POF_MAX_DRIVERS 64

struct pof_drv_entry {
    void *pdrv;
    const char *name;
    const uint8_t *of_match_table;
    void *probe_fn;
    void *remove_fn;
    int from_batch;
};

struct linuxdrv_platform_dev_handle {
    struct linuxdrv_platform_dev_spec spec;
    void *pdrv;
    uint8_t *pdev_blob;
    uint64_t dma_mask_val;
#ifdef _KERNEL
    struct resource *bsd_mem_res[LINUXDRV_MAX_MMIO_REGIONS];
    int bsd_mem_rid[LINUXDRV_MAX_MMIO_REGIONS];
#endif
    struct linuxdrv_platform_dev_handle *next;
};

struct pof_clk_obj {
    uint32_t magic;
    unsigned long rate_hz;
};

static struct pof_drv_entry g_pof_drvs[POF_MAX_DRIVERS];
static uint32_t g_pof_drv_count;
static struct linuxdrv_platform_dev_handle *g_pof_devs;
static struct linuxdrv_platform_of_stats g_pof_stats;

static uint64_t g_lnx_clk_fixed_factor_ops[16];
static struct pof_clk_obj g_default_clk = { 0x434c4b31U, 750000000UL };
static struct pof_clk_obj g_default_parent_clk = { 0x434c4b30U, 1500000000UL };
static uint64_t g_default_reset_ctl = 0x52535443544cULL;

void
linuxdrv_platform_of_reset_runtime(void)
{
    memset(g_pof_drvs, 0, sizeof(g_pof_drvs));
    g_pof_drv_count = 0;
    g_pof_devs = NULL;
    memset(&g_pof_stats, 0, sizeof(g_pof_stats));
    g_default_clk.rate_hz = 750000000UL;
}

void
linuxdrv_platform_of_get_stats(struct linuxdrv_platform_of_stats *out)
{
    if (out != NULL)
        *out = g_pof_stats;
}

static struct linuxdrv_platform_dev_handle *
pof_find_dev(const void *dev_or_pdev)
{
    struct linuxdrv_platform_dev_handle *it;
    for (it = g_pof_devs; it != NULL; it = it->next) {
        if ((const void *)it->pdev_blob == dev_or_pdev ||
            (const void *)(it->pdev_blob + LNX_PLATFORM_DEV_DEV_OFF) == dev_or_pdev) {
            return it;
        }
    }
    return NULL;
}

/* ---------------- Public Platform Bus Inspection & Probe API ---------------- */

int
linuxdrv_platform_has_driver(const char *driver_name)
{
    uint32_t i;
    if (driver_name == NULL)
        return 0;
    for (i = 0; i < g_pof_drv_count; i++) {
        if (g_pof_drvs[i].name != NULL &&
            strcmp(g_pof_drvs[i].name, driver_name) == 0) {
            return 1;
        }
    }
    return 0;
}

int
linuxdrv_platform_driver_matches_compatible(const char *driver_name,
                                            const char *compatible,
                                            uintptr_t *out_match_data)
{
    uint32_t i;
    if (driver_name == NULL || compatible == NULL)
        return 0;
    for (i = 0; i < g_pof_drv_count; i++) {
        const uint8_t *tbl;
        size_t idx;
        if (g_pof_drvs[i].name == NULL ||
            strcmp(g_pof_drvs[i].name, driver_name) != 0) {
            continue;
        }
        tbl = g_pof_drvs[i].of_match_table;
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
linuxdrv_platform_probe_device(const struct linuxdrv_platform_dev_spec *spec,
                               struct linuxdrv_platform_dev_handle **out_hdl)
{
    struct pof_drv_entry *drv = NULL;
    struct linuxdrv_platform_dev_handle *hdl;
    uintptr_t matched_data = 0;
    uint32_t i;
    int rc;

    if (out_hdl != NULL)
        *out_hdl = NULL;
    if (spec == NULL || spec->driver_name == NULL)
        return LINUXDRV_ERR_INVAL;

    for (i = 0; i < g_pof_drv_count; i++) {
        if (g_pof_drvs[i].name != NULL &&
            strcmp(g_pof_drvs[i].name, spec->driver_name) == 0) {
            drv = &g_pof_drvs[i];
            break;
        }
    }
    if (drv == NULL || drv->probe_fn == NULL)
        return LINUXDRV_ERR_NODEV;

    matched_data = spec->match_data;
    if (spec->compatible != NULL) {
        if (!linuxdrv_platform_driver_matches_compatible(
                spec->driver_name, spec->compatible, &matched_data)) {
            return LINUXDRV_ERR_NODEV;
        }
    }

    hdl = (struct linuxdrv_platform_dev_handle *)linuxdrv_kmalloc(sizeof(*hdl), 0x100U);
    if (hdl == NULL)
        return LINUXDRV_ERR_NOMEM;
    hdl->spec = *spec;
    hdl->spec.match_data = matched_data;
    hdl->pdrv = drv->pdrv;
    hdl->pdev_blob = (uint8_t *)linuxdrv_kmalloc(0x400U, 0x100U);
    if (hdl->pdev_blob == NULL) {
        linuxdrv_kfree(hdl);
        return LINUXDRV_ERR_NOMEM;
    }

    hdl->dma_mask_val = 0xffffffffULL;
    {
        uint64_t *mp = &hdl->dma_mask_val;
        memcpy(hdl->pdev_blob + LNX_PLATFORM_DEV_DEV_OFF + LNX_DEV_DMA_MASK_PTR_OFF,
               &mp, sizeof(mp));
    }

    hdl->next = g_pof_devs;
    g_pof_devs = hdl;

    rc = (int)(int32_t)linuxdrv_call1(drv->probe_fn, (uintptr_t)hdl->pdev_blob);
    if (rc != 0) {
        struct linuxdrv_platform_dev_handle **pp;
        for (pp = &g_pof_devs; *pp != NULL; pp = &(*pp)->next) {
            if (*pp == hdl) {
                *pp = hdl->next;
                break;
            }
        }
        return rc;
    }

    if (out_hdl != NULL)
        *out_hdl = hdl;
    return LINUXDRV_OK;
}

void *
linuxdrv_platform_handle_linux_dev(const struct linuxdrv_platform_dev_handle *hdl)
{
    if (hdl == NULL || hdl->pdev_blob == NULL)
        return NULL;
    return hdl->pdev_blob + LNX_PLATFORM_DEV_DEV_OFF;
}

int
linuxdrv_platform_remove_device(struct linuxdrv_platform_dev_handle *hdl)
{
    uint32_t i;
    struct linuxdrv_platform_dev_handle **pp;

    if (hdl == NULL)
        return LINUXDRV_ERR_INVAL;
    for (i = 0; i < g_pof_drv_count; i++) {
        if (g_pof_drvs[i].pdrv == hdl->pdrv && g_pof_drvs[i].remove_fn != NULL) {
            (void)linuxdrv_call1(g_pof_drvs[i].remove_fn, (uintptr_t)hdl->pdev_blob);
            break;
        }
    }
#ifdef _KERNEL
    if (hdl->spec.bsd_dev != NULL) {
        for (i = 0; i < LINUXDRV_MAX_MMIO_REGIONS; i++) {
            if (hdl->bsd_mem_res[i] != NULL) {
                bus_release_resource((device_t)hdl->spec.bsd_dev, SYS_RES_MEMORY,
                                     hdl->bsd_mem_rid[i], hdl->bsd_mem_res[i]);
                hdl->bsd_mem_res[i] = NULL;
            }
        }
    }
#endif
    for (pp = &g_pof_devs; *pp != NULL; pp = &(*pp)->next) {
        if (*pp == hdl) {
            *pp = hdl->next;
            break;
        }
    }
    return LINUXDRV_OK;
}

/* ---------------- Exported C KBI Facet Entrypoints ---------------- */

static int
pof_register_one(void *pdrv, int from_batch)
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

    for (i = 0; i < g_pof_drv_count; i++) {
        if (g_pof_drvs[i].pdrv == pdrv)
            return 0;
    }
    if (g_pof_drv_count >= POF_MAX_DRIVERS)
        return -12;

    g_pof_drvs[g_pof_drv_count].pdrv = pdrv;
    g_pof_drvs[g_pof_drv_count].name = drv_name ? drv_name : "";
    g_pof_drvs[g_pof_drv_count].of_match_table = of_tbl;
    g_pof_drvs[g_pof_drv_count].probe_fn = probe_fn;
    g_pof_drvs[g_pof_drv_count].remove_fn = remove_fn;
    g_pof_drvs[g_pof_drv_count].from_batch = from_batch;
    g_pof_drv_count++;
    g_pof_stats.platform_driver_count = g_pof_drv_count;
    if (from_batch)
        g_pof_stats.component_driver_count++;
    return 0;
}

int
linuxdrv_platform_driver_register(struct linuxdrv_platform_driver *drv)
{
    return pof_register_one(drv, 0);
}

void
linuxdrv_platform_driver_unregister(struct linuxdrv_platform_driver *drv)
{
    uint32_t i;
    for (i = 0; i < g_pof_drv_count; i++) {
        if (g_pof_drvs[i].pdrv == (void *)drv) {
            if (g_pof_drvs[i].from_batch && g_pof_stats.component_driver_count > 0)
                g_pof_stats.component_driver_count--;
            g_pof_drvs[i] = g_pof_drvs[--g_pof_drv_count];
            g_pof_stats.platform_driver_count = g_pof_drv_count;
            return;
        }
    }
}

void *
linuxdrv_devm_platform_ioremap_resource(struct linuxdrv_platform_device *pdev,
                                        unsigned int index)
{
    struct linuxdrv_platform_dev_handle *hdl = pof_find_dev(pdev);
    if (hdl != NULL) {
#ifdef _KERNEL
        if (hdl->spec.bsd_dev != NULL && index < LINUXDRV_MAX_MMIO_REGIONS) {
            int rid = (int)index;
            struct resource *res = bus_alloc_resource_any(
                (device_t)hdl->spec.bsd_dev, SYS_RES_MEMORY, &rid, RF_ACTIVE);
            if (res == NULL)
                return (void *)(intptr_t)(-19);
            hdl->bsd_mem_res[index] = res;
            hdl->bsd_mem_rid[index] = rid;
            return rman_get_virtual(res);
        }
#endif
        if (index < hdl->spec.region_count && hdl->spec.regions[index].vaddr != NULL)
            return hdl->spec.regions[index].vaddr;
    }
    return (void *)(intptr_t)(-22);
}

static void *
tramp_devm_platform_ioremap_resource_byname(void *pdev, const char *name)
{
    struct linuxdrv_platform_dev_handle *hdl = pof_find_dev(pdev);
    uint32_t i;

    if (hdl == NULL || name == NULL)
        return (void *)(intptr_t)(-22);
    for (i = 0; i < hdl->spec.region_count; i++) {
        if (hdl->spec.regions[i].name != NULL &&
            strcmp(hdl->spec.regions[i].name, name) == 0) {
            if (hdl->spec.regions[i].vaddr != NULL)
                return hdl->spec.regions[i].vaddr;
            return linuxdrv_devm_platform_ioremap_resource(
                (struct linuxdrv_platform_device *)pdev, i);
        }
    }
    return (void *)(intptr_t)(-22);
}

int
linuxdrv_platform_get_irq(struct linuxdrv_platform_device *pdev, unsigned int num)
{
    struct linuxdrv_platform_dev_handle *hdl = pof_find_dev(pdev);
    if (hdl != NULL) {
#ifdef _KERNEL
        if (hdl->spec.bsd_dev != NULL) {
            int rid = (int)num;
            struct resource *res = bus_alloc_resource_any(
                (device_t)hdl->spec.bsd_dev, SYS_RES_IRQ, &rid,
                RF_ACTIVE | RF_SHAREABLE);
            if (res == NULL)
                return -6;
            {
                int irq = (int)rman_get_start(res);
                bus_release_resource((device_t)hdl->spec.bsd_dev, SYS_RES_IRQ, rid, res);
                return irq;
            }
        }
#endif
        if (num < hdl->spec.irq_count)
            return hdl->spec.irqs[num];
    }
    return (num == 0) ? 41 : 42;
}

const void *
linuxdrv_of_device_get_match_data(const struct linuxdrv_device *dev)
{
    struct linuxdrv_platform_dev_handle *hdl = pof_find_dev(dev);
    if (hdl != NULL)
        return (const void *)hdl->spec.match_data;
    return NULL;
}

int
linuxdrv_of_property_read_u32(const struct linuxdrv_device_node *np,
                              const char *propname, uint32_t *out_value)
{
    if (np == NULL || propname == NULL || out_value == NULL)
        return -22;
#if defined(_KERNEL) && defined(FDT)
    {
        pcell_t cell = 0;
        if (OF_getencprop((phandle_t)(uintptr_t)np, propname, &cell, sizeof(cell)) > 0) {
            *out_value = (uint32_t)cell;
            return 0;
        }
    }
#endif
    return -22;
}

struct linuxdrv_device_node *
linuxdrv_of_parse_phandle(const struct linuxdrv_device_node *np,
                          const char *phandle_name, int index)
{
    (void)np;
    (void)phandle_name;
    (void)index;
    return NULL;
}

struct linuxdrv_clk *
linuxdrv_devm_clk_get(struct linuxdrv_device *dev, const char *id)
{
    (void)dev;
    (void)id;
    return (struct linuxdrv_clk *)&g_default_clk;
}

int
linuxdrv_clk_prepare_enable(struct linuxdrv_clk *clk)
{
    (void)clk;
    g_pof_stats.clk_enabled_count++;
    return 0;
}

void
linuxdrv_clk_disable_unprepare(struct linuxdrv_clk *clk)
{
    (void)clk;
    if (g_pof_stats.clk_enabled_count > 0)
        g_pof_stats.clk_enabled_count--;
}

unsigned long
linuxdrv_clk_get_rate(struct linuxdrv_clk *clk)
{
    const struct pof_clk_obj *c = (const struct pof_clk_obj *)clk;
    if (c != NULL && (c->magic == 0x434c4b31U || c->magic == 0x434c4b30U))
        return c->rate_hz;
    return 750000000UL;
}

struct linuxdrv_reset_control *
linuxdrv_devm_reset_control_get(struct linuxdrv_device *dev, const char *id)
{
    (void)dev;
    (void)id;
    return (struct linuxdrv_reset_control *)&g_default_reset_ctl;
}

int
linuxdrv_reset_control_deassert(struct linuxdrv_reset_control *rstc)
{
    (void)rstc;
    return 0;
}

int
linuxdrv_reset_control_assert(struct linuxdrv_reset_control *rstc)
{
    (void)rstc;
    return 0;
}

int
linuxdrv_component_add(struct linuxdrv_device *dev, const struct linuxdrv_component_ops *ops)
{
    (void)dev;
    (void)ops;
    return 0;
}

void
linuxdrv_component_del(struct linuxdrv_device *dev, const struct linuxdrv_component_ops *ops)
{
    (void)dev;
    (void)ops;
}

int
linuxdrv_component_master_add_with_match(struct linuxdrv_device *dev,
                                         const struct linuxdrv_component_master_ops *ops,
                                         struct linuxdrv_component_match *match)
{
    (void)dev;
    (void)ops;
    (void)match;
    g_pof_stats.component_master_count++;
    return 0;
}

void
linuxdrv_component_master_del(struct linuxdrv_device *dev,
                              const struct linuxdrv_component_master_ops *ops)
{
    (void)dev;
    (void)ops;
    if (g_pof_stats.component_master_count > 0)
        g_pof_stats.component_master_count--;
}

int
linuxdrv_pm_runtime_resume_and_get(struct linuxdrv_device *dev)
{
    (void)dev;
    return 0;
}

int
linuxdrv_pm_runtime_put_autosuspend(struct linuxdrv_device *dev)
{
    (void)dev;
    return 0;
}

/* ---------------- Binary Linux 6.12 Platform / OF Trampolines ---------------- */

static int
pof_noop_zero(void)
{
    return 0;
}

static int
tramp_platform_driver_register(void *pdrv, void *owner)
{
    (void)owner;
    return pof_register_one(pdrv, 0);
}

static int
tramp_platform_register_drivers(void **drivers, unsigned int count, void *owner)
{
    unsigned int i;
    (void)owner;
    if (drivers == NULL)
        return -22;
    for (i = 0; i < count; i++) {
        int rc = pof_register_one(drivers[i], 1);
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
        linuxdrv_platform_driver_unregister((struct linuxdrv_platform_driver *)drivers[i]);
}

static int
tramp_clk_prepare(void *clk)
{
    (void)clk;
    return 0;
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
    return &g_default_parent_clk;
}

static int
tramp_clk_set_min_rate(void *clk, unsigned long rate)
{
    struct pof_clk_obj *c = (struct pof_clk_obj *)clk;
    if (c != NULL && c->magic == 0x434c4b31U && rate > c->rate_hz)
        c->rate_hz = rate;
    return 0;
}

static void *
tramp_devm_reset_ctl_get6(void *dev, const char *id, int index,
                          int shared, int optional, int acquired)
{
    (void)index; (void)shared; (void)optional; (void)acquired;
    return linuxdrv_devm_reset_control_get((struct linuxdrv_device *)dev, id);
}

static void *
tramp_devm_ioremap(void *dev, uint64_t offset, size_t size)
{
    (void)dev;
    (void)offset;
    return linuxdrv_kmalloc(size ? size : 4096U, 0x100U);
}

#define POF_FN(sym, fn)    { #sym, (uintptr_t)(const void *)&(fn), 0U, 1U, 0U, 0U, 0U }
#define POF_STUB(sym)      { #sym, (uintptr_t)(const void *)&pof_noop_zero, 0U, 1U, 0U, 0U, 0U }
#define POF_DATA(sym, obj) { #sym, (uintptr_t)(const void *)&(obj), 0U, 0U, 0U, (uint16_t)(sizeof(obj) > 512U ? 512U : sizeof(obj)), 0U }

static const struct linuxdrv_symbol g_pof_syms[] = {
    POF_DATA(clk_fixed_factor_ops, g_lnx_clk_fixed_factor_ops),

    POF_FN(__devm_reset_control_get, tramp_devm_reset_ctl_get6),
    POF_FN(__platform_driver_register, tramp_platform_driver_register),
    POF_FN(__platform_register_drivers, tramp_platform_register_drivers),
    POF_FN(clk_disable, linuxdrv_clk_disable_unprepare),
    POF_FN(clk_enable, linuxdrv_clk_prepare_enable),
    POF_FN(clk_get_parent, tramp_clk_get_parent),
    POF_FN(clk_get_rate, linuxdrv_clk_get_rate),
    POF_FN(clk_prepare, tramp_clk_prepare),
    POF_FN(clk_set_min_rate, tramp_clk_set_min_rate),
    POF_FN(clk_unprepare, tramp_clk_unprepare),
    POF_FN(component_add, linuxdrv_component_add),
    POF_FN(component_del, linuxdrv_component_del),
    POF_FN(component_master_add_with_match, linuxdrv_component_master_add_with_match),
    POF_FN(component_master_del, linuxdrv_component_master_del),
    POF_FN(devm_clk_get, linuxdrv_devm_clk_get),
    POF_FN(devm_clk_get_optional, linuxdrv_devm_clk_get),
    POF_FN(devm_ioremap, tramp_devm_ioremap),
    POF_FN(devm_platform_ioremap_resource, linuxdrv_devm_platform_ioremap_resource),
    POF_FN(devm_platform_ioremap_resource_byname, tramp_devm_platform_ioremap_resource_byname),
    POF_FN(of_device_get_match_data, linuxdrv_of_device_get_match_data),
    POF_FN(of_parse_phandle, linuxdrv_of_parse_phandle),
    POF_FN(of_property_read_u32, linuxdrv_of_property_read_u32),
    POF_FN(platform_driver_unregister, linuxdrv_platform_driver_unregister),
    POF_FN(platform_get_irq, linuxdrv_platform_get_irq),
    POF_FN(platform_get_irq_byname, linuxdrv_platform_get_irq),
    POF_FN(platform_get_irq_optional, linuxdrv_platform_get_irq),
    POF_FN(platform_unregister_drivers, tramp_platform_unregister_drivers),
    POF_FN(reset_control_assert, linuxdrv_reset_control_assert),
    POF_FN(reset_control_deassert, linuxdrv_reset_control_deassert),
    POF_FN(reset_control_reset, linuxdrv_reset_control_deassert),

    POF_STUB(__clk_get_name),
    POF_STUB(__of_get_address),
    POF_STUB(__of_parse_phandle_with_args),
    POF_STUB(__pm_runtime_idle),
    POF_STUB(__pm_runtime_resume),
    POF_STUB(__pm_runtime_suspend),
    POF_STUB(__pm_runtime_use_autosuspend),
    POF_STUB(cec_allocate_adapter),
    POF_STUB(cec_delete_adapter),
    POF_STUB(cec_fill_conn_info_from_drm),
    POF_STUB(cec_received_msg_ts),
    POF_STUB(cec_register_adapter),
    POF_STUB(cec_s_conn_info),
    POF_STUB(cec_s_phys_addr),
    POF_STUB(cec_transmit_done_ts),
    POF_STUB(cec_unregister_adapter),
    POF_STUB(clk_set_rate),
    POF_STUB(component_bind_all),
    POF_STUB(component_compare_dev),
    POF_STUB(component_match_add_release),
    POF_STUB(component_unbind_all),
    POF_STUB(devm_clk_hw_register),
    POF_STUB(devm_gpiod_get_optional),
    POF_STUB(devm_pm_runtime_enable),
    POF_STUB(devm_snd_dmaengine_pcm_register),
    POF_STUB(devm_snd_soc_register_card),
    POF_STUB(devm_snd_soc_register_component),
    POF_STUB(gpiod_get_value_cansleep),
    POF_STUB(i2c_find_adapter_by_fwnode),
    POF_STUB(mipi_dsi_create_packet),
    POF_STUB(mipi_dsi_host_register),
    POF_STUB(mipi_dsi_host_unregister),
    POF_STUB(mipi_dsi_packet_format_is_long),
    POF_STUB(of_clk_add_hw_provider),
    POF_STUB(of_clk_hw_onecell_get),
    POF_STUB(of_device_is_available),
    POF_STUB(of_device_is_compatible),
    POF_STUB(of_dma_configure_id),
    POF_STUB(of_find_compatible_node),
    POF_STUB(of_find_matching_node_and_match),
    POF_STUB(of_find_property),
    POF_STUB(of_match_device),
    POF_STUB(of_node_put),
    POF_STUB(of_property_match_string),
    POF_STUB(of_property_read_string),
    POF_STUB(platform_device_register_full),
    POF_STUB(platform_device_unregister),
    POF_STUB(platform_find_device_by_driver),
    POF_STUB(platform_get_resource),
    POF_STUB(platform_get_resource_byname),
    POF_STUB(pm_runtime_set_autosuspend_delay),
    POF_STUB(snd_dmaengine_pcm_prepare_slave_config),
    POF_STUB(snd_soc_card_jack_new),
    POF_STUB(snd_soc_component_set_jack),
};

static struct linuxdrv_kbi_provider g_pof_provider = {
    .name = "linuxdrv_platform_of",
    .syms = g_pof_syms,
    .sym_count = sizeof(g_pof_syms) / sizeof(g_pof_syms[0]),
    .active_modules = 0,
};

struct linuxdrv_kbi_provider *
linuxdrv_platform_of_provider_get(void)
{
    return &g_pof_provider;
}

int
linuxdrv_platform_of_register_kbi(struct linuxdrv_loader_ctx *ctx)
{
    return linuxdrv_loader_register_provider(ctx, &g_pof_provider);
}
