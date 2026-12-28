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

#include "linuxdrv_test_fixture.h"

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
/* A deliberately invalid far address proves rejection precedes source reads.
 * The module is never initialized. Native PV execution covers the near case. */
static void test_large_far_data_refusal(void)
{
    uint8_t bytes[8192];size_t used;char digest[65];
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *mod=NULL;
    struct linuxdrv_symbol sym={"host_kbi_add_hook",1,0,0,0,664,0};
    assert(ctx && linuxdrv_loader_data_mirror_limit()==512);
    assert(!linuxdrv_loader_register_symbols(ctx,&sym,1));
    used=build_synthetic_ko(bytes,sizeof(bytes),LINUXDRV_EM_X86_64,"large_far_data","GPL","6.12.6", "host_kbi_add_hook","far_probe");
    linuxdrv_sha256_hex(bytes,used,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    assert(linuxdrv_elf_load_buffer(ctx,bytes,used,"",0,&mod)==LINUXDRV_ERR_NOEXEC && !mod);
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}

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
    unsigned i;uint64_t first_owner;
    assert(ctx && !linuxdrv_callback_owner_id(NULL) && !linuxdrv_callback_is_owner(NULL,NULL));
    linuxdrv_loader_set_allow_unsigned(ctx, 1);
    assert(linuxdrv_loader_register_provider(ctx, &provider) == 0);
    assert(linuxdrv_callback_acquire((const void *)1, NULL) == LINUXDRV_ERR_INVAL);
    assert(linuxdrv_callback_acquire((const void *)1, &ref) == LINUXDRV_ERR_NOENT && ref == NULL);

    /* Failed/unfinished initialization cannot free queued callback code. */
    assert(linuxdrv_elf_load_buffer(ctx, ko, used, "", 0, &m) == 0);
    fn = (const void *)(uintptr_t)m->init_fn;
    assert(linuxdrv_callback_acquire(m->rw_base, &ref) == LINUXDRV_ERR_NOENT);
    assert(linuxdrv_callback_acquire(fn, &ref) == 0);
    first_owner=linuxdrv_callback_owner_id(ref);assert(first_owner && linuxdrv_callback_is_owner(ref,m));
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
    assert(linuxdrv_callback_owner_id(ref)>first_owner && linuxdrv_callback_is_owner(ref,m));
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

static unsigned prepare_order[8],prepare_count;
static int child_active,refuse_child;
static int parent_prepare(const struct linuxdrv_loaded_module *module)
{ assert(module);prepare_order[prepare_count++]=1;return child_active ? -16 : 0; }
static int child_prepare(const struct linuxdrv_loaded_module *module)
{ assert(module);prepare_order[prepare_count++]=2;if(refuse_child)return -16;child_active=0;return 0; }
static size_t add_second_import(uint8_t *buf,size_t used,uint16_t machine)
{
    struct t_ehdr header;struct t_shdr sh[10];struct t_sym symbols[6];struct t_rela relocations[2];
    const char *name="native_child_hook";size_t strings,relocs,symbols_at,table;
    memcpy(&header,buf,sizeof(header));memcpy(sh,buf+header.e_shoff,sizeof(sh));
    memcpy(symbols,buf+sh[7].sh_offset,sizeof(symbols));memcpy(relocations,buf+sh[2].sh_offset,sizeof(*relocations));
    symbols[5].st_name=(uint32_t)sh[8].sh_size;symbols[5].st_info=0x10;symbols[5].st_shndx=0;
    strings=(used+7)&~(size_t)7;memcpy(buf+strings,buf+sh[8].sh_offset,sh[8].sh_size);
    memcpy(buf+strings+sh[8].sh_size,name,strlen(name)+1);sh[8].sh_offset=strings;sh[8].sh_size+=strlen(name)+1;
    relocs=(strings+sh[8].sh_size+7)&~(size_t)7;
    relocations[1]=(struct t_rela){48,(5ULL<<32)|(machine==LINUXDRV_EM_X86_64 ? 1ULL : 257ULL),0};
    memcpy(buf+relocs,relocations,sizeof(relocations));sh[2].sh_offset=relocs;sh[2].sh_size=sizeof(relocations);
    symbols_at=relocs+sizeof(relocations);memcpy(buf+symbols_at,symbols,sizeof(symbols));sh[7].sh_offset=symbols_at;
    table=symbols_at+sizeof(symbols);memcpy(buf+table,sh,sizeof(sh));header.e_shoff=table;memcpy(buf,&header,sizeof(header));
    return table+sizeof(sh);
}
static void test_provider_prepare_order(void)
{
    uint8_t elf[4096];char digest[65];size_t used;uint16_t machine=linuxdrv_host_elf_machine();
    struct linuxdrv_symbol a={"host_kbi_add_hook",(uintptr_t)(const void *)host_kbi_add_hook,0,1,0,0,0};
    struct linuxdrv_symbol b={"native_child_hook",(uintptr_t)(const void *)host_kbi_add_hook,0,1,0,0,0};
    struct linuxdrv_kbi_provider parent={.name="parent",.syms=&a,.sym_count=1,.prepare_unload=parent_prepare};
    struct linuxdrv_kbi_provider child={.name="child",.syms=&b,.sym_count=1,.prepare_unload=child_prepare};
    struct linuxdrv_loaded_module *module=NULL;struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    assert(ctx);assert(linuxdrv_loader_set_unload_priority(NULL,1)==-22);
    assert(linuxdrv_loader_set_unload_priority(&child,128)==-22);
    assert(!linuxdrv_loader_set_unload_priority(&child,100));
    assert(!linuxdrv_loader_register_provider(ctx,&parent));assert(!linuxdrv_loader_register_provider(ctx,&child));
    used=build_synthetic_ko(elf,sizeof(elf),machine,"provider-order","BSD","6.12.6 SMP","host_kbi_add_hook",NULL);
    used=add_second_import(elf,used,machine);assert(used<sizeof(elf));
    linuxdrv_sha256_hex(elf,used,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    for(unsigned pass=0;pass<2;pass++) {
        assert(!linuxdrv_elf_load_buffer(ctx,elf,used,"",0,&module));assert(module->dep_provider_count==2);
        assert(parent.active_modules==1 && child.active_modules==1);
        assert(linuxdrv_loader_set_unload_priority(&child,0)==-16);
        assert(!linuxdrv_module_init_run(module));prepare_count=0;child_active=1;refuse_child=pass==0;
        assert(linuxdrv_module_unload(module)==-16);
        assert(prepare_count==1 && prepare_order[0]==(pass==0 ? 2U : 1U));
        prepare_count=0;refuse_child=0;if(pass==1)child_active=0;
        assert(!linuxdrv_module_unload(module));assert(prepare_count==2);
        assert(prepare_order[0]==(pass==0 ? 2U : 1U) && prepare_order[1]==(pass==0 ? 1U : 2U));
        assert(!parent.active_modules && !child.active_modules);
        assert(!linuxdrv_loader_set_unload_priority(&child,0));
    }
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}

int
main(void)
{
    test_large_far_data_refusal();
    test_provider_prepare_order();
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
