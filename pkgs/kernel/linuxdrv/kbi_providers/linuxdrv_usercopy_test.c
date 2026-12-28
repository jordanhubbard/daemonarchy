/*- SPDX-License-Identifier: BSD-2-Clause */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_core.h"
#include "../loader/linuxdrv_test_fixture.h"
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static int hook(int n) { return n; }
static void rejected(const void *pointer,unsigned long length,bool to_user)
{
    FILE *capture=tmpfile();pid_t child;int status;char text[160];size_t n;
    assert(capture);fflush(stderr);child=fork();assert(child>=0);
    if(!child) {
        struct rlimit limit={0,0};(void)setrlimit(RLIMIT_CORE,&limit);
        if(dup2(fileno(capture),STDERR_FILENO)<0)_exit(99);
        linuxdrv_check_object_size(pointer,length,to_user);_exit(98);
    }
    assert(waitpid(child,&status,0)==child);
    assert(WIFSIGNALED(status) && WTERMSIG(status)==SIGABRT);
    rewind(capture);n=fread(text,1,sizeof(text)-1,capture);text[n]=0;fclose(capture);
    assert(strstr(text,to_user ? "rejected read span" : "rejected write span"));
}
static void module_spans(void)
{
    uint8_t elf[4096];char digest[65];uintptr_t old;
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);
    struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_symbol symbol={.name="span_hook",.addr=(uintptr_t)(const void *)&hook,.is_func=1};
    size_t size=build_synthetic_ko(elf,sizeof(elf),linuxdrv_host_elf_machine(),"spans","BSD","6.12.6 SMP","span_hook","span_export");
    assert(ctx && size);assert(!linuxdrv_loader_register_symbols(ctx,&symbol,1));
    linuxdrv_sha256_hex(elf,size,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_elf_load_buffer(ctx,elf,size,"",0,&module));
    assert(module->ro_size && module->rw_size && module->exec_size);
    assert(linuxdrv_usercopy_span_valid(module->rw_base,module->rw_size,1));
    assert(linuxdrv_usercopy_span_valid(module->ro_base,module->ro_size,0));
    assert(!linuxdrv_usercopy_span_valid(module->ro_base,1,1));
    assert(!linuxdrv_usercopy_span_valid(module->exec_base,1,0));
    assert(!linuxdrv_usercopy_span_valid(module->ro_base+module->ro_size-1,2,0));
    assert(!linuxdrv_module_data_span_valid(module->rw_base,1,2));
    linuxdrv_check_object_size(module->ro_base,1,true);
    rejected(module->ro_base,1,false);
    old=(uintptr_t)module->rw_base;
    assert(!linuxdrv_module_unload(module));assert(!linuxdrv_loader_ctx_destroy(ctx));
    assert(!linuxdrv_module_data_span_valid((const void *)old,1,0));
}
int main(void)
{
    unsigned char *p,destination[32];
    assert(!linuxdrv_memory_runtime_init());
    assert(linuxdrv_usercopy_span_valid(NULL,0,0));
    assert(!linuxdrv_usercopy_span_valid(NULL,1,0));
    assert(!linuxdrv_usercopy_span_valid((void *)(UINTPTR_MAX-1),4,0));
    assert(!linuxdrv_usercopy_span_valid(NULL,0,2));
    p=linuxdrv_memory_alloc(32,0xcc0,LINUXDRV_MEMORY_HEAP,0,NULL);assert(p);memset(p,0x3c,32);
    assert(linuxdrv_usercopy_span_valid(p,32,0));
    assert(linuxdrv_usercopy_span_valid(p+31,1,1));
    assert(!linuxdrv_usercopy_span_valid(p+31,2,0));
    assert(!linuxdrv_usercopy_span_valid(p,33,1));
    linuxdrv_check_object_size(p,32,true);linuxdrv_check_object_size(p,32,false);
    rejected(p+31,2,true);rejected(p,33,false);
    memset(destination,0xa5,sizeof(destination));
    assert(linuxdrv_copy_to_user(destination,p,32)==32);
    for(size_t i=0;i<sizeof(destination);i++)assert(destination[i]==0xa5);
    assert(linuxdrv_copy_to_user(NULL,NULL,0)==0);
    assert(linuxdrv_copy_to_user(NULL,NULL,64UL*1024*1024+1)==64UL*1024*1024+1);
    linuxdrv_memory_free(p,LINUXDRV_MEMORY_HEAP,0);
    assert(!linuxdrv_memory_span_valid(p,1));
    module_spans();
    assert(!linuxdrv_memory_runtime_fini());
    puts("PASS: checked heap/module RO/RW spans, wrap/overflow/text/freed-span refusal, fatal bounds enforcement and no host user-copy authorization");
    return 0;
}
