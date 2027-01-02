/*
 * Native Umeshu media Unix library backend for winegstreamer (Android / no-GStreamer)
 *
 * Copyright 2026 Umeshu contributors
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

#include "config.h"

#ifdef HAVE_UMESHU_MEDIA

#include <dlfcn.h>
#include "wine/umeshu_diagnostic_unix.h"
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_FFMPEG
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/mathematics.h>
#include <libavutil/pixfmt.h>
#include <libavutil/samplefmt.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavcodec/bsf.h>
#endif

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "winternl.h"
#include "windef.h"
#include "winbase.h"

#include "initguid.h"
#include "d3d9types.h"
#include "mferror.h"
#include "mfapi.h"
#include "wmcodecdsp.h"

#include "unixlib.h"
#include "umeshu_guest_media.h"

/* ------------------------------------------------------------------------- */
/* libumeshu_media C11 ABI (synchronized with crates/umeshu-media/include/umeshu_media.h) */
/* ------------------------------------------------------------------------- */

#define UMESHU_MEDIA_ABI_VERSION 1u

enum umeshu_media_codec
{
    UMESHU_CODEC_UNKNOWN = 0,
    UMESHU_CODEC_RAW_VIDEO = 1,
    UMESHU_CODEC_H264    = 2,
    UMESHU_CODEC_HEVC    = 3,
    UMESHU_CODEC_VP8     = 4,
    UMESHU_CODEC_VP9     = 5,
    UMESHU_CODEC_MPEG4   = 6,
    UMESHU_CODEC_WMV1    = 7,
    UMESHU_CODEC_WMV2    = 8,
    UMESHU_CODEC_WMV3    = 9,
    UMESHU_CODEC_VC1     = 10,
    UMESHU_CODEC_MPEG1   = 11,
    UMESHU_CODEC_MPEG2   = 12,
    UMESHU_CODEC_THEORA  = 13,
    UMESHU_CODEC_CINEPAK = 14,
    UMESHU_CODEC_INDEO   = 15,
    UMESHU_CODEC_RAW_AUDIO = 100,
    UMESHU_CODEC_AAC     = 101,
    UMESHU_CODEC_MP3     = 102,
    UMESHU_CODEC_VORBIS  = 103,
    UMESHU_CODEC_WMA     = 104,
    UMESHU_CODEC_MP2     = 105,
};

enum umeshu_pixel_format
{
    UMESHU_PIXFMT_UNKNOWN = 0,
    UMESHU_PIXFMT_BGRA    = 1,
    UMESHU_PIXFMT_BGRX    = 2,
    UMESHU_PIXFMT_RGBA    = 3,
    UMESHU_PIXFMT_NV12    = 4,
    UMESHU_PIXFMT_I420    = 5,
    UMESHU_PIXFMT_YV12    = 6,
    UMESHU_PIXFMT_YUY2    = 7,
    UMESHU_PIXFMT_UYVY    = 8,
    UMESHU_PIXFMT_BGR24   = 9,
    UMESHU_PIXFMT_RGB565  = 10,
    UMESHU_PIXFMT_RGB555  = 11,
};

enum umeshu_color_matrix
{
    UMESHU_COLOR_BT601_LIMITED = 0,
    UMESHU_COLOR_BT709_LIMITED = 1,
    UMESHU_COLOR_BT601_FULL    = 2,
};

enum umeshu_media_status
{
    UMESHU_MEDIA_OK                   = 0,
    UMESHU_MEDIA_TRY_AGAIN            = 1,
    UMESHU_MEDIA_EOS                  = 2,
    UMESHU_MEDIA_FORMAT_CHANGED       = 3,
    UMESHU_MEDIA_ERR_INVALID          = -1,
    UMESHU_MEDIA_ERR_UNSUPPORTED      = -2,
    UMESHU_MEDIA_ERR_NO_BACKEND       = -3,
    UMESHU_MEDIA_ERR_BUFFER_TOO_SMALL = -4,
    UMESHU_MEDIA_ERR_BACKEND          = -5,
};

enum umeshu_packet_flags
{
    UMESHU_PKT_KEYFRAME    = 1u << 0,
    UMESHU_PKT_CONFIG_DATA = 1u << 1,
    UMESHU_PKT_EOS         = 1u << 2,
};

struct umeshu_media_caps
{
    uint32_t abi_version;
    uint32_t has_mediacodec;
    uint32_t supported_codec_mask;
    uint32_t flags;
};
C_ASSERT(sizeof(struct umeshu_media_caps) == 16);

struct umeshu_media_format
{
    uint32_t codec;
    uint32_t pixel_format;
    uint32_t width;
    int32_t  height;
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t bits_per_sample;
    uint32_t stride;
};
C_ASSERT(sizeof(struct umeshu_media_format) == 32);

struct umeshu_decoder_create_desc
{
    uint32_t abi_version;
    uint32_t color_matrix;
    struct umeshu_media_format input_format;
    struct umeshu_media_format output_format;
    uint64_t codec_data;
    uint32_t codec_data_len;
    uint32_t _pad0;
};
C_ASSERT(sizeof(struct umeshu_decoder_create_desc) == 88);

struct umeshu_media_packet
{
    uint64_t data;
    uint32_t size;
    uint32_t flags;
    int64_t  pts_100ns;
    uint64_t duration_100ns;
};
C_ASSERT(sizeof(struct umeshu_media_packet) == 32);

struct umeshu_media_frame
{
    uint64_t data;
    uint32_t capacity;
    uint32_t size;
    int64_t  pts_100ns;
    uint64_t duration_100ns;
    uint32_t flags;
    uint32_t _pad0;
};
C_ASSERT(sizeof(struct umeshu_media_frame) == 40);

enum umeshu_audio_sample_format
{
    UMESHU_SAMPLE_UNKNOWN = 0,
    UMESHU_SAMPLE_U8      = 1,
    UMESHU_SAMPLE_S16     = 2,
    UMESHU_SAMPLE_S24     = 3,
    UMESHU_SAMPLE_S32     = 4,
    UMESHU_SAMPLE_F32     = 5,
    UMESHU_SAMPLE_F64     = 6,
    UMESHU_SAMPLE_U8P     = 11,
    UMESHU_SAMPLE_S16P    = 12,
    UMESHU_SAMPLE_S32P    = 13,
    UMESHU_SAMPLE_F32P    = 14,
    UMESHU_SAMPLE_F64P    = 15,
};

struct umeshu_audio_convert_desc
{
    uint32_t abi_version, src_format, dst_format, src_channels, dst_channels, frames;
    uint64_t src_planes[8], dst;
    uint32_t dst_size, _pad0;
};
C_ASSERT(sizeof(struct umeshu_audio_convert_desc) == 104);

struct umeshu_video_convert_desc
{
    uint32_t abi_version, src_format, dst_format, color_matrix, width;
    int32_t height;
    uint32_t src_stride_y, src_stride_uv, dst_stride, _pad0;
    uint64_t src_y, src_u, src_v, dst;
    uint32_t dst_size, _pad1;
};
C_ASSERT(sizeof(struct umeshu_video_convert_desc) == 80);

typedef struct UmeshuMediaDecoder UmeshuMediaDecoder;

typedef uint32_t (*pfn_umeshu_media_abi_version)(void);
typedef int32_t  (*pfn_umeshu_media_probe_caps)(struct umeshu_media_caps *);
typedef int32_t  (*pfn_umeshu_media_decoder_create)(const struct umeshu_decoder_create_desc *, UmeshuMediaDecoder **);
typedef void     (*pfn_umeshu_media_decoder_destroy)(UmeshuMediaDecoder *);
typedef int32_t  (*pfn_umeshu_media_decoder_push_packet)(UmeshuMediaDecoder *, const struct umeshu_media_packet *);
typedef int32_t  (*pfn_umeshu_media_decoder_read_frame)(UmeshuMediaDecoder *, struct umeshu_media_frame *);
typedef int32_t  (*pfn_umeshu_media_decoder_flush)(UmeshuMediaDecoder *);
typedef int32_t  (*pfn_umeshu_media_decoder_drain)(UmeshuMediaDecoder *);
typedef int32_t  (*pfn_umeshu_media_decoder_get_output_format)(const UmeshuMediaDecoder *, struct umeshu_media_format *);

struct umeshu_media_api
{
    void *dl_handle;
    bool loaded;
    int32_t (*convert_video)(const struct umeshu_video_convert_desc *);
    int32_t (*convert_audio)(const struct umeshu_audio_convert_desc *);
    struct umeshu_media_caps caps;
    pfn_umeshu_media_abi_version abi_version;
    pfn_umeshu_media_probe_caps probe_caps;
    pfn_umeshu_media_decoder_create decoder_create;
    pfn_umeshu_media_decoder_destroy decoder_destroy;
    pfn_umeshu_media_decoder_push_packet decoder_push_packet;
    pfn_umeshu_media_decoder_read_frame decoder_read_frame;
    pfn_umeshu_media_decoder_flush decoder_flush;
    pfn_umeshu_media_decoder_drain decoder_drain;
    pfn_umeshu_media_decoder_get_output_format decoder_get_output_format;
};

static struct umeshu_media_api g_media_api;
static pthread_once_t g_media_once = PTHREAD_ONCE_INIT;

static void *try_dlopen_media(void)
{
    static const char *const names[] =
    {
#ifdef __APPLE__
        "libumeshu_media.dylib",
#endif
        "libumeshu_media.so",
    };
    const char *unix_dir = getenv("WINEUNIXLIBDIR");
    unsigned int i;
    char path[1024];
    void *handle;

    for (i = 0; i < ARRAYSIZE(names); ++i)
    {
        if (unix_dir && unix_dir[0])
        {
            int n = snprintf(path, sizeof(path), "%s/%s", unix_dir, names[i]);
            if (n > 0 && (size_t)n < sizeof(path) && (handle = dlopen(path, RTLD_NOW | RTLD_LOCAL)))
                return handle;
        }
        if ((handle = dlopen(names[i], RTLD_NOW | RTLD_LOCAL))) return handle;
    }
    return NULL;
}

static void init_umeshu_media_api_once(void)
{
    const char *env = getenv("UMESHU_MEDIA_NATIVE");
    void *h;

    if (env && !strcmp(env, "0"))
        return;

    h = try_dlopen_media();
    if (!h)
        return;

    g_media_api.abi_version = (pfn_umeshu_media_abi_version)dlsym(h, "umeshu_media_abi_version");
    g_media_api.probe_caps = (pfn_umeshu_media_probe_caps)dlsym(h, "umeshu_media_probe_caps");
    g_media_api.decoder_create = (pfn_umeshu_media_decoder_create)dlsym(h, "umeshu_media_decoder_create");
    g_media_api.decoder_destroy = (pfn_umeshu_media_decoder_destroy)dlsym(h, "umeshu_media_decoder_destroy");
    g_media_api.decoder_push_packet = (pfn_umeshu_media_decoder_push_packet)dlsym(h, "umeshu_media_decoder_push_packet");
    g_media_api.decoder_read_frame = (pfn_umeshu_media_decoder_read_frame)dlsym(h, "umeshu_media_decoder_read_frame");
    g_media_api.decoder_flush = (pfn_umeshu_media_decoder_flush)dlsym(h, "umeshu_media_decoder_flush");
    g_media_api.decoder_drain = (pfn_umeshu_media_decoder_drain)dlsym(h, "umeshu_media_decoder_drain");
    g_media_api.decoder_get_output_format =
        (pfn_umeshu_media_decoder_get_output_format)dlsym(h, "umeshu_media_decoder_get_output_format");

    if (!g_media_api.abi_version || !g_media_api.probe_caps ||
        !g_media_api.decoder_create || !g_media_api.decoder_destroy ||
        !g_media_api.decoder_push_packet || !g_media_api.decoder_read_frame ||
        !g_media_api.decoder_flush || !g_media_api.decoder_drain ||
        !g_media_api.decoder_get_output_format)
    {
        dlclose(h);
        memset(&g_media_api, 0, sizeof(g_media_api));
        return;
    }

    if (g_media_api.abi_version() != UMESHU_MEDIA_ABI_VERSION)
    {
        dlclose(h);
        memset(&g_media_api, 0, sizeof(g_media_api));
        return;
    }

    g_media_api.convert_video = dlsym(h, "umeshu_media_convert_video");
    g_media_api.convert_audio = dlsym(h, "umeshu_media_convert_audio");
    g_media_api.probe_caps(&g_media_api.caps);
    g_media_api.dl_handle = h;
    g_media_api.loaded = true;
}

static bool ensure_media_api(void)
{
    pthread_once(&g_media_once, init_umeshu_media_api_once);
    return g_media_api.loaded;
}

/* ------------------------------------------------------------------------- */
/* Media Foundation / WAVEFORMATEX <-> umeshu_media_format translation       */
/* ------------------------------------------------------------------------- */

static const GUID UMESHU_GUID_NULL = {0};
static const GUID UMESHU_MFVideoFormat_ABGR32 =
    {D3DFMT_A8B8G8R8, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID UMESHU_MFAudioFormat_RAW_AAC =
    {WAVE_FORMAT_RAW_AAC1, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

static inline BOOL umeshu_is_video_area_empty(const MFVideoArea *area)
{
    return !area->OffsetX.value && !area->OffsetY.value && !area->Area.cx && !area->Area.cy;
}

static bool parse_video_media_type(const MFVIDEOFORMAT *vf, UINT32 format_size,
        struct umeshu_media_format *out_fmt, uint32_t *out_color_matrix,
        const uint8_t **out_codec_data, uint32_t *out_codec_data_len)
{
    GUID base;
    uint32_t width, height, tag;

    if (!vf || format_size < sizeof(*vf))
        return false;

    memset(out_fmt, 0, sizeof(*out_fmt));
    if (out_color_matrix)
    {
        if (vf->videoInfo.TransferMatrix == MFVideoTransferMatrix_BT709)
            *out_color_matrix = UMESHU_COLOR_BT709_LIMITED;
        else if (vf->videoInfo.NominalRange == MFNominalRange_0_255)
            *out_color_matrix = UMESHU_COLOR_BT601_FULL;
        else
            *out_color_matrix = UMESHU_COLOR_BT601_LIMITED;
    }
    if (out_codec_data)
        *out_codec_data = NULL;
    if (out_codec_data_len)
        *out_codec_data_len = 0;

    width = vf->videoInfo.dwWidth;
    height = vf->videoInfo.dwHeight;
    if (!umeshu_is_video_area_empty(&vf->videoInfo.MinimumDisplayAperture))
    {
        width = (uint32_t)vf->videoInfo.MinimumDisplayAperture.Area.cx;
        height = (uint32_t)vf->videoInfo.MinimumDisplayAperture.Area.cy;
    }

    if (width > INT_MAX || height > INT_MAX) return false;
    out_fmt->width = width;
    out_fmt->height = (vf->videoInfo.VideoFlags & MFVideoFlag_BottomUpLinearRep)
        ? -(int32_t)height : (int32_t)height;

    base = vf->guidFormat;
    base.Data1 = 0;
    tag = vf->guidFormat.Data1;
    if (IsEqualGUID(&vf->guidFormat, &MFVideoFormat_H264_ES)) tag = MFVideoFormat_H264.Data1;
    else if (!IsEqualGUID(&base, &MFVideoFormat_Base)) return false;

    switch (tag)
    {
    case D3DFMT_R8G8B8:
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_BGR24;
        return true;
    case D3DFMT_R5G6B5:
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_RGB565;
        return true;
    case D3DFMT_X1R5G5B5:
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_RGB555;
        return true;
    case D3DFMT_A8R8G8B8:
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_BGRA;
        return true;
    case D3DFMT_X8R8G8B8:
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_BGRX;
        return true;
    case D3DFMT_A8B8G8R8:
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_RGBA;
        return true;
    case MAKEFOURCC('N','V','1','2'):
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_NV12;
        return true;
    case MAKEFOURCC('I','Y','U','V'):
    case MAKEFOURCC('I','4','2','0'):
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_I420;
        return true;
    case MAKEFOURCC('Y','V','1','2'):
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_YV12;
        return true;
    case MAKEFOURCC('Y','U','Y','2'):
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_YUY2;
        return true;
    case MAKEFOURCC('U','Y','V','Y'):
        out_fmt->codec = UMESHU_CODEC_RAW_VIDEO;
        out_fmt->pixel_format = UMESHU_PIXFMT_UYVY;
        return true;
    case MAKEFOURCC('H','2','6','4'):
    case MAKEFOURCC('h','2','6','4'):
    case MAKEFOURCC('A','V','C','1'):
    case MAKEFOURCC('a','v','c','1'):
    case MAKEFOURCC('X','2','6','4'):
    case MAKEFOURCC('x','2','6','4'):
        out_fmt->codec = UMESHU_CODEC_H264;
        break;
    case MAKEFOURCC('H','E','V','C'):
    case MAKEFOURCC('h','e','v','c'):
    case MAKEFOURCC('H','V','C','1'):
    case MAKEFOURCC('h','v','c','1'):
    case MAKEFOURCC('H','E','V','S'):
    case MAKEFOURCC('H','E','V','1'):
    case MAKEFOURCC('h','e','v','1'):
    case MAKEFOURCC('H','2','6','5'):
        out_fmt->codec = UMESHU_CODEC_HEVC;
        break;
    case MAKEFOURCC('V','P','8','0'):
        out_fmt->codec = UMESHU_CODEC_VP8;
        break;
    case MAKEFOURCC('V','P','9','0'):
        out_fmt->codec = UMESHU_CODEC_VP9;
        break;
    case MAKEFOURCC('M','P','4','V'):
    case MAKEFOURCC('m','p','4','v'):
    case MAKEFOURCC('M','P','4','S'):
    case MAKEFOURCC('D','I','V','X'):
    case MAKEFOURCC('D','X','5','0'):
    case MAKEFOURCC('X','V','I','D'):
    case MAKEFOURCC('M','4','S','2'):
        out_fmt->codec = UMESHU_CODEC_MPEG4;
        break;
    default:
        return false;
    }

    if (format_size > sizeof(*vf) && out_codec_data && out_codec_data_len)
    {
        *out_codec_data = (const uint8_t *)(vf + 1);
        *out_codec_data_len = format_size - (uint32_t)sizeof(*vf);
    }
    return true;
}

static bool parse_audio_media_type(const WAVEFORMATEX *wfx, UINT32 format_size,
        struct umeshu_media_format *out_fmt,
        const uint8_t **out_codec_data, uint32_t *out_codec_data_len)
{
    GUID subtype = MFAudioFormat_Base;
    uint32_t extra_offset = (uint32_t)sizeof(WAVEFORMATEX);

    if (!wfx || format_size < sizeof(*wfx))
        return false;

    memset(out_fmt, 0, sizeof(*out_fmt));
    if (out_codec_data)
        *out_codec_data = NULL;
    if (out_codec_data_len)
        *out_codec_data_len = 0;

    out_fmt->sample_rate = wfx->nSamplesPerSec;
    out_fmt->channels = wfx->nChannels;
    out_fmt->bits_per_sample = wfx->wBitsPerSample;

    if (wfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE && format_size >= sizeof(WAVEFORMATEXTENSIBLE))
    {
        const WAVEFORMATEXTENSIBLE *ext = (const WAVEFORMATEXTENSIBLE *)wfx;
        subtype = ext->SubFormat;
        extra_offset = (uint32_t)sizeof(WAVEFORMATEXTENSIBLE);
    }
    else
    {
        subtype.Data1 = wfx->wFormatTag;
    }

    if (IsEqualGUID(&subtype, &MFAudioFormat_PCM) || subtype.Data1 == WAVE_FORMAT_PCM)
    {
        if (wfx->wBitsPerSample != 8 && wfx->wBitsPerSample != 16 &&
            wfx->wBitsPerSample != 24 && wfx->wBitsPerSample != 32)
            return false;
        out_fmt->codec = UMESHU_CODEC_RAW_AUDIO;
        return true;
    }
    if (IsEqualGUID(&subtype, &MFAudioFormat_Float) || subtype.Data1 == WAVE_FORMAT_IEEE_FLOAT)
    {
        if (wfx->wBitsPerSample != 32 && wfx->wBitsPerSample != 64)
            return false;
        out_fmt->codec = UMESHU_CODEC_RAW_AUDIO;
        return true;
    }
    if (IsEqualGUID(&subtype, &MFAudioFormat_AAC))
    {
        out_fmt->codec = UMESHU_CODEC_AAC;
        if (format_size > sizeof(HEAACWAVEINFO) && out_codec_data && out_codec_data_len)
        {
            const HEAACWAVEFORMAT *aac = (const HEAACWAVEFORMAT *)wfx;
            *out_codec_data = aac->pbAudioSpecificConfig;
            *out_codec_data_len = format_size - (uint32_t)sizeof(aac->wfInfo);
        }
        return true;
    }
    if (IsEqualGUID(&subtype, &UMESHU_MFAudioFormat_RAW_AAC))
    {
        out_fmt->codec = UMESHU_CODEC_AAC;
        if (format_size > extra_offset && out_codec_data && out_codec_data_len)
        {
            *out_codec_data = (const uint8_t *)wfx + extra_offset;
            *out_codec_data_len = format_size - extra_offset;
        }
        return true;
    }
    if (IsEqualGUID(&subtype, &MFAudioFormat_MP3) || subtype.Data1 == WAVE_FORMAT_MPEGLAYER3)
    {
        out_fmt->codec = UMESHU_CODEC_MP3;
        return true;
    }

    return false;
}

static bool parse_wg_media_type(const struct wg_media_type *mt,
        struct umeshu_media_format *out_fmt, uint32_t *out_color_matrix,
        const uint8_t **out_codec_data, uint32_t *out_codec_data_len)
{
    if (!mt || !mt->u.format)
        return false;

    if (IsEqualGUID(&mt->major, &MFMediaType_Video))
        return parse_video_media_type(mt->u.video, mt->format_size, out_fmt,
                out_color_matrix, out_codec_data, out_codec_data_len);
    if (IsEqualGUID(&mt->major, &MFMediaType_Audio))
        return parse_audio_media_type(mt->u.audio, mt->format_size, out_fmt,
                out_codec_data, out_codec_data_len);
    return false;
}

static GUID subtype_from_pixel_format(uint32_t pixel_format)
{
    switch (pixel_format)
    {
    case UMESHU_PIXFMT_BGR24: return MFVideoFormat_RGB24;
    case UMESHU_PIXFMT_RGB565: return MFVideoFormat_RGB565;
    case UMESHU_PIXFMT_RGB555: return MFVideoFormat_RGB555;
    case UMESHU_PIXFMT_BGRA: return MFVideoFormat_ARGB32;
    case UMESHU_PIXFMT_BGRX: return MFVideoFormat_RGB32;
    case UMESHU_PIXFMT_RGBA: return UMESHU_MFVideoFormat_ABGR32;
    case UMESHU_PIXFMT_NV12: return MFVideoFormat_NV12;
    case UMESHU_PIXFMT_I420: return MFVideoFormat_I420;
    case UMESHU_PIXFMT_YV12: return MFVideoFormat_YV12;
    case UMESHU_PIXFMT_YUY2: return MFVideoFormat_YUY2;
    case UMESHU_PIXFMT_UYVY: return MFVideoFormat_UYVY;
    default:                 return UMESHU_GUID_NULL;
    }
}

/* ------------------------------------------------------------------------- */
/* wg_transform implementation                                               */
/* ------------------------------------------------------------------------- */

#ifdef HAVE_FFMPEG
static const AVRational wine_time_base = {1, 10000000};

#if LIBAVUTIL_VERSION_MAJOR >= 58
#define channel_count(obj) ((obj)->ch_layout.nb_channels)
#define channel_mask(obj) ((obj)->ch_layout.order == AV_CHANNEL_ORDER_NATIVE ? (obj)->ch_layout.u.mask : 0)
#define frame_duration(f) ((f)->duration)
#define frame_key(f) ((f)->flags & AV_FRAME_FLAG_KEY)
#else
#define channel_count(obj) ((obj)->channels)
#define channel_mask(obj) ((obj)->channel_layout)
#define frame_duration(f) ((f)->pkt_duration)
#define frame_key(f) ((f)->key_frame)
#endif

static unsigned int audio_format(enum AVSampleFormat fmt)
{
    switch (fmt)
    {
    case AV_SAMPLE_FMT_U8:   return UMESHU_SAMPLE_U8;
    case AV_SAMPLE_FMT_S16:  return UMESHU_SAMPLE_S16;
    case AV_SAMPLE_FMT_S32:  return UMESHU_SAMPLE_S32;
    case AV_SAMPLE_FMT_FLT:  return UMESHU_SAMPLE_F32;
    case AV_SAMPLE_FMT_DBL:  return UMESHU_SAMPLE_F64;
    case AV_SAMPLE_FMT_U8P:  return UMESHU_SAMPLE_U8P;
    case AV_SAMPLE_FMT_S16P: return UMESHU_SAMPLE_S16P;
    case AV_SAMPLE_FMT_S32P: return UMESHU_SAMPLE_S32P;
    case AV_SAMPLE_FMT_FLTP: return UMESHU_SAMPLE_F32P;
    case AV_SAMPLE_FMT_DBLP: return UMESHU_SAMPLE_F64P;
    default: return UMESHU_SAMPLE_UNKNOWN;
    }
}

static double read_amplitude(const uint8_t *p, enum AVSampleFormat fmt)
{
    int16_t i16;
    int32_t i32;
    float f32;
    double f64;

    switch (fmt)
    {
    case AV_SAMPLE_FMT_U8:  return (*p - 128) / 128.0;
    case AV_SAMPLE_FMT_S16: memcpy(&i16, p, 2); return i16 / 32768.0;
    case AV_SAMPLE_FMT_S32: memcpy(&i32, p, 4); return i32 / 2147483648.0;
    case AV_SAMPLE_FMT_FLT: memcpy(&f32, p, 4); return f32;
    case AV_SAMPLE_FMT_DBL: memcpy(&f64, p, 8); return f64;
    default: return 0;
    }
}

static void write_amplitude(uint8_t *p, wg_audio_format fmt, unsigned int bytes, double value)
{
    float f32;
    int32_t sample;
    double scale;

    if (fmt == WG_AUDIO_FORMAT_F64LE) { memcpy(p, &value, 8); return; }
    if (fmt == WG_AUDIO_FORMAT_F32LE) { f32 = value; memcpy(p, &f32, 4); return; }
    scale = (double)(1u << (bytes * 8 - 1));
    if (value != value) value = 0;
    value *= scale;
    value += value >= 0 ? 0.5 : -0.5;
    sample = value >= scale - 1 ? (int32_t)(scale - 1) :
             value <= -scale ? (int32_t)-scale : (int32_t)value;
    if (bytes == 1) sample += 128;
    memcpy(p, &sample, bytes); /* Windows PCM and all supported hosts are little endian. */
}

static NTSTATUS convert_audio(const AVFrame *f, const struct wg_format *fmt, uint8_t *dst,
                             uint32_t capacity, uint32_t *size)
{
    static const uint8_t widths[] = {0, 1, 2, 3, 4, 4, 8};
    struct umeshu_audio_convert_desc desc = {0};
    enum AVSampleFormat packed = av_get_packed_sample_fmt(f->format);
    unsigned int channels = fmt->u.audio.channels, type = fmt->u.audio.format;
    bool planar = av_sample_fmt_is_planar(f->format);
    int src_bytes = av_get_bytes_per_sample(packed);
    unsigned int i, c, bytes;
    uint64_t total;

    if (!type || type >= ARRAYSIZE(widths) || !audio_format(f->format) || !channels ||
        channel_count(f) <= 0 || f->nb_samples < 0 || fmt->u.audio.rate != (unsigned int)f->sample_rate)
        return STATUS_NOT_SUPPORTED;
    bytes = widths[type];
    total = (uint64_t)channels * bytes * f->nb_samples;
    if (total > UINT32_MAX) return STATUS_INTEGER_OVERFLOW;
    *size = total;
    if (!dst || capacity < total) return STATUS_BUFFER_TOO_SMALL;

    desc.abi_version = UMESHU_MEDIA_ABI_VERSION;
    desc.src_format = audio_format(f->format);
    desc.dst_format = type; /* The six interleaved ABI formats match wg_audio_format. */
    desc.src_channels = channel_count(f);
    desc.dst_channels = channels;
    desc.frames = f->nb_samples;
    desc.dst = (uintptr_t)dst;
    desc.dst_size = capacity;
    if (g_media_api.convert_audio && (!planar || desc.src_channels <= ARRAYSIZE(desc.src_planes)))
    {
        for (i = 0; i < (planar ? desc.src_channels : 1); ++i)
            desc.src_planes[i] = (uintptr_t)f->extended_data[i];
        if (!g_media_api.convert_audio(&desc)) return STATUS_SUCCESS;
    }
    if (channels != desc.src_channels) return STATUS_NOT_SUPPORTED;
    for (i = 0; i < desc.frames; ++i)
        for (c = 0; c < channels; ++c, dst += bytes)
        {
            const uint8_t *src = f->extended_data[planar ? c : 0] +
                (planar ? i : (size_t)i * channels + c) * src_bytes;
            if (audio_format(packed) == type) memcpy(dst, src, bytes);
            else write_amplitude(dst, type, bytes, read_amplitude(src, packed));
        }
    return STATUS_SUCCESS;
}

static const struct pixel_type
{
    wg_video_format wg;
    unsigned int abi, bytes;
    enum AVPixelFormat av;
}
pixel_types[] =
{
    {WG_VIDEO_FORMAT_BGRA, UMESHU_PIXFMT_BGRA, 4, AV_PIX_FMT_BGRA},
    {WG_VIDEO_FORMAT_BGRx, UMESHU_PIXFMT_BGRX, 4, AV_PIX_FMT_BGR0},
    {WG_VIDEO_FORMAT_RGBA, UMESHU_PIXFMT_RGBA, 4, AV_PIX_FMT_RGBA},
    {WG_VIDEO_FORMAT_BGR, UMESHU_PIXFMT_BGR24, 3, AV_PIX_FMT_BGR24},
    {WG_VIDEO_FORMAT_RGB16, UMESHU_PIXFMT_RGB565, 2, AV_PIX_FMT_RGB565LE},
    {WG_VIDEO_FORMAT_RGB15, UMESHU_PIXFMT_RGB555, 2, AV_PIX_FMT_RGB555LE},
    {WG_VIDEO_FORMAT_YUY2, UMESHU_PIXFMT_YUY2, 2, AV_PIX_FMT_YUYV422},
    {WG_VIDEO_FORMAT_UYVY, UMESHU_PIXFMT_UYVY, 2, AV_PIX_FMT_UYVY422},
    {WG_VIDEO_FORMAT_I420, UMESHU_PIXFMT_I420, 1, AV_PIX_FMT_YUV420P},
    {WG_VIDEO_FORMAT_YV12, UMESHU_PIXFMT_YV12, 1, AV_PIX_FMT_NONE},
    {WG_VIDEO_FORMAT_NV12, UMESHU_PIXFMT_NV12, 1, AV_PIX_FMT_NV12},
    {WG_VIDEO_FORMAT_AYUV, 0, 4, AV_PIX_FMT_NONE},
    {WG_VIDEO_FORMAT_YVYU, 0, 2, AV_PIX_FMT_YVYU422},
};

struct pixel { int r, g, b, a, y, u, v; };

static uint8_t clip_byte(int x) { return x < 0 ? 0 : x > 255 ? 255 : x; }

/* FFmpeg planes can have independent, negative strides. */
static const uint8_t *frame_row(const AVFrame *f, unsigned int plane, int y)
{
    return f->data[plane] + (ptrdiff_t)y * f->linesize[plane];
}

static bool read_pixel(const AVFrame *f, int x, int y, unsigned int matrix, bool want_rgb, struct pixel *p)
{
    const uint8_t *row = frame_row(f, 0, y);
    bool rgb = false;
    int sx = 1, sy = 1;
    uint16_t packed;

    p->a = 255;
    switch (f->format)
    {
    case AV_PIX_FMT_YUV410P: sx = sy = 2; break;
    case AV_PIX_FMT_YUV411P: sx = 2; sy = 0; break;
    case AV_PIX_FMT_YUV422P: case AV_PIX_FMT_YUVJ422P: sy = 0; break;
    case AV_PIX_FMT_YUV444P: case AV_PIX_FMT_YUVJ444P: sx = sy = 0; break;
    case AV_PIX_FMT_YUV420P: case AV_PIX_FMT_YUVJ420P: break;
    case AV_PIX_FMT_YUVA420P:
        p->a = frame_row(f, 3, y)[x];
        break;
    case AV_PIX_FMT_YUV420P10LE: case AV_PIX_FMT_YUV420P12LE:
    {
        unsigned int shift = f->format == AV_PIX_FMT_YUV420P10LE ? 2 : 4;

        memcpy(&packed, row + 2 * x, 2);
        p->y = packed >> shift;
        memcpy(&packed, frame_row(f, 1, y / 2) + 2 * (x / 2), 2);
        p->u = packed >> shift;
        memcpy(&packed, frame_row(f, 2, y / 2) + 2 * (x / 2), 2);
        p->v = packed >> shift;
        goto convert;
    }
    case AV_PIX_FMT_GBRP: case AV_PIX_FMT_GBRAP:
        p->g = row[x];
        p->b = frame_row(f, 1, y)[x];
        p->r = frame_row(f, 2, y)[x];
        if (f->format == AV_PIX_FMT_GBRAP) p->a = frame_row(f, 3, y)[x];
        rgb = true;
        goto convert;
    case AV_PIX_FMT_NV12:
        p->y = row[x];
        row = frame_row(f, 1, y / 2) + (x / 2) * 2;
        p->u = row[0]; p->v = row[1];
        goto convert;
    case AV_PIX_FMT_YUYV422: case AV_PIX_FMT_UYVY422: case AV_PIX_FMT_YVYU422:
        row += (x / 2) * 4;
        if (f->format == AV_PIX_FMT_UYVY422)
        { p->y = row[1 + 2 * (x & 1)]; p->u = row[0]; p->v = row[2]; }
        else
        {
            p->y = row[2 * (x & 1)];
            p->u = row[f->format == AV_PIX_FMT_YUYV422 ? 1 : 3];
            p->v = row[f->format == AV_PIX_FMT_YUYV422 ? 3 : 1];
        }
        goto convert;
    case AV_PIX_FMT_PAL8:
        row = f->data[1] + 4 * row[x];
        p->b = row[0]; p->g = row[1]; p->r = row[2]; p->a = row[3];
        rgb = true; goto convert;
    case AV_PIX_FMT_RGB555LE: case AV_PIX_FMT_RGB565LE:
        memcpy(&packed, row + 2 * x, 2);
        p->b = (packed & 31) * 255 / 31;
        if (f->format == AV_PIX_FMT_RGB565LE)
        { p->r = (packed >> 11) * 255 / 31; p->g = ((packed >> 5) & 63) * 255 / 63; }
        else
        { p->r = ((packed >> 10) & 31) * 255 / 31; p->g = ((packed >> 5) & 31) * 255 / 31; }
        rgb = true; goto convert;
    case AV_PIX_FMT_RGB24: case AV_PIX_FMT_RGBA: case AV_PIX_FMT_BGR24:
    case AV_PIX_FMT_BGRA: case AV_PIX_FMT_BGR0:
        row += x * (f->format == AV_PIX_FMT_RGB24 || f->format == AV_PIX_FMT_BGR24 ? 3 : 4);
        if (f->format == AV_PIX_FMT_RGBA || f->format == AV_PIX_FMT_RGB24)
        { p->r = row[0]; p->b = row[2]; }
        else { p->b = row[0]; p->r = row[2]; }
        p->g = row[1];
        if (f->format == AV_PIX_FMT_RGBA || f->format == AV_PIX_FMT_BGRA) p->a = row[3];
        rgb = true; goto convert;
    default: return false;
    }
    p->y = row[x];
    p->u = frame_row(f, 1, y >> sy)[x >> sx];
    p->v = frame_row(f, 2, y >> sy)[x >> sx];
convert:
    if (rgb != want_rgb)
    {
        bool full = matrix == UMESHU_COLOR_BT601_FULL;
        double kr = matrix == UMESHU_COLOR_BT709_LIMITED ? 0.2126 : 0.299;
        double kb = matrix == UMESHU_COLOR_BT709_LIMITED ? 0.0722 : 0.114;
        double kg = 1 - kr - kb;
        if (rgb)
        {
            double luma = kr * p->r + kg * p->g + kb * p->b;
            double scale = full ? 1 : 224.0 / 255;
            p->y = clip_byte((full ? luma : 16 + luma * 219 / 255) + 0.5);
            p->u = clip_byte(128.5 + scale * (p->b - luma) / (2 * (1 - kb)));
            p->v = clip_byte(128.5 + scale * (p->r - luma) / (2 * (1 - kr)));
        }
        else
        {
            double luma = full ? p->y : (p->y - 16) * 255.0 / 219;
            double scale = full ? 1 : 255.0 / 224;
            double r = luma + 2 * (1 - kr) * scale * (p->v - 128);
            double b = luma + 2 * (1 - kb) * scale * (p->u - 128);
            p->r = clip_byte(r + 0.5); p->b = clip_byte(b + 0.5);
            p->g = clip_byte((luma - kr * r - kb * b) / kg + 0.5);
        }
    }
    return true;
}

static NTSTATUS convert_video(const AVFrame *f, const struct wg_format *fmt, unsigned int align,
                             int32_t sample_stride, uint8_t *dst, uint32_t capacity, uint32_t *size)
{
    const struct pixel_type *out = NULL;
    struct umeshu_video_convert_desc d = {0};
    wg_video_format type = fmt->u.video.format;
    bool flip = fmt->u.video.height < 0, rgb;
    uint64_t width, height, stride, uv_stride, total;
    uint8_t *u, *v;
    unsigned int i;
    int x, y;

    if (f->width <= 0 || f->height <= 0 || fmt->u.video.width != f->width ||
        (flip ? -(int64_t)fmt->u.video.height : fmt->u.video.height) != f->height ||
        align > 65535 || (align & (align + 1))) return STATUS_NOT_SUPPORTED;
    for (i = 0; i < ARRAYSIZE(pixel_types); ++i)
    {
        if (pixel_types[i].wg == type) out = &pixel_types[i];
        if (pixel_types[i].av == f->format) d.src_format = pixel_types[i].abi;
    }
    if (!out) return STATUS_NOT_SUPPORTED;
    if (f->format == AV_PIX_FMT_YUVJ420P) d.src_format = UMESHU_PIXFMT_I420;
    width = ((uint64_t)f->width + align) & ~(uint64_t)align;
    height = ((uint64_t)f->height + align) & ~(uint64_t)align;
    if (out->bytes == 1) height = (height + 1) & ~(uint64_t)1;
    if (sample_stride)
    {
        uint64_t abs_stride;
        if (sample_stride == INT32_MIN) return STATUS_INVALID_PARAMETER;
        flip = sample_stride < 0;
        abs_stride = flip ? (uint64_t)(-(int64_t)sample_stride) : (uint64_t)sample_stride;
        if (abs_stride < (uint64_t)f->width * out->bytes ||
            (type == WG_VIDEO_FORMAT_NV12 && abs_stride < ((f->width + 1u) & ~1u)))
            return STATUS_INVALID_PARAMETER;
        stride = abs_stride;
        uv_stride = type == WG_VIDEO_FORMAT_NV12 ? stride : (stride + 1) / 2;
    }
    else
    {
        stride = (width * out->bytes + 3) & ~(uint64_t)3;
        uv_stride = type == WG_VIDEO_FORMAT_NV12 ? stride : ((width + 1) / 2 + 3) & ~(uint64_t)3;
    }
    if (stride > UINT32_MAX || height > UINT32_MAX) return STATUS_INTEGER_OVERFLOW;
    total = stride * height;
    if (total > UINT32_MAX) return STATUS_INTEGER_OVERFLOW;
    if (out->bytes == 1) total += uv_stride * (height / 2) * (type == WG_VIDEO_FORMAT_NV12 ? 1 : 2);
    if (total > UINT32_MAX) return STATUS_INTEGER_OVERFLOW;
    *size = total;
    if (!dst || capacity < total) return STATUS_BUFFER_TOO_SMALL;
    memset(dst, 0, total);
    d.abi_version = UMESHU_MEDIA_ABI_VERSION;
    d.dst_format = out->abi;
    d.color_matrix = f->colorspace == AVCOL_SPC_BT709 ? UMESHU_COLOR_BT709_LIMITED :
        f->color_range == AVCOL_RANGE_JPEG || f->format == AV_PIX_FMT_YUVJ420P ?
        UMESHU_COLOR_BT601_FULL : UMESHU_COLOR_BT601_LIMITED;
    d.width = f->width;
    d.height = flip ? -f->height : f->height;
    d.src_stride_y = f->linesize[0];
    d.src_stride_uv = f->linesize[1];
    d.dst_stride = stride;
    d.src_y = (uintptr_t)f->data[0];
    d.src_u = (uintptr_t)f->data[1];
    d.src_v = (uintptr_t)f->data[2];
    d.dst = (uintptr_t)dst;
    d.dst_size = total;
    /* The native descriptor has a single UV stride and no padded plane height. */
    if (d.src_format && d.dst_format && g_media_api.convert_video && f->linesize[0] > 0 &&
        f->linesize[1] >= 0 && (!f->data[2] || f->linesize[2] == f->linesize[1]) &&
        !(f->width & 1) && (out->bytes != 1 || (height == (unsigned int)f->height &&
        (type == WG_VIDEO_FORMAT_NV12 || uv_stride * 2 == stride))) && !g_media_api.convert_video(&d))
        return STATUS_SUCCESS;

    rgb = type >= WG_VIDEO_FORMAT_BGRA && type <= WG_VIDEO_FORMAT_RGBA;
    u = dst + stride * height;
    v = (type == WG_VIDEO_FORMAT_I420 || type == WG_VIDEO_FORMAT_YV12) ? u + uv_stride * (height / 2) : u;
    if (type == WG_VIDEO_FORMAT_YV12) { uint8_t *tmp = u; u = v; v = tmp; }
    for (y = 0; y < f->height; ++y)
    {
        int row = flip ? f->height - 1 - y : y;
        uint8_t *line = dst + stride * row;
        for (x = 0; x < f->width; ++x)
        {
            struct pixel p;
            uint8_t *b = line + (size_t)x * out->bytes;
            uint16_t packed;
            if (!read_pixel(f, x, y, d.color_matrix, rgb, &p)) return STATUS_NOT_SUPPORTED;
            switch (type)
            {
            case WG_VIDEO_FORMAT_BGR: case WG_VIDEO_FORMAT_BGRx: case WG_VIDEO_FORMAT_BGRA:
                b[0] = p.b; b[1] = p.g; b[2] = p.r;
                if (out->bytes == 4) b[3] = type == WG_VIDEO_FORMAT_BGRA ? p.a : 255;
                break;
            case WG_VIDEO_FORMAT_RGBA: b[0] = p.r; b[1] = p.g; b[2] = p.b; b[3] = p.a; break;
            case WG_VIDEO_FORMAT_RGB16: case WG_VIDEO_FORMAT_RGB15:
                packed = type == WG_VIDEO_FORMAT_RGB16 ? (p.r >> 3) << 11 | (p.g >> 2) << 5 :
                                                         (p.r >> 3) << 10 | (p.g >> 3) << 5;
                packed |= p.b >> 3;
                memcpy(b, &packed, 2);
                break;
            case WG_VIDEO_FORMAT_AYUV: b[0] = p.v; b[1] = p.u; b[2] = p.y; b[3] = p.a; break;
            case WG_VIDEO_FORMAT_YUY2: case WG_VIDEO_FORMAT_YVYU: case WG_VIDEO_FORMAT_UYVY:
                b[type == WG_VIDEO_FORMAT_UYVY] = p.y;
                b[type != WG_VIDEO_FORMAT_UYVY] = ((x & 1) ^ (type == WG_VIDEO_FORMAT_YVYU)) ? p.v : p.u;
                break;
            default:
                b[0] = p.y;
                if (!(x & 1) && !(row & 1))
                {
                    size_t offset = uv_stride * (row / 2);
                    if (type == WG_VIDEO_FORMAT_NV12) { u[offset+x] = p.u; u[offset+x+1] = p.v; }
                    else { u[offset+x/2] = p.u; v[offset+x/2] = p.v; }
                }
                break;
            }
        }
    }
    return STATUS_SUCCESS;
}

static NTSTATUS convert_frame(const AVFrame *frame, const struct wg_format *format, unsigned int align,
                             int32_t sample_stride, uint8_t *dst, uint32_t capacity, uint32_t *size)
{
    if (format->major_type == WG_MAJOR_TYPE_AUDIO) return convert_audio(frame, format, dst, capacity, size);
    return convert_video(frame, format, align, sample_stride, dst, capacity, size);
}
#endif

static bool raw_video_pixel_layout(uint32_t pixel_format, uint32_t *bytes_per_pixel,
        bool *is_nv12, bool *is_yuv420p)
{
    *is_nv12 = false;
    *is_yuv420p = false;
    switch (pixel_format)
    {
    case UMESHU_PIXFMT_BGRA:
    case UMESHU_PIXFMT_BGRX:
    case UMESHU_PIXFMT_RGBA:
        *bytes_per_pixel = 4;
        return true;
    case UMESHU_PIXFMT_BGR24:
        *bytes_per_pixel = 3;
        return true;
    case UMESHU_PIXFMT_RGB565:
    case UMESHU_PIXFMT_RGB555:
    case UMESHU_PIXFMT_YUY2:
    case UMESHU_PIXFMT_UYVY:
        *bytes_per_pixel = 2;
        return true;
    case UMESHU_PIXFMT_NV12:
        *bytes_per_pixel = 1;
        *is_nv12 = true;
        return true;
    case UMESHU_PIXFMT_I420:
    case UMESHU_PIXFMT_YV12:
        *bytes_per_pixel = 1;
        *is_yuv420p = true;
        return true;
    default:
        return false;
    }
}

static void copy_video_plane(uint8_t *dst, uint64_t dst_stride, const uint8_t *src,
        uint64_t src_stride, uint64_t row_bytes, uint64_t rows, bool flip)
{
    uint64_t y;
    for (y = 0; y < rows; ++y)
    {
        uint64_t dst_y = flip ? rows - 1 - y : y;
        memcpy(dst + dst_y * dst_stride, src + y * src_stride, (size_t)row_bytes);
    }
}

enum umeshu_backend { UMESHU_BACKEND_MEDIACODEC, UMESHU_BACKEND_FFMPEG };

#ifdef HAVE_FFMPEG
struct packet_delay
{
    int64_t pts;
    bool valid;
};

/* WMA Lossless emits the previous packet's frames with the submitting
 * packet's timestamps. Advance the delay only after input is accepted. */
static int send_decoder_packet(AVCodecContext *codec, AVPacket *packet, struct packet_delay *delay)
{
    int64_t pts, dts;
    int ret;

    if (!packet || codec->codec_id != AV_CODEC_ID_WMALOSSLESS) return avcodec_send_packet(codec, packet);
    pts = packet->pts;
    dts = packet->dts;
    packet->pts = packet->dts = delay->valid ? delay->pts : pts;
    ret = avcodec_send_packet(codec, packet);
    packet->pts = pts;
    packet->dts = dts;
    if (ret >= 0)
    {
        delay->pts = pts;
        delay->valid = true;
    }
    return ret;
}

struct replay_packet
{
    AVPacket *packet;
    struct replay_packet *next;
};
#endif

struct umeshu_wg_transform
{
    enum umeshu_backend backend;
    bool float_audio;
#ifdef HAVE_FFMPEG
    AVCodecContext *codec;
    struct packet_delay delay;
    AVFrame *frame;
    bool pending, blocked, drain_sent;
    struct wg_media_type saved_input;
    struct replay_packet *history, **history_tail;
    size_t history_bytes;
    unsigned int history_count, delivered;
    uint8_t *surface;
    uint32_t surface_capacity;
    struct umeshu_media_frame native_frame;
#endif
    uint8_t *input_staging;
    uint32_t input_staging_capacity;
#ifndef HAVE_FFMPEG
    uint8_t *output_staging;
    uint32_t output_staging_capacity;
#endif
    UmeshuMediaDecoder *decoder;
    struct wg_transform_attrs attrs;
    struct umeshu_decoder_create_desc create_desc;
    uint8_t *codec_data_copy;
    GUID major;
    struct umeshu_media_format output_fmt;
    MFRatio fps;
    MFRatio par;
    UINT64 output_video_flags;
    bool draining;
    umeshu_guest_media_owner guest_owner;
};

static struct umeshu_wg_transform *get_transform(wg_transform_t handle)
{
    return (struct umeshu_wg_transform *)(ULONG_PTR)handle;
}

static NTSTATUS wg_init_gstreamer_impl(void)
{
    const char *env = getenv("UMESHU_MEDIA_NATIVE");
    if (env && !strcmp(env, "0")) return STATUS_UNSUCCESSFUL;
    if (ensure_media_api()) return STATUS_SUCCESS;
#ifdef HAVE_FFMPEG
    return STATUS_SUCCESS;
#else
    return STATUS_UNSUCCESSFUL;
#endif
}

static NTSTATUS wg_init_gstreamer(void *args)
{
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;
    (void)args;
    if ((status = umeshu_guest_media_get_layout(&layout, 0))) return status;
    return wg_init_gstreamer_impl();
}

static bool is_float_type(const struct wg_media_type *type)
{
    const WAVEFORMATEX *wfx = type->u.audio;
    const WAVEFORMATEXTENSIBLE *ext = type->u.format;
    if (!IsEqualGUID(&type->major, &MFMediaType_Audio) || !wfx || type->format_size < sizeof(*wfx))
        return false;
    return wfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (wfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
           type->format_size >= sizeof(*ext) && IsEqualGUID(&ext->SubFormat, &MFAudioFormat_Float));
}

#ifdef HAVE_FFMPEG
static bool valid_ff_output(const AVCodecContext *ctx, const struct umeshu_media_format *out)
{
    if (ctx->codec_type == AVMEDIA_TYPE_AUDIO)
        return out->codec == UMESHU_CODEC_RAW_AUDIO && (!ctx->sample_rate || !out->sample_rate ||
               out->sample_rate == (unsigned int)ctx->sample_rate) &&
               (g_media_api.convert_audio || !channel_count(ctx) || !out->channels ||
                out->channels == (unsigned int)channel_count(ctx));
    return out->codec == UMESHU_CODEC_RAW_VIDEO;
}

static enum AVCodecID video_codec_id(const MFVIDEOFORMAT *vf, unsigned int native_codec)
{
    const struct AVCodecTag *tags[] = {avformat_get_riff_video_tags(), avformat_get_mov_video_tags(), NULL};
    GUID base = vf->guidFormat;
    base.Data1 = 0;
    if (IsEqualGUID(&vf->guidFormat, &MEDIASUBTYPE_MPEG1Payload) ||
        IsEqualGUID(&vf->guidFormat, &MEDIASUBTYPE_MPEG1Packet)) return AV_CODEC_ID_MPEG1VIDEO;
    if (IsEqualGUID(&vf->guidFormat, &MFVideoFormat_MPEG2)) return AV_CODEC_ID_MPEG2VIDEO;
    if (IsEqualGUID(&vf->guidFormat, &MFVideoFormat_H264_ES)) return AV_CODEC_ID_H264;
    if (!IsEqualGUID(&base, &MFVideoFormat_Base)) return AV_CODEC_ID_NONE;
    switch (native_codec)
    {
    case UMESHU_CODEC_RAW_VIDEO: return AV_CODEC_ID_RAWVIDEO;
    case UMESHU_CODEC_H264: return AV_CODEC_ID_H264;
    case UMESHU_CODEC_HEVC: return AV_CODEC_ID_HEVC;
    case UMESHU_CODEC_VP8: return AV_CODEC_ID_VP8;
    case UMESHU_CODEC_VP9: return AV_CODEC_ID_VP9;
    case UMESHU_CODEC_MPEG4: return AV_CODEC_ID_MPEG4;
    }
    switch (vf->guidFormat.Data1)
    {
    case MAKEFOURCC('V','C','1','S'): case MAKEFOURCC('W','M','V','A'): return AV_CODEC_ID_VC1;
    case MAKEFOURCC('T','H','E','O'): case MAKEFOURCC('t','h','e','o'): return AV_CODEC_ID_THEORA;
    default: return av_codec_get_id(tags, vf->guidFormat.Data1);
    }
}

static bool init_video_params(AVCodecParameters *par, const struct wg_media_type *in,
                              const struct umeshu_media_format *fmt, const uint8_t **extra, size_t *len)
{
    const struct mpeg_video_format *mpeg = in->u.format;
    const MFVIDEOFORMAT *vf = in->u.video;
    unsigned int i;
    if (!vf || in->format_size < sizeof(*vf)) return false;
    par->codec_type = AVMEDIA_TYPE_VIDEO;
    par->codec_id = video_codec_id(vf, fmt->codec);
    par->width = fmt->width;
    par->height = abs(fmt->height);
    par->codec_tag = vf->guidFormat.Data1;
    if (par->codec_id == AV_CODEC_ID_RAWVIDEO)
    {
        par->codec_tag = 0;
        for (i = 0; i < ARRAYSIZE(pixel_types); ++i)
            if (pixel_types[i].abi == fmt->pixel_format) par->format = pixel_types[i].av;
        if (fmt->pixel_format == UMESHU_PIXFMT_YV12)
        {
            par->codec_tag = MAKEFOURCC('Y','V','1','2');
            par->format = AV_PIX_FMT_YUV420P;
        }
        if (par->format == AV_PIX_FMT_NONE) return false;
    }
    else if ((par->codec_id == AV_CODEC_ID_MPEG1VIDEO || par->codec_id == AV_CODEC_ID_MPEG2VIDEO) &&
             in->format_size >= sizeof(*mpeg))
    {
        if (mpeg->sequence_header_count > in->format_size - sizeof(*mpeg)) return false;
        *extra = mpeg->sequence_header;
        /* main.c stores the blob after the fixed header, even when the
         * sequence_header_count member is zero. */
        *len = mpeg->sequence_header_count ? mpeg->sequence_header_count : in->format_size - sizeof(*mpeg);
    }
    else
    {
        *extra = (const uint8_t *)(vf + 1);
        *len = in->format_size - sizeof(*vf);
    }
    return true;
}

static bool init_audio_params(AVCodecParameters *par, const struct wg_media_type *in,
                              const uint8_t **extra, size_t *len)
{
    const struct AVCodecTag *tags[] = {avformat_get_riff_audio_tags(), avformat_get_mov_audio_tags(), NULL};
    const WAVEFORMATEXTENSIBLE *ext = in->u.format;
    const WAVEFORMATEX *w = in->u.audio;
    size_t offset = sizeof(*w), end;
    unsigned int tag, mask = 0;
    if (!w || in->format_size < sizeof(*w) || w->cbSize > in->format_size - sizeof(*w)) return false;
    tag = w->wFormatTag;
    end = sizeof(*w) + w->cbSize;
    if (tag == WAVE_FORMAT_EXTENSIBLE)
    {
        if (end < sizeof(*ext)) return false;
        tag = ext->SubFormat.Data1;
        mask = ext->dwChannelMask;
        offset = sizeof(*ext);
    }
    par->codec_type = AVMEDIA_TYPE_AUDIO;
    par->codec_tag = tag;
    par->codec_id = av_codec_get_id(tags, tag);
    switch (tag)
    {
    case WAVE_FORMAT_MPEG:
        par->codec_id = AV_CODEC_ID_MP2;
        if (end >= sizeof(MPEG1WAVEFORMAT))
        {
            WORD layer = ((const MPEG1WAVEFORMAT *)w)->fwHeadLayer;
            if (layer == 1) par->codec_id = AV_CODEC_ID_MP1;
            if (layer == 4) par->codec_id = AV_CODEC_ID_MP3;
        }
        offset = end;
        break;
    case WAVE_FORMAT_MPEG_HEAAC:
        if (end < sizeof(HEAACWAVEINFO)) return false;
        offset = sizeof(HEAACWAVEINFO);
        par->codec_id = AV_CODEC_ID_AAC;
        break;
    case WAVE_FORMAT_RAW_AAC1: par->codec_id = AV_CODEC_ID_AAC; break;
    case WAVE_FORMAT_OGG_VORBIS_MODE_1: case WAVE_FORMAT_OGG_VORBIS_MODE_2: case WAVE_FORMAT_OGG_VORBIS_MODE_3:
    case WAVE_FORMAT_OGG_VORBIS_MODE_1_PLUS: case WAVE_FORMAT_OGG_VORBIS_MODE_2_PLUS: case WAVE_FORMAT_OGG_VORBIS_MODE_3_PLUS:
        par->codec_id = AV_CODEC_ID_VORBIS; break;
    }
    if (tag == MFAudioFormat_Vorbis.Data1) par->codec_id = AV_CODEC_ID_VORBIS;
    if (tag == WAVE_FORMAT_PCM)
        par->codec_id = av_get_pcm_codec(w->wBitsPerSample == 8 ? AV_SAMPLE_FMT_U8 :
                         w->wBitsPerSample == 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32, 0);
    if (tag == WAVE_FORMAT_PCM && w->wBitsPerSample == 24) par->codec_id = AV_CODEC_ID_PCM_S24LE;
    if (tag == WAVE_FORMAT_IEEE_FLOAT)
        par->codec_id = w->wBitsPerSample == 64 ? AV_CODEC_ID_PCM_F64LE : AV_CODEC_ID_PCM_F32LE;
    par->sample_rate = w->nSamplesPerSec;
    par->bits_per_coded_sample = w->wBitsPerSample;
    par->bit_rate = (int64_t)w->nAvgBytesPerSec * 8;
    par->block_align = w->nBlockAlign;
#if LIBAVUTIL_VERSION_MAJOR >= 58
    if (mask) av_channel_layout_from_mask(&par->ch_layout, mask);
    else av_channel_layout_default(&par->ch_layout, w->nChannels);
#else
    par->channels = w->nChannels;
    par->channel_layout = mask;
#endif
    *extra = (const uint8_t *)w + offset;
    *len = end - offset;
    return true;
}

static AVCodecContext *open_decoder(const AVCodecParameters *par, AVRational time_base)
{
    const AVCodec *codec = avcodec_find_decoder(par->codec_id);
    AVCodecContext *ctx;
    if (!codec || !(ctx = avcodec_alloc_context3(codec))) return NULL;
    ctx->pkt_timebase = time_base;
    if (avcodec_parameters_to_context(ctx, par) < 0 || avcodec_open2(ctx, codec, NULL) < 0)
        avcodec_free_context(&ctx);
    return ctx;
}

static bool open_transform_decoder(struct umeshu_wg_transform *t, const struct wg_media_type *in,
                                   struct umeshu_decoder_create_desc *desc)
{
    AVCodecParameters *par = avcodec_parameters_alloc();
    struct umeshu_media_format *out = &desc->output_format;
    const uint8_t *extra = NULL;
    size_t len = 0;
    bool ok = false;

    if (!par) return false;
    if (IsEqualGUID(&in->major, &MFMediaType_Video))
        ok = init_video_params(par, in, &desc->input_format, &extra, &len);
    else if (IsEqualGUID(&in->major, &MFMediaType_Audio))
        ok = init_audio_params(par, in, &extra, &len);
    if (!ok || len > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE) goto done;
    if (len)
    {
        if (!(par->extradata = av_mallocz(len + AV_INPUT_BUFFER_PADDING_SIZE))) goto done;
        memcpy(par->extradata, extra, len);
        par->extradata_size = len;
    }
    if (!(t->codec = open_decoder(par, wine_time_base))) goto done;
    if (!valid_ff_output(t->codec, out) || !(t->frame = av_frame_alloc()))
        avcodec_free_context(&t->codec);
    if (!out->width) out->width = par->width;
    if (!out->height) out->height = par->height;
    if (!out->sample_rate) out->sample_rate = par->sample_rate;
    if (!out->channels) out->channels = channel_count(par);
done:
    avcodec_parameters_free(&par);
    return !!t->codec;
}

static void pop_history(struct umeshu_wg_transform *t)
{
    struct replay_packet *node = t->history;
    if (!(t->history = node->next)) t->history_tail = &t->history;
    t->history_bytes -= node->packet->size;
    --t->history_count;
    av_packet_free(&node->packet);
    free(node);
}

static void clear_history(struct umeshu_wg_transform *t)
{
    while (t->history) pop_history(t);
    t->delivered = 0;
}

static AVPacket *copy_sample(const struct wg_sample *sample)
{
    AVPacket *packet = av_packet_alloc();
    if (!packet) return NULL;
    if (av_new_packet(packet, sample->size) < 0)
    {
        av_packet_free(&packet);
        return NULL;
    }
    memcpy(packet->data, (const void *)(uintptr_t)sample->data, sample->size);
    packet->pts = sample->flags & WG_SAMPLE_FLAG_HAS_PTS ? sample->pts : AV_NOPTS_VALUE;
    packet->duration = sample->flags & WG_SAMPLE_FLAG_HAS_DURATION ? sample->duration : 0;
    if (sample->flags & WG_SAMPLE_FLAG_SYNC_POINT) packet->flags |= AV_PKT_FLAG_KEY;
    return packet;
}

/* Replay from the last displayed random-access point if AMediaCodec fails
 * after accepting input. Only frames already delivered to Wine are skipped. */
static bool switch_to_ffmpeg(struct umeshu_wg_transform *t)
{
    struct umeshu_decoder_create_desc desc = t->create_desc;
    desc.output_format = t->output_fmt;
    if (!open_transform_decoder(t, &t->saved_input, &desc)) return false;
    g_media_api.decoder_destroy(t->decoder);
    t->decoder = NULL;
    t->backend = UMESHU_BACKEND_FFMPEG;
    t->pending = t->drain_sent = false;
    t->blocked = !!t->history;
    return true;
}

static bool is_recoverable_decode_error(const AVCodecContext *codec, int ret)
{
    if (ret == AVERROR_INVALIDDATA) return true;
    if (ret == AVERROR(EINVAL) && codec &&
        (codec->codec_id == AV_CODEC_ID_MPEG1VIDEO || codec->codec_id == AV_CODEC_ID_MPEG2VIDEO))
        return true;
    return false;
}

static NTSTATUS ff_push(struct umeshu_wg_transform *t, struct wg_transform_push_data_params *params)
{
    const struct wg_sample *sample = params->sample;
    AVPacket *packet;
    int ret;

    if (!sample->data || !sample->size || sample->size > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE)
        return STATUS_INVALID_PARAMETER;
    if (t->history)
    {
        params->result = MF_E_NOTACCEPTING;
        return STATUS_SUCCESS;
    }
    if (!(packet = copy_sample(sample))) return STATUS_NO_MEMORY;
    ret = send_decoder_packet(t->codec, packet, &t->delay);
    av_packet_free(&packet);
    t->blocked = ret == AVERROR(EAGAIN);
    params->result = t->blocked ? MF_E_NOTACCEPTING : S_OK;
    if (ret < 0 && !t->blocked && is_recoverable_decode_error(t->codec, ret))
        return STATUS_SUCCESS;
    return ret < 0 && !t->blocked ? STATUS_UNSUCCESSFUL : STATUS_SUCCESS;
}

static void orient_raw_input(const struct umeshu_wg_transform *t, AVFrame *frame)
{
    int plane;
    if (t->create_desc.input_format.codec != UMESHU_CODEC_RAW_VIDEO ||
        t->create_desc.input_format.height >= 0) return;
    for (plane = 0; plane < 3 && frame->data[plane]; ++plane)
    {
        int rows = plane ? (frame->height + 1u) / 2 : (unsigned int)frame->height;
        frame->data[plane] += (ptrdiff_t)(rows - 1) * frame->linesize[plane];
        frame->linesize[plane] = -frame->linesize[plane];
    }
}

static NTSTATUS ff_read(struct umeshu_wg_transform *t, struct wg_transform_read_data_params *params)
{
    struct umeshu_media_format *out = &t->output_fmt;
    struct wg_sample *sample = params->sample;
    AVFrame *f = t->frame;
    struct wg_format format = {0};
    NTSTATUS status;
    unsigned int i;
    int ret;
    int64_t duration;

    if (!t->pending)
    {
        for (;;)
        {
            ret = avcodec_receive_frame(t->codec, f);
            if (ret >= 0 && t->delivered)
            {
                --t->delivered;
                av_frame_unref(f);
                continue;
            }
            if (ret < 0 && is_recoverable_decode_error(t->codec, ret)) ret = AVERROR(EAGAIN);
            if (ret != AVERROR(EAGAIN)) break;
            if (t->history)
            {
                ret = avcodec_send_packet(t->codec, t->history->packet);
                if (ret < 0 && !is_recoverable_decode_error(t->codec, ret)) return STATUS_UNSUCCESSFUL;
                pop_history(t);
            }
            else if (t->draining && !t->drain_sent)
            {
                if (avcodec_send_packet(t->codec, NULL) < 0) return STATUS_UNSUCCESSFUL;
                t->drain_sent = true;
            }
            else break;
        }
        t->blocked = !!t->history;
        if (ret == AVERROR_EOF || ret == AVERROR(EAGAIN))
        {
            if (ret == AVERROR_EOF)
            {
                avcodec_flush_buffers(t->codec);
                t->delay.valid = false;
                t->draining = t->drain_sent = false;
            }
            sample->size = 0;
            params->result = MF_E_TRANSFORM_NEED_MORE_INPUT;
            return STATUS_SUCCESS;
        }
        if (ret < 0) return STATUS_UNSUCCESSFUL;
        t->pending = true;
        orient_raw_input(t, f);
        if (f->colorspace == AVCOL_SPC_UNSPECIFIED && t->create_desc.color_matrix == UMESHU_COLOR_BT709_LIMITED)
            f->colorspace = AVCOL_SPC_BT709;
        if (f->color_range == AVCOL_RANGE_UNSPECIFIED && t->create_desc.color_matrix == UMESHU_COLOR_BT601_FULL)
            f->color_range = AVCOL_RANGE_JPEG;
        if (out->codec == UMESHU_CODEC_RAW_AUDIO)
        {
            if (!out->channels) out->channels = channel_count(f);
            if (!out->sample_rate) out->sample_rate = f->sample_rate;
        }
        if (out->codec == UMESHU_CODEC_RAW_VIDEO &&
            (out->width != (unsigned int)f->width || abs(out->height) != f->height))
        {
            out->width = f->width;
            out->height = t->output_video_flags & MFVideoFlag_BottomUpLinearRep ? -f->height : f->height;
            if (t->attrs.allow_format_change)
            {
                sample->size = 0;
                params->result = MF_E_TRANSFORM_STREAM_CHANGE;
                return STATUS_SUCCESS;
            }
        }
    }
    duration = frame_duration(f);
    if (out->codec == UMESHU_CODEC_RAW_VIDEO)
    {
        format.major_type = WG_MAJOR_TYPE_VIDEO;
        format.u.video.width = out->width;
        format.u.video.height = out->height;
        for (i = 0; i < ARRAYSIZE(pixel_types); ++i)
            if (pixel_types[i].abi == out->pixel_format) format.u.video.format = pixel_types[i].wg;
        if (!duration && t->fps.Numerator && t->fps.Denominator)
            duration = av_rescale(10000000, t->fps.Denominator, t->fps.Numerator);
    }
    else
    {
        format.major_type = WG_MAJOR_TYPE_AUDIO;
        format.u.audio.channels = out->channels;
        format.u.audio.rate = out->sample_rate;
        format.u.audio.format = t->float_audio ? (out->bits_per_sample == 64 ? WG_AUDIO_FORMAT_F64LE : WG_AUDIO_FORMAT_F32LE) :
            out->bits_per_sample == 32 ? WG_AUDIO_FORMAT_S32LE : out->bits_per_sample == 24 ? WG_AUDIO_FORMAT_S24LE :
            out->bits_per_sample == 8 ? WG_AUDIO_FORMAT_U8 : WG_AUDIO_FORMAT_S16LE;
        if (!duration && f->sample_rate > 0) duration = av_rescale(f->nb_samples, 10000000, f->sample_rate);
    }
    status = convert_frame(f, &format, t->attrs.output_plane_align, sample->stride,
                           (uint8_t *)(uintptr_t)sample->data, sample->max_size, &sample->size);
    if (status == STATUS_BUFFER_TOO_SMALL) return status;
    if (!status)
    {
        sample->flags = f->best_effort_timestamp == AV_NOPTS_VALUE ? 0 : WG_SAMPLE_FLAG_HAS_PTS;
        sample->pts = sample->flags ? f->best_effort_timestamp : 0;
        sample->duration = duration > 0 ? duration : 0;
        if (sample->duration) sample->flags |= WG_SAMPLE_FLAG_HAS_DURATION;
        if (frame_key(f) || f->nb_samples) sample->flags |= WG_SAMPLE_FLAG_SYNC_POINT;
        if (t->attrs.preserve_timestamps && (sample->flags & WG_SAMPLE_FLAG_HAS_PTS))
            sample->flags |= WG_SAMPLE_FLAG_PRESERVE_TIMESTAMPS;
        params->result = S_OK;
    }
    av_frame_unref(f);
    t->pending = false;
    return status;
}
#endif

static NTSTATUS wg_transform_create_impl(struct wg_transform_create_params *params,
                                         const umeshu_guest_layout_v1 *wow64_layout)
{
    struct umeshu_decoder_create_desc desc;
    const uint8_t *codec_data = NULL;
    uint32_t codec_data_len = 0;
    uint32_t color_matrix = UMESHU_COLOR_BT601_LIMITED;
    struct umeshu_wg_transform *t;
    struct umeshu_decoder_create_desc native;
    bool native_input;

    if (wg_init_gstreamer_impl() || !IsEqualGUID(&params->input_type.major, &params->output_type.major))
        return STATUS_UNSUCCESSFUL;
    memset(&desc, 0, sizeof(desc));
    desc.abi_version = UMESHU_MEDIA_ABI_VERSION;
    native_input = parse_wg_media_type(&params->input_type, &desc.input_format, &color_matrix,
                                       &codec_data, &codec_data_len);
    if (!parse_wg_media_type(&params->output_type, &desc.output_format, NULL, NULL, NULL) ||
        (desc.output_format.codec != UMESHU_CODEC_RAW_AUDIO && desc.output_format.codec != UMESHU_CODEC_RAW_VIDEO))
        return STATUS_NOT_SUPPORTED;

    desc.color_matrix = color_matrix;
    desc.codec_data = (uintptr_t)codec_data;
    desc.codec_data_len = codec_data_len;
    native = desc;
#ifdef HAVE_FFMPEG
    native_input = native_input && desc.input_format.codec >= UMESHU_CODEC_RAW_VIDEO &&
                   desc.input_format.codec <= UMESHU_CODEC_MPEG4;
    /* Stage native video so padding, orientation and short-buffer retries
     * have identical semantics on both backends. */
    native.output_format.pixel_format = UMESHU_PIXFMT_NV12;
    if (desc.input_format.codec == UMESHU_CODEC_RAW_VIDEO &&
        desc.input_format.pixel_format != UMESHU_PIXFMT_I420 && desc.input_format.pixel_format != UMESHU_PIXFMT_NV12)
        native.output_format.pixel_format = UMESHU_PIXFMT_BGRA;
    native.output_format.width = desc.input_format.width;
    native.output_format.height = abs(desc.input_format.height);
#endif
    if (!(t = calloc(1, sizeof(*t)))) return STATUS_NO_MEMORY;
    if (native_input && g_media_api.loaded && g_media_api.decoder_create(&native, &t->decoder) == UMESHU_MEDIA_OK)
    {
        t->backend = UMESHU_BACKEND_MEDIACODEC;
#ifdef HAVE_FFMPEG
        t->history_tail = &t->history;
        t->saved_input = params->input_type;
        if (!(t->saved_input.u.format = malloc(t->saved_input.format_size)))
        {
            g_media_api.decoder_destroy(t->decoder);
            free(t);
            return STATUS_NO_MEMORY;
        }
        memcpy(t->saved_input.u.format, params->input_type.u.format, t->saved_input.format_size);
        if (!desc.output_format.width) desc.output_format.width = native.output_format.width;
        if (!desc.output_format.height) desc.output_format.height = native.output_format.height;
#endif
    }
#ifdef HAVE_FFMPEG
    else if (open_transform_decoder(t, &params->input_type, &desc))
        t->backend = UMESHU_BACKEND_FFMPEG;
#endif
    else
    {
        umeshu_diagnostic_send( UMESHU_DIAG_MEDIA_DECODER_FAILED, STATUS_NOT_SUPPORTED, 0,
                                "winegstreamer", IsEqualGUID(&params->input_type.major, &MFMediaType_Video)
                                ? "open_video_decoder" : "open_audio_decoder" );
        free(t);
        return STATUS_NOT_SUPPORTED;
    }
    t->float_audio = is_float_type(&params->output_type);
    t->attrs = params->attrs;
    t->create_desc = desc;
    t->major = params->output_type.major;
    t->create_desc.codec_data = 0;
#ifndef HAVE_FFMPEG
    if (codec_data_len)
    {
        if (!(t->codec_data_copy = malloc(codec_data_len)))
        {
            g_media_api.decoder_destroy(t->decoder);
            free(t);
            return STATUS_NO_MEMORY;
        }
        memcpy(t->codec_data_copy, codec_data, codec_data_len);
        t->create_desc.codec_data = (uintptr_t)t->codec_data_copy;
    }
#endif

    if (IsEqualGUID(&params->output_type.major, &MFMediaType_Video) && params->output_type.u.video)
    {
        t->fps = params->output_type.u.video->videoInfo.FramesPerSecond;
        t->par = params->output_type.u.video->videoInfo.PixelAspectRatio;
        t->output_video_flags = params->output_type.u.video->videoInfo.VideoFlags;
    }
    if (!t->fps.Denominator && IsEqualGUID(&params->input_type.major, &MFMediaType_Video) &&
        params->input_type.u.video)
    {
        t->fps = params->input_type.u.video->videoInfo.FramesPerSecond;
        t->par = params->input_type.u.video->videoInfo.PixelAspectRatio;
    }

#ifndef HAVE_FFMPEG
    if (g_media_api.decoder_get_output_format(t->decoder, &t->output_fmt) != UMESHU_MEDIA_OK)
#endif
        t->output_fmt = desc.output_format;

    if (wow64_layout)
        umeshu_guest_media_owner_bind(&t->guest_owner, wow64_layout);

    params->transform = (wg_transform_t)(ULONG_PTR)t;
    return STATUS_SUCCESS;
}

static NTSTATUS wg_transform_create(void *args)
{
    return wg_transform_create_impl(args, NULL);
}

static NTSTATUS wg_transform_destroy(void *args)
{
    wg_transform_t handle;
    struct umeshu_wg_transform *t;

    memcpy(&handle, args, sizeof(handle));
    t = get_transform(handle);
    if (t)
    {
        if (t->decoder && g_media_api.decoder_destroy)
            g_media_api.decoder_destroy(t->decoder);
#ifdef HAVE_FFMPEG
        clear_history(t);
        free(t->saved_input.u.format);
        free(t->surface);
        av_frame_free(&t->frame);
        avcodec_free_context(&t->codec);
#else
        free(t->output_staging);
#endif
        free(t->input_staging);
        free(t->codec_data_copy);
        free(t);
    }
    return STATUS_SUCCESS;
}

static NTSTATUS wg_transform_get_output_type(void *args)
{
    struct wg_transform_get_output_type_params *params = args;
    struct umeshu_wg_transform *t = get_transform(params->transform);
    struct umeshu_media_format fmt;

    if (!t)
        return STATUS_INVALID_PARAMETER;

#ifndef HAVE_FFMPEG
    if (g_media_api.decoder_get_output_format(t->decoder, &fmt) == UMESHU_MEDIA_OK)
        t->output_fmt = fmt;
#endif
    fmt = t->output_fmt;

    if (IsEqualGUID(&t->major, &MFMediaType_Video))
    {
        MFVIDEOFORMAT *vf;
        uint32_t align = t->attrs.output_plane_align;
        uint32_t abs_h = fmt.height < 0 ? (uint32_t)(-fmt.height) : (uint32_t)fmt.height;
        uint32_t aligned_w = align ? ((fmt.width + align) & ~align) : fmt.width;
        uint32_t aligned_h = align ? ((abs_h + align) & ~align) : abs_h;

        params->media_type.major = MFMediaType_Video;
        if (params->media_type.format_size < sizeof(MFVIDEOFORMAT) || !params->media_type.u.video)
        {
            params->media_type.format_size = (UINT32)sizeof(MFVIDEOFORMAT);
            return STATUS_BUFFER_TOO_SMALL;
        }

        vf = params->media_type.u.video;
        memset(vf, 0, sizeof(*vf));
        vf->dwSize = (DWORD)sizeof(*vf);
        vf->guidFormat = subtype_from_pixel_format(fmt.pixel_format);
        vf->videoInfo.dwWidth = aligned_w;
        vf->videoInfo.dwHeight = aligned_h;
        if (aligned_w != fmt.width || aligned_h != abs_h)
        {
            vf->videoInfo.MinimumDisplayAperture.Area.cx = (LONG)fmt.width;
            vf->videoInfo.MinimumDisplayAperture.Area.cy = (LONG)abs_h;
            vf->videoInfo.GeometricAperture = vf->videoInfo.MinimumDisplayAperture;
            vf->videoInfo.PanScanAperture = vf->videoInfo.MinimumDisplayAperture;
        }
        vf->videoInfo.FramesPerSecond = t->fps;
        vf->videoInfo.PixelAspectRatio = t->par;
        vf->videoInfo.VideoFlags = t->output_video_flags;
        vf->videoInfo.TransferMatrix = t->create_desc.color_matrix == UMESHU_COLOR_BT709_LIMITED ?
                MFVideoTransferMatrix_BT709 : MFVideoTransferMatrix_BT601;
        vf->videoInfo.NominalRange = t->create_desc.color_matrix == UMESHU_COLOR_BT601_FULL ?
                MFNominalRange_0_255 : MFNominalRange_16_235;
        params->media_type.format_size = (UINT32)sizeof(MFVIDEOFORMAT);
        return STATUS_SUCCESS;
    }

    if (IsEqualGUID(&t->major, &MFMediaType_Audio))
    {
        WAVEFORMATEX *wfx;
        uint32_t bps = fmt.bits_per_sample ? fmt.bits_per_sample : 16;

        params->media_type.major = MFMediaType_Audio;
        if (params->media_type.format_size < sizeof(WAVEFORMATEX) || !params->media_type.u.audio)
        {
            params->media_type.format_size = (UINT32)sizeof(WAVEFORMATEX);
            return STATUS_BUFFER_TOO_SMALL;
        }

        wfx = params->media_type.u.audio;
        memset(wfx, 0, sizeof(*wfx));
        wfx->wFormatTag = t->float_audio ? WAVE_FORMAT_IEEE_FLOAT : WAVE_FORMAT_PCM;
        wfx->nChannels = (WORD)fmt.channels;
        wfx->nSamplesPerSec = fmt.sample_rate;
        wfx->wBitsPerSample = (WORD)bps;
        wfx->nBlockAlign = (WORD)((bps * fmt.channels) / 8);
        wfx->nAvgBytesPerSec = wfx->nSamplesPerSec * wfx->nBlockAlign;
        wfx->cbSize = 0;
        params->media_type.format_size = (UINT32)sizeof(WAVEFORMATEX);
        return STATUS_SUCCESS;
    }

    return STATUS_UNSUCCESSFUL;
}

static NTSTATUS wg_transform_set_output_type(void *args)
{
    struct wg_transform_set_output_type_params *params = args;
    struct umeshu_wg_transform *t = get_transform(params->transform);
    struct umeshu_media_format requested;

    if (!t)
        return STATUS_INVALID_PARAMETER;

    if (!parse_wg_media_type(&params->media_type, &requested, NULL, NULL, NULL))
        return STATUS_UNSUCCESSFUL;

    if (!IsEqualGUID(&t->major, &params->media_type.major) ||
        (requested.codec != UMESHU_CODEC_RAW_VIDEO && requested.codec != UMESHU_CODEC_RAW_AUDIO))
        return STATUS_NOT_SUPPORTED;
#ifdef HAVE_FFMPEG
    if (t->codec && !valid_ff_output(t->codec, &requested)) return STATUS_NOT_SUPPORTED;
    if (!requested.width) requested.width = t->output_fmt.width;
    if (!requested.height) requested.height = t->output_fmt.height;
    if (!requested.channels) requested.channels = t->output_fmt.channels;
    if (!requested.sample_rate) requested.sample_rate = t->output_fmt.sample_rate;
    t->output_fmt = requested;
    t->float_audio = is_float_type(&params->media_type);
    if (requested.codec == UMESHU_CODEC_RAW_VIDEO)
        t->output_video_flags = params->media_type.u.video->videoInfo.VideoFlags;
    return STATUS_SUCCESS;
#else
    if (requested.codec == UMESHU_CODEC_RAW_VIDEO)
        t->output_video_flags = params->media_type.u.video->videoInfo.VideoFlags;

    if (requested.codec == t->output_fmt.codec &&
        requested.pixel_format == t->output_fmt.pixel_format &&
        (requested.width == 0 || requested.width == t->output_fmt.width) &&
        (requested.height == 0 || requested.height == t->output_fmt.height))
    {
        return STATUS_SUCCESS;
    }

    /* Reconfigure native decoder with the new requested output format. */
    {
        struct umeshu_decoder_create_desc next_desc = t->create_desc;
        UmeshuMediaDecoder *next_decoder = NULL;
        next_desc.output_format = requested;
        if (g_media_api.decoder_create(&next_desc, &next_decoder) != UMESHU_MEDIA_OK || !next_decoder)
            return STATUS_UNSUCCESSFUL;

        g_media_api.decoder_destroy(t->decoder);
        t->decoder = next_decoder;
        t->create_desc = next_desc;
        t->major = params->media_type.major;
        t->draining = false;
        if (!t->decoder || g_media_api.decoder_get_output_format(t->decoder, &t->output_fmt) != UMESHU_MEDIA_OK)
            t->output_fmt = requested;
    }

    return STATUS_SUCCESS;
#endif
}

static NTSTATUS pack_strided_raw_input(struct umeshu_wg_transform *t,
        const struct wg_sample *in, struct wg_sample *out)
{
    const struct umeshu_media_format *fmt = &t->create_desc.input_format;
    uint32_t w = fmt->width, bpp;
    int32_t signed_h = fmt->height;
    uint32_t h = signed_h < 0 ? (uint32_t)(-(int64_t)signed_h) : (uint32_t)signed_h;
    bool is_nv12, is_yuv420p, src_flip, dst_flip, need_flip;
    uint64_t src_stride, dst_row, src_h, uv_h, src_uv_stride, dst_uv_row;
    uint64_t src_total, dst_total;
    const uint8_t *src;
    uint8_t *dst;

    if (!w || !h || !in->data || in->stride == INT32_MIN)
        return STATUS_INVALID_PARAMETER;
    if (!raw_video_pixel_layout(fmt->pixel_format, &bpp, &is_nv12, &is_yuv420p))
        return STATUS_NOT_SUPPORTED;

    src_flip = in->stride < 0;
    dst_flip = signed_h < 0;
    need_flip = src_flip != dst_flip;
    src_stride = src_flip ? (uint64_t)(-(int64_t)in->stride) : (uint64_t)in->stride;
    dst_row = (uint64_t)w * bpp;
    src_h = (is_nv12 || is_yuv420p) ? (((uint64_t)h + 1) & ~(uint64_t)1) : (uint64_t)h;
    uv_h = ((uint64_t)h + 1) / 2;
    src_uv_stride = is_nv12 ? src_stride : is_yuv420p ? (src_stride + 1) / 2 : 0;
    dst_uv_row = is_nv12 ? (((uint64_t)w + 1) & ~(uint64_t)1) : is_yuv420p ? ((uint64_t)w + 1) / 2 : 0;

    if (src_stride < dst_row || ((is_nv12 || is_yuv420p) && src_uv_stride < dst_uv_row))
        return STATUS_INVALID_PARAMETER;

    src_total = src_stride * src_h;
    dst_total = dst_row * h;
    if (is_nv12)
    {
        src_total += src_uv_stride * uv_h;
        dst_total += dst_uv_row * uv_h;
    }
    else if (is_yuv420p)
    {
        src_total += src_uv_stride * uv_h * 2;
        dst_total += dst_uv_row * uv_h * 2;
    }

    if (src_total > in->max_size || dst_total > UINT32_MAX)
        return STATUS_INVALID_PARAMETER;

    if (dst_total > t->input_staging_capacity)
    {
        uint8_t *buf = realloc(t->input_staging, (size_t)dst_total);
        if (!buf)
            return STATUS_NO_MEMORY;
        t->input_staging = buf;
        t->input_staging_capacity = (uint32_t)dst_total;
    }

    src = (const uint8_t *)(uintptr_t)in->data;
    dst = t->input_staging;
    copy_video_plane(dst, dst_row, src, src_stride, dst_row, h, need_flip);
    if (is_nv12)
    {
        copy_video_plane(dst + dst_row * h, dst_uv_row, src + src_stride * src_h,
                         src_uv_stride, dst_uv_row, uv_h, need_flip);
    }
    else if (is_yuv420p)
    {
        const uint8_t *src_p1 = src + src_stride * src_h;
        const uint8_t *src_p2 = src_p1 + src_uv_stride * uv_h;
        uint8_t *dst_p1 = dst + dst_row * h;
        uint8_t *dst_p2 = dst_p1 + dst_uv_row * uv_h;
        copy_video_plane(dst_p1, dst_uv_row, src_p1, src_uv_stride, dst_uv_row, uv_h, need_flip);
        copy_video_plane(dst_p2, dst_uv_row, src_p2, src_uv_stride, dst_uv_row, uv_h, need_flip);
    }

    *out = *in;
    out->data = (uintptr_t)dst;
    out->size = (uint32_t)dst_total;
    out->max_size = (uint32_t)dst_total;
    out->stride = 0;
    return STATUS_SUCCESS;
}

static NTSTATUS wg_transform_push_data(void *args)
{
    struct wg_transform_push_data_params *params = args;
    struct umeshu_wg_transform *t = get_transform(params->transform);
    struct wg_sample *sample = params->sample;
    struct wg_sample packed_sample;
    struct umeshu_media_packet pkt;
    int32_t rc;

    if (!t || !sample)
        return STATUS_INVALID_PARAMETER;

    if (t->draining)
    {
        params->result = MF_E_NOTACCEPTING;
        return STATUS_SUCCESS;
    }

    if (t->create_desc.input_format.codec == UMESHU_CODEC_RAW_VIDEO && sample->stride != 0)
    {
        NTSTATUS pack_status = pack_strided_raw_input(t, sample, &packed_sample);
        if (pack_status)
            return pack_status;
        sample = &packed_sample;
    }

#ifdef HAVE_FFMPEG
    if (t->backend == UMESHU_BACKEND_FFMPEG)
    {
        struct wg_transform_push_data_params push_params = *params;
        NTSTATUS status;
        push_params.sample = sample;
        status = ff_push(t, &push_params);
        params->result = push_params.result;
        return status;
    }
#endif
    memset(&pkt, 0, sizeof(pkt));
    pkt.data = sample->data;
    pkt.size = sample->size;
    if (sample->flags & WG_SAMPLE_FLAG_SYNC_POINT)
        pkt.flags |= UMESHU_PKT_KEYFRAME;
    if (sample->flags & WG_SAMPLE_FLAG_HAS_PTS)
        pkt.pts_100ns = sample->pts;
    if (sample->flags & WG_SAMPLE_FLAG_HAS_DURATION)
        pkt.duration_100ns = sample->duration;

#ifdef HAVE_FFMPEG
    /* Keep replay memory bounded even if the caller never marks a keyframe. */
    if (!sample->data || !sample->size || sample->size > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE)
        return STATUS_INVALID_PARAMETER;
    if (t->history_count < 512 && t->history_bytes + (uint64_t)sample->size <= 16 * 1024 * 1024)
    {
        struct replay_packet *node = calloc(1, sizeof(*node));
        if (!node) return STATUS_NO_MEMORY;
        if (!(node->packet = copy_sample(sample))) { free(node); return STATUS_NO_MEMORY; }
        rc = g_media_api.decoder_push_packet(t->decoder, &pkt);
        if (rc == UMESHU_MEDIA_OK)
        {
            *t->history_tail = node;
            t->history_tail = &node->next;
            ++t->history_count;
            t->history_bytes += sample->size;
        }
        else { av_packet_free(&node->packet); free(node); }
    }
    else rc = UMESHU_MEDIA_ERR_UNSUPPORTED;
    if (rc < 0 && switch_to_ffmpeg(t)) return ff_push(t, params);
    t->blocked = rc == UMESHU_MEDIA_TRY_AGAIN;
#else
    rc = g_media_api.decoder_push_packet(t->decoder, &pkt);
#endif
    if (rc == UMESHU_MEDIA_OK)
    {
        params->result = S_OK;
        return STATUS_SUCCESS;
    }
    if (rc == UMESHU_MEDIA_TRY_AGAIN)
    {
        params->result = MF_E_NOTACCEPTING;
        return STATUS_SUCCESS;
    }
    return STATUS_UNSUCCESSFUL;
}

#ifdef HAVE_FFMPEG
static NTSTATUS native_read(struct umeshu_wg_transform *t, struct wg_transform_read_data_params *params)
{
    struct umeshu_media_format fmt;
    struct umeshu_media_frame *frame = &t->native_frame;
    struct wg_sample *sample = params->sample;
    struct replay_packet *node, *anchor = NULL;
    struct wg_format output = {.major_type = WG_MAJOR_TYPE_VIDEO};
    uint64_t size, uv_stride;
    unsigned int i;
    AVFrame src = {0};
    NTSTATUS status;
    int rc;

    for (;;)
    {
        if (g_media_api.decoder_get_output_format(t->decoder, &fmt) != UMESHU_MEDIA_OK ||
            fmt.width > INT_MAX / 4 || fmt.height <= 0) goto fallback;
        src.width = fmt.width;
        src.height = fmt.height;
        if (fmt.pixel_format == UMESHU_PIXFMT_NV12)
        {
            src.format = AV_PIX_FMT_NV12;
            src.linesize[0] = fmt.width;
            uv_stride = ((uint64_t)fmt.width + 1) & ~(uint64_t)1;
            src.linesize[1] = uv_stride;
            size = (uint64_t)fmt.width * fmt.height + uv_stride * ((fmt.height + 1u) / 2);
        }
        else
        {
            src.format = AV_PIX_FMT_BGRA;
            src.linesize[0] = fmt.width * 4;
            size = (uint64_t)src.linesize[0] * fmt.height;
        }
        if (!size || size > UINT32_MAX) goto fallback;
        if (t->pending) break;

        if (size > t->surface_capacity)
        {
            uint8_t *surface = realloc(t->surface, size);
            if (!surface) return STATUS_NO_MEMORY;
            t->surface = surface;
            t->surface_capacity = size;
        }
        if (t->draining && !t->drain_sent)
        {
            rc = g_media_api.decoder_drain(t->decoder);
            if (rc < 0) goto fallback;
            t->drain_sent = rc == UMESHU_MEDIA_OK;
        }
        memset(frame, 0, sizeof(*frame));
        frame->data = (uintptr_t)t->surface;
        frame->capacity = t->surface_capacity;
        rc = g_media_api.decoder_read_frame(t->decoder, frame);
        if (rc == UMESHU_MEDIA_TRY_AGAIN || rc == UMESHU_MEDIA_EOS)
        {
            if (rc == UMESHU_MEDIA_EOS)
            {
                clear_history(t);
                t->draining = t->drain_sent = false;
                g_media_api.decoder_flush(t->decoder);
            }
            t->blocked = false;
            sample->size = 0;
            params->result = MF_E_TRANSFORM_NEED_MORE_INPUT;
            return STATUS_SUCCESS;
        }
        if (rc == UMESHU_MEDIA_FORMAT_CHANGED)
        {
            if (g_media_api.decoder_get_output_format(t->decoder, &fmt) != UMESHU_MEDIA_OK || fmt.height <= 0)
                goto fallback;
            t->output_fmt.width = fmt.width;
            t->output_fmt.height = t->output_video_flags & MFVideoFlag_BottomUpLinearRep ? -fmt.height : fmt.height;
            if (!t->attrs.allow_format_change) continue;
            params->result = MF_E_TRANSFORM_STREAM_CHANGE;
            sample->size = 0;
            return STATUS_SUCCESS;
        }
        if (rc != UMESHU_MEDIA_OK || frame->size < size) goto fallback;
        t->blocked = false;
        t->pending = true;
        break;
    }

    src.data[0] = t->surface;
    if (src.format == AV_PIX_FMT_NV12) src.data[1] = src.data[0] + (size_t)src.width * src.height;
    orient_raw_input(t, &src);
    src.colorspace = t->create_desc.color_matrix == UMESHU_COLOR_BT709_LIMITED ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
    src.color_range = t->create_desc.color_matrix == UMESHU_COLOR_BT601_FULL ? AVCOL_RANGE_JPEG : AVCOL_RANGE_MPEG;
    output.u.video.width = t->output_fmt.width;
    output.u.video.height = t->output_fmt.height;
    for (i = 0; i < ARRAYSIZE(pixel_types); ++i)
        if (pixel_types[i].abi == t->output_fmt.pixel_format) output.u.video.format = pixel_types[i].wg;

    status = convert_video(&src, &output, t->attrs.output_plane_align, sample->stride,
                           (uint8_t *)(uintptr_t)sample->data, sample->max_size, &sample->size);
    if (status == STATUS_BUFFER_TOO_SMALL) return status;
    if (status) goto fallback;
    sample->pts = frame->pts_100ns;
    sample->duration = frame->duration_100ns;
    sample->flags = WG_SAMPLE_FLAG_HAS_PTS;
    if (sample->duration) sample->flags |= WG_SAMPLE_FLAG_HAS_DURATION;
    if (frame->flags & UMESHU_PKT_KEYFRAME) sample->flags |= WG_SAMPLE_FLAG_SYNC_POINT;
    if (t->attrs.preserve_timestamps && (sample->flags & WG_SAMPLE_FLAG_HAS_PTS))
        sample->flags |= WG_SAMPLE_FLAG_PRESERVE_TIMESTAMPS;
    if (t->create_desc.input_format.codec == UMESHU_CODEC_RAW_VIDEO && t->history)
        pop_history(t);
    else
    {
        /* MediaCodec timestamps have microsecond resolution. */
        for (node = t->history; node; node = node->next)
            if ((node->packet->flags & AV_PKT_FLAG_KEY) && node->packet->pts != AV_NOPTS_VALUE &&
                node->packet->pts / 10 == frame->pts_100ns / 10)
            {
                if (anchor) { anchor = NULL; break; }
                anchor = node;
            }
        if (anchor)
        {
            while (t->history != anchor) pop_history(t);
            t->delivered = 0;
        }
        ++t->delivered;
    }
    t->pending = false;
    params->result = S_OK;
    return STATUS_SUCCESS;
fallback:
    if (!switch_to_ffmpeg(t)) return STATUS_UNSUCCESSFUL;
    return ff_read(t, params);
}
#endif

#ifndef HAVE_FFMPEG
static NTSTATUS copy_strided_raw_output(const struct umeshu_media_format *fmt,
        const uint8_t *src, uint32_t src_size, struct wg_sample *sample)
{
    uint32_t w = fmt->width, bpp;
    int32_t signed_h = fmt->height;
    uint32_t h = signed_h < 0 ? (uint32_t)(-(int64_t)signed_h) : (uint32_t)signed_h;
    bool is_nv12, is_yuv420p, src_flip, dst_flip, need_flip;
    uint64_t src_stride, dst_stride, row_bytes, dst_h, uv_h, src_uv_stride, dst_uv_stride, uv_row_bytes;
    uint64_t src_total, dst_total;
    uint8_t *dst;

    if (!w || !h || !sample->data || sample->stride == INT32_MIN)
        return STATUS_INVALID_PARAMETER;
    if (!raw_video_pixel_layout(fmt->pixel_format, &bpp, &is_nv12, &is_yuv420p))
        return STATUS_NOT_SUPPORTED;

    src_flip = signed_h < 0;
    dst_flip = sample->stride < 0;
    need_flip = src_flip != dst_flip;
    row_bytes = (uint64_t)w * bpp;
    src_stride = fmt->stride >= row_bytes ? fmt->stride : row_bytes;
    dst_stride = dst_flip ? (uint64_t)(-(int64_t)sample->stride) : (uint64_t)sample->stride;
    dst_h = (is_nv12 || is_yuv420p) ? (((uint64_t)h + 1) & ~(uint64_t)1) : (uint64_t)h;
    uv_h = ((uint64_t)h + 1) / 2;
    uv_row_bytes = is_nv12 ? (((uint64_t)w + 1) & ~(uint64_t)1) : is_yuv420p ? ((uint64_t)w + 1) / 2 : 0;
    src_uv_stride = is_nv12 ? (src_stride >= uv_row_bytes ? src_stride : uv_row_bytes) :
                    is_yuv420p ? (src_stride + 1) / 2 : 0;
    dst_uv_stride = is_nv12 ? dst_stride : is_yuv420p ? (dst_stride + 1) / 2 : 0;

    if (dst_stride < row_bytes || ((is_nv12 || is_yuv420p) && dst_uv_stride < uv_row_bytes))
        return STATUS_INVALID_PARAMETER;

    src_total = src_stride * h;
    dst_total = dst_stride * dst_h;
    if (is_nv12)
    {
        src_total += src_uv_stride * uv_h;
        dst_total += dst_uv_stride * uv_h;
    }
    else if (is_yuv420p)
    {
        src_total += src_uv_stride * uv_h * 2;
        dst_total += dst_uv_stride * uv_h * 2;
    }

    if (dst_total > UINT32_MAX)
        return STATUS_INTEGER_OVERFLOW;
    if (sample->max_size < dst_total)
    {
        sample->size = (uint32_t)dst_total;
        return STATUS_BUFFER_TOO_SMALL;
    }
    if (src_size < src_total)
        return STATUS_UNSUCCESSFUL;

    dst = (uint8_t *)(uintptr_t)sample->data;
    memset(dst, 0, (size_t)dst_total);
    copy_video_plane(dst, dst_stride, src, src_stride, row_bytes, h, need_flip);
    if (is_nv12)
    {
        copy_video_plane(dst + dst_stride * dst_h, dst_uv_stride, src + src_stride * h,
                         src_uv_stride, uv_row_bytes, uv_h, need_flip);
    }
    else if (is_yuv420p)
    {
        const uint8_t *src_p1 = src + src_stride * h;
        const uint8_t *src_p2 = src_p1 + src_uv_stride * uv_h;
        uint8_t *dst_p1 = dst + dst_stride * dst_h;
        uint8_t *dst_p2 = dst_p1 + dst_uv_stride * uv_h;
        copy_video_plane(dst_p1, dst_uv_stride, src_p1, src_uv_stride, uv_row_bytes, uv_h, need_flip);
        copy_video_plane(dst_p2, dst_uv_stride, src_p2, src_uv_stride, uv_row_bytes, uv_h, need_flip);
    }

    sample->size = (uint32_t)dst_total;
    return STATUS_SUCCESS;
}
#endif

static NTSTATUS wg_transform_read_data(void *args)
{
    struct wg_transform_read_data_params *params = args;
    struct umeshu_wg_transform *t = get_transform(params->transform);
    struct wg_sample *sample = params->sample;
#ifndef HAVE_FFMPEG
    struct umeshu_media_frame frame;
    bool use_strided_staging;
    int32_t rc;
#endif

    if (!t || !sample)
        return STATUS_INVALID_PARAMETER;

#ifdef HAVE_FFMPEG
    if (t->backend == UMESHU_BACKEND_FFMPEG) return ff_read(t, params);
    return native_read(t, params);
#else
    use_strided_staging = sample->stride != 0 && IsEqualGUID(&t->major, &MFMediaType_Video);
    if (use_strided_staging && sample->max_size > t->output_staging_capacity)
    {
        uint8_t *buf = realloc(t->output_staging, sample->max_size);
        if (!buf)
            return STATUS_NO_MEMORY;
        t->output_staging = buf;
        t->output_staging_capacity = sample->max_size;
    }

    memset(&frame, 0, sizeof(frame));
    frame.data = use_strided_staging ? (uintptr_t)t->output_staging : sample->data;
    frame.capacity = use_strided_staging ? t->output_staging_capacity : sample->max_size;

    rc = g_media_api.decoder_read_frame(t->decoder, &frame);
    if (rc == UMESHU_MEDIA_FORMAT_CHANGED)
    {
        struct umeshu_media_format fmt;
        if (t->decoder && g_media_api.decoder_get_output_format(t->decoder, &fmt) == UMESHU_MEDIA_OK)
            t->output_fmt = fmt;

        if (t->attrs.allow_format_change)
        {
            sample->size = 0;
            params->result = MF_E_TRANSFORM_STREAM_CHANGE;
            return STATUS_SUCCESS;
        }

        /* Caller does not expect dynamic format changes; try reading the frame directly. */
        memset(&frame, 0, sizeof(frame));
        frame.data = use_strided_staging ? (uintptr_t)t->output_staging : sample->data;
        frame.capacity = use_strided_staging ? t->output_staging_capacity : sample->max_size;
        rc = g_media_api.decoder_read_frame(t->decoder, &frame);
    }

    if (rc == UMESHU_MEDIA_OK)
    {
        if (use_strided_staging)
        {
            NTSTATUS copy_status = copy_strided_raw_output(&t->output_fmt, t->output_staging, frame.size, sample);
            if (copy_status)
                return copy_status;
        }
        else
            sample->size = frame.size;
        sample->pts = frame.pts_100ns;
        sample->duration = frame.duration_100ns;
        sample->flags = WG_SAMPLE_FLAG_HAS_PTS;
        if (frame.duration_100ns)
            sample->flags |= WG_SAMPLE_FLAG_HAS_DURATION;
        if (frame.flags & UMESHU_PKT_KEYFRAME)
            sample->flags |= WG_SAMPLE_FLAG_SYNC_POINT;
        if (t->attrs.preserve_timestamps && (sample->flags & WG_SAMPLE_FLAG_HAS_PTS))
            sample->flags |= WG_SAMPLE_FLAG_PRESERVE_TIMESTAMPS;
        params->result = S_OK;
        return STATUS_SUCCESS;
    }

    if (rc == UMESHU_MEDIA_TRY_AGAIN || rc == UMESHU_MEDIA_EOS)
    {
        if (rc == UMESHU_MEDIA_EOS)
            t->draining = false;
        sample->size = 0;
        params->result = MF_E_TRANSFORM_NEED_MORE_INPUT;
        return STATUS_SUCCESS;
    }

    if (rc == UMESHU_MEDIA_ERR_BUFFER_TOO_SMALL)
    {
        sample->size = frame.size;
        return STATUS_BUFFER_TOO_SMALL;
    }

    sample->size = 0;
    return STATUS_UNSUCCESSFUL;
#endif
}

static NTSTATUS wg_transform_get_status(void *args)
{
    struct wg_transform_get_status_params *params = args;
    struct umeshu_wg_transform *t = get_transform(params->transform);

    if (!t)
        return STATUS_INVALID_PARAMETER;

    params->accepts_input = !t->draining;
#ifdef HAVE_FFMPEG
    if (t->blocked) params->accepts_input = FALSE;
#endif
    return STATUS_SUCCESS;
}

static NTSTATUS wg_transform_drain(void *args)
{
    wg_transform_t handle;
    struct umeshu_wg_transform *t;

    memcpy(&handle, args, sizeof(handle));
    t = get_transform(handle);
    if (!t)
        return STATUS_INVALID_PARAMETER;

    t->draining = true;
#ifdef HAVE_FFMPEG
    return STATUS_SUCCESS; /* Send EOS when read_data has made room. */
#else
    return g_media_api.decoder_drain(t->decoder) == UMESHU_MEDIA_OK ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
#endif
}

static NTSTATUS wg_transform_flush(void *args)
{
    wg_transform_t handle;
    struct umeshu_wg_transform *t;

    memcpy(&handle, args, sizeof(handle));
    t = get_transform(handle);
    if (!t)
        return STATUS_INVALID_PARAMETER;

    t->draining = false;
#ifdef HAVE_FFMPEG
    clear_history(t);
    t->pending = t->blocked = t->drain_sent = false;
    if (t->backend == UMESHU_BACKEND_FFMPEG)
    {
        avcodec_flush_buffers(t->codec);
        t->delay.valid = false;
        av_frame_unref(t->frame);
        return STATUS_SUCCESS;
    }
#endif
    return g_media_api.decoder_flush(t->decoder) == UMESHU_MEDIA_OK ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
}

static NTSTATUS wg_transform_notify_qos(void *args)
{
    (void)args;
    return STATUS_SUCCESS;
}

/* ------------------------------------------------------------------------- */
/* Unix call dispatch */
/* ------------------------------------------------------------------------- */

static NTSTATUS wg_unsupported_stub(void *args)
{
    (void)args;
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS wg_noop_stub(void *args)
{
    (void)args;
    return STATUS_SUCCESS;
}

#ifdef HAVE_FFMPEG

struct media_parser;

/* AVIO has its own lock: av_read_frame holds the demux lock while the PE thread
 * services a read, and disconnect must be able to cancel that read. */
struct media_input
{
    struct media_parser *parser;
    AVFormatContext *format;
    AVIOContext *io;
    int64_t pos;
};

struct queued_packet
{
    AVPacket *packet;
    struct queued_packet *next;
};

struct media_stream
{
    struct media_parser *parser;
    AVStream *av;
    unsigned int number;
    struct wg_format codec_format, current_format;
    AVCodecContext *decoder;
    struct packet_delay delay;
    AVBSFContext *bsf;
    AVFrame *frame;
    struct queued_packet *head, **tail;
    unsigned int queued;
    size_t queued_bytes;
    AVPacket *active;
    struct wg_parser_buffer buffer;
    uint8_t *mpeg_seq_hdr;
    size_t mpeg_seq_hdr_len;
    bool decode_for_splitter;
    bool enabled, discontinuity, draining, need_mpeg_seq_hdr;
    int terminal_status, decode_error;
    /* A synchronous reader may request only one track for an entire movie.
     * Resume a lagging track from a private cursor if its queue fills. */
    bool detached;
    struct media_input cursor;
    uint64_t ordinal, resume_at;
};

struct media_parser
{
    pthread_mutex_t mutex, io_mutex;
    pthread_cond_t read_cond, read_done_cond, io_done_cond;
    unsigned int io_waiters;
    bool output_compressed, sink_connected, read_request, flushing, at_start;
    int64_t file_size, read_offset;
    int pushed_size, read_size;
    uint8_t *read_buf;
    struct media_input input;
    struct media_stream *streams;
    struct media_stream **by_index;
    unsigned int count, index_count;
    int64_t seek_target, stop, first_dts;
    bool eof;
    umeshu_guest_media_owner guest_owner;
};

static struct media_parser *parser_ptr(wg_parser_t handle) { return (void *)(uintptr_t)handle; }
static struct media_stream *stream_ptr(wg_parser_stream_t handle) { return (void *)(uintptr_t)handle; }

static int read_packet(void *opaque, uint8_t *buf, int size)
{
    struct media_input *input = opaque;
    struct media_parser *p = input->parser;
    int ret = AVERROR_EOF;

    pthread_mutex_lock(&p->io_mutex);
    if (p->sink_connected && (!p->file_size || input->pos < p->file_size))
    {
        p->read_request = true;
        p->read_offset = input->pos;
        p->read_buf = buf;
        p->read_size = min(size, 65536);
        pthread_cond_signal(&p->read_cond);
        while (p->read_request && p->sink_connected)
            pthread_cond_wait(&p->read_done_cond, &p->io_mutex);
        if (p->sink_connected && p->pushed_size)
        {
            ret = p->pushed_size;
            if (ret > 0) input->pos += ret;
        }
        p->read_buf = NULL;
    }
    pthread_mutex_unlock(&p->io_mutex);
    return ret;
}

static int64_t seek_input(void *opaque, int64_t offset, int whence)
{
    struct media_input *input = opaque;
    int64_t size = input->parser->file_size, base;

    switch (whence & ~AVSEEK_FORCE)
    {
    case AVSEEK_SIZE: return size;
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = input->pos; break;
    case SEEK_END: if (!size) return AVERROR(ENOSYS); base = size; break;
    default: return AVERROR(EINVAL);
    }
    if (offset < -base || offset > INT64_MAX - base || (size && base + offset > size))
        return AVERROR(EINVAL);
    return input->pos = base + offset;
}

static NTSTATUS wg_parser_get_next_read_offset(void *args)
{
    struct wg_parser_get_next_read_offset_params *params = args;
    struct media_parser *p = parser_ptr(params->parser);
    NTSTATUS status = STATUS_UNSUCCESSFUL;

    pthread_mutex_lock(&p->io_mutex);
    ++p->io_waiters;
    while (p->sink_connected && !p->read_request)
        pthread_cond_wait(&p->read_cond, &p->io_mutex);
    if (p->sink_connected)
    {
        params->offset = p->read_offset;
        params->size = p->read_size;
        status = STATUS_SUCCESS;
    }
    if (!--p->io_waiters)
        pthread_cond_broadcast(&p->io_done_cond);
    pthread_mutex_unlock(&p->io_mutex);
    return status;
}

static NTSTATUS wg_parser_push_data(void *args)
{
    const struct wg_parser_push_data_params *params = args;
    struct media_parser *p = parser_ptr(params->parser);
    NTSTATUS status = STATUS_UNSUCCESSFUL;

    pthread_mutex_lock(&p->io_mutex);
    if (p->read_request && p->sink_connected)
    {
        p->pushed_size = min(params->size, (unsigned int)p->read_size);
        if (p->pushed_size && !params->data) p->pushed_size = AVERROR(EIO);
        else if (p->pushed_size) memcpy(p->read_buf, params->data, p->pushed_size);
        p->read_request = false;
        pthread_cond_signal(&p->read_done_cond);
        status = STATUS_SUCCESS;
    }
    pthread_mutex_unlock(&p->io_mutex);
    return status;
}

static void cancel_reads(struct media_parser *p)
{
    pthread_mutex_lock(&p->io_mutex);
    p->sink_connected = p->read_request = false;
    pthread_cond_broadcast(&p->read_cond);
    pthread_cond_broadcast(&p->read_done_cond);
    pthread_mutex_unlock(&p->io_mutex);
}

static int reject_external_io(AVFormatContext *ctx, AVIOContext **io, const char *url,
                              int flags, AVDictionary **options)
{
    (void)ctx; (void)io; (void)url; (void)flags; (void)options;
    return AVERROR(ENOSYS);
}

static void close_input(struct media_input *input)
{
    avformat_close_input(&input->format);
    if (input->io) av_freep(&input->io->buffer);
    avio_context_free(&input->io);
}

static int open_input(struct media_parser *p, struct media_input *input)
{
    uint8_t *buf;
    int ret = AVERROR(ENOMEM);
    input->parser = p;
    input->pos = 0;
    if (!(buf = av_malloc(32768))) return ret;
    if (!(input->io = avio_alloc_context(buf, 32768, 0, input, read_packet, NULL, seek_input)))
    {
        av_free(buf);
        return ret;
    }
    if ((input->format = avformat_alloc_context()))
    {
        input->format->pb = input->io;
        input->format->flags |= AVFMT_FLAG_CUSTOM_IO;
        input->format->io_open = reject_external_io;
        if ((ret = avformat_open_input(&input->format, NULL, NULL, NULL)) >= 0)
            ret = avformat_find_stream_info(input->format, NULL);
    }
    if (ret < 0) close_input(input);
    return ret;
}

static int open_h264_filter(AVStream *stream, AVBSFContext **bsf)
{
    const AVBitStreamFilter *filter = av_bsf_get_by_name("h264_mp4toannexb");
    int ret;

    if (!filter) return 0;
    if ((ret = av_bsf_alloc(filter, bsf)) < 0) return ret;
    (*bsf)->time_base_in = stream->time_base;
    if ((ret = avcodec_parameters_copy((*bsf)->par_in, stream->codecpar)) < 0 ||
        (ret = av_bsf_init(*bsf)) < 0) av_bsf_free(bsf);
    return ret;
}

static bool init_stream_formats(struct media_stream *s)
{
    AVCodecParameters *par = s->av->codecpar;
    struct wg_format *raw = &s->current_format, *codec = &s->codec_format;
    enum AVCodecID id = par->codec_id;
    unsigned int i;

    if (par->codec_type == AVMEDIA_TYPE_AUDIO)
    {
        raw->major_type = WG_MAJOR_TYPE_AUDIO;
        raw->u.audio.channels = channel_count(par);
        raw->u.audio.channel_mask = channel_mask(par);
        raw->u.audio.rate = par->sample_rate;
        raw->u.audio.format = WG_AUDIO_FORMAT_S16LE;
        *codec = *raw;
        codec->u.audio.bitrate = par->bit_rate;
        codec->u.audio.depth = par->bits_per_coded_sample;
        codec->u.audio.block_align = par->block_align;
        switch (id)
        {
        case AV_CODEC_ID_PCM_U8: codec->u.audio.format = WG_AUDIO_FORMAT_U8; break;
        case AV_CODEC_ID_PCM_S16LE: break;
        case AV_CODEC_ID_PCM_S24LE: codec->u.audio.format = WG_AUDIO_FORMAT_S24LE; break;
        case AV_CODEC_ID_PCM_S32LE: codec->u.audio.format = WG_AUDIO_FORMAT_S32LE; break;
        case AV_CODEC_ID_PCM_F32LE: codec->u.audio.format = WG_AUDIO_FORMAT_F32LE; break;
        case AV_CODEC_ID_PCM_F64LE: codec->u.audio.format = WG_AUDIO_FORMAT_F64LE; break;
        case AV_CODEC_ID_MP1: case AV_CODEC_ID_MP2: case AV_CODEC_ID_MP3:
            codec->major_type = WG_MAJOR_TYPE_AUDIO_MPEG1;
            codec->u.audio.layer = id == AV_CODEC_ID_MP1 ? 1 : id == AV_CODEC_ID_MP2 ? 2 : 3;
            break;
        case AV_CODEC_ID_AAC:
        {
            HEAACWAVEINFO info = {0};
            size_t prefix = sizeof(info) - sizeof(info.wfx);
            codec->major_type = WG_MAJOR_TYPE_AUDIO_MPEG4;
            info.wPayloadType = codec->u.audio.payload_type = !par->extradata_size;
            if (par->extradata_size >= 0 && (size_t)par->extradata_size <= sizeof(codec->u.audio.codec_data) - prefix)
            {
                memcpy(codec->u.audio.codec_data, &info.wPayloadType, prefix);
                if (par->extradata_size) memcpy(codec->u.audio.codec_data + prefix, par->extradata, par->extradata_size);
                codec->u.audio.codec_data_len = prefix + par->extradata_size;
            }
            break;
        }
        case AV_CODEC_ID_WMAV1: case AV_CODEC_ID_WMAV2: case AV_CODEC_ID_WMAPRO: case AV_CODEC_ID_WMALOSSLESS:
            codec->major_type = WG_MAJOR_TYPE_AUDIO_WMA;
            codec->u.audio.version = id == AV_CODEC_ID_WMAV1 ? 1 : id == AV_CODEC_ID_WMAV2 ? 2 :
                                     id == AV_CODEC_ID_WMAPRO ? 3 : 4;
            if (par->extradata_size > 0 && (size_t)par->extradata_size <= sizeof(codec->u.audio.codec_data))
            {
                codec->u.audio.codec_data_len = par->extradata_size;
                memcpy(codec->u.audio.codec_data, par->extradata, par->extradata_size);
            }
            break;
        default: codec->major_type = WG_MAJOR_TYPE_UNKNOWN; break;
        }
    }
    else if (par->codec_type == AVMEDIA_TYPE_VIDEO && !(s->av->disposition & AV_DISPOSITION_ATTACHED_PIC))
    {
        AVRational fps = av_guess_frame_rate(s->parser->input.format, s->av, NULL);
        raw->major_type = WG_MAJOR_TYPE_VIDEO;
        raw->u.video.width = par->width;
        raw->u.video.height = par->height;
        raw->u.video.fps_n = fps.num;
        raw->u.video.fps_d = fps.den ? fps.den : 1;
        /* Prefer NV12 over BGRA to match upstream GStreamer decodebin: media_source
         * exposes YUV types so mfreadwrite inserts the D3D11-aware video_processor
         * when callers request ARGB32 with a DXGI device manager (e.g. Unity). */
        raw->u.video.format = WG_VIDEO_FORMAT_NV12;
        *codec = *raw;
        codec->u.video.format = WG_VIDEO_FORMAT_UNKNOWN;
        switch (id)
        {
        case AV_CODEC_ID_RAWVIDEO:
            for (i = 0; i < ARRAYSIZE(pixel_types); ++i)
                if (pixel_types[i].av != AV_PIX_FMT_NONE && (int)pixel_types[i].av == par->format)
                    codec->u.video.format = pixel_types[i].wg;
            break;
        case AV_CODEC_ID_H264:
            codec->major_type = WG_MAJOR_TYPE_VIDEO_H264;
            codec->u.video.profile = par->profile;
            codec->u.video.level = par->level;
            break;
        case AV_CODEC_ID_MPEG1VIDEO: case AV_CODEC_ID_MPEG2VIDEO:
            codec->major_type = WG_MAJOR_TYPE_VIDEO_MPEG1; break;
        case AV_CODEC_ID_CINEPAK: codec->major_type = WG_MAJOR_TYPE_VIDEO_CINEPAK; break;
        case AV_CODEC_ID_INDEO3: case AV_CODEC_ID_INDEO4: case AV_CODEC_ID_INDEO5:
            codec->major_type = WG_MAJOR_TYPE_VIDEO_INDEO;
            codec->u.video.version = id == AV_CODEC_ID_INDEO3 ? 3 : id == AV_CODEC_ID_INDEO4 ? 4 : 5;
            break;
        case AV_CODEC_ID_WMV1: case AV_CODEC_ID_WMV2: case AV_CODEC_ID_WMV3: case AV_CODEC_ID_VC1:
            codec->major_type = WG_MAJOR_TYPE_VIDEO_WMV;
            codec->u.video.format = id == AV_CODEC_ID_WMV1 ? WG_VIDEO_FORMAT_WMV1 :
                                    id == AV_CODEC_ID_WMV2 ? WG_VIDEO_FORMAT_WMV2 :
                                    id == AV_CODEC_ID_WMV3 ? WG_VIDEO_FORMAT_WMV3 :
                                    par->codec_tag == MAKEFOURCC('W','M','V','A') ? WG_VIDEO_FORMAT_WMVA : WG_VIDEO_FORMAT_WVC1;
            break;
        default: codec->major_type = WG_MAJOR_TYPE_UNKNOWN; break;
        }
        /* Describe the same bitstream framing that the compressed pin delivers. */
        if (id == AV_CODEC_ID_H264 && open_h264_filter(s->av, &s->bsf) >= 0 && s->bsf)
            par = s->bsf->par_out;
        if (par->extradata_size > 0 && (size_t)par->extradata_size <= sizeof(codec->u.video.codec_data))
        {
            codec->u.video.codec_data_len = par->extradata_size;
            memcpy(codec->u.video.codec_data, par->extradata, par->extradata_size);
        }
        av_bsf_free(&s->bsf);
    }
    else return false;
    /* Some codecs (including Vorbis with its Xiph headers) have no wg_format
     * bitstream representation. Keep native PCM and mapped raw video as
     * pass-through, but decode these streams even on a compressed splitter. */
    if (codec->major_type == WG_MAJOR_TYPE_UNKNOWN ||
        (codec->major_type == WG_MAJOR_TYPE_VIDEO && codec->u.video.format == WG_VIDEO_FORMAT_UNKNOWN))
    {
        if (!avcodec_find_decoder(id)) return false;
        *codec = *raw;
        s->decode_for_splitter = true;
    }
    if (s->parser->output_compressed) *raw = *codec;
    return true;
}

static void clear_packets(struct media_stream *s)
{
    struct queued_packet *node;
    while ((node = s->head))
    {
        s->head = node->next;
        av_packet_free(&node->packet);
        free(node);
    }
    s->tail = &s->head;
    s->queued = s->queued_bytes = 0;
    av_packet_free(&s->active);
    if (s->frame) av_frame_unref(s->frame);
    s->delay.valid = false;
    s->draining = false;
    s->terminal_status = s->decode_error = 0;
    s->discontinuity = s->need_mpeg_seq_hdr = true;
}

static void disable_stream(struct media_stream *s)
{
    clear_packets(s);
    avcodec_free_context(&s->decoder);
    av_bsf_free(&s->bsf);
    av_frame_free(&s->frame);
    s->enabled = false;
}

static void close_parser(struct media_parser *p)
{
    unsigned int i;
    for (i = 0; i < p->count; ++i)
    {
        disable_stream(&p->streams[i]);
        close_input(&p->streams[i].cursor);
        free(p->streams[i].mpeg_seq_hdr);
        p->streams[i].mpeg_seq_hdr = NULL;
        p->streams[i].mpeg_seq_hdr_len = 0;
    }
    /* Stream handles can still be returning from copy/release after read
     * cancellation. Retain their shells until reconnect or destruction. */
    free(p->by_index);
    p->by_index = NULL;
    p->count = p->index_count = 0;
    close_input(&p->input);
}

static NTSTATUS wg_parser_create_impl(struct wg_parser_create_params *params,
                                      const umeshu_guest_layout_v1 *wow64_layout)
{
    struct media_parser *p;
    if (wg_init_gstreamer_impl()) return STATUS_UNSUCCESSFUL;
    if (!(p = calloc(1, sizeof(*p)))) return STATUS_NO_MEMORY;
    if (pthread_mutex_init(&p->mutex, NULL)) goto fail;
    if (pthread_mutex_init(&p->io_mutex, NULL)) goto fail_mutex;
    if (pthread_cond_init(&p->read_cond, NULL)) goto fail_io;
    if (pthread_cond_init(&p->read_done_cond, NULL)) goto fail_cond;
    if (pthread_cond_init(&p->io_done_cond, NULL)) goto fail_done_cond;
    p->output_compressed = !!(params->flags & WG_PARSER_CREATE_FLAG_OUTPUT_COMPRESSED);
    if (wow64_layout)
        umeshu_guest_media_owner_bind(&p->guest_owner, wow64_layout);
    params->parser = (wg_parser_t)(uintptr_t)p;
    return STATUS_SUCCESS;
fail_done_cond:
    pthread_cond_destroy(&p->read_done_cond);
fail_cond:
    pthread_cond_destroy(&p->read_cond);
fail_io:
    pthread_mutex_destroy(&p->io_mutex);
fail_mutex:
    pthread_mutex_destroy(&p->mutex);
fail:
    free(p);
    return STATUS_NO_MEMORY;
}

static NTSTATUS wg_parser_create(void *args)
{
    return wg_parser_create_impl(args, NULL);
}

static void cache_mpeg_seq_hdr(struct media_stream *s, const AVPacket *packet);

/* FFmpeg's MPEG-PS demuxer keeps MPEG-1/2 sequence headers (00 00 01 B3)
 * in-band with par->extradata_size == 0. Probe the initial packets so
 * MPEG1VIDEOINFO carries the stream's sequence header as Windows' splitter does. */
static void probe_mpeg_seq_headers(struct media_parser *p)
{
    unsigned int i, missing = 0, read_count;
    AVPacket *packet;

    if (!p->file_size || !p->input.format) return;
    for (i = 0; i < p->count; ++i)
    {
        struct media_stream *s = &p->streams[i];
        enum AVCodecID id = s->av->codecpar->codec_id;
        if ((id == AV_CODEC_ID_MPEG1VIDEO || id == AV_CODEC_ID_MPEG2VIDEO) &&
            !s->codec_format.u.video.codec_data_len)
            ++missing;
    }
    if (!missing || !(packet = av_packet_alloc())) return;

    for (read_count = 0; read_count < 512 && missing && av_read_frame(p->input.format, packet) >= 0; ++read_count)
    {
        struct media_stream *s = (unsigned int)packet->stream_index < p->index_count
                                 ? p->by_index[packet->stream_index] : NULL;
        if (s && packet->dts != AV_NOPTS_VALUE)
        {
            int64_t dts_us = av_rescale_q(packet->dts, s->av->time_base, AV_TIME_BASE_Q);
            if (p->first_dts == AV_NOPTS_VALUE || dts_us < p->first_dts) p->first_dts = dts_us;
        }
        if (s && !s->codec_format.u.video.codec_data_len &&
            (s->av->codecpar->codec_id == AV_CODEC_ID_MPEG1VIDEO ||
             s->av->codecpar->codec_id == AV_CODEC_ID_MPEG2VIDEO))
        {
            cache_mpeg_seq_hdr(s, packet);
            if (s->mpeg_seq_hdr && s->mpeg_seq_hdr_len >= 12)
            {
                size_t copy_len = min(s->mpeg_seq_hdr_len, sizeof(s->codec_format.u.video.codec_data));
                s->codec_format.u.video.codec_data_len = (uint32_t)copy_len;
                memcpy(s->codec_format.u.video.codec_data, s->mpeg_seq_hdr, copy_len);
                if (p->output_compressed)
                {
                    s->current_format.u.video.codec_data_len = (uint32_t)copy_len;
                    memcpy(s->current_format.u.video.codec_data, s->mpeg_seq_hdr, copy_len);
                }
                --missing;
            }
        }
        av_packet_unref(packet);
    }
    av_packet_free(&packet);

    if (read_count)
    {
        int64_t target = 0;
        if (p->first_dts != AV_NOPTS_VALUE && p->first_dts < target)
            target = p->first_dts;
        if (p->input.format->start_time != AV_NOPTS_VALUE && p->input.format->start_time < target)
            target = p->input.format->start_time;
        if (av_seek_frame(p->input.format, -1, target, AVSEEK_FLAG_BACKWARD) < 0)
        {
            int64_t fallback = p->input.format->start_time != AV_NOPTS_VALUE ? p->input.format->start_time : 0;
            if (target == fallback || av_seek_frame(p->input.format, -1, fallback, AVSEEK_FLAG_BACKWARD) < 0)
                p->at_start = false;
        }
    }
}

static NTSTATUS wg_parser_connect(void *args)
{
    const struct wg_parser_connect_params *params = args;
    struct media_parser *p = parser_ptr(params->parser);
    unsigned int i;
    NTSTATUS status = STATUS_UNSUCCESSFUL;
    if (params->file_size > INT64_MAX) return STATUS_INVALID_PARAMETER;
    pthread_mutex_lock(&p->mutex);
    if (p->input.format) goto done;
    free(p->streams);
    p->streams = NULL;
    pthread_mutex_lock(&p->io_mutex);
    p->file_size = params->file_size;
    p->sink_connected = true;
    pthread_mutex_unlock(&p->io_mutex);
    p->seek_target = p->stop = p->first_dts = AV_NOPTS_VALUE;
    p->eof = false;
    p->at_start = true;
    if (open_input(p, &p->input) < 0) goto fail;
    p->index_count = p->input.format->nb_streams;
    if (!(p->streams = calloc(p->index_count, sizeof(*p->streams))) ||
        !(p->by_index = calloc(p->index_count, sizeof(*p->by_index))))
    {
        status = STATUS_NO_MEMORY;
        goto fail;
    }
    for (i = 0; i < p->index_count; ++i)
    {
        struct media_stream *s = &p->streams[p->count];
        s->av = p->input.format->streams[i];
        s->parser = p;
        if (!init_stream_formats(s))
        {
            /* The next stream will reuse this slot. */
            memset(s, 0, sizeof(*s));
            continue;
        }
        s->number = p->count++;
        s->tail = &s->head;
        p->by_index[i] = s;
    }
    if (!p->count) goto fail;
    probe_mpeg_seq_headers(p);
    status = STATUS_SUCCESS;
    goto done;
fail:
    cancel_reads(p);
    close_parser(p);
done:
    pthread_mutex_unlock(&p->mutex);
    return status;
}

static NTSTATUS wg_parser_disconnect(void *args)
{
    wg_parser_t handle;
    struct media_parser *p;
    memcpy(&handle, args, sizeof(handle));
    p = parser_ptr(handle);
    cancel_reads(p);
    pthread_mutex_lock(&p->mutex);
    close_parser(p);
    pthread_mutex_unlock(&p->mutex);
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_destroy(void *args)
{
    wg_parser_t handle;
    struct media_parser *p;
    memcpy(&handle, args, sizeof(handle));
    p = parser_ptr(handle);
    wg_parser_disconnect(args);
    pthread_mutex_lock(&p->io_mutex);
    while (p->io_waiters)
        pthread_cond_wait(&p->io_done_cond, &p->io_mutex);
    pthread_mutex_unlock(&p->io_mutex);
    free(p->streams);
    pthread_cond_destroy(&p->io_done_cond);
    pthread_cond_destroy(&p->read_cond);
    pthread_cond_destroy(&p->read_done_cond);
    pthread_mutex_destroy(&p->io_mutex);
    pthread_mutex_destroy(&p->mutex);
    free(p);
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_get_stream_count(void *args)
{
    struct wg_parser_get_stream_count_params *params = args;
    params->count = parser_ptr(params->parser)->count;
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_get_stream(void *args)
{
    struct wg_parser_get_stream_params *params = args;
    struct media_parser *p = parser_ptr(params->parser);
    if (params->index >= p->count) return STATUS_INVALID_PARAMETER;
    params->stream = (wg_parser_stream_t)(ULONG_PTR)&p->streams[params->index];
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_stream_get_current_format(void *args)
{
    const struct wg_parser_stream_get_current_format_params *params = args;
    struct media_stream *s = stream_ptr(params->stream);
    pthread_mutex_lock(&s->parser->mutex);
    *params->format = s->current_format;
    pthread_mutex_unlock(&s->parser->mutex);
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_stream_get_codec_format(void *args)
{
    const struct wg_parser_stream_get_codec_format_params *params = args;
    *params->format = stream_ptr(params->stream)->codec_format;
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_stream_enable(void *args)
{
    const struct wg_parser_stream_enable_params *params = args;
    struct media_stream *s = stream_ptr(params->stream);
    struct media_parser *p = s->parser;
    NTSTATUS status = STATUS_NOT_SUPPORTED;

    pthread_mutex_lock(&p->mutex);
    disable_stream(s);
    if (!p->input.format) goto done;
    if (!p->output_compressed || s->decode_for_splitter ||
        ((params->format->major_type == WG_MAJOR_TYPE_AUDIO || params->format->major_type == WG_MAJOR_TYPE_VIDEO) &&
         params->format->major_type != s->codec_format.major_type))
    {
        if (!(s->decoder = open_decoder(s->av->codecpar, s->av->time_base)) || !(s->frame = av_frame_alloc()))
            goto done;
    }
    else if (s->av->codecpar->codec_id == AV_CODEC_ID_H264 && open_h264_filter(s->av, &s->bsf) < 0)
        goto done;
    s->current_format = *params->format;
    s->enabled = true;
    status = STATUS_SUCCESS;
done:
    if (status) disable_stream(s);
    pthread_mutex_unlock(&p->mutex);
    return status;
}

static NTSTATUS wg_parser_stream_disable(void *args)
{
    wg_parser_stream_t handle;
    struct media_stream *s;
    memcpy(&handle, args, sizeof(handle));
    s = stream_ptr(handle);
    pthread_mutex_lock(&s->parser->mutex);
    disable_stream(s);
    pthread_mutex_unlock(&s->parser->mutex);
    return STATUS_SUCCESS;
}

/* Limit both the number and aggregate size of packets held for other tracks.
 * No stream consumer waits for another (wm_reader can be single threaded).
 * The exceptional private cursor starts at exactly the same seek and packet
 * ordinal as the shared reader, including for packets with missing timestamps. */
static int next_packet(struct media_stream *s, AVPacket *packet)
{
    struct media_parser *p = s->parser;
    struct media_stream *other;
    struct queued_packet *node;
    int ret;

    if ((node = s->head))
    {
        s->head = node->next;
        if (!s->head) s->tail = &s->head;
        --s->queued;
        s->queued_bytes -= node->packet->size;
        av_packet_move_ref(packet, node->packet);
        av_packet_free(&node->packet);
        free(node);
        return 0;
    }
    if (s->detached)
    {
        if (!s->cursor.format)
        {
            if ((ret = open_input(p, &s->cursor)) < 0) return ret;
            if (p->seek_target != AV_NOPTS_VALUE &&
                (ret = av_seek_frame(s->cursor.format, -1, p->seek_target, AVSEEK_FLAG_BACKWARD)) < 0)
                return ret;
        }
        while ((ret = av_read_frame(s->cursor.format, packet)) >= 0)
        {
            if (packet->stream_index == s->av->index)
            {
                if (!s->resume_at) return 0;
                --s->resume_at;
            }
            av_packet_unref(packet);
        }
        if (ret == AVERROR_EOF && s->cursor.io->error < 0) return s->cursor.io->error;
        return ret;
    }
    if (p->eof) return AVERROR_EOF;
    p->at_start = false;
    while ((ret = av_read_frame(p->input.format, packet)) >= 0)
    {
        other = (unsigned int)packet->stream_index < p->index_count ? p->by_index[packet->stream_index] : NULL;
        if (other && packet->dts != AV_NOPTS_VALUE)
        {
            int64_t dts_us = av_rescale_q(packet->dts, other->av->time_base, AV_TIME_BASE_Q);
            if (p->first_dts == AV_NOPTS_VALUE || dts_us < p->first_dts) p->first_dts = dts_us;
        }
        if (other && !other->detached)
        {
            ++other->ordinal;
            if (other == s) return 0;
            if (other->enabled && !other->terminal_status)
            {
                if (other->queued == 64 || (size_t)packet->size + other->queued_bytes > 8 * 1024 * 1024)
                {
                    other->detached = true;
                    other->resume_at = other->ordinal - 1;
                }
                else
                {
                    if (!(node = calloc(1, sizeof(*node)))) return AVERROR(ENOMEM);
                    if (!(node->packet = av_packet_alloc())) { free(node); return AVERROR(ENOMEM); }
                    other->queued_bytes += packet->size;
                    ++other->queued;
                    av_packet_move_ref(node->packet, packet);
                    *other->tail = node;
                    other->tail = &node->next;
                }
            }
        }
        av_packet_unref(packet);
    }
    if (ret == AVERROR_EOF && p->input.io->error < 0) ret = p->input.io->error;
    p->eof = ret == AVERROR_EOF;
    return ret;
}

static int64_t stream_pts(const struct media_parser *p, AVRational base, int64_t pts)
{
    int64_t origin = p->input.format->start_time;
    if (pts == AV_NOPTS_VALUE) return pts;
    pts = av_rescale_q(pts, base, wine_time_base);
    if (origin != AV_NOPTS_VALUE) pts = av_sat_sub64(pts, av_rescale_q(origin, AV_TIME_BASE_Q, wine_time_base));
    return max(0, pts);
}

static void set_buffer_info(struct media_stream *s, AVRational base, int64_t pts, int64_t duration, bool key)
{
    struct wg_parser_buffer *b = &s->buffer;
    b->stream = s->number;
    b->size = s->active->size;
    b->has_pts = pts != AV_NOPTS_VALUE;
    b->pts = b->has_pts ? stream_pts(s->parser, base, pts) : 0;
    b->has_duration = duration > 0;
    b->duration = b->has_duration ? av_rescale_q(duration, base, wine_time_base) : 0;
    b->discontinuity = s->discontinuity;
    s->discontinuity = false;
    b->delta = !key;
}

static int buffer_frame(struct media_stream *s, AVPacket *output)
{
    AVFrame *f = s->frame;
    uint32_t size;
    int ret;
    int64_t duration = frame_duration(f);
    NTSTATUS status;
    if (convert_frame(f, &s->current_format, 0, 0, NULL, 0, &size) != STATUS_BUFFER_TOO_SMALL ||
        size > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE) return AVERROR(EINVAL);
    if ((ret = av_new_packet(output, size)) < 0) return ret;
    status = convert_frame(f, &s->current_format, 0, 0, output->data, size, &size);
    if (status) return AVERROR(EINVAL);
    if (!duration && f->sample_rate > 0)
        duration = av_rescale_q(f->nb_samples, (AVRational){1, f->sample_rate}, s->av->time_base);
    s->active = output;
    set_buffer_info(s, s->av->time_base, f->best_effort_timestamp, duration, frame_key(f) || f->nb_samples);
    return 0;
}

static const uint8_t *find_mpeg_start_code(const uint8_t *data, size_t size, uint8_t code)
{
    size_t i;
    if (size < 4) return NULL;
    for (i = 0; i + 4 <= size; ++i)
        if (!data[i] && !data[i + 1] && data[i + 2] == 1 && data[i + 3] == code)
            return data + i;
    return NULL;
}

static void cache_mpeg_seq_hdr(struct media_stream *s, const AVPacket *packet)
{
    const uint8_t *start, *p, *end;
    size_t len;
    uint8_t *copy;

    if (!packet->data || packet->size < 12) return;
    if (s->av->codecpar->codec_id != AV_CODEC_ID_MPEG1VIDEO &&
        s->av->codecpar->codec_id != AV_CODEC_ID_MPEG2VIDEO) return;
    start = find_mpeg_start_code(packet->data, (size_t)packet->size, 0xb3);
    if (!start) return;
    end = packet->data + packet->size;
    p = start + 4;
    while (p + 4 <= end)
    {
        if (!p[0] && !p[1] && p[2] == 1)
        {
            if (p[3] == 0xb5) { p += 4; continue; } /* Keep MPEG-2 sequence extension with header. */
            break;
        }
        ++p;
    }
    len = (size_t)(p - start);
    if (len < 12 || len > 512) return;
    if (s->mpeg_seq_hdr_len == len && !memcmp(s->mpeg_seq_hdr, start, len)) return;
    if (!(copy = malloc(len))) return;
    memcpy(copy, start, len);
    free(s->mpeg_seq_hdr);
    s->mpeg_seq_hdr = copy;
    s->mpeg_seq_hdr_len = len;
}

static void prepend_mpeg_seq_hdr(struct media_stream *s, AVPacket *packet)
{
    AVPacket *merged;

    if (!s->need_mpeg_seq_hdr || !packet->data || packet->size <= 0)
        return;
    if (s->av->codecpar->codec_id != AV_CODEC_ID_MPEG1VIDEO &&
        s->av->codecpar->codec_id != AV_CODEC_ID_MPEG2VIDEO)
    {
        s->need_mpeg_seq_hdr = false;
        return;
    }
    if (find_mpeg_start_code(packet->data, (size_t)packet->size, 0xb3))
    {
        s->need_mpeg_seq_hdr = false;
        return;
    }
    if (!s->mpeg_seq_hdr || !s->mpeg_seq_hdr_len) return;
    if ((size_t)packet->size > (size_t)INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE - s->mpeg_seq_hdr_len) return;
    if (!(merged = av_packet_alloc())) return;
    if (av_new_packet(merged, (int)(s->mpeg_seq_hdr_len + (size_t)packet->size)) < 0)
    {
        av_packet_free(&merged);
        return;
    }
    memcpy(merged->data, s->mpeg_seq_hdr, s->mpeg_seq_hdr_len);
    memcpy(merged->data + s->mpeg_seq_hdr_len, packet->data, packet->size);
    av_packet_copy_props(merged, packet);
    av_packet_unref(packet);
    av_packet_move_ref(packet, merged);
    av_packet_free(&merged);
    s->need_mpeg_seq_hdr = false;
}

static int fill_buffer(struct media_stream *s)
{
    AVPacket *packet;
    int ret;

    if (s->active) return 0;
    if (!s->enabled) return AVERROR_EOF;
    if (s->terminal_status) return s->terminal_status;
    if (!(packet = av_packet_alloc())) return AVERROR(ENOMEM);
    for (;;)
    {
        if (s->decoder)
        {
            if (!(ret = avcodec_receive_frame(s->decoder, s->frame)))
            {
                ret = buffer_frame(s, packet);
                av_frame_unref(s->frame);
                break;
            }
            if (is_recoverable_decode_error(s->decoder, ret))
            {
                s->decode_error = ret;
                ret = AVERROR(EAGAIN);
            }
            if (ret != AVERROR(EAGAIN)) break;
        }
        else if (s->bsf)
        {
            if (!(ret = av_bsf_receive_packet(s->bsf, packet))) break;
            if (ret != AVERROR(EAGAIN)) break;
        }
        if (s->draining) { ret = AVERROR_EOF; break; }
        ret = next_packet(s, packet);
        if (ret == AVERROR_EOF) s->draining = true;
        else if (ret < 0) break;
        else
        {
            cache_mpeg_seq_hdr(s, packet);
            prepend_mpeg_seq_hdr(s, packet);
        }
        if (s->decoder) ret = send_decoder_packet(s->decoder, s->draining ? NULL : packet, &s->delay);
        else if (s->bsf) ret = av_bsf_send_packet(s->bsf, s->draining ? NULL : packet);
        else break;
        av_packet_unref(packet);
        if (ret < 0)
        {
            if (!s->decoder || !is_recoverable_decode_error(s->decoder, ret)) break;
            s->decode_error = ret;
        }
    }
    if (ret >= 0 && !s->active)
    {
        s->active = packet;
        set_buffer_info(s, s->bsf ? s->bsf->time_base_out : s->av->time_base,
                        packet->pts, packet->duration, !!(packet->flags & AV_PKT_FLAG_KEY));
    }
    if (packet != s->active) av_packet_free(&packet);
    /* MPEG may need to skip damaged packets after seeking. A decoded frame
     * confirms recovery. Draining without recovery is a decode failure. */
    if (!ret) s->decode_error = 0;
    if (ret == AVERROR_EOF && s->decode_error) ret = s->decode_error;
    if (s->active && s->parser->stop != AV_NOPTS_VALUE && s->buffer.has_pts &&
        s->buffer.pts >= (uint64_t)s->parser->stop)
    {
        av_packet_free(&s->active);
        ret = AVERROR_EOF;
    }
    if (ret < 0) s->terminal_status = ret;
    return ret;
}

static NTSTATUS wg_parser_stream_get_buffer(void *args)
{
    const struct wg_parser_stream_get_buffer_params *params = args;
    struct media_parser *p = parser_ptr(params->parser);
    struct media_stream *s = stream_ptr(params->stream);
    unsigned int i;
    int ret = AVERROR_EOF;
    pthread_mutex_lock(&p->mutex);
    if (!p->input.format) ret = AVERROR(EIO);
    else if (s) ret = fill_buffer(s);
    else for (i = 0; i < p->count; ++i)
    {
        struct media_stream *candidate = &p->streams[i];
        int rc = fill_buffer(candidate);
        if (rc == AVERROR_EOF) continue;
        if (rc < 0) { ret = rc; break; }
        if (!s || (candidate->buffer.has_pts && (!s->buffer.has_pts || candidate->buffer.pts < s->buffer.pts)))
            s = candidate;
        ret = 0;
    }
    if (!ret) *params->buffer = s->buffer;
    pthread_mutex_unlock(&p->mutex);
    return !ret ? STATUS_SUCCESS : ret == AVERROR_EOF ? S_FALSE : STATUS_UNSUCCESSFUL;
}

static NTSTATUS wg_parser_stream_copy_buffer(void *args)
{
    const struct wg_parser_stream_copy_buffer_params *params = args;
    struct media_stream *s = stream_ptr(params->stream);
    NTSTATUS status = STATUS_INVALID_PARAMETER;
    pthread_mutex_lock(&s->parser->mutex);
    if (!s->active) status = VFW_E_WRONG_STATE;
    else if (params->offset <= s->buffer.size && params->size <= s->buffer.size - params->offset &&
        (!params->size || params->data))
    {
        if (params->size) memcpy(params->data, s->active->data + params->offset, params->size);
        status = STATUS_SUCCESS;
    }
    pthread_mutex_unlock(&s->parser->mutex);
    return status;
}

static NTSTATUS wg_parser_stream_release_buffer(void *args)
{
    wg_parser_stream_t handle;
    struct media_stream *s;
    memcpy(&handle, args, sizeof(handle));
    s = stream_ptr(handle);
    pthread_mutex_lock(&s->parser->mutex);
    av_packet_free(&s->active);
    pthread_mutex_unlock(&s->parser->mutex);
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_stream_get_duration(void *args)
{
    struct wg_parser_stream_get_duration_params *params = args;
    struct media_stream *s = stream_ptr(params->stream);
    AVFormatContext *ctx;
    pthread_mutex_lock(&s->parser->mutex);
    ctx = s->parser->input.format;
    if (!ctx) params->duration = 0;
    else if (s->av->duration != AV_NOPTS_VALUE)
        params->duration = av_rescale_q(s->av->duration, s->av->time_base, wine_time_base);
    else if (ctx->duration != AV_NOPTS_VALUE)
        params->duration = av_rescale_q(ctx->duration, AV_TIME_BASE_Q, wine_time_base);
    else params->duration = 0;
    pthread_mutex_unlock(&s->parser->mutex);
    return STATUS_SUCCESS;
}

static NTSTATUS wg_parser_stream_get_tag(void *args)
{
    const struct wg_parser_stream_get_tag_params *params = args;
    struct media_stream *s = stream_ptr(params->stream);
    const AVDictionaryEntry *tag;
    const char *key;
    size_t len;
    NTSTATUS status = STATUS_NOT_FOUND;
    if (params->tag >= WG_PARSER_TAG_COUNT || !params->size) return STATUS_INVALID_PARAMETER;
    key = params->tag == WG_PARSER_TAG_LANGUAGE ? "language" : "title";
    pthread_mutex_lock(&s->parser->mutex);
    if (!s->parser->input.format) tag = NULL;
    else if (!(tag = av_dict_get(s->av->metadata, key, NULL, 0)))
        tag = av_dict_get(s->parser->input.format->metadata, key, NULL, 0);
    if (tag)
    {
        len = strlen(tag->value) + 1;
        if (*params->size < len || !params->buffer) status = STATUS_BUFFER_TOO_SMALL;
        else { memcpy(params->buffer, tag->value, len); status = STATUS_SUCCESS; }
        *params->size = len;
    }
    pthread_mutex_unlock(&s->parser->mutex);
    return status;
}

static NTSTATUS wg_parser_stream_seek(void *args)
{
    const struct wg_parser_stream_seek_params *params = args;
    struct media_parser *p = stream_ptr(params->stream)->parser;
    AVFormatContext *ctx;
    NTSTATUS status = STATUS_SUCCESS;
    int64_t target;
    unsigned int i;

    pthread_mutex_lock(&p->mutex);
    if (!(ctx = p->input.format)) status = STATUS_UNSUCCESSFUL;
    else if (params->start_flags & AM_SEEKING_PositioningBitsMask)
    {
        bool reset_to_start = !params->start_pos && p->at_start;
        target = av_rescale_q(params->start_pos, wine_time_base, AV_TIME_BASE_Q);
        if (ctx->start_time != AV_NOPTS_VALUE)
        {
            if (!params->start_pos)
            {
                /* av_seek_frame searches by DTS, whereas ctx->start_time is the first PTS.
                 * In MPEG-PS/B-frame streams, the initial I-frame and sequence header have
                 * DTS < PTS; seeking to ctx->start_time skips them and lands on a later frame. */
                if (p->first_dts != AV_NOPTS_VALUE && p->first_dts < ctx->start_time)
                    target = p->first_dts > 0 ? 0 : p->first_dts;
                else if (ctx->start_time > 0)
                    target = 0;
                else
                    target = ctx->start_time;
            }
            else
                target = av_sat_add64(target, ctx->start_time);
        }
        p->flushing = true;
        if (!reset_to_start && av_seek_frame(ctx, -1, target, AVSEEK_FLAG_BACKWARD) < 0)
        {
            int64_t fallback = ctx->start_time != AV_NOPTS_VALUE ? ctx->start_time : 0;
            if (params->start_pos || target == fallback ||
                av_seek_frame(ctx, -1, fallback, AVSEEK_FLAG_BACKWARD) < 0)
                status = STATUS_UNSUCCESSFUL;
            else
                target = fallback;
        }
        if (!status)
        {
            p->seek_target = reset_to_start ? AV_NOPTS_VALUE : target;
            p->eof = false;
            for (i = 0; i < p->count; ++i)
            {
                struct media_stream *s = &p->streams[i];
                clear_packets(s);
                close_input(&s->cursor);
                s->detached = false;
                s->ordinal = s->resume_at = 0;
                if (s->decoder) avcodec_flush_buffers(s->decoder);
                if (s->bsf) av_bsf_flush(s->bsf);
            }
        }
        p->flushing = false;
    }
    if (!status && (params->stop_flags & AM_SEEKING_PositioningBitsMask)) p->stop = params->stop_pos;
    pthread_mutex_unlock(&p->mutex);
    return status;
}
#endif /* HAVE_FFMPEG */

const unixlib_entry_t __wine_unix_call_funcs[] =
{
    [unix_wg_init_gstreamer]                    = wg_init_gstreamer,

#ifdef HAVE_FFMPEG
    [unix_wg_parser_create]                     = wg_parser_create,
    [unix_wg_parser_destroy]                    = wg_parser_destroy,

    [unix_wg_parser_connect]                    = wg_parser_connect,
    [unix_wg_parser_disconnect]                 = wg_parser_disconnect,

    [unix_wg_parser_get_next_read_offset]       = wg_parser_get_next_read_offset,
    [unix_wg_parser_push_data]                  = wg_parser_push_data,

    [unix_wg_parser_get_stream_count]           = wg_parser_get_stream_count,
    [unix_wg_parser_get_stream]                 = wg_parser_get_stream,

    [unix_wg_parser_stream_get_current_format]  = wg_parser_stream_get_current_format,
    [unix_wg_parser_stream_get_codec_format]    = wg_parser_stream_get_codec_format,
    [unix_wg_parser_stream_enable]              = wg_parser_stream_enable,
    [unix_wg_parser_stream_disable]             = wg_parser_stream_disable,

    [unix_wg_parser_stream_get_buffer]          = wg_parser_stream_get_buffer,
    [unix_wg_parser_stream_copy_buffer]         = wg_parser_stream_copy_buffer,
    [unix_wg_parser_stream_release_buffer]      = wg_parser_stream_release_buffer,
    [unix_wg_parser_stream_notify_qos]          = wg_noop_stub,

    [unix_wg_parser_stream_get_duration]        = wg_parser_stream_get_duration,
    [unix_wg_parser_stream_get_tag]             = wg_parser_stream_get_tag,
    [unix_wg_parser_stream_seek]                = wg_parser_stream_seek,

#else
    [unix_wg_parser_create]                     = wg_unsupported_stub,
    [unix_wg_parser_destroy]                    = wg_noop_stub,

    [unix_wg_parser_connect]                    = wg_unsupported_stub,
    [unix_wg_parser_disconnect]                 = wg_noop_stub,

    [unix_wg_parser_get_next_read_offset]       = wg_unsupported_stub,
    [unix_wg_parser_push_data]                  = wg_unsupported_stub,

    [unix_wg_parser_get_stream_count]           = wg_unsupported_stub,
    [unix_wg_parser_get_stream]                 = wg_unsupported_stub,

    [unix_wg_parser_stream_get_current_format]  = wg_unsupported_stub,
    [unix_wg_parser_stream_get_codec_format]    = wg_unsupported_stub,
    [unix_wg_parser_stream_enable]              = wg_unsupported_stub,
    [unix_wg_parser_stream_disable]             = wg_unsupported_stub,

    [unix_wg_parser_stream_get_buffer]          = wg_unsupported_stub,
    [unix_wg_parser_stream_copy_buffer]         = wg_unsupported_stub,
    [unix_wg_parser_stream_release_buffer]      = wg_noop_stub,
    [unix_wg_parser_stream_notify_qos]          = wg_noop_stub,

    [unix_wg_parser_stream_get_duration]        = wg_unsupported_stub,
    [unix_wg_parser_stream_get_tag]             = wg_unsupported_stub,
    [unix_wg_parser_stream_seek]                = wg_unsupported_stub,

#endif

    [unix_wg_transform_create]                  = wg_transform_create,
    [unix_wg_transform_destroy]                 = wg_transform_destroy,
    [unix_wg_transform_get_output_type]         = wg_transform_get_output_type,
    [unix_wg_transform_set_output_type]         = wg_transform_set_output_type,

    [unix_wg_transform_push_data]               = wg_transform_push_data,
    [unix_wg_transform_read_data]               = wg_transform_read_data,
    [unix_wg_transform_get_status]              = wg_transform_get_status,
    [unix_wg_transform_drain]                   = wg_transform_drain,
    [unix_wg_transform_flush]                   = wg_transform_flush,
    [unix_wg_transform_notify_qos]              = wg_transform_notify_qos,

    [unix_wg_muxer_create]                      = wg_unsupported_stub,
    [unix_wg_muxer_destroy]                     = wg_noop_stub,
    [unix_wg_muxer_add_stream]                  = wg_unsupported_stub,
    [unix_wg_muxer_start]                       = wg_unsupported_stub,
    [unix_wg_muxer_push_sample]                 = wg_unsupported_stub,
    [unix_wg_muxer_read_data]                   = wg_unsupported_stub,
    [unix_wg_muxer_finalize]                    = wg_unsupported_stub,
};

C_ASSERT(ARRAYSIZE(__wine_unix_call_funcs) == unix_wg_funcs_count);

#ifdef _WIN64

typedef ULONG PTR32;

struct wg_media_type32
{
    GUID major;
    UINT32 format_size;
    PTR32 format;
};

static NTSTATUS wow64_check_transform(wg_transform_t handle, const umeshu_guest_layout_v1 *layout,
                                      struct umeshu_wg_transform **out)
{
    struct umeshu_wg_transform *t = get_transform(handle);
    NTSTATUS status;

    if (!t) return STATUS_INVALID_PARAMETER;
    status = umeshu_guest_media_owner_check(&t->guest_owner, layout);
    if (status) return status;
    if (out) *out = t;
    return STATUS_SUCCESS;
}

static NTSTATUS wow64_wg_init_gstreamer(void *args)
{
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    (void)args;
    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    return wg_init_gstreamer_impl();
}

#ifdef HAVE_FFMPEG
static NTSTATUS wow64_check_parser(wg_parser_t handle, const umeshu_guest_layout_v1 *layout,
                                   struct media_parser **out)
{
    struct media_parser *p = parser_ptr(handle);
    NTSTATUS status;

    if (!p) return STATUS_INVALID_HANDLE;
    status = umeshu_guest_media_owner_check(&p->guest_owner, layout);
    if (status) return status;
    if (out) *out = p;
    return STATUS_SUCCESS;
}

static NTSTATUS wow64_check_stream(wg_parser_stream_t handle, const umeshu_guest_layout_v1 *layout,
                                   struct media_stream **out)
{
    struct media_stream *s = stream_ptr(handle);
    NTSTATUS status;

    if (!s || !s->parser) return STATUS_INVALID_HANDLE;
    status = umeshu_guest_media_owner_check(&s->parser->guest_owner, layout);
    if (status) return status;
    if (out) *out = s;
    return STATUS_SUCCESS;
}

static NTSTATUS wow64_wg_parser_create(void *args)
{
    struct wg_parser_create_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params, args, sizeof(params));
    status = wg_parser_create_impl(&params, &layout);
    memcpy(args, &params, sizeof(params));
    return status;
}

static NTSTATUS wow64_wg_parser_destroy(void *args)
{
    wg_parser_t handle;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&handle, args, sizeof(handle));
    if ((status = wow64_check_parser(handle, &layout, NULL))) return status;
    return wg_parser_destroy(&handle);
}

static NTSTATUS wow64_wg_parser_disconnect(void *args)
{
    wg_parser_t handle;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&handle, args, sizeof(handle));
    if ((status = wow64_check_parser(handle, &layout, NULL))) return status;
    return wg_parser_disconnect(&handle);
}

static NTSTATUS wow64_wg_parser_get_next_read_offset(void *args)
{
    struct wg_parser_get_next_read_offset_params params;
    umeshu_guest_layout_v1 layout, live_layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params, args, sizeof(params));
    if ((status = wow64_check_parser(params.parser, &layout, NULL))) return status;

    status = wg_parser_get_next_read_offset(&params);
    if (!status)
    {
        NTSTATUS live_status = umeshu_guest_media_get_layout(&live_layout, 1);
        if (!live_status)
            live_status = umeshu_guest_media_status_to_nt(
                umeshu_guest_check_instance(&live_layout, layout.instance_id, layout.generation));
        if (live_status) return live_status;
    }
    memcpy(args, &params, sizeof(params));
    return status;
}

static NTSTATUS wow64_wg_parser_get_stream_count(void *args)
{
    struct wg_parser_get_stream_count_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params, args, sizeof(params));
    if ((status = wow64_check_parser(params.parser, &layout, NULL))) return status;
    status = wg_parser_get_stream_count(&params);
    memcpy(args, &params, sizeof(params));
    return status;
}

static NTSTATUS wow64_wg_parser_get_stream(void *args)
{
    struct wg_parser_get_stream_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params, args, sizeof(params));
    if ((status = wow64_check_parser(params.parser, &layout, NULL))) return status;
    status = wg_parser_get_stream(&params);
    memcpy(args, &params, sizeof(params));
    return status;
}

static NTSTATUS wow64_wg_parser_stream_disable(void *args)
{
    wg_parser_stream_t handle;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&handle, args, sizeof(handle));
    if ((status = wow64_check_stream(handle, &layout, NULL))) return status;
    return wg_parser_stream_disable(&handle);
}

static NTSTATUS wow64_wg_parser_stream_release_buffer(void *args)
{
    wg_parser_stream_t handle;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&handle, args, sizeof(handle));
    if ((status = wow64_check_stream(handle, &layout, NULL))) return status;
    return wg_parser_stream_release_buffer(&handle);
}

static NTSTATUS wow64_wg_parser_stream_notify_qos(void *args)
{
    struct wg_parser_stream_notify_qos_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params, args, sizeof(params));
    if ((status = wow64_check_stream(params.stream, &layout, NULL))) return status;
    return STATUS_SUCCESS;
}

static NTSTATUS wow64_wg_parser_stream_get_duration(void *args)
{
    struct wg_parser_stream_get_duration_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params, args, sizeof(params));
    if ((status = wow64_check_stream(params.stream, &layout, NULL))) return status;
    status = wg_parser_stream_get_duration(&params);
    memcpy(args, &params, sizeof(params));
    return status;
}

static NTSTATUS wow64_wg_parser_stream_seek(void *args)
{
    struct wg_parser_stream_seek_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params, args, sizeof(params));
    if ((status = wow64_check_stream(params.stream, &layout, NULL))) return status;
    status = wg_parser_stream_seek(&params);
    memcpy(args, &params, sizeof(params));
    return status;
}

static NTSTATUS wow64_wg_parser_connect(void *args)
{
    struct
    {
        wg_parser_t parser;
        PTR32 uri;
        UINT64 file_size;
    } params32;
    umeshu_guest_layout_v1 layout;
    const WCHAR *uri_ptr = NULL;
    struct wg_parser_connect_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_parser(params32.parser, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_wstr32(&layout, params32.uri, 1,
                                           UMESHU_GUEST_MEDIA_MAX_WSTR_CHARS, &uri_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.parser = params32.parser;
    params.uri = uri_ptr;
    params.file_size = params32.file_size;

    return wg_parser_connect(&params);
}

static NTSTATUS wow64_wg_parser_push_data(void *args)
{
    struct
    {
        wg_parser_t parser;
        PTR32 data;
        UINT32 size;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *data_ptr = NULL;
    struct wg_parser_push_data_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_parser(params32.parser, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_buffer32(&layout, params32.data, params32.size, 1, &data_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.parser = params32.parser;
    params.data = data_ptr;
    params.size = params32.size;

    return wg_parser_push_data(&params);
}

static NTSTATUS wow64_wg_parser_stream_get_current_format(void *args)
{
    struct
    {
        wg_parser_stream_t stream;
        PTR32 format;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *format_ptr = NULL;
    struct wg_parser_stream_get_current_format_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_stream(params32.stream, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_required32(&layout, params32.format, sizeof(struct wg_format), &format_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.stream = params32.stream;
    params.format = format_ptr;

    return wg_parser_stream_get_current_format(&params);
}

static NTSTATUS wow64_wg_parser_stream_get_codec_format(void *args)
{
    struct
    {
        wg_parser_stream_t stream;
        PTR32 format;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *format_ptr = NULL;
    struct wg_parser_stream_get_codec_format_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_stream(params32.stream, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_required32(&layout, params32.format, sizeof(struct wg_format), &format_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.stream = params32.stream;
    params.format = format_ptr;

    return wg_parser_stream_get_codec_format(&params);
}

static NTSTATUS wow64_wg_parser_stream_enable(void *args)
{
    struct
    {
        wg_parser_stream_t stream;
        PTR32 format;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *format_ptr = NULL;
    struct wg_parser_stream_enable_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_stream(params32.stream, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_required32(&layout, params32.format, sizeof(struct wg_format), &format_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.stream = params32.stream;
    params.format = format_ptr;

    return wg_parser_stream_enable(&params);
}

static NTSTATUS wow64_wg_parser_stream_get_buffer(void *args)
{
    struct
    {
        wg_parser_t parser;
        wg_parser_stream_t stream;
        PTR32 buffer;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *buffer_ptr = NULL;
    struct wg_parser_stream_get_buffer_params params;
    struct wg_parser_buffer buffer;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_parser(params32.parser, &layout, NULL))) return status;
    if (params32.stream && (status = wow64_check_stream(params32.stream, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_required32(&layout, params32.buffer, sizeof(buffer), &buffer_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.parser = params32.parser;
    params.stream = params32.stream;
    params.buffer = &buffer;
    status = wg_parser_stream_get_buffer(&params);
    if (!status) memcpy(buffer_ptr, &buffer, sizeof(buffer));
    return status;
}

static NTSTATUS wow64_wg_parser_stream_copy_buffer(void *args)
{
    struct
    {
        wg_parser_stream_t stream;
        PTR32 data;
        UINT32 offset;
        UINT32 size;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *data_ptr = NULL;
    struct wg_parser_stream_copy_buffer_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_stream(params32.stream, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_buffer32(&layout, params32.data, params32.size, 0, &data_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.stream = params32.stream;
    params.data = data_ptr;
    params.offset = params32.offset;
    params.size = params32.size;
    return wg_parser_stream_copy_buffer(&params);
}

static NTSTATUS wow64_wg_parser_stream_get_tag(void *args)
{
    struct
    {
        wg_parser_stream_t stream;
        wg_parser_tag tag;
        PTR32 buffer;
        PTR32 size;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *size_ptr = NULL, *buffer_ptr = NULL;
    UINT32 *host_size;
    struct wg_parser_stream_get_tag_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_stream(params32.stream, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_required32(&layout, params32.size, sizeof(UINT32), &size_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
    host_size = size_ptr;

    gst = umeshu_guest_media_decode_buffer32(&layout, params32.buffer, *host_size, 1, &buffer_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    params.stream = params32.stream;
    params.tag = params32.tag;
    params.buffer = buffer_ptr;
    params.size = host_size;

    return wg_parser_stream_get_tag(&params);
}

#endif

static NTSTATUS wow64_decode_sample_input(const umeshu_guest_layout_v1 *layout,
                                          const struct umeshu_wg_transform *t,
                                          struct wg_sample *sample)
{
    void *host_ptr = NULL;
    enum umeshu_guest_status gst;

    if (t->create_desc.input_format.codec == UMESHU_CODEC_RAW_VIDEO && sample->stride != 0)
    {
        const struct umeshu_media_format *fmt = &t->create_desc.input_format;
        uint32_t bpp = 0, req_bytes = 0;
        bool is_nv12 = false, is_yuv420p = false;
        uint64_t span_len;
        NTSTATUS status;

        if (!raw_video_pixel_layout(fmt->pixel_format, &bpp, &is_nv12, &is_yuv420p))
            return STATUS_NOT_SUPPORTED;
        status = umeshu_guest_media_video_span_bytes(fmt->width, fmt->height, bpp,
                                                     is_nv12 ? 1 : 0, is_yuv420p ? 1 : 0,
                                                     0, sample->stride, &req_bytes);
        if (status) return status;
        if (req_bytes > sample->max_size) return STATUS_INVALID_PARAMETER;
        if (sample->size > sample->max_size) return STATUS_INVALID_PARAMETER;

        span_len = sample->size > req_bytes ? (uint64_t)sample->size : (uint64_t)req_bytes;
        gst = umeshu_guest_media_decode_required32(layout, sample->data, span_len, &host_ptr);
        if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
        sample->data = (uint64_t)(uintptr_t)host_ptr;
        return STATUS_SUCCESS;
    }

    if (sample->max_size && sample->size > sample->max_size)
        return STATUS_INVALID_PARAMETER;
    if (!sample->size)
    {
        if (sample->data)
        {
            gst = umeshu_guest_media_decode_required32(layout, sample->data, 1, &host_ptr);
            if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
        }
        sample->data = 0;
        return STATUS_SUCCESS;
    }

    gst = umeshu_guest_media_decode_required32(layout, sample->data, sample->size, &host_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
    sample->data = (uint64_t)(uintptr_t)host_ptr;
    return STATUS_SUCCESS;
}

static NTSTATUS wow64_decode_sample_output(const umeshu_guest_layout_v1 *layout,
                                           const struct umeshu_wg_transform *t,
                                           struct wg_sample *sample)
{
    void *host_ptr = NULL;
    enum umeshu_guest_status gst;

    if (sample->stride == INT32_MIN)
        return STATUS_INVALID_PARAMETER;

    if (sample->stride != 0 && IsEqualGUID(&t->major, &MFMediaType_Video) &&
        t->output_fmt.width && t->output_fmt.height)
    {
        uint32_t bpp = 0, req_bytes = 0;
        bool is_nv12 = false, is_yuv420p = false;

        if (raw_video_pixel_layout(t->output_fmt.pixel_format, &bpp, &is_nv12, &is_yuv420p))
        {
            NTSTATUS status = umeshu_guest_media_video_span_bytes(
                t->output_fmt.width, t->output_fmt.height, bpp,
                is_nv12 ? 1 : 0, is_yuv420p ? 1 : 0,
                t->attrs.output_plane_align, sample->stride, &req_bytes);
            if (status) return status;
        }
    }

    if (!sample->max_size)
    {
        if (sample->data)
        {
            gst = umeshu_guest_media_decode_required32(layout, sample->data, 1, &host_ptr);
            if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
        }
        sample->data = 0;
        return STATUS_SUCCESS;
    }

    gst = umeshu_guest_media_decode_required32(layout, sample->data, sample->max_size, &host_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
    sample->data = (uint64_t)(uintptr_t)host_ptr;
    return STATUS_SUCCESS;
}

static NTSTATUS wow64_wg_transform_create(void *args)
{
    struct
    {
        wg_transform_t transform;
        struct wg_media_type32 input_type;
        struct wg_media_type32 output_type;
        struct wg_transform_attrs attrs;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *in_fmt_ptr = NULL, *out_fmt_ptr = NULL;
    struct wg_transform_create_params params;
    enum umeshu_guest_status gst;
    NTSTATUS ret;

    if ((ret = umeshu_guest_media_get_layout(&layout, 1))) return ret;
    memcpy(&params32, args, sizeof(params32));
    if ((gst = umeshu_guest_media_decode_buffer32(&layout, params32.input_type.format,
                                                  params32.input_type.format_size, 1,
                                                  &in_fmt_ptr)) != UMESHU_GUEST_OK ||
        (gst = umeshu_guest_media_decode_buffer32(&layout, params32.output_type.format,
                                                  params32.output_type.format_size, 1,
                                                  &out_fmt_ptr)) != UMESHU_GUEST_OK)
        return umeshu_guest_media_status_to_nt(gst);

    memset(&params, 0, sizeof(params));
    params.input_type.major = params32.input_type.major;
    params.input_type.format_size = params32.input_type.format_size;
    params.input_type.u.format = in_fmt_ptr;
    params.output_type.major = params32.output_type.major;
    params.output_type.format_size = params32.output_type.format_size;
    params.output_type.u.format = out_fmt_ptr;
    params.attrs = params32.attrs;

    ret = wg_transform_create_impl(&params, &layout);
    params32.transform = params.transform;
    memcpy(args, &params32.transform, sizeof(params32.transform));
    return ret;
}

static NTSTATUS wow64_wg_transform_destroy(void *args)
{
    wg_transform_t handle;
    umeshu_guest_layout_v1 layout;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&handle, args, sizeof(handle));
    if (!handle) return STATUS_SUCCESS;
    if ((status = wow64_check_transform(handle, &layout, NULL))) return status;
    return wg_transform_destroy(&handle);
}

static NTSTATUS wow64_wg_transform_get_output_type(void *args)
{
    struct
    {
        wg_transform_t transform;
        struct wg_media_type32 media_type;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *fmt_ptr = NULL;
    struct wg_transform_get_output_type_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_transform(params32.transform, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_buffer32(&layout, params32.media_type.format,
                                             params32.media_type.format_size, 1, &fmt_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    memset(&params, 0, sizeof(params));
    params.transform = params32.transform;
    params.media_type.major = params32.media_type.major;
    params.media_type.format_size = params32.media_type.format_size;
    params.media_type.u.format = fmt_ptr;

    status = wg_transform_get_output_type(&params);
    params32.media_type.major = params.media_type.major;
    params32.media_type.format_size = params.media_type.format_size;
    memcpy(args, &params32, sizeof(params32));
    return status;
}

static NTSTATUS wow64_wg_transform_set_output_type(void *args)
{
    struct
    {
        wg_transform_t transform;
        struct wg_media_type32 media_type;
    } params32;
    umeshu_guest_layout_v1 layout;
    void *fmt_ptr = NULL;
    struct wg_transform_set_output_type_params params;
    enum umeshu_guest_status gst;
    NTSTATUS status;

    if ((status = umeshu_guest_media_get_layout(&layout, 1))) return status;
    memcpy(&params32, args, sizeof(params32));
    if ((status = wow64_check_transform(params32.transform, &layout, NULL))) return status;
    gst = umeshu_guest_media_decode_buffer32(&layout, params32.media_type.format,
                                             params32.media_type.format_size, 1, &fmt_ptr);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);

    memset(&params, 0, sizeof(params));
    params.transform = params32.transform;
    params.media_type.major = params32.media_type.major;
    params.media_type.format_size = params32.media_type.format_size;
    params.media_type.u.format = fmt_ptr;

    return wg_transform_set_output_type(&params);
}

static NTSTATUS wow64_wg_transform_push_data(void *args)
{
    struct
    {
        wg_transform_t transform;
        PTR32 sample;
        HRESULT result;
    } params32;
    umeshu_guest_layout_v1 layout;
    struct umeshu_wg_transform *t = NULL;
    void *sample_host = NULL;
    struct wg_transform_push_data_params params;
    struct wg_sample sample;
    enum umeshu_guest_status gst;
    NTSTATUS ret;

    if ((ret = umeshu_guest_media_get_layout(&layout, 1))) return ret;
    memcpy(&params32, args, sizeof(params32));
    if ((ret = wow64_check_transform(params32.transform, &layout, &t))) return ret;
    if (!params32.sample) return STATUS_INVALID_PARAMETER;

    gst = umeshu_guest_media_decode_required32(&layout, params32.sample, sizeof(sample), &sample_host);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
    memcpy(&sample, sample_host, sizeof(sample));

    if ((ret = wow64_decode_sample_input(&layout, t, &sample))) return ret;

    memset(&params, 0, sizeof(params));
    params.transform = params32.transform;
    params.sample = &sample;

    ret = wg_transform_push_data(&params);
    params32.result = params.result;
    memcpy(args, &params32, sizeof(params32));
    return ret;
}

static NTSTATUS wow64_wg_transform_read_data(void *args)
{
    struct
    {
        wg_transform_t transform;
        PTR32 sample;
        HRESULT result;
    } params32;
    umeshu_guest_layout_v1 layout;
    struct umeshu_wg_transform *t = NULL;
    void *sample_host = NULL;
    struct wg_transform_read_data_params params;
    struct wg_sample sample;
    enum umeshu_guest_status gst;
    NTSTATUS ret;

    if ((ret = umeshu_guest_media_get_layout(&layout, 1))) return ret;
    memcpy(&params32, args, sizeof(params32));
    if ((ret = wow64_check_transform(params32.transform, &layout, &t))) return ret;
    if (!params32.sample) return STATUS_INVALID_PARAMETER;

    gst = umeshu_guest_media_decode_required32(&layout, params32.sample, sizeof(sample), &sample_host);
    if (gst != UMESHU_GUEST_OK) return umeshu_guest_media_status_to_nt(gst);
    memcpy(&sample, sample_host, sizeof(sample));

    if ((ret = wow64_decode_sample_output(&layout, t, &sample))) return ret;

    memset(&params, 0, sizeof(params));
    params.transform = params32.transform;
    params.sample = &sample;

    ret = wg_transform_read_data(&params);
    if (!ret || ret == STATUS_BUFFER_TOO_SMALL)
    {
        BYTE *out = sample_host;
        memcpy(out + offsetof(struct wg_sample, pts), &sample.pts, sizeof(sample.pts));
        memcpy(out + offsetof(struct wg_sample, duration), &sample.duration, sizeof(sample.duration));
        memcpy(out + offsetof(struct wg_sample, flags), &sample.flags, sizeof(sample.flags));
        memcpy(out + offsetof(struct wg_sample, size), &sample.size, sizeof(sample.size));
    }
    params32.result = params.result;
    memcpy(args, &params32, sizeof(params32));
    return ret;
}

static NTSTATUS wow64_wg_transform_get_status(void *args)
{
    struct wg_transform_get_status_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS ret;

    if ((ret = umeshu_guest_media_get_layout(&layout, 1))) return ret;
    memcpy(&params, args, sizeof(params));
    if ((ret = wow64_check_transform(params.transform, &layout, NULL))) return ret;
    ret = wg_transform_get_status(&params);
    memcpy(args, &params, sizeof(params));
    return ret;
}

static NTSTATUS wow64_wg_transform_drain(void *args)
{
    wg_transform_t handle;
    umeshu_guest_layout_v1 layout;
    NTSTATUS ret;

    if ((ret = umeshu_guest_media_get_layout(&layout, 1))) return ret;
    memcpy(&handle, args, sizeof(handle));
    if ((ret = wow64_check_transform(handle, &layout, NULL))) return ret;
    return wg_transform_drain(&handle);
}

static NTSTATUS wow64_wg_transform_flush(void *args)
{
    wg_transform_t handle;
    umeshu_guest_layout_v1 layout;
    NTSTATUS ret;

    if ((ret = umeshu_guest_media_get_layout(&layout, 1))) return ret;
    memcpy(&handle, args, sizeof(handle));
    if ((ret = wow64_check_transform(handle, &layout, NULL))) return ret;
    return wg_transform_flush(&handle);
}

static NTSTATUS wow64_wg_transform_notify_qos(void *args)
{
    struct wg_transform_notify_qos_params params;
    umeshu_guest_layout_v1 layout;
    NTSTATUS ret;

    if ((ret = umeshu_guest_media_get_layout(&layout, 1))) return ret;
    memcpy(&params, args, sizeof(params));
    if ((ret = wow64_check_transform(params.transform, &layout, NULL))) return ret;
    return wg_transform_notify_qos(&params);
}

const unixlib_entry_t __wine_unix_call_wow64_funcs[] =
{
    [unix_wg_init_gstreamer]                    = wow64_wg_init_gstreamer,

#ifdef HAVE_FFMPEG
    [unix_wg_parser_create]                     = wow64_wg_parser_create,
    [unix_wg_parser_destroy]                    = wow64_wg_parser_destroy,

    [unix_wg_parser_connect]                    = wow64_wg_parser_connect,
    [unix_wg_parser_disconnect]                 = wow64_wg_parser_disconnect,

    [unix_wg_parser_get_next_read_offset]       = wow64_wg_parser_get_next_read_offset,
    [unix_wg_parser_push_data]                  = wow64_wg_parser_push_data,

    [unix_wg_parser_get_stream_count]           = wow64_wg_parser_get_stream_count,
    [unix_wg_parser_get_stream]                 = wow64_wg_parser_get_stream,

    [unix_wg_parser_stream_get_current_format]  = wow64_wg_parser_stream_get_current_format,
    [unix_wg_parser_stream_get_codec_format]    = wow64_wg_parser_stream_get_codec_format,
    [unix_wg_parser_stream_enable]              = wow64_wg_parser_stream_enable,
    [unix_wg_parser_stream_disable]             = wow64_wg_parser_stream_disable,

    [unix_wg_parser_stream_get_buffer]          = wow64_wg_parser_stream_get_buffer,
    [unix_wg_parser_stream_copy_buffer]         = wow64_wg_parser_stream_copy_buffer,
    [unix_wg_parser_stream_release_buffer]      = wow64_wg_parser_stream_release_buffer,
    [unix_wg_parser_stream_notify_qos]          = wow64_wg_parser_stream_notify_qos,

    [unix_wg_parser_stream_get_duration]        = wow64_wg_parser_stream_get_duration,
    [unix_wg_parser_stream_get_tag]             = wow64_wg_parser_stream_get_tag,
    [unix_wg_parser_stream_seek]                = wow64_wg_parser_stream_seek,

#else
    [unix_wg_parser_create]                     = wg_unsupported_stub,
    [unix_wg_parser_destroy]                    = wg_noop_stub,

    [unix_wg_parser_connect]                    = wg_unsupported_stub,
    [unix_wg_parser_disconnect]                 = wg_noop_stub,

    [unix_wg_parser_get_next_read_offset]       = wg_unsupported_stub,
    [unix_wg_parser_push_data]                  = wg_unsupported_stub,

    [unix_wg_parser_get_stream_count]           = wg_unsupported_stub,
    [unix_wg_parser_get_stream]                 = wg_unsupported_stub,

    [unix_wg_parser_stream_get_current_format]  = wg_unsupported_stub,
    [unix_wg_parser_stream_get_codec_format]    = wg_unsupported_stub,
    [unix_wg_parser_stream_enable]              = wg_unsupported_stub,
    [unix_wg_parser_stream_disable]             = wg_unsupported_stub,

    [unix_wg_parser_stream_get_buffer]          = wg_unsupported_stub,
    [unix_wg_parser_stream_copy_buffer]         = wg_unsupported_stub,
    [unix_wg_parser_stream_release_buffer]      = wg_noop_stub,
    [unix_wg_parser_stream_notify_qos]          = wg_noop_stub,

    [unix_wg_parser_stream_get_duration]        = wg_unsupported_stub,
    [unix_wg_parser_stream_get_tag]             = wg_unsupported_stub,
    [unix_wg_parser_stream_seek]                = wg_unsupported_stub,

#endif

    [unix_wg_transform_create]                  = wow64_wg_transform_create,
    [unix_wg_transform_destroy]                 = wow64_wg_transform_destroy,
    [unix_wg_transform_get_output_type]         = wow64_wg_transform_get_output_type,
    [unix_wg_transform_set_output_type]         = wow64_wg_transform_set_output_type,

    [unix_wg_transform_push_data]               = wow64_wg_transform_push_data,
    [unix_wg_transform_read_data]               = wow64_wg_transform_read_data,
    [unix_wg_transform_get_status]              = wow64_wg_transform_get_status,
    [unix_wg_transform_drain]                   = wow64_wg_transform_drain,
    [unix_wg_transform_flush]                   = wow64_wg_transform_flush,
    [unix_wg_transform_notify_qos]              = wow64_wg_transform_notify_qos,

    [unix_wg_muxer_create]                      = wg_unsupported_stub,
    [unix_wg_muxer_destroy]                     = wg_noop_stub,
    [unix_wg_muxer_add_stream]                  = wg_unsupported_stub,
    [unix_wg_muxer_start]                       = wg_unsupported_stub,
    [unix_wg_muxer_push_sample]                 = wg_unsupported_stub,
    [unix_wg_muxer_read_data]                   = wg_unsupported_stub,
    [unix_wg_muxer_finalize]                    = wg_unsupported_stub,
};

C_ASSERT(ARRAYSIZE(__wine_unix_call_wow64_funcs) == unix_wg_funcs_count);

#endif  /* _WIN64 */

#else /* !HAVE_UMESHU_MEDIA */

typedef int umeshu_media_unix_unused_t;

#endif /* HAVE_UMESHU_MEDIA */
