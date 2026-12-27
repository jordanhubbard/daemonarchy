/*- SPDX-License-Identifier: BSD-2-Clause
 * Writes only the synthetic fixture's explicit DSP unit. The deterministic
 * bytes are captured in kernel memory; no physical audio device is opened.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "native_pcm_test.h"
static struct pcm_test_result snapshot(void)
{
    struct pcm_test_result s;size_t n=sizeof(s);
    if(sysctlbyname("compat.linuxdrv.pcm_test_result",&s,&n,NULL,0) || n!=sizeof(s) || s.version!=2)err(1,"fixture result");
    return s;
}
static void set(const char *name,int value)
{ if(sysctlbyname(name,NULL,NULL,&value,sizeof(value)))err(1,"%s",name); }
static void exact_ioctl(int fd,unsigned long command,int value)
{
    int actual=value;
    if(ioctl(fd,command,&actual)<0)err(1,"PCM ioctl %#lx",command);
    if(actual!=value)errx(1,"PCM ioctl %#lx: got %d expected %d",command,actual,value);
}
static void fault_cycle(const char *path,int fault)
{
    struct pcm_test_result state;audio_buf_info space;
    unsigned char bytes[8192]={0};unsigned tries;int fd,trigger=0,fragment=(32<<16)|12;
    fd=open(path,O_WRONLY);if(fd<0)err(1,"open fault-test DSP");
    exact_ioctl(fd,SNDCTL_DSP_SETFMT,AFMT_S16_LE);
    exact_ioctl(fd,SNDCTL_DSP_CHANNELS,2);exact_ioctl(fd,SNDCTL_DSP_SPEED,48000);
    if(ioctl(fd,SNDCTL_DSP_SETFRAGMENT,&fragment)<0 || ioctl(fd,SNDCTL_DSP_SETTRIGGER,&trigger)<0)err(1,"fault test setup");
    if(write(fd,bytes,sizeof(bytes))!=(ssize_t)sizeof(bytes))err(1,"fault test prefill");
    trigger=PCM_ENABLE_OUTPUT;if(ioctl(fd,SNDCTL_DSP_SETTRIGGER,&trigger)<0)err(1,"fault test start");
    for(tries=0;tries<3000;tries++) { state=snapshot();if(state.running)break;usleep(1000); }
    if(tries==3000)errx(1,"fault %d DSP did not start: starts=%u stops=%u fault=%u",fault,state.starts,state.stops,state.fault);
    if(sysctlbyname("compat.linuxdrv.pcm_test_inject",NULL,NULL,&fault,sizeof(fault))) {
        int saved=errno;state=snapshot();
        errx(1,"inject %d failed %s: ready=%u running=%u starts=%u stops=%u fault=%u",fault,strerror(saved),state.ready,state.running,state.starts,state.stops,state.fault);
    }
    for(tries=0;tries<3000;tries++) {
        if(ioctl(fd,SNDCTL_DSP_GETOSPACE,&space)<0)break;
        usleep(1000);
    }
    if(tries==3000)errx(1,"fault %d never reached native DSP",fault);
    if(errno!=EINVAL && errno!=ENXIO && errno!=EIO)err(1,"unexpected DSP fault");
    state=snapshot();
    if(state.running || state.fault!=(unsigned)fault || state.errors)errx(1,"fault %d state running=%u fault=%u errors=%u",fault,state.running,state.fault,state.errors);
    if(write(fd,bytes,sizeof(bytes))>=0)errx(1,"faulted DSP still accepts data");
    if(close(fd))err(1,"close faulted DSP");
    printf("NATIVE_SOUND_FAULT_%s_REACHED_DSP_PASS\n",fault==1 ? "XRUN" : "SUSPEND");
}
int main(void)
{
    struct pcm_test_result s=snapshot();
    unsigned char expected[PCM_TEST_BYTES],*capture;
    size_t i,n,best=0,best_at=0,length=PCM_TEST_CAPTURE_MAX;
    uint32_t random=0x9e3779b9;
    char path[64],control[96];int fd;
    alarm(25);
    if(!s.ready || s.unit<0 || s.error || s.errors)errx(1,"fixture not ready: ready=%u unit=%d error=%d errors=%u",s.ready,s.unit,s.error,s.errors);
    snprintf(control,sizeof(control),"dev.pcm.%d.bitperfect",s.unit);set(control,1);
    snprintf(path,sizeof(path),"/dev/dsp%d",s.unit);
    fault_cycle(path,1);fault_cycle(path,2);
    puts("NATIVE_SOUND_XRUN_SUSPEND_REOPEN_PASS");
    set("compat.linuxdrv.pcm_test_reset",1);
    fd=open(path,O_WRONLY);if(fd<0)err(1,"open synthetic %s",path);
    /* An open stopped DSP must refuse unload, then remain usable. */
    set("compat.linuxdrv.pcm_test_try_unload",1);
    s=snapshot();if(s.busy_checks!=1 || !s.ready)errx(1,"open-DSP unload refusal failed");
    exact_ioctl(fd,SNDCTL_DSP_SETFMT,AFMT_S16_LE);
    exact_ioctl(fd,SNDCTL_DSP_CHANNELS,2);
    exact_ioctl(fd,SNDCTL_DSP_SPEED,48000);
    {
        int fragment=(32<<16)|12,disabled=0;
        audio_buf_info space;
        if(ioctl(fd,SNDCTL_DSP_SETFRAGMENT,&fragment)<0)err(1,"PCM fragment setup");
        if(ioctl(fd,SNDCTL_DSP_SETTRIGGER,&disabled)<0)err(1,"disable output trigger");
        if(ioctl(fd,SNDCTL_DSP_GETOSPACE,&space)<0)err(1,"PCM queue capacity");
        if(space.bytes<(int)sizeof(expected))errx(1,"PCM queue too small for prefill: %d",space.bytes);
    }
    for(i=0;i<sizeof(expected);i++) { random=random*1664525U+1013904223U;expected[i]=(unsigned char)(random>>24); }
    for(i=0;i<sizeof(expected);i+=n) {
        ssize_t count=write(fd,expected+i,sizeof(expected)-i);
        if(count<0)err(1,"write synthetic PCM");if(!count)errx(1,"zero PCM write");n=(size_t)count;
    }
    {
        int enabled=PCM_ENABLE_OUTPUT;
        if(ioctl(fd,SNDCTL_DSP_SETTRIGGER,&enabled)<0)err(1,"start prefilled output");
    }
    if(ioctl(fd,SNDCTL_DSP_SYNC,NULL)<0)err(1,"PCM drain");
    if(close(fd))err(1,"close PCM");
    s=snapshot();
    if(s.running || !s.starts || !s.stops || s.periods<8 || s.errors)errx(1,"PCM state running=%u starts=%u stops=%u periods=%u errors=%u",s.running,s.starts,s.stops,s.periods,s.errors);
    capture=malloc(length);if(!capture)err(1,"capture allocation");
    if(sysctlbyname("compat.linuxdrv.pcm_test_capture",capture,&length,NULL,0))err(1,"capture");
    for(i=0;i<length;i++) {
        for(n=0;n<sizeof(expected) && i+n<length && capture[i+n]==expected[n];n++) {}
        if(n>best) { best=n;best_at=i; }
        if(n==sizeof(expected))break;
    }
    if(best!=sizeof(expected)) {
        FILE *f=fopen("/tmp/linuxdrv-pcm-capture.bin","wb");if(f) { (void)fwrite(capture,1,length,f);fclose(f); }
        errx(1,"PCM data mismatch: captured=%zu longest prefix=%zu at=%zu starts=%u stops=%u periods=%u",length,best,best_at,s.starts,s.stops,s.periods);
    }
    free(capture);
    set("compat.linuxdrv.pcm_test_finish",1);s=snapshot();
    if(s.ready || s.closes!=1 || s.exits!=1 || s.errors || s.error)errx(1,"PCM cleanup ready=%u closes=%u exits=%u errors=%u error=%d",s.ready,s.closes,s.exits,s.errors,s.error);
    {
        struct stat st;
        if(!stat(path,&st) || errno!=ENOENT)errx(1,"synthetic DSP still published");
    }
    printf("NATIVE_SOUND_PCM_BYTES_PASS: %u exact bytes, %u periods, sleeping trigger, open-DSP BUSY/resume and close/exit cleanup\n",PCM_TEST_BYTES,s.periods);
    return 0;
}
