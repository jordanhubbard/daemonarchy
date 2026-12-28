/*- SPDX-License-Identifier: BSD-2-Clause
 * Optional native interrupt barrier. A caller holds the bus_setup_intr cookie
 * registration across this sleepable operation and serializes its teardown.
 */
#ifndef _SYS_IRQ_BARRIER_H_
#define _SYS_IRQ_BARRIER_H_
#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdint.h>
#endif
#define INTR_BARRIER_MAGIC 0x49525131U
#define INTR_BARRIER_VERSION 1U
#define INTR_BARRIER_FILTER_ITHREAD 1U
struct intr_barrier_ops {
    uint32_t magic,version,size,flags;
    int (*synchronize)(void *cookie);
};
/* Schedule a retained exclusive hardware ithread without fabricating a
 * hardware interrupt/EOI or executing its callback on the control thread. */
#define INTR_REPLAY_MAGIC 0x49525031U
#define INTR_REPLAY_VERSION 1U
#define INTR_REPLAY_EXCLUSIVE_THREADED 1U
struct intr_replay_ops {
    uint32_t magic,version,size,flags;
    int (*schedule)(void *cookie);
};
#ifdef _KERNEL
extern const struct intr_replay_ops intr_replay_ops;
#endif
#ifdef _KERNEL
extern const struct intr_barrier_ops intr_barrier_ops;
#endif
#endif
