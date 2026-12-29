/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#include "linuxdrv_pv_probe.h"
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
static void *exercise(void *unused)
{
    (void)unused;
    for(unsigned i=0;i<1000;i++) {
        assert(linuxdrv_pv_save()&0x200);
        assert(!linuxdrv_pv_check_registers(30));
        assert(!linuxdrv_pv_check_registers(31));
        assert(!(linuxdrv_pv_save()&0x200) && linuxdrv_pv_active());
        assert(!linuxdrv_pv_check_registers(30));
        assert(!linuxdrv_pv_check_registers(31));
        assert(!(linuxdrv_pv_save()&0x200));
        assert(!linuxdrv_pv_check_registers(32));
        assert(linuxdrv_pv_save()&0x200);
        assert(!linuxdrv_pv_check_registers(32));
    }
    return NULL;
}
int main(void)
{
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    const struct linuxdrv_symbol *symbol;pthread_t threads[8];int status;pid_t pid;
    struct rlimit core={0,0};assert(ctx && !linuxdrv_core_register_kbi(ctx));
    symbol=linuxdrv_loader_lookup_symbol(ctx,"pv_ops");
    assert(symbol && symbol->addr==(uintptr_t)linuxdrv_pv_ops && symbol->crc==LDRV_ABI_CRC_pv_ops && !symbol->is_func && symbol->data_size==664 && !symbol->is_gpl && symbol->required_machine==LINUXDRV_EM_X86_64);
    assert(!linuxdrv_loader_ctx_destroy(ctx));
    for(unsigned i=0;i<83;i++)assert(linuxdrv_pv_ops[i]);
    assert(linuxdrv_pv_ops[30]==(const void *)&linuxdrv_pv_save && linuxdrv_pv_ops[31]==(const void *)&linuxdrv_pv_disable && linuxdrv_pv_ops[32]==(const void *)&linuxdrv_pv_enable);
    for(unsigned i=0;i<8;i++)assert(!pthread_create(&threads[i],NULL,exercise,NULL));
    for(unsigned i=0;i<8;i++)assert(!pthread_join(threads[i],NULL));
    assert(!linuxdrv_pv_active() && (linuxdrv_pv_save()&0x200));
    assert(!setrlimit(RLIMIT_CORE,&core));pid=fork();assert(pid>=0);
    if(!pid) { ((void (*)(void))linuxdrv_pv_ops[0])();_exit(99); }
    assert(waitpid(pid,&status,0)==pid && WIFSIGNALED(status) && WTERMSIG(status)==SIGABRT);
#if defined(__x86_64__) && !defined(__APPLE__)
    puts("PASS: measured PV table/CRC, special GPR preservation, eight parallel nested/idempotent IRQ state models and fail-stop unknown operations; user-space model only");
#else
    puts("PASS: measured PV table/CRC, eight parallel nested/idempotent IRQ state models and fail-stop unknown operations; special GPR ABI requires native ELF worker");
#endif
    return 0;
}
