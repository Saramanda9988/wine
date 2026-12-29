/* Native MPEG audio decoding for the Wine ACM driver.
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

#ifndef __WINE_L3CODECA_UNIXLIB_H
#define __WINE_L3CODECA_UNIXLIB_H

#include "wine/unixlib.h"

enum decoder_func { unix_decoder_open, unix_decoder_close, unix_decoder_convert, unix_decoder_count };

struct decoder_open_params
{
    UINT64 handle;
    UINT32 rate, channels, layer, reserved;
};

struct decoder_convert_params
{
    UINT64 handle, src, dst;
    UINT32 src_size, dst_size, start, end, src_used, dst_used;
};

C_ASSERT(sizeof(struct decoder_open_params) == 24);
C_ASSERT(sizeof(struct decoder_convert_params) == 48);

#endif
