/*- SPDX-License-Identifier: BSD-2-Clause
 * Manual no-device execution qualification of an external Linux T2 cohort.
 * Module and profile identities are pinned independently. No GPL bytes here.
 * Test only in an isolated guest with no Apple PCI device or passthrough.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/namei.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/uio.h>
#include <sys/vnode.h>
#include <dev/pci/pcivar.h>
#include <compat/linuxkpi/include/linuxdrv_core.h>
#include <compat/linuxkpi/include/linuxdrv_pci.h>
#include <compat/linuxkpi/include/linuxdrv_alsa.h>
#include <compat/linuxkpi/include/linuxdrv_usb.h>
#include <compat/linuxkpi/include/linuxdrv_debugfs.h>
#include <compat/linuxkpi/include/linuxdrv_vm.h>
#include <compat/linuxkpi/include/linuxdrv_device.h>
#include <compat/linuxkpi/include/linuxdrv_namespace.h>
#include "native_t2_stack_inputs.h"
static struct linuxdrv_loader_ctx *retained;
static unsigned passed,initialized,linked,deferred;
SYSCTL_DECL(_compat_linuxdrv);
SYSCTL_UINT(_compat_linuxdrv,OID_AUTO,t2_stack_test_passed,CTLFLAG_RD,&passed,0,"Pinned no-device Linux cohort test passed");
SYSCTL_UINT(_compat_linuxdrv,OID_AUTO,t2_stack_test_initialized,CTLFLAG_RD,&initialized,0,"Actual Linux initializers returned success");
SYSCTL_UINT(_compat_linuxdrv,OID_AUTO,t2_stack_test_deferred,CTLFLAG_RD,&deferred,0,"Expected VHCI init deferral after real no-device getter check");
SYSCTL_UINT(_compat_linuxdrv,OID_AUTO,t2_stack_test_linked,CTLFLAG_RD,&linked,0,"Pinned Linux modules relocated");
static int
read_input(const char *path, void **bytes, size_t *length)
{
    struct nameidata nd;
    struct vattr attributes;
    void *buffer = NULL;
    ssize_t residual;
    int flags = FREAD, error;

    if (path[0] != '/' || strlen(path) >= MAXPATHLEN)
        return EINVAL;
    NDINIT(&nd, LOOKUP, NOFOLLOW, UIO_SYSSPACE, path);
    error = vn_open(&nd, &flags, 0, NULL);
    if (error != 0)
        return error;
    NDFREE_PNBUF(&nd);
    error = VOP_GETATTR(nd.ni_vp, &attributes, curthread->td_ucred);
    if (error == 0 && (nd.ni_vp->v_type != VREG ||
        attributes.va_size <= 0 || attributes.va_size > 32 * 1024 * 1024))
        error = EFTYPE;
    if (error == 0) {
        buffer = malloc(attributes.va_size, M_TEMP, M_WAITOK);
        error = vn_rdwr(UIO_READ, nd.ni_vp, buffer, attributes.va_size, 0,
            UIO_SYSSPACE, IO_NODELOCKED, curthread->td_ucred, NOCRED,
            &residual, curthread);
        if (error == 0 && residual != 0)
            error = EIO;
    }
    VOP_UNLOCK(nd.ni_vp);
    (void)vn_close(nd.ni_vp, FREAD, curthread->td_ucred, curthread);
    if (error != 0) {
        free(buffer, M_TEMP);
        return error;
    }
    *bytes = buffer;
    *length = attributes.va_size;
    return 0;
}

static unsigned read16(const unsigned char *p)
{ return (unsigned)p[0]|((unsigned)p[1]<<8); }
static uint32_t read32(const unsigned char *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
/* Private test capsule: magic[8], machine:u16, sections:u16, reserved:u32,
 * original SHA256[32], then index:u16/reserved:u16/count:u32/lengths[count]. */
static int register_profile(struct linuxdrv_loader_ctx *ctx,unsigned index)
{
    struct linuxdrv_x86_section_profile sections[LINUXDRV_MAX_SECTIONS];
    char path[MAXPATHLEN],digest[65];void *bytes=NULL;unsigned char *p;
    size_t length,at=48;unsigned count,i,j;int error;
    snprintf(path,sizeof(path),"/t2-stack/%s.x86",inputs[index].name);
    error=read_input(path,&bytes,&length);if(error)return error;
    linuxdrv_sha256_hex(bytes,length,digest);
    if(strcmp(digest,inputs[index].profile_sha256)) { error=EAUTH;goto out; }
    p=bytes;
    if(length<48 || memcmp(p,"LDRVXP1\0",8) || read16(p+8)!=62 || read32(p+12)) { error=EFTYPE;goto out; }
    count=read16(p+10);if(!count || count>nitems(sections)) { error=EFTYPE;goto out; }
    for(i=0;i<32;i++) {
        static const char hex[]="0123456789abcdef";
        digest[i*2]=hex[p[16+i]>>4];digest[i*2+1]=hex[p[16+i]&15];
    }
    digest[64]=0;if(strcmp(digest,inputs[index].sha256)) { error=EAUTH;goto out; }
    memset(sections,0,sizeof(sections));
    for(i=0;i<count;i++) {
        if(at>length || length-at<8 || read16(p+at+2)) { error=EFTYPE;goto out; }
        sections[i].section=(uint16_t)read16(p+at);sections[i].instruction_count=read32(p+at+4);at+=8;
        if(!sections[i].instruction_count || sections[i].instruction_count>length-at) { error=EFTYPE;goto out; }
        for(j=0;j<i;j++)if(sections[j].section==sections[i].section) { error=EFTYPE;goto out; }
        sections[i].lengths=p+at;at+=sections[i].instruction_count;
    }
    if(at!=length) { error=EFTYPE;goto out; }
    error=linuxdrv_loader_set_x86_profile(ctx,inputs[index].sha256,sections,count);
out:
    free(bytes,M_TEMP);return error;
}
/* This exact core binary returns ERR_PTR(-EPROBE_DEFER) when global_bce is
 * NULL. Verify the real getter before accepting VHCI's matching no-device
 * deferral; other init failures remain failures. This never qualifies probing. */
static int apple_present(void);
static int verify_no_device(struct linuxdrv_loaded_module *core)
{
    struct linuxdrv_callback_ref *lease=NULL;uintptr_t fn;intptr_t value;int error;
    fn=linuxdrv_module_find_symbol(core,"t2bce_core_device_get");if(!fn)return EIO;
    error=linuxdrv_callback_acquire((const void *)fn,&lease);if(error)return error;
    value=(intptr_t)linuxdrv_call0((const void *)fn);linuxdrv_callback_release(lease);
    if(value==-517 && !apple_present())return 0;
    if(value && (uintptr_t)value<(uintptr_t)-4095)linuxdrv_put_device((const void *)value);
    return EIO;
}
static int read_leases(void)
{
    unsigned value=UINT_MAX;size_t length=sizeof(value);
    if(kernel_sysctlbyname(curthread,"machdep.mitigations.ibrs.leases",&value,&length,NULL,0,NULL,0))return -1;
    return value>INT_MAX ? -1 : (int)value;
}
static int apple_present(void)
{
    int present;bus_topo_lock();present=pci_find_device(0x106b,0x1801)!=NULL;bus_topo_unlock();return present;
}
static int cohort(int run_init)
{
    struct linuxdrv_loaded_module *modules[nitems(inputs)]={0};
    struct linuxdrv_loader_ctx *ctx;void *bytes=NULL;char path[MAXPATHLEN],digest[65];
    size_t length;unsigned i,exports=0;int error=0,cleanup,baseline=read_leases();
    unsigned memory_before=linuxdrv_memory_allocation_count(),dma_before=linuxdrv_dma_allocation_count();
    unsigned classes_before=linuxdrv_namespace_classes(),regions_before=linuxdrv_namespace_regions();
    unsigned owners_before=linuxdrv_namespace_owners(),devices_before=linuxdrv_device_count();
    passed=initialized=linked=deferred=0;
    if(vm_guest==VM_GUEST_NO || apple_present() || linuxdrv_pci_device_count() || linuxdrv_pci_driver_count() || baseline<0)return EPERM;
    ctx=linuxdrv_loader_ctx_create(PAGE_SHIFT);if(!ctx)return ENOMEM;
    error=linuxdrv_core_register_kbi(ctx);
    if(!error)error=linuxdrv_pci_register_kbi(ctx);
    if(!error)error=linuxdrv_alsa_register_kbi(ctx);
    if(!error)error=linuxdrv_usb_register_kbi(ctx);
    if(!error)error=linuxdrv_debugfs_register_kbi(ctx);
    if(!error)error=linuxdrv_vm_register_kbi(ctx);
    for(i=0;!error && i<nitems(inputs);i++) {
        snprintf(path,sizeof(path),"/t2-stack/%s.ko",inputs[i].name);
        error=read_input(path,&bytes,&length);if(error)break;
        linuxdrv_sha256_hex(bytes,length,digest);
        if(strcmp(digest,inputs[i].sha256))error=EAUTH;
        if(!error)error=linuxdrv_loader_allow_sha256(ctx,digest);
        if(!error)error=register_profile(ctx,i);
        if(!error)error=linuxdrv_elf_load_buffer(ctx,bytes,length,"",0,&modules[i]);
        free(bytes,M_TEMP);bytes=NULL;
        printf("linuxdrv_t2_stack_test: load name=%s result=%d expected_canaries=%u\n",inputs[i].name,error,inputs[i].canaries);
        if(!error && (modules[i]->sysreg_patch_count!=inputs[i].canaries || modules[i]->export_count!=inputs[i].exports || modules[i]->state!=LINUXDRV_MOD_RELOCATED || !modules[i]->init_fn || read_leases()!=baseline+(int)i+1))error=EIO;
        if(!error) { exports+=modules[i]->export_count;linked++; }
    }
    if(!error && (linked!=4 || exports!=64 || linuxdrv_loader_module_count(ctx)!=4 ||
        !modules[0]->refcount || !modules[1]->refcount ||
        linuxdrv_module_unload(modules[0])!=LINUXDRV_ERR_BUSY ||
        linuxdrv_module_unload(modules[1])!=LINUXDRV_ERR_BUSY))error=EIO;
    if(!error)printf("NATIVE_T2_REAL_FOUR_MODULE_CRC_LINK_64_EXPORTS_118_CANARIES_DEPENDENCIES_AND_IBRS_LEASES_PASS\n");
    if(!error && run_init)for(i=0;!error && i<nitems(inputs);i++) {
        if(i==3) { error=verify_no_device(modules[1]);if(error)break; }
        printf("linuxdrv_t2_stack_test: actual initializer BEGIN %s\n",inputs[i].name);
        error=linuxdrv_module_init_run(modules[i]);
        printf("linuxdrv_t2_stack_test: actual initializer END %s result=%d\n",inputs[i].name,error);
        if(i==3 && error==-517 && modules[i]->state==LINUXDRV_MOD_RELOCATED &&
            !apple_present() && !linuxdrv_pci_device_count()) {
            deferred++;error=0;
            printf("NATIVE_T2_REAL_VHCI_INIT_MATCHES_CORE_NO_DEVICE_EPROBE_DEFER_PASS\n");
        } else if(!error)initialized++;
    }
    if(!error && run_init && (initialized!=3 || deferred!=1))error=EIO;
    if(!error && (apple_present() || linuxdrv_pci_device_count() || linuxdrv_alsa_card_count() || linuxdrv_vm_mapping_count()))error=EIO;
    for(i=nitems(inputs);i;i--)if(modules[i-1]) {
        cleanup=linuxdrv_module_unload(modules[i-1]);
        if(cleanup) { if(!error)error=cleanup;break; }
        modules[i-1]=NULL;
    }
    cleanup=linuxdrv_loader_ctx_destroy(ctx);if(cleanup)retained=ctx;if(!error)error=cleanup;
    if(!error && (read_leases()!=baseline || linuxdrv_pci_device_count() || linuxdrv_pci_driver_count() ||
        linuxdrv_vm_owner_count() || linuxdrv_vm_mapping_count() || linuxdrv_debugfs_owner_count() ||
        linuxdrv_memory_allocation_count()!=memory_before || linuxdrv_dma_allocation_count()!=dma_before ||
        linuxdrv_namespace_classes()!=classes_before || linuxdrv_namespace_regions()!=regions_before ||
        linuxdrv_namespace_owners()!=owners_before || linuxdrv_device_count()!=devices_before))error=EIO;
    if(!error) {
        passed=1;
        printf("NATIVE_T2_REAL_COHORT_NO_DEVICE_%s_REVERSE_UNLOAD_AND_ZERO_OWNERS_PASS\n",run_init ? "THREE_INITIALIZERS_ONE_EXPECTED_VHCI_DEFER" : "ZERO_INITIALIZERS");
    }
    return error;
}
static int modevent(module_t mod __unused,int event,void *arg __unused)
{
    int allowed=0,run_init=0,error;
    if(event==MOD_UNLOAD) {
        if(!retained)return 0;
        error=linuxdrv_loader_ctx_destroy(retained);if(error)return EBUSY;retained=NULL;return 0;
    }
    if(event!=MOD_LOAD)return EOPNOTSUPP;
    TUNABLE_INT_FETCH("linuxdrv.t2_stack_test",&allowed);
    TUNABLE_INT_FETCH("debug.linuxdrv.t2_stack_init",&run_init);
    if(allowed!=1 || run_init<0 || run_init>1 || vm_guest==VM_GUEST_NO || apple_present())return EPERM;
    error=cohort(run_init);
    if(error)printf("linuxdrv_t2_stack_test: FAIL result=%d linked=%u initialized=%u retained=%d\n",error,linked,initialized,retained!=NULL);
    /* Preserve a failed context for explicit retry; passed remains false. */
    return retained ? 0 : error ? EIO : 0;
}
static moduledata_t moduledata={"linuxdrv_t2_stack_test",modevent,NULL};
DECLARE_MODULE(linuxdrv_t2_stack_test,moduledata,SI_SUB_DRIVERS,SI_ORDER_MIDDLE);
MODULE_VERSION(linuxdrv_t2_stack_test,1);
MODULE_DEPEND(linuxdrv_t2_stack_test,linuxdrv_loader,3,3,3);
MODULE_DEPEND(linuxdrv_t2_stack_test,linuxdrv_core,4,4,4);
MODULE_DEPEND(linuxdrv_t2_stack_test,linuxdrv_pci,8,8,8);
MODULE_DEPEND(linuxdrv_t2_stack_test,linuxdrv_alsa,4,4,4);
MODULE_DEPEND(linuxdrv_t2_stack_test,linuxdrv_usb,1,1,1);
MODULE_DEPEND(linuxdrv_t2_stack_test,ldrvdebugfs,1,1,1);
MODULE_DEPEND(linuxdrv_t2_stack_test,linuxdrv_vm,1,1,1);
