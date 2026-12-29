/*- SPDX-License-Identifier: BSD-2-Clause
 * Native pseudofs publication for the measured foreign read-only file profile.
 * No LinuxKPI file/inode cast or Linux userspace filesystem is involved.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/mount.h>
#include <sys/proc.h>
#include <sys/uio.h>
#include <sys/vnode.h>
#include <sys/sysctl.h>
#include <fs/pseudofs/pseudofs.h>
#include "../include/linuxdrv_debugfs.h"

MALLOC_DEFINE(M_LDRV_PFS,"linuxdrv pseudofs","Native foreign debugfs publications");
struct publication { struct pfs_node *node;void *entry;unsigned mode; };
static struct pfs_node *root;
SYSCTL_DECL(_compat_linuxdrv);
static int counts(SYSCTL_HANDLER_ARGS)
{
    unsigned value;(void)arg1;
    value=arg2==0 ? linuxdrv_debugfs_entry_count() : arg2==1 ? linuxdrv_debugfs_owner_count() : linuxdrv_debugfs_file_count();
    return SYSCTL_OUT(req,&value,sizeof(value));
}
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,debugfs_entry_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,0,counts,"IU","Published foreign read-only filesystem entries");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,debugfs_owner_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,1,counts,"IU","Foreign filesystem cleanup owners");
SYSCTL_PROC(_compat_linuxdrv,OID_AUTO,debugfs_file_count,CTLTYPE_UINT|CTLFLAG_RD|CTLFLAG_MPSAFE,NULL,2,counts,"IU","Transient measured file images");
static int native_error(int linux_error)
{
    switch(linux_error) {
    case 0:return 0;
    case -1:return EPERM;
    case -2:return ENOENT;
    case -6:return ENXIO;
    case -11:return EAGAIN;
    case -12:return ENOMEM;
    case -14:return EFAULT;
    case -16:return EBUSY;
    case -17:return EEXIST;
    case -19:return ENODEV;
    case -22:return EINVAL;
    case -34:return ERANGE;
    case -36:return ENAMETOOLONG;
    case -38:return ENOSYS;
    case -75:return EOVERFLOW;
    case -95:return EOPNOTSUPP;
    default:return EIO;
    }
}
static int linux_error(int error)
{
    switch(error) {
    case 0:return 0;
    case ENOENT:return -2;
    case ENOMEM:return -12;
    case EBUSY:return -16;
    case EEXIST:return -17;
    case ENAMETOOLONG:return -36;
    default:return -22;
    }
}
static struct publication *data(struct pfs_node *pn)
{ return __atomic_load_n((struct publication **)&pn->pn_data,__ATOMIC_ACQUIRE); }
static int attributes(PFS_ATTR_ARGS)
{
    struct publication *h=data(pn);(void)td;(void)p;
    vap->va_uid=0;vap->va_gid=0;vap->va_mode=h ? h->mode : 0;return 0;
}
static int destroyed(PFS_DESTROY_ARGS)
{
    struct publication *h=data(pn);
    __atomic_store_n((struct publication **)&pn->pn_data,NULL,__ATOMIC_RELEASE);
    free(h,M_LDRV_PFS);return 0;
}
static int fill(PFS_FILL_ARGS)
{
    struct publication *h=data(pn);size_t original,count;int error=0;int64_t offset,result;
    (void)p;(void)sb;
    if(!h)return ENXIO;
    if(!uio || uio->uio_segflg!=UIO_USERSPACE || uio->uio_rw!=UIO_READ)return EOPNOTSUPP;
    if(td!=curthread || uio->uio_td!=curthread || uio->uio_offset<0)return EINVAL;
    original=uio->uio_resid;
    while(uio->uio_resid>0) {
        if(uio->uio_iovcnt<=0) { error=EINVAL;break; }
        if(!uio->uio_iov->iov_len) { uio->uio_iov++;uio->uio_iovcnt--;continue; }
        count=MIN(uio->uio_iov->iov_len,(size_t)uio->uio_resid);count=MIN(count,64U*1024U*1024U);
        offset=uio->uio_offset;
        result=linuxdrv_debugfs_read(h->entry,uio->uio_iov->iov_base,count,&offset);
        if(result<0) { error=native_error((int)result);break; }
        if(!result)break;
        if((uint64_t)result>count || offset<0) { error=EIO;break; }
        uio->uio_iov->iov_base=(char *)uio->uio_iov->iov_base+result;
        uio->uio_iov->iov_len-=(size_t)result;uio->uio_resid-=result;uio->uio_offset=offset;
    }
    return (size_t)uio->uio_resid!=original ? 0 : error;
}
static int publish(int directory,const char *name,unsigned mode,void *parent,void *entry,void **out)
{
    struct publication *h;struct pfs_node *parent_node=parent ? ((struct publication *)parent)->node : root;
    int error;
    *out=NULL;if(!parent_node)return -19;
    h=malloc(sizeof(*h),M_LDRV_PFS,M_WAITOK|M_ZERO);h->entry=entry;h->mode=mode;
    if(directory)error=pfs_create_dir(parent_node,&h->node,name,attributes,NULL,destroyed,PFS_NOWAIT);
    else error=pfs_create_file(parent_node,&h->node,name,fill,attributes,NULL,destroyed,PFS_RD|PFS_RAWRD|PFS_NOWAIT);
    if(error) { KASSERT(!h->node,("linuxdrv debugfs failed publication retained a node"));free(h,M_LDRV_PFS);return linux_error(error); }
    KASSERT(h->node,("linuxdrv debugfs publication missing node"));
    /* Before this release, a concurrent lookup sees mode zero and reads fail.
     * Native pseudofs retains the node across each attribute/fill callback. */
    __atomic_store_n((struct publication **)&h->node->pn_data,h,__ATOMIC_RELEASE);*out=h;return 0;
}
static void withdraw(void *cookie)
{
    struct publication *h=cookie;
    int error=pfs_destroy(h->node); /* purges vnodes, drains readers, frees h */
    KASSERT(!error,("linuxdrv debugfs native withdrawal failed: %d",error));
}
static const struct linuxdrv_debugfs_backend backend={LINUXDRV_DEBUGFS_BACKEND_ABI,sizeof(backend),publish,withdraw};
static int hierarchy_init(PFS_INIT_ARGS)
{
    struct linuxdrv_kbi_provider *provider=linuxdrv_debugfs_provider_get();int error,cleanup;
    (void)vfc;root=pi->pi_root;
    error=linuxdrv_loader_set_unload_priority(provider,120);if(error) { root=NULL;return native_error(error); }
    error=linuxdrv_debugfs_runtime_init(&backend);
    if(error) { (void)linuxdrv_loader_set_unload_priority(provider,0);root=NULL;return native_error(error); }
    error=linuxdrv_kmod_try_register_provider(provider);
    if(error) {
        cleanup=linuxdrv_debugfs_runtime_fini();
        if(cleanup)panic("linuxdrv debugfs failed-init runtime busy: %d",cleanup);
        (void)linuxdrv_loader_set_unload_priority(provider,0);root=NULL;
    }
    return error;
}
static int hierarchy_uninit(PFS_INIT_ARGS)
{ (void)pi;(void)vfc;root=NULL;return 0; }
static struct pfs_info info={.pi_name="ldrvdebugfs",.pi_init=hierarchy_init,.pi_uninit=hierarchy_uninit};
static int mount_filesystem(struct mount *mp) { return pfs_mount(&info,mp); }
static int initialize_filesystem(struct vfsconf *vfc) { return pfs_init(&info,vfc); }
static int uninitialize_filesystem(struct vfsconf *vfc)
{
    struct linuxdrv_kbi_provider *provider=linuxdrv_debugfs_provider_get();int error;
    /* vfs_unregister holds the native filesystem registry lock and refuses a
     * mounted filesystem before entering here. Refuse live foreign users before
     * pfs_uninit, which destroys the root before its pi_uninit callback. */
    if(linuxdrv_debugfs_entry_count() || linuxdrv_debugfs_owner_count() || linuxdrv_debugfs_file_count())return EBUSY;
    error=linuxdrv_kmod_try_unregister_provider(provider);if(error)return error;
    /* Successful unregister excludes live foreign users. Native consumers must
     * hold their KLD dependency, and cannot race this module's final teardown. */
    error=linuxdrv_debugfs_runtime_fini();
    if(error)panic("linuxdrv debugfs quiescence changed during unregister: %d",error);
    error=linuxdrv_loader_set_unload_priority(provider,0);
    if(error)panic("linuxdrv debugfs unload priority retained: %d",error);
    return pfs_uninit(&info,vfc);
}
static struct vfsops filesystem_ops={.vfs_cmount=pfs_cmount,.vfs_init=initialize_filesystem,
    .vfs_mount=mount_filesystem,.vfs_root=pfs_root,.vfs_statfs=pfs_statfs,.vfs_uninit=uninitialize_filesystem,.vfs_unmount=pfs_unmount};
VFS_SET(filesystem_ops,ldrvdebugfs,VFCF_SYNTHETIC);
MODULE_VERSION(ldrvdebugfs,1);
MODULE_DEPEND(ldrvdebugfs,pseudofs,1,1,1);
MODULE_DEPEND(ldrvdebugfs,linuxdrv_loader,3,3,3);
MODULE_DEPEND(ldrvdebugfs,linuxdrv_core,4,4,4);
