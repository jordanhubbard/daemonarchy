/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored ELF64 fixture shared by loader and asynchronous runtime tests.
 */
#ifndef LINUXDRV_TEST_FIXTURE_H
#define LINUXDRV_TEST_FIXTURE_H
#include "../include/linuxdrv_loader.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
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

static inline size_t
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


#endif
