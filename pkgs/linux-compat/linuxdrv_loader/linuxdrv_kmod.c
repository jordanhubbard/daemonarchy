/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 In-Kernel Linux Binary .ko Driver Loader Module
 * (pkgs/linux-compat/linuxdrv_loader/linuxdrv_kmod.c).
 *
 * Bridges compat/linux/{init_module,finit_module,delete_module} to
 * //pkgs/kernel/linuxdrv/loader and pre-registers the SHA-256 digests and
 * Linux 6.12 VideoCore (vc4.ko, v3d.ko, drm_shmem_helper.ko, drm_dma_helper.ko)
 * KBI trampolines for Raspberry Pi 4 (BCM2711) and Raspberry Pi 5 (BCM2712).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <compat/linux/linux_kmod_load.h>
#include <compat/linuxkpi/include/linuxdrv_loader.h>
#include <compat/linuxkpi/include/linuxdrv_videocore.h>

SYSCTL_NODE(_compat, OID_AUTO, linuxdrv, CTLFLAG_RW | CTLFLAG_MPSAFE, 0,
    "Daemonarchy 1.7 Linux binary .ko driver loader");

static int linuxdrv_kbi_ver = DAEMONARCHY_LINUXDRV_LOADER_KBI_VERSION;
SYSCTL_INT(_compat_linuxdrv, OID_AUTO, kbi_version, CTLFLAG_RD,
    &linuxdrv_kbi_ver, 0, "Daemonarchy Linux binary driver loader KBI version");

static int linuxdrv_allow_unsigned = 0;
SYSCTL_INT(_compat_linuxdrv, OID_AUTO, allow_unsigned, CTLFLAG_RWTUN,
    &linuxdrv_allow_unsigned, 0,
    "Allow loading unsigned / unpinned Linux .ko modules (developer mode only)");

static uint32_t linuxdrv_loaded_count = 0;
SYSCTL_UINT(_compat_linuxdrv, OID_AUTO, loaded_count, CTLFLAG_RD,
    &linuxdrv_loaded_count, 0, "Number of live loaded Linux binary .ko modules");

static struct sx linuxdrv_kmod_sx;
static struct linuxdrv_loader_ctx *linuxdrv_kmod_ctx;

static int
linuxdrv_sysctl_allow_sha256(SYSCTL_HANDLER_ARGS)
{
    char hex[LINUXDRV_SHA256_HEX_LEN];
    int error, rc;

    memset(hex, 0, sizeof(hex));
    error = sysctl_handle_string(oidp, hex, sizeof(hex), req);
    if (error != 0 || req->newptr == NULL)
        return (error);

    sx_xlock(&linuxdrv_kmod_sx);
    if (linuxdrv_kmod_ctx == NULL) {
        sx_xunlock(&linuxdrv_kmod_sx);
        return (ENXIO);
    }
    rc = linuxdrv_loader_allow_sha256(linuxdrv_kmod_ctx, hex);
    sx_xunlock(&linuxdrv_kmod_sx);
    return ((rc == LINUXDRV_OK) ? 0 : EINVAL);
}

SYSCTL_PROC(_compat_linuxdrv, OID_AUTO, allow_sha256,
    CTLTYPE_STRING | CTLFLAG_WR | CTLFLAG_MPSAFE, NULL, 0,
    linuxdrv_sysctl_allow_sha256, "A",
    "Register an additional verified Linux .ko SHA-256 hex digest");

static int
linuxdrv_err_to_bsd(int lerr)
{
    switch (lerr) {
    case LINUXDRV_OK:
        return (0);
    case LINUXDRV_ERR_PERM:
        return (EPERM);
    case LINUXDRV_ERR_NOENT:
        return (ENOENT);
    case LINUXDRV_ERR_IO:
        return (EIO);
    case LINUXDRV_ERR_NOEXEC:
        return (ENOEXEC);
    case LINUXDRV_ERR_NOMEM:
        return (ENOMEM);
    case LINUXDRV_ERR_BUSY:
        return (EBUSY);
    case LINUXDRV_ERR_EXIST:
        return (EEXIST);
    case LINUXDRV_ERR_NODEV:
        return (ENODEV);
    case LINUXDRV_ERR_RANGE:
        return (ERANGE);
    case LINUXDRV_ERR_NOSYS:
        return (ENOSYS);
    default:
        return (EINVAL);
    }
}

static int
linuxdrv_backend_load(struct thread *td __unused, const void *elf_bytes,
    size_t elf_len, const char *uargs, uint32_t flags)
{
    struct linuxdrv_loaded_module *mod = NULL;
    int rc;

    sx_xlock(&linuxdrv_kmod_sx);
    if (linuxdrv_kmod_ctx == NULL) {
        sx_xunlock(&linuxdrv_kmod_sx);
        return (ENXIO);
    }
    linuxdrv_loader_set_allow_unsigned(linuxdrv_kmod_ctx, linuxdrv_allow_unsigned);

    rc = linuxdrv_elf_load_buffer(linuxdrv_kmod_ctx, elf_bytes, elf_len,
                                  uargs, flags, &mod);
    if (rc != LINUXDRV_OK) {
        sx_xunlock(&linuxdrv_kmod_sx);
        return (linuxdrv_err_to_bsd(rc));
    }

    rc = linuxdrv_module_init_run(mod);
    if (rc != 0) {
        (void)linuxdrv_module_unload(mod);
        sx_xunlock(&linuxdrv_kmod_sx);
        return ((rc < 0) ? linuxdrv_err_to_bsd(rc) : EIO);
    }

    linuxdrv_loaded_count = linuxdrv_loader_module_count(linuxdrv_kmod_ctx);
    sx_xunlock(&linuxdrv_kmod_sx);
    return (0);
}

static int
linuxdrv_backend_unload(struct thread *td __unused, const char *name,
    uint32_t flags __unused)
{
    struct linuxdrv_loaded_module *mod;
    int rc;

    sx_xlock(&linuxdrv_kmod_sx);
    if (linuxdrv_kmod_ctx == NULL) {
        sx_xunlock(&linuxdrv_kmod_sx);
        return (ENXIO);
    }
    mod = linuxdrv_loader_find_module(linuxdrv_kmod_ctx, name);
    if (mod == NULL) {
        sx_xunlock(&linuxdrv_kmod_sx);
        return (ENOENT);
    }
    rc = linuxdrv_module_unload(mod);
    linuxdrv_loaded_count = linuxdrv_loader_module_count(linuxdrv_kmod_ctx);
    sx_xunlock(&linuxdrv_kmod_sx);
    return (linuxdrv_err_to_bsd(rc));
}

static const struct linux_kmod_backend_ops linuxdrv_backend_ops = {
    .load_image = linuxdrv_backend_load,
    .unload_name = linuxdrv_backend_unload,
};

static int
linuxdrv_modevent(module_t mod __unused, int type, void *data __unused)
{
    int error;

    switch (type) {
    case MOD_LOAD:
        sx_init(&linuxdrv_kmod_sx, "linuxdrv_kmod");
        linuxdrv_kmod_ctx = linuxdrv_loader_ctx_create(PAGE_SHIFT);
        if (linuxdrv_kmod_ctx == NULL) {
            sx_destroy(&linuxdrv_kmod_sx);
            return (ENOMEM);
        }
        if (linuxdrv_videocore_register_kbi(linuxdrv_kmod_ctx) != LINUXDRV_OK ||
            linuxdrv_videocore_allow_rpi612_digests(linuxdrv_kmod_ctx) != LINUXDRV_OK) {
            linuxdrv_loader_ctx_destroy(linuxdrv_kmod_ctx);
            linuxdrv_kmod_ctx = NULL;
            sx_destroy(&linuxdrv_kmod_sx);
            return (ENOMEM);
        }
        error = linux_kmod_register_backend(&linuxdrv_backend_ops);
        if (error != 0) {
            linuxdrv_loader_ctx_destroy(linuxdrv_kmod_ctx);
            linuxdrv_kmod_ctx = NULL;
            sx_destroy(&linuxdrv_kmod_sx);
            return (error);
        }
        printf("linuxdrv_loader: Linux 6.12 binary .ko loader active "
               "(VideoCore vc4/v3d digests pinned, page_shift=%u)\n",
               (unsigned int)PAGE_SHIFT);
        return (0);

    case MOD_UNLOAD:
        sx_xlock(&linuxdrv_kmod_sx);
        if (linuxdrv_kmod_ctx != NULL &&
            linuxdrv_loader_module_count(linuxdrv_kmod_ctx) > 0) {
            sx_xunlock(&linuxdrv_kmod_sx);
            return (EBUSY);
        }
        linux_kmod_unregister_backend(&linuxdrv_backend_ops);
        if (linuxdrv_kmod_ctx != NULL) {
            linuxdrv_loader_ctx_destroy(linuxdrv_kmod_ctx);
            linuxdrv_kmod_ctx = NULL;
        }
        linuxdrv_videocore_reset_runtime();
        linuxdrv_loaded_count = 0;
        sx_xunlock(&linuxdrv_kmod_sx);
        sx_destroy(&linuxdrv_kmod_sx);
        return (0);

    default:
        return (EOPNOTSUPP);
    }
}

static moduledata_t linuxdrv_moddata = {
    "linuxdrv_loader",
    linuxdrv_modevent,
    NULL,
};

DECLARE_MODULE(linuxdrv_loader, linuxdrv_moddata, SI_SUB_KLD, SI_ORDER_ANY);
MODULE_VERSION(linuxdrv_loader, 1);
MODULE_DEPEND(linuxdrv_loader, linux_common, 1, 1, 1);
