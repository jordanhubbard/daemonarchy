/*- SPDX-License-Identifier: BSD-2-Clause
 * Bounded numeric/string printk profile. No allocation or shared formatting
 * buffer: callable from foreign IRQ/critical sections. Linux pointer extensions
 * and dynamic widths need their own qualification; never forward them to BSD
 * printf, where they could expose pointers or consume different arguments.
 */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kdb.h>
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

static int member(char c, const char *set)
{ return c && strchr(set,c)!=NULL; }

static int format_supported(const char *f)
{
    size_t i=0;
    while(f[i]) {
        unsigned number,length=0,zero=0,sharp=0,precision=0;
        if(i>=4096 || f[i]=='\001')return 0;
        if(f[i++]!='%')continue;
        if(f[i]=='%') { i++;continue; }
        while(member(f[i],"-#0")) {
            zero|=f[i]=='0';sharp|=f[i]=='#';
            if(++i>=4096)return 0;
        }
        number=0;
        while(f[i]>='0' && f[i]<='9') {
            number=number*10+(unsigned)(f[i++]-'0');
            if(number>512)return 0;
        }
        if(f[i]=='.') {
            i++;number=0;precision=1;
            while(f[i]>='0' && f[i]<='9') {
                number=number*10+(unsigned)(f[i++]-'0');
                if(number>512)return 0;
            }
        }
        if(member(f[i],"hlzt")) {
            char first=f[i++];length=1;
            if((first=='h' || first=='l') && f[i]==first)i++;
        }
        if(!member(f[i],"diuoxX") && !(length==0 && member(f[i],"cs")))return 0;
        /* BSD kvprintf differs for sign-space, unsigned plus, uppercase sharp
         * prefixes and integer precision. Admit only the shared semantics. */
        if(sharp && !member(f[i],"ox"))return 0;
        if(zero && member(f[i],"cs"))return 0;
        if(precision && f[i]!='s')return 0;
        i++;
    }
    return 1;
}

int linuxdrv_log_format(char *dst,size_t capacity,const char *format,va_list ap)
{
    int n;size_t limit;
    if(!dst || !capacity || capacity>LINUXDRV_LOG_MAX)return -22;
    dst[0]=0;
    if(!format)return -22;
    for(limit=0;limit<4097 && format[limit];limit++) {}
    if(limit>4096)return -22;
    /* Linux severity/default/continuation prefixes are record metadata. */
    while(format[0]=='\001') {
        if(!member(format[1],"01234567cd"))return -22;
        format+=2;
    }
    if(!format_supported(format))return -22;
    n=vsnprintf(dst,capacity,format,ap);
    if(n<0) { dst[0]=0;return -22; }
    if((size_t)n>=capacity)n=(int)capacity-1;
    if(memchr(dst,0,(size_t)n)) { dst[0]=0;return -22; }
    return n;
}

static int emit(const char *prefix,const char *format,va_list ap)
{
    char text[LINUXDRV_LOG_MAX];int n;
    n=linuxdrv_log_format(text,sizeof(text),format,ap);
#ifdef _KERNEL
    if(n<0)printf("linuxdrv: unsupported printk format (numeric/string profile required)\n");
    else printf("%s%s",prefix,text);
#else
    if(n<0)fputs("linuxdrv: unsupported printk format (numeric/string profile required)\n",stderr);
    else { fputs(prefix,stderr);(void)fwrite(text,1,(size_t)n,stderr); }
#endif
    return n;
}

int linuxdrv_printk(const char *format,...)
{
    va_list ap;int n;
    va_start(ap,format);n=emit("",format,ap);va_end(ap);return n;
}

void linuxdrv_warn_printk(const char *format,...)
{
    va_list ap;
    va_start(ap,format);(void)emit("linuxdrv: warning: ",format,ap);va_end(ap);
}

/* Linux callers hold their device while printing. Read only the two measured
 * name pointers; no newbus lookup, device reference or allocation in IRQ paths.
 * The logger owns its prefix buffer, never the borrowed device/name storage. */
static void dev_emit(const void *device,const char *level,const char *format,va_list ap)
{
    const char *name="(NULL device)";char prefix[320];
    if(device) {
        memcpy(&name,(const uint8_t *)device+LDRV_ABI_DEVICE_INIT_NAME,sizeof(name));
        if(!name)memcpy(&name,(const uint8_t *)device+LDRV_ABI_DEVICE_KOBJECT_NAME,sizeof(name));
        if(!name)name="(unnamed)";
    }
    (void)snprintf(prefix,sizeof(prefix),"linuxdrv: %s %.255s: ",level,name);
    (void)emit(prefix,format,ap);
}
#define DEVICE_LOG(fn,level) \
void fn(const void *device,const char *format,...) \
{ va_list ap;va_start(ap,format);dev_emit(device,level,format,ap);va_end(ap); }
DEVICE_LOG(linuxdrv_dev_err,"error")
DEVICE_LOG(linuxdrv_dev_warn,"warning")
DEVICE_LOG(linuxdrv_dev_notice,"notice")
DEVICE_LOG(linuxdrv_dev_info,"info")
#undef DEVICE_LOG

void linuxdrv_dump_stack(void)
{
#ifdef _KERNEL
    kdb_backtrace();
#else
    /* The host model supplies one frame; actual kernel stacks use KDB. */
    fprintf(stderr,"linuxdrv: stack caller=%p\n",__builtin_return_address(0));
#endif
}

void linuxdrv_bug(void)
{
#ifdef _KERNEL
    panic("linuxdrv: Linux BUG_func reached");
#else
    fputs("linuxdrv: Linux BUG_func reached\n",stderr);abort();
#endif
}

void linuxdrv_fortify_panic(uint8_t reason,size_t available,size_t requested)
{
    /* Linux 6.12 passes a numeric reason plus two sizes, not a function-name
     * pointer. Always terminate: returning would continue an unsafe access. */
#ifdef _KERNEL
    panic("linuxdrv: Linux fortify failure reason=%u available=%zu requested=%zu",
        (unsigned)reason,available,requested);
#else
    fprintf(stderr,"linuxdrv: Linux fortify failure reason=%u available=%zu requested=%zu\n",
        (unsigned)reason,available,requested);abort();
#endif
}
