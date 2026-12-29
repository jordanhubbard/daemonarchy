/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_DEBUGFS_H
#define LINUXDRV_DEBUGFS_H
#include "linuxdrv_core.h"

#define LINUXDRV_DEBUGFS_BACKEND_ABI 1U
#define LINUXDRV_DEBUGFS_MAX_DEPTH 8U
#define LINUXDRV_DEBUGFS_NAME_MAX 127U
/* A read-only, stateless simple_open/default_llseek file profile. Linux file
 * and inode images are provider-owned; native filesystem objects are separate.
 * publish failure must leave no publication or callbacks. withdraw synchronously
 * stops admission and drains callbacks, and cannot fail. Backend code/storage
 * must outlive the runtime. All mutation and file operations are sleepable.
 * Operations descriptors remain immutable through removal. Runtime init/fini
 * and provider registration are serialized by callers; shutdown admits no new
 * API users. A backend must not remove its own file from its read callback.
 */
struct linuxdrv_debugfs_backend {
    unsigned version,size;
    int (*publish)(int directory,const char *name,unsigned mode,void *parent,
        void *entry,void **publication);
    void (*withdraw)(void *publication);
};
int linuxdrv_debugfs_runtime_init(const struct linuxdrv_debugfs_backend *);
int linuxdrv_debugfs_runtime_fini(void);
unsigned linuxdrv_debugfs_entry_count(void);
unsigned linuxdrv_debugfs_owner_count(void);
unsigned linuxdrv_debugfs_file_count(void);
struct linuxdrv_kbi_provider *linuxdrv_debugfs_provider_get(void);
int linuxdrv_debugfs_register_kbi(struct linuxdrv_loader_ctx *);
void *linuxdrv_debugfs_create_dir_for(const void *site,const char *,void *);
void *linuxdrv_debugfs_create_file_for(const void *site,const char *,unsigned short,
    void *parent,void *data,const void *operations);
void *linuxdrv_debugfs_create_dir(const char *,void *);
void *linuxdrv_debugfs_create_file(const char *,unsigned short,void *,void *,const void *);
void linuxdrv_debugfs_remove(void *);
/* Native backend entry point: negative Linux errno or actual transferred bytes.
 * The user pointer belongs to the current native process. It is never treated
 * as a kernel buffer. A read retains owner code through file-view cleanup.
 */
int64_t linuxdrv_debugfs_read(void *entry,void *user,size_t,int64_t *position);
/* Transient views are valid only within the caller-held native operation.
 * close drains concurrent helper calls before releasing the byte images.
 * size is native inode metadata; ordinary debugfs_create_file has size zero.
 */
int linuxdrv_debugfs_file_open(void *entry,int64_t size,void **file,void **inode);
int linuxdrv_debugfs_file_close(void *file);
int linuxdrv_simple_open(void *inode,void *file);
int64_t linuxdrv_default_llseek(void *file,int64_t offset,int whence);
#endif
