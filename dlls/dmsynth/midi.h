/* Copyright 2026 Umeshu Contributors. SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef __WINE_DMSYNTH_MIDI_H
#define __WINE_DMSYNTH_MIDI_H

#include <stdint.h>

/* PE owns these lists and keeps them locked throughout render. Guest addresses
 * are zero-extended, including the links, so WoW64 uses the same layout. */
struct midi_event
{
    uint64_t next;
    int64_t position;
    uint32_t group, msg;
    uint32_t sysex_size, reserved;
    uint8_t sysex[];
};

struct midi_queue
{
    uint64_t head;
    struct midi_event *tail;
};

/* Insertion after equal positions preserves submission order across buffers. */
static inline void midi_queue_insert(struct midi_queue *q, struct midi_event *e)
{
    uint64_t *link = &q->head;
    if (q->tail && q->tail->position <= e->position) link = &q->tail->next;
    else while (*link)
    {
        struct midi_event *next = (void *)(uintptr_t)*link;
        if (next->position > e->position) break;
        link = &next->next;
    }
    e->next = *link;
    *link = (uintptr_t)e;
    if (!e->next) q->tail = e;
}

struct midi_download
{
    uint64_t next;
    uint32_t patch, reserved;
};

struct midi_open_params
{
    uint64_t handle;
    uint32_t rate, groups;
};

struct midi_render_params
{
    uint64_t handle, buffer, events, instruments;
    int64_t position;
    uint32_t frames;
    int32_t volume;  /* hundredths of a dB */
};

enum midi_call { midi_open, midi_close, midi_render, midi_call_count };

#endif
