/* Copyright 2026 Umeshu Contributors. SPDX-License-Identifier: LGPL-2.1-or-later */
#include "midi.h"

struct native_synth
{
    uint64_t handle, instruments, waves;
    struct midi_queue queue;
};

BOOL native_open(struct native_synth *s, DWORD rate, DWORD groups);
void native_close(struct native_synth *s);
void native_destroy(struct native_synth *s);
HRESULT native_play(struct native_synth *s, IDirectMusicSynthSink *sink, DWORD groups,
        REFERENCE_TIME time, const BYTE *buffer, DWORD size);
HRESULT native_render(struct native_synth *s, short *buffer, DWORD frames, LONGLONG position, LONG volume);
HRESULT native_download(struct native_synth *s, const DMUS_DOWNLOADINFO *info, HANDLE *handle);
BOOL native_unload(struct native_synth *s, HANDLE handle, BOOL *wave);
