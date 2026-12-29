/*- SPDX-License-Identifier: BSD-2-Clause
 * Unslewed uptime accumulator and optional, immutable kernel interface.
 * The timehands owner serializes updates and counter selection. Its generation
 * protocol protects snapshots. Pause/rebase discards suspended counter ticks.
 */
#ifndef _SYS_RAWCLOCK_H_
#define _SYS_RAWCLOCK_H_
#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdint.h>
#endif
struct tc_raw_state {
    uint64_t sec,frac,scale,frequency;
    uint32_t count,mask,paused,reserved;
};
static __inline void tc_raw_add_frac(struct tc_raw_state *s,uint64_t value)
{
    uint64_t old=s->frac;s->frac+=value;s->sec+=s->frac<old;
}
static __inline void tc_raw_advance(struct tc_raw_state *s,uint32_t count)
{
    uint64_t high,low;uint32_t delta=(count-s->count)&s->mask;
    if(!s->paused) {
        high=(s->scale>>32)*delta;
        low=(s->scale&0xffffffffULL)*delta;
        s->sec+=high>>32;
        tc_raw_add_frac(s,high<<32);tc_raw_add_frac(s,low);
    }
    s->count=count&s->mask;
}
static __inline int tc_raw_select(struct tc_raw_state *s,uint32_t count,
    uint32_t mask,uint64_t frequency)
{
    if(!frequency)return -1;
    s->count=count&mask;s->mask=mask;s->frequency=frequency;
    s->scale=~(uint64_t)0/frequency;
    return 0;
}
static __inline uint64_t tc_raw_ns(const struct tc_raw_state *s)
{
    const uint64_t maximum=0x7fffffffffffffffULL;
    uint64_t n;
    if(s->sec>maximum/1000000000ULL)return maximum;
    n=s->sec*1000000000ULL+(((s->frac>>32)*1000000000ULL)>>32);
    return n>maximum ? maximum : n;
}
struct tc_rawclock_sample {
    uint64_t raw_ns,uptime_ns,counter_hz;
    uint32_t paused,reserved;
};
#define TC_RAWCLOCK_MAGIC 0x52415731U
#define TC_RAWCLOCK_VERSION 1U
#define TC_RAWCLOCK_THREAD_IRQ 1U
struct tc_rawclock_ops {
    uint32_t magic,version,size,flags;
    uint64_t (*read_ns)(void);
    void (*sample)(struct tc_rawclock_sample *);
};
#ifdef _KERNEL
extern const struct tc_rawclock_ops tc_rawclock_ops;
/* Power-transition hooks; not a general timecounter pause API. Thread/IRQ
 * readers retry across transitions. NMI readers are outside this interface.
 */
void tc_rawclock_suspend(void);
void tc_rawclock_resume(void);
#endif
#endif
