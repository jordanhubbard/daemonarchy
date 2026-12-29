/*- SPDX-License-Identifier: BSD-2-Clause */
#include "../../core/sys/rawclock.h"
#include <assert.h>
#include <stdio.h>
static uint64_t random_state=0x71932571e2a1ULL;
static uint64_t next(void)
{ random_state^=random_state<<13;random_state^=random_state>>7;random_state^=random_state<<17;return random_state; }
int main(void)
{
    struct tc_raw_state s={0};uint64_t before,after;unsigned i;
    assert(!tc_raw_select(&s,250,255,1000));tc_raw_advance(&s,5);
    assert(tc_raw_ns(&s)>=10999999 && tc_raw_ns(&s)<=11000000);
    before=tc_raw_ns(&s);s.paused=1;tc_raw_advance(&s,200);assert(tc_raw_ns(&s)==before);
    assert(!tc_raw_select(&s,500,65535,2000));s.paused=0;tc_raw_advance(&s,700);
    after=tc_raw_ns(&s);assert(after-before>=99999999 && after-before<=100000000);
    assert(tc_raw_select(&s,0,255,0)==-1);
    for(i=0;i<100000;i++) {
        __uint128_t expected,got;uint64_t sec=next()&0xffff,frac=next(),frequency=1+(next()%10000000000ULL);uint32_t count=(uint32_t)next(),delta=(uint32_t)next();
        s=(struct tc_raw_state){.sec=sec,.frac=frac};assert(!tc_raw_select(&s,count,0xffffffffU,frequency));
        expected=((__uint128_t)sec<<64)+frac+(__uint128_t)s.scale*delta;
        tc_raw_advance(&s,count+delta);got=((__uint128_t)s.sec<<64)+s.frac;assert(got==expected);
    }
    s.sec=~(uint64_t)0;s.frac=0;assert(tc_raw_ns(&s)==0x7fffffffffffffffULL);
    puts("PASS: raw counter wrap, frequency switching, suspended-tick discard, fractional carry/overflow and exact wide-product reference");
    return 0;
}
