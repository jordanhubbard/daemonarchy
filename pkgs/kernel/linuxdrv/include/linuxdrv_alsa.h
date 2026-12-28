/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Binary ALSA PCM interface. Linux objects are opaque; their layout is an
 * explicitly selected binary ABI, never a FreeBSD LinuxKPI structure cast.
 */
#ifndef DAEMONARCHY_LINUXDRV_ALSA_H
#define DAEMONARCHY_LINUXDRV_ALSA_H

#include "linuxdrv_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_ALSA_KBI_VERSION 4
#define LINUXDRV_PCM_PLAYBACK 0
#define LINUXDRV_PCM_CAPTURE 1

struct linuxdrv_alsa_stream;
struct linuxdrv_alsa_jack;

struct linuxdrv_pcm_params {
    uint32_t format;          /* Linux SNDRV_PCM_FORMAT_* */
    uint32_t rate;
    uint32_t channels;
    uint32_t sample_bits;
    uint64_t period_frames;
    uint64_t buffer_frames;
};

struct linuxdrv_pcm_caps {
    uint64_t formats;
    uint32_t rate_min, rate_max;
    uint32_t channels_min, channels_max;
    uint64_t buffer_bytes_max;
    uint64_t period_bytes_min, period_bytes_max;
};

/* Native fragments may aggregate foreign periods. Both divide the same ring;
 * selecting a sound(4) fragment never changes the driver's period parameter. */
int linuxdrv_alsa_native_fragment(const struct linuxdrv_pcm_params *,uint32_t *,uint32_t *);
/* Convert signed S24_LE low-three-byte samples in 32-bit containers to/from
 * native S32_LE. Buffers must be disjoint or identical; no allocation/sleep. */
int linuxdrv_alsa_s24_copy(void *,const void *,size_t,int);

/* The backend must publish actual OS channels or return an error. */
#define LINUXDRV_ALSA_BACKEND_ABI_VERSION 4U
#define LINUXDRV_ALSA_FAULT_XRUN 1U
#define LINUXDRV_ALSA_FAULT_SUSPEND 2U
/* No-progress busy: unpublish changed no native object or admission state.
 * The common layer restores card admission and reports EBUSY to its caller. */
#define LINUXDRV_ALSA_UNPUBLISH_BUSY (-4096)
struct linuxdrv_alsa_backend {
    unsigned abi_version, struct_size;
    int (*publish)(void *card, void *parent);
    int (*unpublish)(void *card);
    void (*period_elapsed)(struct linuxdrv_alsa_stream *stream, void *cookie);
    /* Invoked with both Linux PCM locks released and a live stream/card hold.
     * IRQ callers are possible; a backend must defer any sleeping work. */
    void (*stream_fault)(struct linuxdrv_alsa_stream *, void *cookie, unsigned);
    /* State changes may arrive in IRQ context. Hold the jack before deferring. */
    void (*jack_changed)(struct linuxdrv_alsa_jack *, void *cookie);
};

struct linuxdrv_kbi_provider *linuxdrv_alsa_provider_get(void);
int linuxdrv_alsa_register_kbi(struct linuxdrv_loader_ctx *ctx);
int linuxdrv_alsa_set_backend(const struct linuxdrv_alsa_backend *backend);
int linuxdrv_alsa_reset_runtime(void);
unsigned linuxdrv_alsa_card_count(void);
unsigned linuxdrv_alsa_rejection_count(void);
unsigned long linuxdrv_snd_pcm_stream_lock_irqsave(void *);
void linuxdrv_snd_pcm_stream_unlock_irqrestore(void *, unsigned long);
/* Borrowed stream pointers remain valid through backend unpublish. Retain
 * across dropped native locks; callers release before returning to sound(4). */
int linuxdrv_alsa_stream_retain(struct linuxdrv_alsa_stream *);
void linuxdrv_alsa_stream_release(struct linuxdrv_alsa_stream *);

int linuxdrv_snd_card_new(void *parent, int index, const char *id, void *owner,
    int extra_bytes, void **out);
int linuxdrv_snd_card_register(void *card);
int linuxdrv_snd_card_free(void *card);
int linuxdrv_snd_pcm_new(void *card, const char *id, int device,
    int playback_count, int capture_count, void **out);
void linuxdrv_snd_pcm_set_ops(void *pcm, int direction, const void *ops);
void linuxdrv_snd_pcm_period_elapsed(void *substream);
void linuxdrv_snd_pcm_period_elapsed_locked(void *substream);
int linuxdrv_snd_pcm_suspend_all(void *pcm);
uint32_t linuxdrv_snd_pcm_rate_to_rate_bit(uint32_t rate);

/* Selected headphone-jack profile: initial native control, non-phantom.
 * Native state is observable; selecting speaker/headphone PCM routes is a
 * separate policy and is never implied by a successful state report. */
int linuxdrv_snd_jack_new(void *card,const char *id,int type,void **out,
    int initial_control,int phantom);
void linuxdrv_snd_jack_report(void *jack,int status);
size_t linuxdrv_alsa_card_jack_count(void *card);
struct linuxdrv_alsa_jack *linuxdrv_alsa_card_jack(void *card,size_t index);
const char *linuxdrv_alsa_jack_name(struct linuxdrv_alsa_jack *);
int linuxdrv_alsa_jack_state(struct linuxdrv_alsa_jack *,unsigned *state,
    unsigned *type,uint64_t *generation);
void linuxdrv_alsa_jack_set_cookie(struct linuxdrv_alsa_jack *,void *);
int linuxdrv_alsa_jack_retain(struct linuxdrv_alsa_jack *);
void linuxdrv_alsa_jack_release(struct linuxdrv_alsa_jack *);

/* Accessors for native sound(4) backends; no Linux layout assumptions there. */
size_t linuxdrv_alsa_card_stream_count(void *card);
struct linuxdrv_alsa_stream *linuxdrv_alsa_card_stream(void *card, size_t index);
const char *linuxdrv_alsa_stream_name(struct linuxdrv_alsa_stream *stream);
int linuxdrv_alsa_stream_direction(struct linuxdrv_alsa_stream *stream);
void linuxdrv_alsa_stream_set_cookie(struct linuxdrv_alsa_stream *stream, void *cookie);
int linuxdrv_alsa_stream_open(struct linuxdrv_alsa_stream *stream,
    struct linuxdrv_pcm_caps *caps);
int linuxdrv_alsa_stream_configure(struct linuxdrv_alsa_stream *stream,
    const struct linuxdrv_pcm_params *params);
int linuxdrv_alsa_stream_trigger(struct linuxdrv_alsa_stream *stream, int start);
/* Recovery after an XRUN/suspend. The backend must reset before committing
 * new application frames and starting; this never resumes playback itself. */
int linuxdrv_alsa_stream_prepare(struct linuxdrv_alsa_stream *stream);
unsigned linuxdrv_alsa_stream_fault(struct linuxdrv_alsa_stream *);
int linuxdrv_alsa_stream_close(struct linuxdrv_alsa_stream *stream);
int linuxdrv_alsa_stream_buffer(struct linuxdrv_alsa_stream *stream,
    void **address, uint64_t *physical, size_t *bytes);
/* Non-sleeping snapshot of the last period sample; invokes no foreign code. */
int linuxdrv_alsa_stream_period_position(struct linuxdrv_alsa_stream *, uint64_t *);
int linuxdrv_alsa_stream_position(struct linuxdrv_alsa_stream *stream,
    uint64_t *frames);
/* Sample the driver's real cursor and publish actual progress/faults. Used by
 * sleepable native polling when firmware notifications span an entire ring.
 * Repeated positions produce no notification; no position is extrapolated. */
int linuxdrv_alsa_stream_refresh(struct linuxdrv_alsa_stream *stream);
int linuxdrv_alsa_stream_commit(struct linuxdrv_alsa_stream *stream,
    uint64_t application_frames);
void *linuxdrv_alsa_stream_linux_object(struct linuxdrv_alsa_stream *stream);

#ifdef _KERNEL
int linuxdrv_alsa_freebsd_init(void);
int linuxdrv_alsa_freebsd_fini(void);
#endif
#ifdef __cplusplus
}
#endif
#endif
