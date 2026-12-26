/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Generic DRM / KMS / GEM / Scheduler KBI Provider Module
 * (pkgs/linux-compat/linuxdrv_drm/linuxdrv_drm_kmod.c).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include <compat/linuxkpi/include/linuxdrv_drm.h>

static int
linuxdrv_drm_modevent(module_t mod __unused, int type, void *data __unused)
{
    int error;

    switch (type) {
    case MOD_LOAD:
        error = linuxdrv_kmod_register_provider(linuxdrv_drm_provider_get());
        if (error == 0)
            printf("linuxdrv_drm: registered DRM/KMS/GEM/sched KBI provider (backed by linuxkpi_video)\n");
        return (error);

    case MOD_UNLOAD:
        error = linuxdrv_kmod_unregister_provider(linuxdrv_drm_provider_get());
        if (error == 0)
            linuxdrv_drm_reset_runtime();
        return (error);

    default:
        return (EOPNOTSUPP);
    }
}

static moduledata_t linuxdrv_drm_moddata = {
    "linuxdrv_drm",
    linuxdrv_drm_modevent,
    NULL,
};

DECLARE_MODULE(linuxdrv_drm, linuxdrv_drm_moddata, SI_SUB_KLD, SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_drm, 1);
MODULE_DEPEND(linuxdrv_drm, linuxdrv_loader, 3, 3, 3);
MODULE_DEPEND(linuxdrv_drm, linuxdrv_core, 1, 1, 1);
MODULE_DEPEND(linuxdrv_drm, linuxkpi, 1, 1, 1);
MODULE_DEPEND(linuxdrv_drm, linuxkpi_video, 1, 1, 1);
