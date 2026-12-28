/*- SPDX-License-Identifier: BSD-2-Clause
 * Optional native unslewed uptime. No adjusted-clock fallback is valid for
 * Linux ktime_get_raw. The loader independently requires this kernel ABI.
 */
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/linker.h>
#include <sys/rawclock.h>
static const struct tc_rawclock_ops *raw_ops;
#else
#include <stdlib.h>
#endif
int linuxdrv_rawclock_init(void)
{
#ifdef _KERNEL
    const struct tc_rawclock_ops *ops=(const void *)linker_file_lookup_symbol(
        linker_kernel_file,"tc_rawclock_ops",0);
    raw_ops=NULL;
    if(ops && ops->magic==TC_RAWCLOCK_MAGIC && ops->version==TC_RAWCLOCK_VERSION &&
        ops->size==sizeof(*ops) && ops->flags==TC_RAWCLOCK_THREAD_IRQ && ops->read_ns && ops->sample)
        raw_ops=ops;
#endif
    return 0; /* Older kernels may use other Core interfaces. */
}
void linuxdrv_rawclock_fini(void)
{
#ifdef _KERNEL
    raw_ops=NULL;
#endif
}
int linuxdrv_rawclock_available(void)
{
#ifdef _KERNEL
    return raw_ops!=NULL;
#else
    return 0;
#endif
}
uint64_t linuxdrv_rawclock_read(void)
{
#ifdef _KERNEL
    if(!raw_ops)panic("linuxdrv: raw clock caller without native clock ABI");
    return raw_ops->read_ns();
#else
    abort(); /* Host projections cannot authorize native raw-clock execution. */
#endif
}
