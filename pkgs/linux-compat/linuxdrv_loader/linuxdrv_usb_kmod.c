/*- SPDX-License-Identifier: BSD-2-Clause */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <compat/linuxkpi/include/linuxdrv_usb.h>
static int modevent(module_t mod __unused,int type,void *arg __unused)
{
    struct linuxdrv_kbi_provider *p=linuxdrv_usb_provider_get();
    int error;
    switch(type) {
    case MOD_LOAD:
        error=linuxdrv_loader_set_unload_priority(p,100);
        if(error)return -error;
        error=linuxdrv_usb_freebsd_init();
        if(!error) {
            error=linuxdrv_kmod_register_provider(p);
            if(error)(void)linuxdrv_usb_freebsd_fini();
        }
        if(error)(void)linuxdrv_loader_set_unload_priority(p,0);
        return error<0 ? -error : error;
    case MOD_UNLOAD:
        error=linuxdrv_kmod_unregister_provider(p);if(error)return error;
        error=linuxdrv_usb_freebsd_fini();
        if(error) { (void)linuxdrv_kmod_register_provider(p);return -error; }
        error=linuxdrv_loader_set_unload_priority(p,0);
        KASSERT(!error,("linuxdrv USB unload priority retained: %d",error));
        return 0;
    default:return EOPNOTSUPP;
    }
}
static moduledata_t data={"linuxdrv_usb",modevent,NULL};
DECLARE_MODULE(linuxdrv_usb,data,SI_SUB_KLD,SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_usb,1);
MODULE_DEPEND(linuxdrv_usb,linuxdrv_loader,3,3,3);
MODULE_DEPEND(linuxdrv_usb,linuxdrv_core,4,4,4);
MODULE_DEPEND(linuxdrv_usb,linuxdrv_pci,8,8,8);
MODULE_DEPEND(linuxdrv_usb,usb,1,1,1);
