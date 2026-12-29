/*- SPDX-License-Identifier: BSD-2-Clause
 * Measured ALSA objects, callback leases and native PCM lifetime admission.
 * Native callbacks/resources are quiesced before exit; card/private data stays
 * alive for foreign exit, with exactly-once post-exit cleanup as a fallback.
 */
#include "../include/linuxdrv_alsa.h"
#include "../include/linuxdrv_pci.h"
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_ALSA
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <machine/cpufunc.h>
MALLOC_DEFINE(M_LINUXDRV_ALSA,"linuxdrv_alsa","Linux binary ALSA objects");
static struct mtx gate;
MTX_SYSINIT(linuxdrv_alsa_gate,&gate,"linuxdrv alsa",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static uintptr_t thread_token(void) { return (uintptr_t)curthread; }
#define REQUIRE(c) KASSERT((c),("linuxdrv ALSA invariant: " #c))
#else
#include <assert.h>
#include <pthread.h>
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { assert(!pthread_mutex_lock(&gate)); }
static void unlock(void) { assert(!pthread_mutex_unlock(&gate)); }
static _Thread_local char thread_identity;
static uintptr_t thread_token(void) { return (uintptr_t)&thread_identity; }
#define REQUIRE(c) assert(c)
#endif
#define A(n) LDRV_ABI_##n
#define PCM_MAX_SUBSTREAMS 32
struct alsa_card;
struct alsa_pcm;
struct op_set {
    void *fn[9];
    struct linuxdrv_callback_ref *lease[9];
    int error;
};
struct linuxdrv_alsa_stream {
    struct alsa_pcm *pcm;
    void *object,*runtime,*control,*status,*cookie;
    int direction,opened,configured,running,nonatomic,control_busy,hw_active,stop_operating;
    unsigned references,operations,lock_users;
    uintptr_t foreign_lock_owner;
    unsigned pending_period,pending_fault,fault;
    _Alignas(8) unsigned char mutex[A(MUTEX_SIZE)],operation_mutex[A(MUTEX_SIZE)];
    uint32_t spin;
    uint64_t last_position,hw_total,period_position;
    struct linuxdrv_pcm_params params;
    struct linuxdrv_alsa_stream *next;
};
struct alsa_pcm {
    struct alsa_card *card;
    void *object;
    struct op_set ops[2];
    struct linuxdrv_alsa_stream *streams;
    struct alsa_pcm *next;
};
struct linuxdrv_alsa_jack {
    struct alsa_card *card;
    void *object,*cookie;
    char id[128];
    unsigned state,type;
    uint64_t generation;
    struct linuxdrv_alsa_jack *next;
};
struct alsa_card {
    void *object,*parent,*owner_site,*pci_reference,*parent_reference;
    unsigned references;
    int published,publishing,closing,retired,free_busy;
    const struct linuxdrv_alsa_backend *backend;
    struct linuxdrv_cleanup *cleanup;
    struct alsa_pcm *pcms;
    struct linuxdrv_alsa_jack *jacks;
    struct alsa_card *next;
};
struct closing_range {
    const struct linuxdrv_loaded_module *module;
    struct linuxdrv_cleanup *cleanup;
    struct closing_range *next;
};
static struct alsa_card *cards;
static struct closing_range *closing_ranges;
static const struct linuxdrv_alsa_backend *backend;
static unsigned transactions,rejections;
static int client_registered,backend_changing;
static unsigned get_fault(struct linuxdrv_alsa_stream *s)
{ return __atomic_load_n(&s->fault,__ATOMIC_ACQUIRE); }
static void set_fault(struct linuxdrv_alsa_stream *s,unsigned value)
{ __atomic_store_n(&s->fault,value,__ATOMIC_RELEASE); }
static int prepare_pci_client(void *);
static const unsigned required_ops[]={0,1,3,4,5,6,8};
static int in_range(const void *p,const void *base,size_t size)
{ return (uintptr_t)p>=(uintptr_t)base && (uintptr_t)p-(uintptr_t)base<size; }
static int closing(const void *site)
{
    struct closing_range *r;
    for(r=closing_ranges;r;r=r->next)
        if(in_range(site,r->module->arena_base,r->module->arena_size)) return 1;
    return 0;
}
static struct alsa_card *find_card(void *object)
{ struct alsa_card *c;for(c=cards;c;c=c->next) if(c->object==object) return c;return NULL; }
static struct alsa_pcm *find_pcm(void *object)
{
    struct alsa_card *c;struct alsa_pcm *p;
    for(c=cards;c;c=c->next) for(p=c->pcms;p;p=p->next) if(p->object==object) return p;
    return NULL;
}
static struct linuxdrv_alsa_jack *find_jack(void *object,int native)
{
    struct alsa_card *c;struct linuxdrv_alsa_jack *j;
    for(c=cards;c;c=c->next)for(j=c->jacks;j;j=j->next)
        if(native ? (void *)j==object : j->object==object)return j;
    return NULL;
}
size_t linuxdrv_alsa_card_jack_count(void *object)
{
    struct alsa_card *c;struct linuxdrv_alsa_jack *j;size_t n=0;
    lock();c=find_card(object);if(c)for(j=c->jacks;j;j=j->next)n++;unlock();return n;
}
struct linuxdrv_alsa_jack *linuxdrv_alsa_card_jack(void *object,size_t index)
{
    struct alsa_card *c;struct linuxdrv_alsa_jack *j=NULL;
    lock();c=find_card(object);if(c)for(j=c->jacks;j && index;j=j->next)index--;unlock();return j;
}
const char *linuxdrv_alsa_jack_name(struct linuxdrv_alsa_jack *j)
{ const char *id=NULL;lock();j=find_jack(j,1);if(j)id=j->id;unlock();return id; }
int linuxdrv_alsa_jack_state(struct linuxdrv_alsa_jack *j,unsigned *state,
    unsigned *type,uint64_t *generation)
{
    int error=0;if(!state || !type || !generation)return -22;
    lock();j=find_jack(j,1);
    if(!j || j->card->retired)error=-19;
    else { *state=j->state;*type=j->type;*generation=j->generation; }
    unlock();return error;
}
void linuxdrv_alsa_jack_set_cookie(struct linuxdrv_alsa_jack *j,void *cookie)
{ lock();j=find_jack(j,1);REQUIRE(j);j->cookie=cookie;unlock(); }
int linuxdrv_alsa_jack_retain(struct linuxdrv_alsa_jack *j)
{
    int error=0;lock();j=find_jack(j,1);
    if(!j || j->card->retired)error=-19;else j->card->references++;
    unlock();return error;
}
void linuxdrv_alsa_jack_release(struct linuxdrv_alsa_jack *j)
{ lock();j=find_jack(j,1);REQUIRE(j && j->card->references);j->card->references--;unlock(); }
int linuxdrv_snd_jack_new(void *object,const char *id,int type,void **out,
    int initial_control,int phantom)
{
    struct alsa_card *c;struct linuxdrv_alsa_jack *j;
    size_t length=0;
    if(!out)return -22;*out=NULL;
    if(!id || type!=1 || initial_control!=1 || phantom)return -95;
    while(length<128 && id[length])length++;
    if(!length || length==128)return -22;
    lock();c=find_card(object);
    if(!c || c->retired || c->published || c->publishing || c->closing || c->references) { unlock();return -16; }
    c->references++;unlock();
    j=ldrv_zalloc(sizeof(*j));
    if(j)j->object=ldrv_zalloc(A(SND_JACK_SIZE));
    if(!j || !j->object) { if(j)ldrv_free(j);lock();c->references--;unlock();return -12; }
    j->card=c;j->type=1;memcpy(j->id,id,length);
    ldrv_wp(j->object,0,j->object);ldrv_wp(j->object,8,j->object);
    ldrv_wp(j->object,A(SND_JACK_CARD),object);ldrv_wp(j->object,A(SND_JACK_ID),j->id);
    ldrv_w32(j->object,A(SND_JACK_TYPE),1);
    lock();j->next=c->jacks;c->jacks=j;c->references--;unlock();*out=j->object;return 0;
}
void linuxdrv_snd_jack_report(void *object,int status)
{
    struct linuxdrv_alsa_jack *j;struct alsa_card *c;
    const struct linuxdrv_alsa_backend *b=NULL;void *cookie=NULL;
    if(!object)return;
    lock();j=find_jack(object,0);c=j ? j->card : NULL;
    if(!c || c->closing || c->retired || (unsigned)status&~j->type) { rejections++;unlock();return; }
    if(j->state==(unsigned)status) { unlock();return; }
    j->state=(unsigned)status;j->generation++;
    ldrv_w32(j->object,A(SND_JACK_STATUS),(unsigned)status);
    if(c->published || c->publishing) { b=c->backend;cookie=j->cookie;if(b)c->references++; }
    unlock();
    if(b) { b->jack_changed(j,cookie);linuxdrv_alsa_jack_release(j); }
}
static int unsupported_jack_cleanup(struct alsa_card *c)
{
    struct linuxdrv_alsa_jack *j;
    for(j=c->jacks;j;j=j->next)if(ldrv_ptr(j->object,A(SND_JACK_PRIVATE_FREE)))return 1;
    return 0;
}
static struct linuxdrv_alsa_stream *find_stream(void *object,int native)
{
    struct alsa_card *c;struct alsa_pcm *p;struct linuxdrv_alsa_stream *s;
    for(c=cards;c;c=c->next) for(p=c->pcms;p;p=p->next) for(s=p->streams;s;s=s->next)
        if(native ? (void *)s==object : s->object==object) return s;
    return NULL;
}
unsigned linuxdrv_alsa_stream_fault(struct linuxdrv_alsa_stream *s)
{
    unsigned value=0;
    lock();s=find_stream(s,1);if(s)value=get_fault(s);unlock();return value;
}
static void release_ops(struct op_set *ops)
{ unsigned i;for(i=0;i<9;i++) { linuxdrv_callback_release(ops->lease[i]);ops->lease[i]=NULL; } }
static const void *operation(struct linuxdrv_alsa_stream *s,size_t index)
{ return s->pcm->ops[s->direction].fn[index]; }
static int invoke1(struct linuxdrv_alsa_stream *s,size_t index)
{ const void *fn=operation(s,index);return fn ? (int)linuxdrv_call1(fn,(uintptr_t)s->object) : -38; }
static void set_state(struct linuxdrv_alsa_stream *s,unsigned state)
{ ldrv_w32(s->runtime,A(SND_PCM_RUNTIME_STATE),state);ldrv_w32(s->status,A(SND_PCM_STATUS_STATE),state); }
static unsigned long data_lock(struct linuxdrv_alsa_stream *s)
{
    if(s->nonatomic) { linuxdrv_sync_mutex_lock(s->mutex);return 0; }
    return linuxdrv_sync_spin_lock_irqsave(&s->spin);
}
static void data_unlock(struct linuxdrv_alsa_stream *s,unsigned long flags)
{ if(s->nonatomic) linuxdrv_sync_mutex_unlock(s->mutex);else linuxdrv_sync_spin_unlock_irqrestore(&s->spin,flags); }
static int operation_get(struct linuxdrv_alsa_stream *s,int control,int allow_closing)
{
    struct alsa_card *c;
    int error=0;
    lock();s=find_stream(s,1);c=s ? s->pcm->card : NULL;
    if(!c || c->retired || (c->closing && !allow_closing)) { unlock();return -19; }
    s->references++;c->references++;unlock();
    if(s->nonatomic)linuxdrv_sync_mutex_lock(s->operation_mutex);
    lock();
    if(c->retired || (c->closing && !allow_closing))error=-19;
    else if(s->control_busy || (control && (s->operations || s->lock_users)))error=-16;
    if(!error) { s->operations++;if(control)s->control_busy=1; }
    unlock();
    if(error) {
        if(s->nonatomic)linuxdrv_sync_mutex_unlock(s->operation_mutex);
        lock();s->references--;c->references--;unlock();
    }
    return error;
}
static void operation_end_keep_reference(struct linuxdrv_alsa_stream *s,int control)
{
    lock();REQUIRE(s->references && s->operations && s->pcm->card->references);
    s->operations--;if(control)s->control_busy=0;unlock();
    if(s->nonatomic)linuxdrv_sync_mutex_unlock(s->operation_mutex);
}
static void operation_put(struct linuxdrv_alsa_stream *s,int control)
{
    operation_end_keep_reference(s,control);
    lock();s->references--;s->pcm->card->references--;unlock();
}
int linuxdrv_alsa_stream_retain(struct linuxdrv_alsa_stream *s)
{
    int error=0;
    lock();s=find_stream(s,1);
    if(!s || s->pcm->card->retired) error=-19;
    else { s->references++;s->pcm->card->references++; }
    unlock();return error;
}
void linuxdrv_alsa_stream_release(struct linuxdrv_alsa_stream *s)
{ lock();REQUIRE(find_stream(s,1) && s->references && s->pcm->card->references);s->references--;s->pcm->card->references--;unlock(); }
unsigned long linuxdrv_snd_pcm_stream_lock_irqsave(void *object)
{
    struct linuxdrv_alsa_stream *s;
    lock();s=find_stream(object,0);REQUIRE(s);
    if(!s->pcm->card->published && !s->pcm->card->publishing && !s->lock_users)
        s->nonatomic=*((uint8_t *)s->pcm->object+A(SND_PCM_NONATOMIC))!=0;
    s->references++;s->lock_users++;s->pcm->card->references++;unlock();
    unsigned long flags=data_lock(s);
    lock();REQUIRE(!s->foreign_lock_owner);s->foreign_lock_owner=thread_token();unlock();
    return flags;
}
void linuxdrv_snd_pcm_stream_unlock_irqrestore(void *object,unsigned long flags)
{
    struct linuxdrv_alsa_stream *s;
    const struct linuxdrv_alsa_backend *b;
    void *cookie;unsigned period,fault;
    lock();s=find_stream(object,0);
    REQUIRE(s && s->lock_users && s->foreign_lock_owner==thread_token());
    b=s->pcm->card->backend;cookie=s->cookie;
    period=s->pending_period;fault=s->pending_fault;
    s->pending_period=s->pending_fault=0;s->foreign_lock_owner=0;unlock();
    data_unlock(s,flags);
    /* Drop lock admission before native reentry, retaining the lock's object
     * references through callbacks and any backend asynchronous handoff. */
    lock();s->lock_users--;unlock();
    if(fault && b)b->stream_fault(s,cookie,fault);
    else if(period && b)b->period_elapsed(s,cookie);
    linuxdrv_alsa_stream_release(s);
}
static void free_streams(struct linuxdrv_alsa_stream *s)
{
    while(s) { struct linuxdrv_alsa_stream *next=s->next;
        ldrv_free(s->control);ldrv_free(s->status);ldrv_free(s->runtime);ldrv_free(s->object);ldrv_free(s);s=next; }
}
static void destroy_card(void *arg)
{
    struct alsa_card *c=arg,**link;struct alsa_pcm *p;
    lock();REQUIRE(!c->published && !c->publishing && !c->references);
    for(link=&cards;*link!=c;link=&(*link)->next) {} *link=c->next;unlock();
    while((p=c->pcms)!=NULL) { c->pcms=p->next;release_ops(&p->ops[0]);release_ops(&p->ops[1]);
        free_streams(p->streams);ldrv_free(p->object);ldrv_free(p); }
    while(c->jacks) {
        struct linuxdrv_alsa_jack *j=c->jacks;c->jacks=j->next;
        ldrv_free(j->object);ldrv_free(j);
    }
    if(c->pci_reference)linuxdrv_pci_dev_put(c->pci_reference);
    if(c->parent_reference)linuxdrv_put_device(c->parent_reference);
    if(c->cleanup) linuxdrv_cleanup_put(c->cleanup);
    ldrv_free(c->object);ldrv_free(c);
}
static int attach_cleanup(struct alsa_card *c,struct linuxdrv_callback_ref *lease)
{ return c->cleanup ? 0 : linuxdrv_callback_add_cleanup(lease,destroy_card,c,&c->cleanup); }
static void *pci_parent_get(void *parent)
{
    void *pci=linuxdrv_pci_dev_get(parent),*image,*next;unsigned depth=0;
    if(pci)return pci;
    image=linuxdrv_device_parent_get(parent);
    while(image && depth++<64) {
        pci=linuxdrv_pci_dev_get(image);
        next=pci ? NULL : linuxdrv_device_parent_get(image);
        linuxdrv_put_device(image);image=next;
        if(pci)return pci;
    }
    if(image)linuxdrv_put_device(image);
    return NULL;
}
int linuxdrv_alsa_set_backend(const struct linuxdrv_alsa_backend *b)
{
    int error=0,registered;
    if(b && (b->abi_version!=LINUXDRV_ALSA_BACKEND_ABI_VERSION || b->struct_size!=sizeof(*b) ||
        !b->publish || !b->unpublish || !b->period_elapsed || !b->stream_fault || !b->jack_changed)) return -22;
    lock();
    if(cards || transactions || closing_ranges || backend_changing) { unlock();return -16; }
    backend_changing=1;registered=client_registered;unlock();
    if(b && !registered)error=linuxdrv_pci_register_client(prepare_pci_client);
    else if(!b && registered)error=linuxdrv_pci_unregister_client(prepare_pci_client);
    lock();
    if(!error) { backend=b;client_registered=b!=NULL; }
    backend_changing=0;unlock();return error;
}
int linuxdrv_snd_card_new(void *parent,int index,const char *id,void *owner,int extra,void **out)
{
    struct alsa_card *c;struct linuxdrv_callback_ref *lease=NULL;
    void *site=__builtin_return_address(0);int error=0;
    if(!out || extra<0 || extra>1048576 || index<-1)return -22;
    *out=NULL;
    c=ldrv_zalloc(sizeof(*c));if(!c)return -12;
    c->object=ldrv_zalloc(A(SND_CARD_SIZE)+(size_t)extra);
    if(!c->object) { ldrv_free(c);return -12; }
    c->parent=parent;c->owner_site=owner ? owner : site;
    ldrv_w32(c->object,A(SND_CARD_INDEX),(uint32_t)index);
    if(id) { size_t n=strlen(id);if(n>15)n=15;memcpy((char *)c->object+A(SND_CARD_ID),id,n); }
    if(extra)ldrv_wp(c->object,A(SND_CARD_PRIVATE_DATA),(char *)c->object+A(SND_CARD_SIZE));
    lock();if(closing(site)||closing(owner)||backend_changing) error=-16;
    if(!error) { c->next=cards;cards=c;c->references=1;transactions++; }unlock();
    if(error) { ldrv_free(c->object);ldrv_free(c);return error; }
    c->parent_reference=linuxdrv_get_device(parent);
    c->pci_reference=pci_parent_get(parent);
    if(!linuxdrv_callback_acquire(site,&lease))error=attach_cleanup(c,lease);
    lock();c->references--;transactions--;unlock();
    linuxdrv_callback_release(lease);
    if(error) { destroy_card(c);return error; }
    *out=c->object;return 0;
}
int
linuxdrv_snd_pcm_new(void *object, const char *id, int device,
    int playback, int capture, void **out)
{
    struct alsa_card *c;
    struct alsa_pcm *p;
    int direction, i;
    if (!out) return -22;
    *out = NULL;
    if (device < 0 || playback < 0 || capture < 0 || playback > PCM_MAX_SUBSTREAMS ||
        capture > PCM_MAX_SUBSTREAMS || playback + capture == 0) return -22;
    lock();c=find_card(object);
    if(!c || c->published || c->publishing || c->closing || c->references) { unlock();return -16; }
    c->references++;unlock();
    p = ldrv_zalloc(sizeof(*p));
    if (!p) { lock();c->references--;unlock();return -12; }
    p->object = ldrv_zalloc(A(SND_PCM_SIZE));
    if (!p->object) { ldrv_free(p);lock();c->references--;unlock();return -12; }
    p->card = c;
    ldrv_wp(p->object, A(SND_PCM_CARD), object);
    /* device precedes info_flags and the two 16-bit class fields. */
    ldrv_w32(p->object, 24, (uint32_t)device);
    if (id) {
        size_t n = strlen(id);
        if (n > 63) n = 63;
        memcpy((uint8_t *)p->object + A(SND_PCM_ID), id, n);
    }
    for (direction = 0; direction < 2; direction++) {
        int count = direction ? capture : playback;
        uint8_t *str = (uint8_t *)p->object + A(SND_PCM_STREAMS) + direction * A(SND_PCM_STR_SIZE);
        void *last = NULL;
        ldrv_w32(str, 0, (uint32_t)direction);
        ldrv_wp(str, 8, p->object);
        ldrv_w32(str, 16, (uint32_t)count);
        for (i = 0; i < count; i++) {
            struct linuxdrv_alsa_stream *s = ldrv_zalloc(sizeof(*s));
            if (!s) goto nomem;
            s->pcm = p; s->direction = direction;
            linuxdrv_sync_mutex_init(s->mutex,"Linux PCM stream",NULL);
            linuxdrv_sync_mutex_init(s->operation_mutex,"Linux PCM operation",NULL);
            s->object = ldrv_zalloc(A(SND_PCM_SUBSTREAM_SIZE));
            s->runtime = ldrv_zalloc(A(SND_PCM_RUNTIME_SIZE));
            s->control = ldrv_zalloc(4096); s->status = ldrv_zalloc(4096);
            s->next = p->streams; p->streams = s;
            if (!s->object || !s->runtime || !s->control || !s->status) goto nomem;
            ldrv_wp(s->object, A(SND_PCM_SUBSTREAM_PCM), p->object);
            ldrv_w32(s->object, A(SND_PCM_SUBSTREAM_NUMBER), (uint32_t)i);
            ldrv_w32(s->object, A(SND_PCM_SUBSTREAM_STREAM), (uint32_t)direction);
            ldrv_wp(s->object, A(SND_PCM_SUBSTREAM_RUNTIME), s->runtime);
            ldrv_wp(s->runtime, A(SND_PCM_RUNTIME_CONTROL), s->control);
            ldrv_wp(s->runtime, A(SND_PCM_RUNTIME_STATUS), s->status);
            if (last) ldrv_wp(last, A(SND_PCM_SUBSTREAM_NEXT), s->object);
            else ldrv_wp(str, A(SND_PCM_STR_SUBSTREAM), s->object);
            last = s->object;
        }
    }
    lock();p->next = c->pcms; c->pcms = p;c->references--;unlock();
    *out = p->object;
    return 0;
nomem:
    free_streams(p->streams); ldrv_free(p->object); ldrv_free(p);
    lock();c->references--;unlock();return -12;
}
void linuxdrv_snd_pcm_set_ops(void *object,int direction,const void *table)
{
    struct alsa_pcm *p;struct alsa_card *c;
    struct op_set next={0},previous;
    void *new_owner=NULL;
    unsigned i;
    if(direction<0 || direction>1 || !table)return;
    lock();p=find_pcm(object);c=p ? p->card : NULL;
    if(!c || c->published || c->publishing || c->closing || c->references) { rejections++;unlock();return; }
    c->references++;unlock();
    for(i=0;i<sizeof(required_ops)/sizeof(required_ops[0]);i++) {
        unsigned op=required_ops[i];
        next.fn[op]=ldrv_ptr(table,op*sizeof(uint64_t));
        if(!next.fn[op] || (next.error=linuxdrv_callback_acquire(next.fn[op],&next.lease[op]))) {
            if(!next.error)next.error=-38;break;
        }
    }
    if(!next.error && (next.fn[7]=ldrv_ptr(table,7*sizeof(uint64_t)))!=NULL)
        next.error=linuxdrv_callback_acquire(next.fn[7],&next.lease[7]);
    if(!next.error && !c->cleanup) {
        next.error=attach_cleanup(c,next.lease[0]);
        if(!next.error)new_owner=next.fn[0];
    }
    lock();
    if(!next.error) { if(new_owner)c->owner_site=new_owner;previous=p->ops[direction];p->ops[direction]=next;memset(&next,0,sizeof(next)); }
    else { p->ops[direction].error=next.error;rejections++;memset(&previous,0,sizeof(previous)); }
    c->references--;unlock();release_ops(&previous);release_ops(&next);
}
int linuxdrv_snd_card_register(void *object)
{
    struct alsa_card *c;struct alsa_pcm *p;struct linuxdrv_alsa_stream *s;
    const struct linuxdrv_alsa_backend *b;
    unsigned i;int error=0,rollback=0;
#ifdef _KERNEL
    printf("linuxdrv_alsa: card registration BEGIN\n");
#endif
    lock();c=find_card(object);
    if(!c || c->published || c->publishing || c->closing || c->references || !c->pcms) {
#ifdef _KERNEL
        const char *reason=!c ? "unknown card" : c->published ? "already published" :
            c->publishing ? "publication in progress" : c->closing ? "closing" :
            c->references ? "active references" : "no PCM devices";
#endif
        unlock();
#ifdef _KERNEL
        printf("linuxdrv_alsa: card registration refused: %s\n",reason);
#endif
        return -22;
    }
    if(!backend) {
        unlock();
#ifdef _KERNEL
        printf("linuxdrv_alsa: card registration has no native backend\n");
#endif
        return -38;
    }
    if(ldrv_ptr(c->object,A(SND_CARD_PRIVATE_FREE)) || unsupported_jack_cleanup(c)) {
        unsigned card_cleanup=ldrv_ptr(c->object,A(SND_CARD_PRIVATE_FREE))!=NULL;
        unlock();
#ifdef _KERNEL
        printf("linuxdrv_alsa: unsupported %s private cleanup\n",card_cleanup ? "card" : "jack");
#else
        (void)card_cleanup;
#endif
        return -38;
    }
    for(p=c->pcms;p && !error;p=p->next) for(s=p->streams;s && !error;s=s->next) {
        struct op_set *ops=&p->ops[s->direction];
        if(ops->error)error=ops->error;
        for(i=0;i<sizeof(required_ops)/sizeof(required_ops[0]);i++)
            if(!ops->fn[required_ops[i]] || !ops->lease[required_ops[i]])error=-38;
        s->nonatomic=*((uint8_t *)p->object+A(SND_PCM_NONATOMIC))!=0;
    }
    if(error) {
        unlock();
#ifdef _KERNEL
        printf("linuxdrv_alsa: card callback validation failed (%d)\n",error);
#endif
        return error;
    }
    b=backend;c->backend=b;c->publishing=1;c->references++;unlock();
    error=b->publish(object,c->pci_reference ? c->pci_reference : c->parent);
    if(error)rollback=b->unpublish(object);
    lock();c->publishing=0;c->references--;
    c->published=!error || rollback!=0;
    if(error)c->closing=1;
    if(!error) {
        for(struct linuxdrv_alsa_jack *j=c->jacks;j;j=j->next)
            *((uint8_t *)j->object+A(SND_JACK_REGISTERED))=1;
        c->references++;
    }
    unlock();
    /* Publish a final snapshot after every native cookie is installed: a
     * hardware report during attach must not be lost between snapshot/cookie. */
    if(!error) {
        for(struct linuxdrv_alsa_jack *j=c->jacks;j;j=j->next)b->jack_changed(j,j->cookie);
        lock();c->references--;unlock();
    }
    return error;
}
/* Quiesce native users before releasing code leases, but preserve card/private
 * bytes until foreign exit has had its normal opportunity to free them. */
static int quiesce_card(void *object,struct alsa_card **result)
{
    struct alsa_card *c;struct alsa_pcm *p;struct linuxdrv_alsa_stream *s;
    int error=0,published,was_closing;
    lock();c=find_card(object);
    if(!c) { unlock();return -22; }
    if(c->references || c->free_busy || c->publishing) {
#ifdef _KERNEL
        unsigned references=c->references;int busy=c->free_busy,publishing=c->publishing;
#endif
        unlock();
#ifdef _KERNEL
        printf("linuxdrv_alsa: quiesce busy references=%u free_busy=%d publishing=%d\n",references,busy,publishing);
#endif
        return -16;
    }
    if(ldrv_ptr(c->object,A(SND_CARD_PRIVATE_FREE)) || unsupported_jack_cleanup(c)) { unlock();return -38; }
    for(p=c->pcms;p;p=p->next) for(s=p->streams;s;s=s->next)
        if(s->running || (s->opened && !c->published && !c->closing))error=-16;
    if(error) {
        unlock();
#ifdef _KERNEL
        printf("linuxdrv_alsa: quiesce busy: running stream or unpublished open stream\n");
#endif
        return error;
    }
    c->free_busy=1;was_closing=c->closing;c->closing=1;published=c->published;unlock();
    if(published)error=c->backend->unpublish(object);
    if(error==LINUXDRV_ALSA_UNPUBLISH_BUSY) {
        lock();c->free_busy=0;c->closing=was_closing;unlock();return -16;
    }
    if(!error)for(p=c->pcms;p && !error;p=p->next)for(s=p->streams;s && !error;s=s->next)
        if(s->opened)error=linuxdrv_alsa_stream_close(s);
    lock();if(!error || !published)c->published=0;
    if(!error && c->references)error=-16;
    if(!error)for(p=c->pcms;p;p=p->next)for(s=p->streams;s;s=s->next)if(s->opened || s->running)error=-16;
    if(error) { c->free_busy=0;unlock();return error; }
    c->retired=1;unlock();
    for(p=c->pcms;p;p=p->next) { release_ops(&p->ops[0]);release_ops(&p->ops[1]); }
    if(c->pci_reference) { linuxdrv_pci_dev_put(c->pci_reference);c->pci_reference=NULL; }
    if(c->parent_reference) { linuxdrv_put_device(c->parent_reference);c->parent_reference=NULL; }
    *result=c;return 0;
}
static int prepare_pci_client(void *device)
{
    struct alsa_card *c;void *object;int error;
    for(;;) {
        lock();for(c=cards;c;c=c->next)
            if(!c->retired && c->pci_reference==device)break;
        object=c ? c->object : NULL;unlock();if(!object)return 0;
        error=quiesce_card(object,&c);if(error)return error;
        lock();c->free_busy=0;unlock();
    }
}
int linuxdrv_snd_card_free(void *object)
{
    struct alsa_card *c;struct linuxdrv_cleanup *cleanup;
    int error=quiesce_card(object,&c);
    if(error)return error;
    cleanup=c->cleanup;
    if(cleanup) { linuxdrv_cleanup_get(cleanup);linuxdrv_cleanup_run(cleanup);linuxdrv_cleanup_put(cleanup); }
    else destroy_card(c);
    return 0;
}
int linuxdrv_alsa_reset_runtime(void) { return linuxdrv_alsa_set_backend(NULL); }
unsigned linuxdrv_alsa_card_count(void)
{ struct alsa_card *c;unsigned n=0;lock();for(c=cards;c;c=c->next)n++;unlock();return n; }
unsigned linuxdrv_alsa_rejection_count(void)
{ unsigned n;lock();n=rejections;unlock();return n; }
size_t linuxdrv_alsa_card_stream_count(void *object)
{
    struct alsa_card *c;struct alsa_pcm *p;struct linuxdrv_alsa_stream *s;size_t n=0;
    lock();c=find_card(object);if(c)for(p=c->pcms;p;p=p->next)for(s=p->streams;s;s=s->next)n++;unlock();return n;
}
struct linuxdrv_alsa_stream *linuxdrv_alsa_card_stream(void *object,size_t index)
{
    struct alsa_card *c;struct alsa_pcm *p;struct linuxdrv_alsa_stream *s,*found=NULL;
    lock();c=find_card(object);
    if(c)for(p=c->pcms;p && !found;p=p->next)for(s=p->streams;s;s=s->next)if(index--==0) { found=s;break; }
    unlock();return found;
}
const char *linuxdrv_alsa_stream_name(struct linuxdrv_alsa_stream *s)
{ return (const char *)s->pcm->object+A(SND_PCM_ID); }
int linuxdrv_alsa_stream_direction(struct linuxdrv_alsa_stream *s) { return s->direction; }
void *linuxdrv_alsa_stream_linux_object(struct linuxdrv_alsa_stream *s) { return s->object; }
void linuxdrv_alsa_stream_set_cookie(struct linuxdrv_alsa_stream *s,void *cookie)
{
    unsigned long flags;
    if(operation_get(s,0,1))return;
    flags=data_lock(s);s->cookie=cookie;data_unlock(s,flags);operation_put(s,0);
}
static int sync_stop_stream(struct linuxdrv_alsa_stream *s)
{
    const void *fn=operation(s,7);int error=0;
    if(s->stop_operating && fn)error=(int)linuxdrv_call1(fn,(uintptr_t)s->object);
    if(!error)s->stop_operating=0;
    return error;
}
static int release_hw(struct linuxdrv_alsa_stream *s)
{
    int error=sync_stop_stream(s);
    if(error)return error;
    error=invoke1(s,4);
    if(!error) { s->hw_active=0;s->configured=0;set_fault(s,0);set_state(s,0); }
    return error;
}
static int stream_trigger_impl(struct linuxdrv_alsa_stream *,int);
static int stop_for_close(struct linuxdrv_alsa_stream *s)
{ unsigned long flags=data_lock(s);int error=stream_trigger_impl(s,0);data_unlock(s,flags);return error; }
static int stream_open_impl(struct linuxdrv_alsa_stream *s, struct linuxdrv_pcm_caps *caps)
{
    const uint8_t *hw;
    int error;
    if (!s || s->opened || !caps) return -22;
    ldrv_wp(s->object, A(SND_PCM_SUBSTREAM_PRIVATE_DATA), ldrv_ptr(s->pcm->object, A(SND_PCM_PRIVATE_DATA)));
    error = invoke1(s, 0);
    if (error) return error;
    s->opened = 1; set_state(s,0);
    hw = (const uint8_t *)s->runtime + A(SND_PCM_RUNTIME_HW);
    memset(caps, 0, sizeof(*caps));
    caps->formats = ldrv_u64(hw, A(SND_PCM_HARDWARE_FORMATS));
    caps->rate_min = ldrv_u32(hw, A(SND_PCM_HARDWARE_RATE_MIN)); caps->rate_max = ldrv_u32(hw, A(SND_PCM_HARDWARE_RATE_MAX));
    caps->channels_min = ldrv_u32(hw, A(SND_PCM_HARDWARE_CHANNELS_MIN)); caps->channels_max = ldrv_u32(hw, A(SND_PCM_HARDWARE_CHANNELS_MAX));
    caps->buffer_bytes_max = ldrv_u64(hw, A(SND_PCM_HARDWARE_BUFFER_BYTES_MAX));
    caps->period_bytes_min = ldrv_u64(hw, A(SND_PCM_HARDWARE_PERIOD_BYTES_MIN)); caps->period_bytes_max = ldrv_u64(hw, A(SND_PCM_HARDWARE_PERIOD_BYTES_MAX));
    return 0;
}

int linuxdrv_alsa_native_fragment(const struct linuxdrv_pcm_params *p,uint32_t *bytes,uint32_t *blocks)
{
    uint64_t frame,target,multiple,frames,total;
    if(!p || !bytes || !blocks || !p->rate || !p->channels || p->channels>64 ||
        !p->sample_bits || p->sample_bits>64 || p->sample_bits%8 ||
        !p->period_frames || !p->buffer_frames || p->buffer_frames%p->period_frames)return -22;
    frame=p->channels*(p->sample_bits/8);
    if(p->buffer_frames>UINT32_MAX/frame)return -22;
    total=p->buffer_frames*frame;
    /* Aim for ten milliseconds, with a bounded construction-time search. */
    target=p->rate/100;if(target>4096)target=4096;
    if(target<p->period_frames)target=p->period_frames;
    if(target>p->buffer_frames/2)target=p->buffer_frames/2;
    for(multiple=target/p->period_frames;multiple;multiple--) {
        frames=multiple*p->period_frames;
        if(frames*frame>=16 && !(p->buffer_frames%frames)) {
            *bytes=(uint32_t)(frames*frame);*blocks=(uint32_t)(total/(*bytes));return 0;
        }
    }
    return -22;
}

int linuxdrv_alsa_s24_copy(void *destination,const void *source,size_t bytes,int to_native)
{
    uint8_t *d=destination;const uint8_t *s=source;size_t i;uint32_t value;
    if(bytes%4 || (bytes && (!d || !s)) || (to_native!=0 && to_native!=1))return -22;
    for(i=0;i<bytes;i+=4) {
        value=(uint32_t)s[i]|((uint32_t)s[i+1]<<8)|((uint32_t)s[i+2]<<16)|((uint32_t)s[i+3]<<24);
        if(to_native)value<<=8;
        else value=(value>>8)|((value&0x80000000U) ? 0xff000000U : 0);
        d[i]=(uint8_t)value;d[i+1]=(uint8_t)(value>>8);
        d[i+2]=(uint8_t)(value>>16);d[i+3]=(uint8_t)(value>>24);
    }
    return 0;
}

/* Linux's architecture-neutral PCM hw_params UAPI: 3 masks, 5 reserved masks,
 * 12 intervals, 9 reserved intervals, then result fields. */
static void interval(uint8_t *hw, unsigned param, uint32_t value)
{
    size_t off = 260 + (param - 8) * 12;
    ldrv_w32(hw, off, value); ldrv_w32(hw, off + 4, value); ldrv_w32(hw, off + 8, 4);
}
static int stream_configure_impl(struct linuxdrv_alsa_stream *s, const struct linuxdrv_pcm_params *p)
{
    uint8_t hw[608];
    uint64_t bytes, period_bytes;
    const uint8_t *limits;
    const void *fn;
    int error;
    if (!s || !p || !s->opened || s->configured || s->hw_active || s->running ||
        p->format >= 64 || !p->rate || !p->channels || p->channels > 64 ||
        !p->sample_bits || p->sample_bits > 64 || p->sample_bits % 8 ||
        !p->period_frames || p->period_frames > p->buffer_frames ||
        p->buffer_frames > UINT32_MAX / 512U || p->buffer_frames % p->period_frames)
        return -22;
    limits = (const uint8_t *)s->runtime + A(SND_PCM_RUNTIME_HW);
    bytes = p->buffer_frames * p->channels * (p->sample_bits / 8);
    period_bytes = p->period_frames * p->channels * (p->sample_bits / 8);
    if (!(ldrv_u64(limits, A(SND_PCM_HARDWARE_FORMATS)) & (1ULL << p->format)) ||
        p->rate < ldrv_u32(limits, A(SND_PCM_HARDWARE_RATE_MIN)) || p->rate > ldrv_u32(limits, A(SND_PCM_HARDWARE_RATE_MAX)) ||
        p->channels < ldrv_u32(limits, A(SND_PCM_HARDWARE_CHANNELS_MIN)) || p->channels > ldrv_u32(limits, A(SND_PCM_HARDWARE_CHANNELS_MAX)) ||
        bytes > ldrv_u64(limits, A(SND_PCM_HARDWARE_BUFFER_BYTES_MAX)) || period_bytes < ldrv_u64(limits, A(SND_PCM_HARDWARE_PERIOD_BYTES_MIN)) ||
        period_bytes > ldrv_u64(limits, A(SND_PCM_HARDWARE_PERIOD_BYTES_MAX))) return -22;
    memset(hw, 0, sizeof(hw));
    ldrv_w32(hw, 4, 1U << 3); /* RW_INTERLEAVED */
    ldrv_w32(hw, 36 + (p->format / 32) * 4, 1U << (p->format % 32));
    ldrv_w32(hw, 68, 1); /* standard subformat */
    interval(hw, 8, p->sample_bits); interval(hw, 9, p->sample_bits * p->channels);
    interval(hw, 10, p->channels); interval(hw, 11, p->rate);
    interval(hw, 13, (uint32_t)p->period_frames); interval(hw, 14, (uint32_t)period_bytes);
    interval(hw, 15, (uint32_t)(p->buffer_frames / p->period_frames));
    interval(hw, 17, (uint32_t)p->buffer_frames); interval(hw, 18, (uint32_t)bytes);
    ldrv_w32(s->runtime, A(SND_PCM_RUNTIME_FORMAT), p->format);
    ldrv_w32(s->runtime, A(SND_PCM_RUNTIME_RATE), p->rate);
    ldrv_w32(s->runtime, A(SND_PCM_RUNTIME_CHANNELS), p->channels);
    ldrv_w64(s->runtime, A(SND_PCM_RUNTIME_BUFFER_SIZE), p->buffer_frames);
    ldrv_w64(s->runtime, A(SND_PCM_RUNTIME_PERIOD_SIZE), p->period_frames);
    ldrv_w32(s->runtime, A(SND_PCM_RUNTIME_FRAME_BITS), p->sample_bits * p->channels);
    ldrv_w32(s->runtime, A(SND_PCM_RUNTIME_SAMPLE_BITS), p->sample_bits);
    fn = operation(s, 3);
    s->hw_active=1;
    error = fn ? (int)linuxdrv_call2(fn, (uintptr_t)s->object, (uintptr_t)hw) : -38;
    if (error) { (void)release_hw(s);return error; }
    if (!ldrv_ptr(s->runtime, A(SND_PCM_RUNTIME_DMA_AREA)) ||
        ldrv_u64(s->runtime, A(SND_PCM_RUNTIME_DMA_BYTES)) < bytes) {
        (void)release_hw(s);
        return -22;
    }
    set_state(s,1);
    error = invoke1(s, 5);
    if (error) { (void)release_hw(s); return error; }
    s->params = *p; s->configured = 1;
    {
        uint64_t boundary=p->buffer_frames;
        while(boundary<=((uint64_t)INT64_MAX-p->buffer_frames)/2) boundary*=2;
        ldrv_w64(s->runtime,A(SND_PCM_RUNTIME_BOUNDARY),boundary);
        ldrv_w32(s->runtime,A(SND_PCM_RUNTIME_ACCESS),3);
        ldrv_w32(s->runtime,A(SND_PCM_RUNTIME_PERIODS),(uint32_t)(p->buffer_frames/p->period_frames));
        ldrv_w64(s->control,A(SND_PCM_CONTROL_AVAIL_MIN),p->period_frames);
        ldrv_w64(s->control,A(SND_PCM_CONTROL_APPL_PTR),0);
        ldrv_w64(s->status,A(SND_PCM_STATUS_HW_PTR),0);
        s->last_position=0; s->hw_total=0;
        lock();s->period_position=0;unlock();
        set_state(s,2); /* PREPARED */
    }
    return 0;
}
static int stream_trigger_impl(struct linuxdrv_alsa_stream *s, int start)
{
    int error;
    const void *fn;
    if (!s || !s->configured || !!start == !!s->running) return -22;
    if(start && get_fault(s))return get_fault(s)==LINUXDRV_ALSA_FAULT_SUSPEND ? -86 : -32;
    fn = operation(s, 6);
    error = fn ? (int)linuxdrv_call2(fn, (uintptr_t)s->object, start ? A(PCM_TRIGGER_START) : A(PCM_TRIGGER_STOP)) : -38;
    if (!error) { s->running = !!start;if(!start)s->stop_operating=1;set_state(s,start ? 3 : 2); }
    return error;
}
static int stream_close_impl(struct linuxdrv_alsa_stream *s)
{
    int error;
    if (!s || !s->opened) return -22;
    if(ldrv_ptr(s->runtime,A(SND_PCM_RUNTIME_PRIVATE_FREE)))return -38;
    if (s->running && (error = stop_for_close(s)) != 0) return error;
    if (s->hw_active && (error = release_hw(s)) != 0) return error;
    s->configured = 0;
    error = invoke1(s, 1);
    if (!error) { s->opened = 0; set_state(s,0); }
    return error;
}
static int stream_buffer_impl(struct linuxdrv_alsa_stream *s, void **address, uint64_t *physical, size_t *bytes)
{
    if (!s || !s->configured || !address || !physical || !bytes) return -22;
    *address = ldrv_ptr(s->runtime, A(SND_PCM_RUNTIME_DMA_AREA));
    *physical = ldrv_u64(s->runtime, A(SND_PCM_RUNTIME_DMA_ADDR));
    *bytes = (size_t)(s->params.buffer_frames * s->params.channels * (s->params.sample_bits / 8));
    return 0;
}
static int stream_position_impl(struct linuxdrv_alsa_stream *s, uint64_t *frames)
{
    const void *fn;
    if (!s || !s->configured || !frames) return -22;
    fn = operation(s, 8);
    if (!fn) return -38;
    *frames = linuxdrv_call1(fn, (uintptr_t)s->object);
    return *frames < s->params.buffer_frames ? 0 : -5;
}
static int stream_commit_impl(struct linuxdrv_alsa_stream *s, uint64_t frames)
{
    if (!s || !s->configured || frames >= ldrv_u64(s->runtime,A(SND_PCM_RUNTIME_BOUNDARY))) return -22;
    ldrv_w64(s->control, A(SND_PCM_CONTROL_APPL_PTR), frames);
    return 0;
}
int linuxdrv_alsa_stream_open(struct linuxdrv_alsa_stream *s,struct linuxdrv_pcm_caps *caps)
{ int e=operation_get(s,1,0);if(e)return e;e=stream_open_impl(s,caps);operation_put(s,1);return e; }
int linuxdrv_alsa_stream_configure(struct linuxdrv_alsa_stream *s,const struct linuxdrv_pcm_params *params)
{ int e=operation_get(s,1,0);if(e)return e;e=stream_configure_impl(s,params);operation_put(s,1);return e; }
int linuxdrv_alsa_stream_trigger(struct linuxdrv_alsa_stream *s,int start)
{
    unsigned long flags;int e=operation_get(s,1,!start);
    if(e)return e;
    flags=data_lock(s);e=stream_trigger_impl(s,start);data_unlock(s,flags);operation_put(s,1);return e;
}
int linuxdrv_alsa_stream_prepare(struct linuxdrv_alsa_stream *s)
{
    unsigned long flags;int need,e=operation_get(s,1,0);
    if(e)return e;
    flags=data_lock(s);need=get_fault(s)!=0 || s->stop_operating;
    if(!s->configured || s->running)e=-22;
    data_unlock(s,flags);
    /* Linux prepares outside the stream spin lock: sync_stop/prepare may
     * sleep, and T2 prepare flushes its asynchronous I/O work. */
    if(!e && need) {
        e=sync_stop_stream(s);if(!e)e=invoke1(s,5);
        if(!e) {
            flags=data_lock(s);set_fault(s,0);s->last_position=s->hw_total=0;
            lock();s->period_position=0;unlock();
            ldrv_w64(s->status,A(SND_PCM_STATUS_HW_PTR),0);
            ldrv_w64(s->control,A(SND_PCM_CONTROL_APPL_PTR),0);set_state(s,2);
            data_unlock(s,flags);
        }
    }
    operation_put(s,1);return e;
}
int linuxdrv_alsa_stream_close(struct linuxdrv_alsa_stream *s)
{ int e=operation_get(s,1,1);if(e)return e;e=stream_close_impl(s);operation_put(s,1);return e; }
int linuxdrv_alsa_stream_buffer(struct linuxdrv_alsa_stream *s,void **address,uint64_t *dma,size_t *bytes)
{ int e=operation_get(s,0,0);if(e)return e;e=stream_buffer_impl(s,address,dma,bytes);operation_put(s,0);return e; }
int linuxdrv_alsa_stream_position(struct linuxdrv_alsa_stream *s,uint64_t *frames)
{
    unsigned long flags;int e=operation_get(s,0,0);if(e)return e;
    flags=data_lock(s);e=stream_position_impl(s,frames);data_unlock(s,flags);operation_put(s,0);return e;
}
int linuxdrv_alsa_stream_commit(struct linuxdrv_alsa_stream *s,uint64_t frames)
{
    unsigned long flags;int e=operation_get(s,0,0);if(e)return e;
    flags=data_lock(s);e=stream_commit_impl(s,frames);data_unlock(s,flags);operation_put(s,0);return e;
}
int linuxdrv_alsa_stream_period_position(struct linuxdrv_alsa_stream *s,uint64_t *frames)
{
    int error=0;
    if(!frames)return -22;
    lock();s=find_stream(s,1);
    if(!s || s->pcm->card->retired)error=-19;else *frames=s->period_position;
    unlock();return error;
}
/* Caller owns data_lock, with either an operation or foreign-lock reference.
 * Like Linux's stop action, XRUN stops and changes state unconditionally even
 * when a driver's trigger reports an error; record that failure explicitly. */
static unsigned period_update(struct linuxdrv_alsa_stream *s,int changed_only)
{
    uint64_t position,delta,boundary;
    const void *fn;
    if(!s->running || !s->configured || !s->pcm->card->backend)return 0;
    fn=operation(s,8);if(!fn)return 0;
    position=linuxdrv_call1(fn,(uintptr_t)s->object);
    if(position==UINT64_MAX) {
        fn=operation(s,6);
        if(fn && (int)linuxdrv_call2(fn,(uintptr_t)s->object,A(PCM_TRIGGER_STOP))) {
            lock();rejections++;unlock();
        }
        s->running=0;s->stop_operating=1;set_fault(s,LINUXDRV_ALSA_FAULT_XRUN);set_state(s,4);
        return LINUXDRV_ALSA_FAULT_XRUN;
    }
    if(position>=s->params.buffer_frames) { lock();rejections++;unlock();return 0; }
    delta=(position+s->params.buffer_frames-s->last_position)%s->params.buffer_frames;
    if(changed_only && !delta)return 0;
    boundary=ldrv_u64(s->runtime,A(SND_PCM_RUNTIME_BOUNDARY));
    lock();s->period_position=position;unlock();
    s->last_position=position;s->hw_total=(s->hw_total+delta)%boundary;
    ldrv_w64(s->status,A(SND_PCM_STATUS_HW_PTR),s->hw_total);
    return 4; /* Progress is separate from the backend fault bitmask. */
}
int linuxdrv_alsa_stream_refresh(struct linuxdrv_alsa_stream *s)
{
    const struct linuxdrv_alsa_backend *b;void *cookie;
    unsigned long flags;unsigned notify;int error;
    error=operation_get(s,0,0);if(error)return error;
    flags=data_lock(s);b=s->pcm->card->backend;
    notify=period_update(s,1);cookie=s->cookie;
    /* The native callback can reenter PCM operations. Keep the operation's
     * lifetime reference across dropping both PCM locks. */
    data_unlock(s,flags);operation_end_keep_reference(s,0);
    if(notify==4)b->period_elapsed(s,cookie);
    else if(notify)b->stream_fault(s,cookie,notify);
    linuxdrv_alsa_stream_release(s);return 0;
}
void linuxdrv_snd_pcm_period_elapsed_locked(void *object)
{
    struct linuxdrv_alsa_stream *s;unsigned event;
    lock();s=find_stream(object,0);
    if(!s || s->foreign_lock_owner!=thread_token() || !s->lock_users) {
        rejections++;unlock();return;
    }
    if(s->pcm->card->closing || s->pcm->card->retired || s->control_busy) { unlock();return; }
    unlock();event=period_update(s,0);
    /* Coalesce notifications inside one lock span. Each sample still updates
     * the Linux hw_ptr; native consumers receive the final coherent position. */
    if(event==4)s->pending_period=1;else s->pending_fault|=event;
}
void linuxdrv_snd_pcm_period_elapsed(void *object)
{
    struct linuxdrv_alsa_stream *s;
    const struct linuxdrv_alsa_backend *b;
    void *cookie;unsigned long flags;unsigned notify=0;
    lock();s=find_stream(object,0);
    if(!s || s->pcm->card->closing || s->pcm->card->retired || s->control_busy) { unlock();return; }
    if(s->foreign_lock_owner==thread_token()) { rejections++;unlock();return; }
    s->references++;s->pcm->card->references++;unlock();
    if(operation_get(s,0,0)) { linuxdrv_alsa_stream_release(s);return; }
    flags=data_lock(s);b=s->pcm->card->backend;
    notify=period_update(s,0);
    cookie=s->cookie;data_unlock(s,flags);operation_put(s,0);
    /* Retain the cookie across native callbacks, which can reenter pointer or
     * stop. Both PCM locks have been released before invoking sound(4). */
    if(notify==4)b->period_elapsed(s,cookie);
    else if(notify)b->stream_fault(s,cookie,notify);
    linuxdrv_alsa_stream_release(s);
}
int linuxdrv_snd_pcm_suspend_all(void *object)
{
    struct alsa_pcm *p;struct alsa_card *c;struct linuxdrv_alsa_stream *s;
    struct linuxdrv_alsa_stream *list[PCM_MAX_SUBSTREAMS*2];size_t n=0,i;
    int error=0;
    if(!object)return 0;
#ifdef _KERNEL
    if(curthread->td_critnest || curthread->td_intr_nesting_level)return -11;
#if defined(__amd64__)
    if(!(read_rflags()&0x200))return -11;
#endif
#endif
    lock();p=find_pcm(object);c=p ? p->card : NULL;
    if(!c || c->closing || c->retired) { unlock();return -19; }
    for(s=p->streams;s;s=s->next) {
        if(s->foreign_lock_owner==thread_token()) { unlock();return -16; }
        REQUIRE(n<PCM_MAX_SUBSTREAMS*2);list[n++]=s;
    }
    c->references++;unlock();
    for(i=0;i<n;i++) {
        const struct linuxdrv_alsa_backend *b;void *cookie;
        unsigned long flags;unsigned state;int notify=0;
        s=list[i];error=operation_get(s,1,0);if(error)break;
        flags=data_lock(s);state=ldrv_u32(s->runtime,A(SND_PCM_RUNTIME_STATE));
        b=c->backend;cookie=s->cookie;
        if(s->opened && s->configured && state!=7) {
            if(s->running) {
                const void *fn=operation(s,6);
                /* Linux suspends unconditionally; T2 quiesces I/O before
                 * this call and its trigger may reject SUSPEND itself. */
                if(fn)(void)linuxdrv_call2(fn,(uintptr_t)s->object,A(PCM_TRIGGER_SUSPEND));
                s->stop_operating=1;
            }
            ldrv_w32(s->runtime,A(SND_PCM_RUNTIME_SUSPENDED_STATE),state);
            ldrv_w32(s->status,A(SND_PCM_STATUS_SUSPENDED_STATE),state);
            s->running=0;set_fault(s,LINUXDRV_ALSA_FAULT_SUSPEND);set_state(s,7);notify=1;
        }
        data_unlock(s,flags);operation_end_keep_reference(s,1);
        if(notify && b)b->stream_fault(s,cookie,LINUXDRV_ALSA_FAULT_SUSPEND);
        linuxdrv_alsa_stream_release(s);
    }
    if(!error)for(i=0;i<n;i++) {
        s=list[i];error=operation_get(s,1,0);if(error)break;
        error=sync_stop_stream(s);operation_put(s,1);if(error)break;
    }
    lock();c->references--;unlock();return error;
}
uint32_t linuxdrv_snd_pcm_rate_to_rate_bit(uint32_t rate)
{
    static const uint32_t rates[]={5512,8000,11025,16000,22050,32000,44100,48000,64000,88200,96000,176400,192000,352800,384000};
    size_t i;for(i=0;i<sizeof(rates)/sizeof(rates[0]);i++)if(rates[i]==rate)return 1U<<i;return 1U<<31;
}
static void clear_closing(void *arg)
{
    struct closing_range *r=arg,**link;
    lock();for(link=&closing_ranges;*link!=r;link=&(*link)->next) {} *link=r->next;unlock();
    linuxdrv_cleanup_put(r->cleanup);ldrv_free(r);
}
static int close_admission(const struct linuxdrv_loaded_module *module)
{
    struct closing_range *r,*old;struct linuxdrv_callback_ref *lease;int error;
    lock();for(r=closing_ranges;r;r=r->next)if(r->module==module)break;unlock();if(r)return 0;
    r=ldrv_zalloc(sizeof(*r));if(!r)return -12;r->module=module;
    error=linuxdrv_callback_acquire(module->exec_base,&lease);
    if(error) { ldrv_free(r);return error; }
    error=linuxdrv_callback_add_cleanup(lease,clear_closing,r,&r->cleanup);
    if(error) { linuxdrv_callback_release(lease);ldrv_free(r);return error; }
    lock();for(old=closing_ranges;old;old=old->next)if(old->module==module)break;
    if(!old) { r->next=closing_ranges;closing_ranges=r; }unlock();
    if(old)linuxdrv_cleanup_run(r->cleanup);
    linuxdrv_callback_release(lease);return 0;
}
static int belongs(struct alsa_card *c,const struct linuxdrv_loaded_module *module)
{
    struct alsa_pcm *p;unsigned d,i;
    if(in_range(c->owner_site,module->arena_base,module->arena_size))return 1;
    for(p=c->pcms;p;p=p->next)for(d=0;d<2;d++)for(i=0;i<9;i++)
        if(in_range(p->ops[d].fn[i],module->exec_base,module->exec_size))return 1;
    return 0;
}
static int prepare_unload(const struct linuxdrv_loaded_module *module)
{
    struct alsa_card *c;void *object;int error;
    if(module->e_machine!=linuxdrv_host_elf_machine() || !module->exec_size)return 0;
    error=close_admission(module);if(error)return error;
    /* PCI removal owns the driver's card/private teardown order. Calling it
     * first avoids freeing card bytes that foreign remove still needs. */
    error=linuxdrv_pci_provider_get()->prepare_unload(module);if(error)return error;
    for(;;) {
        struct linuxdrv_callback_ref *lease=NULL;
        lock();for(c=cards;c;c=c->next)if(!c->retired && belongs(c,module))break;
        object=c ? c->object : NULL;
        if(c && c->references) { unlock();return -16; }
        if(c)c->references++;
        unlock();if(!object)return 0;
        error=linuxdrv_callback_acquire(module->exec_base,&lease);
        if(!error)error=attach_cleanup(c,lease);
        linuxdrv_callback_release(lease);
        lock();c->references--;unlock();if(error)return error;
        error=quiesce_card(object,&c);if(error)return error;
        lock();c->free_busy=0;unlock();
    }
}
static int alsa_unsupported(void *a,void *b) { (void)a;(void)b;return -38; }
#define ALSA_FN(n,f) {#n,(uintptr_t)(const void *)&f,LDRV_ABI_CRC_##n,1,0,0,LINUXDRV_EM_X86_64}
static const struct linuxdrv_symbol symbols[]={
    ALSA_FN(snd_card_new,linuxdrv_snd_card_new),ALSA_FN(snd_card_register,linuxdrv_snd_card_register),
    ALSA_FN(snd_jack_new,linuxdrv_snd_jack_new),ALSA_FN(snd_jack_report,linuxdrv_snd_jack_report),
    ALSA_FN(snd_card_free,linuxdrv_snd_card_free),ALSA_FN(snd_pcm_new,linuxdrv_snd_pcm_new),
    ALSA_FN(snd_pcm_set_ops,linuxdrv_snd_pcm_set_ops),ALSA_FN(snd_pcm_period_elapsed,linuxdrv_snd_pcm_period_elapsed),
    ALSA_FN(snd_pcm_period_elapsed_under_stream_lock,linuxdrv_snd_pcm_period_elapsed_locked),
    ALSA_FN(snd_pcm_suspend_all,linuxdrv_snd_pcm_suspend_all),
    ALSA_FN(_snd_pcm_stream_lock_irqsave,linuxdrv_snd_pcm_stream_lock_irqsave),
    ALSA_FN(snd_pcm_stream_unlock_irqrestore,linuxdrv_snd_pcm_stream_unlock_irqrestore),
    ALSA_FN(snd_pcm_rate_to_rate_bit,linuxdrv_snd_pcm_rate_to_rate_bit),
    ALSA_FN(snd_pcm_lib_ioctl,alsa_unsupported),ALSA_FN(snd_pcm_lib_mmap_iomem,alsa_unsupported),
};
static struct linuxdrv_kbi_provider provider={
    .name="linuxdrv_alsa",.syms=symbols,.sym_count=sizeof(symbols)/sizeof(symbols[0]),
    .required_machine=LINUXDRV_EM_X86_64,.prepare_unload=prepare_unload,
};
struct linuxdrv_kbi_provider *linuxdrv_alsa_provider_get(void) { return &provider; }
int linuxdrv_alsa_register_kbi(struct linuxdrv_loader_ctx *ctx) { return linuxdrv_loader_register_provider(ctx,&provider); }
