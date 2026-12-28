/*- SPDX-License-Identifier: BSD-2-Clause
 * Linux-target PCM driver for manual sound(4) integration tests. A synthetic
 * PCI parent supplies no physical hardware. Period data is captured, not played.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_pcm_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
#define V(n) {LDRV_ABI_CRC_##n,#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
 V(__pci_register_driver),V(snd_card_new),V(snd_card_register),V(snd_jack_new),V(snd_jack_report),V(snd_card_free),V(snd_pcm_new),V(snd_pcm_set_ops),V(snd_pcm_period_elapsed),V(snd_pcm_period_elapsed_under_stream_lock),V(snd_pcm_suspend_all),V(_snd_pcm_stream_lock_irqsave),V(snd_pcm_stream_unlock_irqrestore),
 {0x74a90001,"fixture_pcm_bind"},{0x74a90002,"fixture_pcm_trigger"},{0x74a90013,"fixture_pcm_step"},
 {0x74a90004,"fixture_pcm_position"},{0x74a90005,"fixture_pcm_event"},{0x74a90006,"fixture_pcm_mode"},
 {0x74a90007,"fixture_pcm_sample_bits"},{0x74a90008,"fixture_pcm_channels"},
 {0x74a90009,"fixture_pcm_parent"}
};
extern int __pci_register_driver(void *,void *,const char *),snd_card_new(void *,int,const char *,void *,int,void **);
extern int snd_card_register(void *),snd_card_free(void *),snd_pcm_new(void *,const char *,int,int,int,void **);
extern void snd_pcm_set_ops(void *,int,const void *),snd_pcm_period_elapsed(void *);
extern int fixture_pcm_bind(void *,void *,void *),fixture_pcm_trigger(int);
extern int fixture_pcm_step(void *,unsigned long,unsigned long),fixture_pcm_mode(void),snd_pcm_suspend_all(void *);
extern unsigned fixture_pcm_sample_bits(void);
extern unsigned fixture_pcm_channels(void);
extern int fixture_pcm_parent(void *);
extern unsigned long _snd_pcm_stream_lock_irqsave(void *);
extern void snd_pcm_stream_unlock_irqrestore(void *,unsigned long),snd_pcm_period_elapsed_under_stream_lock(void *);
extern unsigned long fixture_pcm_position(void);
extern void fixture_pcm_event(int);
struct id { unsigned vendor,device,subvendor,subdevice,class_code,class_mask;unsigned long data; };
static struct id ids[]={{0xffff,0xff02,~0U,~0U,0,0,0},
 {0x1b36,0x0005,~0U,~0U,0,0,0},{0}};
static _Alignas(8) unsigned char driver[LDRV_ABI_PCI_DRIVER_SIZE] __attribute__((used));
static _Alignas(4096) unsigned char buffer[24576];
static void *card,*pcm,*substream,*jack;
extern int snd_jack_new(void *,const char *,int,void **,_Bool,_Bool);
extern void snd_jack_report(void *,int);
static int open_stream(void *s)
{
 char *r=*(void **)((char *)s+LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
 char *h=r+LDRV_ABI_SND_PCM_RUNTIME_HW;
 unsigned bits=fixture_pcm_sample_bits(),channels=fixture_pcm_channels();
 *(unsigned long *)(h+LDRV_ABI_SND_PCM_HARDWARE_FORMATS)=1UL<<(bits==32 ? 6 : 2);*(unsigned *)(h+LDRV_ABI_SND_PCM_HARDWARE_RATE_MIN)=*(unsigned *)(h+LDRV_ABI_SND_PCM_HARDWARE_RATE_MAX)=48000;
 *(unsigned *)(h+LDRV_ABI_SND_PCM_HARDWARE_CHANNELS_MIN)=*(unsigned *)(h+LDRV_ABI_SND_PCM_HARDWARE_CHANNELS_MAX)=channels;
 *(unsigned long *)(h+LDRV_ABI_SND_PCM_HARDWARE_BUFFER_BYTES_MAX)=8192*(channels/2);
 *(unsigned long *)(h+LDRV_ABI_SND_PCM_HARDWARE_PERIOD_BYTES_MIN)=bits==32 ? channels*4 : 1024;
 *(unsigned long *)(h+LDRV_ABI_SND_PCM_HARDWARE_PERIOD_BYTES_MAX)=bits==32 ? channels*4 : 4096;
 fixture_pcm_event(1);return 0;
}
static int close_stream(void *s) { (void)s;fixture_pcm_event(2);return 0; }
static int hw_free(void *s) { (void)s;return 0; }
static int prepare(void *s) { (void)s;fixture_pcm_event(6);return 0; }
static int hw_params(void *s,void *p)
{
 char *r=*(void **)((char *)s+LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);(void)p;
 *(void **)(r+LDRV_ABI_SND_PCM_RUNTIME_DMA_AREA)=buffer;
 *(unsigned long *)(r+LDRV_ABI_SND_PCM_RUNTIME_DMA_ADDR)=0;
 *(unsigned long *)(r+LDRV_ABI_SND_PCM_RUNTIME_DMA_BYTES)=8192*(fixture_pcm_channels()/2);return 0;
}
static int trigger(void *s,int command)
{
 (void)s;
 if(command==LDRV_ABI_PCM_TRIGGER_SUSPEND) { fixture_pcm_event(7);return fixture_pcm_trigger(0); }
 if(command!=LDRV_ABI_PCM_TRIGGER_START && command!=LDRV_ABI_PCM_TRIGGER_STOP)return -22;
 return fixture_pcm_trigger(command==LDRV_ABI_PCM_TRIGGER_START);
}
static unsigned long pointer(void *s) { (void)s;return fixture_pcm_position(); }
static void tick(void)
{
 int mode=fixture_pcm_mode();
 if(mode==3 || mode==4 || mode==5) {
  unsigned long flags;
  __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
  if(mode==5) {
   unsigned i;for(i=0;i<2000;i++)snd_jack_report(jack,(i&1) ? 0 : 1);
  } else snd_jack_report(jack,mode==3 ? 1 : 0);
  __asm__ volatile("pushq %0; popfq"::"r"(flags):"memory","cc");
  return;
 }
 if(mode==2) { if(snd_pcm_suspend_all(pcm))fixture_pcm_event(5);return; }
 char *runtime=*(void **)((char *)substream+LDRV_ABI_SND_PCM_SUBSTREAM_RUNTIME);
 char *control=*(void **)(runtime+LDRV_ABI_SND_PCM_RUNTIME_CONTROL);
 unsigned long appl=__atomic_load_n((unsigned long *)(control+LDRV_ABI_SND_PCM_CONTROL_APPL_PTR),__ATOMIC_ACQUIRE);
 unsigned long boundary=*(unsigned long *)(runtime+LDRV_ABI_SND_PCM_RUNTIME_BOUNDARY);
 if(fixture_pcm_step(buffer,appl,boundary) && mode!=6) {
  unsigned long flags=_snd_pcm_stream_lock_irqsave(substream);
  snd_pcm_period_elapsed_under_stream_lock(substream);
  snd_pcm_stream_unlock_irqrestore(substream,flags);
 }
}
static void *ops[9]={open_stream,close_stream,0,hw_params,hw_free,prepare,trigger,0,pointer};
static int probe(void *device,const void *id)
{
 int error;(void)id;
 error=fixture_pcm_parent(device);if(error)return error;
 error=snd_card_new((char *)device+LDRV_ABI_PCI_DEV_DEVICE,-1,"capture",0,0,&card);
 if(error)return error;
 error=snd_pcm_new(card,"Linux PCM capture fixture",0,1,0,&pcm);if(error)return error;
 *((unsigned char *)pcm+LDRV_ABI_SND_PCM_NONATOMIC)=1;
 snd_pcm_set_ops(pcm,0,ops);
 error=snd_jack_new(card,"Codec Output",1,&jack,1,0);if(error)return error;
 error=snd_card_register(card);if(error)return error;
 substream=*(void **)((char *)pcm+LDRV_ABI_SND_PCM_STREAMS+LDRV_ABI_SND_PCM_STR_SUBSTREAM);
 return fixture_pcm_bind(card,buffer,tick);
}
static void remove_device(void *device)
{ (void)device;if(card) { if(snd_card_free(card))fixture_pcm_event(5);else card=0; } }
int init_module(void)
{
 void *object;
 __asm__ volatile("movq $driver,%0":"=r"(object));
 *(void **)((char *)object+LDRV_ABI_PCI_DRIVER_NAME)="Linux PCM capture fixture";
 *(void **)((char *)object+LDRV_ABI_PCI_DRIVER_IDS)=ids;
 *(void **)((char *)object+LDRV_ABI_PCI_DRIVER_PROBE)=probe;
 *(void **)((char *)object+LDRV_ABI_PCI_DRIVER_REMOVE)=remove_device;
 return __pci_register_driver(object,0,"Linux PCM capture fixture");
}
void cleanup_module(void) { fixture_pcm_event(3); }
