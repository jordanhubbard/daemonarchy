/*
** Copyright (C) 2026 Nils Schimmelmann
**
** This program is free software; you can redistribute it and/or modify
** it under the terms of the GNU General Public License as published by
** the Free Software Foundation; either version 2 of the License, or
** (at your option) any later version.
**
** This program is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
** GNU General Public License for more details.
**
** You should have received a copy of the GNU General Public License
** along with this program; if not, write to the Free Software
** Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/

/* Public FAAD2 API regression tests. Fixtures are deliberately kept verbatim. */
#include "neaacdec.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failures;
static const char *context;
static size_t frame_index;
#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "%s frame %zu line %d: %s\n", context, frame_index, __LINE__, #c); \
    failures++; } } while (0)
#define EQ(actual, expected) do { unsigned long a_ = (actual), e_ = (expected); \
    if (a_ != e_) { fprintf(stderr, "%s frame %zu: %s expected %lu, observed %lu\n", \
    context, frame_index, #actual, e_, a_); failures++; } } while (0)

typedef struct { unsigned char *data; size_t size, header; } Frame;
typedef struct { unsigned char *data; size_t size, count; Frame *frames; } Input;

static void *allocate(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) { fprintf(stderr, "allocation failed\n"); exit(1); }
    return p;
}

static Input load(const char *dir, const char *name)
{
    Input in = {0};
    size_t offset = 0;
    long length;
    char *path = allocate(strlen(dir) + strlen(name) + 2);
    FILE *f;
    sprintf(path, "%s/%s", dir, name);
    f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    free(path);
    if (fseek(f, 0, SEEK_END) || (length = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET)) {
        fprintf(stderr, "cannot size fixture %s\n", name); exit(1);
    }
    in.size = (size_t)length;
    in.data = allocate(in.size);
    if (fread(in.data, 1, in.size, f) != in.size) { fprintf(stderr, "short read\n"); exit(1); }
    fclose(f);
    /* A frame occupies at least seven bytes, so this bounds the frame array. */
    in.frames = allocate((in.size / 7 + 1) * sizeof(*in.frames));
    while (offset < in.size) {
        unsigned char *b = in.data + offset;
        size_t n, header;
        if (in.size - offset < 7 || b[0] != 255 || (b[1] & 0xf6) != 0xf0) goto invalid;
        header = (b[1] & 1) ? 7 : 9;
        n = ((size_t)(b[3] & 3) << 11) | ((size_t)b[4] << 3) | (b[5] >> 5);
        if (n < header || n > in.size - offset) goto invalid;
        in.frames[in.count++] = (Frame){ b, n, header };
        offset += n;
    }
    if (in.count < 8) goto invalid;
    return in;
invalid:
    fprintf(stderr, "invalid ADTS fixture %s at %zu\n", name, offset);
    exit(1);
}

static void asc_for(const Input *in, unsigned char asc[2])
{
    const unsigned char *b = in->data;
    unsigned sfi = (b[2] >> 2) & 15;
    unsigned channels = ((b[2] & 1) << 2) | (b[3] >> 6);
    asc[0] = (2 << 3) | (sfi >> 1);
    asc[1] = ((sfi & 1) << 7) | (channels << 3);
}

static NeAACDecHandle open_input(const Input *in, int raw, int fmt, int downmix,
                                unsigned long rate, unsigned channels)
{
    NeAACDecHandle h = NeAACDecOpen();
    NeAACDecConfiguration cfg;
    unsigned long sr = 0;
    unsigned char ch = 0, asc[2];
    CHECK(h != NULL);
    if (!h) exit(1);
    cfg = *NeAACDecGetCurrentConfiguration(h);
    cfg.outputFormat = (unsigned char)fmt;
    cfg.downMatrix = (unsigned char)downmix;
    EQ(NeAACDecSetConfiguration(h, &cfg), 1);
    asc_for(in, asc);
    if (raw) EQ(NeAACDecInit2(h, asc, 2, &sr, &ch), 0);
    else EQ(NeAACDecInit(h, in->data, (unsigned long)in->size, &sr, &ch), 0);
    EQ(sr, rate);
    EQ(ch, channels == 1 ? 2 : channels); /* FAAD2 2.11.3 upmixed mono */
    return h;
}

static void *decode(NeAACDecHandle h, const Input *in, size_t i, int raw, NeAACDecFrameInfo *fi)
{
    Frame f = in->frames[i];
    frame_index = i;
    return NeAACDecDecode(h, fi, f.data + (raw ? f.header : 0),
                         (unsigned long)(f.size - (raw ? f.header : 0)));
}

static void positions(const NeAACDecFrameInfo *fi, int surround)
{
    static const unsigned char stereo[] = {2, 3}, six[] = {1, 2, 3, 6, 7, 9};
    CHECK(memcmp(fi->channel_position, surround ? six : stereo, surround ? 6 : 2) == 0);
    EQ(fi->num_front_channels, surround ? 3 : 2);
    EQ(fi->num_back_channels, surround ? 2 : 0);
    EQ(fi->num_lfe_channels, surround ? 1 : 0);
}

/* up: AAC-LC at or below 24 kHz, whose frames FAAD2 upsampled; rate is the doubled rate. */
static void stream_test(const Input *in, unsigned long rate, unsigned channels, int he, int compare_raw, int downmix, int up)
{
    NeAACDecHandle adts = open_input(in, 0, 1, downmix, rate, channels);
    NeAACDecHandle raw = compare_raw ? open_input(in, 1, 1, 0, rate, channels) : NULL;
    unsigned long consumed = 0;
    size_t i;
    for (i = 0; i < in->count; i++) {
        NeAACDecFrameInfo a, r;
        void *p = decode(adts, in, i, 0, &a);
        unsigned out_ch = downmix || channels == 1 ? 2 : channels; /* FAAD2 2.11.3 upmixed mono */
        CHECK(p != NULL);
        EQ(a.error, 0);
        EQ(a.samples, i ? (he || up ? 2048 : 1024) * out_ch : 0);
        EQ(a.channels, out_ch);
        EQ(a.samplerate, rate);
        EQ(a.header_type, ADTS);
        EQ(a.object_type, he ? HE_AAC : LC);
        EQ(a.sbr, he ? SBR_UPSAMPLED : up ? NO_SBR_UPSAMPLED : NO_SBR);
        if (out_ch != 1) positions(&a, out_ch == 6);
        if (channels == 1 && !downmix && p && a.samples) { /* dual-mono, as FAAD2 2.11.3 returned */
            const short *pcm = p;
            size_t k;
            for (k = 0; k < a.samples; k += 2) if (pcm[k] != pcm[k + 1]) { CHECK(0); break; }
        }
        consumed += a.bytesconsumed;
        if (raw) {
            void *q = decode(raw, in, i, 1, &r);
            CHECK(q != NULL);
            EQ(r.error, 0);
            EQ(r.samples, i ? (he || up ? 4096 : 2048) : 0);
            EQ(r.channels, channels);
            EQ(r.samplerate, rate);
            EQ(r.header_type, RAW);
            EQ(r.object_type, he ? HE_AAC : LC);
            EQ(r.sbr, he ? SBR_UPSAMPLED : up ? NO_SBR_UPSAMPLED : NO_SBR);
            positions(&r, 0);
            EQ(r.bytesconsumed, in->frames[i].size - in->frames[i].header);
            if (p && q && a.samples == r.samples) CHECK(memcmp(p, q, a.samples * 2) == 0);
        }
    }
    EQ(consumed, in->size);
    NeAACDecClose(adts);
    NeAACDecClose(raw);
}

static void formats_test(const Input *in)
{
    void *pcm[5] = {0};
    unsigned fmt;
    size_t i;
    for (fmt = 1; fmt <= 5; fmt++) {
        NeAACDecHandle h = open_input(in, 0, fmt, 0, 44100, 2);
        NeAACDecFrameInfo fi;
        void *p;
        decode(h, in, 0, 0, &fi);
        EQ(fi.error, 0);
        p = decode(h, in, 1, 0, &fi);
        CHECK(p != NULL);
        EQ(fi.error, 0);
        EQ(fi.samples, 2048);
        pcm[fmt-1] = allocate(2048 * 8);
        memset(pcm[fmt-1], 0, 2048 * 8);
        if (p && fi.samples == 2048) memcpy(pcm[fmt-1], p, 2048 * (fmt == 1 ? 2 : fmt == 5 ? 8 : 4));
        NeAACDecClose(h);
    }
    for (i = 0; i < 2048; i++) {
        double f = ((float *)pcm[3])[i], d = ((double *)pcm[4])[i];
        double a = ((int16_t *)pcm[0])[i], b = ((int32_t *)pcm[1])[i], c = ((int32_t *)pcm[2])[i];
        CHECK(isfinite(f) && fabs(f) <= 1.0);
        CHECK(isfinite(d) && fabs(d) <= 1.0);
        CHECK(a >= -32768 && a <= 32767);
        CHECK(b >= -8388608 && b <= 8388607);
        CHECK(c >= -2147483648.0 && c <= 2147483647.0);
        CHECK(fabs(a - round(f * 32768)) <= 1);
        CHECK(fabs(b - round(f * 8388608)) <= 2);
        CHECK(fabs(c - round(f * 2147483648.0)) <= 512);
        CHECK(fabs(d - f) <= 1e-6);
    }
    for (i = 0; i < 5; i++) free(pcm[i]);
}

static void seek_test(const Input *in)
{
    static const long resets[] = {0, 1, -1};
    size_t k, i;
    for (k = 0; k < 3; k++) {
        NeAACDecHandle h = open_input(in, 0, 1, 0, 44100, 2);
        NeAACDecFrameInfo fi;
        for (i = 0; i < 5; i++) { CHECK(decode(h, in, i, 0, &fi) != NULL); EQ(fi.error, 0); }
        NeAACDecPostSeekReset(h, resets[k]);
        CHECK(decode(h, in, 5, 0, &fi) != NULL);
        EQ(fi.error, 0);
        EQ(fi.samples, resets[k] == 0 ? 0 : 2048);
        CHECK(decode(h, in, 6, 0, &fi) != NULL);
        EQ(fi.error, 0);
        EQ(fi.samples, 2048);
        NeAACDecClose(h);
    }
}

/* HE-AACv2 in ADTS: the header says mono, and PS may only show up after some
 * frames (lead of them are plain mono AAC-LC from mono24_lc.aac, whose 24 kHz
 * core and ADTS header match). Init and every frame must report 2 channels
 * all the same: players open their sink from Init. */
static void he_v2_adts_test(const char *dir, unsigned lead)
{
    const unsigned lead_frames = lead;
    long first_ps = -1;
    char path[512];
    FILE *f;
    unsigned char *d, *adts;
    long n, pos;
    unsigned long rate;
    unsigned char ch;
    NeAACDecHandle h;
    NeAACDecFrameInfo fi;
    unsigned frames = 0;
    uint32_t asc_len, adts_len = 0;

    snprintf(path, sizeof path, "%s/dab/he2_st48.dab", dir);
    f = fopen(path, "rb");
    CHECK(f != NULL);
    if (!f) return;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    d = allocate((size_t)n);
    CHECK(fread(d, 1, (size_t)n, f) == (size_t)n);
    fclose(f);

    asc_len = d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24;
    adts = allocate((size_t)n + 65536);
    if (lead) {
        long ln, lp;
        unsigned char *l;
        snprintf(path, sizeof path, "%s/mono24_lc.aac", dir);
        f = fopen(path, "rb");
        CHECK(f != NULL);
        if (!f) { free(adts); free(d); return; }
        fseek(f, 0, SEEK_END); ln = ftell(f); fseek(f, 0, SEEK_SET);
        l = allocate((size_t)ln);
        CHECK(fread(l, 1, (size_t)ln, f) == (size_t)ln);
        fclose(f);
        for (lp = 0; lead && lp + 7 <= ln; lead--) {
            uint32_t flen = (uint32_t)(((l[lp + 3] & 3) << 11) | (l[lp + 4] << 3) | (l[lp + 5] >> 5));
            if (flen < 7 || lp + (long)flen > ln) break;
            memcpy(adts + adts_len, l + lp, flen);
            adts_len += flen;
            lp += flen;
        }
        free(l);
    }
    for (pos = 4 + asc_len; pos + 4 <= n;) {
        uint32_t len = d[pos] | d[pos + 1] << 8 | d[pos + 2] << 16 | (uint32_t)d[pos + 3] << 24;
        uint32_t flen = len + 7;
        unsigned char hdr[7] = {
            0xff, 0xf1,
            (unsigned char)((1 << 6) | (6 << 2) | 0),
            (unsigned char)((1 << 6) | ((flen >> 11) & 3)),
            (unsigned char)((flen >> 3) & 0xff),
            (unsigned char)(((flen & 7) << 5) | 0x1f),
            0xfc
        };
        memcpy(adts + adts_len, hdr, 7);
        memcpy(adts + adts_len + 7, d + pos + 4, len);
        adts_len += flen;
        pos += 4 + len;
    }

    h = NeAACDecOpen();
    CHECK((signed char)NeAACDecInit(h, adts, adts_len, &rate, &ch) == 0);
    EQ(rate, 48000);
    EQ(ch, 2);
    for (pos = 0; pos < adts_len; frames++) {
        void *o = NeAACDecDecode(h, &fi, adts + pos, adts_len - pos);
        CHECK(o != NULL && fi.error == 0);
        EQ(fi.channels, 2);
        EQ(fi.samplerate, 48000);
        if (fi.ps && first_ps < 0) first_ps = (long)frames;
        pos += fi.bytesconsumed;
    }
    CHECK(frames >= 8);
    CHECK(first_ps >= (long)lead_frames); /* PS only starts after the lead */
    CHECK(first_ps >= 0);
    free(adts);
    free(d);
    NeAACDecClose(h);
}

static void decode2_test(const Input *in)
{
    int small;
    for (small = 0; small <= 1; small++) {
        NeAACDecHandle a = open_input(in, 0, 1, 0, 44100, 2);
        NeAACDecHandle b = open_input(in, 0, 1, 0, 44100, 2);
        NeAACDecFrameInfo fi, ref;
        int16_t caller[2048];
        void *dest = caller, *p, *q;
        Frame f = in->frames[1];
        decode(a, in, 0, 0, &ref);
        decode(b, in, 0, 0, &fi);
        q = decode(a, in, 1, 0, &ref);
        p = NeAACDecDecode2(b, &fi, f.data, (unsigned long)f.size, &dest, small ? sizeof(caller)-1 : sizeof(caller));
        if (small) { CHECK(p == NULL); EQ(fi.error, 27); }
        else {
            CHECK(p == caller);
            EQ(fi.error, 0);
            EQ(fi.samples, 2048);
            EQ(ref.samples, 2048);
            if (p && q) CHECK(memcmp(p, q, sizeof(caller)) == 0);
        }
        NeAACDecClose(a);
        NeAACDecClose(b);
    }
}

static void hygiene_test(const Input *in)
{
    static const struct { unsigned char code; const char *message; } errors[] = {
        {5, "Unable to find ADTS syncword"}, {12, "Invalid number of channels"},
        {14, "Input data buffer too small"}, {21, "Unexpected channel configuration change"},
        {27, "Output data buffer too small"}
    };
    NeAACDecHandle h = NeAACDecOpen(), ref;
    NeAACDecConfiguration cfg;
    NeAACDecFrameInfo fi, ri;
    mp4AudioSpecificConfig info;
    unsigned char asc[2], garbage[] = {255,255}, zeros[100] = {0}, ch;
    unsigned long sr;
    size_t i;
    void *p, *q;
    CHECK(h != NULL);
    if (!h) exit(1);
    cfg = *NeAACDecGetCurrentConfiguration(h);
    EQ(cfg.defObjectType, MAIN);
    EQ(cfg.outputFormat, FAAD_FMT_16BIT);
    EQ(NeAACDecSetConfiguration(h, &cfg), 1);
    cfg.outputFormat = 0; EQ(NeAACDecSetConfiguration(h, &cfg), 0);
    cfg.outputFormat = 6; EQ(NeAACDecSetConfiguration(h, &cfg), 0);
    cfg.outputFormat = 1; EQ(NeAACDecSetConfiguration(h, &cfg), 1);
    CHECK(decode(h, in, 0, 0, &fi) == NULL); CHECK(fi.error != 0);
    CHECK(NeAACDecInit(h, zeros, sizeof(zeros), &sr, &ch) < 0);
    CHECK((signed char)NeAACDecInit2(h, garbage, 2, &sr, &ch) < 0); /* plain char is unsigned on ARM Linux */
    asc_for(in, asc);
    EQ(NeAACDecInit2(h, asc, 2, &sr, &ch), 0);
    cfg = *NeAACDecGetCurrentConfiguration(h);
    cfg.outputFormat = FAAD_FMT_FLOAT;
    EQ(NeAACDecSetConfiguration(h, &cfg), 1);
    ref = open_input(in, 1, FAAD_FMT_FLOAT, 0, 44100, 2);
    for (i = 0; i < 2; i++) {
        p = decode(h, in, i, 1, &fi); q = decode(ref, in, i, 1, &ri);
        CHECK(p != NULL && q != NULL); EQ(fi.error, 0); EQ(fi.samples, i ? 2048 : 0);
        if (i && p && q && fi.samples == 2048 && ri.samples == 2048)
            CHECK(memcmp(p, q, 2048 * sizeof(float)) == 0);
    }
    NeAACDecClose(ref);
    NeAACDecClose(h);
    for (i = 0; i < sizeof(errors)/sizeof(errors[0]); i++) {
        const char *s = NeAACDecGetErrorMessage(errors[i].code);
        CHECK(s != NULL && strcmp(s, errors[i].message) == 0);
    }
    CHECK(NeAACDecGetCapabilities() & LC_DEC_CAP);
    CHECK(NeAACDecAudioSpecificConfig(asc, 2, &info) >= 0);
    EQ(info.samplingFrequency, 44100); EQ(info.channelsConfiguration, 2);
    CHECK((signed char)NeAACDecAudioSpecificConfig(garbage, 2, &info) < 0);
    NeAACDecClose(NULL);
}

/* What FAAD2 2.11.3 reported for ASCs that signal SBR or its absence. */
static void asc_signalling_test(void)
{
    static const struct {
        unsigned char asc[16];
        unsigned size, object, sfi, rate, init_rate;
        int sbr, force_up, down;
    } cases[] = {
        {{0x13,0x90}, 2, 2, 7, 44100, 44100, -1, 1, 0},                       /* 22.05 kHz, unsignalled */
        {{0x13,0x90,0x56,0xe5,0x00}, 5, 2, 7, 22050, 22050, 0, 0, 0},         /* 22.05 kHz, no SBR (FFmpeg) */
        {{0x11,0x90,0x56,0xe5,0x00}, 5, 2, 3, 48000, 48000, 0, 0, 0},         /* 48 kHz, no SBR (FFmpeg) */
        {{0x13,0x80,0x05,0xc4,0x00,0x00,0x20,0x00,0x56,0xe5,0x00}, 11, 2, 7, 22050, 22050, 0, 0, 0}, /* PCE, no SBR */
        {{0x2b,0x11,0x88,0x00}, 4, 2, 3, 48000, 48000, 1, 0, 0},              /* 24 kHz core, explicit SBR */
        {{0x13,0x10,0x56,0xe5,0x98}, 5, 5, 3, 48000, 48000, 1, 0, 0},         /* 24 kHz core, SBR extension */
    };
    size_t i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        unsigned char asc[16], ch = 0;
        unsigned long sr = 0;
        mp4AudioSpecificConfig info;
        NeAACDecHandle h = NeAACDecOpen();
        frame_index = i;
        memcpy(asc, cases[i].asc, sizeof(asc));
        EQ((signed char)NeAACDecAudioSpecificConfig(asc, cases[i].size, &info), 0);
        EQ(info.objectTypeIndex, cases[i].object);
        EQ(info.samplingFrequencyIndex, cases[i].sfi);
        EQ(info.samplingFrequency, cases[i].rate);
        EQ((signed char)info.sbr_present_flag, cases[i].sbr);
        EQ(info.forceUpSampling, cases[i].force_up);
        EQ(info.downSampledSBR, cases[i].down);
        CHECK(h != NULL);
        EQ((signed char)NeAACDecInit2(h, asc, cases[i].size, &sr, &ch), 0);
        EQ(sr, cases[i].init_rate); EQ(ch, 2);
        NeAACDecClose(h);
    }
}

static void corrupt_test(const Input *in)
{
    NeAACDecHandle h;
    NeAACDecFrameInfo fi;
    Frame f = in->frames[0];
    unsigned char *bad = allocate(f.size), zeros[100] = {0};
    void *p;
    memcpy(bad, f.data, f.header);
    memset(bad + f.header, 0, f.size - f.header);
    h = open_input(in, 0, 1, 0, 44100, 2);
    p = NeAACDecDecode(h, &fi, bad, (unsigned long)f.size);
    CHECK((fi.error != 0 && p == NULL && fi.bytesconsumed == 0) || (p != NULL && fi.error == 0)); /* FAAD2 consumed nothing on an error */
    NeAACDecClose(h);
    free(bad);
    h = open_input(in, 0, 1, 0, 44100, 2);
    CHECK(NeAACDecDecode(h, &fi, f.data, 3) == NULL);
    EQ(fi.error, 14); EQ(fi.bytesconsumed, 0);
    NeAACDecClose(h);
    h = open_input(in, 0, 1, 0, 44100, 2);
    CHECK(NeAACDecDecode(h, &fi, zeros, sizeof(zeros)) == NULL);
    EQ(fi.error, 5);
    NeAACDecClose(h);
}

/* FAAD2 skips junk before an ADTS syncword inside a single call, and a
 * configuration change after the first frame must not corrupt later output. */
static void resync_and_config_test(const Input *in)
{
    unsigned char *spliced;
    size_t junk = 40, cut = 0, i, frames = 0;
    unsigned long rate;
    unsigned char ch;
    NeAACDecHandle h;
    NeAACDecFrameInfo fi;
    NeAACDecConfigurationPtr cfg;

    {   /* a Main profile ADTS stream is refused at Init, not on the first frame */
        unsigned char main_hdr[64];
        unsigned long r;
        unsigned char c;
        NeAACDecHandle m = NeAACDecOpen();
        memcpy(main_hdr, in->data, sizeof main_hdr < in->size ? sizeof main_hdr : in->size);
        main_hdr[2] &= 0x3f;
        CHECK(NeAACDecInit(m, main_hdr, sizeof main_hdr, &r, &c) < 0);
        NeAACDecClose(m);
    }
    for (i = 0; i < 5 && i < in->count; i++) cut += in->frames[i].size;
    spliced = allocate(in->size + junk);
    memcpy(spliced, in->data, cut);
    memset(spliced + cut, 0x11, junk);
    memcpy(spliced + cut + junk, in->data + cut, in->size - cut);

    h = NeAACDecOpen();
    CHECK(NeAACDecInit(h, spliced, in->size + junk, &rate, &ch) == 0);
    for (i = 0; i < in->size + junk;) {
        void *o = NeAACDecDecode(h, &fi, spliced + i, in->size + junk - i);
        CHECK(fi.error == 0);
        if (fi.error) break;
        CHECK(o != NULL);
        i += fi.bytesconsumed;
        frames++;
    }
    CHECK(frames == in->count);
    NeAACDecClose(h);
    free(spliced);

    /* configuration changes after the first frame apply from the next Init */
    h = NeAACDecOpen();
    CHECK(NeAACDecInit(h, in->data, in->size, &rate, &ch) == 0);
    CHECK(NeAACDecDecode(h, &fi, in->data, in->size) != NULL);
    cfg = NeAACDecGetCurrentConfiguration(h);
    cfg->downMatrix = 1;
    cfg->outputFormat = FAAD_FMT_FLOAT;
    CHECK(NeAACDecSetConfiguration(h, cfg) == 1);
    for (i = in->frames[0].size, frames = 1; frames < 6; frames++) {
        void *o = NeAACDecDecode(h, &fi, in->data + i, in->size - i);
        CHECK(o != NULL && fi.error == 0 && fi.samples == 2048 && fi.channels == 2);
        if (o && fi.samples == 2048) {
            /* the format in force when the decoder opened stays in effect */
            const short *p = o;
            int peak = 0;
            size_t k;
            for (k = 0; k < 2048; k++) {
                int a = p[k] < 0 ? -p[k] : p[k];
                if (a > peak) peak = a;
            }
            CHECK(peak > 10);
        }
        i += fi.bytesconsumed;
    }
    NeAACDecClose(h);
}

/* Enabling the downmix mid-stream must not reinterpret the 16-bit scratch. */
static void downmix_midstream_test(const Input *in)
{
    unsigned long rate;
    unsigned char ch;
    NeAACDecFrameInfo fi;
    NeAACDecConfigurationPtr cfg;
    NeAACDecHandle h = NeAACDecOpen();
    size_t i = 0, k;

    CHECK(NeAACDecInit(h, in->data, in->size, &rate, &ch) == 0);
    for (k = 0; k < 4; k++) {
        CHECK(NeAACDecDecode(h, &fi, in->data + i, in->size - i) != NULL);
        i += fi.bytesconsumed;
        if (k == 1) {
            cfg = NeAACDecGetCurrentConfiguration(h);
            cfg->downMatrix = 1;
            CHECK(NeAACDecSetConfiguration(h, cfg) == 1);
        }
        if (k >= 2) CHECK(fi.channels == 6 && fi.samples == 6144);
    }
    /* after a seek the new setting applies */
    NeAACDecPostSeekReset(h, 0);
    CHECK(NeAACDecDecode(h, &fi, in->data + i, in->size - i) != NULL);
    i += fi.bytesconsumed;
    CHECK(NeAACDecDecode(h, &fi, in->data + i, in->size - i) != NULL);
    CHECK(fi.channels == 2 && fi.samples == 2048);
    NeAACDecClose(h);
}

/* DAB+ streams: 960-sample granules and the sync-extension HE signalling. */
static void dab_test(const char *dir)
{
    static const struct { const char *name; unsigned ch, out_ch; unsigned long rate, per_frame; int sbr, ps; } v[] = {
        {"lc_mono32", 1, 2, 32000, 1920, 0, 0},
        {"lc_st48", 2, 2, 48000, 1920, 0, 0},
        {"he2_st48", 2, 2, 48000, 3840, 1, 1}
    };
    size_t k;
    for (k = 0; k < 3; k++) {
        char path[512];
        FILE *f;
        unsigned char *d;
        long n, pos;
        unsigned long rate;
        unsigned char ch;
        NeAACDecHandle h = NeAACDecOpen();
        NeAACDecFrameInfo fi;
        unsigned frames = 0;
        uint32_t asc_len;

        snprintf(path, sizeof path, "%s/dab/%s.dab", dir, v[k].name);
        f = fopen(path, "rb");
        CHECK(f != NULL);
        if (!f) { NeAACDecClose(h); continue; }
        fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
        d = allocate((size_t)n);
        CHECK(fread(d, 1, (size_t)n, f) == (size_t)n);
        fclose(f);
        asc_len = d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24;
        CHECK((signed char)NeAACDecInit2(h, d + 4, asc_len, &rate, &ch) == 0);
        for (pos = 4 + asc_len; pos + 4 <= n; frames++) {
            uint32_t len = d[pos] | d[pos + 1] << 8 | d[pos + 2] << 16 | (uint32_t)d[pos + 3] << 24;
            void *o = NeAACDecDecode(h, &fi, d + pos + 4, len);
            CHECK(o != NULL && fi.error == 0);
            if (frames == 0) CHECK(fi.samples == 0);
            else CHECK(fi.samples == v[k].per_frame && fi.channels == v[k].out_ch &&
                       fi.samplerate == v[k].rate && fi.sbr == v[k].sbr && fi.ps == v[k].ps);
            pos += 4 + len;
        }
        CHECK(frames >= 8);
        free(d);
        NeAACDecClose(h);
    }
    {
        /* dablin-style ASC: AOT 2 at the 24 kHz core plus the SBR sync extension */
        unsigned char asc[] = {0x13, 0x08, 0x56, 0xe5, 0x98};
        unsigned long rate;
        unsigned char ch;
        NeAACDecHandle h = NeAACDecOpen();
        CHECK((signed char)NeAACDecInit2(h, asc, sizeof asc, &rate, &ch) == 0);
        CHECK(rate == 48000 && ch == 2); /* mono core, implicit PS */
        NeAACDecClose(h);
    }
}

/* Junk that contains false syncwords must not hide the frames behind it. */
static size_t decode_stepping(const unsigned char *d, size_t n)
{
    unsigned long rate;
    unsigned char ch;
    NeAACDecHandle h = NeAACDecOpen();
    NeAACDecFrameInfo fi;
    size_t pos, ok = 0;

    if (NeAACDecInit(h, (unsigned char *)d, n, &rate, &ch) != 0) { NeAACDecClose(h); return 0; }
    for (pos = 0; pos < n;) {
        void *o = NeAACDecDecode(h, &fi, (unsigned char *)d + pos, n - pos);
        pos += fi.bytesconsumed ? fi.bytesconsumed : 1;
        if (o && !fi.error) ok++;
    }
    NeAACDecClose(h);
    return ok;
}

static void junk_test(const Input *in)
{
    static const unsigned char bad_rate[] = {0xff, 0xf1, 0x3c, 0x80, 0x10, 0x20, 0xfc};
    static const unsigned char bad_len[] = {0xff, 0xf1, 0x50, 0x80, 0xff, 0xe0, 0xfc};
    size_t cut = 0, i, k;
    unsigned char *buf = allocate(in->size + 4096);
    const unsigned char *fake[] = {bad_rate, bad_len};

    for (i = 0; i < 5; i++) cut += in->frames[i].size;
    for (k = 0; k < 2; k++) {
        size_t n = 0;
        memcpy(buf, in->data, cut); n = cut;
        memcpy(buf + n, fake[k], 7); n += 7;
        memset(buf + n, 0x22, 30); n += 30;
        memcpy(buf + n, in->data + cut, in->size - cut); n += in->size - cut;
        CHECK(decode_stepping(buf, n) == in->count);
    }
    {   /* repeated syncword-like junk */
        size_t n = cut;
        memcpy(buf, in->data, cut);
        for (i = 0; i < 10; i++) { buf[n++] = 0xff; buf[n++] = 0xf1; }
        memset(buf + n, 0x33, 20); n += 20;
        memcpy(buf + n, in->data + cut, in->size - cut); n += in->size - cut;
        CHECK(decode_stepping(buf, n) == in->count);
    }
    {   /* a tag longer than the search window in front of the stream */
        size_t n = 1000;
        memset(buf, 0, n);
        memcpy(buf, "ID3", 3);
        memcpy(buf + n, in->data, in->size); n += in->size;
        CHECK(decode_stepping(buf, n) == in->count);
    }
    free(buf);
}

/* A stream carrying a programme reference level of -23 dB and compression
 * data: FAAD2 normalised it to -20 dBFS, which measured -20.88 dB RMS here. */
static void drc_level(const char *dir, const char *name, double lo, double hi)
{
    Input in = load(dir, name);
    NeAACDecHandle h = NeAACDecOpen();
    NeAACDecConfigurationPtr cfg = NeAACDecGetCurrentConfiguration(h);
    NeAACDecFrameInfo fi;
    unsigned long rate;
    unsigned char ch;
    double sum = 0.0, rms;
    size_t i = 0, n = 0, k;

    cfg->outputFormat = FAAD_FMT_FLOAT;
    CHECK(NeAACDecSetConfiguration(h, cfg) == 1);
    CHECK(NeAACDecInit(h, in.data, in.size, &rate, &ch) == 0);
    while (i < in.size) {
        const float *f = NeAACDecDecode(h, &fi, in.data + i, in.size - i);
        if (fi.error) break;
        i += fi.bytesconsumed;
        for (k = 0; f && k < fi.samples; k++, n++) sum += (double)f[k] * f[k];
    }
    rms = 20.0 * log10(sqrt(sum / (double)n));
    CHECK(rms > lo && rms < hi);
    NeAACDecClose(h);
    free(in.frames);
    free(in.data);
}

static void drc_test(const char *dir)
{
    drc_level(dir, "drc_ref23.aac", -21.2, -20.6);
    /* dynamic_range_info without a programme reference level: FAAD2 treated the
     * missing level as 0 dBFS and played the stream 20 dB too quietly. */
    drc_level(dir, "drc_noref.aac", -41.8, -41.1);
}


/* LP64 constants measured with stock 2.11.4; ILP32 follows its uchar,
 * ushort and ulong fields with 1, 2 and 4-byte alignment respectively. */
static void layout_test(void)
{
    if (sizeof(void *) == 8 && sizeof(unsigned long) == 8) {
#include "layout64.inc"
    }
    if (sizeof(void *) == 4 && sizeof(unsigned long) == 4) {
#include "layout32.inc"
    }
}

static void extended_test(const Input *in, unsigned long rate, unsigned channels, unsigned up)
{
    NeAACDecHandle h = NeAACDecOpen();
    unsigned char asc[2], ch;
    unsigned long sr;
    size_t pass, i, c;
    asc_for(in, asc);
    for (pass = 0; pass < 3; pass++) {
        if (pass == 1) EQ(NeAACDecInit2(h, asc, 2, &sr, &ch), 0);
        else EQ(NeAACDecInit(h, in->data, in->size, &sr, &ch), 0);
        /* FAAD2 reported 7.1 as two channels (ADTS) or the configuration index 7 at Init. */
        EQ(sr, rate); EQ(ch, channels == 8 ? (pass == 1 ? 7 : 2) : channels);
        for (i = 0; i < in->count; i++) {
            NeAACDecFrameInfo fi;
            CHECK(decode(h, in, i, pass == 1, &fi) != NULL);
            EQ(fi.error, 0); EQ(fi.samples, i ? 1024 * up * channels : 0);
            EQ(fi.channels, channels); EQ(fi.samplerate, rate);
            for (c = 0; c < channels; c++)
                CHECK(fi.channel_position[c] >= FRONT_CHANNEL_CENTER && fi.channel_position[c] <= LFE_CHANNEL);
        }
    }
    NeAACDecClose(h);
}

/* Decode channel 0 of every frame to 16 bits; returns the sample count. */
static size_t decode_ch0(const Input *in, int dont_upsample, int raw, short *out, size_t cap,
                         unsigned long *rate_out)
{
    NeAACDecHandle h = NeAACDecOpen();
    NeAACDecConfiguration cfg = *NeAACDecGetCurrentConfiguration(h);
    unsigned char ch, asc[2];
    unsigned long sr;
    size_t i, k, n = 0;
    cfg.dontUpSampleImplicitSBR = (unsigned char)dont_upsample;
    EQ(NeAACDecSetConfiguration(h, &cfg), 1);
    asc_for(in, asc);
    if (raw) EQ(NeAACDecInit2(h, asc, 2, &sr, &ch), 0);
    else EQ(NeAACDecInit(h, in->data, in->size, &sr, &ch), 0);
    *rate_out = sr;
    for (i = 0; i < in->count; i++) {
        NeAACDecFrameInfo fi;
        short *p = decode(h, in, i, raw, &fi);
        CHECK(p != NULL);
        if (!p) continue;
        for (k = 0; k < fi.samples / ch && n < cap; k++) out[n++] = p[k * ch];
    }
    NeAACDecClose(h);
    return n;
}

/* The doubled stream must be the native one at twice the rate, with a fixed delay. */
static void upsample_test(const Input *in, unsigned long rate)
{
    enum { CAP = 1 << 17, SKIP = 4096, SPAN = 4096, MAXLAG = 4096 };
    static short a[CAP], b[CAP], c[CAP];
    unsigned long ra, rb, rc;
    size_t na = decode_ch0(in, 1, 0, a, CAP, &ra), nb = decode_ch0(in, 0, 0, b, CAP, &rb);
    size_t nc = decode_ch0(in, 0, 1, c, CAP, &rc), lag, best_lag = 0, k, start = SKIP;
    double best = 0;
    EQ(ra, rate); EQ(rb, rate * 2); EQ(rc, rate * 2);
    EQ(nb, na * 2); EQ(nc, na * 2);
    CHECK(memcmp(b, c, nb * sizeof(short)) == 0);
    /* Correlate over a stretch that is not silent. */
    while (start + SPAN < na) {
        double e = 0;
        for (k = start; k < start + SPAN; k++) e += (double)a[k] * a[k];
        if (e > 0) break;
        start += SPAN;
    }
    for (lag = 0; lag < MAXLAG && 2 * (start + SPAN) + lag < nb; lag++) {
        double ab = 0, aa = 0, bb = 0;
        for (k = start; k < start + SPAN; k++) {
            double x = a[k], y = b[2 * k + lag];
            ab += x * y; aa += x * x; bb += y * y;
        }
        if (aa > 0 && bb > 0 && ab / sqrt(aa * bb) > best) best = ab / sqrt(aa * bb), best_lag = lag;
    }
    /* FAAD2's QMF upsampling delayed the output by 962 samples. */
    CHECK(best > 0.98);
    EQ(best_lag, 962);
}

/* After a seek the shim must be in the state of a new decoder: FAAD2 carried the
 * overlap and filter history across, and a resampler that is not reset would too. */
static void seek_state_test(const Input *in, unsigned long rate, unsigned channels)
{
    NeAACDecHandle used = open_input(in, 0, 1, 0, rate, channels);
    NeAACDecHandle fresh = open_input(in, 0, 1, 0, rate, channels);
    size_t i, played = 0;
    for (i = 0; i < in->count; i++) {
        NeAACDecFrameInfo fi;
        decode(used, in, i, 0, &fi);
    }
    /* The same frame count on both, so that neither hides its first frame. */
    NeAACDecPostSeekReset(used, 1);
    NeAACDecPostSeekReset(fresh, 1);
    for (i = 0; i < in->count; i++) {
        NeAACDecFrameInfo a, b;
        void *p = decode(used, in, i, 0, &a);
        void *q = decode(fresh, in, i, 0, &b);
        EQ(a.error, b.error); EQ(a.samples, b.samples);
        CHECK(p && q && a.samples == b.samples && memcmp(p, q, a.samples * 2) == 0);
        played += a.samples;
    }
    CHECK(played > 0);
    NeAACDecClose(used);
    NeAACDecClose(fresh);
}

/* FAAD2 never re-read the sampling rate from an ADTS header, so frames written for
 * another rate failed. The shim fails them too, and decodes the others as before. */
static void rate_change_test(const Input *in)
{
    NeAACDecHandle h = open_input(in, 0, 1, 0, 22050 * 2, 2);
    unsigned first = (in->frames[0].data[2] >> 2) & 15;
    size_t i, good = 0, bad = 0;
    for (i = 0; i < in->count; i++) {
        NeAACDecFrameInfo fi;
        void *p = decode(h, in, i, 0, &fi);
        if (((in->frames[i].data[2] >> 2) & 15) == first) {
            CHECK(p != NULL); EQ(fi.error, 0); good++;
        } else {
            CHECK(p == NULL); EQ(fi.error, 32); EQ(fi.samples, 0); EQ(fi.bytesconsumed, 0); bad++;
        }
    }
    CHECK(good > 8 && bad > 8);
    NeAACDecClose(h);
}

static void uninitialized_test(const Input *in)
{
    NeAACDecHandle h = NeAACDecOpen();
    NeAACDecFrameInfo fi;
    short pcm[8192];
    void *dest = pcm;
    Frame f = in->frames[0];
    CHECK(NeAACDecDecode(h, &fi, f.data, f.size) == NULL); CHECK(fi.error != 0);
    CHECK(NeAACDecDecode2(h, &fi, f.data, f.size, &dest, sizeof pcm) == NULL); CHECK(fi.error != 0);
    NeAACDecPostSeekReset(h, 0);
    CHECK(NeAACDecDecode(h, &fi, f.data, f.size) == NULL); CHECK(fi.error != 0);
    NeAACDecClose(h);
    h = open_input(in, 0, 1, 0, 44100, 2);
    CHECK(NeAACDecDecode(h, NULL, f.data, f.size) == NULL);
    CHECK(NeAACDecDecode(h, &fi, NULL, f.size) == NULL); CHECK(fi.error != 0);
    CHECK(NeAACDecDecode2(h, NULL, f.data, f.size, &dest, sizeof pcm) == NULL);
    CHECK(NeAACDecDecode2(h, &fi, NULL, f.size, &dest, sizeof pcm) == NULL); CHECK(fi.error != 0);
    CHECK(NeAACDecDecode2(h, &fi, f.data, f.size, NULL, sizeof pcm) == NULL); CHECK(fi.error != 0);
    dest = NULL;
    CHECK(NeAACDecDecode2(h, &fi, f.data, f.size, &dest, sizeof pcm) == NULL); CHECK(fi.error != 0);
    NeAACDecClose(h); NeAACDecClose(NULL);
}

int main(int argc, char **argv)
{
    static const char *names[] = {"stereo44_lc.aac", "surround51_lc.aac", "stereo32_he.aac", "mono24_lc.aac"};
    Input inputs[4];
    size_t i;
    if (argc != 2) { fprintf(stderr, "usage: %s data-directory\n", argv[0]); return 1; }
    for (i = 0; i < 4; i++) inputs[i] = load(argv[1], names[i]);
    context = "layout"; layout_test();
    context = "uninitialized and NULL"; uninitialized_test(&inputs[0]);
    {
        static const char *extra[] = {"stereo22_lc.aac", "stereo24_lc.aac", "stereo48_lc.aac", "surround71_lc.aac"};
        static const unsigned long rates[] = {22050 * 2, 24000 * 2, 48000, 48000};
        for (i = 0; i < 4; i++) {
            Input in = load(argv[1], extra[i]);
            context = extra[i]; extended_test(&in, rates[i], i == 3 ? 8 : 2, i < 2 ? 2 : 1);
            free(in.frames); free(in.data);
        }
    }
    context = names[0]; stream_test(&inputs[0], 44100, 2, 0, 1, 0, 0);
    context = names[1]; stream_test(&inputs[1], 44100, 6, 0, 0, 0, 0);
    context = "surround downmix"; stream_test(&inputs[1], 44100, 6, 0, 0, 1, 0);
    context = names[2]; stream_test(&inputs[2], 32000, 2, 1, 1, 0, 0);
    context = names[3]; stream_test(&inputs[3], 24000 * 2, 1, 0, 0, 0, 1);
    {
        static const char *low[] = {"stereo22_lc.aac", "stereo24_lc.aac", "mono24_lc.aac"};
        static const unsigned long low_rates[] = {22050, 24000, 24000};
        for (i = 0; i < 3; i++) {
            Input in = load(argv[1], low[i]);
            context = low[i]; upsample_test(&in, low_rates[i]);
            free(in.frames); free(in.data);
        }
    }
    {
        Input in = load(argv[1], "ratechange_lc.aac");
        context = "sampling rate change"; rate_change_test(&in);
        free(in.frames); free(in.data);
    }
    context = "state after seek";
    seek_state_test(&inputs[0], 44100, 2);
    seek_state_test(&inputs[2], 32000, 2);
    {
        Input in = load(argv[1], "stereo22_lc.aac");
        seek_state_test(&in, 22050 * 2, 2);
        free(in.frames); free(in.data);
    }
    {
        /* Implicit SBR above 24 kHz, decimated to the core rate. */
        Input in = load(argv[1], "he48_implicit.aac");
        seek_state_test(&in, 48000, 2);
        free(in.frames); free(in.data);
    }
    context = "formats"; formats_test(&inputs[0]);
    context = "seek"; seek_test(&inputs[0]);
    context = "Decode2"; decode2_test(&inputs[0]);
    context = "API hygiene"; hygiene_test(&inputs[0]);
    context = "ASC signalling"; asc_signalling_test();
    context = "corrupt input"; corrupt_test(&inputs[0]);
    context = "resync and config"; resync_and_config_test(&inputs[0]);
    context = "mid-stream downmix"; downmix_midstream_test(&inputs[1]);
    context = "DAB+"; dab_test(argv[1]);
    context = "HE-AACv2 ADTS"; he_v2_adts_test(argv[1], 0);
    context = "HE-AACv2 ADTS, late PS"; he_v2_adts_test(argv[1], 8);
    context = "junk and false syncs"; junk_test(&inputs[0]);
    context = "DRC"; drc_test(argv[1]);
    for (i = 0; i < 4; i++) { free(inputs[i].frames); free(inputs[i].data); }
    if (failures) fprintf(stderr, "%u checks failed\n", failures);
    else puts("All shim checks passed");
    return failures ? 1 : 0;
}
