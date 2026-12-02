/* PE ownership of DirectMusic buffers and download handles.
 * Copyright 2026 Umeshu Contributors. SPDX-License-Identifier: LGPL-2.1-or-later */
#include "dmsynth_private.h"
#include "native.h"
#include "wine/unixlib.h"

C_ASSERT(sizeof(struct midi_event) == 32 && offsetof(struct midi_event, sysex) == 32);
C_ASSERT(sizeof(struct midi_download) == 16);
C_ASSERT(sizeof(struct midi_open_params) == 16);
C_ASSERT(sizeof(struct midi_render_params) == 48);

static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static BOOL unix_ready;

static BOOL CALLBACK init_unix(INIT_ONCE *once, void *param, void **ctx)
{
    unix_ready = !__wine_init_unix_call();
    return TRUE;
}

BOOL native_open(struct native_synth *s, DWORD rate, DWORD groups)
{
    struct midi_open_params p = {.rate = rate, .groups = groups};
    InitOnceExecuteOnce(&once, init_unix, NULL, NULL);
    if (!unix_ready || WINE_UNIX_CALL(midi_open, &p)) return FALSE;
    s->handle = p.handle;
    return TRUE;
}

static void discard_events(struct native_synth *s, uint64_t first_to_keep)
{
    while (s->queue.head != first_to_keep)
    {
        struct midi_event *e = (void *)(uintptr_t)s->queue.head;
        s->queue.head = e->next;
        free(e);
    }
    if (!s->queue.head) s->queue.tail = NULL;
}

void native_close(struct native_synth *s)
{
    if (s->handle) WINE_UNIX_CALL(midi_close, &s->handle);
    s->handle = 0;
    discard_events(s, 0);
}

static void free_downloads(uint64_t head)
{
    while (head)
    {
        struct midi_download *d = (void *)(uintptr_t)head;
        head = d->next;
        free(d);
    }
}

void native_destroy(struct native_synth *s)
{
    native_close(s);
    free_downloads(s->instruments);
    free_downloads(s->waves);
}

HRESULT native_download(struct native_synth *s, const DMUS_DOWNLOADINFO *info, HANDLE *handle)
{
    struct midi_download *d;
    DWORD offset, patch = 0;
    uint64_t *head;

    if (!info->dwNumOffsetTableEntries || info->cbSize < sizeof(*info) ||
        info->dwNumOffsetTableEntries > (info->cbSize - sizeof(*info)) / sizeof(offset)) return DMUS_E_BADOFFSETTABLE;
    memcpy(&offset, info + 1, sizeof(offset));
    if (offset != sizeof(*info) + info->dwNumOffsetTableEntries * sizeof(offset)) return DMUS_E_BADOFFSETTABLE;
    if (info->dwDLType == DMUS_DOWNLOADINFO_WAVE) head = &s->waves;
    else
    {
        const DMUS_INSTRUMENT *instrument;
        if (offset > info->cbSize || sizeof(*instrument) > info->cbSize - offset) return DMUS_E_BADOFFSETTABLE;
        instrument = (const DMUS_INSTRUMENT *)((const BYTE *)info + offset);
        patch = instrument->ulPatch;
        head = &s->instruments;
    }
    if (!(d = calloc(1, sizeof(*d)))) return E_OUTOFMEMORY;
    d->patch = patch;
    d->next = *head;
    *head = (uintptr_t)d;
    *handle = d;
    return S_OK;
}

static BOOL remove_download(uint64_t *link, HANDLE handle)
{
    while (*link)
    {
        struct midi_download *d = (void *)(uintptr_t)*link;
        if (d == handle)
        {
            *link = d->next;
            free(d);
            return TRUE;
        }
        link = &d->next;
    }
    return FALSE;
}

BOOL native_unload(struct native_synth *s, HANDLE handle, BOOL *wave)
{
    *wave = FALSE;
    if (remove_download(&s->instruments, handle)) return TRUE;
    return (*wave = remove_download(&s->waves, handle));
}

static HRESULT parse_buffer(struct midi_queue *queue, IDirectMusicSynthSink *sink, DWORD groups,
        REFERENCE_TIME time, const BYTE *buffer, DWORD size)
{
    if (!sink) return DMUS_E_NOSYNTHSINK;
    if (size && !buffer) return E_POINTER;
    while (size)
    {
        DMUS_EVENTHEADER h;
        struct midi_event *e;
        const BYTE *data;
        uint64_t step;
        DWORD group, sysex_size;
        LONGLONG position;
        HRESULT hr;

        if (size < sizeof(h)) return E_INVALIDARG;
        memcpy(&h, buffer, sizeof(h));
        step = (sizeof(h) + (uint64_t)h.cbEvent + 7) & ~(uint64_t)7;
        if (step > size) return E_INVALIDARG;
        data = buffer + sizeof(h);
        buffer += (size_t)step;
        size -= (DWORD)step;
        /* DirectMusic groups start at one. Accept zero as the default group. */
        group = h.dwChannelGroup ? h.dwChannelGroup - 1 : 0;
        if (group >= groups || !h.cbEvent) continue;
        sysex_size = (h.dwFlags & DMUS_EVENT_STRUCTURED) ? 0 : h.cbEvent;
        if (sysex_size ? data[0] != 0xf0 : h.cbEvent > 3) continue;
        if ((h.rtDelta > 0 && time > INT64_MAX - h.rtDelta) ||
            (h.rtDelta < 0 && time < INT64_MIN - h.rtDelta)) return E_INVALIDARG;
        if (FAILED(hr = IDirectMusicSynthSink_RefTimeToSample(sink, time + h.rtDelta, &position))) return hr;
        if ((uint64_t)sysex_size + sizeof(*e) > SIZE_MAX) return E_OUTOFMEMORY;
        if (!(e = calloc(1, sizeof(*e) + sysex_size))) return E_OUTOFMEMORY;
        e->position = position;
        e->group = group;
        if ((e->sysex_size = sysex_size)) memcpy(e->sysex, data, sysex_size);
        else memcpy(&e->msg, data, h.cbEvent);
        midi_queue_insert(queue, e);
    }
    return S_OK;
}

HRESULT native_play(struct native_synth *s, IDirectMusicSynthSink *sink, DWORD groups,
        REFERENCE_TIME time, const BYTE *buffer, DWORD size)
{
    struct midi_queue pending = {0};
    HRESULT hr = parse_buffer(&pending, sink, groups, time, buffer, size);
    /* Publish only complete buffers. A caller may retry a failed conversion. */
    while (pending.head)
    {
        struct midi_event *e = (void *)(uintptr_t)pending.head;
        pending.head = e->next;
        if (SUCCEEDED(hr)) midi_queue_insert(&s->queue, e);
        else free(e);
    }
    return hr;
}

HRESULT native_render(struct native_synth *s, short *buffer, DWORD frames, LONGLONG position, LONG volume)
{
    struct midi_render_params p = {.handle = s->handle, .buffer = (uintptr_t)buffer, .events = s->queue.head,
            .instruments = s->instruments, .position = position, .frames = frames, .volume = volume};
    NTSTATUS status;
    if (frames && !buffer) return E_POINTER;
    if ((uint64_t)frames * 2 * sizeof(*buffer) > SIZE_MAX) return E_INVALIDARG;
    status = WINE_UNIX_CALL(midi_render, &p);
    discard_events(s, p.events);
    return status ? E_FAIL : S_OK;
}
