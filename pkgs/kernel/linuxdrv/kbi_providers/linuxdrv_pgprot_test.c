/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
static void rejected(unsigned mode)
{
    int status;pid_t p=fork();assert(p>=0);
    if(!p) { (void)linuxdrv_cachemode2protval(mode);_exit(99); }
    assert(waitpid(p,&status,0)==p && WIFSIGNALED(status) && WTERMSIG(status)==SIGABRT);
}
int main(void)
{
    const unsigned long values[6]={0,8,16,24,152,136};
    struct rlimit core={0,0};struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    const struct linuxdrv_symbol *symbol;
    assert(ctx && !linuxdrv_core_register_kbi(ctx));
    symbol=linuxdrv_loader_lookup_symbol(ctx,"cachemode2protval");
    assert(symbol && symbol->crc==LDRV_ABI_CRC_cachemode2protval && !symbol->is_gpl && symbol->required_machine==LINUXDRV_EM_X86_64);
    symbol=linuxdrv_loader_lookup_symbol(ctx,"pgprot_writecombine");
    assert(symbol && symbol->crc==LDRV_ABI_CRC_pgprot_writecombine && symbol->is_gpl && symbol->required_machine==LINUXDRV_EM_X86_64);
    assert(!linuxdrv_loader_ctx_destroy(ctx));
    for(unsigned i=0;i<6;i++) {
        assert(linuxdrv_cachemode2protval(i)==values[i]);
        assert(linuxdrv_pgprot_cachemode(values[i])==i);
    }
    for(unsigned i=0;i<65536;i++) {
        uint64_t flags=((uint64_t)i*0x100000001ULL)^0x8000123400000007ULL;
        uint64_t wc=linuxdrv_pgprot_writecombine(flags);
        assert(wc==(flags|8ULL));assert((wc&~8ULL)==(flags&~8ULL));
        assert(linuxdrv_pgprot_writecombine(wc)==wc);
    }
    assert(linuxdrv_pgprot_cachemode(128)==0 && linuxdrv_pgprot_cachemode(144)==2);
    assert(linuxdrv_pgprot_writecombine(UINT64_MAX)==UINT64_MAX);
    assert(setrlimit(RLIMIT_CORE,&core)==0);rejected(6);rejected(7);rejected(UINT_MAX);
    puts("PASS: six canonical Linux cache encodings, alias decoding, all-bit-preserving writecombine ABI and fail-stop unsupported modes; no native mapping authorization");return 0;
}
