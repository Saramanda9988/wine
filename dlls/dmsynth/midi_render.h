/* Native DirectMusic rendering. Copyright 2026 Umeshu Contributors.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef __WINE_DMSYNTH_MIDI_RENDER_H
#define __WINE_DMSYNTH_MIDI_RENDER_H

#include <math.h>
#include <string.h>
#include "midi.h"

enum umeshu_midi_status { UMESHU_MIDI_OK = 0, UMESHU_MIDI_ERR_INVALID_ARG = -1,
                          UMESHU_MIDI_ERR_UNSUPPORTED = -2, UMESHU_MIDI_ERR_IO = -3 };

typedef struct umeshu_midi_synth umeshu_midi_synth;

struct backend
{
    void *library;
    umeshu_midi_synth *synth;
    void (*free)(umeshu_midi_synth *);
    int32_t (*short_msg)(umeshu_midi_synth *, uint32_t, uint32_t);
    int32_t (*sysex)(umeshu_midi_synth *, uint32_t, const uint8_t *, uint32_t);
    int32_t (*reset)(umeshu_midi_synth *);
    int32_t (*render)(umeshu_midi_synth *, float *, uint32_t);
    int32_t (*set_gain)(umeshu_midi_synth *, float);
    int32_t volume;
    float boost;
    struct { uint8_t msb, lsb; } bank[16][16];
};

static int16_t pcm16(float x)
{
    if (x >= 1.0f) return INT16_MAX;
    if (x <= -1.0f) return INT16_MIN;
    if (isnan(x)) return 0;
    return (int16_t)(x * 32768.0f);
}

static int render_frames(struct backend *b, int16_t *out, uint32_t frames)
{
    float samples[512 * 2];
    while (frames)
    {
        uint32_t i, n = frames < 512 ? frames : 512;
        if (b->render(b->synth, samples, n)) return -1;
        for (i = 0; i < n * 2; ++i) *out++ = pcm16(samples[i] * b->boost);
        frames -= n;
    }
    return 0;
}

/* The library's input FIFO is bounded. Drain it without advancing the sample
 * clock if a burst at a single timestamp fills it, then retry that message. */
static int submit(struct backend *b, uint32_t group, uint32_t msg, const uint8_t *sysex, uint32_t len)
{
    int attempt, ret;
    for (attempt = 0; attempt < 2; ++attempt)
    {
        if (len) ret = b->sysex(b->synth, group, sysex, len);
        else if ((msg & 255) == 0xff) ret = b->reset(b->synth);
        else ret = b->short_msg(b->synth, group, msg);
        /* Invalid and unsupported MIDI messages have no effect on the audio stream. */
        if (ret != UMESHU_MIDI_ERR_IO) return 0;
        if (attempt || b->render(b->synth, NULL, 0)) break;
    }
    return -1;
}

static int resets_bank(const uint8_t *data, uint32_t len)
{
    static const uint8_t gs[] = {0x42,0x12,0x40,0,0x7f,0,0x41,0xf7};
    static const uint8_t xg[] = {0x4c,0,0,0x7e,0,0xf7};
    return (len == 6 && data[1] == 0x7e && data[3] == 9 && data[4] == 1 && data[5] == 0xf7) ||
           (len == 11 && data[1] == 0x41 && !memcmp(data + 3, gs, sizeof(gs))) ||
           (len == 9 && data[1] == 0x43 && (data[2] & 0xf0) == 0x10 && !memcmp(data + 3, xg, sizeof(xg)));
}

static int send_event(struct backend *b, const struct midi_event *e, uint64_t instruments)
{
    uint32_t group = e->group, msg = e->msg, chan = msg & 15;
    uint32_t cc = (msg >> 8) & 127, value = (msg >> 16) & 127;
    uint32_t msb, lsb, patch;

    if (e->sysex_size)
    {
        if (resets_bank(e->sysex, e->sysex_size)) memset(b->bank[group], 0, sizeof(b->bank[group]));
        return submit(b, group, 0, e->sysex, e->sysex_size);
    }
    if ((msg & 255) == 0xff) memset(b->bank, 0, sizeof(b->bank));
    /* Commit bank select with program change. Downloaded DLS patches use
     * their GM program (channel 10 uses the SoundFont percussion bank). */
    if ((msg & 0xf0) == 0xb0 && (cc == 0 || cc == 32))
    {
        if (cc == 0) b->bank[group][chan].msb = value;
        else b->bank[group][chan].lsb = value;
        return 0;
    }
    if ((msg & 0xf0) == 0xc0)
    {
        msb = b->bank[group][chan].msb;
        lsb = b->bank[group][chan].lsb;
        patch = (msb << 16) | (lsb << 8) | cc;
        if (chan == 9) patch |= 0x80000000u;
        while (instruments)
        {
            const struct midi_download *d = (void *)(uintptr_t)instruments;
            if (patch == d->patch) { msb = lsb = 0; break; }
            instruments = d->next;
        }
        if (submit(b, group, (msb << 16) | 0xb0 | chan, NULL, 0) ||
            submit(b, group, (lsb << 16) | 0x20b0 | chan, NULL, 0)) return -1;
    }
    return submit(b, group, msg, NULL, 0);
}

static int render_span(struct backend *b, struct midi_render_params *p)
{
    int16_t *out = (void *)(uintptr_t)p->buffer;
    uint32_t cursor = 0;
    int status;

    if (p->frames && b->volume != p->volume)
    {
        float gain = powf(10.0f, p->volume / 2000.0f);
        /* Each KS property permits +20 dB. Apply any gain above the ABI's
         * +20 dB ceiling in float before saturating to signed PCM. */
        if (b->set_gain(b->synth, fminf(gain, 10.0f))) return -1;
        b->boost = gain > 10.0f ? gain / 10.0f : 1.0f;
        b->volume = p->volume;
    }

    while (cursor < p->frames)
    {
        const struct midi_event *e = (void *)(uintptr_t)p->events;
        uint32_t stop = p->frames;
        if (e)
        {
            uint64_t offset = e->position <= p->position ? 0 : (uint64_t)e->position - (uint64_t)p->position;
            if (offset < stop) stop = offset;
        }
        if (stop > cursor)
        {
            if ((status = render_frames(b, out + (size_t)cursor * 2, stop - cursor))) return status;
            cursor = stop;
        }
        if (cursor == p->frames) break;
        if (send_event(b, e, p->instruments)) return -1;
        p->events = e->next;
    }
    return 0;
}

#endif
