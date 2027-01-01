/* Native MIDI output for Android.
 * Copyright 2026 Umeshu Contributors
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or (at
 * your option) any later version.
 */
#if 0
#pragma makedep unix
#endif

#include <aaudio/AAudio.h>
#include <dlfcn.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "winternl.h"
#include "mmddk.h"
#include "wine/debug.h"
#include "../mmdevapi/unixlib.h"
#include "umeshu_guest_media.h"
#include "midi.h"

WINE_DEFAULT_DEBUG_CHANNEL(aaudio);

#define UMESHU_MIDI_ABI_VERSION 1u
typedef struct umeshu_midi_synth umeshu_midi_synth;
static struct
{
    uint32_t (*abi_version)(void);
    int32_t (*synth_new)(const char *, uint32_t, uint32_t, umeshu_midi_synth **);
    void (*synth_free)(umeshu_midi_synth *);
    int32_t (*short_msg)(umeshu_midi_synth *, uint32_t, uint32_t);
    int32_t (*sysex)(umeshu_midi_synth *, uint32_t, const uint8_t *, uint32_t);
    int32_t (*reset)(umeshu_midi_synth *);
    int32_t (*render_f32)(umeshu_midi_synth *, float *, uint32_t);
    int32_t (*set_gain)(umeshu_midi_synth *, float);
} api;
static pthread_once_t probe_once = PTHREAD_ONCE_INIT;
static char *soundfont;

static void probe(void)
{
    const char *bank = getenv("UMESHU_MIDI_SOUNDFONT"), *dir = getenv("WINEUNIXLIBDIR");
    const char *enable = getenv("UMESHU_MIDI_NATIVE");
    static const char *const names[] = {"libumeshu_midi.so",
#ifdef __APPLE__
                                        "libumeshu_midi.dylib",
#endif
    };
    struct stat st;
    char path[PATH_MAX];
    void *lib = NULL;
    unsigned int i;
    int n;

    if ((enable && !strcmp(enable, "0")) || !bank || !*bank || stat(bank, &st) ||
        !S_ISREG(st.st_mode) || access(bank, R_OK)) return;
    if (dir && *dir) for (i = 0; !lib && i < ARRAY_SIZE(names); ++i)
    {
        n = snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        if (n > 0 && (size_t)n < sizeof(path)) lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    }
    for (i = 0; !lib && i < ARRAY_SIZE(names); ++i) lib = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (!lib) return;
#define LOAD(name) if (!(api.name = dlsym(lib, "umeshu_midi_" #name))) goto failed
    LOAD(abi_version);
    if (api.abi_version() != UMESHU_MIDI_ABI_VERSION) goto failed;
    LOAD(synth_new);
    LOAD(synth_free);
    LOAD(short_msg);
    LOAD(sysex);
    LOAD(reset);
    LOAD(render_f32);
    LOAD(set_gain);
#undef LOAD
    if ((soundfont = strdup(bank))) return; /* Pin the ABI, not the bank, across opens. */
failed:
    WARN("Cannot initialize native MIDI ABI\n");
    dlclose(lib);
}

/* Control calls serialize. The render callback takes no driver lock. close()
 * quiesces both AAudio callbacks before synth or stream state can be reused. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static umeshu_midi_synth *synth;
static AAudioStream *output;
static unsigned int rate, period_frames;
static aaudio_performance_mode_t mode;
static struct notify_context client;
static umeshu_guest_media_owner midi_guest_owner;
static BYTE running_status;
static atomic_uint volume = 0xffffffff;

/* The error callback must not take lock (close can be waiting for it). */
static pthread_mutex_t event_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t event = PTHREAD_COND_INITIALIZER;
static BOOL quit;
static aaudio_result_t stream_error;

static UINT result(int32_t status)
{
    switch (status)
    {
    case 0: return MMSYSERR_NOERROR;
    case -1: return MMSYSERR_INVALPARAM;
    case -2: return MMSYSERR_NOTSUPPORTED;
    default: return MMSYSERR_ERROR;
    }
}

static UINT set_volume(DWORD value)
{
    UINT err = 0, peak = max(LOWORD(value), HIWORD(value));
    if (synth) err = result(api.set_gain(synth, peak / 65535.0f));
    if (!err) atomic_store(&volume, value);
    return err;
}

static aaudio_data_callback_result_t render(AAudioStream *stream, void *user, void *buffer, int32_t frames)
{
    float *samples = buffer, scale;
    DWORD vol = atomic_load(&volume);
    UINT left = LOWORD(vol), right = HIWORD(vol);
    int32_t i;

    if (api.render_f32(synth, samples, frames)) memset(buffer, 0, (size_t)frames * 2 * sizeof(float));
    else if (left != right) /* The louder side is already scaled by set_gain(). */
    {
        scale = (float)min(left, right) / max(left, right);
        if (left > right) ++samples;
        for (i = 0; i < frames; ++i) samples[2 * i] *= scale;
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

static void disconnected(AAudioStream *stream, void *user, aaudio_result_t error)
{
    pthread_mutex_lock(&event_lock);
    stream_error = error;
    pthread_cond_signal(&event);
    pthread_mutex_unlock(&event_lock);
}

static void close_output(void)
{
    if (output)
    {
        AAudioStream_requestStop(output);
        AAudioStream_close(output);
        output = NULL;
    }
    pthread_mutex_lock(&event_lock);
    stream_error = AAUDIO_OK;
    pthread_mutex_unlock(&event_lock);
}

static UINT start_output(void)
{
    AAudioStreamBuilder *builder;
    aaudio_result_t ret;

    if ((ret = AAudio_createStreamBuilder(&builder)) == AAUDIO_OK)
    {
        AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
#if __ANDROID_API__ >= 28
        AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
        AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_MUSIC);
#endif
        AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(builder, 2);
        AAudioStreamBuilder_setSampleRate(builder, rate);
        AAudioStreamBuilder_setFramesPerDataCallback(builder, period_frames);
        AAudioStreamBuilder_setDataCallback(builder, render, NULL);
        AAudioStreamBuilder_setErrorCallback(builder, disconnected, NULL);
        AAudioStreamBuilder_setPerformanceMode(builder, mode);
        if ((ret = AAudioStreamBuilder_openStream(builder, &output)) != AAUDIO_OK && mode != AAUDIO_PERFORMANCE_MODE_NONE)
        {
            AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
            ret = AAudioStreamBuilder_openStream(builder, &output);
        }
        AAudioStreamBuilder_delete(builder);
        if (ret == AAUDIO_OK) ret = AAudioStream_requestStart(output);
    }
    if (ret == AAUDIO_OK) return MMSYSERR_NOERROR;
    WARN("Cannot start MIDI output: %s\n", AAudio_convertResultToText(ret));
    close_output();
    return MMSYSERR_ERROR;
}

static void close_device(void)
{
    close_output();
    if (synth) api.synth_free(synth);
    synth = NULL;
    running_status = 0;
    umeshu_guest_media_owner_bind(&midi_guest_owner, NULL);
}

NTSTATUS aaudio_midi_init(void *args)
{
    struct midi_init_params *p = args;
    pthread_once(&probe_once, probe);
    pthread_mutex_lock(&event_lock);
    quit = !soundfont;
    pthread_mutex_unlock(&event_lock);
    *p->err = DRV_SUCCESS;
    return STATUS_SUCCESS;
}

NTSTATUS aaudio_midi_release(void *args)
{
    pthread_mutex_lock(&lock);
    close_device();
    pthread_mutex_lock(&event_lock);
    quit = TRUE;
    pthread_cond_signal(&event);
    pthread_mutex_unlock(&event_lock);
    pthread_mutex_unlock(&lock);
    return STATUS_SUCCESS;
}

/* All client notifications are synchronous. Use mmdevapi's existing MIDI
 * waiter for route changes; it sleeps indefinitely when there is no work. */
NTSTATUS aaudio_midi_notify_wait(void *args)
{
    struct midi_notify_wait_params *p = args;
    BOOL recover;

    for (;;)
    {
        pthread_mutex_lock(&event_lock);
        while (!quit && !stream_error) pthread_cond_wait(&event, &event_lock);
        *p->quit = quit;
        pthread_mutex_unlock(&event_lock);
        if (*p->quit) break;

        pthread_mutex_lock(&lock);
        pthread_mutex_lock(&event_lock);
        /* Another Wine thread could have already closed the failed stream. */
        recover = !quit && stream_error;
        pthread_mutex_unlock(&event_lock);
        if (recover)
        {
            close_output();
            start_output(); /* Preserve voices and controllers on the new route. */
        }
        pthread_mutex_unlock(&lock);
    }
    return STATUS_SUCCESS;
}

static void notify(struct notify_context *n, WORD msg, UINT_PTR param)
{
    *n = client;
    n->msg = msg;
    n->param_1 = param;
}

static UINT open_device(const MIDIOPENDESC *desc, UINT flags, struct notify_context *n)
{
    umeshu_midi_synth *new_synth;
    UINT err;

    if (!desc) return MMSYSERR_INVALPARAM;
    if (synth) return MMSYSERR_ALLOCATED;
    if (flags & ~CALLBACK_TYPEMASK) return MMSYSERR_INVALFLAG;
    aaudio_midi_get_settings(&rate, &period_frames, &mode);
    if ((err = result(api.synth_new(soundfont, rate, 1, &new_synth)))) return err;
    synth = new_synth;
    if ((err = set_volume(atomic_load(&volume))) || (err = start_output()))
    {
        close_device();
        return err;
    }
    client = (struct notify_context){.send_notify = TRUE, .flags = HIWORD(flags),
        .callback = desc->dwCallback, .device = desc->hMidi, .instance = desc->dwInstance};
    notify(n, MOM_OPEN, 0);
    return MMSYSERR_NOERROR;
}

static UINT short_message(DWORD msg)
{
    BYTE status = msg;
    UINT err;

    if (!(status & 0x80))
    {
        if (!running_status) return MMSYSERR_INVALPARAM;
        msg = (msg << 8) | running_status;
    }
    else if (status < 0xf0) running_status = status;
    else if (status < 0xf8) running_status = 0; /* Realtime messages do not cancel it. */
    err = result(api.short_msg(synth, 0, msg & 0xffffff));
    /* Clock, transport and other system messages need not produce sound. */
    if (err == MMSYSERR_NOTSUPPORTED && status > 0xf0 && status != 0xf7) return MMSYSERR_NOERROR;
    return err;
}

static UINT header_message(UINT msg, MIDIHDR *hdr, UINT_PTR size, struct notify_context *n)
{
    const uint8_t *data;
    UINT err;
    if (!hdr || size < offsetof(MIDIHDR, dwOffset) || !(data = (const uint8_t *)hdr->lpData))
        return MMSYSERR_INVALPARAM;
    if (msg == MODM_PREPARE)
    {
        if (!(hdr->dwFlags & MHDR_PREPARED))
        {
            hdr->lpNext = NULL;
            hdr->dwFlags = (hdr->dwFlags & ~(MHDR_DONE | MHDR_INQUEUE)) | MHDR_PREPARED;
        }
        return MMSYSERR_NOERROR;
    }
    if (!(hdr->dwFlags & MHDR_PREPARED)) return msg == MODM_UNPREPARE ? MMSYSERR_NOERROR : MIDIERR_UNPREPARED;
    if (hdr->dwFlags & MHDR_INQUEUE) return MIDIERR_STILLPLAYING;
    if (msg == MODM_UNPREPARE)
    {
        hdr->dwFlags &= ~MHDR_PREPARED;
        return MMSYSERR_NOERROR;
    }
    if (hdr->dwBufferLength < 2 || data[0] != 0xf0 || data[hdr->dwBufferLength - 1] != 0xf7)
        return MMSYSERR_INVALPARAM;
    if (!output) return MMSYSERR_ERROR;
    running_status = 0;
    err = result(api.sysex(synth, 0, data, hdr->dwBufferLength));
    /* A receiver may ignore well-formed SysEx for a different device. */
    if (err && err != MMSYSERR_NOTSUPPORTED) return err;
    hdr->dwFlags |= MHDR_DONE; /* Synchronously consumed; never owns/queues a header. */
    notify(n, MOM_DONE, (UINT_PTR)hdr);
    return MMSYSERR_NOERROR;
}

static UINT dispatch(const struct midi_out_message_params *p)
{
    static const MIDIOUTCAPSW caps = {MM_MICROSOFT, 27 /* MM_MSFT_GENERIC_MIDISYNTH */, 0x0100,
        u"Microsoft GS Wavetable Synth", MOD_SWSYNTH, 32, 32, 0xffff, MIDICAPS_VOLUME | MIDICAPS_LRVOLUME};
    UINT err;

    p->notify->send_notify = FALSE;
    pthread_once(&probe_once, probe);
    if (p->msg == MODM_GETNUMDEVS) return !!soundfont;
    if (!soundfont) return MMSYSERR_NOTSUPPORTED;
    if (p->dev_id) return MMSYSERR_BADDEVICEID;
    switch (p->msg)
    {
    case DRVM_INIT: case DRVM_ENABLE: case DRVM_DISABLE: case DRVM_EXIT:
        return MMSYSERR_NOERROR;
    case MODM_GETDEVCAPS:
        if (!p->param_1) return MMSYSERR_INVALPARAM;
        memcpy((void *)p->param_1, &caps, min(p->param_2, sizeof(caps)));
        return MMSYSERR_NOERROR;
    case MODM_GETVOLUME:
        if (!p->param_1) return MMSYSERR_INVALPARAM;
        *(DWORD *)p->param_1 = atomic_load(&volume);
        return MMSYSERR_NOERROR;
    case MODM_SETVOLUME:
        return set_volume(p->param_1);
    case MODM_OPEN:
        return open_device((const MIDIOPENDESC *)p->param_1, p->param_2, p->notify);
    }
    if (!synth) return MMSYSERR_INVALHANDLE;
    switch (p->msg)
    {
    case MODM_CLOSE:
        close_device();
        notify(p->notify, MOM_CLOSE, 0);
        return MMSYSERR_NOERROR;
    case MODM_DATA:
        return output ? short_message(p->param_1) : MMSYSERR_ERROR;
    case MODM_PREPARE: case MODM_UNPREPARE: case MODM_LONGDATA:
        return header_message(p->msg, (MIDIHDR *)p->param_1, p->param_2, p->notify);
    case MODM_RESET:
        running_status = 0;
        if ((err = result(api.reset(synth)))) return err;
        return set_volume(atomic_load(&volume));
    default:
        return MMSYSERR_NOTSUPPORTED;
    }
}

NTSTATUS aaudio_midi_out_message(void *args)
{
    struct midi_out_message_params *p = args;
    pthread_mutex_lock(&lock);
    *p->err = dispatch(p);
    pthread_mutex_unlock(&lock);
    return STATUS_SUCCESS;
}

#ifdef _WIN64
struct midi_hdr32
{
    UINT data, length, recorded, user, flags, next, reserved, offset, reserved2[8];
};
struct notify_context32
{
    BOOL send_notify;
    WORD dev_id, msg;
    UINT param_1, param_2, callback, flags, device, instance;
};

NTSTATUS aaudio_wow64_midi_out_message(void *args)
{
    struct { UINT dev_id, msg, user, param_1, param_2, err, notify; } *p = args;
    umeshu_guest_layout_v1 layout;
    void *err_ptr = NULL, *notify_ptr = NULL;
    struct notify_context32 *n32;
    struct notify_context n;
    struct midi_out_message_params native;
    struct { UINT device, callback, instance; } *desc32 = NULL;
    struct midi_hdr32 *hdr32 = NULL;
    MIDIOPENDESC desc;
    MIDIHDR hdr;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;
    if ((gst = umeshu_guest_media_decode_required32(&layout, p->err, sizeof(UINT), &err_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, p->notify, sizeof(*n32), &notify_ptr)) != UMESHU_GUEST_OK)
        return umeshu_guest_media_status_to_nt(gst);

    n32 = notify_ptr;
    memset(&n, 0, sizeof(n));
    native.dev_id = p->dev_id;
    native.msg = p->msg;
    native.user = p->user;
    native.param_1 = p->param_1;
    native.param_2 = p->param_2;
    native.err = err_ptr;
    native.notify = &n;

    pthread_mutex_lock(&lock);
    n32->send_notify = FALSE;

    if (synth && midi_guest_owner.active &&
        (p->msg == MODM_CLOSE || p->msg == MODM_DATA || p->msg == MODM_PREPARE ||
         p->msg == MODM_UNPREPARE || p->msg == MODM_LONGDATA || p->msg == MODM_RESET))
    {
        status = umeshu_guest_media_owner_check(&midi_guest_owner, &layout);
        if (status)
        {
            *native.err = MMSYSERR_INVALHANDLE;
            pthread_mutex_unlock(&lock);
            return status;
        }
    }

    switch (p->msg)
    {
    case MODM_GETDEVCAPS:
        if (p->param_1)
        {
            void *caps_ptr = NULL;
            uint64_t cap_len = p->param_2 < sizeof(MIDIOUTCAPSW) ? p->param_2 : sizeof(MIDIOUTCAPSW);

            gst = umeshu_guest_media_decode_required32(&layout, p->param_1, cap_len ? cap_len : 1u, &caps_ptr);
            if (gst != UMESHU_GUEST_OK)
            {
                *native.err = MMSYSERR_INVALPARAM;
                pthread_mutex_unlock(&lock);
                return umeshu_guest_media_status_to_nt(gst);
            }
            native.param_1 = (UINT_PTR)caps_ptr;
        }
        break;
    case MODM_GETVOLUME:
        if (p->param_1)
        {
            void *vol_ptr = NULL;

            gst = umeshu_guest_media_decode_required32(&layout, p->param_1, sizeof(DWORD), &vol_ptr);
            if (gst != UMESHU_GUEST_OK)
            {
                *native.err = MMSYSERR_INVALPARAM;
                pthread_mutex_unlock(&lock);
                return umeshu_guest_media_status_to_nt(gst);
            }
            native.param_1 = (UINT_PTR)vol_ptr;
        }
        break;
    case MODM_OPEN:
        if (!p->param_1)
        {
            native.param_1 = 0;
            break;
        }
        {
            void *desc_ptr = NULL;

            gst = umeshu_guest_media_decode_required32(&layout, p->param_1, sizeof(*desc32), &desc_ptr);
            if (gst != UMESHU_GUEST_OK)
            {
                *native.err = MMSYSERR_INVALPARAM;
                pthread_mutex_unlock(&lock);
                return umeshu_guest_media_status_to_nt(gst);
            }
            desc32 = desc_ptr;
        }
        memset(&desc, 0, sizeof(desc));
        desc.hMidi = ULongToHandle(desc32->device);
        desc.dwCallback = desc32->callback;
        desc.dwInstance = desc32->instance;
        native.param_1 = (UINT_PTR)&desc;
        break;
    case MODM_PREPARE:
    case MODM_UNPREPARE:
    case MODM_LONGDATA:
        native.param_1 = 0;
        if (!p->param_1 || p->param_2 < offsetof(struct midi_hdr32, offset)) break;
        {
            void *hdr_ptr = NULL, *data_ptr = NULL;

            gst = umeshu_guest_media_decode_required32(&layout, p->param_1,
                                                       offsetof(struct midi_hdr32, offset), &hdr_ptr);
            if (gst != UMESHU_GUEST_OK)
            {
                *native.err = MMSYSERR_INVALPARAM;
                pthread_mutex_unlock(&lock);
                return umeshu_guest_media_status_to_nt(gst);
            }
            hdr32 = hdr_ptr;
            if (hdr32->data)
            {
                uint64_t data_len = hdr32->length ? (uint64_t)hdr32->length : 1u;

                gst = umeshu_guest_media_decode_required32(&layout, hdr32->data, data_len, &data_ptr);
                if (gst != UMESHU_GUEST_OK)
                {
                    *native.err = MMSYSERR_INVALPARAM;
                    pthread_mutex_unlock(&lock);
                    return umeshu_guest_media_status_to_nt(gst);
                }
            }
            memset(&hdr, 0, sizeof(hdr));
            hdr.lpData = data_ptr;
            hdr.dwBufferLength = hdr32->length;
            hdr.dwFlags = hdr32->flags;
            hdr.lpNext = NULL;
            native.param_1 = (UINT_PTR)&hdr;
            native.param_2 = sizeof(hdr);
        }
        break;
    }

    *native.err = dispatch(&native);
    if (p->msg == MODM_OPEN && !*native.err)
        umeshu_guest_media_owner_bind(&midi_guest_owner, &layout);
    if (hdr32 && !*native.err)
    {
        hdr32->flags = hdr.dwFlags;
        if (p->msg == MODM_PREPARE) hdr32->next = 0;
    }
    n32->send_notify = n.send_notify;
    if (n.send_notify)
        *n32 = (struct notify_context32){TRUE, n.dev_id, n.msg, n.msg == MOM_DONE ? p->param_1 : n.param_1,
            n.param_2, n.callback, n.flags, PtrToUlong(n.device), n.instance};
    pthread_mutex_unlock(&lock);
    return STATUS_SUCCESS;
}
#endif
