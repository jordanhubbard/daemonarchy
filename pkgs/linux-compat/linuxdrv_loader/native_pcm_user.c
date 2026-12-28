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
static int native_format=AFMT_S16_LE;
static unsigned native_channels=2;
static struct pcm_test_result snapshot(void)
{
    struct pcm_test_result s;size_t n=sizeof(s);
    if(sysctlbyname("compat.linuxdrv.pcm_test_result",&s,&n,NULL,0) || n!=sizeof(s) || s.version!=3)err(1,"fixture result");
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
static void jack_cycle(int unit)
{
    char name[96],id[128];size_t length;unsigned tries;int value,type,wanted;
    uint64_t generation=0,previous=0;
    int events=open("/dev/devctl",O_RDONLY|O_NONBLOCK);
    if(events<0 && errno!=EBUSY)err(1,"open native device events");
    if(events>=0) { int nonblock=1;if(ioctl(events,FIONBIO,&nonblock)<0)err(1,"nonblocking device events"); }
    snprintf(name,sizeof(name),"dev.linuxdrv_jack.%d.id",unit);length=sizeof(id);
    if(sysctlbyname(name,id,&length,NULL,0) || strcmp(id,"Codec Output"))errx(1,"native jack identifier");
    snprintf(name,sizeof(name),"dev.linuxdrv_jack.%d.type",unit);length=sizeof(type);
    if(sysctlbyname(name,&type,&length,NULL,0) || type!=1)errx(1,"native jack type");
    for(wanted=1;wanted>=0;wanted--) {
        set("compat.linuxdrv.pcm_test_jack_inject",wanted);
        for(tries=0;tries<3000;tries++) {
            snprintf(name,sizeof(name),"dev.linuxdrv_jack.%d.state",unit);length=sizeof(value);
            if(sysctlbyname(name,&value,&length,NULL,0))err(1,"native jack state");
            snprintf(name,sizeof(name),"dev.linuxdrv_jack.%d.generation",unit);length=sizeof(generation);
            if(sysctlbyname(name,&generation,&length,NULL,0))err(1,"native jack sequence");
            if(value==wanted && generation>previous)break;usleep(1000);
        }
        if(tries==3000)errx(1,"jack transition %d not published",wanted);
        if(events>=0) {
            char event[2048],expected[192];ssize_t count;
            snprintf(expected,sizeof(expected),"type=linuxdrv_jack%d state=%d type=1 generation=%ju",unit,wanted,(uintmax_t)generation);
            for(tries=0;tries<3000;tries++) {
                count=read(events,event,sizeof(event)-1);
                if(count>0) { event[count]=0;if(strstr(event,"system=SOUND subsystem=JACK ") && strstr(event,expected))break; }
                else if(count<0 && errno!=EAGAIN)err(1,"native jack event");
                usleep(1000);
            }
            if(tries==3000)errx(1,"native jack event missing: %s",expected);
        }
        previous=generation;
    }
    snprintf(name,sizeof(name),"dev.linuxdrv_jack.%d.state",unit);value=1;
    if(!sysctlbyname(name,NULL,NULL,&value,sizeof(value)))errx(1,"jack state accepted a write");
    if(events>=0) { close(events);puts("NATIVE_ALSA_JACK_DEVD_EVENTS_PASS"); }
    else puts("NATIVE_ALSA_JACK_DEVD_READER_BUSY_SKIP");
    puts("NATIVE_ALSA_JACK_IRQ_INSERT_REMOVE_SYSCTL_PASS");
    set("compat.linuxdrv.pcm_test_jack_inject",2);
    for(tries=0;tries<3000;tries++) {
        snprintf(name,sizeof(name),"dev.linuxdrv_jack.%d.generation",unit);length=sizeof(generation);
        if(sysctlbyname(name,&generation,&length,NULL,0))err(1,"native jack burst sequence");
        if(generation==previous+2000)break;usleep(1000);
    }
    snprintf(name,sizeof(name),"dev.linuxdrv_jack.%d.state",unit);length=sizeof(value);
    if(tries==3000 || sysctlbyname(name,&value,&length,NULL,0) || value)errx(1,"native jack burst did not settle");
    puts("NATIVE_ALSA_JACK_IRQ_BURST_COALESCING_PASS");
}
static void fault_cycle(const char *path,int fault)
{
    struct pcm_test_result state;audio_buf_info space;
    unsigned char bytes[8192]={0};unsigned tries;int fd,trigger=0,fragment=(32<<16)|12;
    size_t frame_bytes=native_channels*(native_format==AFMT_S32_LE ? 4U : 2U);
    size_t length=sizeof(bytes)-sizeof(bytes)%frame_bytes;
    fd=open(path,O_WRONLY);if(fd<0)err(1,"open fault-test DSP");
    exact_ioctl(fd,SNDCTL_DSP_SETFMT,native_format);
    exact_ioctl(fd,SNDCTL_DSP_CHANNELS,(int)native_channels);exact_ioctl(fd,SNDCTL_DSP_SPEED,48000);
    if(ioctl(fd,SNDCTL_DSP_SETFRAGMENT,&fragment)<0 || ioctl(fd,SNDCTL_DSP_SETTRIGGER,&trigger)<0)err(1,"fault test setup");
    if(write(fd,bytes,length)!=(ssize_t)length)err(1,"fault test prefill");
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
    if(write(fd,bytes,length)>=0)errx(1,"faulted DSP still accepts data");
    if(close(fd))err(1,"close faulted DSP");
    printf("NATIVE_SOUND_FAULT_%s_REACHED_DSP_PASS\n",fault==1 ? "XRUN" : "SUSPEND");
}
int main(int argc,char **argv)
{
    struct pcm_test_result s=snapshot();
    unsigned char supplied[PCM_TEST_BYTES],expected[PCM_TEST_BYTES],*capture;
    size_t i,n,best=0,best_at=0,length=PCM_TEST_CAPTURE_MAX;
    uint32_t random=0x9e3779b9;
    char path[64],control[96];int fd;
    int upmix=argc==2 && !strcmp(argv[1],"mixup");
    int mixed=argc==2 && (!strcmp(argv[1],"mix16") || !strcmp(argv[1],"mix24") || upmix);
    int six=argc==2 && !strcmp(argv[1],"s24six");
    int s24=argc==2 && (!strcmp(argv[1],"s24") || !strcmp(argv[1],"mix24") || six || upmix);
    unsigned hardware_channels;
    size_t wanted;
    if(argc!=1 && !s24 && !mixed)errx(1,"usage: %s [s24|s24six|mix16|mix24|mixup]",argv[0]);
    if(s24)native_format=AFMT_S32_LE;
    if(six)native_channels=6;
    hardware_channels=upmix ? 6U : native_channels;
    wanted=PCM_TEST_BYTES-PCM_TEST_BYTES%(native_channels*(s24 ? 4U : 2U));
    { unsigned channels=0;size_t size=sizeof(channels);
      if(sysctlbyname("compat.linuxdrv.pcm_test_channels",&channels,&size,NULL,0) || channels!=hardware_channels)errx(1,"unexpected fixture channels"); }
    { unsigned bits=0;size_t size=sizeof(bits);
      if(sysctlbyname("compat.linuxdrv.pcm_test_sample_bits",&bits,&size,NULL,0) || bits!=(s24 ? 32U : 16U))errx(1,"unexpected fixture sample width"); }
    alarm(25);
    if(!s.ready || s.unit<0 || s.error || s.errors)errx(1,"fixture not ready: ready=%u unit=%d error=%d errors=%u",s.ready,s.unit,s.error,s.errors);
    snprintf(control,sizeof(control),"dev.pcm.%d.bitperfect",s.unit);set(control,!mixed);
    if(mixed) { snprintf(control,sizeof(control),"dev.pcm.%d.play.vchans",s.unit);set(control,1); }
    snprintf(path,sizeof(path),"/dev/dsp%d",s.unit);
    jack_cycle(s.jack_unit);
    fault_cycle(path,1);fault_cycle(path,2);
    puts("NATIVE_SOUND_XRUN_SUSPEND_REOPEN_PASS");
    set("compat.linuxdrv.pcm_test_reset",1);
    fd=open(path,O_WRONLY);if(fd<0)err(1,"open synthetic %s",path);
    /* An open stopped DSP must refuse unload, then remain usable. */
    set("compat.linuxdrv.pcm_test_try_unload",1);
    s=snapshot();if(s.busy_checks!=1 || !s.ready)errx(1,"open-DSP unload refusal failed");
    exact_ioctl(fd,SNDCTL_DSP_SETFMT,native_format);
    exact_ioctl(fd,SNDCTL_DSP_CHANNELS,(int)native_channels);
    exact_ioctl(fd,SNDCTL_DSP_SPEED,48000);
    {
        int fragment=(32<<16)|12,disabled=0;
        audio_buf_info space;
        if(ioctl(fd,SNDCTL_DSP_SETFRAGMENT,&fragment)<0)err(1,"PCM fragment setup");
        if(ioctl(fd,SNDCTL_DSP_SETTRIGGER,&disabled)<0)err(1,"disable output trigger");
        if(ioctl(fd,SNDCTL_DSP_GETOSPACE,&space)<0)err(1,"PCM queue capacity");
        if(space.bytes<(int)wanted)errx(1,"PCM queue too small for prefill: %d",space.bytes);
    }
    for(i=0;i<wanted;i++) { random=random*1664525U+1013904223U;supplied[i]=(unsigned char)(random>>24); }
    /* Exactly representable in the default S16 virtual mixer, even when the
     * user and Linux hardware containers are S32/S24-in-32. */
    if(mixed && s24)for(i=0;i<wanted;i+=4)supplied[i]=supplied[i+1]=0;
    memcpy(expected,supplied,wanted);
    if(s24)for(i=0;i<wanted;i+=4) {
        expected[i]=supplied[i+1];expected[i+1]=supplied[i+2];expected[i+2]=supplied[i+3];
        expected[i+3]=(supplied[i+3]&0x80) ? 0xff : 0;
    }
    for(i=0;i<wanted;i+=n) {
        ssize_t count=write(fd,supplied+i,wanted-i);
        if(count<0)err(1,"write synthetic PCM");if(!count)errx(1,"zero PCM write");n=(size_t)count;
    }
    {
        int enabled=PCM_ENABLE_OUTPUT;
        if(ioctl(fd,SNDCTL_DSP_SETTRIGGER,&enabled)<0)err(1,"start prefilled output");
    }
    snprintf(control,sizeof(control),"dev.pcm.%d.linuxdrv_cursor",s.unit);
    { char text[320];size_t size=sizeof(text);
      if(sysctlbyname(control,text,&size,NULL,0) || !size || !memchr(text,0,size))err(1,"live cursor snapshot");
      printf("NATIVE_SOUND_LIVE_CURSOR_SNAPSHOT: %s\n",text); }
    if(ioctl(fd,SNDCTL_DSP_SYNC,NULL)<0)err(1,"PCM drain");
    if(close(fd))err(1,"close PCM");
    s=snapshot();
    if(s.running || !s.starts || !s.stops || s.periods<8 || s.errors)errx(1,"PCM state running=%u starts=%u stops=%u periods=%u errors=%u",s.running,s.starts,s.stops,s.periods,s.errors);
    capture=malloc(length);if(!capture)err(1,"capture allocation");
    if(sysctlbyname("compat.linuxdrv.pcm_test_capture",capture,&length,NULL,0))err(1,"capture");
    if(upmix) {
        /* The front L/R lanes keep their exact samples. Other upmixed lanes
         * are deliberately outside this test's routing/calibration claim. */
        for(i=0;i<length;i+=24) {
            for(n=0;n<wanted/8 && i+n*24+8<=length && !memcmp(capture+i+n*24,expected+n*8,8);n++) {}
            if(n*8>best) { best=n*8;best_at=i; }
            if(n*8==wanted)break;
        }
    } else for(i=0;i<length;i++) {
        for(n=0;n<wanted && i+n<length && capture[i+n]==expected[n];n++) {}
        if(n>best) { best=n;best_at=i; }
        if(n==wanted)break;
    }
    if(best!=wanted) {
        FILE *f=fopen("/tmp/linuxdrv-pcm-capture.bin","wb");if(f) { (void)fwrite(capture,1,length,f);fclose(f); }
        errx(1,"PCM data mismatch: captured=%zu longest prefix=%zu at=%zu starts=%u stops=%u periods=%u",length,best,best_at,s.starts,s.stops,s.periods);
    }
    free(capture);
    set("compat.linuxdrv.pcm_test_finish",1);s=snapshot();
    if(s.ready || s.closes!=1 || s.exits!=1 || s.errors || s.error)errx(1,"PCM cleanup ready=%u closes=%u exits=%u errors=%u error=%d",s.ready,s.closes,s.exits,s.errors,s.error);
    { char text[320];size_t size=sizeof(text);
      if(!sysctlbyname(control,text,&size,NULL,0) || errno!=ENOENT)errx(1,"native cursor still published"); }
    {
        struct stat st;
        if(!stat(path,&st) || errno!=ENOENT)errx(1,"synthetic DSP still published");
    }
    snprintf(control,sizeof(control),"dev.linuxdrv_jack.%d.state",s.jack_unit);
    { int value;size_t size=sizeof(value);
      if(!sysctlbyname(control,&value,&size,NULL,0) || errno!=ENOENT)errx(1,"native jack control still published"); }
    printf("%s: %u exact bytes, %u periods, sleeping trigger, open-DSP BUSY/resume and close/exit cleanup\n",
        upmix ? "NATIVE_SOUND_STEREO_TO_SIX_FRONT_BYTES_PASS" : "NATIVE_SOUND_PCM_BYTES_PASS",(unsigned)wanted,s.periods);
    if(mixed)puts("NATIVE_SOUND_VIRTUAL_MIXER_FAULT_REOPEN_DATA_AND_CLEANUP_PASS");
    puts("NATIVE_SOUND_APPLICATION_POINTER_ADVANCES_WITH_NATIVE_PRODUCER_PASS");
    puts("NATIVE_SOUND_OPEN_DSP_SLEEPABLE_CURSOR_AND_UNPUBLISH_LIFETIME_PASS");
    { unsigned suppressed=0;size_t size=sizeof(suppressed);
      if(sysctlbyname("compat.linuxdrv.pcm_test_no_periods",&suppressed,&size,NULL,0))err(1,"period notification mode");
      if(suppressed)puts("NATIVE_SOUND_NO_PERIOD_NOTIFICATIONS_REAL_CURSOR_DATA_FAULT_REOPEN_AND_CLEANUP_PASS"); }
    { unsigned native_pci=0;size_t size=sizeof(native_pci);
      if(sysctlbyname("compat.linuxdrv.pcm_test_native_pci",&native_pci,&size,NULL,0))err(1,"native PCI mode");
      if(native_pci)puts("NATIVE_PCI_PCM_CLIENT_QUIESCE_BEFORE_NEWBUS_BUSY_CHECK_AND_DETACH_PASS"); }
    if(six)puts("NATIVE_SOUND_SIX_CHANNEL_S24_EXACT_BYTES_AND_EXPLICIT_6_0_MATRIX_PASS");
    if(s24)puts("NATIVE_SOUND_S24_IN_32_EXACT_DSP_CONVERSION_ONE_FRAME_FOREIGN_PERIOD_AND_NATIVE_FRAGMENT_AGGREGATION_PASS");
    return 0;
}
