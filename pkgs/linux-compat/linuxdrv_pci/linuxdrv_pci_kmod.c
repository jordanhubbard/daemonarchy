/*- SPDX-License-Identifier: BSD-2-Clause */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <compat/linuxkpi/include/linuxdrv_pci.h>
static int modevent(module_t mod __unused,int type,void *arg __unused)
{
    int error;
    switch(type) {
    case MOD_LOAD:
        error=linuxdrv_pci_freebsd_init();
        if(error) return -error;
        error=linuxdrv_device_set_external_ops(linuxdrv_pci_device_ops());
        if(error) { (void)linuxdrv_pci_freebsd_fini();return -error; }
        error=linuxdrv_kmod_register_provider(linuxdrv_pci_provider_get());
        if(error) {
            (void)linuxdrv_device_set_external_ops(NULL);
            (void)linuxdrv_pci_freebsd_fini();
        }
        return error;
    case MOD_UNLOAD:
        error=linuxdrv_dma_drain_retired();if(error)return -error;
        if(linuxdrv_pci_pm_active())return EBUSY;
        error=linuxdrv_kmod_unregister_provider(linuxdrv_pci_provider_get());
        if(error) return error;
        error=linuxdrv_device_set_external_ops(NULL);
        if(error) {
            (void)linuxdrv_kmod_register_provider(linuxdrv_pci_provider_get());return -error;
        }
        linuxdrv_pci_drain_disposals();
        error=linuxdrv_pci_freebsd_fini();
        if(error) {
            (void)linuxdrv_device_set_external_ops(linuxdrv_pci_device_ops());
            (void)linuxdrv_kmod_register_provider(linuxdrv_pci_provider_get());
        }
        return error<0 ? -error : error;
    default: return EOPNOTSUPP;
    }
}
static moduledata_t data={"linuxdrv_pci",modevent,NULL};
DECLARE_MODULE(linuxdrv_pci,data,SI_SUB_KLD,SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_pci,8);
MODULE_DEPEND(linuxdrv_pci, linuxdrv_loader, 3, 3, 3);
MODULE_DEPEND(linuxdrv_pci, linuxdrv_core, 4, 4, 4);
