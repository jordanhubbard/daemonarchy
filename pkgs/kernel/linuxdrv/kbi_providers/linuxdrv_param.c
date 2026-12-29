/*- SPDX-License-Identifier: BSD-2-Clause
 * Independently implemented parameter operations for the measured
 * Linux 6.12 amd64 ABI. These tables do not implement argument discovery,
 * command-line parsing or sysfs publication. The loader applies arguments and
 * destroys owned values after callbacks drain; sysfs publication is separate.
 */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#ifdef __amd64__
#include <machine/cpufunc.h>
#endif
#else
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#endif

_Static_assert(sizeof(struct linuxdrv_param_ops)==LDRV_ABI_PARAM_OPS_SIZE,"parameter operations size");
_Static_assert(__builtin_offsetof(struct linuxdrv_param_ops,flags)==LDRV_ABI_PARAM_OPS_FLAGS,"parameter flags");
_Static_assert(__builtin_offsetof(struct linuxdrv_param_ops,set)==LDRV_ABI_PARAM_OPS_SET,"parameter setter");
_Static_assert(__builtin_offsetof(struct linuxdrv_param_ops,get)==LDRV_ABI_PARAM_OPS_GET,"parameter getter");
_Static_assert(__builtin_offsetof(struct linuxdrv_param_ops,release)==LDRV_ABI_PARAM_OPS_FREE,"parameter destructor");

static void *argument(const void *descriptor)
{
    void *p=NULL;
    if(descriptor)memcpy(&p,(const char *)descriptor+LDRV_ABI_PARAM_ARG,sizeof(p));
    return p;
}
static int set_int(const char *text,const void *descriptor)
{
    void *target=argument(descriptor);
    int value,error;
    if(!target)return -22;
    error=linuxdrv_kstrtoint(text,0,&value);
    if(!error)memcpy(target,&value,sizeof(value));
    return error;
}
static int get_int(char *buffer,const void *descriptor)
{
    void *target=argument(descriptor);
    int value;
    if(!target || !buffer)return -22;
    memcpy(&value,target,sizeof(value));
    return snprintf(buffer,32,"%d\n",value);
}
static int set_ushort(const char *text,const void *descriptor)
{
    void *target=argument(descriptor);
    int value,error;
    uint16_t narrow;
    /* The unsigned conversion rejects even negative zero. The existing
     * signed parser preserves syntax/64-bit-overflow precedence; every
     * positive value outside its signed range also exceeds uint16_t. */
    if(!target || !text || text[0]=='-')return -22;
    error=linuxdrv_kstrtoint(text,0,&value);
    if(error)return error;
    if(value<0 || value>65535)return -34;
    narrow=(uint16_t)value;memcpy(target,&narrow,sizeof(narrow));return 0;
}
static int get_ushort(char *buffer,const void *descriptor)
{
    void *target=argument(descriptor);
    uint16_t value;
    if(!target || !buffer)return -22;
    memcpy(&value,target,sizeof(value));
    return snprintf(buffer,32,"%u\n",(unsigned)value);
}
static int set_bool(const char *text,const void *descriptor)
{
    void *target=argument(descriptor);
    unsigned char value;
    if(!target)return -22;
    if(!text)value=1;
    else if(text[0] && strchr("YyTt1",text[0]))value=1;
    else if(text[0] && strchr("NnFf0",text[0]))value=0;
    else if((text[0]=='o' || text[0]=='O') && (text[1]=='n' || text[1]=='N'))value=1;
    else if((text[0]=='o' || text[0]=='O') && (text[1]=='f' || text[1]=='F'))value=0;
    else return -22;
    memcpy(target,&value,sizeof(value));return 0;
}
static int get_bool(char *buffer,const void *descriptor)
{
    void *target=argument(descriptor);
    unsigned char value;
    if(!target || !buffer)return -22;
    memcpy(&value,target,sizeof(value));
    buffer[0]=value ? 'Y' : 'N';buffer[1]='\n';buffer[2]=0;return 2;
}
const struct linuxdrv_param_ops linuxdrv_param_ops_bool={LDRV_ABI_PARAM_OPS_NOARG,set_bool,get_bool,NULL};
const struct linuxdrv_param_ops linuxdrv_param_ops_int={0,set_int,get_int,NULL};
const struct linuxdrv_param_ops linuxdrv_param_ops_ushort={0,set_ushort,get_ushort,NULL};

/* Only strings allocated by this API may be released: defaults can point at
 * foreign read-only storage. Module parameter operations are serialized by
 * their caller. The registry lock also permits independent owners to set/free
 * parameters concurrently. Tracked heap allocations keep Core unload busy.
 * The loader destroys parameters after callback drain and before arena free. */
#define STRING_SLOTS 128U
static struct { void *argument,*value; } strings[STRING_SLOTS];
#ifdef _KERNEL
static struct mtx string_gate;
MTX_SYSINIT(linuxdrv_param_gate,&string_gate,"linuxdrv parameters",MTX_SPIN);
static void string_lock(void) { mtx_lock_spin(&string_gate); }
static void string_unlock(void) { mtx_unlock_spin(&string_gate); }
static int string_sleepable(void)
{
    if(curthread->td_critnest || curthread->td_intr_nesting_level || !THREAD_CAN_SLEEP())return 0;
#ifdef __amd64__
    if(!(read_rflags()&0x200))return 0;
#endif
    return 1;
}
#else
static pthread_mutex_t string_gate=PTHREAD_MUTEX_INITIALIZER;
static void string_lock(void) { (void)pthread_mutex_lock(&string_gate); }
static void string_unlock(void) { (void)pthread_mutex_unlock(&string_gate); }
static int string_sleepable(void) { return 1; }
#endif
unsigned linuxdrv_param_allocation_count(void)
{
    unsigned i,n=0;
    string_lock();for(i=0;i<STRING_SLOTS;i++)n+=strings[i].value!=NULL;string_unlock();return n;
}
static void free_charp(void *target)
{
    void *value,*owned=NULL;
    unsigned i;
    if(!target)return;
    string_lock();
    for(i=0;i<STRING_SLOTS;i++)if(strings[i].value && strings[i].argument==target) {
        owned=strings[i].value;memset(&strings[i],0,sizeof(strings[i]));break;
    }
    string_unlock();
    if(!owned) {
        memcpy(&value,target,sizeof(value));
        string_lock();
        for(i=0;i<STRING_SLOTS;i++)if(strings[i].value && strings[i].value==value) {
            owned=strings[i].value;memset(&strings[i],0,sizeof(strings[i]));break;
        }
        string_unlock();
    }
    if(owned)linuxdrv_memory_free(owned,LINUXDRV_MEMORY_HEAP,0);
}
static int set_charp(const char *text,const void *descriptor)
{
    void *target=argument(descriptor),*value=NULL;
    size_t length;
    unsigned i;
    if(!target || !text)return -22;
    if(!string_sleepable())return -11;
    length=linuxdrv_strnlen(text,1025);
    if(length>1024)return -28;
    free_charp(target);
    memcpy(target,&value,sizeof(value));
    value=linuxdrv_memory_alloc(length+1,0xcc0U,LINUXDRV_MEMORY_HEAP,0,NULL);
    if(!value)return -12;
    memcpy(value,text,length+1);
    string_lock();
    for(i=0;i<STRING_SLOTS;i++)if(!strings[i].value) {
        strings[i].value=value;strings[i].argument=target;break;
    }
    string_unlock();
    if(i==STRING_SLOTS) { linuxdrv_memory_free(value,LINUXDRV_MEMORY_HEAP,0);return -12; }
    memcpy(target,&value,sizeof(value));return 0;
}
static int get_charp(char *buffer,const void *descriptor)
{
    void *target=argument(descriptor);
    const char *value;
    int n;
    if(!target || !buffer)return -22;
    memcpy(&value,target,sizeof(value));
    n=snprintf(buffer,4096,"%s\n",value ? value : "(null)");
    return n>=4096 ? 4095 : n;
}
const struct linuxdrv_param_ops linuxdrv_param_ops_charp={0,set_charp,get_charp,free_charp};
