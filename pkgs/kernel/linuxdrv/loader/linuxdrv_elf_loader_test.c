/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Unit & Live Native Execution Tests for //pkgs/kernel/linuxdrv/loader.
 *
 * Synthesizes valid relocatable ELF64 .ko images in memory for both EM_AARCH64
 * and EM_X86_64 to test:
 *   1. Fail-closed Verified Boot / SHA-256 allowlist & GPL symbol enforcement.
 *   2. Fail-closed 16k_pages / 64k_pages vermagic rejection on 4K-page kernels.
 *   3. Modular KBI provider registration, active-module refcounting
 *      (LINUXDRV_ERR_BUSY while a .ko uses a provider), and clean unregister.
 *   4. Cross-architecture ELF64 relocation, PLT veneers, and AArch64 SP_EL0 /
 *      TPIDR_EL1 instruction rewriting.
 *   5. Live W^X execution of init_module() & cleanup_module() on the host CPU
 *      (including AArch64 x18 clobber preservation + SP_EL0 canary reads).
 *   6. Inter-module __ksymtab_gpl PREL32 symbol export/import chaining and
 *      dependency refcounting (LINUXDRV_ERR_BUSY on exporter unload while in use).
 */

#include "../include/linuxdrv_loader.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sched.h>

static int g_host_callback_sum;

static int
host_kbi_add_hook(int x)
{
    g_host_callback_sum += x;
    return 0;
}

struct t_ehdr {
    uint8_t  e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
};

struct t_shdr {
    uint32_t sh_name, sh_type;
    uint64_t sh_flags, sh_addr, sh_offset, sh_size;
    uint32_t sh_link, sh_info;
    uint64_t sh_addralign, sh_entsize;
};

struct t_sym {
    uint32_t st_name;
    uint8_t  st_info, st_other;
    uint16_t st_shndx;
    uint64_t st_value, st_size;
};

struct t_rela {
    uint64_t r_offset, r_info;
    int64_t  r_addend;
};

static size_t
build_synthetic_ko(uint8_t *buf, size_t cap, uint16_t e_machine,
                   const char *mod_name, const char *license,
                   const char *vermagic, const char *ext_sym,
                   const char *exp_sym)
{
    uint8_t text[64];
    size_t text_len = 64;
    struct t_rela rela_text[1];
    struct t_rela rela_ksym[2];
    char modinfo[384];
    size_t modinfo_len = 0;
    char ksym_strings[64];
    size_t ksym_strings_len = 1;
    uint8_t ksymtab[12];
    struct t_sym syms[6];
    char strtab[256];
    size_t strtab_len = 1;
    const char shstrtab[] =
        "\0.text\0.rela.text\0.modinfo\0__ksymtab_gpl\0.rela__ksymtab_gpl\0"
        "__ksymtab_strings\0.symtab\0.strtab\0.shstrtab";
    struct t_ehdr eh;
    struct t_shdr sh[10];
    size_t off = 0;

    assert(cap >= 4096);
    memset(buf, 0, cap);
    memset(text, 0, sizeof(text));
    memset(rela_text, 0, sizeof(rela_text));
    memset(rela_ksym, 0, sizeof(rela_ksym));
    memset(ksymtab, 0, sizeof(ksymtab));
    memset(ksym_strings, 0, sizeof(ksym_strings));
    memset(syms, 0, sizeof(syms));
    memset(strtab, 0, sizeof(strtab));
    memset(&eh, 0, sizeof(eh));
    memset(sh, 0, sizeof(sh));

    if (e_machine == LINUXDRV_EM_AARCH64) {
        uint32_t *in = (uint32_t *)text;
        in[0] = 0xa9bf7bfdU;
        in[1] = 0xd5384109U; /* mrs x9, sp_el0 */
        in[2] = 0xf942c92aU; /* ldr x10, [x9, #0x590] */
        in[3] = 0xd538d08bU; /* mrs x11, tpidr_el1 */
        in[4] = 0xd2999992U; /* mov x18, #0xcccc */
        in[5] = 0x52800540U; /* mov w0, #42 */
        in[6] = 0x94000000U; /* bl ext_sym */
        in[7] = 0xa8c17bfdU;
        in[8] = 0xd65f03c0U; /* ret */
        in[9] = 0xd65f03c0U;
        rela_text[0].r_offset = 24;
        rela_text[0].r_info = (4ULL << 32) | 283ULL;
        rela_text[0].r_addend = 0;
    } else {
        text[0] = 0x50U;
        text[1] = 0xbfU; text[2] = 42U;
        text[6] = 0xe8U;
        text[11] = 0x5aU;
        text[12] = 0xc3U;
        text[36] = 0xc3U;
        rela_text[0].r_offset = 7;
        rela_text[0].r_info = (4ULL << 32) | 4ULL;
        rela_text[0].r_addend = -4;
    }

    modinfo_len += (size_t)snprintf(modinfo + modinfo_len, sizeof(modinfo) - modinfo_len,
                                    "name=%s", mod_name) + 1U;
    modinfo_len += (size_t)snprintf(modinfo + modinfo_len, sizeof(modinfo) - modinfo_len,
                                    "license=%s", license) + 1U;
    modinfo_len += (size_t)snprintf(modinfo + modinfo_len, sizeof(modinfo) - modinfo_len,
                                    "vermagic=%s", vermagic) + 1U;

    syms[1].st_info = (0U << 4) | 3U;
    syms[1].st_shndx = 1;

    uint32_t nm_init = (uint32_t)strtab_len;
    strtab_len += (size_t)snprintf(strtab + strtab_len, sizeof(strtab) - strtab_len, "init_module") + 1U;
    syms[2].st_name = nm_init;
    syms[2].st_info = (1U << 4) | 2U;
    syms[2].st_shndx = 1;
    syms[2].st_value = 0;

    uint32_t nm_exit = (uint32_t)strtab_len;
    strtab_len += (size_t)snprintf(strtab + strtab_len, sizeof(strtab) - strtab_len, "cleanup_module") + 1U;
    syms[3].st_name = nm_exit;
    syms[3].st_info = (1U << 4) | 2U;
    syms[3].st_shndx = 1;
    syms[3].st_value = 36;

    uint32_t nm_ext = (uint32_t)strtab_len;
    strtab_len += (size_t)snprintf(strtab + strtab_len, sizeof(strtab) - strtab_len, "%s", ext_sym) + 1U;
    syms[4].st_name = nm_ext;
    syms[4].st_info = (1U << 4) | 0U;
    syms[4].st_shndx = 0;

    syms[5].st_info = (0U << 4) | 3U;
    syms[5].st_shndx = 6;

    if (exp_sym != NULL) {
        ksym_strings_len = (size_t)snprintf(ksym_strings, sizeof(ksym_strings), "%s", exp_sym) + 1U;
        uint64_t prel32 = (e_machine == LINUXDRV_EM_AARCH64) ? 261ULL : 2ULL;
        rela_ksym[0].r_offset = 0;
        rela_ksym[0].r_info = (2ULL << 32) | prel32;
        rela_ksym[0].r_addend = 0;
        rela_ksym[1].r_offset = 4;
        rela_ksym[1].r_info = (5ULL << 32) | prel32;
        rela_ksym[1].r_addend = 0;
    }

    off = sizeof(eh);
    size_t text_off = off; memcpy(buf + off, text, text_len); off += text_len;
    off = (off + 7U) & ~7U;
    size_t rtext_off = off; memcpy(buf + off, rela_text, sizeof(rela_text)); off += sizeof(rela_text);
    size_t mod_off = off; memcpy(buf + off, modinfo, modinfo_len); off += modinfo_len;
    off = (off + 7U) & ~7U;
    size_t ksym_off = off; memcpy(buf + off, ksymtab, sizeof(ksymtab)); off += sizeof(ksymtab);
    off = (off + 7U) & ~7U;
    size_t rksym_off = off; memcpy(buf + off, rela_ksym, sizeof(rela_ksym)); off += sizeof(rela_ksym);
    size_t kstr_off = off; memcpy(buf + off, ksym_strings, ksym_strings_len); off += ksym_strings_len;
    off = (off + 7U) & ~7U;
    size_t sym_off = off; memcpy(buf + off, syms, sizeof(syms)); off += sizeof(syms);
    size_t str_off = off; memcpy(buf + off, strtab, strtab_len); off += strtab_len;
    size_t shstr_off = off; memcpy(buf + off, shstrtab, sizeof(shstrtab)); off += sizeof(shstrtab);
    off = (off + 7U) & ~7U;
    size_t sh_off = off;

    sh[1].sh_name = 1;  sh[1].sh_type = 1; sh[1].sh_flags = 0x6; sh[1].sh_offset = text_off;  sh[1].sh_size = text_len; sh[1].sh_addralign = 8;
    sh[2].sh_name = 7;  sh[2].sh_type = 4; sh[2].sh_flags = 0;   sh[2].sh_offset = rtext_off; sh[2].sh_size = sizeof(rela_text); sh[2].sh_link = 7; sh[2].sh_info = 1; sh[2].sh_addralign = 8; sh[2].sh_entsize = 24;
    sh[3].sh_name = 18; sh[3].sh_type = 1; sh[3].sh_flags = 0;   sh[3].sh_offset = mod_off;   sh[3].sh_size = modinfo_len; sh[3].sh_addralign = 1;
    sh[4].sh_name = 27; sh[4].sh_type = 1; sh[4].sh_flags = exp_sym ? 0x2ULL : 0ULL; sh[4].sh_offset = ksym_off; sh[4].sh_size = exp_sym ? sizeof(ksymtab) : 0; sh[4].sh_addralign = 4;
    sh[5].sh_name = 41; sh[5].sh_type = 4; sh[5].sh_flags = 0;   sh[5].sh_offset = rksym_off; sh[5].sh_size = exp_sym ? sizeof(rela_ksym) : 0; sh[5].sh_link = 7; sh[5].sh_info = 4; sh[5].sh_addralign = 8; sh[5].sh_entsize = 24;
    sh[6].sh_name = 60; sh[6].sh_type = 1; sh[6].sh_flags = 0x2; sh[6].sh_offset = kstr_off;  sh[6].sh_size = ksym_strings_len; sh[6].sh_addralign = 1;
    sh[7].sh_name = 78; sh[7].sh_type = 2; sh[7].sh_flags = 0;   sh[7].sh_offset = sym_off;   sh[7].sh_size = sizeof(syms); sh[7].sh_link = 8; sh[7].sh_info = 2; sh[7].sh_addralign = 8; sh[7].sh_entsize = 24;
    sh[8].sh_name = 86; sh[8].sh_type = 3; sh[8].sh_flags = 0;   sh[8].sh_offset = str_off;   sh[8].sh_size = strtab_len; sh[8].sh_addralign = 1;
    sh[9].sh_name = 94; sh[9].sh_type = 3; sh[9].sh_flags = 0;   sh[9].sh_offset = shstr_off; sh[9].sh_size = sizeof(shstrtab); sh[9].sh_addralign = 1;

    memcpy(buf + sh_off, sh, sizeof(sh));
    off += sizeof(sh);

    eh.e_ident[0] = 0x7fU; eh.e_ident[1] = 'E'; eh.e_ident[2] = 'L'; eh.e_ident[3] = 'F';
    eh.e_ident[4] = 2U; eh.e_ident[5] = 1U; eh.e_ident[6] = 1U;
    eh.e_type = 1U;
    eh.e_machine = e_machine;
    eh.e_version = 1U;
    eh.e_shoff = sh_off;
    eh.e_ehsize = sizeof(eh);
    eh.e_shentsize = sizeof(sh[0]);
    eh.e_shnum = 10U;
    eh.e_shstrndx = 9U;
    memcpy(buf, &eh, sizeof(eh));
    return off;
}

/* Attach a real Linux modversion record without changing the ELF fixture's
 * relocation or executable code. */
static size_t
add_version(uint8_t *buf, size_t used, const char *name, uint64_t crc)
{
    struct t_ehdr eh;
    struct t_shdr sh[11];
    size_t names, record, table;
    memcpy(&eh, buf, sizeof(eh));
    assert(eh.e_shnum == 10);
    memset(sh, 0, sizeof(sh));
    memcpy(sh, buf + eh.e_shoff, 10 * sizeof(sh[0]));
    names = used;
    memcpy(buf + names, buf + sh[9].sh_offset, sh[9].sh_size);
    memcpy(buf + names + sh[9].sh_size, "__versions", 11);
    sh[10].sh_name = (uint32_t)sh[9].sh_size;
    sh[9].sh_offset = names;
    sh[9].sh_size += 11;
    record = (names + sh[9].sh_size + 7) & ~(size_t)7;
    memset(buf + record, 0, 64);
    memcpy(buf + record, &crc, sizeof(crc));
    assert(strlen(name) < 56);
    memcpy(buf + record + 8, name, strlen(name));
    sh[10].sh_type = 1;
    sh[10].sh_offset = record;
    sh[10].sh_size = 64;
    sh[10].sh_addralign = 8;
    table = record + 64;
    memcpy(buf + table, sh, sizeof(sh));
    eh.e_shoff = table;
    eh.e_shnum = 11;
    memcpy(buf, &eh, sizeof(eh));
    return table + sizeof(sh);
}
static int refuse_unload;
static int prepare_test_unload(const struct linuxdrv_loaded_module *mod)
{
    assert(mod->state == LINUXDRV_MOD_LIVE);
    return refuse_unload ? LINUXDRV_ERR_BUSY : 0;
}
static void test_version_and_unload_guards(void)
{
    uint8_t ko[4096];
    size_t used;
    struct linuxdrv_loader_ctx *ctx = linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *m = NULL;
    struct linuxdrv_symbol sym = {"host_kbi_add_hook",
        (uintptr_t)(const void *)&host_kbi_add_hook, 0x1234, 1, 0, 0, 0};
    struct linuxdrv_kbi_provider provider = {
        .name = "versioned", .syms = &sym, .sym_count = 1,
        .required_machine = linuxdrv_host_elf_machine(),
        .prepare_unload = prepare_test_unload,
    };
    assert(ctx);
    linuxdrv_loader_set_allow_unsigned(ctx, 1);
    assert(linuxdrv_loader_register_provider(ctx, &provider) == 0);
    used = build_synthetic_ko(ko, sizeof(ko), linuxdrv_host_elf_machine(),
        "guard", "GPL v2", "6.12.6 SMP modversions", "host_kbi_add_hook", NULL);
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == LINUXDRV_ERR_NOEXEC);
    used = add_version(ko, used, sym.name, 0x1235);
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == LINUXDRV_ERR_NOEXEC);
    /* Fix just the CRC; IGNORE_MODVERSIONS must still fail closed. */
    struct t_ehdr eh;
    struct t_shdr sh;
    memcpy(&eh, ko, sizeof(eh));
    memcpy(&sh, ko + eh.e_shoff + 10 * sizeof(sh), sizeof(sh));
    uint64_t crc = sym.crc;
    memcpy(ko + sh.sh_offset, &crc, sizeof(crc));
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "",
        LINUXDRV_INIT_IGNORE_MODVERSIONS, &m) == LINUXDRV_ERR_NOEXEC);
    provider.required_machine = linuxdrv_host_elf_machine() == LINUXDRV_EM_X86_64 ?
        LINUXDRV_EM_AARCH64 : LINUXDRV_EM_X86_64;
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == LINUXDRV_ERR_NOEXEC);
    provider.required_machine = linuxdrv_host_elf_machine();
    sym.required_machine = linuxdrv_host_elf_machine() == LINUXDRV_EM_X86_64 ?
        LINUXDRV_EM_AARCH64 : LINUXDRV_EM_X86_64;
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == LINUXDRV_ERR_NOEXEC);
    sym.required_machine = linuxdrv_host_elf_machine();
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == 0);
    assert(linuxdrv_module_init_run(m) == 0);
    struct linuxdrv_loader_ctx *inspection = linuxdrv_loader_ctx_create(12);
    assert(inspection && provider.active_modules == 1);
    assert(linuxdrv_loader_register_provider(inspection, &provider) == 0);
    assert(provider.active_modules == 1);
    assert(linuxdrv_loader_unregister_provider(inspection, &provider) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_loader_ctx_destroy(inspection) == 0);
    assert(provider.active_modules == 1);
    refuse_unload = 1;
    assert(linuxdrv_module_unload(m) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_loader_ctx_destroy(ctx) == LINUXDRV_ERR_BUSY);
    assert(m->state == LINUXDRV_MOD_LIVE && provider.active_modules == 1);
    refuse_unload = 0;
    assert(linuxdrv_module_unload(m) == 0);
    assert(linuxdrv_loader_unregister_provider(ctx, &provider) == 0);
    assert(linuxdrv_loader_ctx_destroy(ctx) == 0);
}


static unsigned callback_exit_count;
static int callback_refuse_cleanup;
static int failed_callback_init(void) { return LINUXDRV_ERR_IO; }
static int callback_prepare_hook(const struct linuxdrv_loaded_module *module)
{
    assert(module->state == LINUXDRV_MOD_LIVE || module->state == LINUXDRV_MOD_RELOCATED);
    return callback_refuse_cleanup ? LINUXDRV_ERR_BUSY : 0;
}
static struct linuxdrv_callback_ref *exit_release_ref;
static void callback_exit_hook(void)
{
    callback_exit_count++;
    if (exit_release_ref != NULL) {
        linuxdrv_callback_release(exit_release_ref);
        exit_release_ref = NULL;
    }
}
struct lease_race {
    const void *fn;
    unsigned ready, release;
};
static void *lease_worker(void *argument)
{
    struct lease_race *race = argument;
    struct linuxdrv_callback_ref *ref;
    unsigned i;
    assert(linuxdrv_callback_acquire(race->fn, &ref) == 0);
    __atomic_add_fetch(&race->ready, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&race->release, __ATOMIC_ACQUIRE)) sched_yield();
    linuxdrv_callback_release(ref);
    for (i = 0; i < 4000; i++) {
        int error = linuxdrv_callback_acquire(race->fn, &ref);
        assert(error == LINUXDRV_ERR_BUSY || error == LINUXDRV_ERR_NOENT);
        assert(ref == NULL);
    }
    return NULL;
}
static void test_callback_lifetimes(void)
{
    uint8_t ko[4096];
    size_t used = build_synthetic_ko(ko, sizeof(ko), linuxdrv_host_elf_machine(),
        "callbacks", "GPL v2", "6.12.6 SMP", "host_kbi_add_hook", NULL);
    struct linuxdrv_loader_ctx *ctx = linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *m;
    struct linuxdrv_callback_ref *ref, *other;
    struct linuxdrv_symbol sym = { .name = "host_kbi_add_hook",
        .addr = (uintptr_t)(const void *)&host_kbi_add_hook, .is_func = 1 };
    struct linuxdrv_kbi_provider provider = {
        .name = "callbacks", .syms = &sym, .sym_count = 1,
        .prepare_unload = callback_prepare_hook,
    };
    const void *fn;
    struct lease_race race;
    pthread_t threads[4];
    unsigned i;
    assert(ctx);
    linuxdrv_loader_set_allow_unsigned(ctx, 1);
    assert(linuxdrv_loader_register_provider(ctx, &provider) == 0);
    assert(linuxdrv_callback_acquire((const void *)1, NULL) == LINUXDRV_ERR_INVAL);
    assert(linuxdrv_callback_acquire((const void *)1, &ref) == LINUXDRV_ERR_NOENT && ref == NULL);

    /* Failed/unfinished initialization cannot free queued callback code. */
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == 0);
    fn = (const void *)(uintptr_t)m->init_fn;
    assert(linuxdrv_callback_acquire(m->rw_base, &ref) == LINUXDRV_ERR_NOENT);
    assert(linuxdrv_callback_acquire(fn, &ref) == 0);
    m->init_fn = failed_callback_init;
    m->exit_fn = callback_exit_hook;
    assert(linuxdrv_module_init_run(m) == LINUXDRV_ERR_IO);
    callback_refuse_cleanup = 1;
    assert(linuxdrv_module_unload(m) == LINUXDRV_ERR_BUSY);
    assert(m->state == LINUXDRV_MOD_RELOCATED && provider.active_modules == 1);
    callback_refuse_cleanup = 0;
    assert(linuxdrv_module_unload(m) == LINUXDRV_ERR_BUSY);
    assert(m->state == LINUXDRV_MOD_UNLOADING && callback_exit_count == 0);
    assert(linuxdrv_callback_acquire(fn, &other) == LINUXDRV_ERR_BUSY && other == NULL);
    assert(linuxdrv_module_init_run(m) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_loader_ctx_destroy(ctx) == LINUXDRV_ERR_BUSY);
    linuxdrv_callback_release(ref);
    assert(linuxdrv_module_unload(m) == 0);
    assert(linuxdrv_callback_acquire(fn, &ref) == LINUXDRV_ERR_NOENT);

    /* Exit executes exactly once; outstanding callbacks leave a drainable
     * UNLOADING module, and no callback may newly enter its closing arena. */
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == 0);
    assert(linuxdrv_module_init_run(m) == 0);
    m->exit_fn = callback_exit_hook;
    fn = (const void *)(uintptr_t)m->init_fn;
    assert(linuxdrv_callback_acquire(fn, &ref) == 0);
    callback_exit_count = 0;
    assert(linuxdrv_module_unload(m) == LINUXDRV_ERR_BUSY);
    assert(callback_exit_count == 1 && m->state == LINUXDRV_MOD_UNLOADING);
    assert(linuxdrv_module_exit_run(m) == LINUXDRV_ERR_BUSY);
    assert(linuxdrv_loader_module_count(ctx) == 1);
    linuxdrv_callback_release(ref);
    assert(linuxdrv_module_exit_run(m) == 0);
    assert(m->state == LINUXDRV_MOD_RELOCATED && callback_exit_count == 1);
    assert(linuxdrv_module_unload(m) == 0);

    /* Normal exit can synchronously drain/cancel its own queued callbacks. */
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == 0);
    assert(linuxdrv_module_init_run(m) == 0);
    m->exit_fn = callback_exit_hook;
    assert(linuxdrv_callback_acquire((const void *)(uintptr_t)m->init_fn, &exit_release_ref) == 0);
    assert(linuxdrv_module_unload(m) == 0);
    assert(exit_release_ref == NULL && callback_exit_count == 2);

    /* IRQ/worker lookup and release race the arena's close/removal barrier. */
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == 0);
    assert(linuxdrv_module_init_run(m) == 0);
    memset(&race, 0, sizeof(race));
    race.fn = (const void *)(uintptr_t)m->init_fn;
    for (i = 0; i < 4; i++) assert(pthread_create(&threads[i], NULL, lease_worker, &race) == 0);
    while (__atomic_load_n(&race.ready, __ATOMIC_ACQUIRE) != 4) sched_yield();
    assert(linuxdrv_module_unload(m) == LINUXDRV_ERR_BUSY);
    __atomic_store_n(&race.release, 1, __ATOMIC_RELEASE);
    {
        int error;
        while ((error = linuxdrv_module_unload(m)) == LINUXDRV_ERR_BUSY) sched_yield();
        assert(error == 0);
    }
    for (i = 0; i < 4; i++) assert(pthread_join(threads[i], NULL) == 0);
    assert(linuxdrv_loader_module_count(ctx) == 0);
    assert(linuxdrv_loader_ctx_destroy(ctx) == 0);
}

int
main(void)
{
    test_version_and_unload_guards();
    test_callback_lifetimes();
    uint8_t ko_arm64[4096], ko_x64[4096], ko_16k[4096], ko_prop[4096], ko_consumer[4096];
    size_t sz_arm64, sz_x64, sz_16k, sz_prop, sz_consumer;
    char sha_hex[LINUXDRV_SHA256_HEX_LEN];
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *m_arm = NULL, *m_x64 = NULL, *m_con = NULL;
    struct linuxdrv_symbol host_syms[2];
    struct linuxdrv_kbi_provider host_prov;
    uint16_t host_mach = linuxdrv_host_elf_machine();

    ctx = linuxdrv_loader_ctx_create(12U); /* 4 KiB kernel pages */
    assert(ctx != NULL);

    memset(host_syms, 0, sizeof(host_syms));
    host_syms[0].name = "host_kbi_add_hook";
    host_syms[0].addr = (uintptr_t)(const void *)&host_kbi_add_hook;
    host_syms[0].is_func = 1;
    host_syms[0].is_gpl = 0;

    host_syms[1].name = "host_gpl_only_hook";
    host_syms[1].addr = (uintptr_t)(const void *)&host_kbi_add_hook;
    host_syms[1].is_func = 1;
    host_syms[1].is_gpl = 1;

    memset(&host_prov, 0, sizeof(host_prov));
    host_prov.name = "test_host_kbi";
    host_prov.syms = host_syms;
    host_prov.sym_count = 2U;

    assert(linuxdrv_loader_register_provider(ctx, &host_prov) == LINUXDRV_OK);
    assert(linuxdrv_loader_provider_count(ctx) == 1U);

    sz_arm64 = build_synthetic_ko(
        ko_arm64, sizeof(ko_arm64), LINUXDRV_EM_AARCH64,
        "synth_arm64", "GPL v2",
        "6.12.96+rpt-rpi-v8 SMP preempt mod_unload modversions aarch64",
        "host_kbi_add_hook", "synth_exported_init");

    sz_x64 = build_synthetic_ko(
        ko_x64, sizeof(ko_x64), LINUXDRV_EM_X86_64,
        "synth_x64", "GPL v2",
        "6.12.96 SMP preempt mod_unload modversions",
        "host_kbi_add_hook", "synth_x64_exported_init");

    /* 1. Unsigned module must be rejected by default (LINUXDRV_ERR_PERM). */
    assert(linuxdrv_elf_load_buffer(ctx, ko_arm64, sz_arm64, "", 0, &m_arm) == LINUXDRV_ERR_PERM);

    linuxdrv_sha256_hex(ko_arm64, sz_arm64, sha_hex);
    assert(linuxdrv_loader_allow_sha256(ctx, sha_hex) == LINUXDRV_OK);
    linuxdrv_sha256_hex(ko_x64, sz_x64, sha_hex);
    assert(linuxdrv_loader_allow_sha256(ctx, sha_hex) == LINUXDRV_OK);

    /* 2. 16k_pages .ko (Raspberry Pi 5 -rpt-rpi-2712 trap) must fail closed on 4K kernel. */
    sz_16k = build_synthetic_ko(
        ko_16k, sizeof(ko_16k), LINUXDRV_EM_AARCH64,
        "bad_16k", "GPL v2",
        "6.12.96+rpt-rpi-2712 SMP preempt mod_unload modversions aarch64 16k_pages",
        "host_kbi_add_hook", NULL);
    linuxdrv_sha256_hex(ko_16k, sz_16k, sha_hex);
    assert(linuxdrv_loader_allow_sha256(ctx, sha_hex) == LINUXDRV_OK);
    assert(linuxdrv_elf_load_buffer(ctx, ko_16k, sz_16k, "", 0, NULL) == LINUXDRV_ERR_NOEXEC);

    /* 3. Proprietary module importing EXPORT_SYMBOL_GPL must fail closed (LINUXDRV_ERR_PERM). */
    sz_prop = build_synthetic_ko(
        ko_prop, sizeof(ko_prop), host_mach,
        "bad_prop", "Proprietary",
        "6.12.96 SMP preempt mod_unload",
        "host_gpl_only_hook", NULL);
    linuxdrv_sha256_hex(ko_prop, sz_prop, sha_hex);
    assert(linuxdrv_loader_allow_sha256(ctx, sha_hex) == LINUXDRV_OK);
    assert(linuxdrv_elf_load_buffer(ctx, ko_prop, sz_prop, "", 0, NULL) == LINUXDRV_ERR_PERM);

    /* 4. Load & relocate BOTH EM_AARCH64 and EM_X86_64 .ko modules cleanly. */
    assert(linuxdrv_elf_load_buffer(ctx, ko_arm64, sz_arm64, "", 0, &m_arm) == LINUXDRV_OK);
    assert(m_arm != NULL);
    assert(m_arm->sysreg_patch_count == 2U);
    assert(m_arm->export_count == 1U);

    assert(linuxdrv_elf_load_buffer(ctx, ko_x64, sz_x64, "", 0, &m_x64) == LINUXDRV_OK);
    assert(m_x64 != NULL);
    assert(m_x64->export_count == 1U);

    /* Provider has 2 active modules -> unregister MUST refuse with LINUXDRV_ERR_BUSY! */
    assert(host_prov.active_modules == 2U);
    assert(linuxdrv_loader_unregister_provider(ctx, &host_prov) == LINUXDRV_ERR_BUSY);

    /* 5. Non-host ISA execution fails closed; host ISA executes live machine code! */
    g_host_callback_sum = 0;
    if (host_mach == LINUXDRV_EM_AARCH64) {
        assert(linuxdrv_module_init_run(m_x64) == LINUXDRV_ERR_NOEXEC);
        assert(linuxdrv_module_init_run(m_arm) == 0);
        assert(g_host_callback_sum == 42);

        /* 6. Consumer module resolves __ksymtab_gpl export from m_arm and holds refcount! */
        sz_consumer = build_synthetic_ko(
            ko_consumer, sizeof(ko_consumer), LINUXDRV_EM_AARCH64,
            "synth_consumer", "GPL v2",
            "6.12.96+rpt-rpi-v8 SMP preempt mod_unload modversions aarch64",
            "synth_exported_init", NULL);
        linuxdrv_sha256_hex(ko_consumer, sz_consumer, sha_hex);
        assert(linuxdrv_loader_allow_sha256(ctx, sha_hex) == LINUXDRV_OK);
        assert(linuxdrv_elf_load_buffer(ctx, ko_consumer, sz_consumer, "", 0, &m_con) == LINUXDRV_OK);
        assert(m_arm->refcount == 1U);
        assert(linuxdrv_module_unload(m_arm) == LINUXDRV_ERR_BUSY);
        assert(linuxdrv_module_init_run(m_con) == 0);
        assert(g_host_callback_sum == 84);
        assert(linuxdrv_module_unload(m_con) == LINUXDRV_OK);
        assert(m_arm->refcount == 0U);
    } else if (host_mach == LINUXDRV_EM_X86_64) {
        assert(linuxdrv_module_init_run(m_arm) == LINUXDRV_ERR_NOEXEC);
        assert(linuxdrv_module_init_run(m_x64) == 0);
        assert(g_host_callback_sum == 42);

        sz_consumer = build_synthetic_ko(
            ko_consumer, sizeof(ko_consumer), LINUXDRV_EM_X86_64,
            "synth_consumer", "GPL v2",
            "6.12.96 SMP preempt mod_unload modversions",
            "synth_x64_exported_init", NULL);
        linuxdrv_sha256_hex(ko_consumer, sz_consumer, sha_hex);
        assert(linuxdrv_loader_allow_sha256(ctx, sha_hex) == LINUXDRV_OK);
        assert(linuxdrv_elf_load_buffer(ctx, ko_consumer, sz_consumer, "", 0, &m_con) == LINUXDRV_OK);
        assert(m_x64->refcount == 1U);
        assert(linuxdrv_module_unload(m_x64) == LINUXDRV_ERR_BUSY);
        assert(linuxdrv_module_init_run(m_con) == 0);
        assert(g_host_callback_sum == 84);
        assert(linuxdrv_module_unload(m_con) == LINUXDRV_OK);
        assert(m_x64->refcount == 0U);
    }

    assert(linuxdrv_module_unload(m_x64) == LINUXDRV_OK);
    assert(linuxdrv_module_unload(m_arm) == LINUXDRV_OK);
    assert(linuxdrv_loader_module_count(ctx) == 0U);
    assert(host_prov.active_modules == 0U);
    assert(linuxdrv_loader_unregister_provider(ctx, &host_prov) == LINUXDRV_OK);
    assert(linuxdrv_loader_provider_count(ctx) == 0U);
    linuxdrv_loader_ctx_destroy(ctx);
    printf("PASS: linuxdrv_elf_loader_test (host_machine=%u)\n", host_mach);
    return 0;
}
