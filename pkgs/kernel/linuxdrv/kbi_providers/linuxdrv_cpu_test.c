/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include "../loader/linuxdrv_test_fixture.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
static void *initialize(void *unused)
{
    (void)unused;
    for(unsigned n=0;n<1000;n++)assert(!linuxdrv_cpu_family_init());
    return NULL;
}
static size_t fixture(uint8_t *b,unsigned mode)
{
    struct t_ehdr e;struct t_shdr sh[11]={0};struct t_rela rel[2]={{2,(4ULL<<32)|2,-4},{0,0,0}};
    size_t used=build_synthetic_ko(b,8192,LINUXDRV_EM_X86_64,"cpu_family","GPL","6.12.6","boot_cpu_data",NULL),names,record,table;
    const uint8_t compare[]={0x80,0x3d,0,0,0,0,3,0x31,0xc0,0xc3};
    uint64_t crc=LDRV_ABI_CRC_boot_cpu_data;
    memcpy(&e,b,sizeof(e));memcpy(sh,b+e.e_shoff,10*sizeof(*sh));
    memset(b+sh[1].sh_offset,0x90,64);memcpy(b+sh[1].sh_offset,compare,sizeof(compare));b[sh[1].sh_offset+36]=0xc3;
    switch(mode) {
    case 1:rel[0].r_addend=-5;break;
    case 2:b[sh[1].sh_offset]=0x88;break;
    case 3:b[sh[1].sh_offset+6]=4;break;
    case 4:rel[0].r_info=(4ULL<<32)|1;break;
    case 5:sh[1].sh_flags=2;break;
    case 6:rel[0].r_offset=60;break;
    case 7:
        memcpy(b+sh[1].sh_offset+14,compare,sizeof(compare));b[sh[1].sh_offset+20]=4;
        rel[1]=(struct t_rela){16,(4ULL<<32)|2,-4};break;
    case 8:case 9: {
        struct t_sym symbol;
        memcpy(&symbol,b+sh[7].sh_offset+5*sizeof(symbol),sizeof(symbol));
        symbol.st_shndx=0xfff1;symbol.st_value=4;memcpy(b+sh[7].sh_offset+5*sizeof(symbol),&symbol,sizeof(symbol));
        rel[1]=(struct t_rela){mode==8 ? 6 : 2,(5ULL<<32)|10,0};break;
    }
    case 10:sh[1].sh_flags=7;break;
    default:break;
    }
    sh[2].sh_offset=used;sh[2].sh_size=(mode>=7 && mode<=9) ? sizeof(rel) : sizeof(rel[0]);
    memcpy(b+used,rel,sh[2].sh_size);used+=sh[2].sh_size;
    names=used;memcpy(b+names,b+sh[9].sh_offset,sh[9].sh_size);memcpy(b+names+sh[9].sh_size,"__versions",11);
    sh[10].sh_name=(uint32_t)sh[9].sh_size;sh[9].sh_offset=names;sh[9].sh_size+=11;
    record=(names+sh[9].sh_size+7)&~(size_t)7;memset(b+record,0,64);memcpy(b+record,&crc,8);memcpy(b+record+8,"boot_cpu_data",14);
    sh[10].sh_type=1;sh[10].sh_offset=record;sh[10].sh_size=64;sh[10].sh_addralign=8;
    table=record+64;memcpy(b+table,sh,sizeof(sh));e.e_shoff=table;e.e_shnum=11;memcpy(b,&e,sizeof(e));return table+sizeof(sh);
}
static void check_view(unsigned mode)
{
    uint8_t bytes[8192];size_t used=fixture(bytes,mode);char digest[65];
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_symbol symbol={"boot_cpu_data",(uintptr_t)linuxdrv_boot_cpu_info,LDRV_ABI_CRC_boot_cpu_data,0,0,2,LINUXDRV_EM_X86_64};
    if(mode==11)symbol.is_func=1;
    if(mode==12)symbol.required_machine=0;
    assert(ctx && !linuxdrv_loader_register_symbols(ctx,&symbol,1));
    linuxdrv_sha256_hex(bytes,used,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    int error=linuxdrv_elf_load_buffer(ctx,bytes,used,"",0,&module);
    if(mode)assert(error==LINUXDRV_ERR_NOEXEC && !module);
    else {
        assert(!error && module && module->state==LINUXDRV_MOD_RELOCATED);
        if(linuxdrv_host_elf_machine()==LINUXDRV_EM_X86_64)assert(!linuxdrv_module_init_run(module));
        assert(!linuxdrv_module_unload(module));
    }
    assert(!linuxdrv_loader_ctx_destroy(ctx));
}
int main(void)
{
    pthread_t threads[8];struct linuxdrv_loader_ctx *ctx;const struct linuxdrv_symbol *symbol;
    assert(linuxdrv_loader_cpu_family_abi()==1);
    for(unsigned base=0;base<16;base++)for(unsigned ext=0;ext<256;ext++)
        assert(linuxdrv_cpu_family_decode((base<<8)|(ext<<20))==(base==15 ? base+ext : base));
    for(unsigned n=0;n<8;n++)assert(!pthread_create(&threads[n],NULL,initialize,NULL));
    for(unsigned n=0;n<8;n++)assert(!pthread_join(threads[n],NULL));
    ctx=linuxdrv_loader_ctx_create(12);assert(ctx && !linuxdrv_core_register_kbi(ctx));symbol=linuxdrv_loader_lookup_symbol(ctx,"boot_cpu_data");
    assert(symbol && !symbol->is_func && symbol->data_size==2 && !symbol->is_gpl && symbol->crc==LDRV_ABI_CRC_boot_cpu_data && symbol->required_machine==LINUXDRV_EM_X86_64);
    assert(!linuxdrv_loader_ctx_destroy(ctx));
    for(unsigned mode=0;mode<13;mode++)check_view(mode);
    puts("PASS: CPU family decode and parallel prefix initialization; measured read comparison, cached-use, bounds, opcode, type, metadata and overlapping-relocation refusal; not a full Linux CPU object");return 0;
}
