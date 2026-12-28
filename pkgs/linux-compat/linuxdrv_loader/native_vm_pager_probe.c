/*- SPDX-License-Identifier: BSD-2-Clause
 * Deterministic last-release ordering test of Core's pager dispatcher.
 * Run before the VM facet is loaded. No Linux module or physical device used.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/malloc.h>
#include <vm/vm.h>
#include <vm/vm_object.h>
#include <compat/linuxkpi/include/linuxdrv_vm_pager.h>
static unsigned resources,observed,registered;
static const struct linuxdrv_vm_pager_ops ops;
static int release_cookie(void *cookie)
{
    KASSERT(cookie==&resources && resources==1,("VM pager probe cookie"));
    resources=0; /* The facet's final resource is gone; its text is still active. */
    if(linuxdrv_vm_pager_references()==1 && linuxdrv_vm_pager_quiesce(&ops)==EBUSY &&
        linuxdrv_vm_pager_unregister(&ops)!=0)observed=1;
    return 0;
}
static const struct linuxdrv_vm_pager_ops ops={
    .version=LINUXDRV_VM_PAGER_ABI,.size=sizeof(struct linuxdrv_vm_pager_ops),.release=release_cookie,
};
static int modevent(module_t mod __unused,int event,void *arg __unused)
{
    vm_object_t object=NULL;void *page;int error,allowed=0;
    if(event==MOD_UNLOAD)return registered ? EBUSY : 0;
    if(event!=MOD_LOAD)return EOPNOTSUPP;
    TUNABLE_INT_FETCH("linuxdrv.vm_test",&allowed);if(allowed!=1 || vm_guest==VM_GUEST_NO)return EPERM;
    error=linuxdrv_vm_pager_register(&ops);if(error)return error;registered=1;
    page=contigmalloc(PAGE_SIZE,M_TEMP,M_WAITOK|M_ZERO,0,~0UL,PAGE_SIZE,0);
    resources=1;observed=0;
    error=linuxdrv_vm_pager_create(&ops,&resources,page,PAGE_SIZE,0,3,&object);
    if(!error)vm_object_deallocate(object);
    contigfree(page,PAGE_SIZE,M_TEMP);
    if(!error && (!observed || resources || linuxdrv_vm_pager_references()))error=EIO;
    if(linuxdrv_vm_pager_quiesce(&ops) || linuxdrv_vm_pager_unregister(&ops)) {
        /* Keep this KLD's callback mapped if any registration remains. */
        printf("linuxdrv_vm_pager_test: FAIL: retained dispatcher backend\n");return 0;
    }
    registered=0;
    if(!error)printf("NATIVE_VM_PAGER_FINAL_RESOURCE_CALLBACK_RETURN_QUIESCE_ORDER_PASS\n");
    return error;
}
static moduledata_t moduledata={"linuxdrv_vm_pager_test",modevent,NULL};
DECLARE_MODULE(linuxdrv_vm_pager_test,moduledata,SI_SUB_DRIVERS,SI_ORDER_MIDDLE);
MODULE_VERSION(linuxdrv_vm_pager_test,1);
MODULE_DEPEND(linuxdrv_vm_pager_test,linuxdrv_loader,3,3,3);
MODULE_DEPEND(linuxdrv_vm_pager_test,linuxdrv_core,4,4,4);
