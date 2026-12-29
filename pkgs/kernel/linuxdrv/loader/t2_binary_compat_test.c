/*- SPDX-License-Identifier: BSD-2-Clause
 * Import/CRC coverage and fail-closed load test of the retained upstream T2
 * module or an explicitly identified diagnostic candidate. This never calls
 * init_module and is not a hardware acceptance test.
 */
#include "../include/linuxdrv_alsa.h"
#include "../include/linuxdrv_pci.h"
#include "../include/linuxdrv_usb.h"
#include "../include/linuxdrv_vm.h"
#include "../include/linuxdrv_debugfs.h"
#ifdef NDEBUG
#undef NDEBUG /* Identity and rejection checks must also run in optimized builds. */
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct ehdr {
    uint8_t ident[16]; uint16_t type, machine; uint32_t version;
    uint64_t entry, phoff, shoff; uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};
struct shdr {
    uint32_t name, type; uint64_t flags, addr, offset, size;
    uint32_t link, info; uint64_t align, entsize;
};
struct sym {
    uint32_t name; uint8_t info, other; uint16_t shndx; uint64_t value, size;
};
static const struct linuxdrv_symbol *lookup(struct linuxdrv_kbi_provider *p, const char *name)
{
    size_t i;
    for (i=0; i<p->sym_count; i++) if (!strcmp(p->syms[i].name,name)) return &p->syms[i];
    return NULL;
}
static const char *cstring(const uint8_t *b,size_t size,size_t at)
{
    assert(at<size && memchr(b+at,0,size-at));
    return (const char *)b+at;
}
int main(int argc,char **argv)
{
    FILE *file;
    long length;
    uint8_t *bytes;
    struct ehdr e;
    struct shdr sections[512], *symbols=NULL, *names, *versions=NULL;
    struct linuxdrv_kbi_provider *core=linuxdrv_core_provider_get();
    struct linuxdrv_kbi_provider *pci=linuxdrv_pci_provider_get();
    struct linuxdrv_kbi_provider *alsa=linuxdrv_alsa_provider_get();
    struct linuxdrv_kbi_provider *usb=linuxdrv_usb_provider_get();
    struct linuxdrv_kbi_provider *vm=linuxdrv_vm_provider_get();
    struct linuxdrv_kbi_provider *debugfs=linuxdrv_debugfs_provider_get();
    struct linuxdrv_loader_ctx *ctx;
    struct linuxdrv_loaded_module *module=NULL;
    char sha[65];
    size_t i,j;
    unsigned total=0,missing=0,placeholder=0,unqualified=0,matched=0,bad_crc=0;
    const char *path, *expected;
    int candidate;
    int rc;
    candidate=argc==4 && !strcmp(argv[1],"--audit");
    if (!candidate && argc!=2) {
        fprintf(stderr,"usage: %s [--audit SHA256] MODULE\n",argv[0]);
        return 2;
    }
    path=argv[candidate?3:1];
    expected=candidate?argv[2]:"295a2aaf415db3359387a2919b0efee79dac90677163d854a6f7793048bb1834";
    assert(strlen(expected)==64 && strspn(expected,"0123456789abcdef")==64);
    file=fopen(path,"rb"); assert(file);
    assert(!fseek(file,0,SEEK_END)); length=ftell(file); assert(length>0 && length<32*1048576);
    rewind(file); bytes=malloc((size_t)length); assert(bytes);
    assert(fread(bytes,1,(size_t)length,file)==(size_t)length); fclose(file);
    linuxdrv_sha256_hex(bytes,(size_t)length,sha);
    assert(!strcmp(sha,expected));
    if (candidate) printf("CANDIDATE %s SHA256 %s\n",path,sha);
    memcpy(&e,bytes,sizeof(e));
    assert(!memcmp(e.ident,"\177ELF\2\1",6) && e.machine==LINUXDRV_EM_X86_64);
    assert(e.shentsize==sizeof(sections[0]) && e.shnum<512 && e.shstrndx<e.shnum);
    assert(e.shoff<=(size_t)length && e.shnum*sizeof(sections[0])<=(size_t)length-e.shoff);
    memcpy(sections,bytes+e.shoff,e.shnum*sizeof(sections[0]));
    for(i=0;i<e.shnum;i++) if(sections[i].type!=8) {
        assert(sections[i].offset<=(size_t)length && sections[i].size<=(size_t)length-sections[i].offset);
    }
    names=&sections[e.shstrndx];
    for(i=0;i<e.shnum;i++) {
        const char *name=cstring(bytes+names->offset,names->size,sections[i].name);
        if(sections[i].type==2) symbols=&sections[i];
        if(!strcmp(name,"__versions")) versions=&sections[i];
    }
    assert(symbols && versions && symbols->link<e.shnum && versions->size%64==0);
    names=&sections[symbols->link];
    assert(symbols->size%sizeof(struct sym)==0);
    for(i=0;i<symbols->size/sizeof(struct sym);i++) {
        struct sym s;
        const struct linuxdrv_symbol *k;
        const char *name;
        memcpy(&s,bytes+symbols->offset+i*sizeof(s),sizeof(s));
        if(s.shndx || !s.name) continue;
        name=cstring(bytes+names->offset,names->size,s.name);
        total++;
        k=lookup(vm,name); if(!k) k=lookup(pci,name); if(!k) k=lookup(alsa,name); if(!k) k=lookup(usb,name); if(!k) k=lookup(debugfs,name); if(!k) k=lookup(core,name);
        if(k && k->crc) {
            unsigned found=0;
            for(j=0;j<versions->size;j+=64) {
                uint64_t crc;
                const uint8_t *v=bytes+versions->offset+j;
                assert(memchr(v+8,0,56));
                if(strcmp((const char *)v+8,name)) continue;
                memcpy(&crc,v,8); found++;
                if(crc!=k->crc) bad_crc++;
            }
            if(found!=1) bad_crc++;
            matched++;
            if (candidate) printf("CRC_MATCH %s\n",name);
            continue;
        }
        k=lookup(core,name);
        if(!k) { missing++; printf("MISSING %s\n",name); }
        else if(linuxdrv_core_symbol_is_placeholder(k)) {
            placeholder++; printf("PLACEHOLDER %s\n",name);
        } else {
            /* A name resolving against the older core provider does not prove
             * its object layout, DMA mapping or lifetime is valid for T2. */
            unqualified++;
            if (candidate) printf("UNQUALIFIED %s\n",name);
        }
    }
    printf("T2 imports: %u total, %u qualified ABI CRC matches, %u CRC errors, "
        "%u missing, %u placeholders, %u core imports requiring qualification\n",
        total,matched,bad_crc,missing,placeholder,unqualified);
    assert(!bad_crc);
    if (!candidate) assert(total>100 && matched>=20 && !placeholder && !unqualified);
    ctx=linuxdrv_loader_ctx_create(12); assert(ctx);
    assert(!linuxdrv_core_register_kbi(ctx));
    assert(!linuxdrv_pci_register_kbi(ctx));
    assert(!linuxdrv_alsa_register_kbi(ctx));
    assert(!linuxdrv_usb_register_kbi(ctx));
    assert(!linuxdrv_vm_register_kbi(ctx));
    assert(!linuxdrv_debugfs_register_kbi(ctx));
    assert(!linuxdrv_loader_allow_sha256(ctx,sha));
    rc=linuxdrv_elf_load_buffer(ctx,bytes,(size_t)length,"",LINUXDRV_LOAD_DRY_RUN,&module);
    printf("T2 dry load: %d; initializer was not called\n",rc);
    assert(!module && !linuxdrv_loader_module_count(ctx));
    /* A fully resolved dry run frees its arena and still returns no module. */
    assert(!linuxdrv_loader_ctx_destroy(ctx));
    free(bytes);
    puts("PASS: noninitializing module ABI audit; initializer never called; hardware acceptance remains blocked");
    return 0;
}
