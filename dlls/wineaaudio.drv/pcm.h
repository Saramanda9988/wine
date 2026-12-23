/* PCM conversion for the Android AAudio render callback.
 *
 * Copyright 2026 Umeshu Contributors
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

#ifndef __WINE_AAUDIO_PCM_H
#define __WINE_AAUDIO_PCM_H

#include <stdint.h>
#include <string.h>

enum pcm_format { PCM_U8, PCM_S16, PCM_S24, PCM_S32, PCM_F32 };

/* Both the Windows client and Android use little-endian PCM. */
static inline void copy_pcm(void *dst, const uint8_t *src, size_t samples, enum pcm_format format)
{
    size_t i;

    switch (format)
    {
    case PCM_U8:
        for (i = 0; i < samples; ++i) ((int16_t *)dst)[i] = ((int)src[i] - 128) * 256;
        break;
    case PCM_S16:
        memcpy(dst, src, samples * sizeof(int16_t));
        break;
    case PCM_S24:
        for (i = 0; i < samples; ++i, src += 3)
        {
            int32_t sample = src[0] + (src[1] << 8) + (int8_t)src[2] * 65536;
            ((float *)dst)[i] = sample * 0x1p-23f;
        }
        break;
    case PCM_S32:
        for (i = 0; i < samples; ++i, src += 4)
        {
            int32_t sample;
            memcpy(&sample, src, sizeof(sample));
            ((float *)dst)[i] = sample * 0x1p-31f;
        }
        break;
    case PCM_F32:
        memcpy(dst, src, samples * sizeof(float));
        break;
    }
}

/* Accumulate mono or stereo client PCM into an interleaved stereo float32 mix buffer. */
static inline void mix_pcm_stereo_f32(float *dst, const uint8_t *src, size_t frames,
                                      unsigned int channels, enum pcm_format format,
                                      float gain_l, float gain_r)
{
    size_t i;

    if (gain_l == 0.0f && gain_r == 0.0f) return;

    if (channels == 1)
    {
        switch (format)
        {
        case PCM_U8:
        {
            float sl = 0x1p-7f * gain_l, sr = 0x1p-7f * gain_r;
            for (i = 0; i < frames; ++i)
            {
                float s = (float)((int)src[i] - 128);
                dst[i * 2] += s * sl;
                dst[i * 2 + 1] += s * sr;
            }
            break;
        }
        case PCM_S16:
        {
            const int16_t *p = (const int16_t *)src;
            float sl = 0x1p-15f * gain_l, sr = 0x1p-15f * gain_r;
            for (i = 0; i < frames; ++i)
            {
                float s = (float)p[i];
                dst[i * 2] += s * sl;
                dst[i * 2 + 1] += s * sr;
            }
            break;
        }
        case PCM_S24:
        {
            float sl = 0x1p-23f * gain_l, sr = 0x1p-23f * gain_r;
            for (i = 0; i < frames; ++i, src += 3)
            {
                int32_t v = src[0] + (src[1] << 8) + (int8_t)src[2] * 65536;
                float s = (float)v;
                dst[i * 2] += s * sl;
                dst[i * 2 + 1] += s * sr;
            }
            break;
        }
        case PCM_S32:
        {
            float sl = 0x1p-31f * gain_l, sr = 0x1p-31f * gain_r;
            for (i = 0; i < frames; ++i, src += 4)
            {
                int32_t v;
                memcpy(&v, src, sizeof(v));
                float s = (float)v;
                dst[i * 2] += s * sl;
                dst[i * 2 + 1] += s * sr;
            }
            break;
        }
        case PCM_F32:
            for (i = 0; i < frames; ++i, src += 4)
            {
                float s;
                memcpy(&s, src, sizeof(s));
                dst[i * 2] += s * gain_l;
                dst[i * 2 + 1] += s * gain_r;
            }
            break;
        }
    }
    else
    {
        switch (format)
        {
        case PCM_U8:
        {
            float sl = 0x1p-7f * gain_l, sr = 0x1p-7f * gain_r;
            for (i = 0; i < frames; ++i)
            {
                dst[i * 2] += (float)((int)src[i * 2] - 128) * sl;
                dst[i * 2 + 1] += (float)((int)src[i * 2 + 1] - 128) * sr;
            }
            break;
        }
        case PCM_S16:
        {
            const int16_t *p = (const int16_t *)src;
            float sl = 0x1p-15f * gain_l, sr = 0x1p-15f * gain_r;
            for (i = 0; i < frames; ++i)
            {
                dst[i * 2] += (float)p[i * 2] * sl;
                dst[i * 2 + 1] += (float)p[i * 2 + 1] * sr;
            }
            break;
        }
        case PCM_S24:
        {
            float sl = 0x1p-23f * gain_l, sr = 0x1p-23f * gain_r;
            for (i = 0; i < frames; ++i, src += 6)
            {
                int32_t vl = src[0] + (src[1] << 8) + (int8_t)src[2] * 65536;
                int32_t vr = src[3] + (src[4] << 8) + (int8_t)src[5] * 65536;
                dst[i * 2] += (float)vl * sl;
                dst[i * 2 + 1] += (float)vr * sr;
            }
            break;
        }
        case PCM_S32:
        {
            float sl = 0x1p-31f * gain_l, sr = 0x1p-31f * gain_r;
            for (i = 0; i < frames; ++i, src += 8)
            {
                int32_t vl, vr;
                memcpy(&vl, src, sizeof(vl));
                memcpy(&vr, src + 4, sizeof(vr));
                dst[i * 2] += (float)vl * sl;
                dst[i * 2 + 1] += (float)vr * sr;
            }
            break;
        }
        case PCM_F32:
            for (i = 0; i < frames; ++i, src += 8)
            {
                float vl, vr;
                memcpy(&vl, src, sizeof(vl));
                memcpy(&vr, src + 4, sizeof(vr));
                dst[i * 2] += vl * gain_l;
                dst[i * 2 + 1] += vr * gain_r;
            }
            break;
        }
    }
}

#endif
