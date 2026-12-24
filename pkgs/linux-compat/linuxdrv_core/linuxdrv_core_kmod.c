/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Core Linux Binary Driver KBI Provider Module
 * (pkgs/linux-compat/linuxdrv_core/linuxdrv_core_kmod.c).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include <compat/linuxkpi/include/linuxdrv_core.h>

static int
linuxdrv_core_modevent(module_t mod __unused, int type, void *data __unused)
{
    int error;

    switch (type) {
    case MOD_LOAD:
        error = linuxdrv_kmod_register_provider(linuxdrv_core_provider_get());
        if (error == 0)
            printf("linuxdrv_core: registered core Linux 6.12 KBI provider (backed by linuxkpi)\n");
        return (error);

    case MOD_UNLOAD:
        error = linuxdrv_kmod_unregister_provider(linuxdrv_core_provider_get());
        if (error == 0)
            linuxdrv_core_reset_runtime();
        return (error);

    default:
        return (EOPNOTSUPP);
    }
}

static moduledata_t linuxdrv_core_moddata = {
    "linuxdrv_core",
    linuxdrv_core_modevent,
    NULL,
};

DECLARE_MODULE(linuxdrv_core, linuxdrv_core_moddata, SI_SUB_KLD, SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_core, 1);
MODULE_DEPEND(linuxdrv_core, linuxdrv_loader, 1, 1, 1);
MODULE_DEPEND(linuxdrv_core, linuxkpi, 1, 1, 1);
