/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../include/linuxdrv_alsa.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void put32(unsigned char *p,uint32_t v)
{ p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24); }
static uint32_t get32(const unsigned char *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static void packing(void)
{
    const uint32_t native[]={0,0x100,0xff,0x7fffffff,0x80000000,0xffffffff,0x12345678,0xabcdef01};
    const uint32_t foreign[]={0,1,0,0x007fffff,0xff800000,0xffffffff,0x00123456,0xffabcdef};
    unsigned char input[35],linux_buffer[35],roundtrip[35];unsigned i;
    memset(input,0xa5,sizeof(input));memset(linux_buffer,0xa5,sizeof(linux_buffer));memset(roundtrip,0xa5,sizeof(roundtrip));
    for(i=0;i<8;i++)put32(input+1+i*4,native[i]);
    assert(!linuxdrv_alsa_s24_copy(linux_buffer+1,input+1,32,0));
    for(i=0;i<8;i++)assert(get32(linux_buffer+1+i*4)==foreign[i]);
    assert(!linuxdrv_alsa_s24_copy(roundtrip+1,linux_buffer+1,32,1));
    for(i=0;i<8;i++)assert(get32(roundtrip+1+i*4)==(native[i]&0xffffff00U));
    assert(linux_buffer[0]==0xa5 && linux_buffer[33]==0xa5 && roundtrip[0]==0xa5 && roundtrip[33]==0xa5);
    assert(!linuxdrv_alsa_s24_copy(input+1,input+1,32,0));
    assert(!memcmp(input+1,linux_buffer+1,32));
    assert(!linuxdrv_alsa_s24_copy(input+1,input+1,32,1));
    assert(!memcmp(input+1,roundtrip+1,32));
    /* Padding is not a sample bit, including non-sign-extended input. */
    put32(input,0x55800000);assert(!linuxdrv_alsa_s24_copy(input,input,4,1));assert(get32(input)==0x80000000);
    assert(!linuxdrv_alsa_s24_copy(NULL,NULL,0,0));
    assert(linuxdrv_alsa_s24_copy(NULL,input,4,0)==-22);
    assert(linuxdrv_alsa_s24_copy(input,input,3,0)==-22);
    assert(linuxdrv_alsa_s24_copy(input,input,4,2)==-22);
}
static void fragments(void)
{
    struct linuxdrv_pcm_params p={6,48000,2,32,1,15840};uint32_t bytes,blocks;
    assert(!linuxdrv_alsa_native_fragment(&p,&bytes,&blocks));
    assert(bytes==3840 && blocks==33 && (uint64_t)bytes*blocks==126720);
    assert(p.period_frames==1); /* Native aggregation preserves the Linux ABI. */
    p=(struct linuxdrv_pcm_params){2,48000,2,16,256,2048};
    assert(!linuxdrv_alsa_native_fragment(&p,&bytes,&blocks));assert(bytes==1024 && blocks==8);
    p=(struct linuxdrv_pcm_params){6,48000,2,32,1,17};
    assert(linuxdrv_alsa_native_fragment(&p,&bytes,&blocks)==-22); /* Prime ring has no two legal fragments. */
    p.period_frames=0;assert(linuxdrv_alsa_native_fragment(&p,&bytes,&blocks)==-22);
    p.period_frames=1;p.buffer_frames=UINT64_MAX;assert(linuxdrv_alsa_native_fragment(&p,&bytes,&blocks)==-22);
    assert(linuxdrv_alsa_native_fragment(NULL,&bytes,&blocks)==-22);
}
int main(void)
{
    packing();fragments();
    puts("S24_IN_32_SIGN_SCALE_PADDING_UNALIGNED_INPLACE_AND_NATIVE_FRAGMENT_AGGREGATION_PASS");return 0;
}
