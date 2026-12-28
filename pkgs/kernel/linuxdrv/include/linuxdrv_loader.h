/*
 * Daemonarchy 1.7 Linux Binary Driver Loader KBI (kbi_loader, MONO-001).
 *
 * Loads, verifies, relocates, W^X-protects, and executes pre-compiled Linux
 * 6.12 LTS relocatable ELF64 kernel modules (.ko) across EM_AARCH64 and
 * EM_X86_64, bridging AArch64 x18 / SP_EL0 / TPIDR_EL1 ABI differences and
 * resolving symbols against explicit KBI trampolines plus inter-module
 * __ksymtab / __ksymtab_gpl exports.
 */
#ifndef DAEMONARCHY_LINUXDRV_LOADER_H
#define DAEMONARCHY_LINUXDRV_LOADER_H

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stddef.h>
#include <stdint.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_LOADER_KBI_VERSION 3
#define LINUXDRV_PARAMETER_PROFILE_ABI 1U
/* Native feature admission: argument application and post-drain destruction. */
unsigned linuxdrv_loader_parameter_abi(void);

/* ELF64 machine constants supported by the loader. */
#define LINUXDRV_EM_X86_64  62
#define LINUXDRV_EM_AARCH64 183

/* Loader flags (aligned with Linux MODULE_INIT_* plus Daemonarchy flags). */
#define LINUXDRV_INIT_IGNORE_MODVERSIONS (1U << 0)
#define LINUXDRV_INIT_IGNORE_VERMAGIC    (1U << 1)
#define LINUXDRV_INIT_COMPRESSED_FILE    (1U << 2)
#define LINUXDRV_LOAD_DRY_RUN            (1U << 16)

/* Negative Linux-style error codes returned by loader APIs. */
#define LINUXDRV_OK          0
#define LINUXDRV_ERR_PERM   (-1)
#define LINUXDRV_ERR_NOENT  (-2)
#define LINUXDRV_ERR_IO     (-5)
#define LINUXDRV_ERR_TOOBIG (-7)
#define LINUXDRV_ERR_NOEXEC (-8)
#define LINUXDRV_ERR_NOMEM  (-12)
#define LINUXDRV_ERR_BUSY   (-16)
#define LINUXDRV_ERR_EXIST  (-17)
#define LINUXDRV_ERR_NODEV  (-19)
#define LINUXDRV_ERR_INVAL  (-22)
#define LINUXDRV_ERR_RANGE  (-34)
#define LINUXDRV_ERR_NOSYS  (-38)

#define LINUXDRV_MAX_ALIASES        32
#define LINUXDRV_MAX_SECTIONS       96
#define LINUXDRV_MAX_PARAMETERS    128
#define LINUXDRV_MAX_MODULE_ARGS 65536
#define LINUXDRV_MAX_EXPORTS       256
#define LINUXDRV_MAX_PROVIDERS      32
#define LINUXDRV_MAX_MOD_DEPS       16
#define LINUXDRV_SHA256_HEX_LEN     65

enum linuxdrv_module_state {
    LINUXDRV_MOD_UNLOADED = 0,
    LINUXDRV_MOD_RELOCATED = 1,
    LINUXDRV_MOD_LIVE = 2,
    LINUXDRV_MOD_UNLOADING = 3,
};

struct linuxdrv_symbol {
    const char *name;
    uintptr_t addr;
    uint32_t crc;
    uint8_t is_func;
    uint8_t is_gpl;
    uint16_t data_size;
    uint16_t required_machine; /* zero for architecture-neutral symbols */
};

/*
 * Modular KBI symbol provider registered by independent FreeBSD kernel modules
 * (linuxdrv_core, linuxdrv_platform_of, linuxdrv_drm, linuxdrv_pci,
 * linuxdrv_net80211, SoC bus shims) so linuxdrv_loader stays hardware-agnostic.
 */
struct linuxdrv_loaded_module;
struct linuxdrv_kbi_provider {
    const char *name;
    const struct linuxdrv_symbol *syms;
    size_t sym_count;
    uint32_t active_modules;
    uint16_t required_machine; /* zero for architecture-neutral providers */
    int (*prepare_unload)(const struct linuxdrv_loaded_module *);
};

struct linuxdrv_modinfo {
    char name[64];
    char version[64];
    char license[64];
    char vermagic[128];
    char depends[256];
    char srcversion[64];
    char description[160];
    char aliases[LINUXDRV_MAX_ALIASES][128];
    uint32_t alias_count;
    uint32_t page_shift;      /* 12 (4K), 14 (16K), or 16 (64K) */
    uint8_t is_smp;
    uint8_t is_preempt;
    uint8_t has_modversions;
    uint8_t is_gpl_compatible;
};

struct linuxdrv_loader_ctx;

struct linuxdrv_loaded_module {
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_modinfo modinfo;
    uint16_t e_machine;
    uint16_t state;
    uint32_t refcount;

    char sha256_hex[LINUXDRV_SHA256_HEX_LEN];

    /* Contiguous W^X arena layout: [RX text+plt] [RO rodata] [RW data+bss+shims] */
    uint8_t *arena_base;
    size_t arena_size;
    uint8_t *exec_base;
    size_t exec_size;
    uint8_t *ro_base;
    size_t ro_size;
    uint8_t *rw_base;
    size_t rw_size;

    void *this_module;
    size_t this_module_size;
    int (*init_fn)(void);
    void (*exit_fn)(void);
    void *aarch64_task_shim;

    uint32_t reloc_count;
    uint32_t plt_count;
    uint32_t data_mirror_count;
    uint32_t sysreg_patch_count;
    uint32_t unresolved_count;
    char first_unresolved[96];

    struct linuxdrv_symbol exports[LINUXDRV_MAX_EXPORTS];
    uint32_t export_count;

    struct linuxdrv_loaded_module *dep_modules[LINUXDRV_MAX_MOD_DEPS];
    uint32_t dep_module_count;
    struct linuxdrv_kbi_provider *dep_providers[LINUXDRV_MAX_PROVIDERS];
    uint32_t dep_provider_count;

    struct linuxdrv_loaded_module *next;
};

/* Authenticated execution metadata for an independently retained x86 ELF.
 * Each length describes one instruction in a complete executable section.
 * The caller admits the original SHA separately. Registration copies metadata;
 * it does not authorize the module or bypass import/CRC/W^X checks.
 */
struct linuxdrv_x86_section_profile {
    uint16_t section;
    uint16_t reserved;
    uint32_t instruction_count;
    const uint8_t *lengths;
};
/* Oversized far data imports fail before any source copy. */
unsigned linuxdrv_loader_data_mirror_limit(void);
/* ABI 1: admit only the measured boot_cpu_data family comparison view. */
unsigned linuxdrv_loader_cpu_family_abi(void);
int linuxdrv_loader_set_x86_profile(struct linuxdrv_loader_ctx *,const char *,
    const struct linuxdrv_x86_section_profile *,size_t);

struct linuxdrv_loader_ctx *linuxdrv_loader_ctx_create(uint32_t target_page_shift);
int linuxdrv_loader_ctx_destroy(struct linuxdrv_loader_ctx *ctx);

void linuxdrv_loader_set_allow_unsigned(struct linuxdrv_loader_ctx *ctx, int allow);
int linuxdrv_loader_get_allow_unsigned(const struct linuxdrv_loader_ctx *ctx);
int linuxdrv_loader_allow_sha256(struct linuxdrv_loader_ctx *ctx, const char *sha256_hex);
int linuxdrv_loader_is_sha256_allowed(const struct linuxdrv_loader_ctx *ctx,
                                      const char *sha256_hex);

int linuxdrv_loader_register_provider(struct linuxdrv_loader_ctx *ctx,
                                      struct linuxdrv_kbi_provider *prov);
int linuxdrv_loader_unregister_provider(struct linuxdrv_loader_ctx *ctx,
                                        struct linuxdrv_kbi_provider *prov);
uint32_t linuxdrv_loader_provider_count(const struct linuxdrv_loader_ctx *ctx);

int linuxdrv_loader_register_symbols(struct linuxdrv_loader_ctx *ctx,
                                     const struct linuxdrv_symbol *syms,
                                     size_t count);
const struct linuxdrv_symbol *linuxdrv_loader_lookup_symbol(
    const struct linuxdrv_loader_ctx *ctx, const char *name);
uintptr_t linuxdrv_module_find_symbol(const struct linuxdrv_loaded_module *mod,
                                      const char *name);

int linuxdrv_elf_load_buffer(struct linuxdrv_loader_ctx *ctx,
                             const void *elf_bytes,
                             size_t elf_len,
                             const char *uargs,
                             uint32_t flags,
                             struct linuxdrv_loaded_module **out_mod);

/* Callback leases pin the executable arena across queued/running work or timers.
 * Acquire before publishing a callback; release only after cancellation/drain or
 * the final callback return. Context load/init/exit/unload remain serialized by
 * the caller; lease acquire/release may run concurrently, including in IRQs.
 */
struct linuxdrv_callback_ref;
int linuxdrv_callback_acquire(const void *fn, struct linuxdrv_callback_ref **out);
void linuxdrv_callback_release(struct linuxdrv_callback_ref *ref);
/* Immutable nonzero owner identity. The caller holds ref while reading it;
 * identities are never reused during this Loader instance's lifetime. */
uint64_t linuxdrv_callback_owner_id(const struct linuxdrv_callback_ref *ref);
int linuxdrv_callback_is_owner(const struct linuxdrv_callback_ref *,
    const struct linuxdrv_loaded_module *);
/* Read-only dependency query; caller holds ref. Dependency arrays are fixed
 * at relocation, and providers remain retained until the arena is destroyed. */
int linuxdrv_callback_uses_provider(const struct linuxdrv_callback_ref *,
    const struct linuxdrv_kbi_provider *);
/* Read-only snapshot of an admitted module's data span. Executable bytes and
 * cross-region spans are refused. The caller retains its owner while using it. */
int linuxdrv_module_data_span_valid(const void *, size_t, int);

/* Sleepable resources owned by the module containing a leased callback.
 * Registration returns one caller reference. Cleanup runs exactly once, either
 * explicitly or after exit/drain and before arena/provider release. Concurrent
 * runners wait for completion; callers must hold a reference while running.
 */
struct linuxdrv_cleanup;
int linuxdrv_callback_add_cleanup(struct linuxdrv_callback_ref *,
    void (*)(void *), void *, struct linuxdrv_cleanup **);
void linuxdrv_cleanup_get(struct linuxdrv_cleanup *);
void linuxdrv_cleanup_put(struct linuxdrv_cleanup *);
void linuxdrv_cleanup_run(struct linuxdrv_cleanup *);

int linuxdrv_module_init_run(struct linuxdrv_loaded_module *mod);
int linuxdrv_module_exit_run(struct linuxdrv_loaded_module *mod);
int linuxdrv_module_unload(struct linuxdrv_loaded_module *mod);
struct linuxdrv_loaded_module *linuxdrv_loader_find_module(
    const struct linuxdrv_loader_ctx *ctx, const char *name);
uint32_t linuxdrv_loader_module_count(const struct linuxdrv_loader_ctx *ctx);

/*
 * Architecture-safe inbound call gates into relocated Linux .ko functions.
 * On AArch64, Linux .ko code treats x18 as a caller-saved scratch register,
 * whereas FreeBSD arm64 (-ffixed-x18) and Darwin arm64 reserve x18.
 */
uintptr_t linuxdrv_call0(const void *fn);
uintptr_t linuxdrv_call1(const void *fn, uintptr_t a0);
uintptr_t linuxdrv_call2(const void *fn, uintptr_t a0, uintptr_t a1);
uintptr_t linuxdrv_call3(const void *fn, uintptr_t a0, uintptr_t a1, uintptr_t a2);
uintptr_t linuxdrv_call6(const void *, uintptr_t, uintptr_t, uintptr_t,
                       uintptr_t, uintptr_t, uintptr_t);
/* Native provider registration is serialized by the caller. Configure before
 * loading dependent modules; higher priorities quiesce first. Reset to zero
 * after the last dependent unloads and before provider storage/code is freed. */
int linuxdrv_loader_set_unload_priority(struct linuxdrv_kbi_provider *,int);

uint16_t linuxdrv_host_elf_machine(void);
void linuxdrv_sha256_hex(const void *data, size_t len, char out_hex[LINUXDRV_SHA256_HEX_LEN]);

#ifdef _KERNEL
/*
 * Kernel-global KBI provider & trust registration exported by linuxdrv_loader.ko
 * for independent FreeBSD subsystem modules (linuxdrv_core, linuxdrv_platform_of,
 * linuxdrv_drm, linuxdrv_pci, linuxdrv_net80211, SoC bus shims).
 */
int linuxdrv_kmod_register_provider(struct linuxdrv_kbi_provider *prov);
int linuxdrv_kmod_unregister_provider(struct linuxdrv_kbi_provider *prov);
/* Nonblocking variants for callers holding another native registry lock.
 * Return EBUSY without changing registration when the loader lock is busy. */
int linuxdrv_kmod_try_register_provider(struct linuxdrv_kbi_provider *prov);
int linuxdrv_kmod_try_unregister_provider(struct linuxdrv_kbi_provider *prov);
int linuxdrv_kmod_allow_sha256(const char *sha256_hex);
#endif

#ifdef __cplusplus
}
#endif

#endif /* DAEMONARCHY_LINUXDRV_LOADER_H */
