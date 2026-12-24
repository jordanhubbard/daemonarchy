/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux Kernel Module Syscall Dispatch Interface
 * (compat/linux/linux_kmod_load.h).
 */
#ifndef _LINUX_KMOD_LOAD_H_
#define _LINUX_KMOD_LOAD_H_

#include <sys/types.h>

struct thread;

struct linux_kmod_backend_ops {
    int (*load_image)(struct thread *td, const void *elf_bytes, size_t elf_len,
                      const char *uargs, uint32_t flags);
    int (*unload_name)(struct thread *td, const char *name, uint32_t flags);
};

int linux_kmod_register_backend(const struct linux_kmod_backend_ops *ops);
void linux_kmod_unregister_backend(const struct linux_kmod_backend_ops *ops);

#endif /* _LINUX_KMOD_LOAD_H_ */
