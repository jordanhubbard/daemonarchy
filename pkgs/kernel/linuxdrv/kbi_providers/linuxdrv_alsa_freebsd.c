/*- SPDX-License-Identifier: BSD-2-Clause
 * Publish Linux PCM streams as native sound(4) channels. DMA memory continues
 * to belong to the Linux driver: sndbuf_setup marks it externally managed.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/malloc.h>
#include <sys/refcount.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sx.h>
#include <sys/taskqueue.h>
#include <sys/proc.h>
#include <sys/priority.h>
#include <sys/sysctl.h>
#include <sys/devctl.h>
#include <machine/cpufunc.h>
#include <machine/atomic.h>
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
    void *foreign_buffer,*shadow;
    int capture;
    struct linuxdrv_pcm_caps linux_caps;
    struct linuxdrv_pcm_params params;
    struct pcmchan_caps caps;
    uint32_t formats[2];
    uint32_t period_bytes, buffer_bytes, last_pointer;
    uint64_t producer_origin,producer_initial_frames,committed_frames;
    int detaching;
    struct sx control_lock;
    struct task notification;
    struct task commit_task;
    struct timeout_task cursor_task;
    int cursor_running;
    sbintime_t cursor_interval;
    struct mtx notification_lock;
    unsigned notification_mask,notification_queued;
    struct native_pcm *next;
};
struct native_jack {
    device_t dev;
    void *card;
    struct linuxdrv_alsa_jack *jack;
    struct task notification;
    struct mtx lock;
    unsigned queued,dirty,detaching;
    int state,type;
    uint64_t generation;
    char id[128];
    struct native_jack *next;
};
static struct native_jack *native_jacks;
static struct native_pcm *native_channels;
static struct taskqueue *notification_queue;
#define NATIVE_PERIOD 4U
static void native_notification(void *,int);
static void native_commit(void *,int);
static void native_cursor(void *,int);
/* Native controls expose the latest state; devd receives change events. The
 * sequence counter makes coalescing observable without allocating in IRQs. */
static int jack_state_sysctl(SYSCTL_HANDLER_ARGS)
{
    struct native_jack *n=arg1;int value;
    (void)arg2;mtx_lock_spin(&n->lock);value=n->state;mtx_unlock_spin(&n->lock);
    return sysctl_handle_int(oidp,&value,0,req);
}
static int jack_generation_sysctl(SYSCTL_HANDLER_ARGS)
{
    struct native_jack *n=arg1;uint64_t value;
    (void)arg2;mtx_lock_spin(&n->lock);value=n->generation;mtx_unlock_spin(&n->lock);
    return sysctl_handle_64(oidp,&value,0,req);
}
static void jack_notification(void *arg,int pending)
{
    struct native_jack *n=arg;unsigned state=0,type=0;uint64_t generation=0;
    char data[96];int again,error=0,rc;
    (void)pending;
    mtx_lock_spin(&n->lock);n->dirty=0;mtx_unlock_spin(&n->lock);
    /* The call is made outside KASSERT: it fills state, type and generation, and KASSERT is empty without INVARIANTS. */
    rc=linuxdrv_alsa_jack_state(n->jack,&state,&type,&generation);
    KASSERT(!rc,("lost live ALSA jack"));
    (void)rc;
    mtx_lock_spin(&n->lock);n->state=state;n->generation=generation;mtx_unlock_spin(&n->lock);
    snprintf(data,sizeof(data),"state=%u type=%u generation=%ju",state,type,(uintmax_t)generation);
    devctl_notify("SOUND","JACK",device_get_nameunit(n->dev),data);
    mtx_lock_spin(&n->lock);again=n->dirty;
    if(again)error=taskqueue_enqueue(notification_queue,&n->notification);
    if(!again || error)n->queued=0;
    mtx_unlock_spin(&n->lock);
    KASSERT(!error,("linuxdrv jack requeue failed: %d",error));
    if(!again || error)linuxdrv_alsa_jack_release(n->jack);
}
static void native_jack_changed(struct linuxdrv_alsa_jack *jack,void *cookie)
{
    struct native_jack *n=cookie;int error;
    if(!n || linuxdrv_alsa_jack_retain(jack))return;
    KASSERT(n->jack==jack,("linuxdrv jack cookie mismatch"));
    mtx_lock_spin(&n->lock);n->dirty=1;
    if(n->queued) { mtx_unlock_spin(&n->lock);linuxdrv_alsa_jack_release(jack);return; }
    n->queued=1;error=taskqueue_enqueue(notification_queue,&n->notification);
    if(error)n->queued=0;
    mtx_unlock_spin(&n->lock);
    KASSERT(!error,("linuxdrv jack notification failed: %d",error));
    if(error)linuxdrv_alsa_jack_release(jack);
}
static int jack_native_probe(device_t dev)
{
    struct native_jack *n=device_get_ivars(dev);
    if(!n || !n->jack)return ENXIO;
    device_set_desc_copy(dev,n->id);return BUS_PROBE_DEFAULT;
}
static int jack_native_attach(device_t dev)
{
    struct native_jack *n=device_get_ivars(dev);
    struct sysctl_ctx_list *ctx=device_get_sysctl_ctx(dev);
    struct sysctl_oid_list *tree=SYSCTL_CHILDREN(device_get_sysctl_tree(dev));
    unsigned state,type;uint64_t generation;
    int error=linuxdrv_alsa_jack_state(n->jack,&state,&type,&generation);
    if(error)return -error;
    n->state=state;n->type=type;n->generation=generation;
    if(!SYSCTL_ADD_PROC(ctx,tree,OID_AUTO,"state",CTLTYPE_INT|CTLFLAG_RD|CTLFLAG_MPSAFE,n,0,jack_state_sysctl,"I","Detected jack state") ||
        !SYSCTL_ADD_PROC(ctx,tree,OID_AUTO,"generation",CTLTYPE_U64|CTLFLAG_RD|CTLFLAG_MPSAFE,n,0,jack_generation_sysctl,"QU","Jack change sequence") ||
        !SYSCTL_ADD_INT(ctx,tree,OID_AUTO,"type",CTLFLAG_RD,&n->type,0,"Supported jack type") ||
        !SYSCTL_ADD_STRING(ctx,tree,OID_AUTO,"id",CTLFLAG_RD,n->id,0,"Linux jack identifier"))return ENOMEM;
    linuxdrv_alsa_jack_set_cookie(n->jack,n);
    return 0;
}
static int jack_native_detach(device_t dev)
{ struct native_jack *n=device_get_ivars(dev);return n && n->detaching ? 0 : EBUSY; }
static int dead_clients(struct pcm_channel *c)
{
    struct pcm_channel *child;int dead;
    CHN_LOCKASSERT(c);
    if((c->flags&(CHN_F_BUSY|CHN_F_DEAD))==(CHN_F_BUSY|CHN_F_DEAD))return 1;
    CHN_FOREACH(child,c,children.busy) {
        CHN_LOCK(child);dead=dead_clients(child);CHN_UNLOCK(child);
        if(dead)return 1;
    }
    return 0;
}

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
    uint32_t native_blocks;
    size_t size;
    void *address;
    uint32_t afmt;
    int error;
    const char *stage="hardware geometry";
    (void)obj; (void)direction;
    error=linuxdrv_alsa_stream_open(n->stream,&n->linux_caps);
    if(error) { device_printf(n->dev,"foreign stream open failed (%d)\n",error);return NULL; }
    /* Expose one actual native format. sound(4)'s feeders do application
     * conversion; never advertise a format the Linux hardware did not offer. */
    if(n->linux_caps.formats & (1ULL<<2)) { n->params.format=2; afmt=AFMT_S16_LE; n->params.sample_bits=16; }
    else if(n->linux_caps.formats & (1ULL<<10)) { n->params.format=10; afmt=AFMT_S32_LE; n->params.sample_bits=32; }
    else if(n->linux_caps.formats & (1ULL<<14)) { n->params.format=14; afmt=AFMT_F32_LE; n->params.sample_bits=32; }
    else if(n->linux_caps.formats & (1ULL<<6)) { n->params.format=6; afmt=AFMT_S32_LE; n->params.sample_bits=32; }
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
        period_frames*frame_bytes>n->linux_caps.period_bytes_max) goto fail;
    n->params.buffer_frames=buffer_frames; n->params.period_frames=period_frames;
    stage="native fragment geometry";
    error=linuxdrv_alsa_native_fragment(&n->params,&n->period_bytes,&native_blocks);
    if(error)goto fail;
    stage="hardware parameters";
    error=linuxdrv_alsa_stream_configure(n->stream,&n->params);
    if(error) goto fail;
    stage="DMA buffer";
    error=linuxdrv_alsa_stream_buffer(n->stream,&address,&physical,&size);
    if(error) goto fail;
    (void)physical;
    if(size<buffer_frames*frame_bytes) { error=-22;goto fail; }
    n->buffer=buffer; n->channel=channel;n->foreign_buffer=address;
    n->buffer_bytes=(uint32_t)(buffer_frames*frame_bytes);
    /* Sample real driver progress between coarse firmware notifications.
     * Bound the nominal cadence to a quarter native fragment and 10 ms;
     * never derive a hardware position from elapsed time. */
    n->cursor_interval=SBT_1S*(n->period_bytes/frame_bytes)/n->params.rate/4;
    if(n->cursor_interval>SBT_1MS*10)n->cursor_interval=SBT_1MS*10;
    if(n->cursor_interval<SBT_1MS)n->cursor_interval=SBT_1MS;
    n->capture=linuxdrv_alsa_stream_direction(n->stream)==LINUXDRV_PCM_CAPTURE;
    /* Linux S24_LE uses four bytes with the signed sample in the low 24 bits.
     * sound(4)'s S24_LE is packed into three bytes. Use an explicit wired S32
     * shadow and scale samples, preserving the common four-byte frame stride. */
    if(n->params.format==6)n->shadow=malloc(n->buffer_bytes,M_LINUXDRV_PCM,M_WAITOK|M_ZERO);
    n->formats[0]=SND_FORMAT(afmt,n->params.channels,0); n->formats[1]=0;
    n->caps.minspeed=n->params.rate; n->caps.maxspeed=n->params.rate;
    n->caps.fmtlist=n->formats; n->caps.caps=0;
    stage="native buffer setup";
    error=sndbuf_setup(buffer,n->shadow ? n->shadow : address,n->buffer_bytes);if(error) goto fail;
    stage="native buffer resize";
    error=sndbuf_resize(buffer,native_blocks,n->period_bytes);if(error) goto fail;
    linuxdrv_alsa_stream_set_cookie(n->stream,n);
    return n;
fail:
    device_printf(n->dev,"channel initialization failed at %s (%d); formats=%#jx rate=%u channels=%u period=%ju..%ju buffer=%ju\n",
        stage,error,(uintmax_t)n->linux_caps.formats,n->linux_caps.rate_min,
        n->linux_caps.channels_min,(uintmax_t)n->linux_caps.period_bytes_min,
        (uintmax_t)n->linux_caps.period_bytes_max,(uintmax_t)n->linux_caps.buffer_bytes_max);
    (void)linuxdrv_alsa_stream_close(n->stream);
    if(n->shadow) { free(n->shadow,M_LINUXDRV_PCM);n->shadow=NULL; }
    n->foreign_buffer=NULL;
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
    /* The native shadow is never given to Linux. sound(4) destroys this
     * channel even if close fails; common card cleanup retains any foreign
     * DMA/code ownership needed to retry that close. */
    if(n->shadow) { free(n->shadow,M_LINUXDRV_PCM);n->shadow=NULL; }
    n->foreign_buffer=NULL;
    n->channel=NULL;
    return error<0 ? -error : error;
}
static int channel_setformat(kobj_t obj,void *arg,uint32_t format)
{
    struct native_pcm *n=arg;(void)obj;
    if(format==n->formats[0])return 0;
    device_printf(n->dev,"native format mismatch requested=%#x supported=%#x\n",format,n->formats[0]);
    return EINVAL;
}
static uint32_t channel_setspeed(kobj_t obj,void *arg,uint32_t rate)
{ struct native_pcm *n=arg; (void)obj; (void)rate; return n->params.rate; }
static uint32_t channel_setblocksize(kobj_t obj,void *arg,uint32_t bytes)
{ struct native_pcm *n=arg; (void)obj; (void)bytes; return n->period_bytes; }
static int channel_trigger(kobj_t obj,void *arg,int command)
{
    struct native_pcm *n=arg;
    int error,owned;
    (void)obj;
    /* The sound engine has just filled the native hard ring. Convert while
     * preserving its channel lock; this path neither calls Linux nor sleeps. */
    if(n->shadow && !n->capture && command==PCMTRIG_EMLDMAWR) {
        error=linuxdrv_alsa_s24_copy(n->foreign_buffer,n->shadow,n->buffer_bytes,0);
        KASSERT(!error,("linuxdrv invalid playback conversion span"));
        if(error)return -error;
    }
    if(command==PCMTRIG_EMLDMAWR || command==PCMTRIG_EMLDMARD)return 0;
    error=linuxdrv_alsa_stream_retain(n->stream);
    if(error) return -error;
    if(command==PCMTRIG_START)n->last_pointer=0;
    CHN_UNLOCK(n->channel);
    owned=sx_xlocked(&n->control_lock);
    if(!owned)sx_xlock(&n->control_lock);
    if(command==PCMTRIG_START) {
        CHN_LOCK(n->channel);error=dead_clients(n->channel) ? -EIO : 0;CHN_UNLOCK(n->channel);
        if(!error)error=linuxdrv_alsa_stream_prepare(n->stream);
        if(!error && n->shadow && !n->capture) {
            CHN_LOCK(n->channel);
            error=linuxdrv_alsa_s24_copy(n->foreign_buffer,n->shadow,n->buffer_bytes,0);
            CHN_UNLOCK(n->channel);
        }
        if(!error && !n->capture) {
            uint64_t frames;
            CHN_LOCK(n->channel);
            /* Initial silence is ready but sndbuf_fillsilence_rl() does not
             * increment total. Subsequent feeder acquisitions do. */
            n->producer_origin=n->buffer->total;
            frames=sndbuf_getready(n->buffer)/(n->params.channels*(n->params.sample_bits/8));
            n->producer_initial_frames=frames;
            CHN_UNLOCK(n->channel);
            error=linuxdrv_alsa_stream_commit(n->stream,frames);
            if(!error)n->committed_frames=frames;
        }
        if(!error) error=linuxdrv_alsa_stream_trigger(n->stream,1);
        if(!error) {
            n->cursor_running=1;
            taskqueue_enqueue_timeout_sbt(notification_queue,&n->cursor_task,
                n->cursor_interval,0,0);
        }
    } else if(command==PCMTRIG_STOP || command==PCMTRIG_ABORT) {
        n->cursor_running=0;
        (void)taskqueue_cancel_timeout(notification_queue,&n->cursor_task,NULL);
        error=linuxdrv_alsa_stream_trigger(n->stream,0);
        if(error==-22) error=0; /* sound(4) can stop an already stopped channel */
    } else error=0;
    if(!owned)sx_xunlock(&n->control_lock);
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
     * Period notification and sleepable polling publish actual Linux samples
     * to this cache before notifying the native sound engine. */
    return n->last_pointer;
}
static struct pcmchan_caps *channel_getcaps(kobj_t obj,void *arg)
{ struct native_pcm *n=arg; (void)obj; return &n->caps; }
static struct pcmchan_matrix *channel_getmatrix(kobj_t obj,void *arg,uint32_t format)
{
    struct native_pcm *n=arg;(void)obj;
    /* The default channel method normalizes six channels to 5.1. Preserve
     * the explicitly advertised layout, including a six-channel 6.0 ring. */
    return format==n->formats[0] ? feeder_matrix_format_map(format) : NULL;
}
static kobj_method_t binary_pcm_methods[]={
    KOBJMETHOD(channel_init,channel_init), KOBJMETHOD(channel_free,channel_free),
    KOBJMETHOD(channel_setformat,channel_setformat), KOBJMETHOD(channel_setspeed,channel_setspeed),
    KOBJMETHOD(channel_setblocksize,channel_setblocksize), KOBJMETHOD(channel_trigger,channel_trigger),
    KOBJMETHOD(channel_getptr,channel_getptr), KOBJMETHOD(channel_getcaps,channel_getcaps),
    KOBJMETHOD(channel_getmatrix,channel_getmatrix),KOBJMETHOD_END
};
CHANNEL_DECLARE(binary_pcm);
static int cursor_sysctl(SYSCTL_HANDLER_ARGS)
{
    struct native_pcm *n=arg1;uint64_t foreign,cached,produced,ready;
    unsigned frame;int error;char text[320];
    (void)oidp;(void)arg2;
    sx_xlock(&n->control_lock);
    error=linuxdrv_alsa_stream_retain(n->stream);
    if(error) { sx_xunlock(&n->control_lock);return -error; }
    /* Invoke the normal sleepable driver cursor, without replacing the
     * native period cache or committing frames. A retained live card keeps
     * channel storage published throughout the snapshot. */
    error=linuxdrv_alsa_stream_position(n->stream,&foreign);
    if(!error) {
        frame=n->params.channels*(n->params.sample_bits/8);
        CHN_LOCK(n->channel);
        cached=n->last_pointer/frame;ready=sndbuf_getready(n->buffer)/frame;
        produced=n->producer_initial_frames+(n->buffer->total-n->producer_origin)/frame;
        CHN_UNLOCK(n->channel);
        snprintf(text,sizeof(text),"linux_frame=%ju cached_frame=%ju committed_frames=%ju producer_frames=%ju ready_frames=%ju buffer_frames=%ju period_frames=%ju rate=%u",
            (uintmax_t)foreign,(uintmax_t)cached,(uintmax_t)n->committed_frames,
            (uintmax_t)produced,(uintmax_t)ready,(uintmax_t)n->params.buffer_frames,
            (uintmax_t)n->params.period_frames,n->params.rate);
    }
    linuxdrv_alsa_stream_release(n->stream);
    sx_xunlock(&n->control_lock);
    return error ? -error : SYSCTL_OUT(req,text,strlen(text)+1);
}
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
    else SYSCTL_ADD_PROC(device_get_sysctl_ctx(dev),SYSCTL_CHILDREN(device_get_sysctl_tree(dev)),
        OID_AUTO,"linuxdrv_cursor",CTLTYPE_STRING|CTLFLAG_RD|CTLFLAG_MPSAFE,
        n,0,cursor_sysctl,"A","Sleepable Linux cursor and native playback progress snapshot");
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
        /* Card closing has stopped period admission. Stop native polling
         * before deleting the channel or freeing its published storage. */
        sx_xlock(&n->control_lock);n->cursor_running=0;
        (void)taskqueue_cancel_timeout(notification_queue,&n->cursor_task,NULL);
        sx_xunlock(&n->control_lock);
        taskqueue_drain_timeout(notification_queue,&n->cursor_task);
        /* A queued commit owns no
         * foreign code and must drain before channel_free destroys its ring. */
        taskqueue_drain(notification_queue,&n->commit_task);
        n->detaching=1;
        error=device_delete_child(device_get_parent(n->dev),n->dev);
        if(error) { n->detaching=0;result=-error;break; }
        *link=n->next;
        taskqueue_drain(notification_queue,&n->notification);
        mtx_destroy(&n->notification_lock);
        sx_destroy(&n->control_lock);
        free(n,M_LINUXDRV_PCM);
    }
    if(!result) {
        struct native_jack **link=&native_jacks;
        while(*link) {
            struct native_jack *n=*link;int error;
            if(n->card!=card) { link=&n->next;continue; }
            n->detaching=1;
            error=device_delete_child(device_get_parent(n->dev),n->dev);
            if(error) { n->detaching=0;result=-error;break; }
            linuxdrv_alsa_jack_set_cookie(n->jack,NULL);*link=n->next;
            taskqueue_drain(notification_queue,&n->notification);
            mtx_destroy(&n->lock);free(n,M_LINUXDRV_PCM);
        }
    }
    bus_topo_unlock();return result;
}
static int native_publish(void *card,void *parent)
{
    device_t dev=linuxdrv_pci_native_device(parent);
    size_t i,count=linuxdrv_alsa_card_stream_count(card);
    int result=0;
    if(!dev) { printf("linuxdrv_alsa: card has no admitted native PCI ancestor\n");return -19; }
    device_printf(dev,"publishing %zu foreign PCM streams\n",count);
    bus_topo_lock();
    for(i=0;i<count;i++) {
        struct native_pcm *n=malloc(sizeof(*n),M_LINUXDRV_PCM,M_WAITOK|M_ZERO);
        int error;
        sx_init(&n->control_lock,"linuxdrv pcm control");
        mtx_init(&n->notification_lock,"linuxdrv pcm notification",NULL,MTX_SPIN);
        TASK_INIT(&n->notification,0,native_notification,n);
        TASK_INIT(&n->commit_task,0,native_commit,n);
        TIMEOUT_TASK_INIT(notification_queue,&n->cursor_task,0,native_cursor,n);
        n->card=card;n->stream=linuxdrv_alsa_card_stream(card,i);
        n->dev=device_add_child(dev,"pcm",DEVICE_UNIT_ANY);
        if(!n->dev) { mtx_destroy(&n->notification_lock);sx_destroy(&n->control_lock);free(n,M_LINUXDRV_PCM);result=-12;break; }
        device_set_ivars(n->dev,n);
        /* Track before attach: a failed attach/delete must retain its ivars
         * and stream. The common layer always attempts rollback/unpublish. */
        n->next=native_channels;native_channels=n;
        error=device_probe_and_attach(n->dev);
        if(error) { device_printf(n->dev,"foreign PCM attach failed (%d)\n",error);result=-error;break; }
    }
    if(!result)for(i=0;i<linuxdrv_alsa_card_jack_count(card);i++) {
        struct native_jack *n=malloc(sizeof(*n),M_LINUXDRV_PCM,M_WAITOK|M_ZERO);
        int error;
        n->card=card;n->jack=linuxdrv_alsa_card_jack(card,i);
        strlcpy(n->id,linuxdrv_alsa_jack_name(n->jack),sizeof(n->id));
        mtx_init(&n->lock,"linuxdrv jack notification",NULL,MTX_SPIN);
        TASK_INIT(&n->notification,0,jack_notification,n);
        n->dev=device_add_child(dev,"linuxdrv_jack",DEVICE_UNIT_ANY);
        if(!n->dev) { mtx_destroy(&n->lock);free(n,M_LINUXDRV_PCM);result=-12;break; }
        device_set_ivars(n->dev,n);n->next=native_jacks;native_jacks=n;
        error=device_probe_and_attach(n->dev);
        if(error) { result=-error;break; }
    }
    bus_topo_unlock();return result;
}
static void native_period_now(struct linuxdrv_alsa_stream *stream,void *cookie)
{
    struct native_pcm *n=cookie;
    if(n && n->channel) {
        uint64_t frames;
        CHN_LOCK(n->channel);
        if(!linuxdrv_alsa_stream_period_position(stream,&frames)) {
            n->last_pointer=(uint32_t)(frames*n->params.channels*(n->params.sample_bits/8));
            if(n->shadow && n->capture) {
                int error=linuxdrv_alsa_s24_copy(n->shadow,n->foreign_buffer,n->buffer_bytes,1);
                KASSERT(!error,("linuxdrv invalid capture conversion span"));
                (void)error;
            }
        }
        CHN_UNLOCK(n->channel);
        chn_intr(n->channel);
        if(!n->capture)taskqueue_enqueue(notification_queue,&n->commit_task);
    }
}
static void native_commit(void *arg,int pending)
{
    struct native_pcm *n=arg;uint64_t produced;
    (void)pending;
    /* A firmware/transport callback must not wait on the operation mutex of
     * a native prepare that may itself wait for transport work. Coalesce on
     * the native queue, sampling the newest producer under the channel lock.
     * START/STOP serialize this snapshot with resetting its frame origin.
     * Publication owns n; unpublish closes admission and drains this task. */
    sx_xlock(&n->control_lock);
    CHN_LOCK(n->channel);
    produced=n->producer_initial_frames+(n->buffer->total-n->producer_origin)/
        (n->params.channels*(n->params.sample_bits/8));
    CHN_UNLOCK(n->channel);
    if(!linuxdrv_alsa_stream_commit(n->stream,produced))n->committed_frames=produced;
    sx_xunlock(&n->control_lock);
}
static void native_cursor(void *arg,int pending)
{
    struct native_pcm *n=arg;
    (void)pending;
    sx_xlock(&n->control_lock);
    if(n->cursor_running) {
        (void)linuxdrv_alsa_stream_refresh(n->stream);
        if(n->cursor_running)
            taskqueue_enqueue_timeout_sbt(notification_queue,&n->cursor_task,
                n->cursor_interval,0,0);
    }
    sx_xunlock(&n->control_lock);
}
/* Use sound(4)'s existing dead-client/error wakeup semantics. A faulted open
 * client must close/reopen; idle hardware stays available for the next client.
 * Parent/child lock ordering matches the sound core's notification traversal. */
static void fail_clients(struct pcm_channel *c)
{
    struct pcm_channel *child;struct snd_dbuf *buffer=c->bufsoft;
    CHN_LOCKASSERT(c);
    if(CHN_EMPTY(c,children) && (c->flags&CHN_F_BUSY))c->flags|=CHN_F_DEAD;
    CHN_FOREACH(child,c,children.busy) {
        CHN_LOCK(child);fail_clients(child);CHN_UNLOCK(child);
    }
    if(buffer) {
        KNOTE_LOCKED(&buffer->sel.si_note,0);
        selwakeuppri(&buffer->sel,PRIBIO);
    }
    CHN_BROADCAST(&c->intr_cv);CHN_BROADCAST(&c->cv);
}
static void native_notification(void *arg,int pending)
{
    struct native_pcm *n=arg;
    unsigned mask;int again,error=0;
    (void)pending;
    mtx_lock_spin(&n->notification_lock);mask=n->notification_mask;n->notification_mask=0;mtx_unlock_spin(&n->notification_lock);
    if(mask&(LINUXDRV_ALSA_FAULT_XRUN|LINUXDRV_ALSA_FAULT_SUSPEND)) {
        sx_xlock(&n->control_lock);
        /* A prepare may have recovered before this task ran. Never deliver
         * that old fault to a newly prepared stream. Serialize with START. */
        if(linuxdrv_alsa_stream_fault(n->stream) && n->channel) {
            CHN_LOCK(n->channel);(void)chn_abort(n->channel);
            n->channel->xruns++;fail_clients(n->channel);CHN_UNLOCK(n->channel);
        }
        sx_xunlock(&n->control_lock);
    }
    if((mask&NATIVE_PERIOD) && !linuxdrv_alsa_stream_fault(n->stream))
        native_period_now(n->stream,n);
    mtx_lock_spin(&n->notification_lock);again=n->notification_mask!=0;
    if(again)error=taskqueue_enqueue(notification_queue,&n->notification);
    if(!again || error)n->notification_queued=0;
    mtx_unlock_spin(&n->notification_lock);
    KASSERT(!error,("linuxdrv PCM notification requeue failed: %d",error));
    if(!again || error)linuxdrv_alsa_stream_release(n->stream);
}
static void native_enqueue(struct linuxdrv_alsa_stream *stream,void *cookie,unsigned event)
{
    struct native_pcm *n=cookie;
    if(!n)return;
    KASSERT(n->stream==stream,("linuxdrv PCM cookie mismatch"));
    if(linuxdrv_alsa_stream_retain(stream))return;
    mtx_lock_spin(&n->notification_lock);n->notification_mask|=event;
    if(n->notification_queued) {
        mtx_unlock_spin(&n->notification_lock);linuxdrv_alsa_stream_release(stream);return;
    }
    /* One reference spans the queued/running task, with coalesced producers.
     * Requeue at most once per dispatch; taskqueue's saturating pending count
     * therefore cannot leak references during an interrupt burst. */
    n->notification_queued=1;
    int error=taskqueue_enqueue(notification_queue,&n->notification);
    if(error)n->notification_queued=0;
    mtx_unlock_spin(&n->notification_lock);
    KASSERT(error==0,("linuxdrv PCM taskqueue refused notification: %d",error));
    if(error)linuxdrv_alsa_stream_release(stream);
}
static void native_period(struct linuxdrv_alsa_stream *stream,void *cookie)
{
    if(curthread->td_critnest || curthread->td_intr_nesting_level
#if defined(__amd64__)
        || !(read_rflags()&0x200)
#endif
        )native_enqueue(stream,cookie,NATIVE_PERIOD);
    else native_period_now(stream,cookie);
}
static void native_fault(struct linuxdrv_alsa_stream *stream,void *cookie,unsigned event)
{ native_enqueue(stream,cookie,event); }
static const struct linuxdrv_alsa_backend native_backend={
    .abi_version=LINUXDRV_ALSA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_alsa_backend),
    .publish=native_publish,.unpublish=native_unpublish,.period_elapsed=native_period,.stream_fault=native_fault,.jack_changed=native_jack_changed,
};
int linuxdrv_alsa_freebsd_init(void)
{
    int error;
    if(notification_queue)return linuxdrv_alsa_set_backend(&native_backend);
    notification_queue=taskqueue_create_fast("linuxdrv PCM notification",M_WAITOK,
        taskqueue_thread_enqueue,&notification_queue);
    if(!notification_queue)return -ENOMEM;
    error=taskqueue_start_threads(&notification_queue,1,PI_SOFT,"linuxdrv PCM notification");
    if(!error)error=linuxdrv_alsa_set_backend(&native_backend);
    if(error) { taskqueue_free(notification_queue);notification_queue=NULL; }
    return error>0 ? -error : error;
}
int linuxdrv_alsa_freebsd_fini(void)
{
    int error=linuxdrv_alsa_set_backend(NULL);
    if(!error && notification_queue) { taskqueue_free(notification_queue);notification_queue=NULL; }
    return error;
}
static device_method_t pcm_methods[]={
    DEVMETHOD(device_probe,pcm_native_probe), DEVMETHOD(device_attach,pcm_native_attach),
    DEVMETHOD(device_detach,pcm_native_detach), DEVMETHOD_END
};
static driver_t pcm_driver={"pcm",pcm_methods,sizeof(struct snddev_info)};
DRIVER_MODULE(linuxdrv_alsa,linuxdrv_pci,pcm_driver,0,0);

static device_method_t jack_methods[]={
    DEVMETHOD(device_probe,jack_native_probe),DEVMETHOD(device_attach,jack_native_attach),
    DEVMETHOD(device_detach,jack_native_detach),DEVMETHOD_END
};
static driver_t jack_driver={"linuxdrv_jack",jack_methods,1};
DRIVER_MODULE(linuxdrv_jack,linuxdrv_pci,jack_driver,0,0);
