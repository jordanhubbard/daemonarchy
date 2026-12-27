/*- SPDX-License-Identifier: BSD-2-Clause
 * Explicit manual physical T2 bootstrap; no packaging or autoload.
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
static int read_leases(void)
{
    unsigned value=UINT_MAX;size_t length=sizeof(value);
    if(kernel_sysctlbyname(curthread,"machdep.mitigations.ibrs.leases",&value,&length,NULL,0,NULL,0))return -1;
    return value>INT_MAX ? -1 : (int)value;
}

/* Manual physical bootstrap, not application acceptance. Preserve the recovery
 * BE and watchdog before explicit activation. Never detach native drivers here. */
static struct linuxdrv_loader_ctx *hardware_ctx;
static struct linuxdrv_loaded_module *hardware_modules[nitems(inputs)];
static unsigned ready, linked, initialized;
static int last_error, cleanup_failed;
SYSCTL_DECL(_compat_linuxdrv);
SYSCTL_UINT(_compat_linuxdrv,OID_AUTO,t2_hardware_ready,CTLFLAG_RD,&ready,0,"Four initializers, live PCI/PCM/HCD; application acceptance still required");
SYSCTL_UINT(_compat_linuxdrv,OID_AUTO,t2_hardware_linked,CTLFLAG_RD,&linked,0,"Pinned Linux T2 modules linked");
SYSCTL_UINT(_compat_linuxdrv,OID_AUTO,t2_hardware_initialized,CTLFLAG_RD,&initialized,0,"Actual successful Linux T2 initializers");
SYSCTL_INT(_compat_linuxdrv,OID_AUTO,t2_hardware_error,CTLFLAG_RD,&last_error,0,"Bootstrap or cleanup error, zero on success");

static int physical_unowned(void)
{
    device_t core, dma, audio;
    int okay;
    if(vm_guest!=VM_GUEST_NO)return EPERM;
    bus_topo_lock();
    core=pci_find_device(0x106b,0x1801);
    dma=pci_find_device(0x106b,0x1802);
    audio=pci_find_device(0x106b,0x1803);
    okay=core && dma && audio;
    if(okay)okay=!device_is_attached(core) && !device_get_driver(core) &&
        !device_is_attached(dma) && !device_get_driver(dma) &&
        !device_is_attached(audio) && !device_get_driver(audio) &&
        pci_get_domain(core)==pci_get_domain(dma) && pci_get_domain(core)==pci_get_domain(audio) &&
        pci_get_bus(core)==pci_get_bus(dma) && pci_get_bus(core)==pci_get_bus(audio) &&
        pci_get_slot(core)==pci_get_slot(dma) && pci_get_slot(core)==pci_get_slot(audio);
    bus_topo_unlock();
    return okay ? 0 : EBUSY;
}
static int verify_core_device(void)
{
    struct linuxdrv_callback_ref *lease=NULL;
    uintptr_t fn;intptr_t value;int error;
    fn=linuxdrv_module_find_symbol(hardware_modules[1],"t2bce_core_device_get");
    if(!fn)return EIO;
    error=linuxdrv_callback_acquire((const void *)fn,&lease);if(error)return error;
    value=(intptr_t)linuxdrv_call0((const void *)fn);linuxdrv_callback_release(lease);
    if(!value || (uintptr_t)value>=(uintptr_t)-4095)return ENXIO;
    linuxdrv_put_device((const void *)value);
    return 0;
}
static int resources_empty(void)
{
    return !linuxdrv_pci_device_count() && !linuxdrv_pci_driver_count() &&
        !linuxdrv_alsa_card_count() && !linuxdrv_usb_controller_count() &&
        !linuxdrv_usb_pending_count() && !linuxdrv_vm_owner_count() &&
        !linuxdrv_vm_mapping_count() && !linuxdrv_debugfs_owner_count() &&
        !linuxdrv_memory_allocation_count() && !linuxdrv_dma_allocation_count() &&
        !linuxdrv_namespace_classes() && !linuxdrv_namespace_regions() &&
        !linuxdrv_namespace_owners() && !linuxdrv_device_count() && read_leases()==0;
}
static int stop_hardware(void)
{
    unsigned i;int error;
    ready=0;
    if(cleanup_failed)return EBUSY;
    if(!hardware_ctx)return 0;
    for(i=nitems(inputs);i;i--)if(hardware_modules[i-1]) {
        error=linuxdrv_module_unload(hardware_modules[i-1]);
        if(error) { last_error=error;return EBUSY; }
        hardware_modules[i-1]=NULL;
    }
    error=linuxdrv_loader_ctx_destroy(hardware_ctx);
    if(error) { last_error=error;return EBUSY; }
    hardware_ctx=NULL;
    if(!resources_empty()) {
        cleanup_failed=1;last_error=EIO;
        printf("linuxdrv_t2_hardware: cleanup counts differ; retain harness until recovery reboot\n");
        return EBUSY;
    }
    printf("NATIVE_T2_HARDWARE_REVERSE_UNLOAD_AND_ZERO_OWNERS_PASS\n");
    return 0;
}
static int start_hardware(void)
{
    char path[MAXPATHLEN],digest[65];void *bytes=NULL;
    size_t length;unsigned i,exports=0;int error;
    error=physical_unowned();if(error)return error;
    if(!resources_empty())return EBUSY;
    /* Pin the staged kernel file as well as all external driver inputs. The
     * operator's boot/module inventory must establish the running identity. */
    error=read_input("/boot/kernel/kernel",&bytes,&length);if(error)return error;
    linuxdrv_sha256_hex(bytes,length,digest);free(bytes,M_TEMP);bytes=NULL;
    if(strcmp(digest,"601b290dbb9e7ec3e259b5a28d9e5b19cc7149d2c3cd8962818bbdeb70716552"))return EAUTH;
    hardware_ctx=linuxdrv_loader_ctx_create(PAGE_SHIFT);if(!hardware_ctx)return ENOMEM;
    error=linuxdrv_core_register_kbi(hardware_ctx);
    if(!error)error=linuxdrv_pci_register_kbi(hardware_ctx);
    if(!error)error=linuxdrv_alsa_register_kbi(hardware_ctx);
    if(!error)error=linuxdrv_usb_register_kbi(hardware_ctx);
    if(!error)error=linuxdrv_debugfs_register_kbi(hardware_ctx);
    if(!error)error=linuxdrv_vm_register_kbi(hardware_ctx);
    for(i=0;!error && i<nitems(inputs);i++) {
        snprintf(path,sizeof(path),"/t2-stack/%s.ko",inputs[i].name);
        error=read_input(path,&bytes,&length);if(error)break;
        linuxdrv_sha256_hex(bytes,length,digest);
        if(strcmp(digest,inputs[i].sha256))error=EAUTH;
        if(!error)error=linuxdrv_loader_allow_sha256(hardware_ctx,digest);
        if(!error)error=register_profile(hardware_ctx,i);
        if(!error)error=linuxdrv_elf_load_buffer(hardware_ctx,bytes,length,"",0,&hardware_modules[i]);
        free(bytes,M_TEMP);bytes=NULL;
        printf("linuxdrv_t2_hardware: link %s result=%d\n",inputs[i].name,error);
        if(!error && (hardware_modules[i]->sysreg_patch_count!=inputs[i].canaries ||
            hardware_modules[i]->export_count!=inputs[i].exports ||
            hardware_modules[i]->state!=LINUXDRV_MOD_RELOCATED ||
            !hardware_modules[i]->init_fn || read_leases()!=(int)i+1))error=EIO;
        if(!error) { linked++;exports+=hardware_modules[i]->export_count; }
    }
    if(!error && (linked!=4 || exports!=64 || linuxdrv_loader_module_count(hardware_ctx)!=4 ||
        !hardware_modules[0]->refcount || !hardware_modules[1]->refcount ||
        linuxdrv_module_unload(hardware_modules[0])!=LINUXDRV_ERR_BUSY ||
        linuxdrv_module_unload(hardware_modules[1])!=LINUXDRV_ERR_BUSY))error=EIO;
    if(!error)error=physical_unowned();
    for(i=0;!error && i<nitems(inputs);i++) {
        printf("linuxdrv_t2_hardware: initializer BEGIN %s\n",inputs[i].name);
        error=linuxdrv_module_init_run(hardware_modules[i]);
        printf("linuxdrv_t2_hardware: initializer END %s result=%d\n",inputs[i].name,error);
        if(!error)initialized++;
        if(!error && i==1)error=verify_core_device();
    }
    if(!error && (initialized!=4 || !linuxdrv_pci_device_count() ||
        !linuxdrv_alsa_card_count() || !linuxdrv_usb_controller_count()))error=ENXIO;
    if(!error) {
        ready=1;
        printf("NATIVE_T2_HARDWARE_FOUR_INITIALIZERS_PCI_PCM_HCD_READY_APPLICATION_TESTS_PENDING\n");
    }
    return error;
}
static int hardware_modevent(module_t mod __unused,int event,void *arg __unused)
{
    int allowed=0,error;
    if(event==MOD_UNLOAD)return stop_hardware();
    if(event!=MOD_LOAD)return EOPNOTSUPP;
    TUNABLE_INT_FETCH("linuxdrv.t2_hardware_test",&allowed);
    if(allowed!=1 || vm_guest!=VM_GUEST_NO)return EPERM;
    error=start_hardware();last_error=error;
    if(error) {
        printf("linuxdrv_t2_hardware: FAIL error=%d linked=%u initialized=%u\n",error,linked,initialized);
        (void)stop_hardware();
    }
    /* Keep the KLD and its context available when resource draining is busy. */
    return hardware_ctx || cleanup_failed ? 0 : error ? EIO : 0;
}
static moduledata_t hardware_moduledata={"linuxdrv_t2_hardware",hardware_modevent,NULL};
DECLARE_MODULE(linuxdrv_t2_hardware,hardware_moduledata,SI_SUB_DRIVERS,SI_ORDER_MIDDLE);
MODULE_VERSION(linuxdrv_t2_hardware,1);
MODULE_DEPEND(linuxdrv_t2_hardware,linuxdrv_loader,3,3,3);
MODULE_DEPEND(linuxdrv_t2_hardware,linuxdrv_core,4,4,4);
MODULE_DEPEND(linuxdrv_t2_hardware,linuxdrv_pci,8,8,8);
MODULE_DEPEND(linuxdrv_t2_hardware,linuxdrv_alsa,4,4,4);
MODULE_DEPEND(linuxdrv_t2_hardware,linuxdrv_usb,1,1,1);
MODULE_DEPEND(linuxdrv_t2_hardware,ldrvdebugfs,1,1,1);
MODULE_DEPEND(linuxdrv_t2_hardware,linuxdrv_vm,1,1,1);
