/*- SPDX-License-Identifier: BSD-2-Clause
 * Paired-clock witness. --slew is used only inside the disposable test guest.
 */
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/timex.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../kernel/core/sys/rawclock.h"
static int get_sample(struct tc_rawclock_sample *s)
{
    size_t size=sizeof(*s);
    return sysctlbyname("kern.timecounter.rawclock_sample",s,&size,NULL,0) || size!=sizeof(*s) || s->reserved ? -1 : 0;
}
static void wait_ms(unsigned ms)
{
    struct timespec t={ms/1000,(long)(ms%1000)*1000000L};
    while(nanosleep(&t,&t) && errno==EINTR) {}
}
static int measure(int ppm)
{
    struct timex t={0};struct tc_rawclock_sample a,b;int64_t raw,adjusted,observed;
    t.modes=MOD_FREQUENCY;t.freq=(long)ppm*65536L;
    if(ntp_adjtime(&t)<0)return -1;
    wait_ms(2200);
    if(get_sample(&a))return -1;
    wait_ms(2200);
    if(get_sample(&b))return -1;
    if(a.paused || b.paused || b.raw_ns<=a.raw_ns || b.uptime_ns<=a.uptime_ns)return -1;
    raw=(int64_t)(b.raw_ns-a.raw_ns);adjusted=(int64_t)(b.uptime_ns-a.uptime_ns);
    observed=(adjusted-raw)*1000000LL/raw;
    printf("RAW_CLOCK_SLEW ppm_requested=%d ppm_observed=%jd raw_delta_ns=%jd adjusted_delta_ns=%jd\n",ppm,(intmax_t)observed,(intmax_t)raw,(intmax_t)adjusted);
    return llabs(observed-ppm)>25 ? -1 : 0;
}
int main(int argc,char **argv)
{
    struct tc_rawclock_sample a,b;struct timex saved={0},restore={0};int result=0;
    if(get_sample(&a)) { perror("raw clock sample");return 1; }
    wait_ms(20);if(get_sample(&b) || b.raw_ns<=a.raw_ns || a.paused || b.paused)return 1;
    if(argc==1) { puts("RAW_CLOCK_NATIVE_PROGRESS_PASS");return 0; }
    if(argc!=2 || strcmp(argv[1],"--slew"))return 2;
    if(ntp_adjtime(&saved)<0) { perror("ntp_adjtime read");return 1; }
    if(measure(400) || measure(-400))result=1;
    restore.modes=MOD_FREQUENCY;restore.freq=saved.freq;
    if(ntp_adjtime(&restore)<0) { perror("ntp_adjtime restore");return 1; }
    if(result)return 1;
    puts("RAW_CLOCK_UNSLEWED_POSITIVE_NEGATIVE_NTP_PASS");return 0;
}
