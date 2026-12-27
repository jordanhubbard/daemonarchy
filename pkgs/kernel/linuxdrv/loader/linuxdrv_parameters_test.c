/*- SPDX-License-Identifier: BSD-2-Clause
 * Portable tests of the actual private loader parameter runtime. The bound
 * operation tables are the real native Core implementation, not test setters.
 * Native ELF integration is exercised separately on the matching worker/VM.
 */
#include "../include/linuxdrv_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define LDRV_ZALLOC(n) calloc(1,(n))
#define LDRV_FREE(p) free(p)
#include "linuxdrv_parameters.h"
struct descriptor {
    const char *name;void *module;const void *ops;
    uint16_t permissions;int8_t level;uint8_t flags;void *argument;
};
_Static_assert(sizeof(struct descriptor)==40,"independent descriptor ABI");
static const char names[]="enabled\0index\0vhci_port_mask\0id\0";
struct fixture {
    struct linuxdrv_loaded_module module;
    struct {
        unsigned char enabled;int index;uint16_t mask;char *id;
        struct descriptor parameters[4];
        unsigned char mirrors[4][32];
    } data;
    struct ldrv_param_binding bindings[4];
};
static const struct linuxdrv_symbol *symbol(const char *name)
{
    struct linuxdrv_kbi_provider *p=linuxdrv_core_provider_get();size_t i;
    for(i=0;i<p->sym_count;i++)if(!strcmp(name,p->syms[i].name))return &p->syms[i];
    assert(!"missing real Core operation table");return NULL;
}
static void setup(struct fixture *f,int mirrors)
{
    unsigned i,offset=0;void *targets[4];
    memset(f,0,sizeof(*f));
    f->module.e_machine=LINUXDRV_EM_X86_64;
    f->module.ro_base=(uint8_t *)(uintptr_t)names;f->module.ro_size=sizeof(names);
    f->module.rw_base=(uint8_t *)&f->data;f->module.rw_size=sizeof(f->data);
    f->data.index=-1;f->data.mask=0xabcd;f->data.id="literal-default";
    targets[0]=&f->data.enabled;targets[1]=&f->data.index;
    targets[2]=&f->data.mask;targets[3]=&f->data.id;
    for(i=0;i<4;i++) {
        const struct linuxdrv_symbol *s=symbol(ldrv_param_names[i]);
        uintptr_t address=s->addr;
        if(mirrors) { memcpy(f->data.mirrors[i],(const void *)address,32);address=(uintptr_t)f->data.mirrors[i]; }
        assert(!ldrv_param_bind(f->bindings,s,address));
        f->data.parameters[i]=(struct descriptor){names+offset,NULL,(const void *)address,0444,-1,0,targets[i]};
        offset+=(unsigned)strlen(names+offset)+1;
    }
}
static struct ldrv_parameters *prepare(struct fixture *f,const char *args)
{
    struct ldrv_parameters *p=NULL;
    assert(!ldrv_params_prepare(&f->module,f->data.parameters,sizeof(f->data.parameters),args,f->bindings,&p));
    assert(p);return p;
}
static void reject(struct fixture *f,int expected)
{
    struct ldrv_parameters *p=(void *)(uintptr_t)1;
    assert(ldrv_params_prepare(&f->module,f->data.parameters,sizeof(f->data.parameters),"id=x",f->bindings,&p)==expected);
    assert(!p && !linuxdrv_param_allocation_count());
}
static void parse_case(const char *args,int error,int index,unsigned mask,int enabled,const char *id)
{
    struct fixture f;struct ldrv_parameters *p;
    setup(&f,1);p=prepare(&f,args);ldrv_params_admit(p);
    assert(ldrv_params_apply(p,"parameter-test")==error);
    assert(f.data.index==index && f.data.mask==mask && f.data.enabled==enabled);
    assert(!strcmp(f.data.id,id));
    /* Failed/successful argument application is not repeated on init retry. */
    assert(ldrv_params_apply(p,"parameter-test")==error);
    ldrv_params_destroy(p);assert(!linuxdrv_param_allocation_count());
}
int main(void)
{
    struct fixture f;struct ldrv_parameters *p=NULL;
    char arguments[128],long_string[1032],*large;
    unsigned i;unsigned baseline;
    assert(!linuxdrv_memory_runtime_init());baseline=linuxdrv_memory_allocation_count();
    parse_case("index=-17 vhci-port-mask=0xff enabled id=\"Apple T2\"",0,-17,255,1,"Apple T2");
    parse_case("id=first id=second index=2 index=-3",0,-3,0xabcd,0,"second");
    parse_case("id=owned index=2147483648",-34,-1,0xabcd,0,"owned");
    parse_case("id=owned index=2147483648!",-22,-1,0xabcd,0,"owned");
    parse_case("enabled=off index",-22,-1,0xabcd,0,"literal-default");
    parse_case("id",-22,-1,0xabcd,0,"literal-default");
    parse_case("enabled=",-22,-1,0xabcd,0,"literal-default");
    parse_case("unknown=value index=4 -- index=99",0,4,0xabcd,0,"literal-default");
    parse_case("id=\"unfinished",0,-1,0xabcd,0,"unfinished");
    parse_case("\"id=whole quoted value\"",0,-1,0xabcd,0,"whole quoted value");
    parse_case("id=a\" b\"",0,-1,0xabcd,0,"a\" b\"");
    parse_case("id='a b'",0,-1,0xabcd,0,"'a");
    parse_case("id=a\\b",0,-1,0xabcd,0,"a\\b");
    parse_case("id=a=b",0,-1,0xabcd,0,"a=b");
    parse_case("id=--",0,-1,0xabcd,0,"--");
    parse_case("async_probe=true",-95,-1,0xabcd,0,"literal-default");
    parse_case("dyndbg=+p",-95,-1,0xabcd,0,"literal-default");
    /* Copied argument strings survive caller storage changes before init. */
    setup(&f,0);strcpy(arguments,"id=retained index=7");p=prepare(&f,arguments);
    memset(arguments,0xa5,sizeof(arguments));ldrv_params_admit(p);
    assert(!ldrv_params_apply(p,"parameter-test") && f.data.index==7 && !strcmp(f.data.id,"retained"));
    /* Exit can overwrite parameter storage: ownership remains native. */
    f.data.id=(void *)(uintptr_t)0xdeaddead;ldrv_params_destroy(p);
    assert(!linuxdrv_param_allocation_count());
    /* Preparing/discarding a load or dry-run never invokes destructors. */
    setup(&f,0);assert(!linuxdrv_param_ops_charp.set("existing",&f.data.parameters[3]));
    p=prepare(&f,"");ldrv_params_destroy(p);assert(linuxdrv_param_allocation_count()==1);
    linuxdrv_param_ops_charp.release(&f.data.id);assert(!linuxdrv_param_allocation_count());
    /* Known dangerous/hardware flags cannot silently bypass host policy. */
    for(i=1;i<=2;i++) {
        setup(&f,0);f.data.parameters[1].flags=(uint8_t)i;p=prepare(&f,"index=8");ldrv_params_admit(p);
        assert(ldrv_params_apply(p,"parameter-test")==-95 && f.data.index==-1);ldrv_params_destroy(p);
    }
    setup(&f,0);f.data.parameters[1].flags=128;reject(&f,-8);
    setup(&f,0);f.data.parameters[1].permissions=01000;reject(&f,-8);
    setup(&f,0);f.data.parameters[1].name=(void *)(uintptr_t)1;reject(&f,-8);
    setup(&f,0);f.data.parameters[1].name=f.data.parameters[0].name;reject(&f,-8);
    setup(&f,0);f.data.parameters[1].argument=(void *)(uintptr_t)names;reject(&f,-8);
    setup(&f,0);f.data.parameters[1].argument=(char *)&f.data+sizeof(f.data)-1;reject(&f,-8);
    setup(&f,0);f.data.parameters[1].ops=(void *)(uintptr_t)1;reject(&f,-95);
    setup(&f,1);f.data.mirrors[1][8]^=1;reject(&f,-8);
    setup(&f,1);f.data.mirrors[1][0]=1;reject(&f,-8);
    /* Bad metadata after a valid charp entry must not run any destructor. */
    setup(&f,0);assert(!linuxdrv_param_ops_charp.set("existing",&f.data.parameters[3]));
    f.data.parameters[2].argument=NULL;
    assert(ldrv_params_prepare(&f.module,f.data.parameters,sizeof(f.data.parameters),"",f.bindings,&p)==-8 && !p);
    assert(linuxdrv_param_allocation_count()==1);linuxdrv_param_ops_charp.release(&f.data.id);
    setup(&f,0);
    assert(ldrv_params_prepare(&f.module,(void *)(uintptr_t)1,40,"",f.bindings,&p)==-8 && !p);
    assert(ldrv_params_prepare(&f.module,f.data.parameters,41,"",f.bindings,&p)==-8 && !p);
    assert(ldrv_params_prepare(&f.module,f.data.parameters,129*40,"",f.bindings,&p)==-8 && !p);
    /* Verify import admission: zero CRC, GPL/machine/type/size mismatches. */
    for(i=0;i<5;i++) {
        struct linuxdrv_symbol bad=*symbol("param_ops_charp");
        struct ldrv_param_binding bindings[4]={{0}};
        if(i==0)bad.crc=0;if(i==1)bad.is_gpl=1;if(i==2)bad.required_machine=LINUXDRV_EM_AARCH64;
        if(i==3)bad.is_func=1;if(i==4)bad.data_size=64;
        assert(ldrv_param_bind(bindings,&bad,bad.addr)==-8);
    }
    memset(long_string,'x',sizeof(long_string));memcpy(long_string,"id=",3);
    long_string[3+1024]=0;setup(&f,0);p=prepare(&f,long_string);ldrv_params_admit(p);
    assert(!ldrv_params_apply(p,"parameter-test") && strlen(f.data.id)==1024);ldrv_params_destroy(p);
    long_string[3+1024]='x';long_string[3+1025]=0;setup(&f,0);p=prepare(&f,long_string);ldrv_params_admit(p);
    assert(ldrv_params_apply(p,"parameter-test")==-28 && !strcmp(f.data.id,"literal-default"));ldrv_params_destroy(p);
    large=malloc(LINUXDRV_MAX_MODULE_ARGS+2);assert(large);memset(large,' ',LINUXDRV_MAX_MODULE_ARGS+1);
    large[LINUXDRV_MAX_MODULE_ARGS]=0;setup(&f,0);p=prepare(&f,large);ldrv_params_admit(p);
    assert(!ldrv_params_apply(p,"parameter-test"));ldrv_params_destroy(p);
    large[LINUXDRV_MAX_MODULE_ARGS]=' ';large[LINUXDRV_MAX_MODULE_ARGS+1]=0;
    assert(ldrv_params_prepare(&f.module,NULL,0,large,f.bindings,&p)==-7 && !p);free(large);
    assert(!ldrv_params_prepare(&f.module,NULL,0,"",f.bindings,&p) && !p);
    assert(!linuxdrv_param_allocation_count() && linuxdrv_memory_allocation_count()==baseline);
    assert(!linuxdrv_memory_runtime_fini());
    puts("PASS: real parameter application, copied args, quote/dash/error semantics, immutable metadata admission, poisoned-exit cleanup and load/dry-run refusal lifetime");
    return 0;
}
