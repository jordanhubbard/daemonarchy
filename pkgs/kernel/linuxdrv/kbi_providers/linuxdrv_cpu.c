/*- SPDX-License-Identifier: BSD-2-Clause
 * Native BSP model/family prefix for the restricted boot_cpu_data family view.
 * This is not a Linux cpuinfo_x86 image. Loader admission permits only the
 * measured family-byte comparison; other field accesses are rejected.
 */
#include "../include/linuxdrv_core.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <machine/cpu.h>
#if defined(__amd64__)
#include <machine/cpufunc.h>
#include <machine/md_var.h>
#endif
#else
#include <sched.h>
#if defined(__x86_64__)
#include <cpuid.h>
#endif
#endif
unsigned char linuxdrv_boot_cpu_info[2];
static unsigned initialized;
unsigned linuxdrv_cpu_family_decode(uint32_t id)
{
    unsigned family=(id>>8)&15U;
    if(family==15)family+=(id>>20)&255U;
    return family;
}
int linuxdrv_cpu_family_init(void)
{
    unsigned state=__atomic_load_n(&initialized,__ATOMIC_ACQUIRE),empty=0;
    if(state>=2)return state==2 ? 0 : -95;
    if(__atomic_compare_exchange_n(&initialized,&empty,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
        uint32_t id=0;unsigned family;
#if defined(_KERNEL) && defined(__amd64__)
        id=cpu_id; /* Native boot processor leaf 1, not the current CPU. */
#elif !defined(_KERNEL) && defined(__x86_64__)
        unsigned b,c,d;
        if(!__get_cpuid(1,&id,&b,&c,&d))id=0;
#endif
        family=linuxdrv_cpu_family_decode(id);
#if defined(__x86_64__)
        if(!id) { __atomic_store_n(&initialized,3,__ATOMIC_RELEASE);return -95; }
#endif
        if(family>255) { __atomic_store_n(&initialized,3,__ATOMIC_RELEASE);return -95; }
        linuxdrv_boot_cpu_info[0]=(unsigned char)(((id>>4)&15U)|
            ((((id>>8)&15U)==6 || ((id>>8)&15U)==15) ? (id>>12)&240U : 0));
        linuxdrv_boot_cpu_info[1]=(unsigned char)family;
        __atomic_store_n(&initialized,2,__ATOMIC_RELEASE);return 0;
    }
    while((state=__atomic_load_n(&initialized,__ATOMIC_ACQUIRE))==1) {
#ifdef _KERNEL
        cpu_spinwait();
#else
        sched_yield();
#endif
    }
    return state==2 ? 0 : -95;
}
