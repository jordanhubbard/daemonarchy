/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Linux Binary .ko ELF64 Loader & Relocator
 * (//pkgs/kernel/linuxdrv/loader, MONO-001).
 *
 * Dual-environment implementation:
 *   - _KERNEL: FreeBSD 16 kernel VM (wired module mappings, page protection,
 *     cpu_icache_sync_range, SHA256_Init/Update/Final).
 *   - !_KERNEL: POSIX host userspace (mmap/mprotect/munmap, sys_icache_invalidate
 *     / __builtin___clear_cache, built-in FIPS 180-4 SHA-256) for fast unit and
 *     live native AArch64 / x86_64 binary .ko execution tests.
 */

#ifndef _KERNEL
#if !defined(_POSIX_C_SOURCE) && !defined(__FreeBSD__)
#define _POSIX_C_SOURCE 200809L
#endif
#define _DEFAULT_SOURCE 1
#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#endif
#include "../include/linuxdrv_loader.h"

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/linker.h>
#include <sys/rawclock.h>
#include <sys/irq_barrier.h>
#if defined(__amd64__)
#include <x86/ibrs_lease.h>
#include <machine/specialreg.h>
#endif
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/rwlock.h>
#include <vm/vm.h>
#include <vm/vm_param.h>
#include <vm/pmap.h>
#include <vm/vm_extern.h>
#include <vm/vm_kern.h>
#include <vm/vm_map.h>
#include <vm/vm_object.h>
#include <vm/vm_page.h>
#include <vm/vm_pager.h>
#include <machine/cpufunc.h>
#include <crypto/sha2/sha256.h>

MALLOC_DEFINE(M_LINUXDRV, "linuxdrv", "Daemonarchy Linux binary .ko loader");
#define LDRV_ZALLOC(sz) malloc((sz), M_LINUXDRV, M_WAITOK | M_ZERO)
#define LDRV_FREE(p)    free((p), M_LINUXDRV)
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sched.h>
#include <time.h>
#include <sys/mman.h>
#if defined(__APPLE__)
#include <libkern/OSCacheControl.h>
#endif

#define LDRV_ZALLOC(sz) calloc(1, (sz))
#define LDRV_FREE(p)    free((p))
#endif

#include "linuxdrv_parameters.h"

unsigned linuxdrv_loader_parameter_abi(void)
{ return LINUXDRV_PARAMETER_PROFILE_ABI; }

/* The callback registry has a separate IRQ-safe lock: queued work must never
 * acquire the sleeping KLD/context lock held by the thread draining that work.
 * Nodes remain allocated until the module arena can be freed. */
struct x86_ibrs_lease_ops;
struct linuxdrv_callback_ref {
    struct linuxdrv_loaded_module *module;
    uint64_t owner_id;
    const struct x86_ibrs_lease_ops *ibrs_ops;
    unsigned references, closing;
    struct linuxdrv_cleanup *cleanups;
    struct ldrv_parameters *parameters;
    struct linuxdrv_callback_ref *next;
};
static struct linuxdrv_callback_ref *callback_registry;
static uint64_t callback_owner_sequence;
#ifdef _KERNEL
static struct mtx callback_mtx;
MTX_SYSINIT(linuxdrv_callback_mtx, &callback_mtx, "linuxdrv callbacks", MTX_SPIN);
static void callback_lock(void) { mtx_lock_spin(&callback_mtx); }
static void callback_unlock(void) { mtx_unlock_spin(&callback_mtx); }
#else
static unsigned char callback_gate;
static void callback_lock(void)
{
    while (__atomic_test_and_set(&callback_gate, __ATOMIC_ACQUIRE)) sched_yield();
}
static void callback_unlock(void) { __atomic_clear(&callback_gate, __ATOMIC_RELEASE); }
#endif
static struct {
    struct linuxdrv_kbi_provider *provider;
    int priority;
} unload_priorities[LINUXDRV_MAX_PROVIDERS];
int linuxdrv_loader_set_unload_priority(struct linuxdrv_kbi_provider *provider,int priority)
{
    unsigned i,empty=LINUXDRV_MAX_PROVIDERS;
    if(!provider || priority < -128 || priority > 127)return LINUXDRV_ERR_INVAL;
    if(provider->active_modules)return LINUXDRV_ERR_BUSY;
    callback_lock();
    for(i=0;i<LINUXDRV_MAX_PROVIDERS;i++) {
        if(unload_priorities[i].provider==provider)break;
        if(!unload_priorities[i].provider)empty=i;
    }
    if(i==LINUXDRV_MAX_PROVIDERS) {
        if(!priority) { callback_unlock();return 0; }
        if(empty==LINUXDRV_MAX_PROVIDERS) { callback_unlock();return LINUXDRV_ERR_NOMEM; }
        i=empty;
    }
    unload_priorities[i].provider=priority ? provider : NULL;
    unload_priorities[i].priority=priority;callback_unlock();return 0;
}
static int unload_priority(struct linuxdrv_kbi_provider *provider)
{
    unsigned i;int priority=0;
    callback_lock();
    for(i=0;i<LINUXDRV_MAX_PROVIDERS;i++)if(unload_priorities[i].provider==provider) {
        priority=unload_priorities[i].priority;break;
    }
    callback_unlock();return priority;
}
static int callback_register(struct linuxdrv_loaded_module *module,
    const struct x86_ibrs_lease_ops *ibrs_ops,struct ldrv_parameters *parameters)
{
    struct linuxdrv_callback_ref *ref = LDRV_ZALLOC(sizeof(*ref));
    if (ref == NULL) return LINUXDRV_ERR_NOMEM;
    callback_lock();
    if(callback_owner_sequence==UINT64_MAX) {
        callback_unlock();LDRV_FREE(ref);return LINUXDRV_ERR_RANGE;
    }
    ref->owner_id=++callback_owner_sequence;
    callback_unlock();
    ref->module = module;
    ref->ibrs_ops = ibrs_ops;
    ref->parameters = parameters;
    ldrv_params_admit(parameters);
    callback_lock();
    ref->next = callback_registry;
    callback_registry = ref;
    callback_unlock();
    return 0;
}
uint64_t linuxdrv_callback_owner_id(const struct linuxdrv_callback_ref *ref)
{
    return ref ? ref->owner_id : 0;
}
int linuxdrv_callback_is_owner(const struct linuxdrv_callback_ref *ref,
    const struct linuxdrv_loaded_module *module)
{
    return ref && module && ref->module==module;
}
int linuxdrv_callback_uses_provider(const struct linuxdrv_callback_ref *ref,
    const struct linuxdrv_kbi_provider *provider)
{
    uint32_t i;
    if(!ref || !provider)return 0;
    for(i=0;i<ref->module->dep_provider_count;i++)
        if(ref->module->dep_providers[i]==provider)return 1;
    return 0;
}
int linuxdrv_callback_acquire(const void *fn, struct linuxdrv_callback_ref **out)
{
    struct linuxdrv_callback_ref *ref;
    uintptr_t address = (uintptr_t)fn;
    int error = LINUXDRV_ERR_NOENT;
    if (out == NULL) return LINUXDRV_ERR_INVAL;
    *out = NULL;
    callback_lock();
    for (ref = callback_registry; ref != NULL; ref = ref->next) {
        struct linuxdrv_loaded_module *module = ref->module;
        uintptr_t base = (uintptr_t)module->exec_base;
        if (address < base || address - base >= module->exec_size) continue;
        if (ref->closing) { error = LINUXDRV_ERR_BUSY; break; }
        if (module->e_machine != linuxdrv_host_elf_machine()) {
            error = LINUXDRV_ERR_NOEXEC; break;
        }
        if (ref->references == UINT32_MAX) { error = LINUXDRV_ERR_BUSY; break; }
        ref->references++;
        *out = ref;
        error = 0;
        break;
    }
    callback_unlock();
    return error;
}
int linuxdrv_module_data_span_valid(const void *address,size_t length,int writing)
{
    struct linuxdrv_callback_ref *ref;uintptr_t p=(uintptr_t)address,base;size_t size;
    int valid=0;
    if(writing!=0 && writing!=1)return 0;
    if(!length)return 1;
    if(!address || length>UINTPTR_MAX-p)return 0;
    callback_lock();
    for(ref=callback_registry;ref && !valid;ref=ref->next) {
        const struct linuxdrv_loaded_module *m=ref->module;
        base=(uintptr_t)m->rw_base;size=m->rw_size;
        valid=p>=base && p-base<size && length<=size-(p-base);
        if(!valid && !writing) {
            base=(uintptr_t)m->ro_base;size=m->ro_size;
            valid=p>=base && p-base<size && length<=size-(p-base);
        }
    }
    callback_unlock();return valid;
}
void linuxdrv_callback_release(struct linuxdrv_callback_ref *ref)
{
    if (ref == NULL) return;
    callback_lock();
#ifdef _KERNEL
    KASSERT(ref->references != 0, ("linuxdrv callback lease underflow"));
#else
    if (ref->references == 0) abort();
#endif
    ref->references--;
    callback_unlock();
}
/* Resource callbacks execute outside the registry lock. Their handles remain
 * referenced while an explicit destroy races the owning module's unload. */
struct linuxdrv_cleanup {
    void (*function)(void *);
    void *argument;
    struct linuxdrv_callback_ref *owner;
    struct linuxdrv_cleanup *next;
    uintptr_t runner;
    unsigned references, state; /* registered=0, running=1, done=2 */
};
#ifdef _KERNEL
/* Cleanup admission can originate under a foreign IRQ-saving spin lock.
 * Native malloc/free are forbidden there, including with M_NOWAIT. */
#define LDRV_CLEANUP_SLOTS 1024U
static struct linuxdrv_cleanup cleanup_pool[LDRV_CLEANUP_SLOTS];
static unsigned char cleanup_pool_used[LDRV_CLEANUP_SLOTS];
#endif
static struct linuxdrv_cleanup *cleanup_allocate(void)
{
#ifdef _KERNEL
    unsigned i;struct linuxdrv_cleanup *p=NULL;
    callback_lock();
    for(i=0;i<LDRV_CLEANUP_SLOTS;i++)if(!cleanup_pool_used[i]) {
        cleanup_pool_used[i]=1;p=&cleanup_pool[i];memset(p,0,sizeof(*p));break;
    }
    callback_unlock();return p;
#else
    return LDRV_ZALLOC(sizeof(struct linuxdrv_cleanup));
#endif
}
static void cleanup_deallocate(struct linuxdrv_cleanup *p)
{
#ifdef _KERNEL
    size_t i=(size_t)(p-cleanup_pool);
    KASSERT(i<LDRV_CLEANUP_SLOTS,("linuxdrv invalid cleanup pool pointer"));
    callback_lock();KASSERT(cleanup_pool_used[i],("linuxdrv duplicate cleanup free"));
    cleanup_pool_used[i]=0;callback_unlock();
#else
    LDRV_FREE(p);
#endif
}
static uintptr_t cleanup_thread(void)
{
#ifdef _KERNEL
    return (uintptr_t)curthread;
#else
    static _Thread_local unsigned token;
    return (uintptr_t)&token;
#endif
}
static void cleanup_require(int condition)
{
#ifdef _KERNEL
    KASSERT(condition, ("linuxdrv cleanup lifetime invariant"));
#else
    if (!condition) abort();
#endif
}
int linuxdrv_callback_add_cleanup(struct linuxdrv_callback_ref *owner,
    void (*function)(void *), void *argument, struct linuxdrv_cleanup **out)
{
    struct linuxdrv_cleanup *cleanup;
    if (out == NULL) return LINUXDRV_ERR_INVAL;
    *out = NULL;
    if (owner == NULL || function == NULL) return LINUXDRV_ERR_INVAL;
    cleanup = cleanup_allocate();
    if (cleanup == NULL) return LINUXDRV_ERR_NOMEM;
    cleanup->function = function; cleanup->argument = argument;
    cleanup->owner = owner; cleanup->references = 2; /* caller and owner list */
    callback_lock();
    cleanup_require(owner->references != 0);
    if (owner->closing) {
        callback_unlock(); cleanup_deallocate(cleanup); return LINUXDRV_ERR_BUSY;
    }
    cleanup->next = owner->cleanups;
    owner->cleanups = cleanup;
    callback_unlock();
    *out = cleanup;
    return 0;
}
void linuxdrv_cleanup_get(struct linuxdrv_cleanup *cleanup)
{
    callback_lock();
    cleanup_require(cleanup->references != 0 && cleanup->references != UINT32_MAX);
    cleanup->references++;
    callback_unlock();
}
void linuxdrv_cleanup_put(struct linuxdrv_cleanup *cleanup)
{
    unsigned remaining;
    if (cleanup == NULL) return;
    callback_lock();
    cleanup_require(cleanup->references != 0);
    remaining = --cleanup->references;
    callback_unlock();
    if (remaining == 0) cleanup_deallocate(cleanup);
}
void linuxdrv_cleanup_run(struct linuxdrv_cleanup *cleanup)
{
    struct linuxdrv_cleanup **link;
    linuxdrv_cleanup_get(cleanup); /* includes the entire callback/wait */
    callback_lock();
    while (cleanup->state == 1) {
        cleanup_require(cleanup->runner != cleanup_thread());
        callback_unlock();
#ifdef _KERNEL
        pause("ldrvclean", 1);
#else
        const struct timespec delay = { 0, 1000000 };
        (void)nanosleep(&delay, NULL);
#endif
        callback_lock();
    }
    if (cleanup->state == 2) {
        callback_unlock(); linuxdrv_cleanup_put(cleanup); return;
    }
    cleanup->state = 1; cleanup->runner = cleanup_thread();
    callback_unlock();
    cleanup->function(cleanup->argument);
    callback_lock();
    cleanup->state = 2;
    if (cleanup->owner != NULL) {
        for (link = &cleanup->owner->cleanups; *link != cleanup; link = &(*link)->next) {}
        *link = cleanup->next;
        cleanup->owner = NULL;
        cleanup->references--; /* unlink owner reference; runner keeps it alive */
    }
    callback_unlock();
    linuxdrv_cleanup_put(cleanup);
}

/* Closing is irreversible until a deliberate reinitialization. A module's exit
 * may cancel/drain callbacks first; any survivors retain the arena while the
 * loader reports BUSY. No new callbacks can enter after this barrier. */
static int callback_close(struct linuxdrv_loaded_module *module)
{
    struct linuxdrv_callback_ref *ref;
    int error = LINUXDRV_ERR_NOENT;
    callback_lock();
    for (ref = callback_registry; ref != NULL; ref = ref->next) if (ref->module == module) {
        ref->closing = 1;
        error = ref->references ? LINUXDRV_ERR_BUSY : 0;
        break;
    }
    callback_unlock();
    return error;
}
static void callback_reopen(struct linuxdrv_loaded_module *module)
{
    struct linuxdrv_callback_ref *ref;
    callback_lock();
    for (ref = callback_registry; ref != NULL; ref = ref->next)
        if (ref->module == module) { ref->closing = 0; break; }
    callback_unlock();
}
static void callback_forget(struct linuxdrv_loaded_module *module)
{
    struct linuxdrv_callback_ref **link, *ref = NULL;
    struct linuxdrv_cleanup *cleanup, *next;
    callback_lock();
    for (link = &callback_registry; *link != NULL; link = &(*link)->next)
        if ((*link)->module == module) { ref = *link; *link = ref->next; break; }
    cleanup_require(ref != NULL && ref->closing && ref->references == 0);
    cleanup = ref->cleanups;
    for (next = cleanup; next != NULL; next = next->next) next->owner = NULL;
    ref->cleanups = NULL;
    callback_unlock();
    for (; cleanup != NULL; cleanup = next) {
        next = cleanup->next;
        linuxdrv_cleanup_run(cleanup);
        linuxdrv_cleanup_put(cleanup); /* detached owner-list reference */
    }
    ldrv_params_destroy(ref->parameters);
#if defined(_KERNEL) && defined(__amd64__)
    if (ref->ibrs_ops != NULL) ref->ibrs_ops->release();
#endif
    LDRV_FREE(ref);
}

/* Minimal self-contained ELF64 definitions (avoids host header drift). */
#define LDRV_EI_NIDENT     16
#define LDRV_ELFCLASS64     2
#define LDRV_ELFDATA2LSB    1
#define LDRV_ET_REL         1

#define LDRV_SHT_NULL       0
#define LDRV_SHT_PROGBITS   1
#define LDRV_SHT_SYMTAB     2
#define LDRV_SHT_STRTAB     3
#define LDRV_SHT_RELA       4
#define LDRV_SHT_NOBITS     8

#define LDRV_SHF_WRITE      0x1ULL
#define LDRV_SHF_ALLOC      0x2ULL
#define LDRV_SHF_EXECINSTR  0x4ULL

#define LDRV_SHN_UNDEF      0
#define LDRV_SHN_ABS        0xfff1U
#define LDRV_SHN_COMMON     0xfff2U

#define LDRV_STT_NOTYPE     0
#define LDRV_STT_OBJECT     1
#define LDRV_STT_FUNC       2
#define LDRV_STT_SECTION    3

/* AArch64 ELF64 relocation codes. */
#define R_LDRV_AARCH64_NONE                 0
#define R_LDRV_AARCH64_NONE2              256
#define R_LDRV_AARCH64_ABS64              257
#define R_LDRV_AARCH64_ABS32              258
#define R_LDRV_AARCH64_ABS16              259
#define R_LDRV_AARCH64_PREL64             260
#define R_LDRV_AARCH64_PREL32             261
#define R_LDRV_AARCH64_PREL16             262
#define R_LDRV_AARCH64_MOVW_UABS_G0       263
#define R_LDRV_AARCH64_MOVW_UABS_G0_NC    264
#define R_LDRV_AARCH64_MOVW_UABS_G1       265
#define R_LDRV_AARCH64_MOVW_UABS_G1_NC    266
#define R_LDRV_AARCH64_MOVW_UABS_G2       267
#define R_LDRV_AARCH64_MOVW_UABS_G2_NC    268
#define R_LDRV_AARCH64_MOVW_UABS_G3       269
#define R_LDRV_AARCH64_ADR_PREL_LO21      274
#define R_LDRV_AARCH64_ADR_PREL_PG_HI21   275
#define R_LDRV_AARCH64_ADD_ABS_LO12_NC    277
#define R_LDRV_AARCH64_LDST8_ABS_LO12_NC  278
#define R_LDRV_AARCH64_TSTBR14            279
#define R_LDRV_AARCH64_CONDBR19           280
#define R_LDRV_AARCH64_JUMP26             282
#define R_LDRV_AARCH64_CALL26             283
#define R_LDRV_AARCH64_LDST16_ABS_LO12_NC 284
#define R_LDRV_AARCH64_LDST32_ABS_LO12_NC 285
#define R_LDRV_AARCH64_LDST64_ABS_LO12_NC 286
#define R_LDRV_AARCH64_LDST128_ABS_LO12_NC 299

/* x86_64 ELF64 relocation codes. */
#define R_LDRV_X86_64_NONE   0
#define R_LDRV_X86_64_64     1
#define R_LDRV_X86_64_PC32   2
#define R_LDRV_X86_64_PLT32  4
#define R_LDRV_X86_64_32    10
#define R_LDRV_X86_64_32S   11
#define R_LDRV_X86_64_PC64  24

struct ldrv_elf64_ehdr {
    uint8_t  e_ident[LDRV_EI_NIDENT];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
};

struct ldrv_elf64_shdr {
    uint32_t sh_name;
    uint32_t sh_type;
    uint64_t sh_flags;
    uint64_t sh_addr;
    uint64_t sh_offset;
    uint64_t sh_size;
    uint32_t sh_link;
    uint32_t sh_info;
    uint64_t sh_addralign;
    uint64_t sh_entsize;
};

struct ldrv_elf64_sym {
    uint32_t st_name;
    uint8_t  st_info;
    uint8_t  st_other;
    uint16_t st_shndx;
    uint64_t st_value;
    uint64_t st_size;
};

struct ldrv_elf64_rela {
    uint64_t r_offset;
    uint64_t r_info;
    int64_t  r_addend;
};

/* Linux 6.12 CONFIG_HAVE_ARCH_PREL32_RELOCATIONS __ksymtab entry (12 bytes). */
struct ldrv_kernel_symbol_prel32 {
    int32_t value_offset;
    int32_t name_offset;
    int32_t namespace_offset;
};

#define LDRV_MAX_CTX_SYMBOLS  1024
#define LDRV_MAX_ALLOW_HASHES   64

#define LDRV_MAX_X86_PROFILE_BYTES (1024U*1024U)
struct ldrv_x86_profile {
    char sha256[LINUXDRV_SHA256_HEX_LEN];
    size_t section_count;
    struct linuxdrv_x86_section_profile sections[LINUXDRV_MAX_SECTIONS];
    struct ldrv_x86_profile *next;
    uint8_t lengths[];
};
struct linuxdrv_loader_ctx {
    uint32_t target_page_shift;
    int allow_unsigned;
    struct linuxdrv_kbi_provider *providers[LINUXDRV_MAX_PROVIDERS];
    size_t provider_count;
    struct linuxdrv_symbol symbols[LDRV_MAX_CTX_SYMBOLS];
    size_t symbol_count;
    char allowed_sha256[LDRV_MAX_ALLOW_HASHES][LINUXDRV_SHA256_HEX_LEN];
    size_t allowed_sha256_count;
    struct linuxdrv_loaded_module *modules;
    struct ldrv_x86_profile *x86_profiles;
    size_t x86_profile_bytes;
};

static size_t
ldrv_align_up(size_t val, size_t align)
{
    if (align <= 1)
        return val;
    return (val + align - 1) & ~(align - 1);
}

static size_t
ldrv_os_page_size(void)
{
#ifdef _KERNEL
    return (size_t)PAGE_SIZE;
#else
    long ps = sysconf(_SC_PAGESIZE);
    return (ps > 0) ? (size_t)ps : 4096U;
#endif
}

static void
ldrv_strlcpy(char *dst, const char *src, size_t dst_sz)
{
    size_t i;

    if (dst_sz == 0)
        return;
    for (i = 0; i + 1 < dst_sz && src[i] != '\0'; i++)
        dst[i] = src[i];
    dst[i] = '\0';
}

/* ---------------- Portable FIPS 180-4 SHA-256 ---------------- */
#ifndef _KERNEL
static const uint32_t ldrv_sha256_k[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
    0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
    0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
    0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
    0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
    0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

static uint32_t
ldrv_rotr32(uint32_t x, unsigned int n)
{
    return (x >> n) | (x << (32U - n));
}

static void
ldrv_sha256_block(uint32_t st[8], const uint8_t blk[64])
{
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)blk[i * 4] << 24) |
               ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) |
               ((uint32_t)blk[i * 4 + 3]);
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ldrv_rotr32(w[i - 15], 7) ^ ldrv_rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ldrv_rotr32(w[i - 2], 17) ^ ldrv_rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    a = st[0]; b = st[1]; c = st[2]; d = st[3];
    e = st[4]; f = st[5]; g = st[6]; h = st[7];

    for (i = 0; i < 64; i++) {
        uint32_t S1 = ldrv_rotr32(e, 6) ^ ldrv_rotr32(e, 11) ^ ldrv_rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + ldrv_sha256_k[i] + w[i];
        uint32_t S0 = ldrv_rotr32(a, 2) ^ ldrv_rotr32(a, 13) ^ ldrv_rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
    st[4] += e; st[5] += f; st[6] += g; st[7] += h;
}
#endif

void
linuxdrv_sha256_hex(const void *data, size_t len, char out_hex[LINUXDRV_SHA256_HEX_LEN])
{
    static const char hex[] = "0123456789abcdef";
    uint8_t digest[32];
    size_t i;

#ifdef _KERNEL
    SHA256_CTX sctx;
    SHA256_Init(&sctx);
    SHA256_Update(&sctx, data, len);
    SHA256_Final(digest, &sctx);
#else
    const uint8_t *p = (const uint8_t *)data;
    uint32_t st[8] = {
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
    };
    uint8_t tail[128];
    size_t full = (len / 64U) * 64U;
    size_t rem = len - full;
    uint64_t bits = (uint64_t)len * 8ULL;
    size_t pad_total;

    for (i = 0; i < full; i += 64U)
        ldrv_sha256_block(st, p + i);
    memset(tail, 0, sizeof(tail));
    if (rem > 0)
        memcpy(tail, p + full, rem);
    tail[rem] = 0x80U;
    pad_total = (rem < 56U) ? 64U : 128U;
    for (i = 0; i < 8; i++)
        tail[pad_total - 1 - i] = (uint8_t)(bits >> (i * 8));
    ldrv_sha256_block(st, tail);
    if (pad_total == 128U)
        ldrv_sha256_block(st, tail + 64U);
    for (i = 0; i < 8; i++) {
        digest[i * 4] = (uint8_t)(st[i] >> 24);
        digest[i * 4 + 1] = (uint8_t)(st[i] >> 16);
        digest[i * 4 + 2] = (uint8_t)(st[i] >> 8);
        digest[i * 4 + 3] = (uint8_t)(st[i]);
    }
#endif

    for (i = 0; i < 32; i++) {
        out_hex[i * 2] = hex[(digest[i] >> 4) & 0xf];
        out_hex[i * 2 + 1] = hex[digest[i] & 0xf];
    }
    out_hex[64] = '\0';
}

/* ---------------- Arena W^X Allocation & Protection ---------------- */

static uint8_t *
ldrv_arena_alloc_rw(size_t total_size)
{
#ifdef _KERNEL
#ifdef __amd64__
    vm_object_t object;
    vm_offset_t base = KERNBASE;
    int error;

    /* Linux -mcmodel=kernel objects contain signed absolute 32-bit addresses.
     * Use the native ELF linker's placement policy, not malloc's direct map.
     * Start non-executable and restrict each segment after relocation. */
    object = vm_pager_allocate(OBJT_PHYS, NULL, total_size,
        VM_PROT_READ | VM_PROT_WRITE, 0, thread0.td_ucred);
    if (object == NULL)
        return NULL;
    error = vm_map_find(kernel_map, object, 0, &base, total_size, 0,
        VMFS_OPTIMAL_SPACE, VM_PROT_READ | VM_PROT_WRITE, VM_PROT_ALL, 0);
    if (error != KERN_SUCCESS) {
        vm_object_deallocate(object);
        return NULL;
    }
    error = vm_map_wire(kernel_map, base, base + total_size,
        VM_MAP_WIRE_SYSTEM | VM_MAP_WIRE_NOHOLES);
    if (error != KERN_SUCCESS) {
        (void)vm_map_remove(kernel_map, base, base + total_size);
        return NULL;
    }
    memset((void *)base, 0, total_size);
    return (uint8_t *)base;
#else
    return (uint8_t *)kmem_malloc(total_size, M_WAITOK | M_ZERO);
#endif
#else
    /*
     * Hint an address within +256 MiB of our code so direct ADRP/PC32 offsets
     * stay nearby whenever the OS honors the hint, while PLT veneers and data
     * mirrors handle arbitrary 64-bit placement when it does not.
     */
    uintptr_t hint = ((uintptr_t)&linuxdrv_sha256_hex + 0x10000000ULL) & ~(uintptr_t)0xffffULL;
    void *p = mmap((void *)hint, total_size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) {
        p = mmap(NULL, total_size, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANON, -1, 0);
    }
    if (p == MAP_FAILED)
        return NULL;
    return (uint8_t *)p;
#endif
}

static void
ldrv_arena_free(uint8_t *base, size_t total_size)
{
    if (base == NULL || total_size == 0)
        return;
#ifdef _KERNEL
#ifdef __amd64__
    (void)vm_map_remove(kernel_map, (vm_offset_t)base,
        (vm_offset_t)base + total_size);
#else
    (void)pmap_change_prot(base, total_size, VM_PROT_READ | VM_PROT_WRITE);
    kmem_free(base, total_size);
#endif
#else
    (void)munmap(base, total_size);
#endif
}

static int
ldrv_arena_protect_wx(struct linuxdrv_loaded_module *mod)
{
#ifdef _KERNEL
    if (mod->exec_size > 0) {
#ifdef __amd64__
        int rc = vm_map_protect(kernel_map, (vm_offset_t)mod->exec_base,
            (vm_offset_t)mod->exec_base + mod->exec_size,
            VM_PROT_READ | VM_PROT_EXECUTE, 0, VM_MAP_PROTECT_SET_PROT);
#else
        int rc = pmap_change_prot(mod->exec_base, mod->exec_size,
                                  VM_PROT_READ | VM_PROT_EXECUTE);
#endif
        if (rc != 0)
            return LINUXDRV_ERR_NOMEM;
#if defined(__aarch64__)
        cpu_icache_sync_range(mod->exec_base, (vm_size_t)mod->exec_size);
#endif
    }
    if (mod->ro_size > 0) {
#ifdef __amd64__
        int rc = vm_map_protect(kernel_map, (vm_offset_t)mod->ro_base,
            (vm_offset_t)mod->ro_base + mod->ro_size,
            VM_PROT_READ, 0, VM_MAP_PROTECT_SET_PROT);
#else
        int rc = pmap_change_prot(mod->ro_base, mod->ro_size,
                                  VM_PROT_READ);
#endif
        if (rc != 0)
            return LINUXDRV_ERR_NOMEM;
    }
#ifdef __amd64__
    /* vm_map_protect can leave an existing NX PTE to be upgraded lazily by
     * the first instruction fault. Foreign entry/callbacks may run with IRQs
     * masked, where the trap handler cannot service that fault. Resolve every
     * wired RX page now, in the normal load context, after sealing W^X. */
    for (size_t offset = 0; offset < mod->exec_size; offset += PAGE_SIZE) {
        int rc = vm_fault(kernel_map, (vm_offset_t)mod->exec_base + offset,
            VM_PROT_READ | VM_PROT_EXECUTE, VM_FAULT_NORMAL, NULL);
        if (rc != KERN_SUCCESS)
            return LINUXDRV_ERR_NOMEM;
    }
#endif
    return LINUXDRV_OK;
#else
    if (mod->exec_size > 0) {
        if (mprotect(mod->exec_base, mod->exec_size, PROT_READ | PROT_EXEC) != 0)
            return LINUXDRV_ERR_NOMEM;
#if defined(__APPLE__)
        sys_icache_invalidate(mod->exec_base, mod->exec_size);
#elif defined(__GNUC__) || defined(__clang__)
        __builtin___clear_cache((char *)mod->exec_base,
                                (char *)(mod->exec_base + mod->exec_size));
#endif
    }
    if (mod->ro_size > 0) {
        if (mprotect(mod->ro_base, mod->ro_size, PROT_READ) != 0)
            return LINUXDRV_ERR_NOMEM;
    }
    return LINUXDRV_OK;
#endif
}

/* ---------------- Architecture-Safe Inbound Call Gates ---------------- */

uint16_t
linuxdrv_host_elf_machine(void)
{
#if defined(__aarch64__) || defined(__arm64__)
    return LINUXDRV_EM_AARCH64;
#elif defined(__x86_64__) || defined(__amd64__)
    return LINUXDRV_EM_X86_64;
#else
    return 0;
#endif
}

/* Foreign ELF callbacks deliberately have signatures outside the host C type
 * system. Keep the function-type sanitizer off this ABI boundary only. */
#if defined(__clang__)
__attribute__((no_sanitize("function")))
#endif
uintptr_t
linuxdrv_call6(const void *fn, uintptr_t a0, uintptr_t a1, uintptr_t a2,
    uintptr_t a3, uintptr_t a4, uintptr_t a5)
{
#if defined(__aarch64__) || defined(__arm64__)
    /*
     * Preserve x18 explicitly across calls into pre-compiled Linux arm64 .ko
     * functions: Linux arm64 treats x18 as caller-saved scratch (observed in
     * vc4.ko HDMI/HVS helpers), whereas FreeBSD arm64 (-ffixed-x18 pcpu) and
     * Darwin arm64 reserve x18.
     */
    register uintptr_t x0 __asm__("x0") = a0;
    register uintptr_t x1 __asm__("x1") = a1;
    register uintptr_t x2 __asm__("x2") = a2;
    register uintptr_t x3 __asm__("x3") = a3;
    register uintptr_t x4 __asm__("x4") = a4;
    register uintptr_t x5 __asm__("x5") = a5;
    register const void *target __asm__("x16") = fn;
    __asm__ volatile(
        "stp x18, x29, [sp, #-16]!\n\t"
        "blr %[target]\n\t"
        "ldp x18, x29, [sp], #16\n\t"
        : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5),
          [target] "+r"(target)
        :
        : "x6", "x7", "x8", "x9", "x10", "x11",
          "x12", "x13", "x14", "x15", "x17", "x30", "cc", "memory");
    return x0;
#else
    uintptr_t (*f)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t) =
        (uintptr_t (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t))(uintptr_t)fn;
    return f(a0, a1, a2, a3, a4, a5);
#endif
}

uintptr_t
linuxdrv_call3(const void *fn, uintptr_t a0, uintptr_t a1, uintptr_t a2)
{
    return linuxdrv_call6(fn, a0, a1, a2, 0, 0, 0);
}

uintptr_t
linuxdrv_call0(const void *fn)
{
    return linuxdrv_call3(fn, 0, 0, 0);
}

uintptr_t
linuxdrv_call1(const void *fn, uintptr_t a0)
{
    return linuxdrv_call3(fn, a0, 0, 0);
}

uintptr_t
linuxdrv_call2(const void *fn, uintptr_t a0, uintptr_t a1)
{
    return linuxdrv_call3(fn, a0, a1, 0);
}

/* ---------------- Context & Symbol Registry ---------------- */

struct linuxdrv_loader_ctx *
linuxdrv_loader_ctx_create(uint32_t target_page_shift)
{
    struct linuxdrv_loader_ctx *ctx = LDRV_ZALLOC(sizeof(*ctx));
    if (ctx == NULL)
        return NULL;
    ctx->target_page_shift = (target_page_shift != 0) ? target_page_shift : 12U;
    ctx->allow_unsigned = 0;
    return ctx;
}

int
linuxdrv_loader_ctx_destroy(struct linuxdrv_loader_ctx *ctx)
{
    if (ctx == NULL)
        return LINUXDRV_OK;
    while (ctx->modules != NULL) {
        int error = linuxdrv_module_unload(ctx->modules);
        if (error != LINUXDRV_OK) return error;
    }
    while(ctx->x86_profiles) {
        struct ldrv_x86_profile *p=ctx->x86_profiles;
        ctx->x86_profiles=p->next;LDRV_FREE(p);
    }
    LDRV_FREE(ctx);
    return LINUXDRV_OK;
}

/* Feature import for providers with data images larger than the mirror slot.
 * Current far-data imports above this size are rejected, never truncated. */
unsigned linuxdrv_loader_data_mirror_limit(void) { return 512U; }
unsigned linuxdrv_loader_cpu_family_abi(void) { return 1U; }

int linuxdrv_loader_set_x86_profile(struct linuxdrv_loader_ctx *ctx,const char *sha,
    const struct linuxdrv_x86_section_profile *sections,size_t count)
{
    struct ldrv_x86_profile *p;
    size_t i,j,total=0,offset=0;
    char canonical[LINUXDRV_SHA256_HEX_LEN];
    if(!ctx || !sha || !sections || !count || count>LINUXDRV_MAX_SECTIONS)return LINUXDRV_ERR_INVAL;
    if(!linuxdrv_loader_is_sha256_allowed(ctx,sha))return LINUXDRV_ERR_PERM;
    for(i=0;i<64;i++)canonical[i]=(sha[i]>='A' && sha[i]<='F') ? sha[i]+('a'-'A') : sha[i];
    canonical[64]=0;
    for(p=ctx->x86_profiles;p;p=p->next)
        if(!strcmp(p->sha256,canonical))return LINUXDRV_ERR_EXIST;
    for(i=0;i<count;i++) {
        const struct linuxdrv_x86_section_profile *s=&sections[i];
        if(s->section>=LINUXDRV_MAX_SECTIONS || s->reserved || !s->lengths || !s->instruction_count ||
            s->instruction_count>LDRV_MAX_X86_PROFILE_BYTES-total)return LINUXDRV_ERR_INVAL;
        for(j=0;j<i;j++)if(sections[j].section==s->section)return LINUXDRV_ERR_INVAL;
        for(j=0;j<s->instruction_count;j++)if(!s->lengths[j] || s->lengths[j]>15)return LINUXDRV_ERR_INVAL;
        total+=s->instruction_count;
    }
    if(total>LDRV_MAX_X86_PROFILE_BYTES-sizeof(*p) ||
        ctx->x86_profile_bytes>LDRV_MAX_X86_PROFILE_BYTES-total-sizeof(*p))return LINUXDRV_ERR_NOMEM;
    p=LDRV_ZALLOC(sizeof(*p)+total);
    if(!p)return LINUXDRV_ERR_NOMEM;
    for(i=0;i<64;i++)p->sha256[i]=(sha[i]>='A' && sha[i]<='F') ? sha[i]+('a'-'A') : sha[i];
    p->section_count=count;
    for(i=0;i<count;i++) {
        p->sections[i]=sections[i];p->sections[i].lengths=p->lengths+offset;
        memcpy(p->lengths+offset,sections[i].lengths,sections[i].instruction_count);
        offset+=sections[i].instruction_count;
    }
    p->next=ctx->x86_profiles;ctx->x86_profiles=p;ctx->x86_profile_bytes+=sizeof(*p)+total;
    return 0;
}

void
linuxdrv_loader_set_allow_unsigned(struct linuxdrv_loader_ctx *ctx, int allow)
{
    if (ctx != NULL)
        ctx->allow_unsigned = allow ? 1 : 0;
}

int
linuxdrv_loader_get_allow_unsigned(const struct linuxdrv_loader_ctx *ctx)
{
    return (ctx != NULL) ? ctx->allow_unsigned : 0;
}

int
linuxdrv_loader_allow_sha256(struct linuxdrv_loader_ctx *ctx, const char *sha256_hex)
{
    size_t i;

    if (ctx == NULL || sha256_hex == NULL || strlen(sha256_hex) != 64U)
        return LINUXDRV_ERR_INVAL;
    for (i = 0; i < 64U; i++) {
        char c = sha256_hex[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
            return LINUXDRV_ERR_INVAL;
    }
    if (linuxdrv_loader_is_sha256_allowed(ctx, sha256_hex))
        return LINUXDRV_OK;
    if (ctx->allowed_sha256_count >= LDRV_MAX_ALLOW_HASHES)
        return LINUXDRV_ERR_NOMEM;
    for (i = 0; i < 64U; i++) {
        char c = sha256_hex[i];
        if (c >= 'A' && c <= 'F')
            c = (char)(c - 'A' + 'a');
        ctx->allowed_sha256[ctx->allowed_sha256_count][i] = c;
    }
    ctx->allowed_sha256[ctx->allowed_sha256_count][64] = '\0';
    ctx->allowed_sha256_count++;
    return LINUXDRV_OK;
}

int
linuxdrv_loader_is_sha256_allowed(const struct linuxdrv_loader_ctx *ctx,
                                  const char *sha256_hex)
{
    size_t i, j;

    if (ctx == NULL || sha256_hex == NULL || strlen(sha256_hex) != 64U)
        return 0;
    for (i = 0; i < ctx->allowed_sha256_count; i++) {
        int match = 1;
        for (j = 0; j < 64U; j++) {
            char c = sha256_hex[j];
            if (c >= 'A' && c <= 'F')
                c = (char)(c - 'A' + 'a');
            if (ctx->allowed_sha256[i][j] != c) {
                match = 0;
                break;
            }
        }
        if (match)
            return 1;
    }
    return 0;
}

int
linuxdrv_loader_register_provider(struct linuxdrv_loader_ctx *ctx,
                                  struct linuxdrv_kbi_provider *prov)
{
    size_t i;

    if (ctx == NULL || prov == NULL || prov->name == NULL ||
        (prov->sym_count > 0 && prov->syms == NULL)) {
        return LINUXDRV_ERR_INVAL;
    }
    for (i = 0; i < ctx->provider_count; i++) {
        if (ctx->providers[i] == prov ||
            strcmp(ctx->providers[i]->name, prov->name) == 0) {
            return LINUXDRV_ERR_EXIST;
        }
    }
    if (ctx->provider_count >= LINUXDRV_MAX_PROVIDERS)
        return LINUXDRV_ERR_NOMEM;

    /* A provider may be shared by inspection contexts. Registration must not
     * erase references held by a live module in another context. */
    ctx->providers[ctx->provider_count++] = prov;
    return LINUXDRV_OK;
}

int
linuxdrv_loader_unregister_provider(struct linuxdrv_loader_ctx *ctx,
                                    struct linuxdrv_kbi_provider *prov)
{
    size_t i;

    if (ctx == NULL || prov == NULL)
        return LINUXDRV_ERR_INVAL;
    if (prov->active_modules > 0)
        return LINUXDRV_ERR_BUSY;

    for (i = 0; i < ctx->provider_count; i++) {
        if (ctx->providers[i] == prov) {
            size_t j;
            for (j = i; j + 1 < ctx->provider_count; j++)
                ctx->providers[j] = ctx->providers[j + 1];
            ctx->providers[ctx->provider_count - 1] = NULL;
            ctx->provider_count--;
            return LINUXDRV_OK;
        }
    }
    return LINUXDRV_ERR_NOENT;
}

uint32_t
linuxdrv_loader_provider_count(const struct linuxdrv_loader_ctx *ctx)
{
    return (ctx != NULL) ? (uint32_t)ctx->provider_count : 0U;
}

int
linuxdrv_loader_register_symbols(struct linuxdrv_loader_ctx *ctx,
                                 const struct linuxdrv_symbol *syms,
                                 size_t count)
{
    size_t i, j;

    if (ctx == NULL || (count > 0 && syms == NULL))
        return LINUXDRV_ERR_INVAL;

    for (i = 0; i < count; i++) {
        int replaced = 0;
        if (syms[i].name == NULL)
            return LINUXDRV_ERR_INVAL;
        for (j = 0; j < ctx->symbol_count; j++) {
            if (strcmp(ctx->symbols[j].name, syms[i].name) == 0) {
                ctx->symbols[j] = syms[i];
                replaced = 1;
                break;
            }
        }
        if (!replaced) {
            if (ctx->symbol_count >= LDRV_MAX_CTX_SYMBOLS)
                return LINUXDRV_ERR_NOMEM;
            ctx->symbols[ctx->symbol_count++] = syms[i];
        }
    }
    return LINUXDRV_OK;
}

static const struct linuxdrv_symbol *
ldrv_lookup_symbol_with_owner(struct linuxdrv_loader_ctx *ctx,
                              const char *name,
                              struct linuxdrv_loaded_module **out_mod_owner,
                              struct linuxdrv_kbi_provider **out_prov_owner)
{
    struct linuxdrv_loaded_module *m;
    size_t i, p;

    if (out_mod_owner != NULL)
        *out_mod_owner = NULL;
    if (out_prov_owner != NULL)
        *out_prov_owner = NULL;
    if (ctx == NULL || name == NULL)
        return NULL;

    /* 1. Inter-module __ksymtab / __ksymtab_gpl exports from loaded .ko files. */
    for (m = ctx->modules; m != NULL; m = m->next) {
        for (i = 0; i < m->export_count; i++) {
            if (strcmp(m->exports[i].name, name) == 0) {
                if (out_mod_owner != NULL)
                    *out_mod_owner = m;
                return &m->exports[i];
            }
        }
    }

    /* 2. Registered FreeBSD KBI provider modules (core, platform_of, drm, pci, ...). */
    for (p = 0; p < ctx->provider_count; p++) {
        struct linuxdrv_kbi_provider *prov = ctx->providers[p];
        for (i = 0; i < prov->sym_count; i++) {
            if (strcmp(prov->syms[i].name, name) == 0) {
                if (out_prov_owner != NULL)
                    *out_prov_owner = prov;
                return &prov->syms[i];
            }
        }
    }

    /* 3. Ad-hoc per-context symbols. */
    for (i = 0; i < ctx->symbol_count; i++) {
        if (strcmp(ctx->symbols[i].name, name) == 0)
            return &ctx->symbols[i];
    }
    return NULL;
}

const struct linuxdrv_symbol *
linuxdrv_loader_lookup_symbol(const struct linuxdrv_loader_ctx *ctx, const char *name)
{
    return ldrv_lookup_symbol_with_owner(
        (struct linuxdrv_loader_ctx *)(uintptr_t)ctx, name, NULL, NULL);
}

/* ---------------- .modinfo Parser & Policy Checks ---------------- */

static int
ldrv_has_token(const char *haystack, const char *token)
{
    size_t tlen = strlen(token);
    const char *p = haystack;

    while ((p = strstr(p, token)) != NULL) {
        int left_ok = (p == haystack || p[-1] == ' ' || p[-1] == '\t');
        char r = p[tlen];
        int right_ok = (r == '\0' || r == ' ' || r == '\t');
        if (left_ok && right_ok)
            return 1;
        p += tlen;
    }
    return 0;
}

static void
ldrv_parse_modinfo(const uint8_t *sec_bytes, size_t sec_len,
                   struct linuxdrv_modinfo *mi)
{
    size_t off = 0;

    mi->page_shift = 12U; /* Linux default when neither 16k_pages nor 64k_pages is present */
    while (off < sec_len) {
        const char *entry = (const char *)(sec_bytes + off);
        size_t rem = sec_len - off;
        size_t elen = 0;

        while (elen < rem && entry[elen] != '\0')
            elen++;
        if (elen == rem)
            break;
        if (elen > 0) {
            if (strncmp(entry, "name=", 5) == 0)
                ldrv_strlcpy(mi->name, entry + 5, sizeof(mi->name));
            else if (strncmp(entry, "version=", 8) == 0)
                ldrv_strlcpy(mi->version, entry + 8, sizeof(mi->version));
            else if (strncmp(entry, "license=", 8) == 0)
                ldrv_strlcpy(mi->license, entry + 8, sizeof(mi->license));
            else if (strncmp(entry, "vermagic=", 9) == 0)
                ldrv_strlcpy(mi->vermagic, entry + 9, sizeof(mi->vermagic));
            else if (strncmp(entry, "depends=", 8) == 0)
                ldrv_strlcpy(mi->depends, entry + 8, sizeof(mi->depends));
            else if (strncmp(entry, "srcversion=", 11) == 0)
                ldrv_strlcpy(mi->srcversion, entry + 11, sizeof(mi->srcversion));
            else if (strncmp(entry, "description=", 12) == 0)
                ldrv_strlcpy(mi->description, entry + 12, sizeof(mi->description));
            else if (strncmp(entry, "alias=", 6) == 0 &&
                     mi->alias_count < LINUXDRV_MAX_ALIASES) {
                ldrv_strlcpy(mi->aliases[mi->alias_count++], entry + 6,
                             sizeof(mi->aliases[0]));
            }
        }
        off += elen + 1U;
    }

    if (ldrv_has_token(mi->vermagic, "16k_pages"))
        mi->page_shift = 14U;
    else if (ldrv_has_token(mi->vermagic, "64k_pages"))
        mi->page_shift = 16U;
    else
        mi->page_shift = 12U;

    mi->is_smp = (uint8_t)ldrv_has_token(mi->vermagic, "SMP");
    mi->is_preempt = (uint8_t)(ldrv_has_token(mi->vermagic, "preempt") ||
                               ldrv_has_token(mi->vermagic, "preempt_rt"));
    mi->has_modversions = (uint8_t)ldrv_has_token(mi->vermagic, "modversions");
    mi->is_gpl_compatible = (uint8_t)(
        strncmp(mi->license, "GPL", 3) == 0 ||
        strncmp(mi->license, "Dual BSD/GPL", 12) == 0 ||
        strncmp(mi->license, "Dual MIT/GPL", 12) == 0 ||
        strncmp(mi->license, "Dual MPL/GPL", 12) == 0);
}

/* ---------------- PLT Veneers & AArch64 Instruction Patching ---------------- */

static uintptr_t
ldrv_emit_plt_veneer(uint8_t *slot, uint16_t e_machine, uintptr_t target)
{
    if (e_machine == LINUXDRV_EM_AARCH64) {
        uint32_t *insns = (uint32_t *)slot;
#ifdef _KERNEL
        /*
         * FreeBSD arm64 EL1 outbound veneer (32 bytes):
         *   0: d503245f   bti c
         *   4: a9bf7bf2   stp x18, x30, [sp, #-16]!
         *   8: d538d092   mrs x18, tpidr_el1   ; restore FreeBSD pcpu x18
         *  12: 58000090   ldr x16, #16         ; load 64-bit C target @ +24
         *  16: d63f0200   blr x16
         *  20: a8c17bf2   ldp x18, x30, [sp], #16
         *  24: d65f03c0   ret                  ; wait: put literal @ +24 -> ldr #16 from pc=12 is 12+16=28 (8B aligned @ +24!)
         */
        insns[0] = 0xd503245fU; /* bti c */
        insns[1] = 0xa9bf7bf2U; /* stp x18, x30, [sp, #-16]! */
        insns[2] = 0xd538d092U; /* mrs x18, tpidr_el1 */
        insns[3] = 0x58000090U; /* ldr x16, [pc, #16] -> slot + 28? No: 12 + 16 = 28; use #12 -> 12+12=24? Wait: ret is @24, so literal @32! */
        /* Exact 8-byte-aligned literal at slot + 32 (total 40 -> keep 32 bytes using slot+24!):
         *   0: bti c
         *   4: stp x18, x30, [sp, #-16]!
         *   8: mrs x18, tpidr_el1
         *  12: ldr x16, [pc, #12]  ; 12 + 12 = 24!
         *  16: blr x16
         *  20: ldp x18, x30, [sp], #16
         *  24: .quad target        ; Wait: after ldp we still need ret!
         * So put `b +12` over literal or make each PLT slot 48 bytes! Let's make each PLT slot 48 bytes!
         */
        insns[3] = 0x58000090U; /* ldr x16, [pc, #16] -> 12 + 16 = 28? No, #20 -> 12 + 20 = 32! */
        insns[3] = 0x580000a0U; /* imm19 = 5 -> 5*4 = 20 -> 12 + 20 = 32 (8-byte aligned!) */
        insns[4] = 0xd63f0200U; /* blr x16 */
        insns[5] = 0xa8c17bf2U; /* ldp x18, x30, [sp], #16 */
        insns[6] = 0xd65f03c0U; /* ret */
        insns[7] = 0xd503201fU; /* nop (pad to +32) */
        memcpy(slot + 32, &target, sizeof(uint64_t));
#else
        /*
         * EL0 userspace BTI-compatible AArch64 veneer:
         *   0: d503245f   bti c
         *   4: 58000050   ldr x16, [pc, #8]  ; loads 64-bit target from slot + 12? No: 4 + 8 = 12 (4B aligned), use nop so slot + 16 is 8B aligned!
         *   0: d503245f   bti c
         *   4: d503201f   nop
         *   8: 58000050   ldr x16, [pc, #8]  ; 8 + 8 = 16 (8B aligned!)
         *  12: d61f0200   br x16
         *  16: .quad target
         */
        insns[0] = 0xd503245fU; /* bti c */
        insns[1] = 0xd503201fU; /* nop */
        insns[2] = 0x58000050U; /* ldr x16, [pc, #8] -> slot + 16 */
        insns[3] = 0xd61f0200U; /* br x16 */
        memcpy(slot + 16, &target, sizeof(uint64_t));
#endif
        return (uintptr_t)slot;
    }

    /* EM_X86_64: jmp qword ptr [rip + 0]; .quad target (14 bytes) */
    slot[0] = 0xffU;
    slot[1] = 0x25U;
    slot[2] = 0x00U;
    slot[3] = 0x00U;
    slot[4] = 0x00U;
    slot[5] = 0x00U;
    memcpy(slot + 6, &target, sizeof(uint64_t));
    return (uintptr_t)slot;
}

#define LDRV_PLT_SLOT_BYTES 48U

static int
ldrv_patch_aarch64_sysregs(struct linuxdrv_loaded_module *mod,
                           uint8_t *sec_base, size_t sec_size)
{
    size_t off;

    /*
     * Linux arm64 module.lds emits 1-byte placeholder sections (.plt and
     * .text.ftrace_trampoline, sh_size == 1); scan only full 4-byte A64 words.
     */
    for (off = 0; off + 4U <= sec_size; off += 4U) {
        uint32_t insn;
        memcpy(&insn, sec_base + off, sizeof(insn));

        /*
         * Linux arm64 `current` / stack-protector canary read:
         *   mrs xRt, sp_el0  (encoding 0xd5384100 | Rt)
         * Rewrite to PC-relative `adr xRt, <aarch64_task_shim>`:
         *   - Safe in FreeBSD EL1 (never touches FreeBSD's PERTHREAD_SSP sp_el0)
         *   - Safe in EL0 userspace test harnesses (mrs sp_el0 traps SIGILL at EL0)
         */
        if ((insn & 0xffffffe0U) == 0xd5384100U) {
            uint32_t rt = insn & 0x1fU;
            int64_t pc = (int64_t)(uintptr_t)(sec_base + off);
            int64_t dst = (int64_t)(uintptr_t)mod->aarch64_task_shim;
            int64_t delta = dst - pc;
            uint32_t immlo, immhi, adr;

            if (delta < -(1LL << 20) || delta >= (1LL << 20))
                return LINUXDRV_ERR_RANGE;
            immlo = ((uint32_t)delta & 0x3U) << 29;
            immhi = (((uint32_t)delta >> 2) & 0x7ffffU) << 5;
            adr = 0x10000000U | immlo | immhi | rt;
            memcpy(sec_base + off, &adr, sizeof(adr));
            mod->sysreg_patch_count++;
        } else if ((insn & 0xffffffe0U) == 0xd538d080U ||
                   (insn & 0xffffffe0U) == 0xd53cd040U) {
            /*
             * Linux arm64 per-CPU offset read (`mrs xRt, tpidr_el1` / `tpidr_el2`)
             * used in tracepoint helpers: rewrite to `mov xRt, xzr` (CPU 0 offset 0)
             * so Linux per-CPU offsets never dereference FreeBSD's pcpu pointer.
             */
            uint32_t rt = insn & 0x1fU;
            uint32_t mov_zero = 0xd2800000U | rt;
            memcpy(sec_base + off, &mov_zero, sizeof(mov_zero));
            mod->sysreg_patch_count++;
        }
    }
    return LINUXDRV_OK;
}

/* Profiles are produced off-kernel by a disassembler and admitted against the
 * immutable input digest. Only instruction boundaries in this metadata may
 * carry a GS canary translation; immediate/displacement bytes are not scanned
 * as instructions. Every executable section must be covered exactly once.
 */
static int ldrv_x86_prefix(uint8_t b)
{
    return (b>=0x40 && b<=0x4f) || b==0xf0 || b==0xf2 || b==0xf3 ||
        b==0x26 || b==0x2e || b==0x36 || b==0x3e || b==0x64 || b==0x65 || b==0x66 || b==0x67;
}
static int ldrv_patch_x86_guard(struct linuxdrv_loader_ctx *ctx,
    struct linuxdrv_loaded_module *mod,const struct ldrv_elf64_shdr *shdrs,
    uint8_t **addresses,const uint8_t *raw,unsigned section_count,
    const struct ldrv_elf64_sym *symbols,size_t symbol_count,const char *strings,size_t string_size,int verify)
{
    struct ldrv_x86_profile *p;
    uintptr_t guard;
    unsigned i,j,covered=0;
    int protected=0;
    for(p=ctx->x86_profiles;p;p=p->next)if(!strcmp(p->sha256,mod->sha256_hex))break;
    if(mod->e_machine!=LINUXDRV_EM_X86_64)return p ? LINUXDRV_ERR_NOEXEC : 0;
    if(!p) {
        if(!verify)return 0;
        for(i=0;i<symbol_count;i++)if(symbols[i].st_shndx==0) {
            if(symbols[i].st_name>=string_size)return LINUXDRV_ERR_NOEXEC;
            if(!strcmp(strings+symbols[i].st_name,"__stack_chk_fail"))protected=1;
        }
        return protected ? LINUXDRV_ERR_NOEXEC : 0;
    }
#ifdef _KERNEL
    extern long __stack_chk_guard[];
    guard=(uintptr_t)&__stack_chk_guard[0];
    if(!__stack_chk_guard[0])return LINUXDRV_ERR_PERM;
#else
    /* Host tests verify projection only and never execute this kernel address. */
    guard=(uintptr_t)0xffffffff81234560ULL;
#endif
    if((uintptr_t)(int64_t)(int32_t)guard!=guard)return LINUXDRV_ERR_RANGE;
    for(i=0;i<section_count;i++) {
        const struct linuxdrv_x86_section_profile *profile=NULL;
        size_t offset=0;
        if(!(shdrs[i].sh_flags&LDRV_SHF_EXECINSTR) || !shdrs[i].sh_size)continue;
        if(!addresses[i] || shdrs[i].sh_type==LDRV_SHT_NOBITS)return LINUXDRV_ERR_NOEXEC;
        for(j=0;j<p->section_count;j++)if(p->sections[j].section==i)profile=&p->sections[j];
        if(!profile)return LINUXDRV_ERR_NOEXEC;
        covered++;
        for(j=0;j<profile->instruction_count;j++) {
            size_t n=profile->lengths[j],k=0;
            const uint8_t *original;
            uint8_t *mapped;
            int gs=0,fs=0;
            uint32_t displacement;
            if(offset>shdrs[i].sh_size || n>shdrs[i].sh_size-offset)return LINUXDRV_ERR_NOEXEC;
            original=raw+shdrs[i].sh_offset+offset;mapped=addresses[i]+offset;
            while(k<n && ldrv_x86_prefix(original[k])) {
                if(original[k]==0x65)gs=1;
                if(original[k]==0x64)fs=1;
                k++;
            }
            if(k==n || fs)return LINUXDRV_ERR_NOEXEC;
            if(gs) {
                /* mov/sub/xor r64, GS:[absolute 0x28], including R8-R15. */
                if(n!=9 || original[0]!=0x65 || (original[1]!=0x48 && original[1]!=0x4c) ||
                    (original[2]!=0x8b && original[2]!=0x2b && original[2]!=0x33) ||
                    (original[3]&0xc7)!=0x04 || original[4]!=0x25 ||
                    original[5]!=0x28 || original[6] || original[7] || original[8])return LINUXDRV_ERR_NOEXEC;
                if(verify) {
                    memcpy(&displacement,mapped+5,4);
                    if(mapped[0]!=0x2e || memcmp(mapped+1,original+1,4) ||
                        (uintptr_t)(int64_t)(int32_t)displacement!=guard)return LINUXDRV_ERR_NOEXEC;
                }else {
                    /* In long mode CS does not alter this data address.
                     * Preserve instruction length, register and operation. */
                    mapped[0]=0x2e;displacement=(uint32_t)guard;memcpy(mapped+5,&displacement,4);
                    mod->sysreg_patch_count++;
                }
            }
            offset+=n;
        }
        if(offset!=shdrs[i].sh_size)return LINUXDRV_ERR_NOEXEC;
    }
    return covered==p->section_count ? 0 : LINUXDRV_ERR_NOEXEC;
}

/* Compiler branch/entry bindings require a real kernel mitigation lease.
 * An older kernel or a disabled/unsupported hardware policy is a refusal, not
 * an emulated mitigation. Profile registration remains independently required.
 */
static void ldrv_ibrs_release(const struct x86_ibrs_lease_ops *ops)
{
#if defined(_KERNEL) && defined(__amd64__)
    if(ops)ops->release();
#else
    (void)ops;
#endif
}
static int ldrv_ibrs_acquire(struct linuxdrv_loader_ctx *ctx,
    const struct linuxdrv_loaded_module *mod,const struct ldrv_elf64_sym *symbols,
    size_t count,const char *strings,size_t string_size,
    const struct x86_ibrs_lease_ops **result)
{
    struct ldrv_x86_profile *profile;
    size_t i;int needed=0;
    *result=NULL;
    if(mod->e_machine!=LINUXDRV_EM_X86_64)return 0;
    for(i=0;i<count;i++)if(!symbols[i].st_shndx) {
        const char *name;
        if(symbols[i].st_name>=string_size)return LINUXDRV_ERR_NOEXEC;
        name=strings+symbols[i].st_name;
        if(!strcmp(name,"__fentry__") || !strcmp(name,"__x86_return_thunk") ||
            !strncmp(name,"__x86_indirect_thunk_",21))needed=1;
    }
    if(!needed)return 0;
    for(profile=ctx->x86_profiles;profile;profile=profile->next)
        if(!strcmp(profile->sha256,mod->sha256_hex))break;
    if(!profile)return LINUXDRV_ERR_NOEXEC;
#if defined(_KERNEL) && defined(__amd64__)
    if(rcr4()&CR4_CET)return LINUXDRV_ERR_NOSYS; /* Kernel CET is a separate profile. */
    const struct x86_ibrs_lease_ops *ops=(const void *)linker_file_lookup_symbol(
        linker_kernel_file,"x86_ibrs_lease_ops",0);
    if(!ops || ops->magic!=X86_IBRS_LEASE_MAGIC || ops->version!=X86_IBRS_LEASE_VERSION ||
        ops->size!=sizeof(*ops) || ops->reserved || !ops->acquire || !ops->release)
        return LINUXDRV_ERR_NOSYS;
    if(ops->acquire())return LINUXDRV_ERR_PERM;
    *result=ops;return 0;
#else
    return LINUXDRV_ERR_NOSYS;
#endif
}

/* ktime_get_raw must never fall back to an NTP-adjusted uptime. */
static int ldrv_rawclock_require(const struct ldrv_elf64_sym *symbols,size_t count,
    const char *strings,size_t length)
{
    size_t i;int needed=0;
    for(i=0;i<count;i++)if(!symbols[i].st_shndx) {
        size_t offset=symbols[i].st_name;
        if(offset>=length || !memchr(strings+offset,0,length-offset))return LINUXDRV_ERR_NOEXEC;
        if(!strcmp(strings+offset,"ktime_get_raw"))needed=1;
    }
    if(!needed)return 0;
#ifdef _KERNEL
    const struct tc_rawclock_ops *ops=(const void *)linker_file_lookup_symbol(
        linker_kernel_file,"tc_rawclock_ops",0);
    if(ops && ops->magic==TC_RAWCLOCK_MAGIC && ops->version==TC_RAWCLOCK_VERSION &&
        ops->size==sizeof(*ops) && ops->flags==TC_RAWCLOCK_THREAD_IRQ && ops->read_ns && ops->sample)return 0;
#endif
    return LINUXDRV_ERR_NOSYS;
}

/* IRQ control requires both the drain and original-ithread replay APIs. */
static int ldrv_irq_barrier_require(struct linuxdrv_loader_ctx *ctx,
    const struct ldrv_elf64_sym *symbols,size_t count,
    const char *strings,size_t length)
{
    size_t i;int needed=0;
    for(i=0;i<count;i++)if(!symbols[i].st_shndx) {
        size_t offset=symbols[i].st_name;
        const char *name;
        if(offset>=length || !memchr(strings+offset,0,length-offset))return LINUXDRV_ERR_NOEXEC;
        name=strings+offset;
        if(!strcmp(name,"synchronize_irq") || !strcmp(name,"disable_irq") || !strcmp(name,"enable_irq")) {
            const struct linuxdrv_symbol *binding=linuxdrv_loader_lookup_symbol(ctx,name);
            if(!binding || !binding->addr || !binding->is_func || !binding->crc)return LINUXDRV_ERR_NOSYS;
            needed|=!strcmp(name,"synchronize_irq") ? 1 : 3;
        }
    }
    if(!needed)return 0;
#ifdef _KERNEL
    const struct intr_barrier_ops *ops=(const void *)linker_file_lookup_symbol(
        linker_kernel_file,"intr_barrier_ops",0);
    if(!ops || ops->magic!=INTR_BARRIER_MAGIC || ops->version!=INTR_BARRIER_VERSION ||
        ops->size!=sizeof(*ops) || ops->flags!=INTR_BARRIER_FILTER_ITHREAD || !ops->synchronize)
        return LINUXDRV_ERR_NOSYS;
    if(needed&2) {
        const struct intr_replay_ops *replay=(const void *)linker_file_lookup_symbol(
            linker_kernel_file,"intr_replay_ops",0);
        if(!replay || replay->magic!=INTR_REPLAY_MAGIC || replay->version!=INTR_REPLAY_VERSION ||
            replay->size!=sizeof(*replay) || replay->flags!=INTR_REPLAY_EXCLUSIVE_THREADED || !replay->schedule)
            return LINUXDRV_ERR_NOSYS;
    }
    return 0;
#else
    return LINUXDRV_ERR_NOSYS;
#endif
}

/* ---------------- ELF64 Relocation Application ---------------- */

static int
ldrv_apply_aarch64_reloc(uint8_t *place, uint32_t rtype, uint64_t S, int64_t A,
                         uintptr_t plt_addr)
{
    uint64_t P = (uint64_t)(uintptr_t)place;
    int64_t val = (int64_t)S + A;
    uint32_t insn;

    switch (rtype) {
    case R_LDRV_AARCH64_NONE:
    case R_LDRV_AARCH64_NONE2:
        return LINUXDRV_OK;

    case R_LDRV_AARCH64_ABS64: {
        uint64_t v = (uint64_t)val;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_ABS32: {
        uint32_t v;
        if (val < -(1LL << 31) || val >= (1LL << 32))
            return LINUXDRV_ERR_RANGE;
        v = (uint32_t)val;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_ABS16: {
        uint16_t v;
        if (val < -(1LL << 15) || val >= (1LL << 16))
            return LINUXDRV_ERR_RANGE;
        v = (uint16_t)val;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_PREL64: {
        int64_t rel = val - (int64_t)P;
        memcpy(place, &rel, sizeof(rel));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_PREL32: {
        int64_t rel = val - (int64_t)P;
        int32_t v;
        if (rel < -(1LL << 31) || rel >= (1LL << 31))
            return LINUXDRV_ERR_RANGE;
        v = (int32_t)rel;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_PREL16: {
        int64_t rel = val - (int64_t)P;
        int16_t v;
        if (rel < -(1LL << 15) || rel >= (1LL << 15))
            return LINUXDRV_ERR_RANGE;
        v = (int16_t)rel;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_ADR_PREL_LO21: {
        int64_t rel = val - (int64_t)P;
        uint32_t immlo, immhi;
        if (rel < -(1LL << 20) || rel >= (1LL << 20))
            return LINUXDRV_ERR_RANGE;
        memcpy(&insn, place, sizeof(insn));
        immlo = ((uint32_t)rel & 0x3U) << 29;
        immhi = (((uint32_t)rel >> 2) & 0x7ffffU) << 5;
        insn = (insn & 0x9f00001fU) | immlo | immhi;
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_ADR_PREL_PG_HI21: {
        int64_t pg_delta = (((int64_t)((uint64_t)val & ~0xfffULL)) -
                            ((int64_t)(P & ~0xfffULL))) >> 12;
        uint32_t immlo, immhi;
        if (pg_delta < -(1LL << 20) || pg_delta >= (1LL << 20))
            return LINUXDRV_ERR_RANGE;
        memcpy(&insn, place, sizeof(insn));
        immlo = ((uint32_t)pg_delta & 0x3U) << 29;
        immhi = (((uint32_t)pg_delta >> 2) & 0x7ffffU) << 5;
        insn = (insn & 0x9f00001fU) | immlo | immhi;
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_ADD_ABS_LO12_NC:
    case R_LDRV_AARCH64_LDST8_ABS_LO12_NC: {
        uint32_t imm12 = (uint32_t)((uint64_t)val & 0xfffULL);
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xffc003ffU) | (imm12 << 10);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_LDST16_ABS_LO12_NC: {
        uint32_t imm12 = (uint32_t)(((uint64_t)val & 0xfffULL) >> 1);
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xffc003ffU) | (imm12 << 10);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_LDST32_ABS_LO12_NC: {
        uint32_t imm12 = (uint32_t)(((uint64_t)val & 0xfffULL) >> 2);
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xffc003ffU) | (imm12 << 10);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_LDST64_ABS_LO12_NC: {
        uint32_t imm12 = (uint32_t)(((uint64_t)val & 0xfffULL) >> 3);
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xffc003ffU) | (imm12 << 10);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_LDST128_ABS_LO12_NC: {
        uint32_t imm12 = (uint32_t)(((uint64_t)val & 0xfffULL) >> 4);
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xffc003ffU) | (imm12 << 10);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_JUMP26:
    case R_LDRV_AARCH64_CALL26: {
        int64_t rel = val - (int64_t)P;
        if ((rel < -(1LL << 27) || rel >= (1LL << 27)) && plt_addr != 0)
            rel = (int64_t)plt_addr - (int64_t)P;
#ifdef _KERNEL
        /* In EL1 kernel mode, always route external KBI calls via x18-restoring PLT. */
        if (plt_addr != 0)
            rel = (int64_t)plt_addr - (int64_t)P;
#endif
        if ((rel & 3LL) != 0 || rel < -(1LL << 27) || rel >= (1LL << 27))
            return LINUXDRV_ERR_RANGE;
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xfc000000U) | (((uint32_t)(rel >> 2)) & 0x03ffffffU);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_CONDBR19: {
        int64_t rel = val - (int64_t)P;
        if ((rel & 3LL) != 0 || rel < -(1LL << 20) || rel >= (1LL << 20))
            return LINUXDRV_ERR_RANGE;
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xff00001fU) | ((((uint32_t)(rel >> 2)) & 0x7ffffU) << 5);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_TSTBR14: {
        int64_t rel = val - (int64_t)P;
        if ((rel & 3LL) != 0 || rel < -(1LL << 15) || rel >= (1LL << 15))
            return LINUXDRV_ERR_RANGE;
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xfff8001fU) | ((((uint32_t)(rel >> 2)) & 0x3fffU) << 5);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    case R_LDRV_AARCH64_MOVW_UABS_G0:
    case R_LDRV_AARCH64_MOVW_UABS_G0_NC:
    case R_LDRV_AARCH64_MOVW_UABS_G1:
    case R_LDRV_AARCH64_MOVW_UABS_G1_NC:
    case R_LDRV_AARCH64_MOVW_UABS_G2:
    case R_LDRV_AARCH64_MOVW_UABS_G2_NC:
    case R_LDRV_AARCH64_MOVW_UABS_G3: {
        unsigned int shift = 0;
        uint32_t imm16;
        if (rtype == R_LDRV_AARCH64_MOVW_UABS_G1 || rtype == R_LDRV_AARCH64_MOVW_UABS_G1_NC)
            shift = 16;
        else if (rtype == R_LDRV_AARCH64_MOVW_UABS_G2 || rtype == R_LDRV_AARCH64_MOVW_UABS_G2_NC)
            shift = 32;
        else if (rtype == R_LDRV_AARCH64_MOVW_UABS_G3)
            shift = 48;
        imm16 = (uint32_t)(((uint64_t)val >> shift) & 0xffffULL);
        memcpy(&insn, place, sizeof(insn));
        insn = (insn & 0xffe0001fU) | (imm16 << 5);
        memcpy(place, &insn, sizeof(insn));
        return LINUXDRV_OK;
    }

    default:
        return LINUXDRV_ERR_NOEXEC;
    }
}

static int
ldrv_apply_x86_64_reloc(uint8_t *place, uint32_t rtype, uint64_t S, int64_t A,
                        uintptr_t plt_addr)
{
    uint64_t P = (uint64_t)(uintptr_t)place;
    int64_t val = (int64_t)S + A;

    switch (rtype) {
    case R_LDRV_X86_64_NONE:
        return LINUXDRV_OK;

    case R_LDRV_X86_64_64: {
        uint64_t v = (uint64_t)val;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_X86_64_PC32:
    case R_LDRV_X86_64_PLT32: {
        int64_t rel = val - (int64_t)P;
        int32_t v;
        if ((rel < -(1LL << 31) || rel >= (1LL << 31)) &&
            rtype == R_LDRV_X86_64_PLT32 && plt_addr != 0) {
            rel = ((int64_t)plt_addr + A) - (int64_t)P;
        }
        if (rel < -(1LL << 31) || rel >= (1LL << 31))
            return LINUXDRV_ERR_RANGE;
        v = (int32_t)rel;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_X86_64_32: {
        uint32_t v;
        if (val < 0 || val >= (1LL << 32))
            return LINUXDRV_ERR_RANGE;
        v = (uint32_t)val;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_X86_64_32S: {
        int32_t v;
        if (val < -(1LL << 31) || val >= (1LL << 31))
            return LINUXDRV_ERR_RANGE;
        v = (int32_t)val;
        memcpy(place, &v, sizeof(v));
        return LINUXDRV_OK;
    }

    case R_LDRV_X86_64_PC64: {
        int64_t rel = val - (int64_t)P;
        memcpy(place, &rel, sizeof(rel));
        return LINUXDRV_OK;
    }

    default:
        return LINUXDRV_ERR_NOEXEC;
    }
}

/* ---------------- Main ELF64 .ko Loader ---------------- */

struct ldrv_ext_slot {
    uintptr_t resolved_addr;
    uintptr_t plt_addr;
    uint8_t ready;
    uint8_t is_func;
    uint8_t cpu_family_view;
};

/* The short native CPU prefix is not an emulated Linux cpuinfo object.
 * Its only admitted consumer is cmpb $3,boot_cpu_data.x86(%rip). The trailing
 * immediate means RIP=P+5, so addend -4 accesses byte 1. No address-forming,
 * stores, or other field reads belong to this profile. Not a code sandbox. */
static int ldrv_cpu_family_relocation(uint16_t machine,uint32_t type,int64_t addend,
    const struct ldrv_elf64_shdr *section,uint64_t offset,const uint8_t *place)
{
    return machine==LINUXDRV_EM_X86_64 && type==2 && addend==-4 &&
        section->sh_type==LDRV_SHT_PROGBITS && (section->sh_flags&LDRV_SHF_EXECINSTR) &&
        !(section->sh_flags&LDRV_SHF_WRITE) && offset>=2 &&
        offset<section->sh_size && section->sh_size-offset>4 &&
        place[-2]==0x80 && place[-1]==0x3d && place[4]==3;
}

struct ldrv_load_ctx {
    struct linuxdrv_loader_ctx *ctx;
    const uint8_t *raw;
    size_t elf_len;
    uint32_t flags;

    struct ldrv_elf64_ehdr eh;
    const struct ldrv_elf64_shdr *shdrs;
    const char *shstrtab;
    size_t shstr_len;
    const char *strtab;
    size_t strtab_len;
    const struct ldrv_elf64_sym *syms;
    size_t sym_count;

    struct linuxdrv_loaded_module *mod;
    uint8_t *sec_addrs[LINUXDRV_MAX_SECTIONS];
    size_t sec_offs[LINUXDRV_MAX_SECTIONS];
    uint8_t sec_seg[LINUXDRV_MAX_SECTIONS]; /* 0=none, 1=exec, 2=ro, 3=rw */
    struct ldrv_ext_slot *ext_slots;
    struct ldrv_param_binding param_bindings[4];
    struct ldrv_parameters *parameters;
    const struct x86_ibrs_lease_ops *ibrs_ops;

    size_t undef_max;
    size_t plt_area_off;
    size_t mirror_area_off;
    size_t task_shim_off;
    size_t fallback_mod_off;

    int this_mod_sec;
    int ksym_sec;
    int ksym_gpl_sec;
    int kcrc_sec;
    int kcrc_gpl_sec;
    int versions_sec;
    int parameter_sec;
};

static void
ldrv_load_ctx_cleanup(struct ldrv_load_ctx *lc)
{
    ldrv_params_destroy(lc->parameters);
    lc->parameters = NULL;
    ldrv_ibrs_release(lc->ibrs_ops);
    lc->ibrs_ops = NULL;
    if (lc->ext_slots != NULL) {
        LDRV_FREE(lc->ext_slots);
        lc->ext_slots = NULL;
    }
    if (lc->mod != NULL) {
        ldrv_arena_free(lc->mod->arena_base, lc->mod->arena_size);
        LDRV_FREE(lc->mod);
        lc->mod = NULL;
    }
}

static int
ldrv_parse_and_validate_elf(struct ldrv_load_ctx *lc)
{
    const struct ldrv_elf64_shdr *sym_sh = NULL;
    uint16_t i;

    memcpy(&lc->eh, lc->raw, sizeof(lc->eh));
    if (lc->eh.e_ident[0] != 0x7fU || lc->eh.e_ident[1] != 'E' ||
        lc->eh.e_ident[2] != 'L'   || lc->eh.e_ident[3] != 'F' ||
        lc->eh.e_ident[4] != LDRV_ELFCLASS64 ||
        lc->eh.e_ident[5] != LDRV_ELFDATA2LSB ||
        lc->eh.e_type != LDRV_ET_REL) {
        return LINUXDRV_ERR_NOEXEC;
    }
    if (lc->eh.e_machine != LINUXDRV_EM_AARCH64 &&
        lc->eh.e_machine != LINUXDRV_EM_X86_64) {
        return LINUXDRV_ERR_NOEXEC;
    }
    if (lc->eh.e_shentsize != sizeof(struct ldrv_elf64_shdr) ||
        lc->eh.e_shnum == 0 || lc->eh.e_shnum > LINUXDRV_MAX_SECTIONS ||
        lc->eh.e_shstrndx >= lc->eh.e_shnum) {
        return LINUXDRV_ERR_NOEXEC;
    }
    if (lc->eh.e_shoff > lc->elf_len ||
        (size_t)lc->eh.e_shnum * sizeof(struct ldrv_elf64_shdr) >
            lc->elf_len - (size_t)lc->eh.e_shoff) {
        return LINUXDRV_ERR_NOEXEC;
    }

    lc->shdrs = (const struct ldrv_elf64_shdr *)(lc->raw + lc->eh.e_shoff);
    for (i = 0; i < lc->eh.e_shnum; i++) {
        if (lc->shdrs[i].sh_type != LDRV_SHT_NOBITS &&
            lc->shdrs[i].sh_type != LDRV_SHT_NULL) {
            if (lc->shdrs[i].sh_offset > lc->elf_len ||
                lc->shdrs[i].sh_size > lc->elf_len - (size_t)lc->shdrs[i].sh_offset) {
                return LINUXDRV_ERR_NOEXEC;
            }
        }
    }

    if (lc->shdrs[lc->eh.e_shstrndx].sh_type != LDRV_SHT_STRTAB)
        return LINUXDRV_ERR_NOEXEC;
    lc->shstrtab = (const char *)(lc->raw + lc->shdrs[lc->eh.e_shstrndx].sh_offset);
    lc->shstr_len = (size_t)lc->shdrs[lc->eh.e_shstrndx].sh_size;
    if (lc->shstr_len == 0 || lc->shstrtab[lc->shstr_len - 1] != '\0')
        return LINUXDRV_ERR_NOEXEC;

    lc->mod = LDRV_ZALLOC(sizeof(*lc->mod));
    if (lc->mod == NULL)
        return LINUXDRV_ERR_NOMEM;
    lc->mod->ctx = lc->ctx;
    lc->mod->e_machine = lc->eh.e_machine;
    linuxdrv_sha256_hex(lc->raw, lc->elf_len, lc->mod->sha256_hex);

    /* Enforce verified-boot / SHA-256 allowlist policy BEFORE mapping memory. */
    if (!lc->ctx->allow_unsigned &&
        !linuxdrv_loader_is_sha256_allowed(lc->ctx, lc->mod->sha256_hex)) {
        return LINUXDRV_ERR_PERM;
    }

    /* Locate .modinfo, .symtab, .gnu.linkonce.this_module, and __ksymtab* sections. */
    for (i = 0; i < lc->eh.e_shnum; i++) {
        const char *sname;
        if (lc->shdrs[i].sh_name >= lc->shstr_len)
            return LINUXDRV_ERR_NOEXEC;
        sname = lc->shstrtab + lc->shdrs[i].sh_name;
        if (strcmp(sname, ".modinfo") == 0 && lc->shdrs[i].sh_type != LDRV_SHT_NOBITS) {
            ldrv_parse_modinfo(lc->raw + lc->shdrs[i].sh_offset,
                               (size_t)lc->shdrs[i].sh_size, &lc->mod->modinfo);
        } else if (lc->shdrs[i].sh_type == LDRV_SHT_SYMTAB) {
            sym_sh = &lc->shdrs[i];
        } else if (strcmp(sname, ".gnu.linkonce.this_module") == 0) {
            lc->this_mod_sec = (int)i;
        } else if (strcmp(sname, "__ksymtab") == 0) {
            lc->ksym_sec = (int)i;
        } else if (strcmp(sname, "__ksymtab_gpl") == 0) {
            lc->ksym_gpl_sec = (int)i;
        } else if (strcmp(sname, "__kcrctab") == 0) {
            lc->kcrc_sec = (int)i;
        } else if (strcmp(sname, "__kcrctab_gpl") == 0) {
            lc->kcrc_gpl_sec = (int)i;
        } else if (strcmp(sname, "__versions") == 0) {
            lc->versions_sec = (int)i;
        } else if (strcmp(sname, "__param") == 0) {
            if (lc->parameter_sec >= 0 || lc->shdrs[i].sh_type != LDRV_SHT_PROGBITS ||
                !(lc->shdrs[i].sh_flags & LDRV_SHF_ALLOC)) {
                return LINUXDRV_ERR_NOEXEC;
            }
            lc->parameter_sec = (int)i;
        }
    }

    if (sym_sh == NULL || sym_sh->sh_link >= lc->eh.e_shnum ||
        lc->shdrs[sym_sh->sh_link].sh_type != LDRV_SHT_STRTAB ||
        (sym_sh->sh_size % sizeof(struct ldrv_elf64_sym)) != 0) {
        return LINUXDRV_ERR_NOEXEC;
    }
    lc->strtab = (const char *)(lc->raw + lc->shdrs[sym_sh->sh_link].sh_offset);
    lc->strtab_len = (size_t)lc->shdrs[sym_sh->sh_link].sh_size;
    if (lc->strtab_len == 0 || lc->strtab[lc->strtab_len - 1] != '\0')
        return LINUXDRV_ERR_NOEXEC;

    lc->syms = (const struct ldrv_elf64_sym *)(lc->raw + sym_sh->sh_offset);
    lc->sym_count = (size_t)sym_sh->sh_size / sizeof(struct ldrv_elf64_sym);

    if (lc->mod->modinfo.name[0] == '\0')
        ldrv_strlcpy(lc->mod->modinfo.name, "unnamed_linux_kmod",
                     sizeof(lc->mod->modinfo.name));

    /* Fail closed on kernel page-size mismatch (e.g., Pi 5 16k_pages .ko on 4K kernel). */
    if ((lc->flags & LINUXDRV_INIT_IGNORE_VERMAGIC) == 0 &&
        lc->mod->modinfo.page_shift != lc->ctx->target_page_shift) {
        return LINUXDRV_ERR_NOEXEC;
    }

    if (linuxdrv_loader_find_module(lc->ctx, lc->mod->modinfo.name) != NULL)
        return LINUXDRV_ERR_EXIST;

    for (size_t si = 1; si < lc->sym_count; si++) {
        if (lc->syms[si].st_shndx == LDRV_SHN_UNDEF)
            lc->undef_max++;
    }
    return LINUXDRV_OK;
}

static int
ldrv_layout_and_copy_sections(struct ldrv_load_ctx *lc)
{
    struct linuxdrv_loaded_module *mod = lc->mod;
    size_t page_sz, exec_raw = 0, ro_raw = 0, rw_raw = 0;
    uint16_t i;

    /* Lay out SHF_ALLOC sections across [RX], [RO], [RW] (including 0-byte SHF_ALLOC sections so section symbols remain valid). */
    for (i = 0; i < lc->eh.e_shnum; i++) {
        size_t align, sz;
        if ((lc->shdrs[i].sh_flags & LDRV_SHF_ALLOC) == 0)
            continue;
        align = (size_t)lc->shdrs[i].sh_addralign;
        if (align < 8U)
            align = 8U;
        sz = (size_t)lc->shdrs[i].sh_size;
        if ((lc->shdrs[i].sh_flags & LDRV_SHF_EXECINSTR) != 0) {
            exec_raw = ldrv_align_up(exec_raw, align);
            lc->sec_seg[i] = 1;
            lc->sec_offs[i] = exec_raw;
            exec_raw += sz;
        } else if ((lc->shdrs[i].sh_flags & LDRV_SHF_WRITE) == 0) {
            ro_raw = ldrv_align_up(ro_raw, align);
            lc->sec_seg[i] = 2;
            lc->sec_offs[i] = ro_raw;
            ro_raw += sz;
        } else {
            rw_raw = ldrv_align_up(rw_raw, align);
            lc->sec_seg[i] = 3;
            lc->sec_offs[i] = rw_raw;
            rw_raw += sz;
        }
    }

    /* Reserve PLT veneers inside RX, and task_shim + fallback this_module + data mirrors inside RW. */
    exec_raw = ldrv_align_up(exec_raw, 16U);
    lc->plt_area_off = exec_raw;
    exec_raw += (lc->undef_max + 4U) * LDRV_PLT_SLOT_BYTES;

    rw_raw = ldrv_align_up(rw_raw, 64U);
    lc->task_shim_off = rw_raw;
    rw_raw += 4096U;
    if (lc->this_mod_sec < 0) {
        rw_raw = ldrv_align_up(rw_raw, 64U);
        lc->fallback_mod_off = rw_raw;
        rw_raw += 1280U;
    }
    rw_raw = ldrv_align_up(rw_raw, 64U);
    lc->mirror_area_off = rw_raw;
    rw_raw += (lc->undef_max + 4U) * 528U;

    page_sz = ldrv_os_page_size();
    mod->exec_size = ldrv_align_up(exec_raw > 0 ? exec_raw : 16U, page_sz);
    mod->ro_size = (ro_raw > 0) ? ldrv_align_up(ro_raw, page_sz) : 0U;
    mod->rw_size = ldrv_align_up(rw_raw > 0 ? rw_raw : 64U, page_sz);
    mod->arena_size = mod->exec_size + mod->ro_size + mod->rw_size;

    mod->arena_base = ldrv_arena_alloc_rw(mod->arena_size);
    if (mod->arena_base == NULL)
        return LINUXDRV_ERR_NOMEM;
    mod->exec_base = mod->arena_base;
    mod->ro_base = mod->exec_base + mod->exec_size;
    mod->rw_base = mod->ro_base + mod->ro_size;

    /* Copy SHF_ALLOC section payloads into their segment slots. */
    for (i = 0; i < lc->eh.e_shnum; i++) {
        uint8_t *dst = NULL;
        if (lc->sec_seg[i] == 1)
            dst = mod->exec_base + lc->sec_offs[i];
        else if (lc->sec_seg[i] == 2)
            dst = mod->ro_base + lc->sec_offs[i];
        else if (lc->sec_seg[i] == 3)
            dst = mod->rw_base + lc->sec_offs[i];
        else
            continue;

        lc->sec_addrs[i] = dst;
        if (lc->shdrs[i].sh_type != LDRV_SHT_NOBITS && lc->shdrs[i].sh_size > 0)
            memcpy(dst, lc->raw + lc->shdrs[i].sh_offset, (size_t)lc->shdrs[i].sh_size);
    }

    /* Populate AArch64 fake `current` task_struct shim with deterministic stack canary. */
    mod->aarch64_task_shim = mod->rw_base + lc->task_shim_off;
    {
        uint64_t canary = 0x595e9fbd94fda766ULL;
        size_t off;
        for (off = 0x480U; off <= 0x700U; off += sizeof(uint64_t))
            memcpy((uint8_t *)mod->aarch64_task_shim + off, &canary, sizeof(canary));
    }

    if (lc->this_mod_sec >= 0 && lc->sec_addrs[lc->this_mod_sec] != NULL) {
        mod->this_module = lc->sec_addrs[lc->this_mod_sec];
        mod->this_module_size = (size_t)lc->shdrs[lc->this_mod_sec].sh_size;
    } else {
        mod->this_module = mod->rw_base + lc->fallback_mod_off;
        mod->this_module_size = 1280U;
    }

    lc->ext_slots = LDRV_ZALLOC(lc->sym_count * sizeof(*lc->ext_slots));
    if (lc->ext_slots == NULL)
        return LINUXDRV_ERR_NOMEM;
    return LINUXDRV_OK;
}

static int
ldrv_check_modversion_crc(const struct ldrv_load_ctx *lc,
                          const char *sname, uint64_t expected_crc)
{
    const uint8_t *versions;
    size_t n, length;
    int found = 0;

    if (lc->versions_sec < 0 ||
        (lc->flags & LINUXDRV_INIT_IGNORE_MODVERSIONS) != 0) {
        return LINUXDRV_ERR_NOEXEC;
    }
    length = (size_t)lc->shdrs[lc->versions_sec].sh_size;
    if (length % 64 != 0 || lc->shdrs[lc->versions_sec].sh_type == LDRV_SHT_NOBITS)
        return LINUXDRV_ERR_NOEXEC;
    versions = lc->raw + lc->shdrs[lc->versions_sec].sh_offset;
    for (n = 0; n < length; n += 64) {
        uint64_t crc;
        const char *version_name = (const char *)versions + n + 8;
        if (memchr(version_name, 0, 56) == NULL)
            return LINUXDRV_ERR_NOEXEC;
        if (strcmp(version_name, sname) != 0)
            continue;
        memcpy(&crc, versions + n, sizeof(crc));
        if (found || crc != expected_crc)
            return LINUXDRV_ERR_NOEXEC;
        found = 1;
    }
    return found ? LINUXDRV_OK : LINUXDRV_ERR_NOEXEC;
}

static int
ldrv_resolve_external_symbol(struct ldrv_load_ctx *lc,
                             uint32_t sym_idx,
                             const char *sname,
                             int *out_unresolved)
{
    struct linuxdrv_loaded_module *mod = lc->mod;
    struct ldrv_ext_slot *slot = &lc->ext_slots[sym_idx];
    struct linuxdrv_loaded_module *m_owner = NULL;
    struct linuxdrv_kbi_provider *prov_owner = NULL;
    const struct linuxdrv_symbol *ksym;
    int rc;

    *out_unresolved = 0;
    if (strcmp(sname, "__this_module") == 0) {
        slot->resolved_addr = (uintptr_t)mod->this_module;
        slot->is_func = 0;
        slot->ready = 1;
        return LINUXDRV_OK;
    }

    ksym = ldrv_lookup_symbol_with_owner(lc->ctx, sname, &m_owner, &prov_owner);
    if (ksym == NULL) {
        if (mod->unresolved_count == 0)
            ldrv_strlcpy(mod->first_unresolved, sname, sizeof(mod->first_unresolved));
        mod->unresolved_count++;
        *out_unresolved = 1;
        return LINUXDRV_OK;
    }
    if (ksym->is_gpl && !mod->modinfo.is_gpl_compatible)
        return LINUXDRV_ERR_PERM;
    if ((prov_owner && prov_owner->required_machine &&
         prov_owner->required_machine != lc->eh.e_machine) ||
        (ksym->required_machine && ksym->required_machine != lc->eh.e_machine)) {
        return LINUXDRV_ERR_NOEXEC;
    }
    /* A versioned provider accesses Linux structures by a measured ABI. Its
     * genksyms CRC must match, even when an unversioned prototype provider
     * would accept the symbol name. Never guess a PCI/ALSA object layout. */
    if (ksym->crc != 0) {
        rc = ldrv_check_modversion_crc(lc, sname, ksym->crc);
        if (rc != LINUXDRV_OK)
            return rc;
    }
    if (m_owner != NULL && m_owner != mod) {
        uint32_t d, seen = 0;
        for (d = 0; d < mod->dep_module_count; d++) {
            if (mod->dep_modules[d] == m_owner) {
                seen = 1;
                break;
            }
        }
        if (!seen && mod->dep_module_count < LINUXDRV_MAX_MOD_DEPS)
            mod->dep_modules[mod->dep_module_count++] = m_owner;
    }
    if (prov_owner != NULL) {
        uint32_t d, seen = 0;
        for (d = 0; d < mod->dep_provider_count; d++) {
            if (mod->dep_providers[d] == prov_owner) {
                seen = 1;
                break;
            }
        }
        if (!seen && mod->dep_provider_count < LINUXDRV_MAX_PROVIDERS)
            mod->dep_providers[mod->dep_provider_count++] = prov_owner;
    }
    if (strcmp(sname, "boot_cpu_data") == 0 && ksym->data_size == 2) {
        if (ksym->is_func || ksym->crc != LDRV_ABI_CRC_boot_cpu_data ||
            ksym->required_machine != LINUXDRV_EM_X86_64) {
            return LINUXDRV_ERR_NOEXEC;
        }
        slot->cpu_family_view = 1;
    }
    slot->is_func = ksym->is_func;
    if (ksym->is_func) {
        uint8_t *plt_slot = mod->exec_base + lc->plt_area_off +
                            ((size_t)mod->plt_count * LDRV_PLT_SLOT_BYTES);
        uintptr_t v = ldrv_emit_plt_veneer(plt_slot, lc->eh.e_machine, ksym->addr);
        int64_t dist = (int64_t)ksym->addr - (int64_t)(uintptr_t)mod->arena_base;
        mod->plt_count++;
        slot->plt_addr = v;
        /*
         * If the external function is beyond +/-1.75 GiB (e.g., FreeBSD
         * arm64 KVA -> DMAP gap), point non-call function-address
         * relocations (ADRP+ADD, PREL32) at the in-arena BTI veneer too!
         */
        if (dist < -0x70000000LL || dist > 0x70000000LL)
            slot->resolved_addr = v;
        else
            slot->resolved_addr = ksym->addr;
    } else {
        int64_t dist = (int64_t)ksym->addr - (int64_t)(uintptr_t)mod->arena_base;
        if (dist < -0x70000000LL || dist > 0x70000000LL) {
            /* A truncated data object changes its ABI. Refuse
             * large far imports before reading their source. */
            if (ksym->data_size > 512U)
                return LINUXDRV_ERR_NOEXEC;
            uint8_t *mslot = mod->rw_base + lc->mirror_area_off +
                             ((size_t)mod->data_mirror_count * 528U) +
                             (size_t)(ksym->addr & 0xfULL);
            size_t cpsz = ksym->data_size ? ksym->data_size : 64U;
            if (cpsz > 512U)
                cpsz = 512U;
            if (ksym->addr != 0)
                memcpy(mslot, (const void *)ksym->addr, cpsz);
            mod->data_mirror_count++;
            slot->resolved_addr = (uintptr_t)mslot;
        } else {
            slot->resolved_addr = ksym->addr;
        }
    }
    rc = ldrv_param_bind(lc->param_bindings, ksym, slot->resolved_addr);
    if (rc != 0)
        return rc;
    slot->ready = 1;
    return LINUXDRV_OK;
}

static int
ldrv_apply_relocations(struct ldrv_load_ctx *lc)
{
    uint16_t i;
    int rc;

    rc = ldrv_patch_x86_guard(lc->ctx, lc->mod, lc->shdrs, lc->sec_addrs, lc->raw,
                              lc->eh.e_shnum, lc->syms, lc->sym_count, lc->strtab,
                              lc->strtab_len, 0);
    if (rc != 0)
        return rc;

    /* Apply all SHT_RELA relocation sections targeting allocated sections. */
    for (i = 0; i < lc->eh.e_shnum; i++) {
        const struct ldrv_elf64_rela *relas;
        size_t rela_count, r;
        uint32_t target_sec;

        if (lc->shdrs[i].sh_type != LDRV_SHT_RELA)
            continue;
        target_sec = lc->shdrs[i].sh_info;
        if (target_sec >= lc->eh.e_shnum || lc->sec_addrs[target_sec] == NULL)
            continue;
        if ((lc->shdrs[i].sh_size % sizeof(struct ldrv_elf64_rela)) != 0)
            return LINUXDRV_ERR_NOEXEC;
        relas = (const struct ldrv_elf64_rela *)(lc->raw + lc->shdrs[i].sh_offset);
        rela_count = (size_t)lc->shdrs[i].sh_size / sizeof(struct ldrv_elf64_rela);

        for (r = 0; r < rela_count; r++) {
            uint32_t sym_idx = (uint32_t)(relas[r].r_info >> 32);
            uint32_t rtype = (uint32_t)(relas[r].r_info & 0xffffffffULL);
            int64_t addend = relas[r].r_addend;
            const struct ldrv_elf64_sym *sym;
            uint8_t *place;
            uint64_t S = 0;
            uintptr_t plt_addr = 0;

            if (relas[r].r_offset >= lc->shdrs[target_sec].sh_size ||
                sym_idx >= lc->sym_count) {
                return LINUXDRV_ERR_NOEXEC;
            }
            place = lc->sec_addrs[target_sec] + relas[r].r_offset;
            sym = &lc->syms[sym_idx];

            if (sym->st_shndx == LDRV_SHN_UNDEF) {
                const char *sname;
                if (sym->st_name >= lc->strtab_len)
                    return LINUXDRV_ERR_NOEXEC;
                sname = lc->strtab + sym->st_name;
                if (!lc->ext_slots[sym_idx].ready) {
                    int unresolved = 0;
                    rc = ldrv_resolve_external_symbol(lc, sym_idx, sname, &unresolved);
                    if (rc != LINUXDRV_OK)
                        return rc;
                    if (unresolved)
                        continue;
                }
                if (lc->ext_slots[sym_idx].cpu_family_view &&
                    !ldrv_cpu_family_relocation(lc->eh.e_machine, rtype, addend,
                        &lc->shdrs[target_sec], relas[r].r_offset, place)) {
                    return LINUXDRV_ERR_NOEXEC;
                }
                S = (uint64_t)lc->ext_slots[sym_idx].resolved_addr;
                plt_addr = lc->ext_slots[sym_idx].plt_addr;
            } else if (sym->st_shndx == LDRV_SHN_ABS) {
                S = sym->st_value;
            } else if (sym->st_shndx < lc->eh.e_shnum &&
                       lc->sec_addrs[sym->st_shndx] != NULL) {
                S = (uint64_t)(uintptr_t)lc->sec_addrs[sym->st_shndx] + sym->st_value;
            } else {
                return LINUXDRV_ERR_NOEXEC;
            }

            if (lc->eh.e_machine == LINUXDRV_EM_AARCH64)
                rc = ldrv_apply_aarch64_reloc(place, rtype, S, addend, plt_addr);
            else
                rc = ldrv_apply_x86_64_reloc(place, rtype, S, addend, plt_addr);
            if (rc != LINUXDRV_OK)
                return rc;
            lc->mod->reloc_count++;
        }
    }

    if (lc->mod->unresolved_count > 0)
        return LINUXDRV_ERR_NOENT;

    /* Recheck final code and the actual address, catching overlapping
     * relocations that alter the admitted comparison or its displacement. */
    for (i = 0; i < lc->eh.e_shnum; i++) {
        const struct ldrv_elf64_rela *entries;
        size_t count, j;
        uint32_t target;

        if (lc->shdrs[i].sh_type != LDRV_SHT_RELA)
            continue;
        target = lc->shdrs[i].sh_info;
        if (target >= lc->eh.e_shnum || !lc->sec_addrs[target])
            continue;
        entries = (const struct ldrv_elf64_rela *)(lc->raw + lc->shdrs[i].sh_offset);
        count = (size_t)lc->shdrs[i].sh_size / sizeof(*entries);
        for (j = 0; j < count; j++) {
            uint32_t index = (uint32_t)(entries[j].r_info >> 32);
            uint8_t *p;
            int32_t displacement;

            if (!lc->ext_slots[index].cpu_family_view)
                continue;
            p = lc->sec_addrs[target] + entries[j].r_offset;
            if (!ldrv_cpu_family_relocation(lc->eh.e_machine, (uint32_t)entries[j].r_info,
                    entries[j].r_addend, &lc->shdrs[target], entries[j].r_offset, p)) {
                return LINUXDRV_ERR_NOEXEC;
            }
            memcpy(&displacement, p, sizeof(displacement));
            if ((uintptr_t)p + 5 + (uintptr_t)(intptr_t)displacement !=
                lc->ext_slots[index].resolved_addr + 1) {
                return LINUXDRV_ERR_NOEXEC;
            }
        }
    }
    return LINUXDRV_OK;
}

static int
ldrv_patch_and_harvest_exports(struct ldrv_load_ctx *lc)
{
    struct linuxdrv_loaded_module *mod = lc->mod;
    uint16_t i;

    /* Patch AArch64 privileged system-register reads in executable sections. */
    if (lc->eh.e_machine == LINUXDRV_EM_AARCH64) {
        for (i = 0; i < lc->eh.e_shnum; i++) {
            if (lc->sec_seg[i] == 1 && lc->sec_addrs[i] != NULL) {
                int rc = ldrv_patch_aarch64_sysregs(mod, lc->sec_addrs[i],
                                                    (size_t)lc->shdrs[i].sh_size);
                if (rc != LINUXDRV_OK)
                    return rc;
            }
        }
    }

    /* Locate init_module / cleanup_module entry points via .symtab. */
    for (size_t si = 1; si < lc->sym_count; si++) {
        const char *sname;
        uint8_t stype = lc->syms[si].st_info & 0xfU;
        if (lc->syms[si].st_name >= lc->strtab_len ||
            lc->syms[si].st_shndx >= lc->eh.e_shnum ||
            lc->sec_addrs[lc->syms[si].st_shndx] == NULL) {
            continue;
        }
        sname = lc->strtab + lc->syms[si].st_name;
        if (strcmp(sname, "init_module") == 0 &&
            (stype == LDRV_STT_FUNC || stype == LDRV_STT_NOTYPE)) {
            mod->init_fn = (int (*)(void))(uintptr_t)(
                lc->sec_addrs[lc->syms[si].st_shndx] + lc->syms[si].st_value);
        } else if (strcmp(sname, "cleanup_module") == 0 &&
                   (stype == LDRV_STT_FUNC || stype == LDRV_STT_NOTYPE)) {
            mod->exit_fn = (void (*)(void))(uintptr_t)(
                lc->sec_addrs[lc->syms[si].st_shndx] + lc->syms[si].st_value);
        }
    }

    /* Harvest inter-module __ksymtab / __ksymtab_gpl PREL32 exports. */
    for (int pass = 0; pass < 2; pass++) {
        int sidx = (pass == 0) ? lc->ksym_sec : lc->ksym_gpl_sec;
        int cidx = (pass == 0) ? lc->kcrc_sec : lc->kcrc_gpl_sec;
        size_t nents, e;
        const struct ldrv_kernel_symbol_prel32 *ents;
        const uint32_t *crcs = NULL;

        if (sidx < 0 || lc->sec_addrs[sidx] == NULL)
            continue;
        if ((lc->shdrs[sidx].sh_size % sizeof(struct ldrv_kernel_symbol_prel32)) != 0)
            continue;
        ents = (const struct ldrv_kernel_symbol_prel32 *)(const void *)lc->sec_addrs[sidx];
        nents = (size_t)lc->shdrs[sidx].sh_size / sizeof(struct ldrv_kernel_symbol_prel32);
        if (cidx >= 0 && lc->sec_addrs[cidx] != NULL &&
            lc->shdrs[cidx].sh_size >= nents * sizeof(uint32_t)) {
            crcs = (const uint32_t *)(const void *)lc->sec_addrs[cidx];
        }
        for (e = 0; e < nents && mod->export_count < LINUXDRV_MAX_EXPORTS; e++) {
            uintptr_t val_addr = (uintptr_t)((int64_t)(uintptr_t)&ents[e].value_offset +
                                             (int64_t)ents[e].value_offset);
            const char *exp_name = (const char *)((int64_t)(uintptr_t)&ents[e].name_offset +
                                                  (int64_t)ents[e].name_offset);
            uint8_t is_fn = (val_addr >= (uintptr_t)mod->exec_base &&
                             val_addr < (uintptr_t)(mod->exec_base + mod->exec_size)) ? 1U : 0U;
            struct linuxdrv_symbol *dst = &mod->exports[mod->export_count++];
            dst->required_machine = mod->e_machine;
            dst->name = exp_name;
            dst->addr = val_addr;
            dst->crc = (crcs != NULL) ? crcs[e] : 0U;
            dst->is_func = is_fn;
            dst->is_gpl = (uint8_t)(pass == 1);
            dst->data_size = 64U;
        }
    }
    return LINUXDRV_OK;
}

static int
ldrv_verify_and_finalize(struct ldrv_load_ctx *lc,
                         const char *uargs,
                         struct linuxdrv_loaded_module **out_mod)
{
    struct linuxdrv_loaded_module *mod = lc->mod;
    uint32_t d;
    int rc;

    /* Relocations must not overwrite a guard binding after it was checked. */
    rc = ldrv_patch_x86_guard(lc->ctx, mod, lc->shdrs, lc->sec_addrs, lc->raw,
                              lc->eh.e_shnum, lc->syms, lc->sym_count, lc->strtab,
                              lc->strtab_len, 1);
    if (rc != 0)
        return rc;

    rc = ldrv_irq_barrier_require(lc->ctx, lc->syms, lc->sym_count, lc->strtab,
                                  lc->strtab_len);
    if (rc != 0)
        return rc;
    rc = ldrv_rawclock_require(lc->syms, lc->sym_count, lc->strtab, lc->strtab_len);
    if (rc != 0)
        return rc;
    rc = ldrv_ibrs_acquire(lc->ctx, mod, lc->syms, lc->sym_count, lc->strtab,
                           lc->strtab_len, &lc->ibrs_ops);
    if (rc != 0)
        return rc;

    rc = ldrv_params_prepare(mod,
                             lc->parameter_sec < 0 ? NULL : lc->sec_addrs[lc->parameter_sec],
                             lc->parameter_sec < 0 ? 0 : (size_t)lc->shdrs[lc->parameter_sec].sh_size,
                             uargs, lc->param_bindings, &lc->parameters);
    if (rc != 0)
        return rc;

    /* Enforce strict W^X page permissions and synchronize I-cache before execution. */
    rc = ldrv_arena_protect_wx(mod);
    if (rc != LINUXDRV_OK)
        return rc;

    LDRV_FREE(lc->ext_slots);
    lc->ext_slots = NULL;

    if ((lc->flags & LINUXDRV_LOAD_DRY_RUN) != 0) {
        ldrv_load_ctx_cleanup(lc);
        return LINUXDRV_OK;
    }

    rc = callback_register(mod, lc->ibrs_ops, lc->parameters);
    if (rc != 0)
        return rc;
    lc->parameters = NULL;
    lc->ibrs_ops = NULL; /* callback registry owns the lease through final cleanup */

    /* Acquire refcounts on provider modules and exported .ko dependencies now that load succeeded. */
    for (d = 0; d < mod->dep_module_count; d++)
        mod->dep_modules[d]->refcount++;
    for (d = 0; d < mod->dep_provider_count; d++)
        mod->dep_providers[d]->active_modules++;

    mod->state = LINUXDRV_MOD_RELOCATED;
    mod->next = lc->ctx->modules;
    lc->ctx->modules = mod;
    lc->mod = NULL;
    if (out_mod != NULL)
        *out_mod = mod;
    return LINUXDRV_OK;
}

int
linuxdrv_elf_load_buffer(struct linuxdrv_loader_ctx *ctx,
                         const void *elf_bytes,
                         size_t elf_len,
                         const char *uargs,
                         uint32_t flags,
                         struct linuxdrv_loaded_module **out_mod)
{
    struct ldrv_load_ctx lc;
    int rc;

    if (out_mod != NULL)
        *out_mod = NULL;
    if (ctx == NULL || elf_bytes == NULL || elf_len < sizeof(struct ldrv_elf64_ehdr))
        return LINUXDRV_ERR_INVAL;

    memset(&lc, 0, sizeof(lc));
    lc.ctx = ctx;
    lc.raw = (const uint8_t *)elf_bytes;
    lc.elf_len = elf_len;
    lc.flags = flags;
    lc.this_mod_sec = -1;
    lc.ksym_sec = -1;
    lc.ksym_gpl_sec = -1;
    lc.kcrc_sec = -1;
    lc.kcrc_gpl_sec = -1;
    lc.versions_sec = -1;
    lc.parameter_sec = -1;

    rc = ldrv_parse_and_validate_elf(&lc);
    if (rc == LINUXDRV_OK)
        rc = ldrv_layout_and_copy_sections(&lc);
    if (rc == LINUXDRV_OK)
        rc = ldrv_apply_relocations(&lc);
    if (rc == LINUXDRV_OK)
        rc = ldrv_patch_and_harvest_exports(&lc);
    if (rc == LINUXDRV_OK)
        rc = ldrv_verify_and_finalize(&lc, uargs, out_mod);
    if (rc != LINUXDRV_OK)
        ldrv_load_ctx_cleanup(&lc);
    return rc;
}

uintptr_t
linuxdrv_module_find_symbol(const struct linuxdrv_loaded_module *mod,
                            const char *name)
{
    uint32_t i;

    if (mod == NULL || name == NULL)
        return 0;
    for (i = 0; i < mod->export_count; i++) {
        if (strcmp(mod->exports[i].name, name) == 0)
            return mod->exports[i].addr;
    }
    return 0;
}

int
linuxdrv_module_init_run(struct linuxdrv_loaded_module *mod)
{
    int rc;

    if (mod == NULL)
        return LINUXDRV_ERR_INVAL;
    if (mod->state == LINUXDRV_MOD_LIVE)
        return LINUXDRV_ERR_EXIST;
    if (mod->state != LINUXDRV_MOD_RELOCATED)
        return LINUXDRV_ERR_BUSY;
    if (mod->e_machine != linuxdrv_host_elf_machine())
        return LINUXDRV_ERR_NOEXEC;

    callback_reopen(mod);
    {
        struct linuxdrv_callback_ref *ref;
        struct ldrv_parameters *parameters=NULL;
        callback_lock();
        for(ref=callback_registry;ref;ref=ref->next)if(ref->module==mod) {
            parameters=ref->parameters;break;
        }
        callback_unlock();
        rc=ldrv_params_apply(parameters,mod->modinfo.name);
        if(rc)return rc;
    }
    if (mod->init_fn == NULL) {
        /* Pure helper modules (e.g. drm_shmem_helper.ko, drm_dma_helper.ko) have no init_module. */
        mod->state = LINUXDRV_MOD_LIVE;
        return LINUXDRV_OK;
    }

    rc = (int)(int32_t)linuxdrv_call0((const void *)(uintptr_t)mod->init_fn);
    if (rc == 0)
        mod->state = LINUXDRV_MOD_LIVE;
    return rc;
}

static int module_prepare_unload(struct linuxdrv_loaded_module *mod)
{
    struct linuxdrv_kbi_provider *ordered[LINUXDRV_MAX_PROVIDERS];
    int priorities[LINUXDRV_MAX_PROVIDERS];
    uint32_t i,j;
    /* Stable ordering keeps existing equal-priority behavior. Native child
     * buses can quiesce before a Core provider retires their parent images. */
    if(mod->dep_provider_count>LINUXDRV_MAX_PROVIDERS)return LINUXDRV_ERR_INVAL;
    for(i=0;i<mod->dep_provider_count;i++) {
        struct linuxdrv_kbi_provider *p=mod->dep_providers[i];
        int priority=unload_priority(p);
        for(j=i;j && priorities[j-1]<priority;j--) {
            priorities[j]=priorities[j-1];ordered[j]=ordered[j-1];
        }
        priorities[j]=priority;ordered[j]=p;
    }
    for (i = 0; i < mod->dep_provider_count; i++) {
        struct linuxdrv_kbi_provider *p = ordered[i];
        if (p->prepare_unload) {
            int error = p->prepare_unload(mod);
            if (error) return error;
        }
    }
    return 0;
}

int
linuxdrv_module_exit_run(struct linuxdrv_loaded_module *mod)
{
    int error;
    if (mod == NULL) return LINUXDRV_ERR_INVAL;
    if (mod->state == LINUXDRV_MOD_UNLOADING) {
        int error = callback_close(mod);
        if (error == 0) mod->state = LINUXDRV_MOD_RELOCATED;
        return error;
    }
    if (mod->state != LINUXDRV_MOD_LIVE) return LINUXDRV_ERR_INVAL;
    error = module_prepare_unload(mod);
    if (error != 0) return error;
    mod->state = LINUXDRV_MOD_UNLOADING;
    if (mod->exit_fn != NULL && mod->e_machine == linuxdrv_host_elf_machine())
        (void)linuxdrv_call0((const void *)(uintptr_t)mod->exit_fn);
    if (callback_close(mod) != 0)
        return LINUXDRV_ERR_BUSY;
    mod->state = LINUXDRV_MOD_RELOCATED;
    return LINUXDRV_OK;
}

int
linuxdrv_module_unload(struct linuxdrv_loaded_module *mod)
{
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module **pp;
    int exited = 0;

    if (mod == NULL || mod->ctx == NULL)
        return LINUXDRV_ERR_INVAL;
    if (mod->refcount > 0)
        return LINUXDRV_ERR_BUSY;

    ctx = mod->ctx;
    if (mod->state == LINUXDRV_MOD_LIVE) {
        int error = linuxdrv_module_exit_run(mod);
        if (error) return error;
        exited = 1;
    }

    if (!exited && mod->state == LINUXDRV_MOD_RELOCATED) {
        /* A failed initializer may already have registered native resources.
         * Providers must be able to refuse or detach them before code is freed.
         * The foreign exit function is not called after failed initialization. */
        int error = module_prepare_unload(mod);
        if (error != 0) return error;
    }

    /* Also covers failed initialization and a previous exit with callbacks
     * still draining. Never invoke exit twice and never free their code. */
    {
        int error;
        mod->state = LINUXDRV_MOD_UNLOADING;
        error = callback_close(mod);
        if (error != 0) return error;
    }

    for (pp = &ctx->modules; *pp != NULL; pp = &(*pp)->next) {
        if (*pp == mod) {
            *pp = mod->next;
            break;
        }
    }
    callback_forget(mod);
    {
        uint32_t d;
        for (d = 0; d < mod->dep_module_count; d++) {
            if (mod->dep_modules[d] != NULL && mod->dep_modules[d]->refcount > 0)
                mod->dep_modules[d]->refcount--;
        }
        for (d = 0; d < mod->dep_provider_count; d++) {
            if (mod->dep_providers[d] != NULL && mod->dep_providers[d]->active_modules > 0)
                mod->dep_providers[d]->active_modules--;
        }
    }
    ldrv_arena_free(mod->arena_base, mod->arena_size);
    LDRV_FREE(mod);
    return LINUXDRV_OK;
}

struct linuxdrv_loaded_module *
linuxdrv_loader_find_module(const struct linuxdrv_loader_ctx *ctx, const char *name)
{
    struct linuxdrv_loaded_module *m;

    if (ctx == NULL || name == NULL)
        return NULL;
    for (m = ctx->modules; m != NULL; m = m->next) {
        if (strcmp(m->modinfo.name, name) == 0)
            return m;
    }
    return NULL;
}

uint32_t
linuxdrv_loader_module_count(const struct linuxdrv_loader_ctx *ctx)
{
    const struct linuxdrv_loaded_module *m;
    uint32_t n = 0;

    if (ctx == NULL)
        return 0;
    for (m = ctx->modules; m != NULL; m = m->next)
        n++;
    return n;
}
