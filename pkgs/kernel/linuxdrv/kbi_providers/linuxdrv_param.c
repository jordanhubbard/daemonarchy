/*- SPDX-License-Identifier: BSD-2-Clause
 * Independently implemented scalar parameter operations for the measured
 * Linux 6.12 amd64 ABI. These tables do not implement argument discovery,
 * command-line parsing or sysfs publication; the loader owns those boundaries.
 */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stdio.h>
#include <string.h>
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
