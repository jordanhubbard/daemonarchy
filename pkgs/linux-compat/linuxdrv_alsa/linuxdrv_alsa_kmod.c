/*- SPDX-License-Identifier: BSD-2-Clause */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <compat/linuxkpi/include/linuxdrv_alsa.h>
static int modevent(module_t mod __unused,int type,void *arg __unused)
{
    int error;
    switch(type) {
    case MOD_LOAD:
        error=linuxdrv_alsa_freebsd_init();
        if(error) return -error;
        error=linuxdrv_kmod_register_provider(linuxdrv_alsa_provider_get());
        if(error) (void)linuxdrv_alsa_freebsd_fini();
        return error;
    case MOD_UNLOAD:
        error=linuxdrv_kmod_unregister_provider(linuxdrv_alsa_provider_get());
        if(error) return error;
        error=linuxdrv_alsa_freebsd_fini();
        if(error) (void)linuxdrv_kmod_register_provider(linuxdrv_alsa_provider_get());
        return error<0 ? -error : error;
    default: return EOPNOTSUPP;
    }
}
static moduledata_t data={"linuxdrv_alsa",modevent,NULL};
DECLARE_MODULE(linuxdrv_alsa,data,SI_SUB_KLD,SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_alsa,2);
MODULE_DEPEND(linuxdrv_alsa, linuxdrv_core, 1, 1, 1);
MODULE_DEPEND(linuxdrv_alsa, linuxdrv_loader, 3, 3, 3);
MODULE_DEPEND(linuxdrv_alsa, linuxdrv_pci, 2, 2, 2);
MODULE_DEPEND(linuxdrv_alsa, sound, 1, 1, 1);
