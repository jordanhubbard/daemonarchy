/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Platform / OpenFirmware / Clock / Component KBI Provider Module
 * (pkgs/linux-compat/linuxdrv_platform_of/linuxdrv_platform_of_kmod.c).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include <compat/linuxkpi/include/linuxdrv_platform_of.h>

static int
linuxdrv_pof_modevent(module_t mod __unused, int type, void *data __unused)
{
    int error;

    switch (type) {
    case MOD_LOAD:
        error = linuxdrv_kmod_register_provider(linuxdrv_platform_of_provider_get());
        if (error == 0)
            printf("linuxdrv_platform_of: registered platform/OF/clk/component KBI provider\n");
        return (error);

    case MOD_UNLOAD:
        error = linuxdrv_kmod_unregister_provider(linuxdrv_platform_of_provider_get());
        if (error == 0)
            linuxdrv_platform_of_reset_runtime();
        return (error);

    default:
        return (EOPNOTSUPP);
    }
}

static moduledata_t linuxdrv_pof_moddata = {
    "linuxdrv_platform_of",
    linuxdrv_pof_modevent,
    NULL,
};

DECLARE_MODULE(linuxdrv_platform_of, linuxdrv_pof_moddata, SI_SUB_KLD, SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_platform_of, 1);
MODULE_DEPEND(linuxdrv_platform_of, linuxdrv_loader, 1, 1, 1);
MODULE_DEPEND(linuxdrv_platform_of, linuxdrv_core, 1, 1, 1);
MODULE_DEPEND(linuxdrv_platform_of, linuxkpi, 1, 1, 1);
