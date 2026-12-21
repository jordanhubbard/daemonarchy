/*
 * Daemonarchy 1.7 Linux Device Driver Loader KBI Contract (MONO-001).
 *
 * All Linux-ABI device drivers under //drivers/linux/... compile against this
 * versioned interface and pin its computed KBI digest in their Nix metadata.
 * Phase 2 expands this contract alongside the imported //kernel/core and
 * //kernel/linuxabi subsystems.
 */
#ifndef _DAEMONARCHY_LINUXDRV_KBI_H_
#define _DAEMONARCHY_LINUXDRV_KBI_H_

#include <stdint.h>

#define DAEMONARCHY_LINUXDRV_KBI_MAJOR 1
#define DAEMONARCHY_LINUXDRV_KBI_MINOR 0

struct linuxdrv_module_desc {
    const char *name;
    const char *license;
    uint32_t kbi_major;
    uint32_t kbi_minor;
    int (*init_fn)(void);
    void (*exit_fn)(void);
};

int linuxdrv_register_module(const struct linuxdrv_module_desc *desc);
void linuxdrv_unregister_module(const struct linuxdrv_module_desc *desc);

#endif /* _DAEMONARCHY_LINUXDRV_KBI_H_ */
