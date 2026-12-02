/*
 * DirectSound Unix library definitions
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

#ifndef __WINE_DSOUND_UNIXLIB_H
#define __WINE_DSOUND_UNIXLIB_H

#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winternl.h"
#include "wine/unixlib.h"

#define DSOUND_UMESHU_AUDIO_ABI_VERSION 1u

enum dsound_umeshu_sample_format
{
    DSOUND_UMESHU_FMT_U8  = 0,
    DSOUND_UMESHU_FMT_S16 = 1,
    DSOUND_UMESHU_FMT_S24 = 2,
    DSOUND_UMESHU_FMT_S32 = 3,
    DSOUND_UMESHU_FMT_F32 = 4,
};

enum dsound_umeshu_flags
{
    DSOUND_UMESHU_FLAG_LOOPING       = 1u << 0,
    DSOUND_UMESHU_FLAG_USE_COMMITTED = 1u << 1,
    DSOUND_UMESHU_FLAG_APPLY_VOLUME  = 1u << 2,
    DSOUND_UMESHU_FLAG_AUDIBLE       = 1u << 3,
};

/*
 * Fixed-width ABI matching struct umeshu_audio_mix_desc in
 * crates/umeshu-audio/include/umeshu_audio.h (136 bytes on both
 * 32-bit WoW64 and 64-bit native targets).
 */
struct dsound_mix_params
{
    UINT32 abi_version;
    UINT32 flags;
    UINT32 src_format;
    UINT32 src_channels;
    UINT32 src_block_align;
    UINT32 dst_channels;
    UINT32 frames;
    UINT32 committed_len;
    UINT32 committed_mixpos;
    UINT32 main_len;
    UINT32 sec_mixpos;
    UINT32 _pad0;
    UINT64 committed_buf;
    UINT64 main_buf;
    UINT64 dst_buf;
    INT64  freq_adjust_num;
    INT64  freq_adjust_den;
    INT64  freq_acc_num;
    float  vols[8];
    UINT32 out_adv_samples;
    UINT32 _pad1;
};

C_ASSERT( sizeof(struct dsound_mix_params) == 136 );

struct dsound_norm_params
{
    UINT64 src;
    UINT64 dst;
    UINT32 samples;
    UINT32 dst_format;
};

C_ASSERT( sizeof(struct dsound_norm_params) == 24 );

enum dsound_unix_funcs
{
    unix_dsound_mix_buffer,
    unix_dsound_norm_f32,
    unix_dsound_funcs_count
};

#endif /* __WINE_DSOUND_UNIXLIB_H */
