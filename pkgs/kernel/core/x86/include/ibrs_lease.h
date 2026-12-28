/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef _X86_IBRS_LEASE_H_
#define _X86_IBRS_LEASE_H_
#include <sys/types.h>
/* Optional, versioned kernel interface for code requiring Intel kernel IBRS.
 * acquire is sleepable, requires operator-enabled IBRS, and establishes entry
 * state on every CPU. A held lease prevents either sysctl alias disabling it.
 * The kernel owns this immutable table for its complete lifetime.
 */
#define X86_IBRS_LEASE_VERSION 1U
#define X86_IBRS_LEASE_MAGIC 0x49425253U
struct x86_ibrs_lease_ops {
    uint32_t magic,version,size,reserved;
    int (*acquire)(void);
    void (*release)(void);
};
extern const struct x86_ibrs_lease_ops x86_ibrs_lease_ops;
#endif
