/*
 * Daemonarchy Linux Driver KBI — Core Runtime Facet (kbi_core)
 * Target Linux compatibility baseline: 6.12 LTS (amd64, aarch64)
 *
 * Augments FreeBSD sys/compat/linuxkpi (linuxkpi.ko): in _KERNEL, memory,
 * RCU, and firmware operations delegate directly to linuxkpi.ko / FreeBSD
 * kernel primitives rather than duplicating linuxkpi functionality.
 */
#ifndef DAEMONARCHY_LINUXDRV_CORE_H
#define DAEMONARCHY_LINUXDRV_CORE_H

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/stdarg.h>
#else
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdint.h>
#endif

#include "linuxdrv_loader.h"
#include "linuxdrv_sync.h"
#include "linuxdrv_wait.h"
#include "linuxdrv_timer.h"
#include "linuxdrv_workqueue.h"
#include "linuxdrv_irq.h"
#include "linuxdrv_namespace.h"
#include "linuxdrv_device.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_CORE_KBI_VERSION 1

struct linuxdrv_device;
struct linuxdrv_firmware;

typedef void (*linuxdrv_sleep_poll_hook_fn)(unsigned long min_us);

struct linuxdrv_kbi_provider *linuxdrv_core_provider_get(void);
int linuxdrv_core_register_kbi(struct linuxdrv_loader_ctx *ctx);
void linuxdrv_core_reset_runtime(void);
void linuxdrv_core_set_sleep_poll_hook(linuxdrv_sleep_poll_hook_fn fn);
uint32_t linuxdrv_core_irq_registered_count(void);
/* Native operation tables for the measured Linux module-parameter ABI.
 * Descriptors remain foreign bytes; setters read their argument pointer at the
 * pinned offset. Invocation must be serialized by the parameter owner. */
struct linuxdrv_param_ops {
    unsigned flags;
    int (*set)(const char *, const void *);
    int (*get)(char *, const void *);
    void (*release)(void *);
};
extern const struct linuxdrv_param_ops linuxdrv_param_ops_bool;
extern const struct linuxdrv_param_ops linuxdrv_param_ops_int;
extern const struct linuxdrv_param_ops linuxdrv_param_ops_ushort;
extern const struct linuxdrv_param_ops linuxdrv_param_ops_charp;
unsigned linuxdrv_param_allocation_count(void);
/* Numeric/string logging; unsupported formats return -EINVAL with a diagnostic. */
#define LINUXDRV_LOG_MAX 1024U
/* Restricted native BSP family view, not a full Linux CPU-info object. */
extern unsigned char linuxdrv_boot_cpu_info[2];
unsigned linuxdrv_cpu_family_decode(uint32_t);
int linuxdrv_cpu_family_init(void);
/* IRQ-only x86 PV profile; Native callbacks preserve the special Linux GPR
 * convention. Other table slots fail-stop. Host execution is a TLS model. */
extern const void *const linuxdrv_pv_ops[83];
unsigned long linuxdrv_pv_save(void);
void linuxdrv_pv_disable(void);
void linuxdrv_pv_enable(void);
unsigned linuxdrv_pv_active(void);
/* Canonical Linux 4K PAT representation. Decode and translate through native VM
 * APIs; these helpers neither modify the native PAT nor authorize a mapping. */
unsigned long linuxdrv_cachemode2protval(unsigned);
uint64_t linuxdrv_pgprot_writecombine(uint64_t);
unsigned linuxdrv_pgprot_cachemode(uint64_t);
int linuxdrv_log_format(char *, size_t, const char *, va_list);
/* Shared numeric/string printf profile; returns would-write length, including
 * for a zero-size buffer. Unsupported formats fail without consuming args. */
int linuxdrv_snprintf(char *, size_t, const char *, ...);
/* TASK_UNINTERRUPTIBLE=2, 0 <= min <= max <= 60 seconds, sleepable context.
 * Unsupported requests fail-stop; timer slack never permits an early return. */
void linuxdrv_usleep_range_state(unsigned long, unsigned long, unsigned int);
int linuxdrv_printk(const char *, ...);
void linuxdrv_warn_printk(const char *, ...);
void linuxdrv_dev_err(const void *, const char *, ...);
void linuxdrv_dev_warn(const void *, const char *, ...);
void linuxdrv_dev_notice(const void *, const char *, ...);
void linuxdrv_dev_info(const void *, const char *, ...);
void linuxdrv_dump_stack(void);
void linuxdrv_bug(void) __attribute__((noreturn));
void linuxdrv_fortify_panic(uint8_t, size_t, size_t) __attribute__((noreturn));
int linuxdrv_ratelimit(void *, const char *);
const char *linuxdrv_dev_driver_string(const void *);
void linuxdrv_dynamic_pr_debug(const void *, const char *, ...);
void linuxdrv_dynamic_dev_debug(const void *, const void *, const char *, ...);
unsigned long linuxdrv_msecs_to_jiffies(unsigned int);
int linuxdrv_kstrtoint(const char *, unsigned int, int *);
size_t linuxdrv_strnlen(const char *, size_t);
void linuxdrv_memset_io(volatile void *, int, size_t);
bool linuxdrv_list_add_valid(void *, void *, void *);
bool linuxdrv_list_del_valid(void *);
int linuxdrv_rawclock_init(void);
void linuxdrv_rawclock_fini(void);
int linuxdrv_rawclock_available(void);
uint64_t linuxdrv_rawclock_read(void);
uint32_t linuxdrv_ioread32(const volatile void *);
void linuxdrv_iowrite32(uint32_t, volatile void *);
void linuxdrv_memcpy_fromio(void *, const volatile void *, size_t);
void linuxdrv_memcpy_toio(volatile void *, const void *, size_t);
int linuxdrv_core_symbol_is_placeholder(const struct linuxdrv_symbol *);
int linuxdrv_ida_runtime_init(void);
int linuxdrv_ida_runtime_fini(void);
int linuxdrv_ida_quiescent(void);
unsigned linuxdrv_ida_count(void);
unsigned linuxdrv_ida_id_count(void);
unsigned linuxdrv_ida_rejections(void);
int linuxdrv_ida_alloc(void *, unsigned, unsigned, unsigned);
int linuxdrv_ida_alloc_for(const void *, void *, unsigned, unsigned, unsigned);
void linuxdrv_ida_free(void *, unsigned);
void linuxdrv_ida_destroy(void *);

#define LINUXDRV_MEMORY_HEAP 0U
#define LINUXDRV_MEMORY_VIRTUAL 1U
#define LINUXDRV_MEMORY_PAGES 2U
#define LINUXDRV_MEMORY_ANY 3U
extern const void *const linuxdrv_memory_caches[56];
void *linuxdrv_memory_alloc(size_t, unsigned, unsigned, unsigned, const void *);
void *linuxdrv_memory_cache_alloc(void *, unsigned, size_t, const void *);
void *linuxdrv_memory_realloc(const void *, size_t, unsigned, const void *);
void linuxdrv_memory_free(const void *, unsigned, unsigned);
unsigned linuxdrv_memory_allocation_count(void);
unsigned linuxdrv_memory_rejection_count(void);
int linuxdrv_memory_quiescent(void);
int linuxdrv_memory_runtime_init(void);
int linuxdrv_memory_runtime_fini(void);
void linuxdrv_memory_drain(void);
/* Bounds snapshots: the caller continues to own the allocation/device while
 * copying. Pool pages qualify through their live slot, not the whole page. */
int linuxdrv_memory_span_valid(const void *, size_t);
int linuxdrv_dma_span_valid(const void *, size_t);
int linuxdrv_dma_pool_span_valid(const void *, size_t);
int linuxdrv_usercopy_span_valid(const void *, size_t, int);
void linuxdrv_check_object_size(const void *, unsigned long, bool);
unsigned long linuxdrv_copy_to_user(void *, const void *, unsigned long);

void *linuxdrv_kmalloc(size_t size, unsigned int gfp_flags);
void linuxdrv_kfree(const void *ptr);
void *linuxdrv_devm_kmalloc(struct linuxdrv_device *dev, size_t size, unsigned int gfp_flags);
int linuxdrv_request_firmware(const struct linuxdrv_firmware **fw, const char *name,
                              struct linuxdrv_device *dev);
void linuxdrv_release_firmware(const struct linuxdrv_firmware *fw);
void linuxdrv_rcu_read_lock(void);
void linuxdrv_rcu_read_unlock(void);
void linuxdrv_synchronize_rcu(void);
/* Coherent DMA uses an owning bus backend. No physical-address fallback.
 * Backend callbacks may allocate/sleep only as permitted by the requested GFP
 * profile; successful allocations hold their device until free completes. */
#define LINUXDRV_DMA_BACKEND_ABI_VERSION 2U
struct linuxdrv_dma_backend {
    unsigned abi_version, struct_size;
    int (*set_mask)(void *, uint64_t, int);
    int (*alloc)(void *, size_t, unsigned, void **, uint64_t *, void **);
    int (*free)(void *);
    int (*map)(void *, void *, size_t, int, uint64_t *, void **);
    int (*unmap)(void *);
    int (*sync)(void *, int);
    /* -EINVAL for invalid memory, 0 for direct/contiguous, 1 for virtual. */
    int (*classify)(const void *);
};
int linuxdrv_dma_set_backend(const struct linuxdrv_dma_backend *);
int linuxdrv_dma_quiescent(void);
unsigned linuxdrv_dma_allocation_count(void);
unsigned linuxdrv_dma_rejection_count(void);
/* Separate pool ownership prevents coherent-free bypass of live pool slots. */
void *linuxdrv_dma_alloc_pool_page(void *, void *, uint64_t *);
int linuxdrv_dma_free_pool_page(void *, void *, void *, uint64_t);
void *linuxdrv_dma_pool_create(const char *, void *, size_t, size_t, size_t);
void *linuxdrv_dma_pool_create_for(const void *, const char *, void *, size_t, size_t, size_t);
void *linuxdrv_dma_pool_alloc(void *, unsigned, uint64_t *);
void linuxdrv_dma_pool_free(void *, void *, uint64_t);
void linuxdrv_dma_pool_destroy(void *);
void linuxdrv_dma_pool_drain(void);
int linuxdrv_dma_pool_quiescent(void);
unsigned linuxdrv_dma_pool_count(void);
unsigned linuxdrv_dma_pool_rejection_count(void);
unsigned linuxdrv_dma_stream_count(void);
unsigned linuxdrv_sg_allocation_count(void);
/* Opaque numeric page handles for the measured x86 module profile. These are
 * not native vm_page pointers or dereferenceable Linux page structures. */
extern const uint64_t linuxdrv_page_offset_base, linuxdrv_vmemmap_base, linuxdrv_phys_base;
void *linuxdrv_page_encode(const void *);
void *linuxdrv_page_address(const void *, size_t, size_t);
int linuxdrv_is_vmalloc_addr(const void *);
void *linuxdrv_vmalloc_to_page(const void *);
uint64_t linuxdrv_dma_map_page_attrs(void *, void *, size_t, size_t, int, unsigned long);
void linuxdrv_dma_unmap_page_attrs(void *, uint64_t, size_t, int, unsigned long);
void linuxdrv_dma_sync_for_cpu(void *, uint64_t, size_t, int);
void linuxdrv_dma_sync_for_device(void *, uint64_t, size_t, int);
unsigned linuxdrv_dma_map_sg_attrs(void *, void *, int, int, unsigned long);
void linuxdrv_dma_unmap_sg_attrs(void *, void *, int, int, unsigned long);
void *linuxdrv_sg_next(void *);
int linuxdrv_sg_alloc_table(void *, unsigned, unsigned);
int linuxdrv_sg_alloc_table_from_pages_segment(void *, void **, unsigned, unsigned, unsigned long, unsigned, unsigned);
void linuxdrv_sg_free_table(void *);
/* User mappings retain a complete page-aligned coherent allocation. The
 * caller retains owner and the native device's mapping hold through unpin.
 * Native kernel mappings require a foreign owner; host C tests may use NULL.
 * Freeing a pinned allocation retires it until the last mapping releases it. */
struct linuxdrv_dma_user_ref;
int linuxdrv_dma_user_pin(struct linuxdrv_callback_ref *, void *, size_t,
    void *, uint64_t, size_t, size_t, struct linuxdrv_dma_user_ref **, void **);
int linuxdrv_dma_user_unpin(struct linuxdrv_dma_user_ref *);
unsigned linuxdrv_dma_user_mapping_count(void);
int linuxdrv_dma_drain_retired(void);
int linuxdrv_dma_set_mask(void *, uint64_t, int);
void *linuxdrv_dma_alloc_attrs(void *, size_t, uint64_t *, unsigned, unsigned long);
void linuxdrv_dma_free_attrs(void *, size_t, void *, uint64_t, unsigned long);
int linuxdrv_dma_free_attrs_checked(void *, size_t, void *, uint64_t, unsigned long);
void *linuxdrv_dma_alloc_coherent(struct linuxdrv_device *dev, size_t size,
                                  uint64_t *dma_handle, unsigned int gfp_flags);
void linuxdrv_dma_free_coherent(struct linuxdrv_device *dev, size_t size,
                                void *cpu_addr, uint64_t dma_handle);


int linuxdrv_srcu_runtime_init(void);
int linuxdrv_srcu_runtime_fini(void);
int linuxdrv_srcu_quiescent(void);
unsigned linuxdrv_srcu_count(void);
unsigned linuxdrv_srcu_readers(void);
unsigned linuxdrv_srcu_epoch(void *);
unsigned linuxdrv_srcu_closing(void *);
int linuxdrv_srcu_init_for(const void *,void *);
int linuxdrv_srcu_init(void *);
int linuxdrv_srcu_read_for(const void *,void *);
int linuxdrv_srcu_read_lock(void *);
int linuxdrv_srcu_unlock_checked(void *,int);
void linuxdrv_srcu_read_unlock(void *,int);
int linuxdrv_srcu_sync_checked(void *);
void linuxdrv_srcu_synchronize(void *);
int linuxdrv_srcu_cleanup_checked(void *);
void linuxdrv_srcu_cleanup(void *);


int linuxdrv_hrtimer_runtime_init(void);
int linuxdrv_hrtimer_runtime_fini(void);
int linuxdrv_hrtimer_quiescent(void);
unsigned linuxdrv_hrtimer_count(void);
unsigned linuxdrv_hrtimer_rejections(void);
unsigned linuxdrv_hrtimer_cancellers(void *);
int64_t linuxdrv_hrtimer_now(void);
int linuxdrv_hrtimer_init_checked(void *,int,int);
void linuxdrv_hrtimer_init(void *,int,int);
int linuxdrv_hrtimer_start_checked(void *,int64_t,uint64_t,int);
void linuxdrv_hrtimer_start(void *,int64_t,uint64_t,int);
int linuxdrv_hrtimer_cancel_checked(void *);
int linuxdrv_hrtimer_cancel(void *);


void linuxdrv_x86_fentry(void);
void linuxdrv_x86_return(void);
void linuxdrv_x86_indirect_rax(void);
int linuxdrv_x86_might_resched(void);

#ifdef __cplusplus
}
#endif

#endif /* DAEMONARCHY_LINUXDRV_CORE_H */
