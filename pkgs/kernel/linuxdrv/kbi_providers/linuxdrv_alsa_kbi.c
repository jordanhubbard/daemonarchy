/*- SPDX-License-Identifier: BSD-2-Clause
 * ALSA card/PCM lifecycle and callback adapter. Linux byte layouts are isolated
 * from the native sound backend. No ALSA operation is advertised as successful
 * unless the corresponding state change or backend operation completed.
 */
#include "../include/linuxdrv_alsa.h"
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_ALSA
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"

#ifdef _KERNEL
MALLOC_DEFINE(M_LINUXDRV_ALSA, "linuxdrv_alsa", "Linux binary ALSA objects");
#endif

#define A(n) LDRV_ABI_##n
#define PCM_MAX_SUBSTREAMS 32

struct alsa_card;
struct alsa_pcm;
struct linuxdrv_alsa_stream {
    struct alsa_pcm *pcm;
    void *object, *runtime, *control, *status, *cookie;
    int direction, opened, configured, running;
    struct linuxdrv_pcm_params params;
    struct linuxdrv_alsa_stream *next;
};
struct alsa_pcm {
    struct alsa_card *card;
    void *object;
    const void *ops[2];
    struct linuxdrv_alsa_stream *streams;
    struct alsa_pcm *next;
};
struct alsa_card {
    void *object, *parent;
    int published;
    struct alsa_pcm *pcms;
    struct alsa_card *next;
};
static struct alsa_card *cards;
static const struct linuxdrv_alsa_backend *backend;

/* Control operations are serialized by the owning device's attach/PCM locks.
 * A backend must quiesce period callbacks before it returns from unpublish. */
static struct alsa_card *
find_card(void *object)
{
    struct alsa_card *c;
    for (c = cards; c; c = c->next)
        if (c->object == object) return c;
    return NULL;
}
static struct alsa_pcm *
find_pcm(void *object)
{
    struct alsa_card *c;
    struct alsa_pcm *p;
    for (c = cards; c; c = c->next)
        for (p = c->pcms; p; p = p->next)
            if (p->object == object) return p;
    return NULL;
}
static struct linuxdrv_alsa_stream *
find_stream(void *object)
{
    struct alsa_card *c;
    struct alsa_pcm *p;
    struct linuxdrv_alsa_stream *s;
    for (c = cards; c; c = c->next)
        for (p = c->pcms; p; p = p->next)
            for (s = p->streams; s; s = s->next)
                if (s->object == object) return s;
    return NULL;
}
static const void *
operation(struct linuxdrv_alsa_stream *s, size_t index)
{
    const void *ops = s->pcm->ops[s->direction];
    return ops ? ldrv_ptr(ops, index * sizeof(uint64_t)) : NULL;
}
static int
invoke1(struct linuxdrv_alsa_stream *s, size_t op)
{
    const void *fn = operation(s, op);
    return fn ? (int)linuxdrv_call1(fn, (uintptr_t)s->object) : -38;
}

int
linuxdrv_alsa_set_backend(const struct linuxdrv_alsa_backend *b)
{
    if (cards) return -16;
    if (b && (!b->publish || !b->unpublish || !b->period_elapsed)) return -22;
    backend = b;
    return 0;
}

int
linuxdrv_snd_card_new(void *parent, int index, const char *id, void *owner,
    int extra_bytes, void **out)
{
    struct alsa_card *c;
    (void)owner;
    if (!out || extra_bytes < 0 || extra_bytes > 1048576 || index < -1) return -22;
    *out = NULL;
    c = ldrv_zalloc(sizeof(*c));
    if (!c) return -12;
    c->object = ldrv_zalloc(A(SND_CARD_SIZE) + (size_t)extra_bytes);
    if (!c->object) { ldrv_free(c); return -12; }
    c->parent = parent;
    ldrv_w32(c->object, A(SND_CARD_INDEX), (uint32_t)index);
    if (id) {
        size_t n = strlen(id);
        if (n > 15) n = 15;
        memcpy((uint8_t *)c->object + A(SND_CARD_ID), id, n);
    }
    if (extra_bytes)
        ldrv_wp(c->object, A(SND_CARD_PRIVATE_DATA), (uint8_t *)c->object + A(SND_CARD_SIZE));
    c->next = cards;
    cards = c;
    *out = c->object;
    return 0;
}

static void
free_streams(struct linuxdrv_alsa_stream *s)
{
    while (s) {
        struct linuxdrv_alsa_stream *next = s->next;
        ldrv_free(s->control); ldrv_free(s->status);
        ldrv_free(s->runtime); ldrv_free(s->object); ldrv_free(s);
        s = next;
    }
}

int
linuxdrv_snd_pcm_new(void *object, const char *id, int device,
    int playback, int capture, void **out)
{
    struct alsa_card *c = find_card(object);
    struct alsa_pcm *p;
    int direction, i;
    if (!out) return -22;
    *out = NULL;
    if (!c || c->published || device < 0 || playback < 0 || capture < 0 ||
        playback > PCM_MAX_SUBSTREAMS || capture > PCM_MAX_SUBSTREAMS || playback + capture == 0)
        return -22;
    p = ldrv_zalloc(sizeof(*p));
    if (!p) return -12;
    p->object = ldrv_zalloc(A(SND_PCM_SIZE));
    if (!p->object) { ldrv_free(p); return -12; }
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
    p->next = c->pcms; c->pcms = p;
    *out = p->object;
    return 0;
nomem:
    free_streams(p->streams); ldrv_free(p->object); ldrv_free(p);
    return -12;
}

void
linuxdrv_snd_pcm_set_ops(void *object, int dir, const void *ops)
{
    struct alsa_pcm *p = find_pcm(object);
    if (p && !p->card->published && dir >= 0 && dir < 2) p->ops[dir] = ops;
}

int
linuxdrv_snd_card_register(void *object)
{
    struct alsa_card *c = find_card(object);
    struct alsa_pcm *p;
    struct linuxdrv_alsa_stream *s;
    int error;
    if (!c || c->published || !c->pcms) return -22;
    if (!backend) return -38;
    for (p = c->pcms; p; p = p->next)
        for (s = p->streams; s; s = s->next)
            if (!operation(s, 0) || !operation(s, 1) || !operation(s, 3) ||
                !operation(s, 4) || !operation(s, 5) || !operation(s, 6) || !operation(s, 8))
                return -38;
    error = backend->publish(object, c->parent);
    if (error) return error;
    c->published = 1;
    return 0;
}

int
linuxdrv_snd_card_free(void *object)
{
    struct alsa_card *c = find_card(object), **link;
    struct alsa_pcm *p;
    if (!c) return -22;
    for (p = c->pcms; p; p = p->next) {
        struct linuxdrv_alsa_stream *s;
        for (s = p->streams; s; s = s->next)
            if (s->running || (s->opened && !c->published)) return -16;
    }
    if (c->published) {
        int error = backend->unpublish(object);
        if (error) return error;
        c->published = 0;
        for (p = c->pcms; p; p = p->next) {
            struct linuxdrv_alsa_stream *s;
            for (s = p->streams; s; s = s->next)
                if (s->opened) return -16;
        }
    }
    for (link = &cards; *link != c; link = &(*link)->next) {}
    *link = c->next;
    while ((p = c->pcms) != NULL) {
        c->pcms = p->next;
        free_streams(p->streams); ldrv_free(p->object); ldrv_free(p);
    }
    ldrv_free(c->object); ldrv_free(c);
    return 0;
}

int linuxdrv_alsa_reset_runtime(void)
{
    if (cards) return -16;
    backend = NULL;
    return 0;
}
size_t linuxdrv_alsa_card_stream_count(void *object)
{
    struct alsa_card *c = find_card(object);
    struct alsa_pcm *p;
    struct linuxdrv_alsa_stream *s;
    size_t count = 0;
    if (c) for (p = c->pcms; p; p = p->next) for (s = p->streams; s; s = s->next) count++;
    return count;
}
struct linuxdrv_alsa_stream *linuxdrv_alsa_card_stream(void *object, size_t index)
{
    struct alsa_card *c = find_card(object);
    struct alsa_pcm *p;
    struct linuxdrv_alsa_stream *s;
    if (c) for (p = c->pcms; p; p = p->next) for (s = p->streams; s; s = s->next)
        if (index-- == 0) return s;
    return NULL;
}
const char *linuxdrv_alsa_stream_name(struct linuxdrv_alsa_stream *s)
{ return (const char *)s->pcm->object + A(SND_PCM_ID); }
int linuxdrv_alsa_stream_direction(struct linuxdrv_alsa_stream *s) { return s->direction; }
void *linuxdrv_alsa_stream_linux_object(struct linuxdrv_alsa_stream *s) { return s->object; }
void linuxdrv_alsa_stream_set_cookie(struct linuxdrv_alsa_stream *s, void *cookie) { s->cookie = cookie; }

int linuxdrv_alsa_stream_open(struct linuxdrv_alsa_stream *s, struct linuxdrv_pcm_caps *caps)
{
    const uint8_t *hw;
    int error;
    if (!s || s->opened || !caps) return -22;
    ldrv_wp(s->object, A(SND_PCM_SUBSTREAM_PRIVATE_DATA), ldrv_ptr(s->pcm->object, A(SND_PCM_PRIVATE_DATA)));
    error = invoke1(s, 0);
    if (error) return error;
    s->opened = 1;
    hw = (const uint8_t *)s->runtime + A(SND_PCM_RUNTIME_HW);
    memset(caps, 0, sizeof(*caps));
    caps->formats = ldrv_u64(hw, 8);
    caps->rate_min = ldrv_u32(hw, 20); caps->rate_max = ldrv_u32(hw, 24);
    caps->channels_min = ldrv_u32(hw, 28); caps->channels_max = ldrv_u32(hw, 32);
    caps->buffer_bytes_max = ldrv_u64(hw, 40);
    caps->period_bytes_min = ldrv_u64(hw, 48); caps->period_bytes_max = ldrv_u64(hw, 56);
    return 0;
}

/* Linux's architecture-neutral PCM hw_params UAPI: 3 masks, 5 reserved masks,
 * 12 intervals, 9 reserved intervals, then result fields. */
static void interval(uint8_t *hw, unsigned param, uint32_t value)
{
    size_t off = 260 + (param - 8) * 12;
    ldrv_w32(hw, off, value); ldrv_w32(hw, off + 4, value); ldrv_w32(hw, off + 8, 4);
}
int linuxdrv_alsa_stream_configure(struct linuxdrv_alsa_stream *s, const struct linuxdrv_pcm_params *p)
{
    uint8_t hw[608];
    uint64_t bytes, period_bytes;
    const uint8_t *limits;
    const void *fn;
    int error;
    if (!s || !p || !s->opened || s->configured || s->running ||
        p->format >= 64 || !p->rate || !p->channels || p->channels > 64 ||
        !p->sample_bits || p->sample_bits > 64 || p->sample_bits % 8 ||
        !p->period_frames || p->period_frames > p->buffer_frames ||
        p->buffer_frames > UINT32_MAX / 512U || p->buffer_frames % p->period_frames)
        return -22;
    limits = (const uint8_t *)s->runtime + A(SND_PCM_RUNTIME_HW);
    bytes = p->buffer_frames * p->channels * (p->sample_bits / 8);
    period_bytes = p->period_frames * p->channels * (p->sample_bits / 8);
    if (!(ldrv_u64(limits, 8) & (1ULL << p->format)) ||
        p->rate < ldrv_u32(limits, 20) || p->rate > ldrv_u32(limits, 24) ||
        p->channels < ldrv_u32(limits, 28) || p->channels > ldrv_u32(limits, 32) ||
        bytes > ldrv_u64(limits, 40) || period_bytes < ldrv_u64(limits, 48) ||
        period_bytes > ldrv_u64(limits, 56)) return -22;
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
    error = fn ? (int)linuxdrv_call2(fn, (uintptr_t)s->object, (uintptr_t)hw) : -38;
    if (error) return error;
    if (!ldrv_ptr(s->runtime, A(SND_PCM_RUNTIME_DMA_AREA)) ||
        ldrv_u64(s->runtime, A(SND_PCM_RUNTIME_DMA_BYTES)) < bytes) {
        (void)invoke1(s, 4);
        return -22;
    }
    error = invoke1(s, 5);
    if (error) { (void)invoke1(s, 4); return error; }
    s->params = *p; s->configured = 1;
    return 0;
}
int linuxdrv_alsa_stream_trigger(struct linuxdrv_alsa_stream *s, int start)
{
    int error;
    const void *fn;
    if (!s || !s->configured || !!start == !!s->running) return -22;
    fn = operation(s, 6);
    error = fn ? (int)linuxdrv_call2(fn, (uintptr_t)s->object, start ? 0 : 1) : -38;
    if (!error) s->running = !!start;
    return error;
}
int linuxdrv_alsa_stream_close(struct linuxdrv_alsa_stream *s)
{
    int error;
    if (!s || !s->opened) return -22;
    if (s->running && (error = linuxdrv_alsa_stream_trigger(s, 0)) != 0) return error;
    if (s->configured && (error = invoke1(s, 4)) != 0) return error;
    s->configured = 0;
    error = invoke1(s, 1);
    if (!error) s->opened = 0;
    return error;
}
int linuxdrv_alsa_stream_buffer(struct linuxdrv_alsa_stream *s, void **address, uint64_t *physical, size_t *bytes)
{
    if (!s || !s->configured || !address || !physical || !bytes) return -22;
    *address = ldrv_ptr(s->runtime, A(SND_PCM_RUNTIME_DMA_AREA));
    *physical = ldrv_u64(s->runtime, A(SND_PCM_RUNTIME_DMA_ADDR));
    *bytes = (size_t)(s->params.buffer_frames * s->params.channels * (s->params.sample_bits / 8));
    return 0;
}
int linuxdrv_alsa_stream_position(struct linuxdrv_alsa_stream *s, uint64_t *frames)
{
    const void *fn;
    if (!s || !s->configured || !frames) return -22;
    fn = operation(s, 8);
    if (!fn) return -38;
    *frames = linuxdrv_call1(fn, (uintptr_t)s->object);
    return *frames < s->params.buffer_frames ? 0 : -5;
}
int linuxdrv_alsa_stream_commit(struct linuxdrv_alsa_stream *s, uint64_t frames)
{
    if (!s || !s->configured || frames > s->params.buffer_frames) return -22;
    ldrv_w64(s->control, 0, frames);
    return 0;
}
void linuxdrv_snd_pcm_period_elapsed(void *object)
{
    struct linuxdrv_alsa_stream *s = find_stream(object);
    if (s && s->running && backend) backend->period_elapsed(s, s->cookie);
}
uint32_t linuxdrv_snd_pcm_rate_to_rate_bit(uint32_t rate)
{
    static const uint32_t rates[] = {5512,8000,11025,16000,22050,32000,44100,48000,64000,88200,96000,176400,192000,352800,384000};
    size_t i;
    for (i = 0; i < sizeof(rates)/sizeof(rates[0]); i++) if (rates[i] == rate) return 1U << i;
    return 1U << 31; /* SNDRV_PCM_RATE_KNOT */
}
static int alsa_unsupported(void *a, void *b) { (void)a; (void)b; return -38; }
#define ALSA_FN(n,f) {#n,(uintptr_t)(const void *)&f,LDRV_ABI_CRC_##n,1,0,0, 0U }
static const struct linuxdrv_symbol symbols[] = {
    ALSA_FN(snd_card_new,linuxdrv_snd_card_new),
    ALSA_FN(snd_card_register,linuxdrv_snd_card_register),
    ALSA_FN(snd_card_free,linuxdrv_snd_card_free),
    ALSA_FN(snd_pcm_new,linuxdrv_snd_pcm_new),
    ALSA_FN(snd_pcm_set_ops,linuxdrv_snd_pcm_set_ops),
    ALSA_FN(snd_pcm_period_elapsed,linuxdrv_snd_pcm_period_elapsed),
    ALSA_FN(snd_pcm_rate_to_rate_bit,linuxdrv_snd_pcm_rate_to_rate_bit),
    ALSA_FN(snd_pcm_lib_ioctl,alsa_unsupported),
    ALSA_FN(snd_pcm_lib_mmap_iomem,alsa_unsupported),
};
static struct linuxdrv_kbi_provider provider = {
    .name="linuxdrv_alsa", .syms=symbols, .sym_count=sizeof(symbols)/sizeof(symbols[0]), .active_modules=0,
    .required_machine=LINUXDRV_EM_X86_64,
};
struct linuxdrv_kbi_provider *linuxdrv_alsa_provider_get(void) { return &provider; }
int linuxdrv_alsa_register_kbi(struct linuxdrv_loader_ctx *ctx) { return linuxdrv_loader_register_provider(ctx,&provider); }
