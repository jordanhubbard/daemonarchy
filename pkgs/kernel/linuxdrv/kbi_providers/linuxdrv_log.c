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
#include <sys/proc.h>
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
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

int linuxdrv_snprintf(char *dst,size_t capacity,const char *format,...)
{
    size_t limit;int n;va_list ap;
    if(capacity && dst)dst[0]=0;
    if((!dst && capacity) || capacity>0x7fffffffU || !format)return -22;
    for(limit=0;limit<4097 && format[limit];limit++) {}
    if(limit>4096 || !format_supported(format)) {
#ifdef _KERNEL
        printf("linuxdrv: unsupported snprintf format (numeric/string profile required)\n");
#else
        fputs("linuxdrv: unsupported snprintf format (numeric/string profile required)\n",stderr);
#endif
        return -22;
    }
    va_start(ap,format);n=vsnprintf(dst,capacity,format,ap);va_end(ap);
    return n;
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
static void dev_emit(const void *device,const char *level,const char *metadata,const char *format,va_list ap)
{
    const char *name="(NULL device)";char prefix[832];
    if(device) {
        memcpy(&name,(const uint8_t *)device+LDRV_ABI_DEVICE_INIT_NAME,sizeof(name));
        if(!name)memcpy(&name,(const uint8_t *)device+LDRV_ABI_DEVICE_KOBJECT_NAME,sizeof(name));
        if(!name)name="(unnamed)";
    }
    (void)snprintf(prefix,sizeof(prefix),"linuxdrv: %s %.255s: %s",level,name,metadata);
    (void)emit(prefix,format,ap);
}
#define DEVICE_LOG(fn,level) \
void fn(const void *device,const char *format,...) \
{ va_list ap;va_start(ap,format);dev_emit(device,level,"",format,ap);va_end(ap); }
DEVICE_LOG(linuxdrv_dev_err,"error")
DEVICE_LOG(linuxdrv_dev_warn,"warning")
DEVICE_LOG(linuxdrv_dev_notice,"notice")
DEVICE_LOG(linuxdrv_dev_info,"info")
#undef DEVICE_LOG

static const void *image_pointer(const void *image,unsigned offset)
{
    /* All admitted device/descriptor images have measured eight-byte
     * alignment. Load the binding once while its caller-held device is live. */
    return (const void *)__atomic_load_n((const uintptr_t *)((const uint8_t *)image+offset),__ATOMIC_RELAXED);
}
const char *linuxdrv_dev_driver_string(const void *device)
{
    const void *image;const char *name;
    if(!device)return "";
    image=image_pointer(device,LDRV_ABI_DEVICE_DRIVER);
    if(!image)image=image_pointer(device,LDRV_ABI_DEVICE_BUS);
    if(!image)image=image_pointer(device,LDRV_ABI_DEVICE_CLASS);
    if(!image)return "";
    /* The measured device_driver, bus_type and class all begin with name. */
    name=image_pointer(image,0);return name ? name : "";
}

static size_t metadata_field(char *text,size_t used,const char *key,const char *value)
{
    int n=snprintf(text+used,512-used,"%s%.80s ",key,value ? value : "");
    if(n<0)return used;
    return (size_t)n>=512-used ? 511 : used+(size_t)n;
}
static void debug_metadata(const void *descriptor,char *text)
{
    const uint8_t *bytes=descriptor;unsigned flags,line;size_t used=0;char value[32];
    text[0]=0;if(!descriptor)return;
    flags=__atomic_load_n(bytes+LDRV_ABI_DDEBUG_FLAGS,__ATOMIC_RELAXED);
    /* PRINT controls the foreign call site, not this already-entered function.
     * Static-key registration and a user-facing debug control are separate. */
    if(flags&16U) {
#ifdef _KERNEL
        (void)snprintf(value,sizeof(value),"%lu",(unsigned long)curthread->td_tid);
#else
        (void)snprintf(value,sizeof(value),"%lu",(unsigned long)(uintptr_t)pthread_self());
#endif
        used=metadata_field(text,used,"tid=",value);
    }
    if(flags&2U)used=metadata_field(text,used,"module=",image_pointer(descriptor,LDRV_ABI_DDEBUG_MODNAME));
    if(flags&4U)used=metadata_field(text,used,"function=",image_pointer(descriptor,LDRV_ABI_DDEBUG_FUNCTION));
    if(flags&32U)used=metadata_field(text,used,"source=",image_pointer(descriptor,LDRV_ABI_DDEBUG_FILENAME));
    if(flags&8U) {
        line=(unsigned)bytes[LDRV_ABI_DDEBUG_LINE_WORD] |
            ((unsigned)bytes[LDRV_ABI_DDEBUG_LINE_WORD+1]<<8) |
            ((unsigned)(bytes[LDRV_ABI_DDEBUG_LINE_WORD+2]&3U)<<16);
        (void)snprintf(value,sizeof(value),"%u",line);
        (void)metadata_field(text,used,"line=",value);
    }
}
void linuxdrv_dynamic_pr_debug(const void *descriptor,const char *format,...)
{
    char metadata[512],prefix[544];va_list ap;
    debug_metadata(descriptor,metadata);
    (void)snprintf(prefix,sizeof(prefix),"linuxdrv: debug %s",metadata);
    va_start(ap,format);(void)emit(prefix,format,ap);va_end(ap);
}
void linuxdrv_dynamic_dev_debug(const void *descriptor,const void *device,const char *format,...)
{
    char metadata[512];va_list ap;
    debug_metadata(descriptor,metadata);
    va_start(ap,format);dev_emit(device,"debug",metadata,format,ap);va_end(ap);
}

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

/* The foreign state owns its counters and raw lock. A contended logging path
 * drops immediately, including restoration of the caller's original IRQ state.
 * Numeric offsets are measured; no Linux structure is cast to a native lock. */
int linuxdrv_ratelimit(void *state,const char *function)
{
    uint8_t *bytes=state;unsigned long irq,now,start;int32_t interval,burst,printed,missed;
    uint32_t flags;int allowed,report=0;
    interval=__atomic_load_n((int32_t *)(bytes+LDRV_ABI_RATELIMIT_INTERVAL),__ATOMIC_RELAXED);
    if(!interval)return 1;
    burst=__atomic_load_n((int32_t *)(bytes+LDRV_ABI_RATELIMIT_BURST),__ATOMIC_RELAXED);
    if(!linuxdrv_sync_spin_trylock_irqsave(state,&irq))return 0;
    now=linuxdrv_timer_now();
    memcpy(&start,bytes+LDRV_ABI_RATELIMIT_BEGIN,sizeof(start));
    memcpy(&printed,bytes+LDRV_ABI_RATELIMIT_PRINTED,sizeof(printed));
    memcpy(&missed,bytes+LDRV_ABI_RATELIMIT_MISSED,sizeof(missed));
    memcpy(&flags,bytes+LDRV_ABI_RATELIMIT_FLAGS,sizeof(flags));
    if(!start)start=now;
    if((long)(now-(start+(unsigned long)interval))>0) {
        start=now;printed=0;
        if(!(flags&1U)) { report=missed;missed=0; }
    }
    allowed=burst>printed && burst!=0;
    if(allowed)printed++;
    else if(missed<2147483647)missed++;
    memcpy(bytes+LDRV_ABI_RATELIMIT_BEGIN,&start,sizeof(start));
    memcpy(bytes+LDRV_ABI_RATELIMIT_PRINTED,&printed,sizeof(printed));
    memcpy(bytes+LDRV_ABI_RATELIMIT_MISSED,&missed,sizeof(missed));
    linuxdrv_sync_spin_unlock_irqrestore(state,irq);
    if(report>0)linuxdrv_printk("\0014%.128s: %d callbacks suppressed\n",function ? function : "linuxdrv",report);
    return allowed;
}
