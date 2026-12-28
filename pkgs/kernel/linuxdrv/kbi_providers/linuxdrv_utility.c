/*- SPDX-License-Identifier: BSD-2-Clause
 * Independent implementation of the selected Linux 6.12 amd64 utility ABI.
 * HZ=250, DEBUG_LIST/LIST_HARDENED and BUG_ON_DATA_CORRUPTION are selected.
 * List callers provide synchronization and readable, live list nodes.
 */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stdlib.h>
#include <string.h>
#endif

unsigned long linuxdrv_msecs_to_jiffies(unsigned int ms)
{
    if(ms&0x80000000U)return 0x3ffffffffffffffeUL;
    return ((unsigned long)ms+3)/4;
}

static int utility_digit(unsigned char c)
{
    if(c>='0' && c<='9')return c-'0';
    c|=32;
    return c>='a' && c<='f' ? c-'a'+10 : -1;
}
int linuxdrv_kstrtoint(const char *text,unsigned int base,int *result)
{
    uint64_t value=0;
    unsigned int negative=0,overflow=0,digits=0;
    int digit;
    if(!text || !result || base==1 || base>16)return -22;
    if(*text=='-' || *text=='+')negative=*text++=='-';
    if(!base) {
        base=10;
        if(text[0]=='0') {
            base=8;
            if((text[1]=='x' || text[1]=='X') && utility_digit(text[2])>=0)base=16;
        }
    }
    if(base==16 && text[0]=='0' && (text[1]=='x' || text[1]=='X'))text+=2;
    while((digit=utility_digit((unsigned char)*text))>=0 && (unsigned)digit<base) {
        if(value>(~(uint64_t)0-(unsigned)digit)/base)overflow=1;
        value=value*base+(unsigned)digit;
        digits=1;text++;
    }
    /* Linux reports 64-bit parse overflow before trailing syntax errors;
     * narrower signed range checking follows successful syntax validation. */
    if(overflow)return -34;
    if(!digits)return -22;
    if(*text=='\n')text++;
    if(*text)return -22;
    if(value>(negative ? 2147483648ULL : 2147483647ULL))return -34;
    *result=negative ? (value==2147483648ULL ? -2147483647-1 : -(int)value) : (int)value;
    return 0;
}

size_t linuxdrv_strnlen(const char *text,size_t limit)
{
    size_t n=0;
    while(n<limit && text[n])n++;
    return n;
}
void linuxdrv_memset_io(volatile void *destination,int value,size_t count)
{
    volatile unsigned char *p=destination;
    size_t i;
    __asm__ __volatile__("" ::: "memory");
    for(i=0;i<count;i++)p[i]=(unsigned char)value;
    __asm__ __volatile__("" ::: "memory");
}

static void *utility_link(const void *node,unsigned offset)
{
    void *value;
    memcpy(&value,(const unsigned char *)node+offset,sizeof(value));
    return value;
}
static void utility_corruption(void) __attribute__((noreturn));
static void utility_corruption(void)
{
#ifdef _KERNEL
    panic("linuxdrv: Linux list corruption (BUG_ON_DATA_CORRUPTION)");
#else
    abort();
#endif
}
_Bool linuxdrv_list_add_valid(void *node,void *previous,void *next)
{
    if(!previous || !next || node==previous || node==next)utility_corruption();
    if(utility_link(previous,LDRV_ABI_LIST_NEXT)!=next ||
        utility_link(next,LDRV_ABI_LIST_PREV)!=previous)utility_corruption();
    return 1;
}
_Bool linuxdrv_list_del_valid(void *node)
{
    void *previous,*next;
    if(!node)utility_corruption();
    previous=utility_link(node,LDRV_ABI_LIST_PREV);
    next=utility_link(node,LDRV_ABI_LIST_NEXT);
    if(!previous || !next || (uintptr_t)next==0xdead000000000100ULL ||
        (uintptr_t)previous==0xdead000000000122ULL)utility_corruption();
    if(utility_link(previous,LDRV_ABI_LIST_NEXT)!=node ||
        utility_link(next,LDRV_ABI_LIST_PREV)!=node)utility_corruption();
    return 1;
}
