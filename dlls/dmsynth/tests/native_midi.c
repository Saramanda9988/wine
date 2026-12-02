/* Standalone host test: cc -std=c11 native_midi.c -lm -o native_midi && ./native_midi
 * Copyright 2026 Umeshu Contributors. SPDX-License-Identifier: LGPL-2.1-or-later */
#include <assert.h>
#include <stdlib.h>
#include "../midi_render.h"

struct umeshu_midi_synth
{
    uint32_t frames, count, pending, drains;
    float gain;
    struct { uint32_t offset, group, msg; } log[32];
};

static const uint8_t gm_on[] = {0xf0,0x7e,0x7f,9,1,0xf7};

static int32_t record(umeshu_midi_synth *s, uint32_t group, uint32_t msg)
{
    if (s->pending == 2) return -3; /* exercise FIFO backpressure */
    assert(s->count < 32);
    s->log[s->count].offset = s->frames;
    s->log[s->count].group = group;
    s->log[s->count++].msg = msg;
    ++s->pending;
    return 0;
}

static int32_t sysex(umeshu_midi_synth *s, uint32_t group, const uint8_t *data, uint32_t len)
{
    assert(len == sizeof(gm_on) && !memcmp(data, gm_on, len));
    return record(s, group, 0xf0);
}

static int32_t reset(umeshu_midi_synth *s) { return record(s, 0, 0xff); }

static int32_t gain(umeshu_midi_synth *s, float value)
{
    assert(value >= 0 && value <= 10);
    s->gain = value;
    return 0;
}

static int32_t render(umeshu_midi_synth *s, float *out, uint32_t n)
{
    uint32_t i;
    if (!n) ++s->drains;
    s->pending = 0;
    for (i = 0; i < n; ++i)
    {
        out[2 * i] = (s->frames < 4 ? 0.5f : 1.5f) * s->gain;
        out[2 * i + 1] = (s->frames < 4 ? -0.25f : -2.0f) * s->gain;
        ++s->frames;
    }
    return 0;
}

static void expect(const umeshu_midi_synth *s, unsigned i, unsigned at, unsigned group, unsigned msg)
{
    assert(i < s->count && s->log[i].offset == at && s->log[i].group == group && s->log[i].msg == msg);
}

int main(void)
{
    const struct { int64_t position; uint32_t group, msg; } inputs[] = {
        {.position=104, .group=1, .msg=0x403c90}, {.position=108, .group=1, .msg=0x3c80},
        {.position=100, .msg=0x0700b9}, {.position=100, .msg=0x0320b9}, {.position=100, .msg=0x09c9},
        {.position=INT64_MIN, .msg=0xff}, {.position=112, .msg=0x20d0}, {.position=INT64_MAX, .msg=0xff},
    };
    struct midi_event *events[sizeof(inputs) / sizeof(inputs[0])];
    struct midi_event *sx = calloc(1, sizeof(*sx) + sizeof(gm_on));
    struct midi_queue queue = {0};
    struct midi_download drum = {.patch = 0x80070309};
    umeshu_midi_synth s = {0};
    struct backend b = {.synth=&s, .short_msg=record, .sysex=sysex, .reset=reset, .render=render,
            .set_gain=gain, .volume=INT32_MIN};
    int16_t buf[2 * 1025 + 1];
    struct midi_render_params p = {.position=100, .buffer=(uintptr_t)buf, .instruments=(uintptr_t)&drum};
    unsigned i;

    assert(sx);
    sx->position = 104;
    sx->group = 1;
    sx->sysex_size = sizeof(gm_on);
    memcpy(sx->sysex, gm_on, sizeof(gm_on));
    for (i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i)
    {
        events[i] = calloc(1, sizeof(*events[i]));
        assert(events[i]);
        events[i]->position = inputs[i].position;
        events[i]->group = inputs[i].group;
        events[i]->msg = inputs[i].msg;
        midi_queue_insert(&queue, events[i]);
    }
    midi_queue_insert(&queue, sx);
    p.events = queue.head;
    assert(!render_span(&b, &p) && !s.count && p.events == queue.head);
    p.frames = 8;
    buf[16] = 123;
    assert(!render_span(&b, &p));
    expect(&s, 0, 0, 0, 0xff);
    expect(&s, 1, 0, 0, 0xb9);     /* downloaded drum patch mapped to GM */
    expect(&s, 2, 0, 0, 0x20b9);
    expect(&s, 3, 0, 0, 0x09c9);
    expect(&s, 4, 4, 1, 0x403c90);
    expect(&s, 5, 4, 1, 0xf0);
    assert(s.count == 6 && s.frames == 8 && s.drains && p.events == (uintptr_t)events[1]);
    assert(buf[0] == 16384 && buf[7] == -8192 && buf[8] == 32767 && buf[15] == -32768 && buf[16] == 123);

    p.position = 108;
    p.frames = 4;
    p.volume = -2000;
    assert(!render_span(&b, &p));
    expect(&s, 6, 8, 1, 0x3c80);
    assert(s.count == 7 && p.events == (uintptr_t)events[6] && fabsf(s.gain - 0.1f) < 1e-6f);
    p.position = 112;
    p.frames = 1025; /* spans multiple float scratch buffers */
    p.volume = 4000;
    buf[2050] = 456;
    assert(!render_span(&b, &p));
    expect(&s, 7, 12, 0, 0x20d0);
    assert(s.count == 8 && s.frames == 1037 && p.events == (uintptr_t)events[7]);
    assert(s.gain == 10 && b.boost == 10 && buf[2049] == INT16_MIN && buf[2050] == 456);
    assert(pcm16(NAN) == 0 && pcm16(INFINITY) == INT16_MAX && pcm16(-INFINITY) == INT16_MIN);
    for (i = 0; i < sizeof(events) / sizeof(events[0]); ++i) free(events[i]);
    free(sx);
    return 0;
}
