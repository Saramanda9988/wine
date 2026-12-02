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

#endif
