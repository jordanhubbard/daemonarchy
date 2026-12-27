/*- SPDX-License-Identifier: BSD-2-Clause
 * Disposable guest test of actual newbus dependency ordering and removal.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/bus.h>
#include <sys/device_dependency.h>
#include <sys/sysctl.h>
#include "device_if.h"
#include "bus_if.h"
static device_t parent,children[4];
static struct device_dependency *edges[5];
static char events[128];
static unsigned used;
static int passed,fail_suspend=-1,fail_detach=-1,reenter,probe_guard;
SYSCTL_DECL(_compat_linuxdrv);
SYSCTL_INT(_compat_linuxdrv,OID_AUTO,dependency_test_passed,CTLFLAG_RD,&passed,0,"Native newbus dependency fixture passed");
static int identity(device_t dev)
{ unsigned i;for(i=0;i<4;i++)if(children[i]==dev)return (int)i;return -1; }
static void record(char phase,int id)
{ KASSERT(used+2<sizeof(events),("dependency fixture events"));events[used++]=phase;events[used++]=(char)('0'+id);events[used]=0; }
static void clear_events(void) { used=0;events[0]=0; }
static int child_attach(device_t dev)
{
    int error;
    if(!probe_guard)return 0;
    if(device_get_state(dev)!=DS_ATTACHING ||
        device_dependency_add(dev,children[3],DEVICE_DEPENDENCY_MANAGED,&edges[4]))return EIO;
    error=device_detach(children[3]);
    device_dependency_del(edges[4]);edges[4]=NULL;
    return error==EBUSY ? 0 : EIO;
}
static int child_suspend(device_t dev)
{ int id=identity(dev);record('S',id);return id>=0 && fail_suspend==id ? EIO : 0; }
static int child_resume(device_t dev) { record('R',identity(dev));return 0; }
static int child_detach(device_t dev)
{
    int id=identity(dev);struct device_dependency *refused=NULL;record('D',id);
    if(reenter && id==1) {
        if(device_detach(children[3])!=EBUSY ||
            device_dependency_add(children[1],children[3],0,&refused)!=EBUSY || refused)return EIO;
    }
    if(reenter && id==3 &&
        (device_dependency_add(children[0],children[3],0,&refused)!=EBUSY || refused))return EIO;
    return id>=0 && fail_detach==id ? EBUSY : 0;
}
static device_method_t child_methods[]={
    DEVMETHOD(device_attach,child_attach),DEVMETHOD(device_detach,child_detach),
    DEVMETHOD(device_suspend,child_suspend),DEVMETHOD(device_resume,child_resume),DEVMETHOD_END
};
static driver_t child_driver={"ldepchild",child_methods,1};
static device_method_t parent_methods[]={
    DEVMETHOD(device_attach,child_attach),DEVMETHOD(device_detach,bus_generic_detach),
    DEVMETHOD(device_suspend,bus_generic_suspend),DEVMETHOD(device_resume,bus_generic_resume),
    DEVMETHOD(bus_suspend_child,bus_generic_suspend_child),DEVMETHOD(bus_resume_child,bus_generic_resume_child),
    DEVMETHOD_END
};
static driver_t parent_driver={"ldepbus",parent_methods,1};
static int cleanup(void)
{
    unsigned i;int error;
    fail_suspend=fail_detach=-1;reenter=0;
    for(i=0;i<nitems(edges);i++) { device_dependency_del(edges[i]);edges[i]=NULL; }
    if(parent) {
        error=device_delete_child(root_bus,parent);if(error)return error;
        parent=NULL;memset(children,0,sizeof(children));
    }
    return 0;
}
static int run(void)
{
    device_t order[4],bad[4],probing;struct device_dependency *rejected=NULL;unsigned i;int error;
    if(device_dependency_version!=1)return EOPNOTSUPP;
    parent=device_add_child(root_bus,"ldepbus",-1);if(!parent)return ENOMEM;
    error=device_set_driver(parent,&parent_driver);if(error)return error;
    device_quiet(parent);error=device_attach(parent);if(error)return error;
    for(i=0;i<4;i++) {
        children[i]=device_add_child(parent,"ldepchild",-1);if(!children[i])return ENOMEM;
        error=device_set_driver(children[i],&child_driver);if(error)return error;
        device_quiet(children[i]);error=device_attach(children[i]);if(error)return error;
        order[i]=children[i];
    }
    clear_events();
    if(DEVICE_SUSPEND(parent) || DEVICE_RESUME(parent) || strcmp(events,"S3S2S1S0R0R1R2R3"))return EIO;
    /* A supplier must not disappear underneath an in-progress consumer
     * attach. This is reentry on the same topology thread, not a fake state. */
    probing=device_add_child(parent,"ldepchild",-1);if(!probing)return ENOMEM;
    error=device_set_driver(probing,&child_driver);if(error)return error;
    device_quiet(probing);probe_guard=1;error=device_attach(probing);probe_guard=0;
    if(error || device_delete_child(parent,probing))return EIO;
    if(device_dependency_add(children[0],children[2],DEVICE_DEPENDENCY_MANAGED,&edges[0]) ||
        device_dependency_add(children[1],children[2],DEVICE_DEPENDENCY_MANAGED,&edges[1]) ||
        device_dependency_add(children[2],children[3],DEVICE_DEPENDENCY_MANAGED,&edges[2]))return EIO;
    if(device_dependency_sort(parent,order,4) || order[0]!=children[3] || order[1]!=children[2] ||
        order[2]!=children[0] || order[3]!=children[1])return EIO;
    if(device_dependency_add(children[3],children[0],0,&rejected)!=EDEADLK || rejected ||
        device_dependency_add(children[0],children[0],0,&rejected)!=EINVAL || rejected ||
        device_dependency_add(children[0],parent,0,&rejected)!=EOPNOTSUPP || rejected ||
        device_dependency_add(children[0],children[3],2,&rejected)!=EINVAL || rejected)return EIO;
    /* A failed sort must preserve its input. Missing suppliers cannot be
     * silently ignored by accidentally handing in an incomplete child set. */
    bad[0]=children[0];bad[1]=children[1];bad[2]=children[2];bad[3]=children[2];
    if(device_dependency_sort(parent,bad,4)!=EINVAL || bad[3]!=children[2])return EIO;
    memcpy(bad,children,sizeof(bad));
    if(device_dependency_sort(parent,bad,3)!=EDEADLK || memcmp(bad,children,sizeof(bad)))return EIO;
    if(device_dependency_add(children[0],children[2],0,&edges[3]))return EIO;
    device_dependency_del(edges[3]);edges[3]=NULL;
    clear_events();
    if(DEVICE_SUSPEND(parent) || DEVICE_RESUME(parent) || strcmp(events,"S1S0S2S3R3R2R0R1"))return EIO;
    clear_events();fail_suspend=2;
    if(DEVICE_SUSPEND(parent)!=EIO || strcmp(events,"S1S0S2R0R1"))return EIO;
    for(i=0;i<4;i++)if(device_is_suspended(children[i]))return EIO;
    fail_suspend=-1;clear_events();fail_detach=1;reenter=1;
    if(device_detach(children[3])!=EBUSY || strcmp(events,"D1"))return EIO;
    for(i=0;i<4;i++)if(!device_is_attached(children[i]))return EIO;
    fail_detach=-1;clear_events();
    if(device_detach(children[3]) || strcmp(events,"D1D0D2D3"))return EIO;
    for(i=0;i<4;i++)if(device_is_attached(children[i]))return EIO;
    /* Endpoint deletion invalidates edges but their owner can still drop
     * the original handle. No freed device_t is subsequently inspected. */
    if(device_delete_child(parent,children[0]))return EIO;
    children[0]=NULL;
    device_dependency_del(edges[0]);edges[0]=NULL;
    if(device_dependency_sort(parent,&children[1],3))return EIO;
    return 0;
}
static int modevent(module_t mod __unused,int type,void *arg __unused)
{
    int error,ret;
    if(type!=MOD_LOAD && type!=MOD_UNLOAD)return EOPNOTSUPP;
    bus_topo_lock();
    error=type==MOD_LOAD ? run() : 0;
    ret=cleanup();if(!error)error=ret;
    bus_topo_unlock();
    if(error)printf("linuxdrv_dependency_test: error=%d events=%s\n",error,events);
    else if(type==MOD_LOAD) {
        passed=1;printf("NATIVE_NEWBUS_DEPENDENCY_ORDER_CYCLE_ROLLBACK_MANAGED_DETACH_AND_TOMBSTONE_PASS\n");
    }
    /* Keep the KLD resident if a failed cleanup still owns native drivers. */
    return type==MOD_LOAD && parent ? 0 : error;
}
static moduledata_t data={"linuxdrv_dependency_test",modevent,NULL};
DECLARE_MODULE(linuxdrv_dependency_test,data,SI_SUB_KLD,SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_dependency_test,1);
MODULE_DEPEND(linuxdrv_dependency_test,linuxdrv_core,3, 3, 3);
MODULE_DEPEND(linuxdrv_dependency_test,linuxdrv_loader,3,3,3);
