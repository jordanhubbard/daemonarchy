/*
 * Daemonarchy Linux Driver KBI — Platform / Device Tree / Clock / Reset / Component Facet
 * Required for ARM SoC drivers such as Raspberry Pi 4/5 VideoCore (vc4, v3d, rp1).
 * Bridges missing Linux 6.12 headers (clk.h, reset.h, component.h, of_device.h, of_platform.h)
 * onto FreeBSD newbus/simplebus/fdt/clk/hwreset.
 */
#ifndef DAEMONARCHY_LINUXDRV_PLATFORM_OF_H
#define DAEMONARCHY_LINUXDRV_PLATFORM_OF_H

#include "linuxdrv_core.h"

#define DAEMONARCHY_LINUXDRV_PLATFORM_OF_KBI_VERSION 1

struct linuxdrv_platform_device;
struct linuxdrv_platform_driver;
struct linuxdrv_device_node;
struct linuxdrv_clk;
struct linuxdrv_reset_control;
struct linuxdrv_component_match;
struct linuxdrv_component_master_ops;
struct linuxdrv_component_ops;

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

#endif /* DAEMONARCHY_LINUXDRV_PLATFORM_OF_H */
