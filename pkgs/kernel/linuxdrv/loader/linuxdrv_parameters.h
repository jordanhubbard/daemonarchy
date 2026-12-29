/*- SPDX-License-Identifier: BSD-2-Clause
 * Private loader implementation for the measured Linux 6.12 amd64 parameter
 * profile. Only already-resolved, CRC-checked native operation-table imports
 * may supply setters/destructors. No foreign callback runs during load/dry-run.
 * Context load/init/exit/unload are serialized by the loader's caller.
 */
#ifndef LINUXDRV_PARAMETERS_PRIVATE_H
#define LINUXDRV_PARAMETERS_PRIVATE_H
#include "../kbi_providers/linuxdrv_abi_6_12_6_x86_64.h"

static const char *const ldrv_param_names[]={
    "param_ops_bool","param_ops_int","param_ops_ushort","param_ops_charp"
};
static const uint32_t ldrv_param_crcs[]={
    LDRV_ABI_CRC_param_ops_bool,LDRV_ABI_CRC_param_ops_int,
    LDRV_ABI_CRC_param_ops_ushort,LDRV_ABI_CRC_param_ops_charp
};
static const unsigned ldrv_param_widths[]={1,4,2,8};
struct ldrv_param_ops { uint32_t flags;uintptr_t set,get,release; };
struct ldrv_param_binding {
    uintptr_t address;
    struct ldrv_param_ops ops;
};
struct ldrv_parameter {
    unsigned char descriptor[LDRV_ABI_PARAM_SIZE];
    struct ldrv_param_ops ops;
    const char *name;
    void *argument;
    unsigned flags;
};
struct ldrv_parameters {
    unsigned count,attempted,owned;
    int error;
    char *args;
    struct ldrv_parameter entries[];
};
_Static_assert(sizeof(struct ldrv_param_ops)==LDRV_ABI_PARAM_OPS_SIZE,"private parameter table ABI");

static int ldrv_param_bind(struct ldrv_param_binding bindings[4],
    const struct linuxdrv_symbol *symbol,uintptr_t resolved)
{
    unsigned i;
    for(i=0;i<4;i++)if(!strcmp(symbol->name,ldrv_param_names[i])) {
        struct ldrv_param_ops ops;
        if(symbol->crc!=ldrv_param_crcs[i] || symbol->is_func || symbol->is_gpl ||
            symbol->data_size!=LDRV_ABI_PARAM_OPS_SIZE ||
            symbol->required_machine!=LINUXDRV_EM_X86_64 || !symbol->addr || !resolved)
            return LINUXDRV_ERR_NOEXEC;
        memcpy(&ops,(const void *)symbol->addr,sizeof(ops));
        if(ops.flags!=(i==0 ? LDRV_ABI_PARAM_OPS_NOARG : 0) || !ops.set || !ops.get ||
            (i==3 ? !ops.release : ops.release!=0))return LINUXDRV_ERR_NOEXEC;
        if(bindings[i].address && bindings[i].address!=resolved)return LINUXDRV_ERR_NOEXEC;
        bindings[i].address=resolved;bindings[i].ops=ops;
    }
    return 0;
}
static int ldrv_param_contains(const void *base,size_t size,const void *p,size_t n)
{
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)base;
    return base && a>=b && a-b<=size && n<=size-(a-b);
}
static size_t ldrv_param_readable(const struct linuxdrv_loaded_module *mod,const void *p)
{
    if(ldrv_param_contains(mod->ro_base,mod->ro_size,p,1))
        return mod->ro_size-((uintptr_t)p-(uintptr_t)mod->ro_base);
    if(ldrv_param_contains(mod->rw_base,mod->rw_size,p,1))
        return mod->rw_size-((uintptr_t)p-(uintptr_t)mod->rw_base);
    return 0;
}
static int ldrv_param_equal(const char *a,const char *b)
{
    for(;;a++,b++) {
        unsigned char x=*a=='-' ? '_' : (unsigned char)*a;
        unsigned char y=*b=='-' ? '_' : (unsigned char)*b;
        if(x!=y)return 0;
        if(!x)return 1;
    }
}
static void ldrv_params_destroy(struct ldrv_parameters *params)
{
    unsigned i;
    if(!params)return;
    for(i=0;params->owned && i<params->count;i++)if(params->entries[i].ops.release)
        (void)linuxdrv_call1((const void *)params->entries[i].ops.release,
            (uintptr_t)params->entries[i].argument);
    LDRV_FREE(params->args);LDRV_FREE(params);
}
static void ldrv_params_admit(struct ldrv_parameters *params)
{ if(params)params->owned=1; }
static int ldrv_params_prepare(const struct linuxdrv_loaded_module *mod,
    const void *section,size_t bytes,const char *args,
    const struct ldrv_param_binding bindings[4],struct ldrv_parameters **out)
{
    struct ldrv_parameters *params;
    size_t length=0,available;
    unsigned i,j,count;
    int error=LINUXDRV_ERR_NOEXEC;
    *out=NULL;
    if(args)while(length<=LINUXDRV_MAX_MODULE_ARGS && args[length])length++;
    if(length>LINUXDRV_MAX_MODULE_ARGS)return LINUXDRV_ERR_TOOBIG;
    if(bytes%LDRV_ABI_PARAM_SIZE || bytes/LDRV_ABI_PARAM_SIZE>LINUXDRV_MAX_PARAMETERS)
        return LINUXDRV_ERR_NOEXEC;
    if(!bytes && !length)return 0;
    if(bytes && (mod->e_machine!=LINUXDRV_EM_X86_64 ||
        ldrv_param_readable(mod,section)<bytes))return LINUXDRV_ERR_NOEXEC;
    count=(unsigned)(bytes/LDRV_ABI_PARAM_SIZE);
    params=LDRV_ZALLOC(sizeof(*params)+count*sizeof(params->entries[0]));
    if(!params)return LINUXDRV_ERR_NOMEM;
    if(length) {
        params->args=LDRV_ZALLOC(length+1);
        if(!params->args) { LDRV_FREE(params);return LINUXDRV_ERR_NOMEM; }
        memcpy(params->args,args,length+1);
    }
    /* Do not publish destructors until every descriptor is validated. A
     * malformed load must not free anything from the not-yet-live module. */
    for(i=0;i<count;i++) {
        struct ldrv_parameter *p=&params->entries[i];
        uintptr_t ops;
        uint16_t permissions;
        const unsigned char *source=(const unsigned char *)section+i*LDRV_ABI_PARAM_SIZE;
        memcpy(p->descriptor,source,LDRV_ABI_PARAM_SIZE);
        memcpy(&p->name,source+LDRV_ABI_PARAM_NAME,sizeof(p->name));
        memcpy(&ops,source+LDRV_ABI_PARAM_OPS,sizeof(ops));
        memcpy(&p->argument,source+LDRV_ABI_PARAM_ARG,sizeof(p->argument));
        memcpy(&permissions,source+LDRV_ABI_PARAM_PERM,sizeof(permissions));
        p->flags=source[LDRV_ABI_PARAM_FLAGS];
        available=ldrv_param_readable(mod,p->name);
        if(available>128)available=128;
        if(!available || !p->name[0] || !memchr(p->name,0,available) ||
            permissions&~0777U || p->flags&~3U)goto fail;
        for(j=0;j<i;j++)if(ldrv_param_equal(p->name,params->entries[j].name))goto fail;
        for(j=0;j<4;j++)if(bindings[j].address && bindings[j].address==ops)break;
        if(j==4) { error=-95;goto fail; }
        if(!ldrv_param_contains(mod->rw_base,mod->rw_size,p->argument,ldrv_param_widths[j]))goto fail;
        /* The native address or its in-arena data mirror came from a checked
         * import. Detect any later relocation that overwrote its fields. */
        {
            struct ldrv_param_ops actual;
            memcpy(&actual,(const void *)ops,sizeof(actual));
            if(actual.flags!=bindings[j].ops.flags || actual.set!=bindings[j].ops.set ||
                actual.get!=bindings[j].ops.get || actual.release!=bindings[j].ops.release)goto fail;
        }
        p->ops=bindings[j].ops;
    }
    params->count=count;*out=params;return 0;
fail:
    /* count is still zero: no foreign/native parameter destructor is called. */
    ldrv_params_destroy(params);return error;
}
static int ldrv_param_space(unsigned char c)
{ return c==' ' || c=='\t' || c=='\n' || c=='\r' || c=='\v' || c=='\f'; }
/* Linux option syntax permits double-quoted whitespace, no quote escaping,
 * and a first '=' separator. Single quotes and backslashes are literal bytes.
 * Keep the original token length to advance past a stripped closing quote. */
static char *ldrv_param_token(char *cursor,char **name,char **value)
{
    char *start,*end,*equals=NULL,*tail;
    int quoted=0,whole;
    while(ldrv_param_space((unsigned char)*cursor))cursor++;
    whole=*cursor=='"';if(whole) { cursor++;quoted=1; }
    start=cursor;
    while(*cursor && (quoted || !ldrv_param_space((unsigned char)*cursor))) {
        if(*cursor=='=' && !equals && cursor!=start)equals=cursor;
        if(*cursor=='"')quoted=!quoted;
        cursor++;
    }
    end=cursor;tail=*cursor ? cursor+1 : cursor;
    *name=start;*value=NULL;
    if(equals) {
        *equals=0;*value=equals+1;
        if(**value=='"') { (*value)++;if(end>start && end[-1]=='"')end[-1]=0; }
    }
    if(whole && end>start && end[-1]=='"')end[-1]=0;
    *end=0;
    while(ldrv_param_space((unsigned char)*tail))tail++;
    return tail;
}
static int ldrv_params_apply(struct ldrv_parameters *params,const char *module)
{
    char *cursor,*name,*value;
    unsigned i;
    if(!params)return 0;
    if(params->attempted)return params->error;
    params->attempted=1;cursor=params->args;
    while(cursor && *cursor) {
        cursor=ldrv_param_token(cursor,&name,&value);
        if(!value && !strcmp(name,"--")) {
            if(*cursor)printf("linuxdrv: %s: parameters after -- ignored\n",module);
            break;
        }
        if(!*name)continue;
        for(i=0;i<params->count;i++)if(ldrv_param_equal(name,params->entries[i].name))break;
        if(i==params->count) {
            /* These Linux generic options have real scheduling/debug effects
             * which are not implemented by this loader profile. */
            if(!strcmp(name,"async_probe") || !strcmp(name,"dyndbg")) {
                params->error=-95;break;
            }
            printf("linuxdrv: %s: unknown parameter '%s' ignored\n",module,name);continue;
        }
        if(params->entries[i].flags) { params->error=-95;break; }
        if(!value && !(params->entries[i].ops.flags&LDRV_ABI_PARAM_OPS_NOARG)) {
            params->error=LINUXDRV_ERR_INVAL;break;
        }
        params->error=(int)(int32_t)linuxdrv_call2((const void *)params->entries[i].ops.set,
            (uintptr_t)value,(uintptr_t)params->entries[i].descriptor);
        if(params->error)break;
    }
    return params->error;
}
#endif
