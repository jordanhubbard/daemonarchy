/*- SPDX-License-Identifier: BSD-2-Clause
 * Compile against the retained pinned Linux headers, never as kernel code.
 */
#include <linux/fs.h>
#include <linux/debugfs.h>
#include "linuxdrv_debugfs_abi_6_12_6_x86_64.h"
#define SZ(n,t) _Static_assert(sizeof(struct t)==LDRV_FS_##n,#n)
#define OF(n,t,f) _Static_assert(__builtin_offsetof(struct t,f)==LDRV_FS_##n,#n)
SZ(FILE_SIZE,file);SZ(INODE_SIZE,inode);SZ(FOPS_SIZE,file_operations);
OF(FILE_F_MODE,file,f_mode);OF(FILE_F_OP,file,f_op);OF(FILE_PRIVATE_DATA,file,private_data);
OF(FILE_F_INODE,file,f_inode);OF(FILE_F_POS,file,f_pos);OF(INODE_I_PRIVATE,inode,i_private);OF(INODE_I_SIZE,inode,i_size);
OF(FOPS_OWNER,file_operations,owner);OF(FOPS_FOP_FLAGS,file_operations,fop_flags);
OF(FOPS_LLSEEK,file_operations,llseek);OF(FOPS_READ,file_operations,read);OF(FOPS_WRITE,file_operations,write);
OF(FOPS_OPEN,file_operations,open);OF(FOPS_RELEASE,file_operations,release);
_Static_assert(FOP_UNSIGNED_OFFSET==LDRV_FS_FOP_UNSIGNED_OFFSET,"unsigned file offsets");
_Static_assert(FMODE_READ==LDRV_FS_FMODE_READ && FMODE_LSEEK==LDRV_FS_FMODE_LSEEK && FMODE_PREAD==LDRV_FS_FMODE_PREAD,"file mode");
_Static_assert(SEEK_SET==0 && SEEK_CUR==1 && SEEK_END==2 && SEEK_DATA==3 && SEEK_HOLE==4,"seek commands");
_Static_assert(__builtin_types_compatible_p(typeof(&simple_open),int (*)(struct inode *,struct file *)),"simple_open ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&default_llseek),loff_t (*)(struct file *,loff_t,int)),"default_llseek ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&debugfs_create_dir),struct dentry *(*)(const char *,struct dentry *)),"debugfs_create_dir ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&debugfs_create_file),struct dentry *(*)(const char *,umode_t,struct dentry *,void *,const struct file_operations *)),"debugfs_create_file ABI");
_Static_assert(__builtin_types_compatible_p(typeof(&debugfs_remove),void (*)(struct dentry *)),"debugfs_remove ABI");
