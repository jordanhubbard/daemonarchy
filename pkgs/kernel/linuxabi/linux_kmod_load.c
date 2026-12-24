/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux init_module(2) / finit_module(2) / delete_module(2)
 * syscall entrypoints (compat/linux/linux_kmod_load.c).
 *
 * Enforces PRIV_KLD_LOAD (CAP_SYS_MODULE equivalent), rejects compat32 callers,
 * reads the .ko ELF64 payload from user memory or an open vnode, and dispatches
 * to the registered //pkgs/kernel/linuxdrv/loader backend (linuxdrv_loader.ko).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/capsicum.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/priv.h>
#include <sys/proc.h>
#include <sys/stat.h>
#include <sys/sx.h>
#include <sys/sysent.h>
#include <sys/uio.h>
#include <sys/vnode.h>

#include <machine/../linux/linux.h>
#include <machine/../linux/linux_proto.h>
#include <compat/linux/linux_kmod_load.h>
#include <compat/linux/linux_util.h>

#define LINUX_KMOD_MAX_IMAGE_BYTES (32UL * 1024UL * 1024UL)
#define LINUX_KMOD_MAX_ARGS_LEN    1024U
#define LINUX_KMOD_MAX_NAME_LEN    64U

static struct sx linux_kmod_backend_sx;
SX_SYSINIT(linux_kmod_backend_sx, &linux_kmod_backend_sx, "linuxdrv_backend");

static const struct linux_kmod_backend_ops *linux_kmod_ops;

int
linux_kmod_register_backend(const struct linux_kmod_backend_ops *ops)
{
    if (ops == NULL || ops->load_image == NULL || ops->unload_name == NULL)
        return (EINVAL);
    sx_xlock(&linux_kmod_backend_sx);
    if (linux_kmod_ops != NULL) {
        sx_xunlock(&linux_kmod_backend_sx);
        return (EBUSY);
    }
    linux_kmod_ops = ops;
    sx_xunlock(&linux_kmod_backend_sx);
    return (0);
}

void
linux_kmod_unregister_backend(const struct linux_kmod_backend_ops *ops)
{
    sx_xlock(&linux_kmod_backend_sx);
    if (linux_kmod_ops == ops)
        linux_kmod_ops = NULL;
    sx_xunlock(&linux_kmod_backend_sx);
}

static int
linux_copyin_mod_args(const char *uargs, char *kargs, size_t kargs_sz)
{
    size_t got = 0;

    kargs[0] = '\0';
    if (uargs == NULL)
        return (0);
    return (copyinstr(uargs, kargs, kargs_sz, &got));
}

int
linux_init_module(struct thread *td, struct linux_init_module_args *uap __unused)
{
    const void *uimage;
    size_t len;
    const char *uargs;
    char kargs[LINUX_KMOD_MAX_ARGS_LEN];
    void *kbuf;
    int error;

    if (SV_PROC_FLAG(td->td_proc, SV_ILP32))
        return (ENOSYS);
    error = priv_check(td, PRIV_KLD_LOAD);
    if (error != 0)
        return (error);

    uimage = (const void *)(uintptr_t)td->td_sa.args[0];
    len = (size_t)td->td_sa.args[1];
    uargs = (const char *)(uintptr_t)td->td_sa.args[2];

    if (uimage == NULL || len < 64U || len > LINUX_KMOD_MAX_IMAGE_BYTES)
        return (EINVAL);
    error = linux_copyin_mod_args(uargs, kargs, sizeof(kargs));
    if (error != 0)
        return (error);

    sx_slock(&linux_kmod_backend_sx);
    if (linux_kmod_ops == NULL) {
        sx_sunlock(&linux_kmod_backend_sx);
        return (ENOSYS);
    }

    kbuf = malloc(len, M_TEMP, M_WAITOK);
    error = copyin(uimage, kbuf, len);
    if (error == 0)
        error = linux_kmod_ops->load_image(td, kbuf, len, kargs, 0U);
    free(kbuf, M_TEMP);
    sx_sunlock(&linux_kmod_backend_sx);
    return (error);
}

int
linux_finit_module(struct thread *td, struct linux_finit_module_args *uap __unused)
{
    cap_rights_t rights;
    struct file *fp = NULL;
    struct stat sb;
    int fd, flags, error;
    const char *uargs;
    char kargs[LINUX_KMOD_MAX_ARGS_LEN];
    void *kbuf = NULL;
    ssize_t resid = 0;
    size_t len;

    if (SV_PROC_FLAG(td->td_proc, SV_ILP32))
        return (ENOSYS);
    error = priv_check(td, PRIV_KLD_LOAD);
    if (error != 0)
        return (error);

    fd = (int)td->td_sa.args[0];
    uargs = (const char *)(uintptr_t)td->td_sa.args[1];
    flags = (int)td->td_sa.args[2];

    if ((flags & ~(0x1 | 0x2 | 0x4)) != 0)
        return (EINVAL);
    if ((flags & 0x4) != 0) /* MODULE_INIT_COMPRESSED_FILE unsupported in-kernel */
        return (EOPNOTSUPP);

    error = linux_copyin_mod_args(uargs, kargs, sizeof(kargs));
    if (error != 0)
        return (error);

    error = fget_read(td, fd, cap_rights_init_one(&rights, CAP_READ), &fp);
    if (error != 0)
        return (error);
    if (fp->f_type != DTYPE_VNODE || fp->f_vnode == NULL) {
        fdrop(fp, td);
        return (EINVAL);
    }

    error = fo_stat(fp, &sb, td->td_ucred);
    if (error != 0) {
        fdrop(fp, td);
        return (error);
    }
    if (sb.st_size < 64 || (uintmax_t)sb.st_size > LINUX_KMOD_MAX_IMAGE_BYTES) {
        fdrop(fp, td);
        return (EINVAL);
    }
    len = (size_t)sb.st_size;

    sx_slock(&linux_kmod_backend_sx);
    if (linux_kmod_ops == NULL) {
        sx_sunlock(&linux_kmod_backend_sx);
        fdrop(fp, td);
        return (ENOSYS);
    }

    kbuf = malloc(len, M_TEMP, M_WAITOK);
    error = vn_rdwr(UIO_READ, fp->f_vnode, kbuf, (int)len, 0,
                    UIO_SYSSPACE, 0, td->td_ucred, fp->f_cred, &resid, td);
    if (error == 0 && resid != 0)
        error = EIO;
    if (error == 0)
        error = linux_kmod_ops->load_image(td, kbuf, len, kargs, (uint32_t)flags);

    free(kbuf, M_TEMP);
    sx_sunlock(&linux_kmod_backend_sx);
    fdrop(fp, td);
    return (error);
}

int
linux_delete_module(struct thread *td, struct linux_delete_module_args *uap __unused)
{
    const char *uname;
    uint32_t flags;
    char kname[LINUX_KMOD_MAX_NAME_LEN];
    size_t got = 0;
    int error;

    if (SV_PROC_FLAG(td->td_proc, SV_ILP32))
        return (ENOSYS);
    error = priv_check(td, PRIV_KLD_LOAD);
    if (error != 0)
        return (error);

    uname = (const char *)(uintptr_t)td->td_sa.args[0];
    flags = (uint32_t)td->td_sa.args[1];
    if (uname == NULL)
        return (EFAULT);
    error = copyinstr(uname, kname, sizeof(kname), &got);
    if (error != 0)
        return (error);
    if (kname[0] == '\0')
        return (EINVAL);

    sx_slock(&linux_kmod_backend_sx);
    if (linux_kmod_ops == NULL) {
        sx_sunlock(&linux_kmod_backend_sx);
        return (ENOSYS);
    }
    error = linux_kmod_ops->unload_name(td, kname, flags);
    sx_sunlock(&linux_kmod_backend_sx);
    return (error);
}
