/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux Binary Driver Subsystem — Core KBI Provider
 * (pkgs/kernel/linuxdrv/kbi_providers/linuxdrv_core_kbi.c).
 *
 * Augments FreeBSD sys/compat/linuxkpi (linuxkpi.ko) for zero-compilation
 * binary Linux .ko drivers:
 *   - Memory uses the checked native runtime in linuxdrv_memory.c.
 *   - In _KERNEL, RCU (linux_rcu_read_lock / unlock / synchronize_rcu), firmware
 *     (firmware_get / firmware_put) delegate to native kernel primitives.
 *   - Coherent DMA delegates to the owning bus backend in linuxdrv_dma.c.
 *   - Carries zero driver-specific or board-specific logic.
 */

#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/firmware.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/proc.h>
#include <sys/stdarg.h>
#include <sys/time.h>
#include <vm/vm.h>
#include <vm/vm_param.h>
#include <vm/pmap.h>
#if defined(__amd64__)
#include <machine/bus.h>
#include <machine/cpufunc.h>
#endif

/* Exported directly by FreeBSD's BSD-2-Clause linuxkpi.ko (linux_slab.c, linux_rcu.c). */
extern void  linux_rcu_read_lock(unsigned int type);
extern void  linux_rcu_read_unlock(unsigned int type);
extern void  linux_synchronize_rcu(unsigned int type);
#else
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif


struct linuxdrv_firmware_wrap {
    size_t size;
    const uint8_t *data;
#ifdef _KERNEL
    const struct firmware *bsd_fw;
#endif
};

#ifndef _KERNEL
static uint64_t g_monotonic_ns = 1000000ULL;
#endif

static linuxdrv_sleep_poll_hook_fn g_sleep_poll_hook;

/* Linux 6.12 global kernel data symbols referenced via ADRP / LDST / ABS64. */
static uint64_t g_lnx_system_wq;
static uint64_t g_lnx_system_unbound_wq;
static uint64_t g_lnx_cpu_online_mask[4] = { 1ULL, 0ULL, 0ULL, 0ULL };
static int64_t  g_lnx_memstart_addr = 0LL;
static uint8_t  g_lnx_arm64_use_ng_mappings = 0U;

static void *core_alloc_zero(size_t size, unsigned gfp)
{ return linuxdrv_memory_alloc(size,gfp,LINUXDRV_MEMORY_HEAP,0,NULL); }
static void core_free_ptr(const void *p)
{ linuxdrv_memory_free(p,LINUXDRV_MEMORY_ANY,0); }
void linuxdrv_core_reset_runtime(void)
{
#ifndef _KERNEL
    g_monotonic_ns=1000000ULL;
#endif
    g_sleep_poll_hook=NULL;
}

void
linuxdrv_core_set_sleep_poll_hook(linuxdrv_sleep_poll_hook_fn fn)
{
    g_sleep_poll_hook = fn;
}

uint32_t
linuxdrv_core_irq_registered_count(void)
{
    return linuxdrv_irq_callback_count();
}

/* The measured T2 profile supplies mapped MMIO addresses, not Linux's encoded
 * I/O-port cookies. Volatile accesses preserve device side effects; ordinary
 * memcpy may vectorize or merge accesses and must not be used for this ABI. */
uint32_t linuxdrv_ioread32(const volatile void *address)
{
    uint32_t value;
#if defined(_KERNEL) && defined(__amd64__)
    value = bus_space_read_4(X86_BUS_SPACE_MEM, (bus_space_handle_t)address, 0);
#else
    struct mmio_word { uint32_t value; } __attribute__((packed, may_alias));
    value = ((const volatile struct mmio_word *)address)->value;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    value = __builtin_bswap32(value);
#endif
#endif
    __asm__ __volatile__("" ::: "memory");
    return value;
}
void linuxdrv_iowrite32(uint32_t value, volatile void *address)
{
    __asm__ __volatile__("" ::: "memory");
#if defined(_KERNEL) && defined(__amd64__)
    bus_space_write_4(X86_BUS_SPACE_MEM, (bus_space_handle_t)address, 0, value);
#else
    struct mmio_word { uint32_t value; } __attribute__((packed, may_alias));
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    value = __builtin_bswap32(value);
#endif
    ((volatile struct mmio_word *)address)->value = value;
#endif
}
void linuxdrv_memcpy_fromio(void *destination, const volatile void *source, size_t count)
{
    uint8_t *to = destination;
    const volatile uint8_t *from = source;
    size_t i;
    for (i = 0; i < count; i++) to[i] = from[i];
    __asm__ __volatile__("" ::: "memory");
}
void linuxdrv_memcpy_toio(volatile void *destination, const void *source, size_t count)
{
    volatile uint8_t *to = destination;
    const uint8_t *from = source;
    size_t i;
    __asm__ __volatile__("" ::: "memory");
    for (i = 0; i < count; i++) to[i] = from[i];
}

/* ---------------- Public C KBI Facet Functions ---------------- */

void *
linuxdrv_kmalloc(size_t size, unsigned int gfp_flags)
{
    return linuxdrv_memory_alloc(size,gfp_flags,LINUXDRV_MEMORY_HEAP,0,__builtin_return_address(0));
}

void
linuxdrv_kfree(const void *ptr)
{
    linuxdrv_memory_free(ptr,LINUXDRV_MEMORY_HEAP,0);
}

void *
linuxdrv_devm_kmalloc(struct linuxdrv_device *dev, size_t size, unsigned int gfp_flags)
{
    (void)dev;
    return core_alloc_zero(size, gfp_flags);
}

int
linuxdrv_request_firmware(const struct linuxdrv_firmware **fw_out,
                          const char *name,
                          struct linuxdrv_device *dev)
{
    (void)dev;
    if (fw_out == NULL || name == NULL)
        return -22;
    *fw_out = NULL;
#ifdef _KERNEL
    {
        const struct firmware *bfw = firmware_get(name);
        struct linuxdrv_firmware_wrap *w;
        if (bfw == NULL)
            return -2;
        w = (struct linuxdrv_firmware_wrap *)core_alloc_zero(sizeof(*w), 0);
        if (w == NULL) {
            firmware_put(bfw, FIRMWARE_UNLOAD);
            return -12;
        }
        w->size = bfw->datasize;
        w->data = (const uint8_t *)bfw->data;
        w->bsd_fw = bfw;
        *fw_out = (const struct linuxdrv_firmware *)w;
        return 0;
    }
#else
    return -2;
#endif
}

void
linuxdrv_release_firmware(const struct linuxdrv_firmware *fw)
{
    const struct linuxdrv_firmware_wrap *w =
        (const struct linuxdrv_firmware_wrap *)fw;
    if (w == NULL)
        return;
#ifdef _KERNEL
    if (w->bsd_fw != NULL)
        firmware_put(w->bsd_fw, FIRMWARE_UNLOAD);
#endif
    core_free_ptr(w);
}

void
linuxdrv_rcu_read_lock(void)
{
#ifdef _KERNEL
    linux_rcu_read_lock(0U);
#endif
}

void
linuxdrv_rcu_read_unlock(void)
{
#ifdef _KERNEL
    linux_rcu_read_unlock(0U);
#endif
}

void
linuxdrv_synchronize_rcu(void)
{
#ifdef _KERNEL
    linux_synchronize_rcu(0U);
#endif
}

/* ---------------- Binary Linux 6.12 Core Trampolines ---------------- */

static int
core_noop_zero(void)
{
    return 0;
}

static void *tramp_kmalloc_noprof(size_t size,unsigned gfp)
{ return linuxdrv_memory_alloc(size,gfp,LINUXDRV_MEMORY_HEAP,0,__builtin_return_address(0)); }
static void *tramp_kmalloc_cache_noprof(void *cache,unsigned gfp,size_t size)
{ return linuxdrv_memory_cache_alloc(cache,gfp,size,__builtin_return_address(0)); }
static void *tramp_kvmalloc_node_noprof(size_t size,void *buckets,unsigned gfp,int node)
{
    if(node!=-1 || buckets)return NULL;
    return linuxdrv_memory_alloc(size,gfp,size<=4194304 ? LINUXDRV_MEMORY_HEAP : LINUXDRV_MEMORY_VIRTUAL,0,__builtin_return_address(0));
}
static void *tramp_vmalloc_noprof(unsigned long size)
{ return linuxdrv_memory_alloc(size,0xcc0,LINUXDRV_MEMORY_VIRTUAL,0,__builtin_return_address(0)); }
static void *tramp_vzalloc_noprof(unsigned long size)
{ return linuxdrv_memory_alloc(size,0xdc0,LINUXDRV_MEMORY_VIRTUAL,0,__builtin_return_address(0)); }
static unsigned long tramp_get_free_pages_noprof(unsigned gfp,unsigned order)
{
    if(order>10)return 0;
    return (unsigned long)linuxdrv_memory_alloc((size_t)4096<<order,gfp,LINUXDRV_MEMORY_PAGES,order,__builtin_return_address(0));
}
static void tramp_free_pages(unsigned long address,unsigned order)
{ linuxdrv_memory_free((void *)address,LINUXDRV_MEMORY_PAGES,order); }
static void tramp_vfree(const void *p) { linuxdrv_memory_free(p,LINUXDRV_MEMORY_VIRTUAL,0); }
static void tramp_kvfree(const void *p) { linuxdrv_memory_free(p,LINUXDRV_MEMORY_ANY,0); }

static void *
tramp_devm_kmalloc(void *dev, size_t size, unsigned int gfp)
{
    return linuxdrv_devm_kmalloc((struct linuxdrv_device *)dev, size, gfp);
}

static void *tramp_kmemdup_noprof(const void *src,size_t len,unsigned gfp)
{
    void *p;
    if(len && !src)return NULL;
    p=linuxdrv_memory_alloc(len,gfp,LINUXDRV_MEMORY_HEAP,0,__builtin_return_address(0));
    if(p && len)memcpy(p,src,len);
    return p;
}
static void *tramp_krealloc_noprof(const void *p,size_t size,unsigned gfp)
{ return linuxdrv_memory_realloc(p,size,gfp,__builtin_return_address(0)); }
static void tramp_kfree(const void *p) { linuxdrv_memory_free(p,LINUXDRV_MEMORY_HEAP,0); }

static int tramp_dma_set_mask(void *dev, uint64_t mask)
{ return linuxdrv_dma_set_mask(dev, mask, 0); }
static int tramp_dma_set_coherent_mask(void *dev, uint64_t mask)
{ return linuxdrv_dma_set_mask(dev, mask, 1); }

static uint64_t
tramp_ktime_get_adjusted(void)
{
#ifdef _KERNEL
    struct timespec ts;
    nanouptime(&ts);
    return ((uint64_t)ts.tv_sec * 1000000000ULL) + (uint64_t)ts.tv_nsec;
#else
    g_monotonic_ns += 1000ULL;
    return g_monotonic_ns;
#endif
}

void
linuxdrv_usleep_range_state(unsigned long min_us, unsigned long max_us, unsigned int state)
{
    /* Selected T2 callers request TASK_UNINTERRUPTIBLE. Other task states
     * require their own native signal/load-accounting contract. */
    int invalid=state!=2U || min_us>max_us || max_us>60000000UL;
#ifdef _KERNEL
    invalid|=cold || curthread->td_critnest || curthread->td_intr_nesting_level;
#if defined(__amd64__)
    invalid|=!(read_rflags()&0x200);
#endif
    if(invalid)panic("linuxdrv: usleep_range_state outside supported sleepable profile");
#else
    if(invalid) {
        fputs("linuxdrv: usleep_range_state outside supported sleepable profile\n",stderr);
        abort();
    }
#endif
#ifndef _KERNEL
    g_monotonic_ns += (uint64_t)min_us * 1000ULL;
#endif
    if (g_sleep_poll_hook != NULL)
        g_sleep_poll_hook(min_us);
#ifdef _KERNEL
    if(min_us) {
        sbintime_t now=sbinuptime(),duration,deadline,slack;
        /* Round the minimum up and the timer slack down. The maximum is a
         * coalescing window, not a bound on eventual scheduler latency. */
        duration=((sbintime_t)min_us*SBT_1S+999999)/1000000;
        slack=(sbintime_t)(max_us-min_us)*SBT_1S/1000000;
        if(now>INT64_MAX-duration)panic("linuxdrv: usleep_range_state deadline overflow");
        deadline=now+duration;
        do {
            (void)pause_sbt("lnxslp",deadline,slack,C_ABSOLUTE);
        } while(sbinuptime()<deadline);
    }
#endif
}

static int
tramp_devm_request_threaded_irq(void *dev, unsigned int irq, void *handler,
                                void *thread_fn, unsigned long irqflags,
                                const char *devname, void *dev_id)
{
    (void)dev; (void)irq; (void)handler; (void)thread_fn;
    (void)irqflags; (void)devname; (void)dev_id;
    /* Number-only IRQ registration is not wired to a native controller. */
    return -38;
}

static int
tramp_request_threaded_irq(unsigned int irq, void *handler, void *thread_fn,
                           unsigned long irqflags, const char *devname, void *dev_id)
{
    return tramp_devm_request_threaded_irq(NULL, irq, handler, thread_fn,
                                           irqflags, devname, dev_id);
}

static int
tramp_dev_err_probe(const void *dev, int err, const char *fmt, ...)
{
    (void)dev;
    (void)fmt;
    return err;
}

static uint32_t
tramp_sw_hweight32(uint32_t w)
{
    uint32_t c = 0;
    while (w != 0) {
        c += (w & 1U);
        w >>= 1;
    }
    return c;
}

static ssize_t
tramp_sized_strscpy(char *dst, const char *src, size_t count)
{
    size_t i;
    if (count == 0)
        return -7;
    for (i = 0; i + 1 < count && src[i] != '\0'; i++)
        dst[i] = src[i];
    dst[i] = '\0';
    return (src[i] == '\0') ? (ssize_t)i : -7;
}

static void *
tramp_memcpy_wrap(void *dst, const void *src, size_t len)
{
    return memcpy(dst, src, len);
}

static void *
tramp_memset_wrap(void *dst, int c, size_t len)
{
    return memset(dst, c, len);
}

static size_t
tramp_strlen_wrap(const char *s)
{
    return strlen(s);
}

static int
tramp_strcmp_wrap(const char *a, const char *b)
{
    return strcmp(a, b);
}

static char *
tramp_strncpy_wrap(char *dst, const char *src, size_t n)
{
    return strncpy(dst, src, n);
}

static unsigned long
tramp_copy_from_user_wrap(void *to, const void *from, unsigned long n)
{
    if (to == NULL || from == NULL || n == 0)
        return 0UL;
#ifdef _KERNEL
    if ((uintptr_t)from < (uintptr_t)VM_MAXUSER_ADDRESS)
        return (copyin(from, to, (size_t)n) == 0) ? 0UL : n;
#endif
    memcpy(to, from, (size_t)n);
    return 0UL;
}

static unsigned long
tramp_copy_to_user_wrap(void *to, const void *from, unsigned long n)
{
    if (to == NULL || from == NULL || n == 0)
        return 0UL;
#ifdef _KERNEL
    if ((uintptr_t)to < (uintptr_t)VM_MAXUSER_ADDRESS)
        return (copyout(from, to, (size_t)n) == 0) ? 0UL : n;
#endif
    memcpy(to, from, (size_t)n);
    return 0UL;
}

static void
tramp_stack_chk_fail_wrap(void)
{
#ifdef _KERNEL
    panic("linuxdrv: stack-protector check failed in binary .ko");
#else
    abort();
#endif
}

static int
tramp_request_fw_wrap(const void **fw_out, const char *name, void *dev)
{
    return linuxdrv_request_firmware((const struct linuxdrv_firmware **)fw_out,
                                     name, (struct linuxdrv_device *)dev);
}

static void
tramp_release_fw_wrap(const void *fw)
{
    linuxdrv_release_firmware((const struct linuxdrv_firmware *)fw);
}

#define CORE_FN(sym, fn)    { #sym, (uintptr_t)(const void *)&(fn), 0U, 1U, 0U, 0U, 0U }
#define CORE_STUB(sym)      { #sym, (uintptr_t)(const void *)&core_noop_zero, 0U, 1U, 0U, 0U, 0U }
#define CORE_DATA(sym, obj) { #sym, (uintptr_t)(const void *)&(obj), 0U, 0U, 0U, (uint16_t)(sizeof(obj) > 512U ? 512U : sizeof(obj)), 0U }

#define SYNC_FN(sym, fn) { #sym, (uintptr_t)(const void *)&(fn), LDRV_ABI_CRC_##sym, 1U, 0U, 0U, LINUXDRV_EM_X86_64 }

static const struct linuxdrv_symbol g_core_syms[] = {
    {"device_create",(uintptr_t)(const void *)&linuxdrv_device_create,LDRV_ABI_CRC_device_create,1,1,0,LINUXDRV_EM_X86_64},
    {"device_destroy",(uintptr_t)(const void *)&linuxdrv_device_destroy,LDRV_ABI_CRC_device_destroy,1,1,0,LINUXDRV_EM_X86_64},
    {"device_link_add",(uintptr_t)(const void *)&linuxdrv_device_link_add,LDRV_ABI_CRC_device_link_add,1,1,0,LINUXDRV_EM_X86_64},
    {"device_link_del",(uintptr_t)(const void *)&linuxdrv_device_link_del,LDRV_ABI_CRC_device_link_del,1,1,0,LINUXDRV_EM_X86_64},
    {"get_device",(uintptr_t)(const void *)&linuxdrv_get_device,LDRV_ABI_CRC_get_device,1,1,0,LINUXDRV_EM_X86_64},
    {"put_device",(uintptr_t)(const void *)&linuxdrv_put_device,LDRV_ABI_CRC_put_device,1,1,0,LINUXDRV_EM_X86_64},
    SYNC_FN(alloc_chrdev_region,linuxdrv_alloc_chrdev_region),
    SYNC_FN(unregister_chrdev_region,linuxdrv_unregister_chrdev_region),
    {"class_create",(uintptr_t)(const void *)&linuxdrv_class_create,LDRV_ABI_CRC_class_create,1,1,0,LINUXDRV_EM_X86_64},
    {"class_destroy",(uintptr_t)(const void *)&linuxdrv_class_destroy,LDRV_ABI_CRC_class_destroy,1,1,0,LINUXDRV_EM_X86_64},
    CORE_DATA(__cpu_online_mask, g_lnx_cpu_online_mask),
    CORE_DATA(arm64_use_ng_mappings, g_lnx_arm64_use_ng_mappings),
    { "jiffies", (uintptr_t)&linuxdrv_timer_jiffies, LDRV_ABI_CRC_jiffies,
      0U, 0U, sizeof(linuxdrv_timer_jiffies), LINUXDRV_EM_X86_64 },
    { "kmalloc_caches", (uintptr_t)linuxdrv_memory_caches, LDRV_ABI_CRC_kmalloc_caches, 0U, 0U, sizeof(linuxdrv_memory_caches), LINUXDRV_EM_X86_64 },
    CORE_DATA(memstart_addr, g_lnx_memstart_addr),
    { "param_ops_bool", (uintptr_t)&linuxdrv_param_ops_bool, LDRV_ABI_CRC_param_ops_bool,
      0U, 0U, sizeof(linuxdrv_param_ops_bool), LINUXDRV_EM_X86_64 },
    { "param_ops_charp", (uintptr_t)&linuxdrv_param_ops_charp, LDRV_ABI_CRC_param_ops_charp,
      0U, 0U, sizeof(linuxdrv_param_ops_charp), LINUXDRV_EM_X86_64 },
    { "param_ops_int", (uintptr_t)&linuxdrv_param_ops_int, LDRV_ABI_CRC_param_ops_int,
      0U, 0U, sizeof(linuxdrv_param_ops_int), LINUXDRV_EM_X86_64 },
    { "param_ops_ushort", (uintptr_t)&linuxdrv_param_ops_ushort, LDRV_ABI_CRC_param_ops_ushort,
      0U, 0U, sizeof(linuxdrv_param_ops_ushort), LINUXDRV_EM_X86_64 },
    { "system_unbound_wq", (uintptr_t)&g_lnx_system_unbound_wq, LDRV_ABI_CRC_system_unbound_wq,
      0U, 1U, sizeof(g_lnx_system_unbound_wq), LINUXDRV_EM_X86_64 },
    { "system_wq", (uintptr_t)&g_lnx_system_wq, LDRV_ABI_CRC_system_wq,
      0U, 0U, sizeof(g_lnx_system_wq), LINUXDRV_EM_X86_64 },
    { "alloc_workqueue", (uintptr_t)(const void *)&linuxdrv_workqueue_alloc,
      LDRV_ABI_CRC_alloc_workqueue, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    { "destroy_workqueue", (uintptr_t)(const void *)&linuxdrv_workqueue_destroy,
      LDRV_ABI_CRC_destroy_workqueue, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    { "drain_workqueue", (uintptr_t)(const void *)&linuxdrv_drain_workqueue,
      LDRV_ABI_CRC_drain_workqueue, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    { "flush_work", (uintptr_t)(const void *)&linuxdrv_flush_work,
      LDRV_ABI_CRC_flush_work, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    { "work_busy", (uintptr_t)(const void *)&linuxdrv_work_busy,
      LDRV_ABI_CRC_work_busy, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    SYNC_FN(hrtimer_init, linuxdrv_hrtimer_init),
    SYNC_FN(hrtimer_start_range_ns, linuxdrv_hrtimer_start),
    SYNC_FN(hrtimer_cancel, linuxdrv_hrtimer_cancel),
    SYNC_FN(init_srcu_struct, linuxdrv_srcu_init),
    SYNC_FN(cleanup_srcu_struct, linuxdrv_srcu_cleanup),
    SYNC_FN(__srcu_read_lock, linuxdrv_srcu_read_lock),
    SYNC_FN(__srcu_read_unlock, linuxdrv_srcu_read_unlock),
    SYNC_FN(synchronize_srcu, linuxdrv_srcu_synchronize),
    SYNC_FN(init_wait_entry, linuxdrv_wait_entry_init),
    SYNC_FN(prepare_to_wait_event, linuxdrv_wait_prepare),
    SYNC_FN(__flush_workqueue, linuxdrv_flush_workqueue),
    SYNC_FN(current_work, linuxdrv_current_work),
    SYNC_FN(cancel_work, linuxdrv_cancel_work),

    SYNC_FN(complete_all, linuxdrv_sync_complete_all),
    SYNC_FN(wait_for_completion, linuxdrv_sync_wait),
    SYNC_FN(mutex_trylock, linuxdrv_sync_mutex_trylock),
    CORE_FN(__arch_copy_from_user, tramp_copy_from_user_wrap),
    CORE_FN(__arch_copy_to_user, tramp_copy_to_user_wrap),
    SYNC_FN(__kmalloc_cache_noprof, tramp_kmalloc_cache_noprof),
    SYNC_FN(__kmalloc_noprof, tramp_kmalloc_noprof),
    SYNC_FN(__kmalloc_large_noprof, tramp_kmalloc_noprof),
    SYNC_FN(vmalloc_noprof, tramp_vmalloc_noprof),
    SYNC_FN(get_free_pages_noprof, tramp_get_free_pages_noprof),
    SYNC_FN(free_pages, tramp_free_pages),
    SYNC_FN(__kvmalloc_node_noprof, tramp_kvmalloc_node_noprof),
    CORE_FN(__memcpy_toio, tramp_memcpy_wrap),
    SYNC_FN(ioread32, linuxdrv_ioread32),
    SYNC_FN(iowrite32, linuxdrv_iowrite32),
    SYNC_FN(memcpy_fromio, linuxdrv_memcpy_fromio),
    SYNC_FN(memcpy_toio, linuxdrv_memcpy_toio),
    CORE_FN(__rcu_read_lock, linuxdrv_rcu_read_lock),
    CORE_FN(__rcu_read_unlock, linuxdrv_rcu_read_unlock),
    SYNC_FN(__stack_chk_fail, tramp_stack_chk_fail_wrap),
    SYNC_FN(__fentry__, linuxdrv_x86_fentry),
    SYNC_FN(__x86_return_thunk, linuxdrv_x86_return),
    SYNC_FN(__x86_indirect_thunk_rax, linuxdrv_x86_indirect_rax),
    SYNC_FN(__SCT__might_resched, linuxdrv_x86_might_resched),
    CORE_FN(__sw_hweight32, tramp_sw_hweight32),
    SYNC_FN(_raw_spin_lock_irqsave, linuxdrv_sync_spin_lock_irqsave),
    SYNC_FN(_raw_spin_unlock_irqrestore, linuxdrv_sync_spin_unlock_irqrestore),
    CORE_FN(dev_err_probe, tramp_dev_err_probe),
    CORE_FN(devm_kmalloc, tramp_devm_kmalloc),
    CORE_FN(devm_request_threaded_irq, tramp_devm_request_threaded_irq),
    SYNC_FN(dma_map_page_attrs, linuxdrv_dma_map_page_attrs),
    SYNC_FN(dma_unmap_page_attrs, linuxdrv_dma_unmap_page_attrs),
    SYNC_FN(dma_map_sg_attrs, linuxdrv_dma_map_sg_attrs),
    SYNC_FN(dma_unmap_sg_attrs, linuxdrv_dma_unmap_sg_attrs),
    SYNC_FN(__dma_sync_single_for_cpu, linuxdrv_dma_sync_for_cpu),
    SYNC_FN(__dma_sync_single_for_device, linuxdrv_dma_sync_for_device),
    SYNC_FN(is_vmalloc_addr, linuxdrv_is_vmalloc_addr),
    SYNC_FN(vmalloc_to_page, linuxdrv_vmalloc_to_page),
    SYNC_FN(sg_alloc_table, linuxdrv_sg_alloc_table),
    SYNC_FN(sg_alloc_table_from_pages_segment, linuxdrv_sg_alloc_table_from_pages_segment),
    SYNC_FN(sg_free_table, linuxdrv_sg_free_table),
    SYNC_FN(sg_next, linuxdrv_sg_next),
    { "page_offset_base", (uintptr_t)&linuxdrv_page_offset_base, LDRV_ABI_CRC_page_offset_base, 0U, 0U, sizeof(uint64_t), LINUXDRV_EM_X86_64 },
    { "vmemmap_base", (uintptr_t)&linuxdrv_vmemmap_base, LDRV_ABI_CRC_vmemmap_base, 0U, 0U, sizeof(uint64_t), LINUXDRV_EM_X86_64 },
    { "phys_base", (uintptr_t)&linuxdrv_phys_base, LDRV_ABI_CRC_phys_base, 0U, 0U, sizeof(uint64_t), LINUXDRV_EM_X86_64 },
    SYNC_FN(dma_alloc_attrs, linuxdrv_dma_alloc_attrs),
    SYNC_FN(dma_free_attrs, linuxdrv_dma_free_attrs),
    SYNC_FN(dma_pool_create, linuxdrv_dma_pool_create),
    SYNC_FN(dma_pool_destroy, linuxdrv_dma_pool_destroy),
    SYNC_FN(dma_pool_alloc, linuxdrv_dma_pool_alloc),
    SYNC_FN(dma_pool_free, linuxdrv_dma_pool_free),
    SYNC_FN(dma_set_coherent_mask, tramp_dma_set_coherent_mask),
    SYNC_FN(dma_set_mask, tramp_dma_set_mask),
    SYNC_FN(kfree, tramp_kfree),
    SYNC_FN(kmemdup_noprof, tramp_kmemdup_noprof),
    SYNC_FN(krealloc_noprof, tramp_krealloc_noprof),
    { "ktime_get", (uintptr_t)(const void *)&tramp_ktime_get_adjusted, LDRV_ABI_CRC_ktime_get, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    CORE_FN(ktime_get_mono_fast_ns, tramp_ktime_get_adjusted),
    SYNC_FN(ktime_get_raw, linuxdrv_rawclock_read),
    SYNC_FN(kvfree, tramp_kvfree),
    SYNC_FN(memcpy, tramp_memcpy_wrap),
    SYNC_FN(memset, tramp_memset_wrap),
    CORE_FN(release_firmware, tramp_release_fw_wrap),
    CORE_FN(request_firmware, tramp_request_fw_wrap),
    CORE_FN(request_threaded_irq, tramp_request_threaded_irq),
    CORE_FN(sched_clock, tramp_ktime_get_adjusted),
    CORE_FN(sized_strscpy, tramp_sized_strscpy),
    SYNC_FN(snprintf, linuxdrv_snprintf),
    SYNC_FN(strcmp, tramp_strcmp_wrap),
    SYNC_FN(strlen, tramp_strlen_wrap),
    SYNC_FN(__msecs_to_jiffies, linuxdrv_msecs_to_jiffies),
    SYNC_FN(kstrtoint, linuxdrv_kstrtoint),
    SYNC_FN(strnlen, linuxdrv_strnlen),
    SYNC_FN(memset_io, linuxdrv_memset_io),
    SYNC_FN(__list_add_valid_or_report, linuxdrv_list_add_valid),
    SYNC_FN(__list_del_entry_valid_or_report, linuxdrv_list_del_valid),
    SYNC_FN(strncpy, tramp_strncpy_wrap),
    CORE_FN(synchronize_rcu, linuxdrv_synchronize_rcu),
    SYNC_FN(usleep_range_state, linuxdrv_usleep_range_state),
    SYNC_FN(vfree, tramp_vfree),
    SYNC_FN(vzalloc_noprof, tramp_vzalloc_noprof),

    CORE_STUB(__const_udelay),
    CORE_STUB(__devm_add_action),
    SYNC_FN(__init_swait_queue_head, linuxdrv_sync_swait_init),
    SYNC_FN(__init_waitqueue_head, linuxdrv_wait_head_init),
    SYNC_FN(__mutex_init, linuxdrv_sync_mutex_init),
    CORE_STUB(__trace_trigger_soft_disabled),
    SYNC_FN(__wake_up, linuxdrv_wait_wake),
    SYNC_FN(__warn_printk, linuxdrv_warn_printk),
    SYNC_FN(_dev_err, linuxdrv_dev_err),
    SYNC_FN(_dev_notice, linuxdrv_dev_notice),
    SYNC_FN(_dev_warn, linuxdrv_dev_warn),
    SYNC_FN(_printk, linuxdrv_printk),
    SYNC_FN(___ratelimit, linuxdrv_ratelimit),
    { "boot_cpu_data", (uintptr_t)linuxdrv_boot_cpu_info, LDRV_ABI_CRC_boot_cpu_data, 0U, 0U, sizeof(linuxdrv_boot_cpu_info), LINUXDRV_EM_X86_64 },
    { "pv_ops", (uintptr_t)(const void *)&linuxdrv_pv_ops, LDRV_ABI_CRC_pv_ops, 0U, 0U, sizeof(linuxdrv_pv_ops), LINUXDRV_EM_X86_64 },
    SYNC_FN(cachemode2protval, linuxdrv_cachemode2protval),
    { "pgprot_writecombine", (uintptr_t)(const void *)&linuxdrv_pgprot_writecombine, LDRV_ABI_CRC_pgprot_writecombine, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    SYNC_FN(__check_object_size, linuxdrv_check_object_size),
    SYNC_FN(_copy_to_user, linuxdrv_copy_to_user),
    SYNC_FN(__dynamic_pr_debug, linuxdrv_dynamic_pr_debug),
    SYNC_FN(__dynamic_dev_dbg, linuxdrv_dynamic_dev_debug),
    SYNC_FN(_dev_info, linuxdrv_dev_info),
    SYNC_FN(dump_stack, linuxdrv_dump_stack),
    SYNC_FN(BUG_func, linuxdrv_bug),
    SYNC_FN(__fortify_panic, linuxdrv_fortify_panic),
    SYNC_FN(_raw_spin_lock, linuxdrv_sync_spin_lock),
    SYNC_FN(_raw_spin_unlock, linuxdrv_sync_spin_unlock),
    CORE_STUB(alt_cb_patch_nops),
    SYNC_FN(autoremove_wake_function, linuxdrv_wait_autoremove),
    CORE_STUB(bpf_trace_run1),
    CORE_STUB(bpf_trace_run2),
    CORE_STUB(bpf_trace_run3),
    CORE_STUB(bpf_trace_run4),
    CORE_STUB(bpf_trace_run5),
    CORE_STUB(cancel_delayed_work_sync),
    { "cancel_work_sync", (uintptr_t)(const void *)&linuxdrv_cancel_work_sync,
      LDRV_ABI_CRC_cancel_work_sync, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    SYNC_FN(complete, linuxdrv_sync_complete),
    CORE_STUB(debugfs_create_bool),
    CORE_STUB(delayed_work_timer_fn),
    SYNC_FN(dev_driver_string, linuxdrv_dev_driver_string),
    CORE_STUB(disable_irq_nosync),
    CORE_STUB(dma_alloc_pages),
    CORE_STUB(dma_free_pages),
    CORE_STUB(dma_get_sgtable_attrs),
    CORE_STUB(dma_map_sgtable),
    CORE_STUB(dma_mmap_attrs),
    CORE_STUB(dma_mmap_pages),
    CORE_STUB(dma_release_channel),
    CORE_STUB(dma_request_chan_by_mask),
    CORE_STUB(dma_sync_wait),
    CORE_STUB(down_write),
    SYNC_FN(enable_irq, linuxdrv_enable_irq),
    SYNC_FN(disable_irq, linuxdrv_disable_irq),
    SYNC_FN(finish_wait, linuxdrv_wait_finish),
    CORE_STUB(free_irq),
    SYNC_FN(ida_alloc_range, linuxdrv_ida_alloc),
    SYNC_FN(ida_free, linuxdrv_ida_free),
    SYNC_FN(ida_destroy, linuxdrv_ida_destroy),
    CORE_STUB(idr_alloc),
    CORE_STUB(idr_destroy),
    CORE_STUB(idr_find),
    CORE_STUB(idr_for_each),
    CORE_STUB(idr_remove),
    SYNC_FN(init_timer_key, linuxdrv_timer_init),
    CORE_STUB(invalidate_mapping_pages),
    CORE_STUB(jiffies_to_usecs),
    CORE_STUB(kern_unmount),
    SYNC_FN(mod_timer, linuxdrv_timer_mod),
    CORE_STUB(module_put),
    CORE_STUB(msleep),
    CORE_STUB(mutex_is_locked),
    SYNC_FN(mutex_lock, linuxdrv_sync_mutex_lock),
    SYNC_FN(mutex_unlock, linuxdrv_sync_mutex_unlock),
    CORE_STUB(noop_llseek),
    CORE_STUB(nsecs_to_jiffies),
    CORE_STUB(nsecs_to_jiffies64),
    CORE_STUB(perf_trace_buf_alloc),
    CORE_STUB(perf_trace_run_bpf_submit),
    CORE_STUB(preempt_schedule),
    CORE_STUB(preempt_schedule_notrace),
    CORE_STUB(prepare_to_wait),
    CORE_STUB(queue_delayed_work_on),
    SYNC_FN(queue_work_on, linuxdrv_queue_work),
    CORE_STUB(rational_best_approximation),
    CORE_STUB(refcount_dec_not_one),
    CORE_STUB(refcount_warn_saturate),
    CORE_STUB(round_jiffies_up),
    SYNC_FN(schedule, linuxdrv_schedule),
    SYNC_FN(schedule_timeout, linuxdrv_schedule_timeout),
    CORE_STUB(seq_printf),
    CORE_STUB(shmem_truncate_range),
    CORE_STUB(sort),
    CORE_STUB(strndup_user),
    SYNC_FN(synchronize_irq, linuxdrv_synchronize_irq),
    CORE_STUB(sysfs_create_group),
    CORE_STUB(sysfs_emit),
    CORE_STUB(sysfs_emit_at),
    CORE_STUB(sysfs_remove_group),
    SYNC_FN(timer_delete, linuxdrv_timer_delete),
    SYNC_FN(timer_delete_sync, linuxdrv_timer_delete_sync),
    { "timer_shutdown_sync", (uintptr_t)(const void *)&linuxdrv_timer_shutdown_sync,
      LDRV_ABI_CRC_timer_shutdown_sync, 1U, 1U, 0U, LINUXDRV_EM_X86_64 },
    CORE_STUB(trace_event_buffer_commit),
    CORE_STUB(trace_event_buffer_reserve),
    CORE_STUB(trace_event_printf),
    CORE_STUB(trace_event_raw_init),
    CORE_STUB(trace_event_reg),
    CORE_STUB(trace_handle_return),
    CORE_STUB(trace_raw_output_prep),
    CORE_STUB(try_module_get),
    SYNC_FN(try_wait_for_completion, linuxdrv_sync_try_wait),
    CORE_STUB(unmap_mapping_range),
    CORE_STUB(up_write),
    CORE_STUB(vm_get_page_prot),
    CORE_STUB(vmap),
    CORE_STUB(vmf_insert_pfn),
    CORE_STUB(vunmap),
    SYNC_FN(wait_for_completion_timeout, linuxdrv_sync_wait_timeout),
    CORE_STUB(ww_mutex_lock),
    CORE_STUB(ww_mutex_lock_interruptible),
    CORE_STUB(ww_mutex_unlock),
};

int
linuxdrv_core_symbol_is_placeholder(const struct linuxdrv_symbol *sym)
{
    return sym != NULL && sym->addr == (uintptr_t)(const void *)&core_noop_zero;
}

/* Per-callback leases and device providers protect foreign arenas. The native
 * runtime's lock tables are guarded at KLD unload, rather than preventing a
 * foreign exit routine from waking/draining its own waiting work callbacks. */
static struct linuxdrv_kbi_provider g_core_provider = {
    .name = "linuxdrv_core",
    .syms = g_core_syms,
    .sym_count = sizeof(g_core_syms) / sizeof(g_core_syms[0]),
    .active_modules = 0,
    .prepare_unload = linuxdrv_device_prepare_unload,
};

struct linuxdrv_kbi_provider *
linuxdrv_core_provider_get(void)
{
    (void)linuxdrv_cpu_family_init();
    g_lnx_system_wq = (uintptr_t)linuxdrv_workqueue_system(0);
    g_lnx_system_unbound_wq = (uintptr_t)linuxdrv_workqueue_system(1);
    return &g_core_provider;
}

int
linuxdrv_core_register_kbi(struct linuxdrv_loader_ctx *ctx)
{
    int error=linuxdrv_cpu_family_init();
    return error ? error : linuxdrv_loader_register_provider(ctx, linuxdrv_core_provider_get());
}
