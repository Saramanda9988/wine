/*
 * Copyright 2019 Alistair Leslie-Hughes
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

#include <math.h>

#define COBJMACROS
#include "dmo.h"
#include "mmreg.h"
#include "mmsystem.h"
#include "uuids.h"
#include "strmif.h"
#include "initguid.h"
#include "medparam.h"
#include "dsound.h"
#include "rpcproxy.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(dsdmo);

enum effect_kind
{
    EFFECT_I3DL2, EFFECT_EQ, EFFECT_WAVES_REVERB, EFFECT_ECHO, EFFECT_COMPRESSOR,
    EFFECT_CHORUS, EFFECT_FLANGER, EFFECT_DISTORTION, EFFECT_GARGLE
};

union effect_params
{
    DSFXParamEq eq;
    DSFXWavesReverb waves_reverb;
    DSFXEcho echo;
    DSFXCompressor compressor;
    DSFXChorus chorus;
    DSFXFlanger flanger;
    DSFXDistortion distortion;
    DSFXGargle gargle;
};

struct effect_state
{
    unsigned int pos;
    double phase, z1[2], z2[2];
    float envelope, lowpass[2], damping[4];
};

struct effect
{
    IMediaObject IMediaObject_iface;
    IMediaObjectInPlace IMediaObjectInPlace_iface;
    IMediaParams IMediaParams_iface;
    IMediaParamInfo IMediaParamInfo_iface;
    IUnknown IUnknown_inner;
    IUnknown *outer_unk;
    LONG refcount;

    CRITICAL_SECTION cs;
    WAVEFORMATEX format;
    BOOL output_set;
    DMO_OUTPUT_DATA_BUFFER pending;

    union effect_params params;
    struct effect_state state;
    float *delay;
    unsigned int frames, delay_channels;

    const struct effect_ops *ops;
};

struct effect_ops
{
    enum effect_kind kind;
    unsigned int delay_ms;
    void *(*query_interface)(struct effect *effect, REFIID iid);
    void (*destroy)(struct effect *effect);
};

static struct effect *impl_from_IUnknown(IUnknown *iface)
{
    return CONTAINING_RECORD(iface, struct effect, IUnknown_inner);
}

static HRESULT WINAPI effect_inner_QueryInterface(IUnknown *iface, REFIID iid, void **out)
{
    struct effect *effect = impl_from_IUnknown(iface);

    TRACE("effect %p, iid %s, out %p.\n", effect, debugstr_guid(iid), out);

    if (IsEqualGUID(iid, &IID_IUnknown))
        *out = iface;
    else if (IsEqualGUID(iid, &IID_IMediaObject))
        *out = &effect->IMediaObject_iface;
    else if (IsEqualGUID(iid, &IID_IMediaObjectInPlace))
        *out = &effect->IMediaObjectInPlace_iface;
    else if (IsEqualGUID(iid, &IID_IMediaParams))
        *out = &effect->IMediaParams_iface;
    else if (IsEqualGUID(iid, &IID_IMediaParamInfo))
        *out = &effect->IMediaParamInfo_iface;
    else if (!(*out = effect->ops->query_interface(effect, iid)))
    {
        WARN("%s not implemented; returning E_NOINTERFACE.\n", debugstr_guid(iid));
        return E_NOINTERFACE;
    }

    IUnknown_AddRef((IUnknown *)*out);
    return S_OK;
}

static ULONG WINAPI effect_inner_AddRef(IUnknown *iface)
{
    struct effect *effect = impl_from_IUnknown(iface);
    ULONG refcount = InterlockedIncrement(&effect->refcount);

    TRACE("%p increasing refcount to %lu.\n", effect, refcount);
    return refcount;
}

static ULONG WINAPI effect_inner_Release(IUnknown *iface)
{
    struct effect *effect = impl_from_IUnknown(iface);
    ULONG refcount = InterlockedDecrement(&effect->refcount);

    TRACE("%p decreasing refcount to %lu.\n", effect, refcount);

    if (!refcount)
    {
        if (effect->pending.pBuffer) IMediaBuffer_Release(effect->pending.pBuffer);
        free(effect->delay);
        effect->cs.DebugInfo->Spare[0] = 0;
        DeleteCriticalSection(&effect->cs);
        effect->ops->destroy(effect);
    }
    return refcount;
}

static const IUnknownVtbl effect_inner_vtbl =
{
    effect_inner_QueryInterface,
    effect_inner_AddRef,
    effect_inner_Release,
};

static struct effect *impl_from_IMediaObject(IMediaObject *iface)
{
    return CONTAINING_RECORD(iface, struct effect, IMediaObject_iface);
}

static HRESULT WINAPI effect_QueryInterface(IMediaObject *iface, REFIID iid, void **out)
{
    struct effect *effect = impl_from_IMediaObject(iface);
    return IUnknown_QueryInterface(effect->outer_unk, iid, out);
}

static ULONG WINAPI effect_AddRef(IMediaObject *iface)
{
    struct effect *effect = impl_from_IMediaObject(iface);
    return IUnknown_AddRef(effect->outer_unk);
}

static ULONG WINAPI effect_Release(IMediaObject *iface)
{
    struct effect *effect = impl_from_IMediaObject(iface);
    return IUnknown_Release(effect->outer_unk);
}

static float clamp_param(float value, float low, float high)
{
    if (!(value >= low)) return low;
    return min(value, high);
}

static float limit_sample(float value)
{
    return isfinite(value) ? clamp_param(value, -1.0f, 1.0f) : 0.0f;
}

static void reset_effect(struct effect *effect)
{
    IMediaBuffer *buffer = effect->pending.pBuffer;

    effect->pending.pBuffer = NULL;
    if (buffer) IMediaBuffer_Release(buffer);
    memset(&effect->state, 0, sizeof(effect->state));
    if (effect->delay)
        memset(effect->delay, 0, effect->frames * effect->delay_channels * sizeof(float));
}

/* Fractional delay in frames. The extra frame keeps the older tap in range. */
static float read_delay(struct effect *effect, unsigned int channel, float delay)
{
    unsigned int whole, index, prev;

    delay = clamp_param(delay, 1, effect->frames - 1);
    whole = delay;
    index = effect->state.pos + effect->frames - whole;
    if (index >= effect->frames) index -= effect->frames;
    prev = index ? index - 1 : effect->frames - 1;
    return effect->delay[2 * index + channel] * (1 - (delay - whole)) +
            effect->delay[2 * prev + channel] * (delay - whole);
}

struct coefficients
{
    double b0, b1, b2, a1, a2;
    float gain, mix, cutoff, drive, attack, release, threshold, exponent;
    float feedback[4], damping[4];
    unsigned int tap[4];
};

/* Use a peaking biquad for ParamEq and a band-pass for the distortion post-EQ. */
static void set_biquad(struct coefficients *c, double rate, double center, double bandwidth,
        double gain, BOOL bandpass)
{
    double w = 2 * M_PI * min(center / rate, 0.49);
    double a = pow(10, gain / 40);
    double alpha = sin(w) * bandwidth / (2 * center);
    double scale = 1 / (1 + alpha / a);

    c->a1 = -2 * cos(w) * scale;
    c->a2 = (1 - alpha / a) * scale;
    c->b0 = (bandpass ? alpha : 1 + alpha * a) * scale;
    c->b1 = bandpass ? 0 : c->a1;
    c->b2 = (bandpass ? -alpha : 1 - alpha * a) * scale;
}

static void get_coefficients(const struct effect *effect, struct coefficients *c)
{
    const union effect_params *p = &effect->params;
    double rate = effect->format.nSamplesPerSec, ratio;
    static const double delays[] = {0.0297, 0.0331, 0.0371, 0.0411};
    unsigned int i;

    switch (effect->ops->kind)
    {
    case EFFECT_EQ:
        /* The bandwidth is specified in semitones. */
        ratio = pow(2, p->eq.fBandwidth / 24.0);
        set_biquad(c, rate, p->eq.fCenter, p->eq.fCenter * (ratio - 1 / ratio), p->eq.fGain, FALSE);
        break;
    case EFFECT_DISTORTION:
        c->gain = pow(10, p->distortion.fGain / 20.0);
        c->cutoff = 1 - exp(-2 * M_PI * p->distortion.fPreLowpassCutoff / rate);
        c->drive = pow(10, p->distortion.fEdge / 50.0);
        set_biquad(c, rate, p->distortion.fPostEQCenterFrequency, p->distortion.fPostEQBandwidth, 0, TRUE);
        break;
    case EFFECT_COMPRESSOR:
        c->attack = 1 - exp(-1000 / (rate * p->compressor.fAttack));
        c->release = 1 - exp(-1000 / (rate * p->compressor.fRelease));
        c->threshold = pow(10, p->compressor.fThreshold / 20.0);
        c->gain = pow(10, p->compressor.fGain / 20.0);
        c->exponent = 1 / p->compressor.fRatio - 1;
        break;
    case EFFECT_WAVES_REVERB:
        c->gain = pow(10, p->waves_reverb.fInGain / 20.0);
        c->mix = pow(10, p->waves_reverb.fReverbMix / 20.0);
        for (i = 0; i < ARRAY_SIZE(delays); ++i)
        {
            /* Set the loop gain for a 60 dB decay over fReverbTime. */
            c->tap[i] = max(1u, (unsigned int)(delays[i] * rate + 0.5));
            c->feedback[i] = pow(0.001, delays[i] * 1000 / p->waves_reverb.fReverbTime);
            c->damping[i] = pow(c->feedback[i], 1.0 / p->waves_reverb.fHighFreqRTRatio - 1);
        }
        break;
    default:
        break;
    }
}

static void modulate_delay(struct effect *effect, float *samples, float mix, float depth, float feedback,
        float frequency, LONG waveform, float delay, LONG phase)
{
    struct effect_state *state = &effect->state;
    unsigned int ch;
    double lfo, t;
    float wet;

    for (ch = 0; ch < effect->format.nChannels; ++ch)
    {
        t = state->phase + (ch ? (phase - 2) * 0.25 : 0);
        t -= floor(t);
        lfo = waveform ? sin(2 * M_PI * t) : 1 - 4 * fabs(t - 0.5);
        wet = read_delay(effect, ch, delay * (1 + depth * 0.01 * lfo) * effect->format.nSamplesPerSec / 1000);
        effect->delay[2 * state->pos + ch] = limit_sample(samples[ch] + wet * feedback * 0.01f);
        samples[ch] += (wet - samples[ch]) * mix * 0.01f;
    }
    state->phase += frequency / effect->format.nSamplesPerSec;
    state->phase -= floor(state->phase);
}

/* Four damped delay lines coupled by an orthogonal reflection matrix. */
static void process_reverb(struct effect *effect, const struct coefficients *c, float *samples)
{
    struct effect_state *state = &effect->state;
    float sum = 0, wet[4], input, filtered;
    unsigned int i, index;

    for (i = 0; i < 4; ++i)
    {
        index = state->pos + effect->frames - c->tap[i];
        if (index >= effect->frames) index -= effect->frames;
        wet[i] = effect->delay[4 * index + i];
        sum += wet[i];
    }
    for (i = 0; i < 4; ++i)
    {
        input = samples[i % effect->format.nChannels] * c->gain;
        filtered = sum * 0.5f - wet[i];
        /* A two-tap low-pass has unity DC gain and the desired Nyquist gain. */
        filtered = filtered + (state->damping[i] - filtered) * (1 - c->damping[i]) * 0.5f;
        state->damping[i] = sum * 0.5f - wet[i];
        effect->delay[4 * state->pos + i] = limit_sample(input + c->feedback[i] * filtered);
    }
    if (effect->format.nChannels == 1)
        samples[0] = samples[0] * c->gain + c->mix * sum * 0.25f;
    else
        for (i = 0; i < 2; ++i)
            samples[i] = samples[i] * c->gain + c->mix * (wet[i] + wet[i + 2]) * 0.5f;
}

static void process_frame(struct effect *effect, const struct coefficients *c, float *samples)
{
    const union effect_params *p = &effect->params;
    struct effect_state *state = &effect->state;
    unsigned int ch, channels = effect->format.nChannels;
    float rate = effect->format.nSamplesPerSec;
    float wet[2], gain, peak, delay, x;
    double y;

    switch (effect->ops->kind)
    {
    case EFFECT_GARGLE:
        gain = p->gargle.dwWaveShape ? state->phase < 0.5 : 1 - 2 * fabs(state->phase - 0.5);
        for (ch = 0; ch < channels; ++ch) samples[ch] *= gain;
        state->phase += p->gargle.dwRateHz / rate;
        state->phase -= floor(state->phase);
        break;

    case EFFECT_CHORUS:
        modulate_delay(effect, samples, p->chorus.fWetDryMix, p->chorus.fDepth, p->chorus.fFeedback,
                p->chorus.fFrequency, p->chorus.lWaveform, p->chorus.fDelay, p->chorus.lPhase);
        break;

    case EFFECT_FLANGER:
        modulate_delay(effect, samples, p->flanger.fWetDryMix, p->flanger.fDepth, p->flanger.fFeedback,
                p->flanger.fFrequency, p->flanger.lWaveform, p->flanger.fDelay, p->flanger.lPhase);
        break;

    case EFFECT_ECHO:
        for (ch = 0; ch < channels; ++ch)
            wet[ch] = read_delay(effect, ch, (ch ? p->echo.fRightDelay : p->echo.fLeftDelay) * rate / 1000);
        for (ch = 0; ch < channels; ++ch)
        {
            unsigned int source = p->echo.lPanDelay ? channels - 1 - ch : ch;
            effect->delay[2 * state->pos + ch] = limit_sample(samples[ch] + p->echo.fFeedback * 0.01f * wet[source]);
            samples[ch] += (wet[ch] - samples[ch]) * p->echo.fWetDryMix * 0.01f;
        }
        break;

    case EFFECT_COMPRESSOR:
        peak = fabsf(samples[0]);
        if (channels == 2) peak = max(peak, fabsf(samples[1]));
        state->envelope += (peak - state->envelope) * (peak > state->envelope ? c->attack : c->release);
        gain = c->gain;
        if (state->envelope > c->threshold) gain *= powf(state->envelope / c->threshold, c->exponent);
        delay = rate * p->compressor.fPredelay / 1000;
        for (ch = 0; ch < channels; ++ch)
        {
            effect->delay[2 * state->pos + ch] = samples[ch];
            samples[ch] = gain * (delay >= 1 ? read_delay(effect, ch, delay) : samples[ch]);
        }
        break;

    case EFFECT_EQ:
    case EFFECT_DISTORTION:
        for (ch = 0; ch < channels; ++ch)
        {
            x = samples[ch];
            if (effect->ops->kind == EFFECT_DISTORTION)
            {
                state->lowpass[ch] += c->cutoff * (x - state->lowpass[ch]);
                x = tanhf(c->drive * state->lowpass[ch]) * c->gain;
            }
            /* Bound the state even when callers switch coefficients every frame. */
            y = c->b0 * x + state->z1[ch];
            y = min(max(y, -32.0), 32.0);
            state->z1[ch] = c->b1 * x - c->a1 * y + state->z2[ch];
            state->z2[ch] = c->b2 * x - c->a2 * y;
            samples[ch] = y;
        }
        break;

    case EFFECT_WAVES_REVERB:
        process_reverb(effect, c, samples);
        break;
    default:
        break;
    }

    if (effect->frames && ++state->pos == effect->frames) state->pos = 0;
}

static void process_samples(struct effect *effect, BYTE *data, DWORD size, BOOL silence)
{
    struct coefficients c = {0};
    unsigned int ch, bytes = effect->format.wBitsPerSample / 8;
    float samples[2];
    SHORT pcm;

    get_coefficients(effect, &c);
    while (size)
    {
        for (ch = 0; ch < effect->format.nChannels; ++ch)
        {
            if (silence)
                samples[ch] = 0;
            else if (bytes == 4)
            {
                memcpy(&samples[ch], data + ch * bytes, sizeof(float));
                samples[ch] = limit_sample(samples[ch]);
            }
            else if (bytes == 2)
            {
                memcpy(&pcm, data + ch * bytes, sizeof(pcm));
                samples[ch] = pcm / 32768.0f;
            }
            else
                samples[ch] = (data[ch] - 128) / 128.0f;
        }

        process_frame(effect, &c, samples);

        for (ch = 0; ch < effect->format.nChannels; ++ch)
        {
            float value = limit_sample(samples[ch]);

            if (bytes == 4)
                memcpy(data + ch * bytes, &value, sizeof(value));
            else if (bytes == 2)
            {
                pcm = min(32767.0f, value * 32768);
                memcpy(data + ch * bytes, &pcm, sizeof(pcm));
            }
            else
                data[ch] = min(255.0f, value * 128 + 128);
        }
        data += effect->format.nBlockAlign;
        size -= effect->format.nBlockAlign;
    }
}

static HRESULT WINAPI effect_GetStreamCount(IMediaObject *iface, DWORD *input, DWORD *output)
{
    if (!input || !output) return E_POINTER;
    *input = *output = 1;
    return S_OK;
}

static HRESULT WINAPI effect_GetInputStreamInfo(IMediaObject *iface, DWORD index, DWORD *flags)
{
    if (index) return DMO_E_INVALIDSTREAMINDEX;
    if (!flags) return E_POINTER;
    *flags = 0;
    return S_OK;
}

static HRESULT WINAPI effect_GetOutputStreamInfo(IMediaObject *iface, DWORD index, DWORD *flags)
{
    if (index) return DMO_E_INVALIDSTREAMINDEX;
    if (!flags) return E_POINTER;
    *flags = 0;
    return S_OK;
}

static HRESULT WINAPI effect_GetInputType(IMediaObject *iface, DWORD index, DWORD type_index, DMO_MEDIA_TYPE *type)
{
    FIXME("iface %p, index %lu, type_index %lu, type %p, stub!\n", iface, index, type_index, type);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_GetOutputType(IMediaObject *iface, DWORD index, DWORD type_index, DMO_MEDIA_TYPE *type)
{
    FIXME("iface %p, index %lu, type_index %lu, type %p, stub!\n", iface, index, type_index, type);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_SetInputType(IMediaObject *iface, DWORD index, const DMO_MEDIA_TYPE *type, DWORD flags)
{
    struct effect *effect = impl_from_IMediaObject(iface);
    const WAVEFORMATEX *format;
    unsigned int frames = 0;
    float *delay = NULL;

    TRACE("iface %p, index %lu, type %p, flags %#lx.\n", iface, index, type, flags);

    if (index) return DMO_E_INVALIDSTREAMINDEX;
    if (flags & ~(DMO_SET_TYPEF_CLEAR | DMO_SET_TYPEF_TEST_ONLY)) return E_INVALIDARG;
    if (flags & DMO_SET_TYPEF_CLEAR)
    {
        if (flags & DMO_SET_TYPEF_TEST_ONLY) return S_OK;
        EnterCriticalSection(&effect->cs);
        reset_effect(effect);
        free(effect->delay);
        effect->delay = NULL;
        effect->frames = 0;
        effect->output_set = FALSE;
        memset(&effect->format, 0, sizeof(effect->format));
        LeaveCriticalSection(&effect->cs);
        return S_OK;
    }

    if (!type) return E_POINTER;
    if (!type->pbFormat || type->cbFormat < sizeof(WAVEFORMATEX)) return DMO_E_TYPE_NOT_ACCEPTED;
    if (!IsEqualGUID(&type->majortype, &MEDIATYPE_Audio))
        return DMO_E_TYPE_NOT_ACCEPTED;

    if (!IsEqualGUID(&type->subtype, &MEDIASUBTYPE_PCM)
            && !IsEqualGUID(&type->subtype, &MEDIASUBTYPE_IEEE_FLOAT))
        return DMO_E_TYPE_NOT_ACCEPTED;

    if (!IsEqualGUID(&type->formattype, &FORMAT_WaveFormatEx))
        return DMO_E_TYPE_NOT_ACCEPTED;

    format = (const WAVEFORMATEX *)type->pbFormat;
    if (format->wFormatTag == WAVE_FORMAT_PCM)
    {
        if (format->wBitsPerSample != 8 && format->wBitsPerSample != 16)
        {
            WARN("Rejecting %u-bit integer PCM.\n", format->wBitsPerSample);
            return DMO_E_TYPE_NOT_ACCEPTED;
        }
    }
    else if (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT)
    {
        if (format->wBitsPerSample != 32)
        {
            WARN("Rejecting %u-bit float PCM.\n", format->wBitsPerSample);
            return DMO_E_TYPE_NOT_ACCEPTED;
        }
    }
    else
    {
        WARN("Rejecting tag %#x.\n", format->wFormatTag);
        return DMO_E_TYPE_NOT_ACCEPTED;
    }

    if (format->nChannels != 1 && format->nChannels != 2)
    {
        WARN("Rejecting %u channels.\n", format->nChannels);
        return DMO_E_TYPE_NOT_ACCEPTED;
    }

    if (!format->nSamplesPerSec || format->nSamplesPerSec > 384000 ||
            format->nBlockAlign != format->nChannels * format->wBitsPerSample / 8)
        return DMO_E_TYPE_NOT_ACCEPTED;
    if (flags & DMO_SET_TYPEF_TEST_ONLY) return S_OK;

    /* Allocate the maximum delay at negotiation, never on the mixer thread. */
    if (effect->ops->delay_ms)
    {
        frames = format->nSamplesPerSec * effect->ops->delay_ms / 1000 + 2;
        if (!(delay = calloc(frames, effect->delay_channels * sizeof(float))))
            return E_OUTOFMEMORY;
    }

    EnterCriticalSection(&effect->cs);
    free(effect->delay);
    effect->delay = NULL;
    reset_effect(effect);
    effect->frames = frames;
    effect->delay = delay;
    effect->output_set = FALSE;
    effect->format = *format;
    LeaveCriticalSection(&effect->cs);

    return S_OK;
}

static HRESULT WINAPI effect_SetOutputType(IMediaObject *iface, DWORD index, const DMO_MEDIA_TYPE *type, DWORD flags)
{
    struct effect *effect = impl_from_IMediaObject(iface);
    HRESULT hr;

    TRACE("iface %p, index %lu, type %p, flags %#lx.\n", iface, index, type, flags);

    if (index) return DMO_E_INVALIDSTREAMINDEX;
    if (flags & ~(DMO_SET_TYPEF_CLEAR | DMO_SET_TYPEF_TEST_ONLY)) return E_INVALIDARG;
    if (flags & DMO_SET_TYPEF_CLEAR)
    {
        if (flags & DMO_SET_TYPEF_TEST_ONLY) return S_OK;
        EnterCriticalSection(&effect->cs);
        effect->output_set = FALSE;
        reset_effect(effect);
        LeaveCriticalSection(&effect->cs);
        return S_OK;
    }

    if (!type) return E_POINTER;
    if (!type->pbFormat || type->cbFormat < sizeof(WAVEFORMATEX)) return DMO_E_TYPE_NOT_ACCEPTED;
    if (!IsEqualGUID(&type->majortype, &MEDIATYPE_Audio))
        return DMO_E_TYPE_NOT_ACCEPTED;

    if (!IsEqualGUID(&type->subtype, &MEDIASUBTYPE_PCM)
            && !IsEqualGUID(&type->subtype, &MEDIASUBTYPE_IEEE_FLOAT))
        return DMO_E_TYPE_NOT_ACCEPTED;

    if (!IsEqualGUID(&type->formattype, &FORMAT_WaveFormatEx))
        return DMO_E_TYPE_NOT_ACCEPTED;

    EnterCriticalSection(&effect->cs);
    if (!effect->format.nBlockAlign)
        hr = DMO_E_TYPE_NOT_SET;
    else if (memcmp(type->pbFormat, &effect->format, sizeof(WAVEFORMATEX)))
        hr = DMO_E_TYPE_NOT_ACCEPTED;
    else
    {
        if (!(flags & DMO_SET_TYPEF_TEST_ONLY)) effect->output_set = TRUE;
        hr = S_OK;
    }
    LeaveCriticalSection(&effect->cs);

    return hr;
}

static HRESULT WINAPI effect_GetInputCurrentType(IMediaObject *iface, DWORD index, DMO_MEDIA_TYPE *type)
{
    FIXME("iface %p, index %lu, type %p, stub!\n", iface, index, type);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_GetOutputCurrentType(IMediaObject *iface, DWORD index, DMO_MEDIA_TYPE *type)
{
    FIXME("iface %p, index %lu, type %p, stub!\n", iface, index, type);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_GetInputSizeInfo(IMediaObject *iface, DWORD index,
        DWORD *size, DWORD *lookahead, DWORD *alignment)
{
    FIXME("iface %p, index %lu, size %p, lookahead %p, alignment %p, stub!\n", iface, index, size, lookahead, alignment);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_GetOutputSizeInfo(IMediaObject *iface, DWORD index, DWORD *size, DWORD *alignment)
{
    FIXME("iface %p, index %lu, size %p, alignment %p, stub!\n", iface, index, size, alignment);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_GetInputMaxLatency(IMediaObject *iface, DWORD index, REFERENCE_TIME *latency)
{
    FIXME("iface %p, index %lu, latency %p, stub!\n", iface, index, latency);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_SetInputMaxLatency(IMediaObject *iface, DWORD index, REFERENCE_TIME latency)
{
    FIXME("iface %p, index %lu, latency %s, stub!\n", iface, index, wine_dbgstr_longlong(latency));
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_Flush(IMediaObject *iface)
{
    struct effect *effect = impl_from_IMediaObject(iface);

    EnterCriticalSection(&effect->cs);
    reset_effect(effect);
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI effect_Discontinuity(IMediaObject *iface, DWORD index)
{
    if (index) return DMO_E_INVALIDSTREAMINDEX;
    return effect_Flush(iface);
}

static HRESULT WINAPI effect_AllocateStreamingResources(IMediaObject *iface)
{
    /* Delay storage belongs to the negotiated format. */
    return S_OK;
}

static HRESULT WINAPI effect_FreeStreamingResources(IMediaObject *iface)
{
    return effect_Flush(iface);
}

static HRESULT WINAPI effect_GetInputStatus(IMediaObject *iface, DWORD index, DWORD *flags)
{
    struct effect *effect = impl_from_IMediaObject(iface);

    if (index) return DMO_E_INVALIDSTREAMINDEX;
    if (!flags) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *flags = effect->output_set && !effect->pending.pBuffer ? DMO_INPUT_STATUSF_ACCEPT_DATA : 0;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI effect_ProcessInput(IMediaObject *iface, DWORD index,
    IMediaBuffer *buffer, DWORD flags, REFERENCE_TIME timestamp, REFERENCE_TIME timelength)
{
    struct effect *effect = impl_from_IMediaObject(iface);
    DWORD size;
    HRESULT hr;

    if (index) return DMO_E_INVALIDSTREAMINDEX;
    if (!buffer) return E_POINTER;
    if (flags & ~(DMO_INPUT_DATA_BUFFERF_SYNCPOINT | DMO_INPUT_DATA_BUFFERF_TIME |
            DMO_INPUT_DATA_BUFFERF_TIMELENGTH)) return E_INVALIDARG;
    if (FAILED(hr = IMediaBuffer_GetBufferAndLength(buffer, NULL, &size))) return hr;

    EnterCriticalSection(&effect->cs);
    if (!effect->output_set)
        hr = DMO_E_TYPE_NOT_SET;
    else if (effect->ops->kind == EFFECT_I3DL2)
        hr = E_NOTIMPL;
    else if (effect->pending.pBuffer)
        hr = DMO_E_NOTACCEPTING;
    else if (size % effect->format.nBlockAlign)
        hr = E_INVALIDARG;
    else
    {
        IMediaBuffer_AddRef(buffer);
        effect->pending = (DMO_OUTPUT_DATA_BUFFER){buffer, flags, timestamp, timelength};
        hr = S_OK;
    }
    LeaveCriticalSection(&effect->cs);
    return hr;
}

static HRESULT WINAPI effect_ProcessOutput(IMediaObject *iface, DWORD flags,
        DWORD count, DMO_OUTPUT_DATA_BUFFER *buffers, DWORD *status)
{
    struct effect *effect = impl_from_IMediaObject(iface);
    IMediaBuffer *input, *output;
    DWORD size, capacity, input_capacity;
    BYTE *src, *dst;
    HRESULT hr;

    if (count != 1 || flags & ~DMO_PROCESS_OUTPUT_DISCARD_WHEN_NO_BUFFER) return E_INVALIDARG;
    if (!buffers || !status) return E_POINTER;
    *status = buffers->dwStatus = 0;
    output = buffers->pBuffer;
    EnterCriticalSection(&effect->cs);
    if (!effect->output_set)
        hr = DMO_E_TYPE_NOT_SET;
    else if (!(input = effect->pending.pBuffer))
        hr = S_FALSE;
    else if (!output && (flags & DMO_PROCESS_OUTPUT_DISCARD_WHEN_NO_BUFFER))
    {
        effect->pending.pBuffer = NULL;
        IMediaBuffer_Release(input);
        hr = S_OK;
    }
    else if (!output)
        hr = E_POINTER;
    else if (SUCCEEDED(hr = IMediaBuffer_GetBufferAndLength(input, &src, &size))
            && SUCCEEDED(hr = IMediaBuffer_GetMaxLength(input, &input_capacity))
            && SUCCEEDED(hr = IMediaBuffer_GetMaxLength(output, &capacity))
            && SUCCEEDED(hr = IMediaBuffer_GetBufferAndLength(output, &dst, NULL)))
    {
        if (size > input_capacity || size > capacity || size % effect->format.nBlockAlign)
            hr = E_INVALIDARG;
        else if (size && (!src || !dst))
            hr = E_POINTER;
        else if (SUCCEEDED(hr = IMediaBuffer_SetLength(output, size)))
        {
            if (size) memmove(dst, src, size);
            process_samples(effect, dst, size, FALSE);
            buffers->dwStatus = effect->pending.dwStatus;
            buffers->rtTimestamp = effect->pending.rtTimestamp;
            buffers->rtTimelength = effect->pending.rtTimelength;
            effect->pending.pBuffer = NULL;
            IMediaBuffer_Release(input);
        }
    }
    LeaveCriticalSection(&effect->cs);
    return hr;
}

static HRESULT WINAPI effect_Lock(IMediaObject *iface, LONG lock)
{
    struct effect *effect = impl_from_IMediaObject(iface);

    if (lock) EnterCriticalSection(&effect->cs);
    else LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const IMediaObjectVtbl effect_vtbl =
{
    effect_QueryInterface,
    effect_AddRef,
    effect_Release,
    effect_GetStreamCount,
    effect_GetInputStreamInfo,
    effect_GetOutputStreamInfo,
    effect_GetInputType,
    effect_GetOutputType,
    effect_SetInputType,
    effect_SetOutputType,
    effect_GetInputCurrentType,
    effect_GetOutputCurrentType,
    effect_GetInputSizeInfo,
    effect_GetOutputSizeInfo,
    effect_GetInputMaxLatency,
    effect_SetInputMaxLatency,
    effect_Flush,
    effect_Discontinuity,
    effect_AllocateStreamingResources,
    effect_FreeStreamingResources,
    effect_GetInputStatus,
    effect_ProcessInput,
    effect_ProcessOutput,
    effect_Lock,
};

static struct effect *impl_from_IMediaObjectInPlace(IMediaObjectInPlace *iface)
{
    return CONTAINING_RECORD(iface, struct effect, IMediaObjectInPlace_iface);
}

static HRESULT WINAPI effect_inplace_QueryInterface(IMediaObjectInPlace *iface, REFIID iid, void **out)
{
    struct effect *effect = impl_from_IMediaObjectInPlace(iface);
    return IUnknown_QueryInterface(effect->outer_unk, iid, out);
}

static ULONG WINAPI effect_inplace_AddRef(IMediaObjectInPlace *iface)
{
    struct effect *effect = impl_from_IMediaObjectInPlace(iface);
    return IUnknown_AddRef(effect->outer_unk);
}

static ULONG WINAPI effect_inplace_Release(IMediaObjectInPlace *iface)
{
    struct effect *effect = impl_from_IMediaObjectInPlace(iface);
    return IUnknown_Release(effect->outer_unk);
}

static HRESULT WINAPI effect_inplace_Process(IMediaObjectInPlace *iface, ULONG size,
        BYTE *data, REFERENCE_TIME start, DWORD flags)
{
    struct effect *effect = impl_from_IMediaObjectInPlace(iface);
    HRESULT hr = S_OK;

    if (size && !data) return E_POINTER;
    if (flags & ~DMO_INPLACE_ZERO) return E_INVALIDARG;
    EnterCriticalSection(&effect->cs);
    if (!effect->output_set)
        hr = DMO_E_TYPE_NOT_SET;
    else if (size % effect->format.nBlockAlign)
        hr = E_INVALIDARG;
    else if (effect->ops->kind == EFFECT_I3DL2)
        hr = E_NOTIMPL;
    else
        process_samples(effect, data, size, flags & DMO_INPLACE_ZERO);
    LeaveCriticalSection(&effect->cs);
    return hr;
}

static HRESULT WINAPI effect_inplace_Clone(IMediaObjectInPlace *iface, IMediaObjectInPlace **out)
{
    FIXME("iface %p, out %p, stub!\n", iface, out);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_inplace_GetLatency(IMediaObjectInPlace *iface, REFERENCE_TIME *latency)
{
    FIXME("iface %p, latency %p, stub!\n", iface, latency);
    return E_NOTIMPL;
}

static const IMediaObjectInPlaceVtbl effect_inplace_vtbl =
{
    effect_inplace_QueryInterface,
    effect_inplace_AddRef,
    effect_inplace_Release,
    effect_inplace_Process,
    effect_inplace_Clone,
    effect_inplace_GetLatency,
};

static struct effect *impl_from_IMediaParams(IMediaParams *iface)
{
    return CONTAINING_RECORD(iface, struct effect, IMediaParams_iface);
}

static HRESULT WINAPI effect_media_params_QueryInterface(IMediaParams *iface, REFIID iid, void **out)
{
    struct effect *effect = impl_from_IMediaParams(iface);
    return IUnknown_QueryInterface(effect->outer_unk, iid, out);
}

static ULONG WINAPI effect_media_params_AddRef(IMediaParams *iface)
{
    struct effect *effect = impl_from_IMediaParams(iface);
    return IUnknown_AddRef(effect->outer_unk);
}

static ULONG WINAPI effect_media_params_Release(IMediaParams *iface)
{
    struct effect *effect = impl_from_IMediaParams(iface);
    return IUnknown_Release(effect->outer_unk);
}

static HRESULT WINAPI effect_media_params_GetParam(IMediaParams *iface, DWORD index, MP_DATA *data)
{
    FIXME("iface %p, index %lu, data %p, stub!\n", iface, index, data);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_params_SetParam(IMediaParams *iface, DWORD index, MP_DATA data)
{
    FIXME("iface %p, index %lu, data %f, stub!\n", iface, index, data);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_params_AddEnvelope(IMediaParams *iface, DWORD index, DWORD count,
                                                      MP_ENVELOPE_SEGMENT *segments)
{
    FIXME("iface %p, index %lu, count %lu, segments %p, stub!\n", iface, index, count, segments);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_params_FlushEnvelope(IMediaParams *iface, DWORD index,
                                                        REFERENCE_TIME start, REFERENCE_TIME end)
{
    FIXME("iface %p, index %lu, start %s, end %s, stub!\n", iface, index,
          wine_dbgstr_longlong(start), wine_dbgstr_longlong(end));
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_params_SetTimeFormat(IMediaParams *iface, GUID guid,
                                                        MP_TIMEDATA time_data)
{
    FIXME("iface %p, guid %s, time_data %lx, stub!\n", iface, wine_dbgstr_guid(&guid), time_data);
    return E_NOTIMPL;
}

static const IMediaParamsVtbl effect_media_params_vtbl =
{
    effect_media_params_QueryInterface,
    effect_media_params_AddRef,
    effect_media_params_Release,
    effect_media_params_GetParam,
    effect_media_params_SetParam,
    effect_media_params_AddEnvelope,
    effect_media_params_FlushEnvelope,
    effect_media_params_SetTimeFormat,
};

static struct effect *impl_from_IMediaParamInfo(IMediaParamInfo *iface)
{
    return CONTAINING_RECORD(iface, struct effect, IMediaParamInfo_iface);
}

static HRESULT WINAPI effect_media_param_info_QueryInterface(IMediaParamInfo *iface, REFIID iid, void **out)
{
    struct effect *effect = impl_from_IMediaParamInfo(iface);
    return IUnknown_QueryInterface(effect->outer_unk, iid, out);
}

static ULONG WINAPI effect_media_param_info_AddRef(IMediaParamInfo *iface)
{
    struct effect *effect = impl_from_IMediaParamInfo(iface);
    return IUnknown_AddRef(effect->outer_unk);
}

static ULONG WINAPI effect_media_param_info_Release(IMediaParamInfo *iface)
{
    struct effect *effect = impl_from_IMediaParamInfo(iface);
    return IUnknown_Release(effect->outer_unk);
}

static HRESULT WINAPI effect_media_param_info_GetParamCount(IMediaParamInfo *iface, DWORD *count)
{
    FIXME("iface %p, count %p, stub!\n", iface, count);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_param_info_GetParamInfo(IMediaParamInfo *iface, DWORD index, MP_PARAMINFO *info)
{
    FIXME("iface %p, index %lu, info %p, stub!\n", iface, index, info);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_param_info_GetParamText(IMediaParamInfo *iface, DWORD index, WCHAR **text)
{
    FIXME("iface %p, index %lu, text %p, stub!\n", iface, index, text);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_param_info_GetNumTimeFormats(IMediaParamInfo *iface, DWORD *count)
{
    FIXME("iface %p, count %p, stub!\n", iface, count);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_param_info_GetSupportedTimeFormat(IMediaParamInfo *iface, DWORD index, GUID *guid)
{
    FIXME("iface %p, index %lu, guid %p, stub!\n", iface, index, guid);
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_media_param_info_GetCurrentTimeFormat(IMediaParamInfo *iface, GUID *guid, MP_TIMEDATA *time_data)
{
    FIXME("iface %p, guid %p, time_data %p, stub!\n", iface, guid, time_data);
    return E_NOTIMPL;
}

static const IMediaParamInfoVtbl effect_media_param_info_vtbl =
{
    effect_media_param_info_QueryInterface,
    effect_media_param_info_AddRef,
    effect_media_param_info_Release,
    effect_media_param_info_GetParamCount,
    effect_media_param_info_GetParamInfo,
    effect_media_param_info_GetParamText,
    effect_media_param_info_GetNumTimeFormats,
    effect_media_param_info_GetSupportedTimeFormat,
    effect_media_param_info_GetCurrentTimeFormat,
};

static void effect_init(struct effect *effect, IUnknown *outer, const struct effect_ops *ops)
{
    effect->outer_unk = outer ? outer : &effect->IUnknown_inner;
    effect->refcount = 1;
    effect->IUnknown_inner.lpVtbl = &effect_inner_vtbl;
    effect->IMediaObject_iface.lpVtbl = &effect_vtbl;
    effect->IMediaObjectInPlace_iface.lpVtbl = &effect_inplace_vtbl;
    effect->IMediaParams_iface.lpVtbl = &effect_media_params_vtbl;
    effect->IMediaParamInfo_iface.lpVtbl = &effect_media_param_info_vtbl;

    InitializeCriticalSectionEx(&effect->cs, 0, RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO);
    effect->cs.DebugInfo->Spare[0] = (DWORD_PTR)(__FILE__ ": effect.cs");

    effect->ops = ops;
    effect->delay_channels = ops->kind == EFFECT_WAVES_REVERB ? 4 : 2;
}

struct eq
{
    struct effect effect;
    IDirectSoundFXParamEq IDirectSoundFXParamEq_iface;
};

static struct eq *impl_from_IDirectSoundFXParamEq(IDirectSoundFXParamEq *iface)
{
    return CONTAINING_RECORD(iface, struct eq, IDirectSoundFXParamEq_iface);
}

static HRESULT WINAPI eq_params_QueryInterface(IDirectSoundFXParamEq *iface, REFIID iid, void **out)
{
    struct eq *effect = impl_from_IDirectSoundFXParamEq(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI eq_params_AddRef(IDirectSoundFXParamEq *iface)
{
    struct eq *effect = impl_from_IDirectSoundFXParamEq(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI eq_params_Release(IDirectSoundFXParamEq *iface)
{
    struct eq *effect = impl_from_IDirectSoundFXParamEq(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI eq_params_SetAllParameters(IDirectSoundFXParamEq *iface, const DSFXParamEq *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXParamEq(iface)->effect;
    DSFXParamEq value;

    if (!params) return E_POINTER;
    value.fCenter = clamp_param(params->fCenter, DSFXPARAMEQ_CENTER_MIN, DSFXPARAMEQ_CENTER_MAX);
    value.fBandwidth = clamp_param(params->fBandwidth, DSFXPARAMEQ_BANDWIDTH_MIN, DSFXPARAMEQ_BANDWIDTH_MAX);
    value.fGain = clamp_param(params->fGain, DSFXPARAMEQ_GAIN_MIN, DSFXPARAMEQ_GAIN_MAX);

    EnterCriticalSection(&effect->cs);
    effect->params.eq = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI eq_params_GetAllParameters(IDirectSoundFXParamEq *iface, DSFXParamEq *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXParamEq(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.eq;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const IDirectSoundFXParamEqVtbl eq_params_vtbl =
{
    eq_params_QueryInterface,
    eq_params_AddRef,
    eq_params_Release,
    eq_params_SetAllParameters,
    eq_params_GetAllParameters,
};

static struct eq *impl_eq_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct eq, effect);
}

static void *eq_query_interface(struct effect *iface, REFIID iid)
{
    struct eq *effect = impl_eq_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXParamEq))
        return &effect->IDirectSoundFXParamEq_iface;
    return NULL;
}

static void eq_destroy(struct effect *iface)
{
    struct eq *effect = impl_eq_from_effect(iface);

    free(effect);
}

static const struct effect_ops eq_ops =
{
    .kind = EFFECT_EQ,
    .destroy = eq_destroy,
    .query_interface = eq_query_interface,
};

static HRESULT eq_create(IUnknown *outer, IUnknown **out)
{
    struct eq *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &eq_ops);
    object->effect.params.eq = (DSFXParamEq){8000, 12, 0};
    object->IDirectSoundFXParamEq_iface.lpVtbl = &eq_params_vtbl;

    TRACE("Created equalizer effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct reverb
{
    struct effect effect;
    IDirectSoundFXI3DL2Reverb IDirectSoundFXI3DL2Reverb_iface;
    DSFXI3DL2Reverb params;
};

static struct reverb *impl_from_IDirectSoundFXI3DL2Reverb(IDirectSoundFXI3DL2Reverb *iface)
{
    return CONTAINING_RECORD(iface, struct reverb, IDirectSoundFXI3DL2Reverb_iface);
}

static HRESULT WINAPI reverb_params_QueryInterface(IDirectSoundFXI3DL2Reverb *iface, REFIID iid, void **out)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI reverb_params_AddRef(IDirectSoundFXI3DL2Reverb *iface)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI reverb_params_Release(IDirectSoundFXI3DL2Reverb *iface)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI reverb_params_SetAllParameters(IDirectSoundFXI3DL2Reverb *iface, const DSFXI3DL2Reverb *params)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);

    TRACE("effect %p, params %p.\n", effect, params);

    EnterCriticalSection(&effect->effect.cs);
    effect->params = *params;
    LeaveCriticalSection(&effect->effect.cs);
    return S_OK;
}

static HRESULT WINAPI reverb_params_GetAllParameters(IDirectSoundFXI3DL2Reverb *iface, DSFXI3DL2Reverb *params)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);

    TRACE("effect %p, params %p.\n", effect, params);

    EnterCriticalSection(&effect->effect.cs);
    *params = effect->params;
    LeaveCriticalSection(&effect->effect.cs);
    return S_OK;
}

static HRESULT WINAPI reverb_params_SetPreset(IDirectSoundFXI3DL2Reverb *iface, DWORD preset)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);

    FIXME("effect %p, preset %lu, stub!\n", effect, preset);

    return E_NOTIMPL;
}

static HRESULT WINAPI reverb_params_GetPreset(IDirectSoundFXI3DL2Reverb *iface, DWORD *preset)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);

    FIXME("effect %p, preset %p, stub!\n", effect, preset);

    return E_NOTIMPL;
}

static HRESULT WINAPI reverb_params_SetQuality(IDirectSoundFXI3DL2Reverb *iface, LONG quality)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);

    FIXME("effect %p, quality %lu, stub!\n", effect, quality);

    return E_NOTIMPL;
}

static HRESULT WINAPI reverb_params_GetQuality(IDirectSoundFXI3DL2Reverb *iface, LONG *quality)
{
    struct reverb *effect = impl_from_IDirectSoundFXI3DL2Reverb(iface);

    FIXME("effect %p, quality %p, stub!\n", effect, quality);

    return E_NOTIMPL;
}

static const IDirectSoundFXI3DL2ReverbVtbl reverb_params_vtbl =
{
    reverb_params_QueryInterface,
    reverb_params_AddRef,
    reverb_params_Release,
    reverb_params_SetAllParameters,
    reverb_params_GetAllParameters,
    reverb_params_SetPreset,
    reverb_params_GetPreset,
    reverb_params_SetQuality,
    reverb_params_GetQuality,
};

static struct reverb *impl_reverb_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct reverb, effect);
}

static void *reverb_query_interface(struct effect *iface, REFIID iid)
{
    struct reverb *effect = impl_reverb_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXI3DL2Reverb))
        return &effect->IDirectSoundFXI3DL2Reverb_iface;
    return NULL;
}

static void reverb_destroy(struct effect *iface)
{
    struct reverb *effect = impl_reverb_from_effect(iface);

    free(effect);
}

static const struct effect_ops reverb_ops =
{
    .destroy = reverb_destroy,
    .query_interface = reverb_query_interface,
};

static HRESULT reverb_create(IUnknown *outer, IUnknown **out)
{
    struct reverb *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &reverb_ops);
    object->IDirectSoundFXI3DL2Reverb_iface.lpVtbl = &reverb_params_vtbl;

    object->params.lRoom                = DSFX_I3DL2REVERB_ROOM_DEFAULT;
    object->params.lRoomHF              = DSFX_I3DL2REVERB_ROOMHF_DEFAULT;
    object->params.flRoomRolloffFactor  = DSFX_I3DL2REVERB_ROOMROLLOFFFACTOR_DEFAULT;
    object->params.flDecayTime          = DSFX_I3DL2REVERB_DECAYTIME_DEFAULT;
    object->params.flDecayHFRatio       = DSFX_I3DL2REVERB_DECAYHFRATIO_DEFAULT;
    object->params.lReflections         = DSFX_I3DL2REVERB_REFLECTIONS_DEFAULT;
    object->params.flReflectionsDelay   = DSFX_I3DL2REVERB_REFLECTIONSDELAY_DEFAULT;
    object->params.lReverb              = DSFX_I3DL2REVERB_REVERB_DEFAULT;
    object->params.flReverbDelay        = DSFX_I3DL2REVERB_REVERBDELAY_DEFAULT;
    object->params.flDiffusion          = DSFX_I3DL2REVERB_DIFFUSION_DEFAULT;
    object->params.flDensity            = DSFX_I3DL2REVERB_DENSITY_DEFAULT;
    object->params.flHFReference        = DSFX_I3DL2REVERB_HFREFERENCE_DEFAULT;

    TRACE("Created I3DL2 reverb effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct waves_reverb
{
    struct effect effect;
    IDirectSoundFXWavesReverb IDirectSoundFXWavesReverb_iface;
};

static struct waves_reverb *impl_from_IDirectSoundFXWavesReverb(IDirectSoundFXWavesReverb *iface)
{
    return CONTAINING_RECORD(iface, struct waves_reverb, IDirectSoundFXWavesReverb_iface);
}

static HRESULT WINAPI waves_reverb_params_QueryInterface(IDirectSoundFXWavesReverb *iface, REFIID iid, void **out)
{
    struct waves_reverb *effect = impl_from_IDirectSoundFXWavesReverb(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI waves_reverb_params_AddRef(IDirectSoundFXWavesReverb *iface)
{
    struct waves_reverb *effect = impl_from_IDirectSoundFXWavesReverb(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI waves_reverb_params_Release(IDirectSoundFXWavesReverb *iface)
{
    struct waves_reverb *effect = impl_from_IDirectSoundFXWavesReverb(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI waves_reverb_params_SetAllParameters(IDirectSoundFXWavesReverb *iface, const DSFXWavesReverb *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXWavesReverb(iface)->effect;
    DSFXWavesReverb value;

    if (!params) return E_POINTER;
    value.fInGain = clamp_param(params->fInGain, DSFX_WAVESREVERB_INGAIN_MIN, DSFX_WAVESREVERB_INGAIN_MAX);
    value.fReverbMix = clamp_param(params->fReverbMix,
            DSFX_WAVESREVERB_REVERBMIX_MIN, DSFX_WAVESREVERB_REVERBMIX_MAX);
    value.fReverbTime = clamp_param(params->fReverbTime,
            DSFX_WAVESREVERB_REVERBTIME_MIN, DSFX_WAVESREVERB_REVERBTIME_MAX);
    value.fHighFreqRTRatio = clamp_param(params->fHighFreqRTRatio,
            DSFX_WAVESREVERB_HIGHFREQRTRATIO_MIN, DSFX_WAVESREVERB_HIGHFREQRTRATIO_MAX);

    EnterCriticalSection(&effect->cs);
    effect->params.waves_reverb = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI waves_reverb_params_GetAllParameters(IDirectSoundFXWavesReverb *iface, DSFXWavesReverb *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXWavesReverb(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.waves_reverb;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const IDirectSoundFXWavesReverbVtbl waves_reverb_params_vtbl =
{
    waves_reverb_params_QueryInterface,
    waves_reverb_params_AddRef,
    waves_reverb_params_Release,
    waves_reverb_params_SetAllParameters,
    waves_reverb_params_GetAllParameters,
};

static struct waves_reverb *impl_waves_reverb_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct waves_reverb, effect);
}

static void *waves_reverb_query_interface(struct effect *iface, REFIID iid)
{
    struct waves_reverb *effect = impl_waves_reverb_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXWavesReverb))
        return &effect->IDirectSoundFXWavesReverb_iface;
    return NULL;
}

static void waves_reverb_destroy(struct effect *iface)
{
    struct waves_reverb *effect = impl_waves_reverb_from_effect(iface);

    free(effect);
}

static const struct effect_ops waves_reverb_ops =
{
    .kind = EFFECT_WAVES_REVERB,
    .delay_ms = 46,
    .destroy = waves_reverb_destroy,
    .query_interface = waves_reverb_query_interface,
};

static HRESULT waves_reverb_create(IUnknown *outer, IUnknown **out)
{
    struct waves_reverb *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &waves_reverb_ops);
    object->effect.params.waves_reverb = (DSFXWavesReverb){0, 0, 1000, 0.001f};
    object->IDirectSoundFXWavesReverb_iface.lpVtbl = &waves_reverb_params_vtbl;

    TRACE("Created waves reverb effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct dmo_echofx
{
    struct effect effect;
    IDirectSoundFXEcho  IDirectSoundFXEcho_iface;
};

static inline struct dmo_echofx *impl_from_IDirectSoundFXEcho(IDirectSoundFXEcho *iface)
{
    return CONTAINING_RECORD(iface, struct dmo_echofx, IDirectSoundFXEcho_iface);
}

static HRESULT WINAPI echofx_QueryInterface(IDirectSoundFXEcho *iface, REFIID iid, void **out)
{
    struct dmo_echofx *effect = impl_from_IDirectSoundFXEcho(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI echofx_AddRef(IDirectSoundFXEcho *iface)
{
    struct dmo_echofx *effect = impl_from_IDirectSoundFXEcho(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI echofx_Release(IDirectSoundFXEcho *iface)
{
    struct dmo_echofx *effect = impl_from_IDirectSoundFXEcho(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI echofx_SetAllParameters(IDirectSoundFXEcho *iface, const DSFXEcho *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXEcho(iface)->effect;
    DSFXEcho value;

    if (!params) return E_POINTER;
    value.fWetDryMix = clamp_param(params->fWetDryMix, DSFXECHO_WETDRYMIX_MIN, DSFXECHO_WETDRYMIX_MAX);
    value.fFeedback = clamp_param(params->fFeedback, DSFXECHO_FEEDBACK_MIN, DSFXECHO_FEEDBACK_MAX);
    value.fLeftDelay = clamp_param(params->fLeftDelay, DSFXECHO_LEFTDELAY_MIN, DSFXECHO_LEFTDELAY_MAX);
    value.fRightDelay = clamp_param(params->fRightDelay, DSFXECHO_RIGHTDELAY_MIN, DSFXECHO_RIGHTDELAY_MAX);
    value.lPanDelay = min(max(params->lPanDelay, DSFXECHO_PANDELAY_MIN), DSFXECHO_PANDELAY_MAX);

    EnterCriticalSection(&effect->cs);
    effect->params.echo = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI echofx_GetAllParameters(IDirectSoundFXEcho *iface, DSFXEcho *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXEcho(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.echo;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const struct IDirectSoundFXEchoVtbl echofx_vtbl =
{
    echofx_QueryInterface,
    echofx_AddRef,
    echofx_Release,
    echofx_SetAllParameters,
    echofx_GetAllParameters
};

static struct dmo_echofx *impl_echo_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct dmo_echofx, effect);
}

static void *echo_query_interface(struct effect *iface, REFIID iid)
{
    struct dmo_echofx *effect = impl_echo_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXEcho))
        return &effect->IDirectSoundFXEcho_iface;
    return NULL;
}

static void echo_destroy(struct effect *iface)
{
    struct dmo_echofx *effect = impl_echo_from_effect(iface);

    free(effect);
}

static const struct effect_ops echo_ops =
{
    .kind = EFFECT_ECHO,
    .delay_ms = 2000,
    .destroy = echo_destroy,
    .query_interface = echo_query_interface,
};

static HRESULT echo_create(IUnknown *outer, IUnknown **out)
{
    struct dmo_echofx *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &echo_ops);
    object->effect.params.echo = (DSFXEcho){50, 50, 500, 500, 0};
    object->IDirectSoundFXEcho_iface.lpVtbl = &echofx_vtbl;

    TRACE("Created echo effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct dmo_compressorfx
{
    struct effect effect;
    IDirectSoundFXCompressor IDirectSoundFXCompressor_iface;
};

static inline struct dmo_compressorfx *impl_from_IDirectSoundFXCompressor(IDirectSoundFXCompressor *iface)
{
    return CONTAINING_RECORD(iface, struct dmo_compressorfx, IDirectSoundFXCompressor_iface);
}

static HRESULT WINAPI compressorfx_QueryInterface(IDirectSoundFXCompressor *iface, REFIID iid, void **out)
{
    struct dmo_compressorfx *effect = impl_from_IDirectSoundFXCompressor(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI compressorfx_AddRef(IDirectSoundFXCompressor *iface)
{
    struct dmo_compressorfx *effect = impl_from_IDirectSoundFXCompressor(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI compressorfx_Release(IDirectSoundFXCompressor *iface)
{
    struct dmo_compressorfx *effect = impl_from_IDirectSoundFXCompressor(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI compressorfx_SetAllParameters(IDirectSoundFXCompressor *iface, const DSFXCompressor *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXCompressor(iface)->effect;
    DSFXCompressor value;

    if (!params) return E_POINTER;
    value.fGain = clamp_param(params->fGain, DSFXCOMPRESSOR_GAIN_MIN, DSFXCOMPRESSOR_GAIN_MAX);
    value.fAttack = clamp_param(params->fAttack, DSFXCOMPRESSOR_ATTACK_MIN, DSFXCOMPRESSOR_ATTACK_MAX);
    value.fRelease = clamp_param(params->fRelease, DSFXCOMPRESSOR_RELEASE_MIN, DSFXCOMPRESSOR_RELEASE_MAX);
    value.fThreshold = clamp_param(params->fThreshold, DSFXCOMPRESSOR_THRESHOLD_MIN, DSFXCOMPRESSOR_THRESHOLD_MAX);
    value.fRatio = clamp_param(params->fRatio, DSFXCOMPRESSOR_RATIO_MIN, DSFXCOMPRESSOR_RATIO_MAX);
    value.fPredelay = clamp_param(params->fPredelay, DSFXCOMPRESSOR_PREDELAY_MIN, DSFXCOMPRESSOR_PREDELAY_MAX);

    EnterCriticalSection(&effect->cs);
    effect->params.compressor = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI compressorfx_GetAllParameters(IDirectSoundFXCompressor *iface, DSFXCompressor *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXCompressor(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.compressor;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const struct IDirectSoundFXCompressorVtbl compressor_vtbl =
{
    compressorfx_QueryInterface,
    compressorfx_AddRef,
    compressorfx_Release,
    compressorfx_SetAllParameters,
    compressorfx_GetAllParameters
};

static struct dmo_compressorfx *impl_compressor_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct dmo_compressorfx, effect);
}

static void *compressor_query_interface(struct effect *iface, REFIID iid)
{
    struct dmo_compressorfx *effect = impl_compressor_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXCompressor))
        return &effect->IDirectSoundFXCompressor_iface;
    return NULL;
}

static void compressor_destroy(struct effect *iface)
{
    struct dmo_compressorfx *effect = impl_compressor_from_effect(iface);

    free(effect);
}

static const struct effect_ops compressor_ops =
{
    .kind = EFFECT_COMPRESSOR,
    .delay_ms = 4,
    .destroy = compressor_destroy,
    .query_interface = compressor_query_interface,
};

static HRESULT compressor_create(IUnknown *outer, IUnknown **out)
{
    struct dmo_compressorfx *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &compressor_ops);
    object->effect.params.compressor = (DSFXCompressor){0, 10, 200, -20, 3, 4};
    object->IDirectSoundFXCompressor_iface.lpVtbl = &compressor_vtbl;

    TRACE("Created compressor effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct dmochorusfx
{
    struct effect effect;
    IDirectSoundFXChorus IDirectSoundFXChorus_iface;
};

static inline struct dmochorusfx *impl_from_IDirectSoundFXChorus(IDirectSoundFXChorus *iface)
{
    return CONTAINING_RECORD(iface, struct dmochorusfx, IDirectSoundFXChorus_iface);
}

static HRESULT WINAPI chorusfx_QueryInterface(IDirectSoundFXChorus *iface, REFIID iid, void **out)
{
    struct dmochorusfx *effect = impl_from_IDirectSoundFXChorus(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI chorusfx_AddRef(IDirectSoundFXChorus *iface)
{
    struct dmochorusfx *effect = impl_from_IDirectSoundFXChorus(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI chorusfx_Release(IDirectSoundFXChorus *iface)
{
    struct dmochorusfx *effect = impl_from_IDirectSoundFXChorus(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI chorusfx_SetAllParameters(IDirectSoundFXChorus *iface, const DSFXChorus *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXChorus(iface)->effect;
    DSFXChorus value;

    if (!params) return E_POINTER;
    value.fWetDryMix = clamp_param(params->fWetDryMix, DSFXCHORUS_WETDRYMIX_MIN, DSFXCHORUS_WETDRYMIX_MAX);
    value.fDepth = clamp_param(params->fDepth, DSFXCHORUS_DEPTH_MIN, DSFXCHORUS_DEPTH_MAX);
    value.fFeedback = clamp_param(params->fFeedback, DSFXCHORUS_FEEDBACK_MIN, DSFXCHORUS_FEEDBACK_MAX);
    value.fFrequency = clamp_param(params->fFrequency, DSFXCHORUS_FREQUENCY_MIN, DSFXCHORUS_FREQUENCY_MAX);
    value.lWaveform = min(max(params->lWaveform, 0), 1);
    value.fDelay = clamp_param(params->fDelay, DSFXCHORUS_DELAY_MIN, DSFXCHORUS_DELAY_MAX);
    value.lPhase = min(max(params->lPhase, DSFXCHORUS_PHASE_MIN), DSFXCHORUS_PHASE_MAX);

    EnterCriticalSection(&effect->cs);
    effect->params.chorus = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI chorusfx_GetAllParameters(IDirectSoundFXChorus *iface, DSFXChorus *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXChorus(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.chorus;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const struct IDirectSoundFXChorusVtbl chorus_vtbl =
{
    chorusfx_QueryInterface,
    chorusfx_AddRef,
    chorusfx_Release,
    chorusfx_SetAllParameters,
    chorusfx_GetAllParameters
};

static struct dmochorusfx *implchorus_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct dmochorusfx, effect);
}

static void *chorus_query_interface(struct effect *iface, REFIID iid)
{
    struct dmochorusfx *effect = implchorus_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXChorus))
        return &effect->IDirectSoundFXChorus_iface;
    return NULL;
}

static void chorus_destroy(struct effect *iface)
{
    struct dmochorusfx *effect = implchorus_from_effect(iface);

    free(effect);
}

static const struct effect_ops chorus_ops =
{
    .kind = EFFECT_CHORUS,
    .delay_ms = 40,
    .destroy = chorus_destroy,
    .query_interface = chorus_query_interface,
};

static HRESULT chorus_create(IUnknown *outer, IUnknown **out)
{
    struct dmochorusfx *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &chorus_ops);
    object->effect.params.chorus = (DSFXChorus){50, 10, 25, 1.1f, DSFXCHORUS_WAVE_SIN, 16, DSFXCHORUS_PHASE_90};
    object->IDirectSoundFXChorus_iface.lpVtbl = &chorus_vtbl;

    TRACE("Created chorus effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct dmo_flangerfx
{
    struct effect effect;
    IDirectSoundFXFlanger IDirectSoundFXFlanger_iface;
};

static inline struct dmo_flangerfx *impl_from_IDirectSoundFXFlanger(IDirectSoundFXFlanger *iface)
{
    return CONTAINING_RECORD(iface, struct dmo_flangerfx, IDirectSoundFXFlanger_iface);
}

static HRESULT WINAPI flangerfx_QueryInterface(IDirectSoundFXFlanger *iface, REFIID iid, void **out)
{
    struct dmo_flangerfx *effect = impl_from_IDirectSoundFXFlanger(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI flangerfx_AddRef(IDirectSoundFXFlanger *iface)
{
    struct dmo_flangerfx *effect = impl_from_IDirectSoundFXFlanger(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI flangerfx_Release(IDirectSoundFXFlanger *iface)
{
    struct dmo_flangerfx *effect = impl_from_IDirectSoundFXFlanger(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI flangerfx_SetAllParameters(IDirectSoundFXFlanger *iface, const DSFXFlanger *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXFlanger(iface)->effect;
    DSFXFlanger value;

    if (!params) return E_POINTER;
    value.fWetDryMix = clamp_param(params->fWetDryMix, DSFXFLANGER_WETDRYMIX_MIN, DSFXFLANGER_WETDRYMIX_MAX);
    value.fDepth = clamp_param(params->fDepth, DSFXFLANGER_DEPTH_MIN, DSFXFLANGER_DEPTH_MAX);
    value.fFeedback = clamp_param(params->fFeedback, DSFXFLANGER_FEEDBACK_MIN, DSFXFLANGER_FEEDBACK_MAX);
    value.fFrequency = clamp_param(params->fFrequency, DSFXFLANGER_FREQUENCY_MIN, DSFXFLANGER_FREQUENCY_MAX);
    value.lWaveform = min(max(params->lWaveform, 0), 1);
    value.fDelay = clamp_param(params->fDelay, DSFXFLANGER_DELAY_MIN, DSFXFLANGER_DELAY_MAX);
    value.lPhase = min(max(params->lPhase, DSFXFLANGER_PHASE_MIN), DSFXFLANGER_PHASE_MAX);

    EnterCriticalSection(&effect->cs);
    effect->params.flanger = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI flangerfx_GetAllParameters(IDirectSoundFXFlanger *iface, DSFXFlanger *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXFlanger(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.flanger;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const struct IDirectSoundFXFlangerVtbl flanger_vtbl =
{
    flangerfx_QueryInterface,
    flangerfx_AddRef,
    flangerfx_Release,
    flangerfx_SetAllParameters,
    flangerfx_GetAllParameters
};

static struct dmo_flangerfx *impl_flanger_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct dmo_flangerfx, effect);
}

static void *flanger_query_interface(struct effect *iface, REFIID iid)
{
    struct dmo_flangerfx *effect = impl_flanger_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXFlanger))
        return &effect->IDirectSoundFXFlanger_iface;
    return NULL;
}

static void flanger_destroy(struct effect *iface)
{
    struct dmo_flangerfx *effect = impl_flanger_from_effect(iface);

    free(effect);
}

static const struct effect_ops flanger_ops =
{
    .kind = EFFECT_FLANGER,
    .delay_ms = 8,
    .destroy = flanger_destroy,
    .query_interface = flanger_query_interface,
};

static HRESULT flanger_create(IUnknown *outer, IUnknown **out)
{
    struct dmo_flangerfx *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &flanger_ops);
    object->effect.params.flanger = (DSFXFlanger){50, 100, -50, 0.25f, DSFXFLANGER_WAVE_SIN, 2, DSFXFLANGER_PHASE_ZERO};
    object->IDirectSoundFXFlanger_iface.lpVtbl = &flanger_vtbl;

    TRACE("Created flanger effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct distortion
{
    struct effect effect;
    IDirectSoundFXDistortion IDirectSoundFXDistortion_iface;
};

static inline struct distortion *impl_from_IDirectSoundFXDistortion(IDirectSoundFXDistortion *iface)
{
    return CONTAINING_RECORD(iface, struct distortion, IDirectSoundFXDistortion_iface);
}

static HRESULT WINAPI distortion_QueryInterface(IDirectSoundFXDistortion *iface, REFIID iid, void **out)
{
    struct distortion *effect = impl_from_IDirectSoundFXDistortion(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI distortion_AddRef(IDirectSoundFXDistortion *iface)
{
    struct distortion *effect = impl_from_IDirectSoundFXDistortion(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI distortion_Release(IDirectSoundFXDistortion *iface)
{
    struct distortion *effect = impl_from_IDirectSoundFXDistortion(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI distortion_SetAllParameters(IDirectSoundFXDistortion *iface, const DSFXDistortion *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXDistortion(iface)->effect;
    DSFXDistortion value;

    if (!params) return E_POINTER;
    value.fGain = clamp_param(params->fGain, DSFXDISTORTION_GAIN_MIN, DSFXDISTORTION_GAIN_MAX);
    value.fEdge = clamp_param(params->fEdge, DSFXDISTORTION_EDGE_MIN, DSFXDISTORTION_EDGE_MAX);
    value.fPostEQCenterFrequency = clamp_param(params->fPostEQCenterFrequency,
            DSFXDISTORTION_POSTEQCENTERFREQUENCY_MIN, DSFXDISTORTION_POSTEQCENTERFREQUENCY_MAX);
    value.fPostEQBandwidth = clamp_param(params->fPostEQBandwidth,
            DSFXDISTORTION_POSTEQBANDWIDTH_MIN, DSFXDISTORTION_POSTEQBANDWIDTH_MAX);
    value.fPreLowpassCutoff = clamp_param(params->fPreLowpassCutoff,
            DSFXDISTORTION_PRELOWPASSCUTOFF_MIN, DSFXDISTORTION_PRELOWPASSCUTOFF_MAX);

    EnterCriticalSection(&effect->cs);
    effect->params.distortion = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI distortion_GetAllParameters(IDirectSoundFXDistortion *iface, DSFXDistortion *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXDistortion(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.distortion;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const struct IDirectSoundFXDistortionVtbl distortion_vtbl =
{
    distortion_QueryInterface,
    distortion_AddRef,
    distortion_Release,
    distortion_SetAllParameters,
    distortion_GetAllParameters
};

static struct distortion *impl_distortion_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct distortion, effect);
}

static void *distortion_query_interface(struct effect *iface, REFIID iid)
{
    struct distortion *effect = impl_distortion_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXDistortion))
        return &effect->IDirectSoundFXDistortion_iface;
    return NULL;
}

static void distortion_destroy(struct effect *iface)
{
    struct distortion *effect = impl_distortion_from_effect(iface);

    free(effect);
}

static const struct effect_ops distortion_ops =
{
    .kind = EFFECT_DISTORTION,
    .destroy = distortion_destroy,
    .query_interface = distortion_query_interface,
};

static HRESULT distortion_create(IUnknown *outer, IUnknown **out)
{
    struct distortion *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &distortion_ops);
    object->effect.params.distortion = (DSFXDistortion){-18, 15, 2400, 2400, 8000};
    object->IDirectSoundFXDistortion_iface.lpVtbl = &distortion_vtbl;

    TRACE("Created distortion effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct gargle
{
    struct effect effect;
    IDirectSoundFXGargle IDirectSoundFXGargle_iface;
};

static inline struct gargle *impl_from_IDirectSoundFXGargle(IDirectSoundFXGargle *iface)
{
    return CONTAINING_RECORD(iface, struct gargle, IDirectSoundFXGargle_iface);
}

static HRESULT WINAPI gargle_QueryInterface(IDirectSoundFXGargle *iface, REFIID iid, void **out)
{
    struct gargle *effect = impl_from_IDirectSoundFXGargle(iface);
    return IUnknown_QueryInterface(effect->effect.outer_unk, iid, out);
}

static ULONG WINAPI gargle_AddRef(IDirectSoundFXGargle *iface)
{
    struct gargle *effect = impl_from_IDirectSoundFXGargle(iface);
    return IUnknown_AddRef(effect->effect.outer_unk);
}

static ULONG WINAPI gargle_Release(IDirectSoundFXGargle *iface)
{
    struct gargle *effect = impl_from_IDirectSoundFXGargle(iface);
    return IUnknown_Release(effect->effect.outer_unk);
}

static HRESULT WINAPI gargle_SetAllParameters(IDirectSoundFXGargle *iface, const DSFXGargle *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXGargle(iface)->effect;
    DSFXGargle value;

    if (!params) return E_POINTER;
    value.dwRateHz = min(max(params->dwRateHz, DSFXGARGLE_RATEHZ_MIN), DSFXGARGLE_RATEHZ_MAX);
    value.dwWaveShape = min(params->dwWaveShape, 1);

    EnterCriticalSection(&effect->cs);
    effect->params.gargle = value;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static HRESULT WINAPI gargle_GetAllParameters(IDirectSoundFXGargle *iface, DSFXGargle *params)
{
    struct effect *effect = &impl_from_IDirectSoundFXGargle(iface)->effect;

    if (!params) return E_POINTER;
    EnterCriticalSection(&effect->cs);
    *params = effect->params.gargle;
    LeaveCriticalSection(&effect->cs);
    return S_OK;
}

static const struct IDirectSoundFXGargleVtbl gargle_vtbl =
{
    gargle_QueryInterface,
    gargle_AddRef,
    gargle_Release,
    gargle_SetAllParameters,
    gargle_GetAllParameters
};

static struct gargle *impl_gargle_from_effect(struct effect *iface)
{
    return CONTAINING_RECORD(iface, struct gargle, effect);
}

static void *gargle_query_interface(struct effect *iface, REFIID iid)
{
    struct gargle *effect = impl_gargle_from_effect(iface);

    if (IsEqualGUID(iid, &IID_IDirectSoundFXGargle))
        return &effect->IDirectSoundFXGargle_iface;
    return NULL;
}

static void gargle_destroy(struct effect *iface)
{
    struct gargle *effect = impl_gargle_from_effect(iface);

    free(effect);
}

static const struct effect_ops gargle_ops =
{
    .kind = EFFECT_GARGLE,
    .destroy = gargle_destroy,
    .query_interface = gargle_query_interface,
};

static HRESULT gargle_create(IUnknown *outer, IUnknown **out)
{
    struct gargle *object;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    effect_init(&object->effect, outer, &gargle_ops);
    object->effect.params.gargle = (DSFXGargle){20, DSFXGARGLE_WAVE_TRIANGLE};
    object->IDirectSoundFXGargle_iface.lpVtbl = &gargle_vtbl;

    TRACE("Created gargle effect %p.\n", object);
    *out = &object->effect.IUnknown_inner;
    return S_OK;
}

struct class_factory
{
    IClassFactory IClassFactory_iface;
    HRESULT (*create_instance)(IUnknown *outer, IUnknown **out);
};

static struct class_factory *impl_from_IClassFactory(IClassFactory *iface)
{
    return CONTAINING_RECORD(iface, struct class_factory, IClassFactory_iface);
}

static HRESULT WINAPI class_factory_QueryInterface(IClassFactory *iface, REFIID iid, void **out)
{
    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IClassFactory))
    {
        IClassFactory_AddRef(iface);
        *out = iface;
        return S_OK;
    }

    *out = NULL;
    WARN("%s not implemented, returning E_NOINTERFACE\n", debugstr_guid(iid));
    return E_NOINTERFACE;
}

static ULONG WINAPI class_factory_AddRef(IClassFactory *iface)
{
    return 2;
}

static ULONG WINAPI class_factory_Release(IClassFactory *iface)
{
    return 1;
}

static HRESULT WINAPI class_factory_CreateInstance(IClassFactory *iface,
        IUnknown *outer, REFIID iid, void **out)
{
    struct class_factory *factory = impl_from_IClassFactory(iface);
    IUnknown *unk;
    HRESULT hr;

    TRACE("iface %p, outer %p, iid %s, out %p.\n", iface, outer, debugstr_guid(iid), out);

    *out = NULL;

    if (outer && !IsEqualGUID(iid, &IID_IUnknown))
        return E_NOINTERFACE;

    if (SUCCEEDED(hr = factory->create_instance(outer, &unk)))
    {
        hr = IUnknown_QueryInterface(unk, iid, out);
        IUnknown_Release(unk);
    }
    return hr;
}

static HRESULT WINAPI class_factory_LockServer(IClassFactory *iface, BOOL lock)
{
    FIXME("lock %d, stub!\n", lock);
    return S_OK;
}

static const IClassFactoryVtbl class_factory_vtbl =
{
    class_factory_QueryInterface,
    class_factory_AddRef,
    class_factory_Release,
    class_factory_CreateInstance,
    class_factory_LockServer,
};

static struct
{
    const GUID *clsid;
    struct class_factory factory;
}
class_factories[] =
{
    {&GUID_DSFX_STANDARD_I3DL2REVERB,   {{&class_factory_vtbl}, reverb_create}},
    {&GUID_DSFX_STANDARD_PARAMEQ,       {{&class_factory_vtbl}, eq_create}},
    {&GUID_DSFX_WAVES_REVERB,           {{&class_factory_vtbl}, waves_reverb_create}},
    {&GUID_DSFX_STANDARD_ECHO,          {{&class_factory_vtbl}, echo_create}},
    {&GUID_DSFX_STANDARD_COMPRESSOR,    {{&class_factory_vtbl}, compressor_create}},
    {&GUID_DSFX_STANDARD_CHORUS,        {{&class_factory_vtbl}, chorus_create}},
    {&GUID_DSFX_STANDARD_FLANGER,       {{&class_factory_vtbl}, flanger_create}},
    {&GUID_DSFX_STANDARD_DISTORTION,    {{&class_factory_vtbl}, distortion_create}},
    {&GUID_DSFX_STANDARD_GARGLE,        {{&class_factory_vtbl}, gargle_create}},
};

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void **out)
{
    unsigned int i;

    TRACE("clsid %s, iid %s, out %p.\n", debugstr_guid(clsid), debugstr_guid(iid), out);

    for (i = 0; i < ARRAY_SIZE(class_factories); ++i)
    {
        if (IsEqualGUID(clsid, class_factories[i].clsid))
            return IClassFactory_QueryInterface(&class_factories[i].factory.IClassFactory_iface, iid, out);
    }

    FIXME("%s not available, returning CLASS_E_CLASSNOTAVAILABLE.\n", debugstr_guid(clsid));
    return CLASS_E_CLASSNOTAVAILABLE;
}
