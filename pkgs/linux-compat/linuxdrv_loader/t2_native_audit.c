/*- SPDX-License-Identifier: BSD-2-Clause
 * Manual, read-only audit of the separately retained T2 Linux binary.
 * No GPL driver bytes are embedded. This never calls its initializer.
 */
#include <compat/linuxkpi/include/linuxdrv_debugfs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/namei.h>
#include <sys/proc.h>
#include <sys/uio.h>
#include <sys/vnode.h>
#include <compat/linuxkpi/include/linuxdrv_core.h>
#include <compat/linuxkpi/include/linuxdrv_pci.h>
#include <compat/linuxkpi/include/linuxdrv_alsa.h>
#include <compat/linuxkpi/include/linuxdrv_usb.h>
#include <compat/linuxkpi/include/linuxdrv_vm.h>

/* Exact retained noninitializing audit inputs. The split DMA module is
 * separately audited in userspace: its fully bound dry run needs a distinct
 * placement/instruction-profile gate, rather than this missing-import test.
 * Inputs remain external files; no initializer is executed. */
static const char *const accepted_inputs[]={
    "295a2aaf415db3359387a2919b0efee79dac90677163d854a6f7793048bb1834",
    "dc8ff9f2983c081b91ad53a53ddd990e9b28efbff08516c69212efb076c5ca12",
    "f367d7144c8e5c9ca97db1056d4f9c1b2c61feea2902127e0ed6b7cee264075f",
    "33e403e226c186ca2bd0762513dd4459e1fe9308959894767fcb02cbdee5203a",
};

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

static int
audit_input(void)
{
    struct linuxdrv_loader_ctx *ctx = NULL;
    struct linuxdrv_loaded_module *module = NULL;
    char digest[LINUXDRV_SHA256_HEX_LEN], *path;
    void *bytes = NULL;
    size_t length;
    int error, result, cleanup_error;
    unsigned i;

    path = kern_getenv("debug.linuxdrv.t2_audit_path");
    if (path == NULL)
        return ENOENT;
    error = read_input(path, &bytes, &length);
    freeenv(path);
    if (error != 0)
        return error;
    linuxdrv_sha256_hex(bytes, length, digest);
    for(i=0;i<nitems(accepted_inputs);i++)if(!strcmp(digest,accepted_inputs[i]))break;
    if (i==nitems(accepted_inputs)) {
        error = EAUTH;
        goto out;
    }
    printf("linuxdrv_t2_audit: input sha256=%s bytes=%zu\n",digest,length);
    ctx = linuxdrv_loader_ctx_create(PAGE_SHIFT);
    if (ctx == NULL) {
        error = ENOMEM;
        goto out;
    }
    error = linuxdrv_core_register_kbi(ctx);
    if (error == 0)
        error = linuxdrv_pci_register_kbi(ctx);
    if (error == 0)
        error = linuxdrv_alsa_register_kbi(ctx);
    if (error == 0)
        error = linuxdrv_usb_register_kbi(ctx);
    if (!error)
        error = linuxdrv_vm_register_kbi(ctx);
    if (error == 0)
        error = linuxdrv_debugfs_register_kbi(ctx);
    if (error == 0)
        error = linuxdrv_loader_allow_sha256(ctx, digest);
    if (error == 0) {
        result = linuxdrv_elf_load_buffer(ctx, bytes, length, "",
            LINUXDRV_LOAD_DRY_RUN, &module);
        /* Both paths return no module: a dry-run success frees its arena.
         * Neither permits a foreign initializer or substitutes for hardware. */
        if ((result != LINUXDRV_ERR_NOENT && result != LINUXDRV_OK) || module != NULL ||
            linuxdrv_loader_module_count(ctx) != 0) {
            printf("linuxdrv_t2_audit: unexpected dry-load result %d\n", result);
            error = EIO;
        } else if (result == LINUXDRV_OK) {
            printf("linuxdrv_t2_audit: PASS: pinned T2 binary completes resolved dry run; initializer not called\n");
        } else {
            printf("linuxdrv_t2_audit: PASS: pinned T2 binary reaches missing-import "
                "rejection (-2), not placement range failure; initializer not called\n");
        }
    }
out:
    cleanup_error = linuxdrv_loader_ctx_destroy(ctx);
    free(bytes, M_TEMP);
    return error != 0 ? error : (cleanup_error != 0 ? EBUSY : 0);
}

static int
audit_modevent(module_t mod __unused, int event, void *arg __unused)
{
    if (event == MOD_UNLOAD)
        return 0;
    if (event != MOD_LOAD)
        return EOPNOTSUPP;
    return audit_input();
}

static moduledata_t audit_module = { "linuxdrv_t2_audit", audit_modevent, NULL };
DECLARE_MODULE(linuxdrv_t2_audit, audit_module, SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
MODULE_VERSION(linuxdrv_t2_audit, 2);
MODULE_DEPEND(linuxdrv_t2_audit, linuxdrv_loader, 3, 3, 3);
MODULE_DEPEND(linuxdrv_t2_audit, linuxdrv_core, 4, 4, 4);
MODULE_DEPEND(linuxdrv_t2_audit, linuxdrv_pci, 8, 8, 8);
MODULE_DEPEND(linuxdrv_t2_audit, linuxdrv_alsa, 4, 4, 4);
MODULE_DEPEND(linuxdrv_t2_audit, linuxdrv_usb, 1, 1, 1);

MODULE_DEPEND(linuxdrv_t2_audit, ldrvdebugfs, 1, 1, 1);

MODULE_DEPEND(linuxdrv_t2_audit, linuxdrv_vm, 1, 1, 1);
