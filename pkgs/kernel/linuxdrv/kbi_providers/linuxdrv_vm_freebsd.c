/*- SPDX-License-Identifier: BSD-2-Clause
 * Manual native VMA facet. The stable pager dispatcher resides in Core so a
 * final resource callback must return before this facet can be unloaded.
 */
#include "../include/linuxdrv_vm.h"
#include "../include/linuxdrv_vm_pager.h"
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/sysctl.h>
static int native_error(int error)
{
    switch(error) {
    case 0:return 0;case -1:return EPERM;case -2:return ENOENT;case -11:return EAGAIN;
    case -12:return ENOMEM;case -16:return EBUSY;case -19:return ENODEV;
    case -22:return EINVAL;case -75:return EOVERFLOW;case -95:return EOPNOTSUPP;
    default:return EIO;
    }
}
static int release_mapping(void *cookie) { return linuxdrv_vm_mapping_put(cookie); }
static const struct linuxdrv_vm_pager_ops pager_backend={
    .version=LINUXDRV_VM_PAGER_ABI,.size=sizeof(struct linuxdrv_vm_pager_ops),.release=release_mapping,
};
int linuxdrv_vm_native_map(const void *fn,void *argument,void *device,uint64_t *offset,
    size_t length,unsigned prot,struct vm_object **out)
{
    struct linuxdrv_vm_mapping *mapping=NULL;void *cpu;size_t size;unsigned mode;int error,cleanup;
    if(!offset || !out)return EINVAL;
    *out=NULL;
    error=linuxdrv_vm_create(fn,argument,device,*offset,length,prot,&mapping);
    if(error)return native_error(error);
    error=linuxdrv_vm_mapping_info(mapping,&cpu,&size,&mode);
    if(!error) {
        error=linuxdrv_vm_pager_create(&pager_backend,mapping,cpu,size,mode,prot,out);
        if(!error) { *offset=0;return 0; } /* Pager owns the original reference. */
    } else error=native_error(error);
    cleanup=linuxdrv_vm_mapping_put(mapping);(void)cleanup;return error;
}
SYSCTL_DECL(_compat_linuxdrv);
static int counts(SYSCTL_HANDLER_ARGS)
{
    unsigned value;(void)arg1;
    value=arg2==0 ? linuxdrv_vm_mapping_count() : arg2==1 ? linuxdrv_vm_owner_count() :
        arg2==2 ? linuxdrv_vm_session_count() : linuxdrv_vm_pager_references();
    return SYSCTL_OUT(req,&value,sizeof(value));
}
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,vm_mapping_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,0,counts,"IU","Retained foreign mapping requests/objects");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,vm_owner_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,1,counts,"IU","Foreign mapping owner tombstones");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,vm_session_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,2,counts,"IU","Active foreign VMA callbacks");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,vm_pager_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,3,counts,"IU","Core native pager dispatcher references");
static int modevent(module_t module __unused,int type,void *arg __unused)
{
    int error,cleanup;
    switch(type) {
    case MOD_LOAD:
        error=linuxdrv_vm_runtime_init();if(error)return native_error(error);
        error=linuxdrv_vm_pager_register(&pager_backend);
        if(error) { (void)linuxdrv_vm_runtime_fini();return error; }
        error=linuxdrv_loader_set_unload_priority(linuxdrv_vm_provider_get(),127);
        if(error)error=native_error(error);
        else error=linuxdrv_kmod_register_provider(linuxdrv_vm_provider_get());
        if(error) {
            (void)linuxdrv_vm_pager_quiesce(&pager_backend);(void)linuxdrv_vm_pager_unregister(&pager_backend);
            (void)linuxdrv_loader_set_unload_priority(linuxdrv_vm_provider_get(),0);(void)linuxdrv_vm_runtime_fini();
        }
        return error;
    case MOD_UNLOAD:
        error=linuxdrv_vm_runtime_fini();if(error)return native_error(error);
        error=linuxdrv_vm_pager_quiesce(&pager_backend);
        if(error) { (void)linuxdrv_vm_runtime_init();return error; }
        error=linuxdrv_kmod_try_unregister_provider(linuxdrv_vm_provider_get());
        if(error) {
            (void)linuxdrv_vm_pager_resume(&pager_backend);(void)linuxdrv_vm_runtime_init();return error;
        }
        cleanup=linuxdrv_vm_pager_unregister(&pager_backend);KASSERT(!cleanup,("linuxdrv VM dispatcher unregister"));
        (void)linuxdrv_loader_set_unload_priority(linuxdrv_vm_provider_get(),0);return 0;
    default:return EOPNOTSUPP;
    }
}
static moduledata_t module_data={"linuxdrv_vm",modevent,NULL};
DECLARE_MODULE(linuxdrv_vm,module_data,SI_SUB_KLD,SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_vm,1);
MODULE_DEPEND(linuxdrv_vm,linuxdrv_loader,3,3,3);
MODULE_DEPEND(linuxdrv_vm,linuxdrv_core,4,4,4);
MODULE_DEPEND(linuxdrv_vm,linuxdrv_pci,8,8,8);
