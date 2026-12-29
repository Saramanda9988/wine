/*
 * DirectSound Unix library bridge to libumeshu_audio.so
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

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winbase.h"
#include "winternl.h"
#include "wine/debug.h"
#include "unixlib.h"

WINE_DEFAULT_DEBUG_CHANNEL(dsound);

typedef uint32_t (*umeshu_audio_abi_version_fn)(void);
typedef int32_t (*umeshu_audio_mix_buffer_fn)( struct dsound_mix_params *desc );
typedef int32_t (*umeshu_audio_norm_f32_fn)( const float *src, void *dst,
                                             uint32_t samples, uint32_t dst_format );

static pthread_once_t umeshu_audio_once = PTHREAD_ONCE_INIT;
static void *umeshu_audio_handle;
static umeshu_audio_mix_buffer_fn fn_mix_buffer;
static umeshu_audio_norm_f32_fn fn_norm_f32;

static void umeshu_audio_init_once(void)
{
    const char *env = getenv( "UMESHU_AUDIO_NATIVE" );
    const char *unix_dir;
    void *handle = NULL;
    umeshu_audio_abi_version_fn abi_fn;
    umeshu_audio_mix_buffer_fn mix_fn;
    umeshu_audio_norm_f32_fn norm_fn;
    uint32_t abi_ver;

    if (env && !strcmp( env, "0" ))
    {
        TRACE( "Native Umeshu audio mixer disabled via UMESHU_AUDIO_NATIVE=0\n" );
        return;
    }

    unix_dir = getenv( "WINEUNIXLIBDIR" );
    if (unix_dir && unix_dir[0])
    {
        char path[4096];
        int len = snprintf( path, sizeof(path), "%s/libumeshu_audio.so", unix_dir );
        if (len > 0 && (size_t)len < sizeof(path))
            handle = dlopen( path, RTLD_NOW | RTLD_LOCAL );
    }

    if (!handle)
        handle = dlopen( "libumeshu_audio.so", RTLD_NOW | RTLD_LOCAL );
#ifdef __APPLE__
    if (!handle)
        handle = dlopen( "libumeshu_audio.dylib", RTLD_NOW | RTLD_LOCAL );
#endif

    if (!handle)
    {
        const char *err = dlerror();
        TRACE( "libumeshu_audio.so not loaded (%s); falling back to Wine C mixer\n",
               err ? err : "unknown error" );
        return;
    }

    abi_fn  = (umeshu_audio_abi_version_fn)dlsym( handle, "umeshu_audio_abi_version" );
    mix_fn  = (umeshu_audio_mix_buffer_fn)dlsym( handle, "umeshu_audio_mix_buffer" );
    norm_fn = (umeshu_audio_norm_f32_fn)dlsym( handle, "umeshu_audio_norm_f32" );
    if (!abi_fn || !mix_fn || !norm_fn)
    {
        WARN( "libumeshu_audio.so missing required symbols; falling back to Wine C mixer\n" );
        dlclose( handle );
        return;
    }

    abi_ver = abi_fn();
    if (abi_ver != DSOUND_UMESHU_AUDIO_ABI_VERSION)
    {
        WARN( "libumeshu_audio.so ABI mismatch (got %u, expected %u); falling back to Wine C mixer\n",
              abi_ver, DSOUND_UMESHU_AUDIO_ABI_VERSION );
        dlclose( handle );
        return;
    }

    umeshu_audio_handle = handle;
    fn_mix_buffer = mix_fn;
    fn_norm_f32 = norm_fn;
    TRACE( "Loaded native Umeshu audio mixer (ABI v%u)\n", abi_ver );
}

static NTSTATUS dsound_mix_buffer( void *args )
{
    struct dsound_mix_params *params = args;
    int32_t rc;

    pthread_once( &umeshu_audio_once, umeshu_audio_init_once );
    if (!fn_mix_buffer) return STATUS_DLL_NOT_FOUND;
    if (!params) return STATUS_NOT_SUPPORTED;

    if (((uintptr_t)params & 7) != 0)
    {
        struct dsound_mix_params aligned;
        memcpy( &aligned, params, sizeof(aligned) );
        rc = fn_mix_buffer( &aligned );
        if (rc == 0)
        {
            memcpy( &params->freq_acc_num, &aligned.freq_acc_num, sizeof(params->freq_acc_num) );
            memcpy( &params->out_adv_samples, &aligned.out_adv_samples, sizeof(params->out_adv_samples) );
        }
    }
    else
    {
        rc = fn_mix_buffer( params );
    }

    return rc == 0 ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}

static NTSTATUS dsound_norm_f32( void *args )
{
    const struct dsound_norm_params *params = args;
    struct dsound_norm_params aligned;
    int32_t rc;

    pthread_once( &umeshu_audio_once, umeshu_audio_init_once );
    if (!fn_norm_f32) return STATUS_DLL_NOT_FOUND;
    if (!params) return STATUS_NOT_SUPPORTED;

    memcpy( &aligned, params, sizeof(aligned) );
    rc = fn_norm_f32( (const float *)(uintptr_t)aligned.src,
                      (void *)(uintptr_t)aligned.dst,
                      aligned.samples, aligned.dst_format );
    return rc == 0 ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}

const unixlib_entry_t __wine_unix_call_funcs[] =
{
    dsound_mix_buffer,
    dsound_norm_f32,
};

C_ASSERT( ARRAYSIZE(__wine_unix_call_funcs) == unix_dsound_funcs_count );

#ifdef _WIN64

const unixlib_entry_t __wine_unix_call_wow64_funcs[] =
{
    dsound_mix_buffer,
    dsound_norm_f32,
};

C_ASSERT( ARRAYSIZE(__wine_unix_call_wow64_funcs) == unix_dsound_funcs_count );

#endif /* _WIN64 */
