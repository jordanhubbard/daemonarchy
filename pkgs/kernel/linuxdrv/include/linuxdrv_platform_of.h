/*
 * Daemonarchy Linux Driver KBI — Platform / Device Tree / Clock / Reset / Component Facet
 *
 * Augments FreeBSD linuxkpi with the ARM/SoC platform_driver, OpenFirmware (of_*),
 * clk, reset_control, pm_runtime, and component master/sub-driver APIs absent
 * from base linuxkpi. Wired in _KERNEL to FreeBSD newbus (device_t), rman/bus_space,
 * and ofw_bus (FDT).
 */
#ifndef DAEMONARCHY_LINUXDRV_PLATFORM_OF_H
#define DAEMONARCHY_LINUXDRV_PLATFORM_OF_H

#include "linuxdrv_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_PLATFORM_OF_KBI_VERSION 1
#define LINUXDRV_MAX_MMIO_REGIONS 8

struct linuxdrv_platform_device;
struct linuxdrv_platform_driver;
struct linuxdrv_device_node;
struct linuxdrv_clk;
struct linuxdrv_reset_control;
struct linuxdrv_component_match;
struct linuxdrv_component_master_ops;
struct linuxdrv_component_ops;

struct linuxdrv_mmio_region {
    const char *name;
    void *vaddr;
    uint64_t phys_base;
    size_t size;
};

struct linuxdrv_platform_dev_spec {
    const char *driver_name;
    const char *compatible;
    uintptr_t match_data;
    struct linuxdrv_mmio_region regions[LINUXDRV_MAX_MMIO_REGIONS];
    uint32_t region_count;
    int irqs[4];
    uint32_t irq_count;
#ifdef _KERNEL
    void *bsd_dev; /* optional FreeBSD device_t for real newbus resource mapping */
#endif
};

struct linuxdrv_platform_dev_handle;

struct linuxdrv_platform_of_stats {
    uint32_t platform_driver_count;
    uint32_t component_driver_count;
    uint32_t component_master_count;
    uint32_t clk_enabled_count;
};

struct linuxdrv_kbi_provider *linuxdrv_platform_of_provider_get(void);
int linuxdrv_platform_of_register_kbi(struct linuxdrv_loader_ctx *ctx);
void linuxdrv_platform_of_reset_runtime(void);
void linuxdrv_platform_of_get_stats(struct linuxdrv_platform_of_stats *out);

int linuxdrv_platform_has_driver(const char *driver_name);
int linuxdrv_platform_driver_matches_compatible(const char *driver_name,
                                                const char *compatible,
                                                uintptr_t *out_match_data);
int linuxdrv_platform_probe_device(const struct linuxdrv_platform_dev_spec *spec,
                                   struct linuxdrv_platform_dev_handle **out_hdl);
void *linuxdrv_platform_handle_linux_dev(const struct linuxdrv_platform_dev_handle *hdl);
int linuxdrv_platform_remove_device(struct linuxdrv_platform_dev_handle *hdl);

int linuxdrv_platform_driver_register(struct linuxdrv_platform_driver *drv);
void linuxdrv_platform_driver_unregister(struct linuxdrv_platform_driver *drv);
void *linuxdrv_devm_platform_ioremap_resource(struct linuxdrv_platform_device *pdev,
                                              unsigned int index);
int linuxdrv_platform_get_irq(struct linuxdrv_platform_device *pdev, unsigned int num);

const void *linuxdrv_of_device_get_match_data(const struct linuxdrv_device *dev);
int linuxdrv_of_property_read_u32(const struct linuxdrv_device_node *np,
                                  const char *propname, uint32_t *out_value);
struct linuxdrv_device_node *linuxdrv_of_parse_phandle(const struct linuxdrv_device_node *np,
                                                       const char *phandle_name, int index);

struct linuxdrv_clk *linuxdrv_devm_clk_get(struct linuxdrv_device *dev, const char *id);
int linuxdrv_clk_prepare_enable(struct linuxdrv_clk *clk);
void linuxdrv_clk_disable_unprepare(struct linuxdrv_clk *clk);
unsigned long linuxdrv_clk_get_rate(struct linuxdrv_clk *clk);

struct linuxdrv_reset_control *linuxdrv_devm_reset_control_get(struct linuxdrv_device *dev,
                                                               const char *id);
int linuxdrv_reset_control_deassert(struct linuxdrv_reset_control *rstc);
int linuxdrv_reset_control_assert(struct linuxdrv_reset_control *rstc);

int linuxdrv_component_add(struct linuxdrv_device *dev, const struct linuxdrv_component_ops *ops);
void linuxdrv_component_del(struct linuxdrv_device *dev, const struct linuxdrv_component_ops *ops);
int linuxdrv_component_master_add_with_match(struct linuxdrv_device *dev,
                                             const struct linuxdrv_component_master_ops *ops,
                                             struct linuxdrv_component_match *match);
void linuxdrv_component_master_del(struct linuxdrv_device *dev,
                                   const struct linuxdrv_component_master_ops *ops);
int linuxdrv_pm_runtime_resume_and_get(struct linuxdrv_device *dev);
int linuxdrv_pm_runtime_put_autosuspend(struct linuxdrv_device *dev);

#ifdef __cplusplus
}
#endif

#endif /* DAEMONARCHY_LINUXDRV_PLATFORM_OF_H */
