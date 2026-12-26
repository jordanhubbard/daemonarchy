/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux Binary Driver Subsystem — Core KBI Provider
 * (pkgs/kernel/linuxdrv/kbi_providers/linuxdrv_core_kbi.c).
 *
 * Augments FreeBSD sys/compat/linuxkpi (linuxkpi.ko) for zero-compilation
 * binary Linux .ko drivers:
 *   - In _KERNEL, memory (lkpi_kmalloc / lkpi_kvmalloc / lkpi_kfree), RCU
 *     (linux_rcu_read_lock / unlock / synchronize_rcu), firmware
 *     (firmware_get / firmware_put), and contiguous DMA (contigmalloc +
 *     pmap_kextract) delegate directly to linuxkpi.ko and FreeBSD VM/kernel
 *     primitives with zero duplication.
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
#endif

/* Exported directly by FreeBSD's BSD-2-Clause linuxkpi.ko (linux_slab.c, linux_rcu.c). */
extern void *lkpi_kmalloc(size_t size, unsigned int flags);
extern void *lkpi_kvmalloc(size_t size, unsigned int flags);
extern void  lkpi_kfree(const void *ptr);
extern void  linux_rcu_read_lock(unsigned int type);
extern void  linux_rcu_read_unlock(unsigned int type);
extern void  linux_synchronize_rcu(unsigned int type);
#else
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#define LNX_DEV_DMA_MASK_PTR_OFF 0x228U /* offsetof(struct device, dma_mask) */

struct linuxdrv_firmware_wrap {
    size_t size;
    const uint8_t *data;
#ifdef _KERNEL
    const struct firmware *bsd_fw;
#endif
};

#ifndef _KERNEL
#define CORE_MAX_ALLOCS 4096
static void *g_core_allocs[CORE_MAX_ALLOCS];
static uint32_t g_core_alloc_count;
static uint64_t g_monotonic_ns = 1000000ULL;
#endif

static linuxdrv_sleep_poll_hook_fn g_sleep_poll_hook;

/* Linux 6.12 global kernel data symbols referenced via ADRP / LDST / ABS64. */
static uint64_t g_lnx_kmalloc_caches[64];
static uint64_t g_lnx_system_wq;
static uint64_t g_lnx_system_unbound_wq;
static uint64_t g_lnx_cpu_online_mask[4] = { 1ULL, 0ULL, 0ULL, 0ULL };
static int64_t  g_lnx_memstart_addr = 0LL;
static uint8_t  g_lnx_arm64_use_ng_mappings = 0U;
static uint64_t g_lnx_param_ops_bool[8];
static uint64_t g_lnx_param_ops_int[8];
static uint64_t g_lnx_param_ops_charp[8];

static void *
core_alloc_zero(size_t sz, unsigned int gfp)
{
    size_t real_sz = (sz > 0) ? sz : 8U;
#ifdef _KERNEL
    /* __GFP_ZERO (0x100) | M_ZERO (0x100): always zero-fill for safety at ABI boundary. */
    void *p = lkpi_kmalloc(real_sz, gfp | 0x100U);
    if (p != NULL)
        memset(p, 0, real_sz);
    return p;
#else
    void *p = calloc(1, real_sz);
    (void)gfp;
    if (p != NULL && g_core_alloc_count < CORE_MAX_ALLOCS)
        g_core_allocs[g_core_alloc_count++] = p;
    return p;
#endif
}

static void
core_free_ptr(const void *ptr)
{
    if (ptr == NULL || (uintptr_t)ptr <= 16U)
        return;
#ifdef _KERNEL
    lkpi_kfree(ptr);
#else
    {
        uint32_t i;
        for (i = 0; i < g_core_alloc_count; i++) {
            if (g_core_allocs[i] == ptr) {
                g_core_allocs[i] = g_core_allocs[--g_core_alloc_count];
                free((void *)(uintptr_t)ptr);
                return;
            }
        }
    }
#endif
}

void
linuxdrv_core_reset_runtime(void)
{
#ifndef _KERNEL
    uint32_t i;
    for (i = 0; i < g_core_alloc_count; i++)
        free(g_core_allocs[i]);
    g_core_alloc_count = 0;
    g_monotonic_ns = 1000000ULL;
#endif
    g_sleep_poll_hook = NULL;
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
    return core_alloc_zero(size, gfp_flags);
}

void
linuxdrv_kfree(const void *ptr)
{
    core_free_ptr(ptr);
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

void *
linuxdrv_dma_alloc_coherent(struct linuxdrv_device *dev, size_t size,
                            uint64_t *dma_handle, unsigned int gfp_flags)
{
    size_t alloc_sz = (size < 4096U) ? 4096U : size;
    (void)dev;
    (void)gfp_flags;
#ifdef _KERNEL
    {
        void *va = contigmalloc(alloc_sz, M_DEVBUF, M_NOWAIT | M_ZERO,
                                0UL, ~0UL, PAGE_SIZE, 0UL);
        if (va == NULL)
            return NULL;
        if (dma_handle != NULL)
            *dma_handle = (uint64_t)pmap_kextract((vm_offset_t)va);
        return va;
    }
#else
    {
        void *raw = core_alloc_zero(alloc_sz + 4096U, 0);
        if (raw == NULL)
            return NULL;
        raw = (void *)(((uintptr_t)raw + 4095ULL) & ~(uintptr_t)4095ULL);
        if (dma_handle != NULL)
            *dma_handle = 0x40000000ULL;
        return raw;
    }
#endif
}

void
linuxdrv_dma_free_coherent(struct linuxdrv_device *dev, size_t size,
                           void *cpu_addr, uint64_t dma_handle)
{
    size_t alloc_sz = (size < 4096U) ? 4096U : size;
    (void)dev;
    (void)dma_handle;
    if (cpu_addr == NULL)
        return;
#ifdef _KERNEL
    contigfree(cpu_addr, alloc_sz, M_DEVBUF);
#else
    (void)alloc_sz;
#endif
}

/* ---------------- Binary Linux 6.12 Core Trampolines ---------------- */

static int
core_noop_zero(void)
{
    return 0;
}

static void *
tramp_kmalloc_noprof(size_t size, unsigned int gfp)
{
    return core_alloc_zero(size, gfp);
}

static void *
tramp_kmalloc_cache_noprof(void *cache, unsigned int gfp, size_t size)
{
    (void)cache;
    return core_alloc_zero(size ? size : 256U, gfp);
}

static void *
tramp_kvmalloc_node_noprof(size_t size, unsigned int gfp, int node)
{
    (void)node;
#ifdef _KERNEL
    {
        size_t real_sz = size ? size : 8U;
        void *p = lkpi_kvmalloc(real_sz, gfp | 0x100U);
        if (p != NULL)
            memset(p, 0, real_sz);
        return p;
    }
#else
    return core_alloc_zero(size, gfp);
#endif
}

static void *
tramp_vzalloc_noprof(unsigned long size)
{
    return tramp_kvmalloc_node_noprof(size, 0x100U, -1);
}

static void *
tramp_devm_kmalloc(void *dev, size_t size, unsigned int gfp)
{
    return linuxdrv_devm_kmalloc((struct linuxdrv_device *)dev, size, gfp);
}

static void *
tramp_kmemdup_noprof(const void *src, size_t len, unsigned int gfp)
{
    void *p = core_alloc_zero(len, gfp);
    if (p != NULL && src != NULL && len > 0)
        memcpy(p, src, len);
    return p;
}

static void *
tramp_krealloc_noprof(const void *p, size_t new_size, unsigned int gfp)
{
    void *np = core_alloc_zero(new_size, gfp);
    (void)p;
    return np;
}

static void
tramp_kfree(const void *p)
{
    core_free_ptr(p);
}

static void *
tramp_dma_alloc_attrs(void *dev, size_t size, uint64_t *dma_handle,
                      unsigned int gfp, unsigned long attrs)
{
    (void)attrs;
    return linuxdrv_dma_alloc_coherent((struct linuxdrv_device *)dev, size,
                                       dma_handle, gfp);
}

static void
tramp_dma_free_attrs(void *dev, size_t size, void *cpu_addr,
                     uint64_t dma_handle, unsigned long attrs)
{
    (void)attrs;
    linuxdrv_dma_free_coherent((struct linuxdrv_device *)dev, size,
                               cpu_addr, dma_handle);
}

static int
tramp_dma_set_mask(void *dev, uint64_t mask)
{
    uint64_t *mp = NULL;
    if (dev != NULL) {
        memcpy(&mp, (const uint8_t *)dev + LNX_DEV_DMA_MASK_PTR_OFF, sizeof(mp));
        if (mp != NULL)
            *mp = mask;
    }
    return 0;
}

static int
tramp_dma_set_coherent_mask(void *dev, uint64_t mask)
{
    (void)dev;
    (void)mask;
    return 0;
}

static uint64_t
tramp_ktime_get_raw(void)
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

static void
tramp_usleep_range_state(unsigned long min_us, unsigned long max_us, unsigned int state)
{
    (void)max_us;
    (void)state;
#ifndef _KERNEL
    g_monotonic_ns += (uint64_t)min_us * 1000ULL;
#endif
    if (g_sleep_poll_hook != NULL)
        g_sleep_poll_hook(min_us);
#ifdef _KERNEL
    if (min_us > 0 && !cold)
        (void)pause_sbt("lnxslp", ustosbt((sbintime_t)min_us), 0, C_PREL(1));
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

static int
tramp_snprintf_wrap(char *buf, size_t sz, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vsnprintf(buf, sz, fmt, ap);
    va_end(ap);
    return r;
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
    CORE_DATA(__cpu_online_mask, g_lnx_cpu_online_mask),
    CORE_DATA(arm64_use_ng_mappings, g_lnx_arm64_use_ng_mappings),
    { "jiffies", (uintptr_t)&linuxdrv_timer_jiffies, LDRV_ABI_CRC_jiffies,
      0U, 0U, sizeof(linuxdrv_timer_jiffies), LINUXDRV_EM_X86_64 },
    CORE_DATA(kmalloc_caches, g_lnx_kmalloc_caches),
    CORE_DATA(memstart_addr, g_lnx_memstart_addr),
    CORE_DATA(param_ops_bool, g_lnx_param_ops_bool),
    CORE_DATA(param_ops_charp, g_lnx_param_ops_charp),
    CORE_DATA(param_ops_int, g_lnx_param_ops_int),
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
    SYNC_FN(__flush_workqueue, linuxdrv_flush_workqueue),
    SYNC_FN(current_work, linuxdrv_current_work),
    SYNC_FN(cancel_work, linuxdrv_cancel_work),

    SYNC_FN(complete_all, linuxdrv_sync_complete_all),
    SYNC_FN(wait_for_completion, linuxdrv_sync_wait),
    SYNC_FN(mutex_trylock, linuxdrv_sync_mutex_trylock),
    CORE_FN(__arch_copy_from_user, tramp_copy_from_user_wrap),
    CORE_FN(__arch_copy_to_user, tramp_copy_to_user_wrap),
    CORE_FN(__kmalloc_cache_noprof, tramp_kmalloc_cache_noprof),
    CORE_FN(__kmalloc_noprof, tramp_kmalloc_noprof),
    CORE_FN(__kvmalloc_node_noprof, tramp_kvmalloc_node_noprof),
    CORE_FN(__memcpy_toio, tramp_memcpy_wrap),
    SYNC_FN(ioread32, linuxdrv_ioread32),
    SYNC_FN(iowrite32, linuxdrv_iowrite32),
    SYNC_FN(memcpy_fromio, linuxdrv_memcpy_fromio),
    SYNC_FN(memcpy_toio, linuxdrv_memcpy_toio),
    CORE_FN(__rcu_read_lock, linuxdrv_rcu_read_lock),
    CORE_FN(__rcu_read_unlock, linuxdrv_rcu_read_unlock),
    CORE_FN(__stack_chk_fail, tramp_stack_chk_fail_wrap),
    CORE_FN(__sw_hweight32, tramp_sw_hweight32),
    SYNC_FN(_raw_spin_lock_irqsave, linuxdrv_sync_spin_lock_irqsave),
    SYNC_FN(_raw_spin_unlock_irqrestore, linuxdrv_sync_spin_unlock_irqrestore),
    CORE_FN(dev_err_probe, tramp_dev_err_probe),
    CORE_FN(devm_kmalloc, tramp_devm_kmalloc),
    CORE_FN(devm_request_threaded_irq, tramp_devm_request_threaded_irq),
    CORE_FN(dma_alloc_attrs, tramp_dma_alloc_attrs),
    CORE_FN(dma_free_attrs, tramp_dma_free_attrs),
    CORE_FN(dma_set_coherent_mask, tramp_dma_set_coherent_mask),
    CORE_FN(dma_set_mask, tramp_dma_set_mask),
    CORE_FN(kfree, tramp_kfree),
    CORE_FN(kmemdup_noprof, tramp_kmemdup_noprof),
    CORE_FN(krealloc_noprof, tramp_krealloc_noprof),
    CORE_FN(ktime_get, tramp_ktime_get_raw),
    CORE_FN(ktime_get_mono_fast_ns, tramp_ktime_get_raw),
    CORE_FN(ktime_get_raw, tramp_ktime_get_raw),
    CORE_FN(kvfree, tramp_kfree),
    CORE_FN(memcpy, tramp_memcpy_wrap),
    CORE_FN(memset, tramp_memset_wrap),
    CORE_FN(release_firmware, tramp_release_fw_wrap),
    CORE_FN(request_firmware, tramp_request_fw_wrap),
    CORE_FN(request_threaded_irq, tramp_request_threaded_irq),
    CORE_FN(sched_clock, tramp_ktime_get_raw),
    CORE_FN(sized_strscpy, tramp_sized_strscpy),
    CORE_FN(snprintf, tramp_snprintf_wrap),
    CORE_FN(strcmp, tramp_strcmp_wrap),
    CORE_FN(strlen, tramp_strlen_wrap),
    CORE_FN(strncpy, tramp_strncpy_wrap),
    CORE_FN(synchronize_rcu, linuxdrv_synchronize_rcu),
    CORE_FN(usleep_range_state, tramp_usleep_range_state),
    CORE_FN(vfree, tramp_kfree),
    CORE_FN(vzalloc_noprof, tramp_vzalloc_noprof),

    CORE_STUB(__const_udelay),
    CORE_STUB(__devm_add_action),
    CORE_STUB(__dma_sync_single_for_device),
    SYNC_FN(__init_swait_queue_head, linuxdrv_sync_swait_init),
    CORE_STUB(__init_waitqueue_head),
    SYNC_FN(__mutex_init, linuxdrv_sync_mutex_init),
    CORE_STUB(__trace_trigger_soft_disabled),
    CORE_STUB(__wake_up),
    CORE_STUB(__warn_printk),
    CORE_STUB(_dev_err),
    CORE_STUB(_dev_notice),
    CORE_STUB(_dev_warn),
    CORE_STUB(_printk),
    SYNC_FN(_raw_spin_lock, linuxdrv_sync_spin_lock),
    SYNC_FN(_raw_spin_unlock, linuxdrv_sync_spin_unlock),
    CORE_STUB(alt_cb_patch_nops),
    CORE_STUB(autoremove_wake_function),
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
    CORE_STUB(dev_driver_string),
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
    CORE_STUB(dma_unmap_sg_attrs),
    CORE_STUB(down_write),
    CORE_STUB(enable_irq),
    CORE_STUB(finish_wait),
    CORE_STUB(free_irq),
    CORE_STUB(ida_alloc_range),
    CORE_STUB(ida_free),
    CORE_STUB(idr_alloc),
    CORE_STUB(idr_destroy),
    CORE_STUB(idr_find),
    CORE_STUB(idr_for_each),
    CORE_STUB(idr_remove),
    SYNC_FN(init_timer_key, linuxdrv_timer_init),
    CORE_STUB(invalidate_mapping_pages),
    CORE_STUB(is_vmalloc_addr),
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
    CORE_STUB(put_device),
    CORE_STUB(queue_delayed_work_on),
    SYNC_FN(queue_work_on, linuxdrv_queue_work),
    CORE_STUB(rational_best_approximation),
    CORE_STUB(refcount_dec_not_one),
    CORE_STUB(refcount_warn_saturate),
    CORE_STUB(round_jiffies_up),
    CORE_STUB(schedule),
    CORE_STUB(schedule_timeout),
    CORE_STUB(seq_printf),
    CORE_STUB(sg_free_table),
    CORE_STUB(sg_next),
    CORE_STUB(shmem_truncate_range),
    CORE_STUB(sort),
    CORE_STUB(strndup_user),
    CORE_STUB(synchronize_irq),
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
};

struct linuxdrv_kbi_provider *
linuxdrv_core_provider_get(void)
{
    size_t i;
    g_lnx_system_wq = (uintptr_t)linuxdrv_workqueue_system(0);
    g_lnx_system_unbound_wq = (uintptr_t)linuxdrv_workqueue_system(1);
    for (i = 0; i < 64U; i++)
        g_lnx_kmalloc_caches[i] = 0x4b4d434143484500ULL + i;
    return &g_core_provider;
}

int
linuxdrv_core_register_kbi(struct linuxdrv_loader_ctx *ctx)
{
    return linuxdrv_loader_register_provider(ctx, linuxdrv_core_provider_get());
}
