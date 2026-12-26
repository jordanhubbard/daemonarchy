/*- SPDX-License-Identifier: BSD-2-Clause
 * Publish Linux PCM streams as native sound(4) channels. DMA memory continues
 * to belong to the Linux driver: sndbuf_setup marks it externally managed.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/malloc.h>
#include <sys/refcount.h>
#include <dev/sound/pcm/sound.h>
#include "../include/linuxdrv_alsa.h"
#include "../include/linuxdrv_pci.h"
#include "bus_if.h"
#include "device_if.h"
#include "channel_if.h"

MALLOC_DEFINE(M_LINUXDRV_PCM,"linuxdrv_pcm","Linux binary PCM channels");
struct native_pcm {
    device_t dev;
    void *card;
    struct linuxdrv_alsa_stream *stream;
    struct pcm_channel *channel;
    struct snd_dbuf *buffer;
    struct linuxdrv_pcm_caps linux_caps;
    struct linuxdrv_pcm_params params;
    struct pcmchan_caps caps;
    uint32_t formats[2];
    uint32_t period_bytes, buffer_bytes, last_pointer;
    int detaching;
    struct native_pcm *next;
};
static struct native_pcm *native_channels;

static int pcm_native_probe(device_t dev)
{
    struct native_pcm *n=device_get_ivars(dev);
    if(!n || !n->stream) return ENXIO;
    device_set_desc_copy(dev,linuxdrv_alsa_stream_name(n->stream));
    return BUS_PROBE_DEFAULT;
}
static void *channel_init(kobj_t obj,void *arg,struct snd_dbuf *buffer,
    struct pcm_channel *channel,int direction)
{
    struct native_pcm *n=arg;
    uint64_t frame_bytes,period_frames,buffer_frames,physical;
    size_t size;
    void *address;
    uint32_t afmt;
    int error;
    (void)obj; (void)direction;
    error=linuxdrv_alsa_stream_open(n->stream,&n->linux_caps);
    if(error) return NULL;
    /* Expose one actual native format. sound(4)'s feeders do application
     * conversion; never advertise a format the Linux hardware did not offer. */
    if(n->linux_caps.formats & (1ULL<<2)) { n->params.format=2; afmt=AFMT_S16_LE; n->params.sample_bits=16; }
    else if(n->linux_caps.formats & (1ULL<<10)) { n->params.format=10; afmt=AFMT_S32_LE; n->params.sample_bits=32; }
    else if(n->linux_caps.formats & (1ULL<<14)) { n->params.format=14; afmt=AFMT_F32_LE; n->params.sample_bits=32; }
    else goto fail;
    n->params.channels=n->linux_caps.channels_min;
    n->params.rate=n->linux_caps.rate_min;
    if(!n->params.channels || n->params.channels>8 || !n->params.rate) goto fail;
    frame_bytes=n->params.channels*(n->params.sample_bits/8);
    if(!n->linux_caps.buffer_bytes_max || n->linux_caps.buffer_bytes_max>UINT32_MAX ||
        n->linux_caps.buffer_bytes_max%frame_bytes) goto fail;
    buffer_frames=n->linux_caps.buffer_bytes_max/frame_bytes;
    period_frames=(n->linux_caps.period_bytes_min+frame_bytes-1)/frame_bytes;
    if(!period_frames || period_frames>=buffer_frames || buffer_frames%period_frames ||
        period_frames*frame_bytes<16 || period_frames*frame_bytes>n->linux_caps.period_bytes_max) goto fail;
    n->params.buffer_frames=buffer_frames; n->params.period_frames=period_frames;
    error=linuxdrv_alsa_stream_configure(n->stream,&n->params);
    if(error) goto fail;
    if(linuxdrv_alsa_stream_buffer(n->stream,&address,&physical,&size)) goto fail;
    (void)physical;
    n->buffer=buffer; n->channel=channel;
    n->period_bytes=period_frames*frame_bytes; n->buffer_bytes=size;
    n->formats[0]=SND_FORMAT(afmt,n->params.channels,0); n->formats[1]=0;
    n->caps.minspeed=n->params.rate; n->caps.maxspeed=n->params.rate;
    n->caps.fmtlist=n->formats; n->caps.caps=0;
    if(sndbuf_setup(buffer,address,n->buffer_bytes)) goto fail;
    if(sndbuf_resize(buffer,buffer_frames/period_frames,n->period_bytes)) goto fail;
    linuxdrv_alsa_stream_set_cookie(n->stream,n);
    return n;
fail:
    (void)linuxdrv_alsa_stream_close(n->stream);
    n->channel=NULL; n->buffer=NULL;
    return NULL;
}
static int channel_free(kobj_t obj,void *arg)
{
    struct native_pcm *n=arg;
    int error;
    (void)obj;
    linuxdrv_alsa_stream_set_cookie(n->stream,NULL);
    error=linuxdrv_alsa_stream_close(n->stream);
    n->channel=NULL;
    return error<0 ? -error : error;
}
static int channel_setformat(kobj_t obj,void *arg,uint32_t format)
{ struct native_pcm *n=arg; (void)obj; return format==n->formats[0] ? 0 : EINVAL; }
static uint32_t channel_setspeed(kobj_t obj,void *arg,uint32_t rate)
{ struct native_pcm *n=arg; (void)obj; (void)rate; return n->params.rate; }
static uint32_t channel_setblocksize(kobj_t obj,void *arg,uint32_t bytes)
{ struct native_pcm *n=arg; (void)obj; (void)bytes; return n->period_bytes; }
static int channel_trigger(kobj_t obj,void *arg,int command)
{
    struct native_pcm *n=arg;
    int error;
    (void)obj;
    error=linuxdrv_alsa_stream_retain(n->stream);
    if(error) return -error;
    if(command==PCMTRIG_START)n->last_pointer=0;
    CHN_UNLOCK(n->channel);
    if(command==PCMTRIG_START) {
        error=linuxdrv_alsa_stream_commit(n->stream,n->params.buffer_frames);
        if(!error) error=linuxdrv_alsa_stream_trigger(n->stream,1);
    } else if(command==PCMTRIG_STOP || command==PCMTRIG_ABORT) {
        error=linuxdrv_alsa_stream_trigger(n->stream,0);
        if(error==-22) error=0; /* sound(4) can stop an already stopped channel */
    } else error=0;
    CHN_LOCK(n->channel);
    linuxdrv_alsa_stream_release(n->stream);
    return error<0 ? -error : error;
}
static uint32_t channel_getptr(kobj_t obj,void *arg)
{
    struct native_pcm *n=arg;
    (void)obj;
    /* sound(4) expects getptr to preserve its channel lock. A foreign pointer
     * may sleep; dropping this lock permits stale concurrent pointer commits.
     * Period notification samples Linux first and publishes this cache. */
    return n->last_pointer;
}
static struct pcmchan_caps *channel_getcaps(kobj_t obj,void *arg)
{ struct native_pcm *n=arg; (void)obj; return &n->caps; }
static kobj_method_t binary_pcm_methods[]={
    KOBJMETHOD(channel_init,channel_init), KOBJMETHOD(channel_free,channel_free),
    KOBJMETHOD(channel_setformat,channel_setformat), KOBJMETHOD(channel_setspeed,channel_setspeed),
    KOBJMETHOD(channel_setblocksize,channel_setblocksize), KOBJMETHOD(channel_trigger,channel_trigger),
    KOBJMETHOD(channel_getptr,channel_getptr), KOBJMETHOD(channel_getcaps,channel_getcaps), KOBJMETHOD_END
};
CHANNEL_DECLARE(binary_pcm);
static int pcm_native_attach(device_t dev)
{
    struct native_pcm *n=device_get_ivars(dev);
    int direction=linuxdrv_alsa_stream_direction(n->stream)==LINUXDRV_PCM_PLAYBACK ? PCMDIR_PLAY : PCMDIR_REC;
    char status[SND_STATUSLEN];
    int error;
    pcm_init(dev,n);
    pcm_setflags(dev,pcm_getflags(dev)|SD_F_MPSAFE);
    error=pcm_addchan(dev,direction,&binary_pcm_class,n);
    if(error) { (void)pcm_unregister(dev); return error; }
    snprintf(status,sizeof(status),"Linux binary PCM on %s",device_get_nameunit(device_get_parent(dev)));
    error=pcm_register(dev,status);
    if(error) (void)pcm_unregister(dev);
    return error;
}
static int pcm_native_detach(device_t dev)
{
    struct native_pcm *n=device_get_ivars(dev);
    /* Only card/PCI quiesce may tear down channels and their foreign leases. */
    if(!n || !n->detaching)return EBUSY;
    return pcm_unregister(dev);
}
static int native_unpublish(void *card)
{
    struct native_pcm **link=&native_channels;
    int result=0;
    bus_topo_lock();
    /* Refuse ordinary unload while a DSP client or mapping owns a channel.
     * Preflight every child before changing any publication. */
    for(struct native_pcm *n=native_channels;n;n=n->next) {
        struct snddev_info *d;
        struct pcm_channel *c;
        int busy=0;
        if(n->card!=card)continue;
        d=device_get_softc(n->dev);if(!PCM_ALIVE(d))continue;
        PCM_ACQUIRE(d);
        if(!CHN_EMPTY(d,channels.pcm.opened))busy=1;
        CHN_FOREACH(c,d,channels.pcm) {
            CHN_LOCK(c);
            if((c->bufhard && refcount_load(&c->bufhard->refcount)>1) ||
                (c->bufsoft && refcount_load(&c->bufsoft->refcount)>1))busy=1;
            CHN_UNLOCK(c);
        }
        PCM_RELEASE(d);
        if(busy) { bus_topo_unlock();return LINUXDRV_ALSA_UNPUBLISH_BUSY; }
    }
    while(*link) {
        struct native_pcm *n=*link;
        int error;
        if(n->card!=card) { link=&n->next; continue; }
        n->detaching=1;
        error=device_delete_child(device_get_parent(n->dev),n->dev);
        if(error) { n->detaching=0;result=-error;break; }
        *link=n->next;
        free(n,M_LINUXDRV_PCM);
    }
    bus_topo_unlock();return result;
}
static int native_publish(void *card,void *parent)
{
    device_t dev=linuxdrv_pci_native_device(parent);
    size_t i,count=linuxdrv_alsa_card_stream_count(card);
    int result=0;
    if(!dev) return -19;
    bus_topo_lock();
    for(i=0;i<count;i++) {
        struct native_pcm *n=malloc(sizeof(*n),M_LINUXDRV_PCM,M_WAITOK|M_ZERO);
        int error;
        n->card=card;n->stream=linuxdrv_alsa_card_stream(card,i);
        n->dev=device_add_child(dev,"pcm",DEVICE_UNIT_ANY);
        if(!n->dev) { free(n,M_LINUXDRV_PCM);result=-12;break; }
        device_set_ivars(n->dev,n);
        /* Track before attach: a failed attach/delete must retain its ivars
         * and stream. The common layer always attempts rollback/unpublish. */
        n->next=native_channels;native_channels=n;
        error=device_probe_and_attach(n->dev);
        if(error) { result=-error;break; }
    }
    bus_topo_unlock();return result;
}
static void native_period(struct linuxdrv_alsa_stream *stream,void *cookie)
{
    struct native_pcm *n=cookie;
    if(n && n->channel) {
        uint64_t frames;
        CHN_LOCK(n->channel);
        if(!linuxdrv_alsa_stream_period_position(stream,&frames))
            n->last_pointer=(uint32_t)(frames*n->params.channels*(n->params.sample_bits/8));
        CHN_UNLOCK(n->channel);
        chn_intr(n->channel);
    }
}
static const struct linuxdrv_alsa_backend native_backend={
    .abi_version=LINUXDRV_ALSA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_alsa_backend),
    .publish=native_publish,.unpublish=native_unpublish,.period_elapsed=native_period,
};
int linuxdrv_alsa_freebsd_init(void) { return linuxdrv_alsa_set_backend(&native_backend); }
int linuxdrv_alsa_freebsd_fini(void) { return linuxdrv_alsa_set_backend(NULL); }
static device_method_t pcm_methods[]={
    DEVMETHOD(device_probe,pcm_native_probe), DEVMETHOD(device_attach,pcm_native_attach),
    DEVMETHOD(device_detach,pcm_native_detach), DEVMETHOD_END
};
static driver_t pcm_driver={"pcm",pcm_methods,sizeof(struct snddev_info)};
DRIVER_MODULE(linuxdrv_alsa,linuxdrv_pci,pcm_driver,0,0);
