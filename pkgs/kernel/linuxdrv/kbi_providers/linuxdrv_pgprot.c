/*- SPDX-License-Identifier: BSD-2-Clause
 * Canonical Linux x86 4K protection encoding, independent of native PAT slots.
 * These values are an ABI representation, never native page-table entries.
 * Native mapping consumers must translate the decoded mode through native VM
 * APIs and separately validate ownership, permissions and cache aliases.
 */
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stdio.h>
#include <stdlib.h>
#endif
static const unsigned long encoded_modes[6]={0,8,16,24,152,136};
unsigned long linuxdrv_cachemode2protval(unsigned mode)
{
    if(mode>=6) {
#ifdef _KERNEL
        panic("linuxdrv: unsupported x86 page cache mode %u",mode);
#else
        fprintf(stderr,"linuxdrv: unsupported x86 page cache mode %u\n",mode);abort();
#endif
    }
    return encoded_modes[mode];
}
uint64_t linuxdrv_pgprot_writecombine(uint64_t protection)
{
    /* The Linux helper preserves existing cache bits as well as other flags. */
    return protection|encoded_modes[1];
}
unsigned linuxdrv_pgprot_cachemode(uint64_t protection)
{
    static const unsigned decoded_slots[8]={0,1,2,3,0,5,2,4};
    unsigned slot=(unsigned)((protection>>3)&3U)|(unsigned)((protection>>5)&4U);
    return decoded_slots[slot];
}
