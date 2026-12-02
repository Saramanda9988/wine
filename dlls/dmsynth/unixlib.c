/* DirectMusic Unix synthesis. Copyright 2026 Umeshu Contributors.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#if 0
#pragma makedep unix
#endif

#include "config.h"
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "wine/unixlib.h"
#include "wine/debug.h"
#include "midi_render.h"

WINE_DEFAULT_DEBUG_CHANNEL(dmsynth);

#define UMESHU_MIDI_ABI_VERSION 1u

static void *open_library(void)
{
    const char *dir = getenv("WINEUNIXLIBDIR");
    void *library = NULL;
    if (dir && *dir)
    {
        char path[4096];
        int n = snprintf(path, sizeof(path), "%s/libumeshu_midi.so", dir);
        if (n > 0 && (size_t)n < sizeof(path)) library = dlopen(path, RTLD_LOCAL | RTLD_NOW);
    }
    if (!library) library = dlopen("libumeshu_midi.so", RTLD_LOCAL | RTLD_NOW);
#ifdef __APPLE__
    if (!library) library = dlopen("libumeshu_midi.dylib", RTLD_LOCAL | RTLD_NOW);
#endif
    return library;
}

static NTSTATUS open_synth(void *args)
{
    const char *enabled = getenv("UMESHU_DMSYNTH_NATIVE"), *bank = getenv("UMESHU_MIDI_SOUNDFONT");
    int32_t (*create)(const char *, uint32_t, uint32_t, umeshu_midi_synth **);
    uint32_t (*version)(void);
    struct midi_open_params p;
    struct backend *b;

    memcpy(&p, args, sizeof(p));
    if ((enabled && !strcmp(enabled, "0")) || !bank || !*bank) return STATUS_NOT_SUPPORTED;
    if (!(b = calloc(1, sizeof(*b)))) return STATUS_NO_MEMORY;
    if (!(b->library = open_library())) goto failed;
    version = dlsym(b->library, "umeshu_midi_abi_version");
    if (!version || version() != UMESHU_MIDI_ABI_VERSION) goto failed;
    create = dlsym(b->library, "umeshu_midi_synth_new");
    b->free = dlsym(b->library, "umeshu_midi_synth_free");
    b->short_msg = dlsym(b->library, "umeshu_midi_short_msg");
    b->sysex = dlsym(b->library, "umeshu_midi_sysex");
    b->reset = dlsym(b->library, "umeshu_midi_reset");
    b->render = dlsym(b->library, "umeshu_midi_render_f32");
    b->set_gain = dlsym(b->library, "umeshu_midi_set_gain");
    if (!create || !b->free || !b->short_msg || !b->sysex || !b->reset || !b->render || !b->set_gain) goto failed;
    if (create(bank, p.rate, p.groups, &b->synth)) goto failed;
    b->volume = INT32_MIN;
    p.handle = (uintptr_t)b;
    memcpy(args, &p, sizeof(p));
    return STATUS_SUCCESS;

failed:
    TRACE("Native MIDI backend or bank unavailable, using FluidSynth\n");
    if (b->library) dlclose(b->library);
    free(b);
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS close_synth(void *args)
{
    struct backend *b;
    uint64_t handle;
    memcpy(&handle, args, sizeof(handle));
    b = (void *)(uintptr_t)handle;
    b->free(b->synth);
    dlclose(b->library);
    free(b);
    return STATUS_SUCCESS;
}

static NTSTATUS render_synth(void *args)
{
    struct midi_render_params p;
    NTSTATUS status;

    memcpy(&p, args, sizeof(p));
    status = render_span((void *)(uintptr_t)p.handle, &p) ? STATUS_UNSUCCESSFUL : STATUS_SUCCESS;
    if (status && p.frames) memset((void *)(uintptr_t)p.buffer, 0, (size_t)p.frames * 2 * sizeof(int16_t));
    memcpy(args, &p, sizeof(p));
    return status;
}

C_ASSERT(sizeof(struct midi_event) == 32 && offsetof(struct midi_event, sysex) == 32);
C_ASSERT(sizeof(struct midi_download) == 16);
C_ASSERT(sizeof(struct midi_open_params) == 16);
C_ASSERT(sizeof(struct midi_render_params) == 48);

const unixlib_entry_t __wine_unix_call_funcs[] = {open_synth, close_synth, render_synth};
C_ASSERT(ARRAYSIZE(__wine_unix_call_funcs) == midi_call_count);
#ifdef _WIN64
const unixlib_entry_t __wine_unix_call_wow64_funcs[] = {open_synth, close_synth, render_synth};
C_ASSERT(ARRAYSIZE(__wine_unix_call_wow64_funcs) == midi_call_count);
#endif
