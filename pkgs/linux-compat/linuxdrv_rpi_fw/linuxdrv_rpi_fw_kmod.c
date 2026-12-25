/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Raspberry Pi Firmware Mailbox & BCM2711 / BCM2712 Board KBI Module
 * (pkgs/linux-compat/linuxdrv_rpi_fw/linuxdrv_rpi_fw_kmod.c).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include <compat/linuxkpi/include/linuxdrv_videocore.h>

static int
linuxdrv_rpi_fw_modevent(module_t mod __unused, int type, void *data __unused)
{
    int error;

    switch (type) {
    case MOD_LOAD:
        error = linuxdrv_kmod_register_provider(linuxdrv_rpi_fw_provider_get());
        if (error == 0)
            printf("linuxdrv_rpi_fw: registered Raspberry Pi firmware mailbox KBI provider\n");
        return (error);

    case MOD_UNLOAD:
        return (linuxdrv_kmod_unregister_provider(linuxdrv_rpi_fw_provider_get()));

    default:
        return (EOPNOTSUPP);
    }
}

static moduledata_t linuxdrv_rpi_fw_moddata = {
    "linuxdrv_rpi_fw",
    linuxdrv_rpi_fw_modevent,
    NULL,
};

DECLARE_MODULE(linuxdrv_rpi_fw, linuxdrv_rpi_fw_moddata, SI_SUB_KLD, SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_rpi_fw, 1);
MODULE_DEPEND(linuxdrv_rpi_fw, linuxdrv_loader, 1, 1, 1);
MODULE_DEPEND(linuxdrv_rpi_fw, linuxdrv_core, 1, 1, 1);
MODULE_DEPEND(linuxdrv_rpi_fw, linuxdrv_platform_of, 1, 1, 1);
MODULE_DEPEND(linuxdrv_rpi_fw, linuxdrv_drm, 1, 1, 1);
