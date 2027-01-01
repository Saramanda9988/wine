/* Android AAudio render driver. WoW64 marshaling follows winepulse.drv.
 *
 * Copyright 2011-2012 Maarten Lankhorst
 * Copyright 2010-2011 Maarten Lankhorst for CodeWeavers
 * Copyright 2011 Andrew Eikum for CodeWeavers
 * Copyright 2022 Huw Davies
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#if 0
#pragma makedep unix
#endif

#include <aaudio/AAudio.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "winternl.h"
#include "initguid.h"
#include "midi.h"
#include "mmddk.h"
#include "ks.h"
#include "ksmedia.h"
#include "wine/debug.h"
#include "wine/unixlib.h"
#include "../mmdevapi/unixlib.h"
#include "umeshu_guest_media.h"
#include "pcm.h"
#include "wine/umeshu_audio_metrics.h"

WINE_DEFAULT_DEBUG_CHANNEL(aaudio);

typedef int (*android_log_print_fn)(int prio, const char *tag, const char *fmt, ...);
static android_log_print_fn p_android_log_print;
static pthread_once_t android_log_once = PTHREAD_ONCE_INIT;

static void resolve_android_log(void)
{
    void *fn = dlsym(RTLD_DEFAULT, "__android_log_print");
    if (!fn)
    {
        void *lib = dlopen("liblog.so", RTLD_LAZY | RTLD_LOCAL);
        if (lib) fn = dlsym(lib, "__android_log_print");
    }
    p_android_log_print = fn;
}

static void aaudio_diag_log(const char *fmt, ...)
{
    char buf[256];
    va_list ap;

    pthread_once(&android_log_once, resolve_android_log);
    if (!p_android_log_print) return;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    p_android_log_print(4 /* ANDROID_LOG_INFO */, "umeshu_aaudio", "%s", buf);
}

static const REFERENCE_TIME default_period = 100000, minimum_period = 50000;
static ULONG_PTR zero_bits;

static REFERENCE_TIME configured_default_period(void)
{
    const char *env = getenv("UMESHU_AUDIO_PERIOD_MS");
    if (env && env[0])
    {
        char *end = NULL;
        long ms = strtol(env, &end, 10);
        if (end != env && ms >= 5 && ms <= 40) return (REFERENCE_TIME)ms * 10000;
    }
    return default_period;
}

static REFERENCE_TIME configured_minimum_period(void)
{
    REFERENCE_TIME def = configured_default_period();
    return def < minimum_period ? def : minimum_period;
}

static unsigned int configured_mix_rate(void)
{
    const char *env = getenv("UMESHU_AUDIO_RATE");
    if (env && env[0])
    {
        char *end = NULL;
        long rate = strtol(env, &end, 10);
        if (end != env && (rate == 44100 || rate == 48000)) return (unsigned int)rate;
    }
    return 48000;
}

static aaudio_performance_mode_t configured_performance_mode(void)
{
    const char *env = getenv("UMESHU_AUDIO_MODE");
    if (env && env[0])
    {
        if (!strcmp(env, "low_latency")) return AAUDIO_PERFORMANCE_MODE_LOW_LATENCY;
        if (!strcmp(env, "power_saving")) return AAUDIO_PERFORMANCE_MODE_POWER_SAVING;
        if (!strcmp(env, "normal") || !strcmp(env, "none")) return AAUDIO_PERFORMANCE_MODE_NONE;
    }
    env = getenv("UMESHU_AUDIO_LOW_LATENCY");
    if (env && env[0] == '0' && env[1] == '\0')
        return AAUDIO_PERFORMANCE_MODE_NONE;
    if (env && env[0] == '1' && env[1] == '\0')
        return AAUDIO_PERFORMANCE_MODE_LOW_LATENCY;
    return AAUDIO_PERFORMANCE_MODE_LOW_LATENCY;
}

static int64_t monotonic_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int64_t record_cb_telemetry(_Atomic int64_t *last_cb_mono_ns,
                                   _Atomic uint64_t *cb_count,
                                   _Atomic int64_t *cb_dt_min_us,
                                   _Atomic int64_t *cb_dt_max_us)
{
    int64_t now_ns = monotonic_now_ns();
    int64_t prev_ns = atomic_exchange_explicit(last_cb_mono_ns, now_ns, memory_order_relaxed);
    if (prev_ns > 0 && now_ns >= prev_ns)
    {
        int64_t dt_us = (now_ns - prev_ns) / 1000;
        int64_t cur_min = atomic_load_explicit(cb_dt_min_us, memory_order_relaxed);
        int64_t cur_max = atomic_load_explicit(cb_dt_max_us, memory_order_relaxed);
        if (dt_us < cur_min)
            atomic_store_explicit(cb_dt_min_us, dt_us, memory_order_relaxed);
        if (dt_us > cur_max)
            atomic_store_explicit(cb_dt_max_us, dt_us, memory_order_relaxed);
    }
    atomic_fetch_add_explicit(cb_count, 1, memory_order_release);
    return now_ns;
}

static BOOL configured_mixer_enabled(void)
{
    const char *env = getenv("UMESHU_AUDIO_MIXER");
    if (env && env[0] == '0' && env[1] == '\0') return FALSE;
    return TRUE;
}

#define MAX_MIXER_BUSES 4
#define MAX_MIXER_STREAMS 64

struct stream;

struct mixer_bus
{
    pthread_mutex_t lock; /* Serializes AAudio stream lifecycle; never taken in data_callback. */
    AAudioStream *output;
    unsigned int rate;
    int32_t burst_frames;
    int32_t hw_buf_frames;
    unsigned int attached_count;
    unsigned int active_count;
    BOOL started;
    UINT64 device_base, device_position;
    _Atomic int invalid;
    _Atomic int disconnected;
    _Atomic unsigned int cb_active;
    _Atomic int32_t last_cb_frames;
    _Atomic int64_t last_cb_mono_ns;
    _Atomic uint64_t cb_count;
    _Atomic int64_t cb_dt_min_us;
    _Atomic int64_t cb_dt_max_us;
    BOOL slot_reserved[MAX_MIXER_STREAMS];
    struct stream *_Atomic slots[MAX_MIXER_STREAMS];
};

static pthread_mutex_t mixer_global_lock = PTHREAD_MUTEX_INITIALIZER;
static struct mixer_bus *mixer_buses[MAX_MIXER_BUSES];

struct stream
{
    pthread_mutex_t lock; /* Serializes Wine calls and AAudio stream control. */
    pthread_cond_t wake_cond;
    BOOL wake_cond_init;
    AAudioStream *output; /* NULL when routed through a shared mixer_bus. */
    struct mixer_bus *bus;
    unsigned int bus_slot;
    aaudio_format_t format;
    enum pcm_format client_format;
    unsigned int output_align;
    aaudio_channel_mask_t channel_mask;
    HANDLE event;
    HANDLE timer_thread;
    REFERENCE_TIME period;
    unsigned int rate, channels, align, capacity, reserved, burst_frames;
    DWORD flags;
    UINT64 device_base, device_position, reported_underruns, last_reported_frames;
    BOOL started, invalid, quit;
    BYTE *local_buffer, *wrap_buffer;
    umeshu_guest_media_owner guest_owner;

    /* One producer (ReleaseBuffer), one consumer (the AAudio callback).
     * Publish samples before advancing written, and finish copying before
     * advancing played. Only Reset, with the callback stopped, rewinds them. */
    _Atomic UINT64 written, played, underruns;
    _Atomic int64_t played_cb_ns;
    _Atomic float gain[8];
    _Atomic int disconnected;
    _Atomic int active; /* 1 when stream is started on its shared mixer_bus. */
    _Atomic int32_t last_cb_frames;
    _Atomic int64_t last_cb_mono_ns;
    _Atomic uint64_t cb_count;
    _Atomic int64_t cb_dt_min_us;
    _Atomic int64_t cb_dt_max_us;
};

C_ASSERT(__atomic_always_lock_free(sizeof(UINT64), 0));
C_ASSERT(__atomic_always_lock_free(sizeof(int64_t), 0));
C_ASSERT(__atomic_always_lock_free(sizeof(int32_t), 0));
C_ASSERT(__atomic_always_lock_free(sizeof(float), 0));
C_ASSERT(__atomic_always_lock_free(sizeof(struct stream *), 0));

static BOOL stream_is_invalid(const struct stream *s)
{
    return s->invalid || (s->bus && atomic_load_explicit(&s->bus->invalid, memory_order_acquire));
}

static struct stream *get_stream(stream_handle handle)
{
    return (struct stream *)(UINT_PTR)handle;
}

static NTSTATUS finish(struct stream *s, HRESULT *result, HRESULT hr)
{
    *result = hr;
    pthread_mutex_unlock(&s->lock);
    return STATUS_SUCCESS;
}

static BOOL is_output(EDataFlow flow, const char *device)
{
    return flow == eRender && !strcmp(device, "default");
}

static NTSTATUS aaudio_noop(void *args)
{
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_process_attach(void *args)
{
    umeshu_guest_layout_v1 layout;
    (void)args;
    return umeshu_guest_media_get_layout(&layout, 0);
}

static NTSTATUS aaudio_test_connect(void *args)
{
    struct test_connect_params *p = args;
    AAudioStreamBuilder *builder;
    p->priority = Priority_Unavailable;
    if (AAudio_createStreamBuilder(&builder) == AAUDIO_OK)
    {
        AAudioStreamBuilder_delete(builder);
        p->priority = Priority_Preferred;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_get_endpoint_ids(void *args)
{
    static const WCHAR name[] = {'A','n','d','r','o','i','d',' ','A','A','u','d','i','o',' ','O','u','t','p','u','t',0};
    static const char device[] = "default";
    struct get_endpoint_ids_params *p = args;
    struct endpoint *ep = p->endpoints;
    unsigned int size = sizeof(*ep) + sizeof(name) + sizeof(device);

    p->default_idx = 0;
    p->num = p->flow == eRender;
    p->result = S_OK;
    if (!p->num) return STATUS_SUCCESS;
    if (p->size < size)
    {
        p->size = size;
        p->result = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        return STATUS_SUCCESS;
    }
    ep->name = sizeof(*ep);
    ep->device = ep->name + sizeof(name);
    memcpy((char *)ep + ep->name, name, sizeof(name));
    memcpy((char *)ep + ep->device, device, sizeof(device));
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_get_mix_format(void *args)
{
    struct get_mix_format_params *p = args;
    WAVEFORMATEXTENSIBLE *fmt = p->fmt;
    unsigned int rate = configured_mix_rate();
    p->result = AUDCLNT_E_DEVICE_INVALIDATED;
    if (!is_output(p->flow, p->device)) return STATUS_SUCCESS;
    fmt->Format = (WAVEFORMATEX){WAVE_FORMAT_EXTENSIBLE, 2, rate, rate * 8, 8, 32, sizeof(*fmt) - sizeof(fmt->Format)};
    fmt->Samples.wValidBitsPerSample = 32;
    fmt->dwChannelMask = KSAUDIO_SPEAKER_STEREO;
    fmt->SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    p->result = S_OK;
    return STATUS_SUCCESS;
}

/* API 33 position masks share the Windows speaker bits except for mono.
 * A missing mask asks AAudio to choose the layout by channel count. */
static BOOL supported_mask(DWORD mask, unsigned int channels)
{
    if (!mask) return TRUE;
    if (__builtin_popcount(mask) != channels) return FALSE;
    switch (mask)
    {
    case KSAUDIO_SPEAKER_MONO:
    case AAUDIO_CHANNEL_MONO:
    case AAUDIO_CHANNEL_STEREO:
    case AAUDIO_CHANNEL_2POINT1:
    case AAUDIO_CHANNEL_TRI:
    case AAUDIO_CHANNEL_TRI_BACK:
    case AAUDIO_CHANNEL_3POINT1:
    case AAUDIO_CHANNEL_QUAD:
    case AAUDIO_CHANNEL_QUAD_SIDE:
    case AAUDIO_CHANNEL_SURROUND:
    case AAUDIO_CHANNEL_PENTA:
    case AAUDIO_CHANNEL_5POINT1:
    case AAUDIO_CHANNEL_5POINT1_SIDE:
    case AAUDIO_CHANNEL_6POINT1:
    case AAUDIO_CHANNEL_7POINT1:
        return TRUE;
    default:
        return FALSE;
    }
}

static HRESULT check_format(EDataFlow flow, const char *device, AUDCLNT_SHAREMODE share,
                            const WAVEFORMATEX *fmt, enum pcm_format *format)
{
    const WAVEFORMATEXTENSIBLE *ext = (const WAVEFORMATEXTENSIBLE *)fmt;
    WORD tag = fmt->wFormatTag;
    if (!is_output(flow, device)) return AUDCLNT_E_DEVICE_INVALIDATED;
    if (share != AUDCLNT_SHAREMODE_SHARED) return AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED;
    /* AAudioStreamParameters::validate() limits in Android 13. */
    if (!fmt->nChannels || fmt->nChannels > 8 || fmt->nSamplesPerSec < 8000 || fmt->nSamplesPerSec > 1600000)
        return S_FALSE;
    if (tag == WAVE_FORMAT_EXTENSIBLE)
    {
        if (fmt->cbSize < sizeof(*ext) - sizeof(*fmt)) return E_INVALIDARG;
        if (!supported_mask(ext->dwChannelMask, fmt->nChannels)) return S_FALSE;
        if (IsEqualGUID(&ext->SubFormat, &KSDATAFORMAT_SUBTYPE_PCM)) tag = WAVE_FORMAT_PCM;
        else if (IsEqualGUID(&ext->SubFormat, &KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) tag = WAVE_FORMAT_IEEE_FLOAT;
        else return S_FALSE;
        /* Windows stores 24 valid bits in the high bits of an S32 container. */
        if (ext->Samples.wValidBitsPerSample != fmt->wBitsPerSample &&
            !(tag == WAVE_FORMAT_PCM && fmt->wBitsPerSample == 32 && ext->Samples.wValidBitsPerSample == 24))
            return S_FALSE;
    }
    if (tag == WAVE_FORMAT_PCM)
    {
        switch (fmt->wBitsPerSample)
        {
        case 8:  *format = PCM_U8; break;
        case 16: *format = PCM_S16; break;
        case 24: *format = PCM_S24; break;
        case 32: *format = PCM_S32; break;
        default: return S_FALSE;
        }
    }
    else if (tag == WAVE_FORMAT_IEEE_FLOAT && fmt->wBitsPerSample == 32) *format = PCM_F32;
    else return S_FALSE;
    if (fmt->nBlockAlign != fmt->nChannels * fmt->wBitsPerSample / 8 ||
        fmt->nAvgBytesPerSec != fmt->nSamplesPerSec * fmt->nBlockAlign) return S_FALSE;
    return S_OK;
}

static NTSTATUS aaudio_is_format_supported(void *args)
{
    struct is_format_supported_params *p = args;
    enum pcm_format format;
    p->result = check_format(p->flow, p->device, p->share, p->fmt_in, &format);
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_get_device_period(void *args)
{
    struct get_device_period_params *p = args;
    p->result = AUDCLNT_E_DEVICE_INVALIDATED;
    if (!is_output(p->flow, p->device)) return STATUS_SUCCESS;
    if (p->def_period) *p->def_period = configured_default_period();
    if (p->min_period) *p->min_period = configured_minimum_period();
    p->result = S_OK;
    return STATUS_SUCCESS;
}

static aaudio_data_callback_result_t data_callback(AAudioStream *output, void *user, void *data, int32_t count)
{
    struct stream *s = user;
    UINT64 played, written;
    unsigned int frames, offset, first, channel;
    size_t i;
    int64_t cb_now_ns;

    if (count <= 0) return AAUDIO_CALLBACK_RESULT_CONTINUE;
    cb_now_ns = record_cb_telemetry(&s->last_cb_mono_ns, &s->cb_count, &s->cb_dt_min_us, &s->cb_dt_max_us);
    atomic_store_explicit(&s->last_cb_frames, count, memory_order_relaxed);

    played = atomic_load_explicit(&s->played, memory_order_relaxed);
    written = atomic_load_explicit(&s->written, memory_order_acquire);
    frames = min(written - played, (unsigned int)count);
    offset = played % s->capacity;
    first = min(frames, s->capacity - offset);

    if (frames > 0)
    {
        copy_pcm(data, s->local_buffer + (size_t)offset * s->align, (size_t)first * s->channels, s->client_format);
        if (frames > first)
            copy_pcm((BYTE *)data + (size_t)first * s->output_align, s->local_buffer,
                     (size_t)(frames - first) * s->channels, s->client_format);
        atomic_store_explicit(&s->played_cb_ns, cb_now_ns, memory_order_relaxed);
        atomic_store_explicit(&s->played, played + frames, memory_order_release);
    }
    for (channel = 0; channel < s->channels; ++channel)
    {
        float gain = atomic_load_explicit(&s->gain[channel], memory_order_relaxed);
        if (gain == 1.0f) continue;
        if (s->format == AAUDIO_FORMAT_PCM_FLOAT)
            for (i = channel; i < (size_t)frames * s->channels; i += s->channels) ((float *)data)[i] *= gain;
        else
            for (i = channel; i < (size_t)frames * s->channels; i += s->channels) ((INT16 *)data)[i] *= gain;
    }
    if (frames < (unsigned int)count)
    {
        memset((BYTE *)data + (size_t)frames * s->output_align, 0, (size_t)(count - frames) * s->output_align);
        if (written > 0)
            atomic_fetch_add_explicit(&s->underruns, 1, memory_order_relaxed);
    }
    if (umeshu_audio_measure() && frames)
    {
        int floating = s->format == AAUDIO_FORMAT_PCM_FLOAT;
        umeshu_audio_observe(umeshu_pcm_nonzero(data, (size_t)frames * s->channels,
                                              floating ? 32 : 16, floating),
                             frames < (unsigned int)count);
        if (umeshu_audio_measure() == 2) memset(data, 0, (size_t)count * s->output_align);
    }
    else if (umeshu_audio_measure() && written)
        umeshu_audio_observe(0, 1);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

static void error_callback(AAudioStream *output, void *user, aaudio_result_t error)
{
    struct stream *s = user;
    atomic_store(&s->disconnected, error);
}

static aaudio_data_callback_result_t mixer_data_callback(AAudioStream *output, void *user, void *data, int32_t count)
{
    struct mixer_bus *bus = user;
    float *out = data;
    unsigned int i, mixed = 0, measured = 0, underruns = 0;
    unsigned int metrics = umeshu_audio_measure();
    int64_t cb_now_ns;

    if (count <= 0) return AAUDIO_CALLBACK_RESULT_CONTINUE;
    cb_now_ns = record_cb_telemetry(&bus->last_cb_mono_ns, &bus->cb_count, &bus->cb_dt_min_us, &bus->cb_dt_max_us);
    atomic_store_explicit(&bus->last_cb_frames, count, memory_order_relaxed);

    memset(out, 0, (size_t)count * 2 * sizeof(float));

    atomic_fetch_add_explicit(&bus->cb_active, 1, memory_order_seq_cst);
    for (i = 0; i < MAX_MIXER_STREAMS; ++i)
    {
        struct stream *s = atomic_load_explicit(&bus->slots[i], memory_order_seq_cst);
        UINT64 played, written;
        unsigned int frames, offset, first;
        float gain_l, gain_r;

        if (!s || !atomic_load_explicit(&s->active, memory_order_seq_cst)) continue;

        played = atomic_load_explicit(&s->played, memory_order_relaxed);
        written = atomic_load_explicit(&s->written, memory_order_acquire);
        frames = min(written - played, (unsigned int)count);
        if (frames > 0)
        {
            offset = played % s->capacity;
            first = min(frames, s->capacity - offset);
            gain_l = atomic_load_explicit(&s->gain[0], memory_order_relaxed);
            gain_r = s->channels == 1 ? gain_l : atomic_load_explicit(&s->gain[1], memory_order_relaxed);
            mix_pcm_stereo_f32(out, s->local_buffer + (size_t)offset * s->align,
                               first, s->channels, s->client_format, gain_l, gain_r);
            if (frames > first)
                mix_pcm_stereo_f32(out + (size_t)first * 2, s->local_buffer,
                                   frames - first, s->channels, s->client_format, gain_l, gain_r);
            atomic_store_explicit(&s->played_cb_ns, cb_now_ns, memory_order_relaxed);
            atomic_store_explicit(&s->played, played + frames, memory_order_release);
            if (gain_l != 0.0f || gain_r != 0.0f) mixed++;
        }
        if (metrics && written) measured = 1;
        if (frames < (unsigned int)count && written > 0)
        {
            atomic_fetch_add_explicit(&s->underruns, 1, memory_order_relaxed);
            if (metrics) ++underruns;
        }
    }
    atomic_fetch_sub_explicit(&bus->cb_active, 1, memory_order_seq_cst);

    if (mixed > 1)
    {
        size_t total = (size_t)count * 2, k;
        for (k = 0; k < total; ++k)
        {
            float v = out[k];
            if (v > 1.0f) out[k] = 1.0f;
            else if (v < -1.0f) out[k] = -1.0f;
        }
    }
    if (metrics && measured)
    {
        umeshu_audio_observe(umeshu_pcm_nonzero(out, (size_t)count * 2, 32, 1), underruns);
        if (metrics == 2) memset(out, 0, (size_t)count * 2 * sizeof(float));
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

static void mixer_error_callback(AAudioStream *output, void *user, aaudio_result_t error)
{
    struct mixer_bus *bus = user;
    atomic_store_explicit(&bus->disconnected, error, memory_order_release);
}

static void mixer_bus_quiesce(struct mixer_bus *bus)
{
    while (atomic_load_explicit(&bus->cb_active, memory_order_seq_cst) != 0)
    {
        struct timespec ts = { 0, 200000 }; /* 200 us */
        nanosleep(&ts, NULL);
    }
}

static void configure_hw_buffer(AAudioStream *stream, unsigned int rate, aaudio_performance_mode_t mode)
{
    int32_t burst, cap, cur, desired;
    UINT64 target;

    burst = AAudioStream_getFramesPerBurst(stream);
    cap = AAudioStream_getBufferCapacityInFrames(stream);
    cur = AAudioStream_getBufferSizeInFrames(stream);
    if (burst <= 0 || cap <= 0) return;
    if (mode == AAUDIO_PERFORMANCE_MODE_LOW_LATENCY)
        target = max((UINT64)burst * 4, (UINT64)rate * 16 / 1000);
    else
        target = max((UINT64)burst * 3, (UINT64)rate * 40 / 1000);
    if (target > (UINT64)cap) target = (UINT64)cap;
    desired = (int32_t)target;
    if (desired > cur)
        AAudioStream_setBufferSizeInFrames(stream, desired);
}

static aaudio_result_t open_mixer_output(struct mixer_bus *bus)
{
    AAudioStreamBuilder *builder;
    aaudio_result_t ret = AAudio_createStreamBuilder(&builder);
    aaudio_performance_mode_t mode = configured_performance_mode();
    int32_t cb_frames = (int32_t)(bus->rate / 100);
    if (ret != AAUDIO_OK) return ret;
    if (cb_frames < 1) cb_frames = AAUDIO_UNSPECIFIED;
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
#if __ANDROID_API__ >= 28
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_MUSIC);
#endif
    AAudioStreamBuilder_setSampleRate(builder, bus->rate);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setFramesPerDataCallback(builder, cb_frames);
    AAudioStreamBuilder_setDataCallback(builder, mixer_data_callback, bus);
    AAudioStreamBuilder_setErrorCallback(builder, mixer_error_callback, bus);
    AAudioStreamBuilder_setPerformanceMode(builder, mode);
    if ((ret = AAudioStreamBuilder_openStream(builder, &bus->output)) != AAUDIO_OK &&
        mode != AAUDIO_PERFORMANCE_MODE_NONE)
    {
        mode = AAUDIO_PERFORMANCE_MODE_NONE;
        AAudioStreamBuilder_setPerformanceMode(builder, mode);
        ret = AAudioStreamBuilder_openStream(builder, &bus->output);
    }
    if (ret != AAUDIO_OK && cb_frames != AAUDIO_UNSPECIFIED)
    {
        cb_frames = AAUDIO_UNSPECIFIED;
        AAudioStreamBuilder_setFramesPerDataCallback(builder, cb_frames);
        ret = AAudioStreamBuilder_openStream(builder, &bus->output);
    }
    AAudioStreamBuilder_delete(builder);
    if (ret == AAUDIO_OK)
    {
        int32_t cap;
        aaudio_performance_mode_t actual_mode = AAudioStream_getPerformanceMode(bus->output);
        configure_hw_buffer(bus->output, bus->rate, actual_mode);
        bus->burst_frames = AAudioStream_getFramesPerBurst(bus->output);
        bus->hw_buf_frames = AAudioStream_getBufferSizeInFrames(bus->output);
        cap = AAudioStream_getBufferCapacityInFrames(bus->output);
        aaudio_diag_log("open_mixer_output: rate=%u burst=%d hw_buf=%d cb_frames_req=%d cap=%d mode=%d actual_mode=%d",
                        bus->rate, bus->burst_frames, bus->hw_buf_frames, cb_frames, cap, (int)mode, (int)actual_mode);
    }
    return ret;
}

static BOOL wait_for_state(AAudioStream *output, aaudio_stream_state_t target);

static void recover_mixer_bus_locked(struct mixer_bus *bus)
{
    aaudio_result_t ret;
    if (atomic_load_explicit(&bus->invalid, memory_order_acquire) ||
        !atomic_load_explicit(&bus->disconnected, memory_order_acquire))
        return;
    if (bus->output)
    {
        AAudioStream_close(bus->output);
        bus->output = NULL;
    }
    atomic_store_explicit(&bus->disconnected, AAUDIO_OK, memory_order_release);
    atomic_store_explicit(&bus->last_cb_frames, 0, memory_order_relaxed);
    atomic_store_explicit(&bus->last_cb_mono_ns, 0, memory_order_relaxed);
    bus->device_base = bus->device_position;
    ret = open_mixer_output(bus);
    if (ret == AAUDIO_OK && bus->active_count > 0)
    {
        ret = AAudioStream_requestStart(bus->output);
        if (ret == AAUDIO_OK) bus->started = TRUE;
    }
    else if (ret == AAUDIO_OK)
    {
        bus->started = FALSE;
    }
    if (ret != AAUDIO_OK)
    {
        umeshu_diagnostic_send( UMESHU_DIAG_AAUDIO_FAILED, ret, 0, "wineaaudio.drv", "reopen_mixer" );
        WARN("Cannot reopen shared AAudio mixer output (rate=%u): %s\n",
             bus->rate, AAudio_convertResultToText(ret));
        bus->started = FALSE;
        atomic_store_explicit(&bus->invalid, 1, memory_order_release);
    }
}

static void maybe_recover_mixer_bus(struct mixer_bus *bus)
{
    if (!bus || !atomic_load_explicit(&bus->disconnected, memory_order_acquire)) return;
    pthread_mutex_lock(&bus->lock);
    recover_mixer_bus_locked(bus);
    pthread_mutex_unlock(&bus->lock);
}

static BOOL stream_can_use_mixer(const struct stream *s)
{
    if (!configured_mixer_enabled()) return FALSE;
    if (s->channels != 1 && s->channels != 2) return FALSE;
    if (s->channel_mask && s->channel_mask != AAUDIO_CHANNEL_MONO && s->channel_mask != AAUDIO_CHANNEL_STEREO)
        return FALSE;
    return TRUE;
}

static struct mixer_bus *mixer_acquire_bus(unsigned int rate, unsigned int *slot_out,
                                           int32_t *burst_out, int32_t *hw_buf_out)
{
    unsigned int b, free_bus = MAX_MIXER_BUSES, slot;
    struct mixer_bus *bus = NULL;

    pthread_mutex_lock(&mixer_global_lock);
    for (b = 0; b < MAX_MIXER_BUSES; ++b)
    {
        if (mixer_buses[b] && mixer_buses[b]->rate == rate &&
            !atomic_load_explicit(&mixer_buses[b]->invalid, memory_order_acquire))
        {
            bus = mixer_buses[b];
            break;
        }
        if (!mixer_buses[b] && free_bus == MAX_MIXER_BUSES)
            free_bus = b;
    }

    if (!bus)
    {
        if (free_bus == MAX_MIXER_BUSES)
        {
            pthread_mutex_unlock(&mixer_global_lock);
            return NULL;
        }
        if (!(bus = calloc(1, sizeof(*bus))))
        {
            pthread_mutex_unlock(&mixer_global_lock);
            return NULL;
        }
        if (pthread_mutex_init(&bus->lock, NULL))
        {
            free(bus);
            pthread_mutex_unlock(&mixer_global_lock);
            return NULL;
        }
        bus->rate = rate;
        atomic_init(&bus->invalid, 0);
        atomic_init(&bus->disconnected, AAUDIO_OK);
        atomic_init(&bus->cb_active, 0);
        atomic_init(&bus->last_cb_frames, 0);
        atomic_init(&bus->last_cb_mono_ns, 0);
        atomic_init(&bus->cb_count, 0);
        atomic_init(&bus->cb_dt_min_us, INT64_MAX);
        atomic_init(&bus->cb_dt_max_us, 0);
        for (slot = 0; slot < MAX_MIXER_STREAMS; ++slot)
            atomic_init(&bus->slots[slot], NULL);
        if (open_mixer_output(bus) != AAUDIO_OK)
        {
            pthread_mutex_destroy(&bus->lock);
            free(bus);
            pthread_mutex_unlock(&mixer_global_lock);
            return NULL;
        }
        mixer_buses[free_bus] = bus;
        TRACE("opened shared AAudio mixer bus rate=%u burst=%d hw_buf=%d\n",
              bus->rate, bus->burst_frames, bus->hw_buf_frames);
    }

    pthread_mutex_lock(&bus->lock);
    for (slot = 0; slot < MAX_MIXER_STREAMS; ++slot)
    {
        if (!bus->slot_reserved[slot])
            break;
    }
    if (slot == MAX_MIXER_STREAMS)
    {
        pthread_mutex_unlock(&bus->lock);
        pthread_mutex_unlock(&mixer_global_lock);
        return NULL;
    }
    bus->slot_reserved[slot] = TRUE;
    bus->attached_count++;
    *slot_out = slot;
    *burst_out = bus->burst_frames;
    *hw_buf_out = bus->hw_buf_frames;
    pthread_mutex_unlock(&bus->lock);
    pthread_mutex_unlock(&mixer_global_lock);
    return bus;
}

static void mixer_publish_stream(struct mixer_bus *bus, unsigned int slot, struct stream *s)
{
    atomic_store_explicit(&bus->slots[slot], s, memory_order_seq_cst);
}

static void mixer_detach_stream(struct mixer_bus *bus, unsigned int slot, struct stream *s)
{
    BOOL was_active = atomic_exchange_explicit(&s->active, 0, memory_order_seq_cst) != 0;
    unsigned int b;
    BOOL destroy_bus = FALSE;

    atomic_store_explicit(&bus->slots[slot], NULL, memory_order_seq_cst);
    mixer_bus_quiesce(bus);

    pthread_mutex_lock(&mixer_global_lock);
    pthread_mutex_lock(&bus->lock);
    bus->slot_reserved[slot] = FALSE;
    if (was_active && bus->active_count > 0)
    {
        bus->active_count--;
        if (bus->active_count == 0 && bus->started && bus->output)
        {
            bus->started = FALSE;
            if (AAudioStream_requestPause(bus->output) != AAUDIO_OK ||
                !wait_for_state(bus->output, AAUDIO_STREAM_STATE_PAUSED))
            {
                atomic_store_explicit(&bus->disconnected, AAUDIO_ERROR_INVALID_STATE, memory_order_release);
                recover_mixer_bus_locked(bus);
            }
        }
    }
    if (bus->attached_count > 0) bus->attached_count--;
    if (bus->attached_count == 0)
    {
        for (b = 0; b < MAX_MIXER_BUSES; ++b)
        {
            if (mixer_buses[b] == bus)
            {
                mixer_buses[b] = NULL;
                break;
            }
        }
        destroy_bus = TRUE;
    }
    pthread_mutex_unlock(&bus->lock);
    pthread_mutex_unlock(&mixer_global_lock);

    if (destroy_bus)
    {
        if (bus->output) AAudioStream_close(bus->output);
        pthread_mutex_destroy(&bus->lock);
        free(bus);
    }
}

static aaudio_result_t open_output(struct stream *s)
{
    AAudioStreamBuilder *builder;
    aaudio_result_t ret = AAudio_createStreamBuilder(&builder);
    aaudio_performance_mode_t mode = configured_performance_mode();
    int32_t cb_frames = (int32_t)(s->rate / 100);
    if (ret != AAUDIO_OK) return ret;
    if (cb_frames < 1) cb_frames = AAUDIO_UNSPECIFIED;
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
#if __ANDROID_API__ >= 28
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_MUSIC);
#endif
    AAudioStreamBuilder_setSampleRate(builder, s->rate);
    if (s->channel_mask) AAudioStreamBuilder_setChannelMask(builder, s->channel_mask);
    else AAudioStreamBuilder_setChannelCount(builder, s->channels);
    AAudioStreamBuilder_setFormat(builder, s->format);
    AAudioStreamBuilder_setFramesPerDataCallback(builder, cb_frames);
    AAudioStreamBuilder_setDataCallback(builder, data_callback, s);
    AAudioStreamBuilder_setErrorCallback(builder, error_callback, s);
    AAudioStreamBuilder_setPerformanceMode(builder, mode);
    if ((ret = AAudioStreamBuilder_openStream(builder, &s->output)) != AAUDIO_OK &&
        mode != AAUDIO_PERFORMANCE_MODE_NONE)
    {
        mode = AAUDIO_PERFORMANCE_MODE_NONE;
        AAudioStreamBuilder_setPerformanceMode(builder, mode);
        ret = AAudioStreamBuilder_openStream(builder, &s->output);
    }
    if (ret != AAUDIO_OK && cb_frames != AAUDIO_UNSPECIFIED)
    {
        cb_frames = AAUDIO_UNSPECIFIED;
        AAudioStreamBuilder_setFramesPerDataCallback(builder, cb_frames);
        ret = AAudioStreamBuilder_openStream(builder, &s->output);
    }
    AAudioStreamBuilder_delete(builder);
    if (ret == AAUDIO_OK)
    {
        int32_t burst, hw_buf, cap;
        aaudio_performance_mode_t actual_mode = AAudioStream_getPerformanceMode(s->output);
        configure_hw_buffer(s->output, s->rate, actual_mode);
        burst = AAudioStream_getFramesPerBurst(s->output);
        hw_buf = AAudioStream_getBufferSizeInFrames(s->output);
        cap = AAudioStream_getBufferCapacityInFrames(s->output);
        aaudio_diag_log("open_output: rate=%u ch=%u burst=%d hw_buf=%d cb_frames_req=%d cap=%d mode=%d actual_mode=%d",
                        s->rate, s->channels, burst, hw_buf, cb_frames, cap, (int)mode, (int)actual_mode);
    }
    return ret;
}

static void destroy_stream(struct stream *s)
{
    SIZE_T size = 0;
    if (s->bus)
    {
        mixer_detach_stream(s->bus, s->bus_slot, s);
        s->bus = NULL;
    }
    if (s->output) AAudioStream_close(s->output);
    if (s->local_buffer) NtFreeVirtualMemory(GetCurrentProcess(), (void **)&s->local_buffer, &size, MEM_RELEASE);
    if (s->wake_cond_init) pthread_cond_destroy(&s->wake_cond);
    pthread_mutex_destroy(&s->lock);
    free(s);
}

static NTSTATUS aaudio_create_stream_impl(struct create_stream_params *p,
                                          const umeshu_guest_layout_v1 *wow64_layout)
{
    const WAVEFORMATEX *fmt = p->fmt;
    REFERENCE_TIME def_period = configured_default_period();
    REFERENCE_TIME min_period = configured_minimum_period();
    REFERENCE_TIME period = p->period > 0 ? max(p->period, min_period) : def_period;
    UINT64 min_duration = max((UINT64)period * 6, (UINT64)1600000);
    UINT64 frames, duration = max(p->duration, min_duration);
    pthread_condattr_t cond_attr;
    struct stream *s;
    aaudio_result_t ret;
    int32_t burst = 0, hw_buf = 0;
    enum pcm_format format;
    unsigned int i;
    UINT64 min_hw_frames = 0;
    SIZE_T size;

    umeshu_audio_configure();
    *p->stream = 0;
    p->result = check_format(p->flow, p->device, p->share, fmt, &format);
    if (p->result == S_FALSE) p->result = AUDCLNT_E_UNSUPPORTED_FORMAT;
    if (p->result != S_OK) return STATUS_SUCCESS;
    if (duration > (UINT64)UINT32_MAX * 10000000 / fmt->nSamplesPerSec)
    {
        p->result = AUDCLNT_E_BUFFER_SIZE_ERROR;
        return STATUS_SUCCESS;
    }
    frames = (duration * fmt->nSamplesPerSec + 9999999) / 10000000;
    if (frames > SIZE_MAX / 2 / fmt->nBlockAlign)
    {
        p->result = E_OUTOFMEMORY;
        return STATUS_SUCCESS;
    }
    p->result = E_OUTOFMEMORY;
    if (!(s = calloc(1, sizeof(*s)))) return STATUS_SUCCESS;
    if (pthread_mutex_init(&s->lock, NULL))
    {
        free(s);
        return STATUS_SUCCESS;
    }
    if (pthread_condattr_init(&cond_attr)) goto failed;
    pthread_condattr_setclock(&cond_attr, CLOCK_MONOTONIC);
    if (pthread_cond_init(&s->wake_cond, &cond_attr))
    {
        pthread_condattr_destroy(&cond_attr);
        goto failed;
    }
    pthread_condattr_destroy(&cond_attr);
    s->wake_cond_init = TRUE;
    s->rate = fmt->nSamplesPerSec;
    s->channels = fmt->nChannels;
    s->align = fmt->nBlockAlign;
    s->period = period;
    s->flags = p->flags;
    s->client_format = format;
    s->format = fmt->wBitsPerSample <= 16 ? AAUDIO_FORMAT_PCM_I16 : AAUDIO_FORMAT_PCM_FLOAT;
    s->output_align = s->channels * (s->format == AAUDIO_FORMAT_PCM_I16 ? sizeof(INT16) : sizeof(float));
    if (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE)
    {
        s->channel_mask = ((const WAVEFORMATEXTENSIBLE *)fmt)->dwChannelMask;
        if (s->channel_mask == KSAUDIO_SPEAKER_MONO) s->channel_mask = AAUDIO_CHANNEL_MONO;
    }
    for (i = 0; i < s->channels; ++i) atomic_init(&s->gain[i], 1.0f);
    atomic_init(&s->played, 0);
    atomic_init(&s->written, 0);
    atomic_init(&s->underruns, 0);
    atomic_init(&s->played_cb_ns, 0);
    atomic_init(&s->disconnected, AAUDIO_OK);
    atomic_init(&s->active, 0);
    atomic_init(&s->last_cb_frames, 0);
    atomic_init(&s->last_cb_mono_ns, 0);
    atomic_init(&s->cb_count, 0);
    atomic_init(&s->cb_dt_min_us, INT64_MAX);
    atomic_init(&s->cb_dt_max_us, 0);

    if (stream_can_use_mixer(s))
        s->bus = mixer_acquire_bus(s->rate, &s->bus_slot, &burst, &hw_buf);

    if (!s->bus)
    {
        if ((ret = open_output(s)) != AAUDIO_OK)
        {
            WARN("Cannot open output: %s\n", AAudio_convertResultToText(ret));
            if (ret == AAUDIO_ERROR_INVALID_RATE || ret == AAUDIO_ERROR_INVALID_FORMAT || ret == AAUDIO_ERROR_OUT_OF_RANGE ||
                ret == AAUDIO_ERROR_ILLEGAL_ARGUMENT) p->result = AUDCLNT_E_UNSUPPORTED_FORMAT;
            else
            {
                umeshu_diagnostic_send( UMESHU_DIAG_AAUDIO_FAILED, ret, 0, "wineaaudio.drv", "open_output" );
                p->result = AUDCLNT_E_DEVICE_INVALIDATED;
            }
            goto failed;
        }
        burst = AAudioStream_getFramesPerBurst(s->output);
        hw_buf = AAudioStream_getBufferSizeInFrames(s->output);
    }

    /* Stream is OPEN (not yet started), so data_callback cannot run for s yet.
     * Size the internal ring to at least 160 ms and above both the hardware burst
     * multiple and the AudioFlinger track buffer so deep refills cannot starve it. */
    min_hw_frames = max(min_hw_frames, (UINT64)s->rate * 160 / 1000);
    if (burst > 0)
        min_hw_frames = max(min_hw_frames, (UINT64)burst * 4);
    if (hw_buf > 0)
        min_hw_frames = max(min_hw_frames, (UINT64)hw_buf + (UINT64)(burst > 0 ? burst * 2 : 0));
    if (frames < min_hw_frames)
        frames = min_hw_frames;
    if (frames > UINT32_MAX || frames > SIZE_MAX / 2 / s->align)
    {
        p->result = E_OUTOFMEMORY;
        goto failed;
    }
    s->capacity = (unsigned int)frames;
    s->burst_frames = burst > 0 ? (unsigned int)burst : 0;
    size = (SIZE_T)frames * s->align * 2;
    if (umeshu_guest_media_alloc_buffer(wow64_layout, zero_bits, size, (void **)&s->local_buffer))
        goto failed;
    if (wow64_layout)
        umeshu_guest_media_owner_bind(&s->guest_owner, wow64_layout);
    s->wrap_buffer = s->local_buffer + (SIZE_T)frames * s->align;
    if (s->bus)
        mixer_publish_stream(s->bus, s->bus_slot, s);
    TRACE("opened %s AAudio output rate=%u ch=%u burst=%d hw_buf=%d ring_capacity=%u\n",
          s->bus ? "shared-mixer" : "direct", s->rate, s->channels, burst, hw_buf, s->capacity);
    *p->stream = (UINT_PTR)s;
    *p->channel_count = s->channels;
    p->result = S_OK;
    return STATUS_SUCCESS;
failed:
    destroy_stream(s);
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_create_stream(void *args)
{
    return aaudio_create_stream_impl(args, NULL);
}

static NTSTATUS aaudio_release_stream(void *args)
{
    struct release_stream_params *p = args;
    struct stream *s = get_stream(p->stream);
    HANDLE timer_thread;
    pthread_mutex_lock(&s->lock);
    timer_thread = s->timer_thread;
    s->timer_thread = NULL;
    s->quit = TRUE;
    pthread_cond_signal(&s->wake_cond);
    pthread_mutex_unlock(&s->lock);
    if (timer_thread)
    {
        NtWaitForSingleObject(timer_thread, FALSE, NULL);
        NtClose(timer_thread);
    }
    destroy_stream(s);
    umeshu_audio_publish(1);
    p->result = S_OK;
    return STATUS_SUCCESS;
}

/* Only Wine threads open or close streams. Closing the old stream quiesces
 * its callbacks before publishing a replacement on Android's default route. */
static void recover_output(struct stream *s)
{
    aaudio_result_t ret;
    if (s->bus)
    {
        maybe_recover_mixer_bus(s->bus);
        if (stream_is_invalid(s) && s->event) NtSetEvent(s->event, NULL);
        return;
    }
    if (s->invalid || !atomic_load(&s->disconnected)) return;
    AAudioStream_close(s->output);
    s->output = NULL;
    atomic_store(&s->disconnected, AAUDIO_OK);
    atomic_store_explicit(&s->last_cb_frames, 0, memory_order_relaxed);
    atomic_store_explicit(&s->last_cb_mono_ns, 0, memory_order_relaxed);
    s->device_base = s->device_position;
    ret = open_output(s);
    if (ret == AAUDIO_OK && s->started) ret = AAudioStream_requestStart(s->output);
    if (ret != AAUDIO_OK)
    {
        umeshu_diagnostic_send( UMESHU_DIAG_AAUDIO_FAILED, ret, 0, "wineaaudio.drv", "reopen_output" );
        WARN("Cannot reopen default output: %s\n", AAudio_convertResultToText(ret));
        s->invalid = TRUE;
        if (s->event) NtSetEvent(s->event, NULL);
    }
}

static void aaudio_timer_loop(void *args)
{
    struct stream *s = args;
    int64_t period_ns = s->period * 100;
    UINT64 target_frames = max((UINT64)s->rate * 80 / 1000, (UINT64)s->burst_frames * 4);
    BOOL logged_cb = FALSE, logged_cb_stats = FALSE;
    unsigned int underrun_logs = 0;

    if (period_ns < 5000000) period_ns = 5000000;
    if (target_frames > s->capacity / 2) target_frames = s->capacity / 2;

    pthread_mutex_lock(&s->lock);
    for (;;)
    {
        HANDLE signal_event = NULL;
        BOOL active;
        if (s->quit) break;
        recover_output(s);
        active = s->started && !stream_is_invalid(s);
        if (active)
        {
            UINT64 underruns = atomic_load_explicit(&s->underruns, memory_order_relaxed);
            UINT64 written = atomic_load_explicit(&s->written, memory_order_relaxed);
            UINT64 played = atomic_load_explicit(&s->played, memory_order_acquire);
            UINT64 buffered = written > played ? written - played : 0;
            int32_t actual_cb_frames = s->bus
                ? atomic_load_explicit(&s->bus->last_cb_frames, memory_order_relaxed)
                : atomic_load_explicit(&s->last_cb_frames, memory_order_relaxed);
            uint64_t cb_count = s->bus
                ? atomic_load_explicit(&s->bus->cb_count, memory_order_acquire)
                : atomic_load_explicit(&s->cb_count, memory_order_acquire);

            if (!logged_cb && actual_cb_frames > 0)
            {
                aaudio_diag_log("first_cb: actual_cb_frames=%d buffered=%llu capacity=%u underruns=%llu rate=%u",
                                actual_cb_frames, (unsigned long long)buffered, s->capacity,
                                (unsigned long long)underruns, s->rate);
                logged_cb = TRUE;
            }
            if (!logged_cb_stats && cb_count >= 100)
            {
                int64_t dt_min_us = s->bus
                    ? atomic_load_explicit(&s->bus->cb_dt_min_us, memory_order_relaxed)
                    : atomic_load_explicit(&s->cb_dt_min_us, memory_order_relaxed);
                int64_t dt_max_us = s->bus
                    ? atomic_load_explicit(&s->bus->cb_dt_max_us, memory_order_relaxed)
                    : atomic_load_explicit(&s->cb_dt_max_us, memory_order_relaxed);
                if (dt_min_us == INT64_MAX) dt_min_us = 0;
                aaudio_diag_log("cb_stats: count=%llu dt_min_us=%lld dt_max_us=%lld actual_cb_frames=%d buffered=%llu underruns=%llu",
                                (unsigned long long)cb_count,
                                (long long)dt_min_us,
                                (long long)dt_max_us,
                                actual_cb_frames,
                                (unsigned long long)buffered,
                                (unsigned long long)underruns);
                logged_cb_stats = TRUE;
            }
            if (underruns != s->reported_underruns)
            {
                WARN("AAudio ring underrun total=%llu (+%llu), burst=%u capacity=%u\n",
                     (unsigned long long)underruns,
                     (unsigned long long)(underruns - s->reported_underruns),
                     s->burst_frames, s->capacity);
                if (underrun_logs < 10)
                {
                    aaudio_diag_log("underrun: actual_cb_frames=%d buffered=%llu capacity=%u underruns=%llu",
                                    actual_cb_frames, (unsigned long long)buffered, s->capacity,
                                    (unsigned long long)underruns);
                    underrun_logs++;
                }
                s->reported_underruns = underruns;
            }
            if (s->event && buffered < s->capacity)
                signal_event = s->event;
        }
        if (signal_event)
        {
            pthread_mutex_unlock(&s->lock);
            NtSetEvent(signal_event, NULL);
            pthread_mutex_lock(&s->lock);
            if (s->quit) break;
            active = s->started && !stream_is_invalid(s);
        }
        if (umeshu_audio_measure())
        {
            pthread_mutex_unlock(&s->lock);
            umeshu_audio_publish(0);
            pthread_mutex_lock(&s->lock);
            if (s->quit) break;
            active = s->started && !stream_is_invalid(s);
        }
        if (active && (s->event || !s->bus || !logged_cb_stats || umeshu_audio_measure()))
        {
            /* Polling-mode direct streams only need occasional disconnect checks. */
            int64_t wait_ns = 250000000;
            struct timespec ts;
            if (s->event)
            {
                UINT64 written = atomic_load_explicit(&s->written, memory_order_relaxed);
                UINT64 played = atomic_load_explicit(&s->played, memory_order_acquire);
                UINT64 buffered = written > played ? written - played : 0;
                if (buffered < target_frames)
                    wait_ns = period_ns < 4000000 ? period_ns : 4000000;
                else
                    wait_ns = period_ns;
            }
            clock_gettime(CLOCK_MONOTONIC, &ts);
            ts.tv_sec += wait_ns / 1000000000;
            ts.tv_nsec += wait_ns % 1000000000;
            if (ts.tv_nsec >= 1000000000)
            {
                ts.tv_sec += 1;
                ts.tv_nsec -= 1000000000;
            }
            pthread_cond_timedwait(&s->wake_cond, &s->lock, &ts);
        }
        else
        {
            /* Polling-mode shared-mixer streams and stopped streams sleep with zero wakeups;
             * disconnects are recovered lazily by get_current_padding/get_render_buffer. */
            pthread_cond_wait(&s->wake_cond, &s->lock);
        }
    }
    pthread_mutex_unlock(&s->lock);
}

static NTSTATUS aaudio_start(void *args)
{
    static const WCHAR timer_name[] = {'w','i','n','e','a','a','u','d','i','o','_','t','i','m','e','r',0};
    aaudio_result_t ret;
    struct start_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    recover_output(s);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (s->started) return finish(s, &p->result, AUDCLNT_E_NOT_STOPPED);
    if ((s->flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK) && !s->event)
        return finish(s, &p->result, AUDCLNT_E_EVENTHANDLE_NOT_SET);
    atomic_store_explicit(&s->played_cb_ns, 0, memory_order_release);
    if (s->bus)
    {
        struct mixer_bus *bus = s->bus;
        pthread_mutex_lock(&bus->lock);
        recover_mixer_bus_locked(bus);
        if (atomic_load_explicit(&bus->invalid, memory_order_acquire))
        {
            pthread_mutex_unlock(&bus->lock);
            return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
        }
        atomic_store_explicit(&s->active, 1, memory_order_seq_cst);
        bus->active_count++;
        if (bus->active_count == 1 && !bus->started)
        {
            atomic_store_explicit(&bus->last_cb_mono_ns, 0, memory_order_relaxed);
            if ((ret = AAudioStream_requestStart(bus->output)) != AAUDIO_OK)
            {
                umeshu_diagnostic_send( UMESHU_DIAG_AAUDIO_FAILED, ret, 0, "wineaaudio.drv", "start_mixer" );
                atomic_store_explicit(&s->active, 0, memory_order_seq_cst);
                bus->active_count--;
                pthread_mutex_unlock(&bus->lock);
                return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
            }
            bus->started = TRUE;
        }
        pthread_mutex_unlock(&bus->lock);
    }
    else
    {
        atomic_store_explicit(&s->last_cb_mono_ns, 0, memory_order_relaxed);
        if ((ret = AAudioStream_requestStart(s->output)) != AAUDIO_OK)
        {
            umeshu_diagnostic_send( UMESHU_DIAG_AAUDIO_FAILED, ret, 0, "wineaaudio.drv", "start_output" );
            return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
        }
    }
    s->started = TRUE;
    if (!s->timer_thread)
    {
        HANDLE thread = NULL;
        if (!create_unix_thread(&thread, timer_name, aaudio_timer_loop, s))
            s->timer_thread = thread;
    }
    pthread_cond_signal(&s->wake_cond);
    return finish(s, &p->result, S_OK);
}

static BOOL wait_for_state(AAudioStream *output, aaudio_stream_state_t target)
{
    aaudio_stream_state_t state = AAudioStream_getState(output);
    while (state != target)
    {
        if (state == AAUDIO_STREAM_STATE_DISCONNECTED || state == AAUDIO_STREAM_STATE_CLOSED) return FALSE;
        if (AAudioStream_waitForStateChange(output, state, &state, 1000000000) != AAUDIO_OK) return FALSE;
    }
    return TRUE;
}

static NTSTATUS aaudio_stop(void *args)
{
    struct stop_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (!s->started) return finish(s, &p->result, S_FALSE);
    s->started = FALSE;
    pthread_cond_signal(&s->wake_cond);
    if (s->bus)
    {
        struct mixer_bus *bus = s->bus;
        atomic_store_explicit(&s->active, 0, memory_order_seq_cst);
        mixer_bus_quiesce(bus);
        pthread_mutex_lock(&bus->lock);
        if (bus->active_count > 0) bus->active_count--;
        if (bus->active_count == 0 && bus->started && bus->output)
        {
            bus->started = FALSE;
            if (AAudioStream_requestPause(bus->output) != AAUDIO_OK ||
                !wait_for_state(bus->output, AAUDIO_STREAM_STATE_PAUSED))
            {
                atomic_store_explicit(&bus->disconnected, AAUDIO_ERROR_INVALID_STATE, memory_order_release);
                recover_mixer_bus_locked(bus);
            }
        }
        pthread_mutex_unlock(&bus->lock);
        return finish(s, &p->result, stream_is_invalid(s) ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK);
    }
    if (AAudioStream_requestPause(s->output) != AAUDIO_OK || !wait_for_state(s->output, AAUDIO_STREAM_STATE_PAUSED))
    {
        /* A fresh, stopped stream also guarantees that Reset can rewind the ring. */
        atomic_store(&s->disconnected, AAUDIO_ERROR_INVALID_STATE);
        recover_output(s);
    }
    return finish(s, &p->result, s->invalid ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK);
}

static NTSTATUS aaudio_reset(void *args)
{
    struct reset_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (s->started) return finish(s, &p->result, AUDCLNT_E_NOT_STOPPED);
    if (s->reserved) return finish(s, &p->result, AUDCLNT_E_BUFFER_OPERATION_PENDING);
    if (!s->bus && AAudioStream_getState(s->output) == AAUDIO_STREAM_STATE_PAUSED &&
        (AAudioStream_requestFlush(s->output) != AAUDIO_OK || !wait_for_state(s->output, AAUDIO_STREAM_STATE_FLUSHED)))
        return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    atomic_store(&s->written, 0);
    atomic_store(&s->played, 0);
    atomic_store_explicit(&s->played_cb_ns, 0, memory_order_release);
    s->last_reported_frames = 0;
    return finish(s, &p->result, S_OK);
}

static NTSTATUS aaudio_get_render_buffer(void *args)
{
    struct get_render_buffer_params *p = args;
    struct stream *s = get_stream(p->stream);
    UINT64 written;
    unsigned int offset;
    pthread_mutex_lock(&s->lock);
    *p->data = NULL;
    if (s->bus) maybe_recover_mixer_bus(s->bus);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (s->reserved) return finish(s, &p->result, AUDCLNT_E_OUT_OF_ORDER);
    if (!p->frames) return finish(s, &p->result, S_OK);
    written = atomic_load(&s->written);
    if (p->frames > s->capacity - (written - atomic_load(&s->played)))
        return finish(s, &p->result, AUDCLNT_E_BUFFER_TOO_LARGE);
    offset = written % s->capacity;
    s->reserved = p->frames;
    *p->data = p->frames > s->capacity - offset ? s->wrap_buffer : s->local_buffer + (SIZE_T)offset * s->align;
    memset(*p->data, s->client_format == PCM_U8 ? 128 : 0, (SIZE_T)p->frames * s->align);
    return finish(s, &p->result, S_OK);
}

static NTSTATUS aaudio_release_render_buffer(void *args)
{
    struct release_render_buffer_params *p = args;
    struct stream *s = get_stream(p->stream);
    unsigned int frames = p->written_frames, offset, first;
    UINT64 written;
    BYTE *dst;
    pthread_mutex_lock(&s->lock);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (frames && !s->reserved) return finish(s, &p->result, AUDCLNT_E_OUT_OF_ORDER);
    if (frames > s->reserved) return finish(s, &p->result, AUDCLNT_E_INVALID_SIZE);
    written = atomic_load(&s->written);
    offset = written % s->capacity;
    first = min(frames, s->capacity - offset);
    dst = s->local_buffer + (SIZE_T)offset * s->align;
    if (p->flags & AUDCLNT_BUFFERFLAGS_SILENT)
    {
        memset(dst, s->client_format == PCM_U8 ? 128 : 0, (SIZE_T)first * s->align);
        memset(s->local_buffer, s->client_format == PCM_U8 ? 128 : 0, (SIZE_T)(frames - first) * s->align);
    }
    else if (s->reserved > s->capacity - offset)
    {
        memcpy(dst, s->wrap_buffer, (SIZE_T)first * s->align);
        memcpy(s->local_buffer, s->wrap_buffer + (SIZE_T)first * s->align, (SIZE_T)(frames - first) * s->align);
    }
    atomic_store_explicit(&s->written, written + frames, memory_order_release);
    s->reserved = 0;
    return finish(s, &p->result, S_OK);
}

static NTSTATUS aaudio_get_buffer_size(void *args)
{
    struct get_buffer_size_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    *p->frames = s->capacity;
    return finish(s, &p->result, stream_is_invalid(s) ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK);
}

static NTSTATUS aaudio_get_current_padding(void *args)
{
    struct get_current_padding_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    if (s->bus) maybe_recover_mixer_bus(s->bus);
    *p->padding = atomic_load(&s->written) - atomic_load(&s->played);
    return finish(s, &p->result, stream_is_invalid(s) ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK);
}

static NTSTATUS aaudio_get_latency(void *args)
{
    struct get_latency_params *p = args;
    struct stream *s = get_stream(p->stream);
    int32_t hw_buf;
    pthread_mutex_lock(&s->lock);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (s->bus)
    {
        pthread_mutex_lock(&s->bus->lock);
        hw_buf = s->bus->hw_buf_frames;
        pthread_mutex_unlock(&s->bus->lock);
    }
    else hw_buf = AAudioStream_getBufferSizeInFrames(s->output);
    *p->latency = s->period + (REFERENCE_TIME)hw_buf * 10000000 / s->rate;
    return finish(s, &p->result, S_OK);
}

static NTSTATUS aaudio_get_frequency(void *args)
{
    struct get_frequency_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    *p->freq = s->rate * s->align; /* Shared-mode IAudioClock uses bytes. */
    return finish(s, &p->result, stream_is_invalid(s) ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK);
}

static NTSTATUS aaudio_get_position(void *args)
{
    struct get_position_params *p = args;
    struct stream *s = get_stream(p->stream);
    LARGE_INTEGER counter, frequency;
    struct timespec now;
    int64_t frame, ns, age = 0;
    HRESULT hr = S_OK;
    pthread_mutex_lock(&s->lock);
    if (s->bus) maybe_recover_mixer_bus(s->bus);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (p->device)
    {
        if (s->bus)
        {
            struct mixer_bus *bus = s->bus;
            pthread_mutex_lock(&bus->lock);
            if (bus->output && AAudioStream_getTimestamp(bus->output, CLOCK_MONOTONIC, &frame, &ns) == AAUDIO_OK)
            {
                bus->device_position = bus->device_base + frame;
                s->device_position = bus->device_position;
                clock_gettime(CLOCK_MONOTONIC, &now);
                age = ((int64_t)now.tv_sec * 1000000000 + now.tv_nsec - ns) / 100;
            }
            else hr = S_FALSE;
            pthread_mutex_unlock(&bus->lock);
        }
        else if (AAudioStream_getTimestamp(s->output, CLOCK_MONOTONIC, &frame, &ns) == AAUDIO_OK)
        {
            s->device_position = s->device_base + frame;
            clock_gettime(CLOCK_MONOTONIC, &now);
            age = ((int64_t)now.tv_sec * 1000000000 + now.tv_nsec - ns) / 100;
        }
        else hr = S_FALSE; /* No hardware timestamp before the first burst. */
        *p->pos = s->device_position;
    }
    else
    {
        UINT64 played = atomic_load_explicit(&s->played, memory_order_acquire);
        UINT64 written = atomic_load_explicit(&s->written, memory_order_acquire);
        int64_t cb_ns = atomic_load_explicit(&s->played_cb_ns, memory_order_acquire);
        UINT64 pos_frames = played;

        if (s->started && cb_ns > 0 && played < written)
        {
            int64_t elapsed_ns = monotonic_now_ns() - cb_ns;
            if (elapsed_ns > 0)
            {
                UINT64 max_interp_frames = max((UINT64)s->burst_frames, (UINT64)s->rate * 40 / 1000);
                UINT64 remaining = written - played;
                UINT64 cap_frames = min(remaining, max_interp_frames);
                UINT64 interp = ((UINT64)elapsed_ns / 1000000000ULL) * s->rate +
                                (((UINT64)elapsed_ns % 1000000000ULL) * s->rate) / 1000000000ULL;
                pos_frames = played + min(interp, cap_frames);
            }
        }
        if (pos_frames < s->last_reported_frames)
            pos_frames = s->last_reported_frames;
        if (pos_frames > written)
            pos_frames = written;
        s->last_reported_frames = pos_frames;
        *p->pos = pos_frames * s->align;
    }
    if (p->qpctime)
    {
        NtQueryPerformanceCounter(&counter, &frequency);
        *p->qpctime = counter.QuadPart / frequency.QuadPart * 10000000 +
                      counter.QuadPart % frequency.QuadPart * 10000000 / frequency.QuadPart - age;
    }
    return finish(s, &p->result, hr);
}

static NTSTATUS aaudio_set_volumes(void *args)
{
    struct set_volumes_params *p = args;
    struct stream *s = get_stream(p->stream);
    unsigned int i;
    for (i = 0; i < s->channels; ++i)
    {
        float volume = p->master_volume * p->volumes[i] * p->session_volumes[i];
        atomic_store_explicit(&s->gain[i], volume >= 0.0f ? min(volume, 1.0f) : 0.0f, memory_order_relaxed);
    }
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_set_event_handle(void *args)
{
    struct set_event_handle_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    if (!(s->flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK)) return finish(s, &p->result, AUDCLNT_E_EVENTHANDLE_NOT_EXPECTED);
    if (s->event) return finish(s, &p->result, HRESULT_FROM_WIN32(ERROR_INVALID_NAME));
    s->event = p->event;
    return finish(s, &p->result, S_OK);
}

static NTSTATUS aaudio_is_started(void *args)
{
    struct is_started_params *p = args;
    struct stream *s = get_stream(p->stream);
    pthread_mutex_lock(&s->lock);
    if (stream_is_invalid(s)) return finish(s, &p->result, AUDCLNT_E_DEVICE_INVALIDATED);
    return finish(s, &p->result, s->started ? S_OK : S_FALSE);
}

static NTSTATUS aaudio_get_prop_value(void *args)
{
    struct get_prop_value_params *p = args;
    if (!is_output(p->flow, p->device)) p->result = AUDCLNT_E_DEVICE_INVALIDATED;
    else if (IsEqualPropertyKey(*p->prop, PKEY_AudioEndpoint_PhysicalSpeakers) ||
             IsEqualPropertyKey(*p->prop, PKEY_AudioEndpoint_FormFactor))
    {
        p->value->vt = VT_UI4;
        p->value->ulVal = IsEqualPropertyKey(*p->prop, PKEY_AudioEndpoint_FormFactor) ? Speakers : KSAUDIO_SPEAKER_STEREO;
        p->result = S_OK;
    }
    else p->result = E_NOTIMPL;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_get_loopback_capture_device(void *args)
{
    struct get_loopback_capture_device_params *p = args;
    p->result = AUDCLNT_E_DEVICE_INVALIDATED;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_get_capture_buffer(void *args)
{
    struct get_capture_buffer_params *p = args;
    p->result = AUDCLNT_E_DEVICE_INVALIDATED;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_release_capture_buffer(void *args)
{
    struct release_capture_buffer_params *p = args;
    p->result = AUDCLNT_E_DEVICE_INVALIDATED;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_get_next_packet_size(void *args)
{
    struct get_next_packet_size_params *p = args;
    p->result = AUDCLNT_E_DEVICE_INVALIDATED;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_set_sample_rate(void *args)
{
    struct set_sample_rate_params *p = args;
    p->result = E_NOTIMPL;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_midi_get_driver(void *args)
{
    WCHAR *name = args;
    *name = 0;
    return STATUS_SUCCESS;
}

void aaudio_midi_get_settings(unsigned int *rate, unsigned int *frames, aaudio_performance_mode_t *mode)
{
    *rate = configured_mix_rate();
    *frames = *rate * configured_default_period() / 10000000;
    *mode = configured_performance_mode();
}

static NTSTATUS aaudio_midi_in_message(void *args)
{
    struct midi_in_message_params *p = args;
    p->notify->send_notify = FALSE;
    *p->err = p->msg == MIDM_GETNUMDEVS ? 0 : MMSYSERR_NOTSUPPORTED;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_aux_message(void *args)
{
    struct aux_message_params *p = args;
    *p->err = p->msg == AUXDM_GETNUMDEVS ? 0 : MMSYSERR_NOTSUPPORTED;
    return STATUS_SUCCESS;
}

const unixlib_entry_t __wine_unix_call_funcs[] =
{
    [process_attach] = aaudio_process_attach,
    [process_detach] = aaudio_noop,
    [main_loop_start] = aaudio_noop,
    [main_loop_stop] = aaudio_noop,
    [get_endpoint_ids] = aaudio_get_endpoint_ids,
    [create_stream] = aaudio_create_stream,
    [release_stream] = aaudio_release_stream,
    [start] = aaudio_start,
    [stop] = aaudio_stop,
    [reset] = aaudio_reset,
    [get_render_buffer] = aaudio_get_render_buffer,
    [release_render_buffer] = aaudio_release_render_buffer,
    [get_capture_buffer] = aaudio_get_capture_buffer,
    [release_capture_buffer] = aaudio_release_capture_buffer,
    [is_format_supported] = aaudio_is_format_supported,
    [get_loopback_capture_device] = aaudio_get_loopback_capture_device,
    [get_mix_format] = aaudio_get_mix_format,
    [get_device_period] = aaudio_get_device_period,
    [get_buffer_size] = aaudio_get_buffer_size,
    [get_latency] = aaudio_get_latency,
    [get_current_padding] = aaudio_get_current_padding,
    [get_next_packet_size] = aaudio_get_next_packet_size,
    [get_frequency] = aaudio_get_frequency,
    [get_position] = aaudio_get_position,
    [set_volumes] = aaudio_set_volumes,
    [set_event_handle] = aaudio_set_event_handle,
    [set_sample_rate] = aaudio_set_sample_rate,
    [test_connect] = aaudio_test_connect,
    [is_started] = aaudio_is_started,
    [get_prop_value] = aaudio_get_prop_value,
    [midi_get_driver] = aaudio_midi_get_driver,
    [midi_init] = aaudio_midi_init,
    [midi_release] = aaudio_midi_release,
    [midi_out_message] = aaudio_midi_out_message,
    [midi_in_message] = aaudio_midi_in_message,
    [midi_notify_wait] = aaudio_midi_notify_wait,
    [aux_message] = aaudio_aux_message,
};

C_ASSERT(ARRAYSIZE(__wine_unix_call_funcs) == funcs_count);

#ifdef _WIN64

typedef UINT PTR32;

struct notify_context32_layout
{
    BOOL send_notify;
    WORD dev_id, msg;
    PTR32 param_1, param_2, callback, flags, device, instance;
};

static NTSTATUS aaudio_wow64_check_stream(stream_handle handle, const umeshu_guest_layout_v1 *layout,
                                          struct stream **stream_out)
{
    struct stream *s = get_stream(handle);
    NTSTATUS status;

    if (!s) return STATUS_INVALID_HANDLE;
    status = umeshu_guest_media_owner_check(&s->guest_owner, layout);
    if (status) return status;
    if (stream_out) *stream_out = s;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_process_attach(void *args)
{
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    (void)args;
    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;

    if (!umeshu_guest_media_is_window32(&layout))
    {
        SYSTEM_BASIC_INFORMATION info;
        NtQuerySystemInformation(SystemEmulationBasicInformation, &info, sizeof(info), NULL);
        zero_bits = (ULONG_PTR)info.HighestUserAddress | 0x7fffffff;
    }
    else
    {
        zero_bits = 0;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_endpoint_ids(void *args)
{
    struct
    {
        EDataFlow flow;
        PTR32 endpoints;
        unsigned int size;
        HRESULT result;
        unsigned int num;
        unsigned int default_idx;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *endpoints_ptr = NULL;
    struct get_endpoint_ids_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = E_FAIL; return status; }

    gst = umeshu_guest_media_decode_buffer32(&layout, params32->endpoints, params32->size, 0, &endpoints_ptr);
    if (gst != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.flow = params32->flow;
    params.endpoints = endpoints_ptr;
    params.size = params32->size;
    aaudio_get_endpoint_ids(&params);
    params32->size = params.size;
    params32->result = params.result;
    params32->num = params.num;
    params32->default_idx = params.default_idx;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_create_stream(void *args)
{
    struct
    {
        PTR32 name;
        PTR32 device;
        EDataFlow flow;
        AUDCLNT_SHAREMODE share;
        DWORD flags;
        REFERENCE_TIME duration;
        REFERENCE_TIME period;
        PTR32 fmt;
        HRESULT result;
        PTR32 channel_count;
        PTR32 stream;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    const WCHAR *name_ptr = NULL;
    const char *device_ptr = NULL;
    const WAVEFORMATEX *fmt_ptr = NULL;
    void *channel_count_ptr = NULL, *stream_ptr = NULL;
    struct create_stream_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = E_FAIL; return status; }

    if ((gst = umeshu_guest_media_decode_wstr32(&layout, params32->name, 1,
                                                UMESHU_GUEST_MEDIA_MAX_WSTR_CHARS, &name_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_cstr32(&layout, params32->device, 0,
                                                UMESHU_GUEST_MEDIA_MAX_STR_BYTES, &device_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_waveformat32(&layout, params32->fmt, &fmt_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->channel_count, sizeof(UINT32),
                                                    &channel_count_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->stream, sizeof(stream_handle),
                                                    &stream_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.name = name_ptr;
    params.device = device_ptr;
    params.flow = params32->flow;
    params.share = params32->share;
    params.flags = params32->flags;
    params.duration = params32->duration;
    params.period = params32->period;
    params.fmt = fmt_ptr;
    params.channel_count = channel_count_ptr;
    params.stream = stream_ptr;
    aaudio_create_stream_impl(&params, &layout);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_release_stream(void *args)
{
    struct
    {
        stream_handle stream;
        HRESULT result;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    struct release_stream_params params;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    params.stream = params32->stream;
    aaudio_release_stream(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_start(void *args)
{
    struct start_params *params32 = args;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    return aaudio_start(params32);
}

static NTSTATUS aaudio_wow64_stop(void *args)
{
    struct stop_params *params32 = args;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    return aaudio_stop(params32);
}

static NTSTATUS aaudio_wow64_reset(void *args)
{
    struct reset_params *params32 = args;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    return aaudio_reset(params32);
}

static NTSTATUS aaudio_wow64_get_render_buffer(void *args)
{
    struct
    {
        stream_handle stream;
        UINT32 frames;
        HRESULT result;
        PTR32 data;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    struct stream *s = NULL;
    void *data_slot_ptr = NULL;
    PTR32 *data_slot;
    BYTE *data = NULL;
    struct get_render_buffer_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, &s);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    gst = umeshu_guest_media_decode_required32(&layout, params32->data, sizeof(PTR32), &data_slot_ptr);
    if (gst != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }
    data_slot = data_slot_ptr;

    params.stream = params32->stream;
    params.frames = params32->frames;
    params.data = &data;
    aaudio_get_render_buffer(&params);
    if (data)
    {
        uint32_t guest_buf = 0;
        uint64_t span_bytes = (uint64_t)params32->frames * s->align;

        gst = umeshu_guest_media_encode_span32(&layout, data, span_bytes, &guest_buf);
        if (gst != UMESHU_GUEST_OK)
        {
            pthread_mutex_lock(&s->lock);
            s->reserved = 0;
            pthread_mutex_unlock(&s->lock);
            *data_slot = 0;
            params32->result = E_OUTOFMEMORY;
            return umeshu_guest_media_status_to_nt(gst);
        }
        *data_slot = guest_buf;
    }
    else
    {
        *data_slot = 0;
    }
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_release_render_buffer(void *args)
{
    struct release_render_buffer_params *params32 = args;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    return aaudio_release_render_buffer(params32);
}

static NTSTATUS aaudio_wow64_get_capture_buffer(void *args)
{
    struct
    {
        stream_handle stream;
        HRESULT result;
        PTR32 data;
        PTR32 frames;
        PTR32 flags;
        PTR32 devpos;
        PTR32 qpcpos;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *data_slot_ptr = NULL, *frames_ptr = NULL, *flags_ptr = NULL;
    void *devpos_ptr = NULL, *qpcpos_ptr = NULL;
    PTR32 *data_slot;
    BYTE *data = NULL;
    struct get_capture_buffer_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    if (params32->stream)
    {
        status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
        if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    }

    if ((gst = umeshu_guest_media_decode_required32(&layout, params32->data, sizeof(PTR32), &data_slot_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->frames, sizeof(UINT32), &frames_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->flags, sizeof(UINT), &flags_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_optional32(&layout, params32->devpos, sizeof(UINT64), &devpos_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_optional32(&layout, params32->qpcpos, sizeof(UINT64), &qpcpos_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }
    data_slot = data_slot_ptr;

    params.stream = params32->stream;
    params.data = &data;
    params.frames = frames_ptr;
    params.flags = flags_ptr;
    params.devpos = devpos_ptr;
    params.qpcpos = qpcpos_ptr;
    aaudio_get_capture_buffer(&params);
    params32->result = params.result;
    *data_slot = 0;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_release_capture_buffer(void *args)
{
    struct release_capture_buffer_params *params32 = args;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    if (params32->stream)
    {
        status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
        if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    }
    return aaudio_release_capture_buffer(params32);
}

static NTSTATUS aaudio_wow64_is_format_supported(void *args)
{
    struct
    {
        PTR32 device;
        EDataFlow flow;
        AUDCLNT_SHAREMODE share;
        PTR32 fmt_in;
        HRESULT result;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    const char *device_ptr = NULL;
    const WAVEFORMATEX *fmt_ptr = NULL;
    struct is_format_supported_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = E_FAIL; return status; }

    if ((gst = umeshu_guest_media_decode_cstr32(&layout, params32->device, 0,
                                                UMESHU_GUEST_MEDIA_MAX_STR_BYTES, &device_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_waveformat32(&layout, params32->fmt_in, &fmt_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.device = device_ptr;
    params.flow = params32->flow;
    params.share = params32->share;
    params.fmt_in = fmt_ptr;
    aaudio_is_format_supported(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_loopback_capture_device(void *args)
{
    struct
    {
        PTR32 name;
        PTR32 device;
        PTR32 ret_device;
        UINT32 ret_device_len;
        HRESULT result;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    const WCHAR *name_ptr = NULL;
    const char *device_ptr = NULL;
    void *ret_device_ptr = NULL;
    struct get_loopback_capture_device_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    if ((gst = umeshu_guest_media_decode_wstr32(&layout, params32->name, 1,
                                                UMESHU_GUEST_MEDIA_MAX_WSTR_CHARS, &name_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_cstr32(&layout, params32->device, 0,
                                                UMESHU_GUEST_MEDIA_MAX_STR_BYTES, &device_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_buffer32(&layout, params32->ret_device, params32->ret_device_len,
                                                  1, &ret_device_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.name = name_ptr;
    params.device = device_ptr;
    params.ret_device = ret_device_ptr;
    params.ret_device_len = params32->ret_device_len;
    aaudio_get_loopback_capture_device(&params);
    params32->result = params.result;
    params32->ret_device_len = params.ret_device_len;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_mix_format(void *args)
{
    struct
    {
        PTR32 device;
        EDataFlow flow;
        PTR32 fmt;
        HRESULT result;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    const char *device_ptr = NULL;
    void *fmt_ptr = NULL;
    struct get_mix_format_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = E_FAIL; return status; }

    if ((gst = umeshu_guest_media_decode_cstr32(&layout, params32->device, 0,
                                                UMESHU_GUEST_MEDIA_MAX_STR_BYTES, &device_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->fmt, sizeof(WAVEFORMATEXTENSIBLE),
                                                    &fmt_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.device = device_ptr;
    params.flow = params32->flow;
    params.fmt = fmt_ptr;
    aaudio_get_mix_format(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_device_period(void *args)
{
    struct
    {
        PTR32 device;
        EDataFlow flow;
        HRESULT result;
        PTR32 def_period;
        PTR32 min_period;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    const char *device_ptr = NULL;
    void *def_ptr = NULL, *min_ptr = NULL;
    struct get_device_period_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = E_FAIL; return status; }

    if ((gst = umeshu_guest_media_decode_cstr32(&layout, params32->device, 0,
                                                UMESHU_GUEST_MEDIA_MAX_STR_BYTES, &device_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_optional32(&layout, params32->def_period, sizeof(REFERENCE_TIME),
                                                    &def_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_optional32(&layout, params32->min_period, sizeof(REFERENCE_TIME),
                                                    &min_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.device = device_ptr;
    params.flow = params32->flow;
    params.def_period = def_ptr;
    params.min_period = min_ptr;
    aaudio_get_device_period(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_buffer_size(void *args)
{
    struct
    {
        stream_handle stream;
        HRESULT result;
        PTR32 frames;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *frames_ptr = NULL;
    struct get_buffer_size_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    gst = umeshu_guest_media_decode_required32(&layout, params32->frames, sizeof(UINT32), &frames_ptr);
    if (gst != UMESHU_GUEST_OK) { params32->result = E_POINTER; return umeshu_guest_media_status_to_nt(gst); }

    params.stream = params32->stream;
    params.frames = frames_ptr;
    aaudio_get_buffer_size(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_latency(void *args)
{
    struct
    {
        stream_handle stream;
        HRESULT result;
        PTR32 latency;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *latency_ptr = NULL;
    struct get_latency_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    gst = umeshu_guest_media_decode_required32(&layout, params32->latency, sizeof(REFERENCE_TIME), &latency_ptr);
    if (gst != UMESHU_GUEST_OK) { params32->result = E_POINTER; return umeshu_guest_media_status_to_nt(gst); }

    params.stream = params32->stream;
    params.latency = latency_ptr;
    aaudio_get_latency(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_current_padding(void *args)
{
    struct
    {
        stream_handle stream;
        HRESULT result;
        PTR32 padding;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *padding_ptr = NULL;
    struct get_current_padding_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    gst = umeshu_guest_media_decode_required32(&layout, params32->padding, sizeof(UINT32), &padding_ptr);
    if (gst != UMESHU_GUEST_OK) { params32->result = E_POINTER; return umeshu_guest_media_status_to_nt(gst); }

    params.stream = params32->stream;
    params.padding = padding_ptr;
    aaudio_get_current_padding(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_next_packet_size(void *args)
{
    struct
    {
        stream_handle stream;
        HRESULT result;
        PTR32 frames;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *frames_ptr = NULL;
    struct get_next_packet_size_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    if (params32->stream)
    {
        status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
        if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    }

    gst = umeshu_guest_media_decode_required32(&layout, params32->frames, sizeof(UINT32), &frames_ptr);
    if (gst != UMESHU_GUEST_OK) { params32->result = E_POINTER; return umeshu_guest_media_status_to_nt(gst); }

    params.stream = params32->stream;
    params.frames = frames_ptr;
    aaudio_get_next_packet_size(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_frequency(void *args)
{
    struct
    {
        stream_handle stream;
        HRESULT result;
        PTR32 freq;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *freq_ptr = NULL;
    struct get_frequency_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    gst = umeshu_guest_media_decode_required32(&layout, params32->freq, sizeof(UINT64), &freq_ptr);
    if (gst != UMESHU_GUEST_OK) { params32->result = E_POINTER; return umeshu_guest_media_status_to_nt(gst); }

    params.stream = params32->stream;
    params.freq = freq_ptr;
    aaudio_get_frequency(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_get_position(void *args)
{
    struct
    {
        stream_handle stream;
        BOOL device;
        HRESULT result;
        PTR32 pos;
        PTR32 qpctime;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    void *pos_ptr = NULL, *qpc_ptr = NULL;
    struct get_position_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    if ((gst = umeshu_guest_media_decode_required32(&layout, params32->pos, sizeof(UINT64), &pos_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_optional32(&layout, params32->qpctime, sizeof(UINT64), &qpc_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.stream = params32->stream;
    params.device = params32->device;
    params.pos = pos_ptr;
    params.qpctime = qpc_ptr;
    aaudio_get_position(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_set_volumes(void *args)
{
    struct
    {
        stream_handle stream;
        float master_volume;
        PTR32 volumes;
        PTR32 session_volumes;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    struct stream *s = NULL;
    void *volumes_ptr = NULL, *session_ptr = NULL;
    struct set_volumes_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;
    status = aaudio_wow64_check_stream(params32->stream, &layout, &s);
    if (status) return status;

    if ((gst = umeshu_guest_media_decode_array32(&layout, params32->volumes, s->channels,
                                                 sizeof(float), 0, &volumes_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_array32(&layout, params32->session_volumes, s->channels,
                                                 sizeof(float), 0, &session_ptr)) != UMESHU_GUEST_OK)
        return umeshu_guest_media_status_to_nt(gst);

    params.stream = params32->stream;
    params.master_volume = params32->master_volume;
    params.volumes = volumes_ptr;
    params.session_volumes = session_ptr;
    return aaudio_set_volumes(&params);
}

static NTSTATUS aaudio_wow64_set_event_handle(void *args)
{
    struct
    {
        stream_handle stream;
        PTR32 event;
        HRESULT result;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    struct set_event_handle_params params;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }

    /* event is a Windows HANDLE value, not a guest memory address. */
    params.stream = params32->stream;
    params.event = ULongToHandle(params32->event);
    aaudio_set_event_handle(&params);
    params32->result = params.result;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_set_sample_rate(void *args)
{
    struct set_sample_rate_params *params32 = args;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = E_NOTIMPL; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    return aaudio_set_sample_rate(params32);
}

static NTSTATUS aaudio_wow64_test_connect(void *args)
{
    struct
    {
        PTR32 name;
        enum driver_priority priority;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    const WCHAR *name_ptr = NULL;
    struct test_connect_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->priority = Priority_Unavailable; return status; }

    gst = umeshu_guest_media_decode_wstr32(&layout, params32->name, 1,
                                           UMESHU_GUEST_MEDIA_MAX_WSTR_CHARS, &name_ptr);
    if (gst != UMESHU_GUEST_OK)
    {
        params32->priority = Priority_Unavailable;
        return umeshu_guest_media_status_to_nt(gst);
    }

    params.name = name_ptr;
    aaudio_test_connect(&params);
    params32->priority = params.priority;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_is_started(void *args)
{
    struct is_started_params *params32 = args;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    status = aaudio_wow64_check_stream(params32->stream, &layout, NULL);
    if (status) { params32->result = AUDCLNT_E_DEVICE_INVALIDATED; return status; }
    return aaudio_is_started(params32);
}

static NTSTATUS aaudio_wow64_get_prop_value(void *args)
{
    struct propvariant32
    {
        WORD vt;
        WORD pad1, pad2, pad3;
        union
        {
            ULONG ulVal;
            PTR32 ptr;
            ULARGE_INTEGER uhVal;
        };
    } *value32;
    struct
    {
        PTR32 device;
        EDataFlow flow;
        PTR32 guid;
        PTR32 prop;
        HRESULT result;
        PTR32 value;
        PTR32 buffer; /* caller allocated buffer to hold value's strings */
        PTR32 buffer_size;
    } *params32 = args;
    umeshu_guest_layout_v1 layout;
    const char *device_ptr = NULL;
    void *guid_ptr = NULL, *prop_ptr = NULL, *value_ptr = NULL;
    void *buffer_ptr = NULL, *buffer_size_ptr = NULL;
    unsigned int *buf_size;
    PROPVARIANT value;
    struct get_prop_value_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) { params32->result = E_FAIL; return status; }

    if ((gst = umeshu_guest_media_decode_cstr32(&layout, params32->device, 0,
                                                UMESHU_GUEST_MEDIA_MAX_STR_BYTES, &device_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_optional32(&layout, params32->guid, sizeof(GUID), &guid_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->prop, sizeof(PROPERTYKEY), &prop_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->value, sizeof(*value32), &value_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, params32->buffer_size, sizeof(unsigned int),
                                                    &buffer_size_ptr)) != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }
    buf_size = buffer_size_ptr;
    gst = umeshu_guest_media_decode_buffer32(&layout, params32->buffer, *buf_size, 0, &buffer_ptr);
    if (gst != UMESHU_GUEST_OK)
    {
        params32->result = E_POINTER;
        return umeshu_guest_media_status_to_nt(gst);
    }

    memset(&value, 0, sizeof(value));
    params.device = device_ptr;
    params.flow = params32->flow;
    params.guid = guid_ptr;
    params.prop = prop_ptr;
    params.value = &value;
    params.buffer = buffer_ptr;
    params.buffer_size = buf_size;
    aaudio_get_prop_value(&params);
    params32->result = params.result;
    if (SUCCEEDED(params.result))
    {
        value32 = value_ptr;
        value32->vt = value.vt;
        switch (value.vt)
        {
        case VT_UI4:
            value32->ulVal = value.ulVal;
            break;
        case VT_LPWSTR:
            value32->ptr = params32->buffer;
            break;
        default:
            FIXME("Unhandled vt %04x\n", value.vt);
        }
    }
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_midi_get_driver(void *args)
{
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;
    return aaudio_midi_get_driver(args);
}

static NTSTATUS aaudio_wow64_midi_init(void *args)
{
    struct { PTR32 err; } *p = args;
    umeshu_guest_layout_v1 layout;
    void *err_ptr = NULL;
    struct midi_init_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;
    gst = umeshu_guest_media_decode_required32(&layout, p->err, sizeof(UINT), &err_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.err = err_ptr;
    return aaudio_midi_init(&params);
}

static NTSTATUS aaudio_wow64_midi_notify_wait(void *args)
{
    struct { PTR32 quit, notify; } *p = args;
    umeshu_guest_layout_v1 layout, live_layout;
    void *quit_ptr = NULL, *notify_ptr = NULL;
    BOOL quit_val = FALSE;
    struct midi_notify_wait_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;
    if ((gst = umeshu_guest_media_decode_required32(&layout, p->quit, sizeof(BOOL), &quit_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_optional32(&layout, p->notify, sizeof(struct notify_context32_layout),
                                                    &notify_ptr)) != UMESHU_GUEST_OK)
        return umeshu_guest_media_status_to_nt(gst);

    params.quit = &quit_val;
    params.notify = NULL;
    status = aaudio_midi_notify_wait(&params);
    if (status) return status;

    status = umeshu_guest_media_get_layout(&live_layout, 1);
    if (!status)
        status = umeshu_guest_media_status_to_nt(
            umeshu_guest_check_instance(&live_layout, layout.instance_id, layout.generation));
    if (status) return status;

    *(BOOL *)quit_ptr = quit_val;
    return STATUS_SUCCESS;
}

struct midi_message32
{
    UINT dev_id, msg;
    PTR32 user, param_1, param_2, err, notify;
};

static NTSTATUS aaudio_wow64_midi_in_message(void *args)
{
    struct midi_message32 *p = args;
    umeshu_guest_layout_v1 layout;
    void *err_ptr = NULL, *notify_ptr = NULL;
    struct notify_context notify;
    struct midi_in_message_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;
    if ((gst = umeshu_guest_media_decode_required32(&layout, p->err, sizeof(UINT), &err_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_required32(&layout, p->notify, sizeof(struct notify_context32_layout),
                                                    &notify_ptr)) != UMESHU_GUEST_OK)
        return umeshu_guest_media_status_to_nt(gst);

    memset(&params, 0, sizeof(params));
    params.msg = p->msg;
    params.err = err_ptr;
    params.notify = &notify;
    aaudio_midi_in_message(&params);
    ((struct notify_context32_layout *)notify_ptr)->send_notify = notify.send_notify;
    return STATUS_SUCCESS;
}

static NTSTATUS aaudio_wow64_aux_message(void *args)
{
    struct { UINT dev_id, msg; PTR32 user, param_1, param_2, err; } *p = args;
    umeshu_guest_layout_v1 layout;
    void *err_ptr = NULL;
    struct aux_message_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    status = umeshu_guest_media_get_layout(&layout, 1);
    if (status) return status;
    gst = umeshu_guest_media_decode_required32(&layout, p->err, sizeof(UINT), &err_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    memset(&params, 0, sizeof(params));
    params.msg = p->msg;
    params.err = err_ptr;
    return aaudio_aux_message(&params);
}


const unixlib_entry_t __wine_unix_call_wow64_funcs[] =
{
    [process_attach] = aaudio_wow64_process_attach,
    [process_detach] = aaudio_noop,
    [main_loop_start] = aaudio_noop,
    [main_loop_stop] = aaudio_noop,
    [get_endpoint_ids] = aaudio_wow64_get_endpoint_ids,
    [create_stream] = aaudio_wow64_create_stream,
    [release_stream] = aaudio_wow64_release_stream,
    [start] = aaudio_wow64_start,
    [stop] = aaudio_wow64_stop,
    [reset] = aaudio_wow64_reset,
    [get_render_buffer] = aaudio_wow64_get_render_buffer,
    [release_render_buffer] = aaudio_wow64_release_render_buffer,
    [get_capture_buffer] = aaudio_wow64_get_capture_buffer,
    [release_capture_buffer] = aaudio_wow64_release_capture_buffer,
    [is_format_supported] = aaudio_wow64_is_format_supported,
    [get_loopback_capture_device] = aaudio_wow64_get_loopback_capture_device,
    [get_mix_format] = aaudio_wow64_get_mix_format,
    [get_device_period] = aaudio_wow64_get_device_period,
    [get_buffer_size] = aaudio_wow64_get_buffer_size,
    [get_latency] = aaudio_wow64_get_latency,
    [get_current_padding] = aaudio_wow64_get_current_padding,
    [get_next_packet_size] = aaudio_wow64_get_next_packet_size,
    [get_frequency] = aaudio_wow64_get_frequency,
    [get_position] = aaudio_wow64_get_position,
    [set_volumes] = aaudio_wow64_set_volumes,
    [set_event_handle] = aaudio_wow64_set_event_handle,
    [set_sample_rate] = aaudio_wow64_set_sample_rate,
    [test_connect] = aaudio_wow64_test_connect,
    [is_started] = aaudio_wow64_is_started,
    [get_prop_value] = aaudio_wow64_get_prop_value,
    [midi_get_driver] = aaudio_wow64_midi_get_driver,
    [midi_init] = aaudio_wow64_midi_init,
    [midi_release] = aaudio_midi_release,
    [midi_out_message] = aaudio_wow64_midi_out_message,
    [midi_in_message] = aaudio_wow64_midi_in_message,
    [midi_notify_wait] = aaudio_wow64_midi_notify_wait,
    [aux_message] = aaudio_wow64_aux_message,
};

C_ASSERT(ARRAYSIZE(__wine_unix_call_wow64_funcs) == funcs_count);

#endif /* _WIN64 */
