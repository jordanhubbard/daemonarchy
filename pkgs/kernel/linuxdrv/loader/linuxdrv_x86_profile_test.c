/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_loader.h"
#include "linuxdrv_test_fixture.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uintptr_t dummy(uintptr_t n) { return n; }
static const uint8_t canary[]={0x65,0x48,0x8b,0x04,0x25,0x28,0,0,0};
static struct linuxdrv_loader_ctx *context(const uint8_t *elf,size_t length,char *sha)
{
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_symbol symbol={"__stack_chk_fail",(uintptr_t)dummy,0,1,0,0,0};
    assert(ctx && !linuxdrv_loader_register_symbols(ctx,&symbol,1));
    linuxdrv_sha256_hex(elf,length,sha);assert(!linuxdrv_loader_allow_sha256(ctx,sha));return ctx;
}
static size_t fixture(uint8_t *elf,uint8_t **text,uint8_t *lengths,unsigned *count)
{
    size_t n=build_synthetic_ko(elf,4096,LINUXDRV_EM_X86_64,"x86_profile","BSD","6.12.6 SMP","__stack_chk_fail",NULL);
    struct t_ehdr *eh=(struct t_ehdr *)elf;
    struct t_shdr *sections=(struct t_shdr *)(elf+eh->e_shoff);
    unsigned i=0,offset=0;
    *text=elf+sections[1].sh_offset;
    memcpy(*text+16,canary,9);memcpy(*text+32,canary,9);(*text)[34]=0x2b;
    /* Literal 0x65 inside an immediate must not be translated as GS. */
    (*text)[2]=0x65;
    while(offset<64) {
        unsigned step=offset==1 || offset==6 ? 5 : offset==16 || offset==32 ? 9 : 1;
        lengths[i++]=(uint8_t)step;offset+=step;
    }
    assert(offset==64);*count=i;return n;
}
static void positive(void)
{
    uint8_t elf[4096],lengths[64],*text;char sha[65],upper[65];unsigned count,i;
    struct linuxdrv_loaded_module *m=NULL;
    size_t n=fixture(elf,&text,lengths,&count);
    struct linuxdrv_loader_ctx *ctx=context(elf,n,sha);
    struct linuxdrv_x86_section_profile p={1,0,count,lengths};
    assert(linuxdrv_elf_load_buffer(ctx,elf,n,"",0,&m)==LINUXDRV_ERR_NOEXEC && !m);
    assert(!linuxdrv_loader_set_x86_profile(ctx,sha,&p,1));
    for(i=0;i<65;i++)upper[i]=sha[i]>='a' && sha[i]<='f' ? sha[i]-('a'-'A') : sha[i];
    assert(linuxdrv_loader_set_x86_profile(ctx,upper,&p,1)==LINUXDRV_ERR_EXIST);
    memset(lengths,0,sizeof(lengths)); /* registration owns a deep copy */
    assert(!linuxdrv_elf_load_buffer(ctx,elf,n,"",0,&m) && m);
    assert(m->sysreg_patch_count==2 && m->exec_base[2]==0x65 && m->exec_base[16]==0x2e && m->exec_base[32]==0x2e);
    assert(m->exec_base[34]==0x2b);
    for(i=0;i<2;i++) {
        uint32_t address;memcpy(&address,m->exec_base+(i ? 32 : 16)+5,4);
        assert(address==0x81234560U);
    }
    assert(!memcmp(text+16,canary,9)); /* immutable input not modified */
    assert(!linuxdrv_module_unload(m));assert(!linuxdrv_loader_ctx_destroy(ctx));
}
static void rejects(void)
{
    unsigned test;
    for(test=0;test<9;test++) {
        uint8_t elf[4096],lengths[64],*text;char sha[65];unsigned count;
        struct linuxdrv_loaded_module *m=NULL;
        size_t n=fixture(elf,&text,lengths,&count);
        struct linuxdrv_loader_ctx *ctx;
        struct linuxdrv_x86_section_profile p[2]={{1,0,count,lengths},{1,0,count,lengths}};
        if(test==0)text[21]=0x30; /* wrong GS offset */
        if(test==1)text[16]=0x64; /* native FS is not Linux TLS */
        if(test==2)text[18]=0x89; /* a GS store is not a guard read */
        if(test==3)p[0].instruction_count--; /* incomplete section */
        if(test==4)p[0].section=2; /* wrong executable section */
        if(test==5)lengths[0]=2; /* boundary map exceeds the retained section */
        if(test==6) { /* relocation must not overwrite a translated binding */
            struct t_ehdr *eh=(struct t_ehdr *)elf;
            struct t_shdr *sections=(struct t_shdr *)(elf+eh->e_shoff);
            struct t_rela *r=(struct t_rela *)(elf+sections[2].sh_offset);
            r->r_offset=21;
        }
        if(test==7)p[0].reserved=1;
        if(test==8)lengths[0]=16;
        ctx=context(elf,n,sha);
        if(test>=7)assert(linuxdrv_loader_set_x86_profile(ctx,sha,p,1)==LINUXDRV_ERR_INVAL);
        else {
            assert(!linuxdrv_loader_set_x86_profile(ctx,sha,p,1));
            assert(linuxdrv_elf_load_buffer(ctx,elf,n,"",0,&m)!=0 && !m);
        }
        assert(!linuxdrv_loader_ctx_destroy(ctx));
    }
}
static void registration(void)
{
    uint8_t elf[4096],lengths[64],*text;char sha[65];unsigned count;
    size_t n=fixture(elf,&text,lengths,&count);
    struct linuxdrv_loader_ctx *ctx=context(elf,n,sha);
    struct linuxdrv_x86_section_profile p[2]={{1,0,count,lengths},{1,0,count,lengths}};
    assert(linuxdrv_loader_set_x86_profile(ctx,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",p,1)==LINUXDRV_ERR_PERM);
    assert(linuxdrv_loader_set_x86_profile(ctx,sha,p,0)==LINUXDRV_ERR_INVAL);
    assert(linuxdrv_loader_set_x86_profile(ctx,sha,p,2)==LINUXDRV_ERR_INVAL);
    lengths[0]=0;assert(linuxdrv_loader_set_x86_profile(ctx,sha,p,1)==LINUXDRV_ERR_INVAL);
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
static void compiler_policy(void)
{
    uint8_t elf[4096],lengths[64],*text;char sha[65];unsigned count;
    size_t n=fixture(elf,&text,lengths,&count);
    struct t_ehdr *eh=(struct t_ehdr *)elf;
    struct t_shdr *sections=(struct t_shdr *)(elf+eh->e_shoff);
    struct t_sym *symbols=NULL;unsigned i;
    struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_x86_section_profile p={1,0,count,lengths};
    struct linuxdrv_symbol symbol={"__fentry__",(uintptr_t)dummy,0,1,0,0,0};
    for(i=0;i<eh->e_shnum;i++)if(sections[i].sh_type==2) {
        symbols=(struct t_sym *)(elf+sections[i].sh_offset);
        char *name=(char *)elf+sections[sections[i].sh_link].sh_offset+symbols[4].st_name;
        assert(!strcmp(name,"__stack_chk_fail"));memset(name,0,strlen(name));memcpy(name,"__fentry__",10);break;
    }
    assert(symbols);ctx=context(elf,n,sha);assert(!linuxdrv_loader_register_symbols(ctx,&symbol,1));
    linuxdrv_loader_set_allow_unsigned(ctx,1);
    assert(linuxdrv_elf_load_buffer(ctx,elf,n,"",LINUXDRV_INIT_IGNORE_MODVERSIONS,&module)==LINUXDRV_ERR_NOEXEC && !module);
    assert(!linuxdrv_loader_set_x86_profile(ctx,sha,&p,1));
    /* User-space projection tests cannot manufacture a kernel IBRS lease. */
    assert(linuxdrv_elf_load_buffer(ctx,elf,n,"",0,&module)==LINUXDRV_ERR_NOSYS && !module);
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
static void rawclock_policy(void)
{
    uint8_t elf[4096],lengths[64],*text;char sha[65];unsigned count;
    size_t n=fixture(elf,&text,lengths,&count);
    struct t_ehdr *eh=(struct t_ehdr *)elf;
    struct t_shdr *sections=(struct t_shdr *)(elf+eh->e_shoff);
    struct t_sym *symbols=NULL;unsigned i;
    struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_x86_section_profile p={1,0,count,lengths};
    struct linuxdrv_symbol symbol={"ktime_get_raw",(uintptr_t)dummy,0,1,0,0,0};
    for(i=0;i<eh->e_shnum;i++)if(sections[i].sh_type==2) {
        symbols=(struct t_sym *)(elf+sections[i].sh_offset);
        char *name=(char *)elf+sections[sections[i].sh_link].sh_offset+symbols[4].st_name;
        assert(!strcmp(name,"__stack_chk_fail"));memset(name,0,strlen(name));memcpy(name,"ktime_get_raw",13);break;
    }
    assert(symbols);ctx=context(elf,n,sha);assert(!linuxdrv_loader_register_symbols(ctx,&symbol,1));
    linuxdrv_loader_set_allow_unsigned(ctx,1);
    assert(!linuxdrv_loader_set_x86_profile(ctx,sha,&p,1));
    /* User-space projection tests cannot manufacture native unslewed time. */
    assert(linuxdrv_elf_load_buffer(ctx,elf,n,"",0,&module)==LINUXDRV_ERR_NOSYS && !module);
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
int main(void)
{
    positive();rejects();registration();compiler_policy();rawclock_policy();
    puts("PASS: SHA-bound x86 instruction coverage, canary projection, literal bytes, relocation refusal and metadata custody");return 0;
}
