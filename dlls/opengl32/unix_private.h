/*
 *    Copyright (c) 2000 Lionel Ulmer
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
#ifndef __WINE_OPENGL32_UNIX_PRIVATE_H
#define __WINE_OPENGL32_UNIX_PRIVATE_H

#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <pthread.h>

#include "ntstatus.h"
#include "windef.h"
#include "winbase.h"
#include "winternl.h"
#include "wingdi.h"
#include "ntgdi.h"

#include "wine/opengl_driver.h"
#include "unix_thunks.h"

extern struct opengl_funcs null_opengl_funcs;

static inline const struct opengl_funcs *get_dc_funcs( HDC hdc )
{
    DWORD has_opengl;

    if (NtGdiGetDCDword( hdc, NtGdiHasOpenGL, &has_opengl ) && has_opengl)
        return __wine_get_opengl_driver( WINE_OPENGL_DRIVER_VERSION );

    RtlSetLastWin32Error( ERROR_INVALID_HANDLE );
    return &null_opengl_funcs;
}

static inline const struct opengl_funcs *get_pbuffer_funcs( HPBUFFERARB client_pbuffer )
{
    struct opengl_client_pbuffer *client = opengl_client_pbuffer_from_client( client_pbuffer );
    return client_pbuffer ? (struct opengl_funcs *)(UINT_PTR)client->unix_funcs : NULL;
}

static inline const struct opengl_funcs *get_context_funcs( HGLRC client_context )
{
    struct opengl_client_context *client = opengl_client_context_from_client( client_context );
    return client_context ? (struct opengl_funcs *)(UINT_PTR)client->unix_funcs : NULL;
}

static inline GLsync get_unix_sync( GLsync sync )
{
    return (GLsync)(UINT_PTR)sync->unix_handle;
}

#ifdef _WIN64

#include "wine/umeshu_guest_private.h"

extern TEB umeshu_invalid_teb;

extern NTSTATUS opengl_guest_get_layout( umeshu_guest_layout_v1 *out );
extern NTSTATUS opengl_guest_get_teb64( const umeshu_guest_layout_v1 *layout, PTR32 teb32, TEB **out );
extern NTSTATUS opengl_guest_decode_optional( const umeshu_guest_layout_v1 *layout, PTR32 guest, uint64_t len, void **out );
extern NTSTATUS opengl_guest_decode_required( const umeshu_guest_layout_v1 *layout, PTR32 guest, uint64_t len, void **out );
extern NTSTATUS opengl_guest_decode_cstring( const umeshu_guest_layout_v1 *layout, PTR32 guest, const char **out );
extern NTSTATUS opengl_guest_encode_span( const umeshu_guest_layout_v1 *layout, const void *host, uint64_t len, PTR32 *out );
extern NTSTATUS opengl_guest_decode_buffer_or_ptr( const umeshu_guest_layout_v1 *layout, TEB *teb,
                                                   GLenum binding_pname, PTR32 guest_or_offset,
                                                   uint64_t min_len, const void **out );
extern NTSTATUS opengl_guest_decode_ptr32_array( const umeshu_guest_layout_v1 *layout, TEB *teb,
                                                 PTR32 array_guest, GLsizei count,
                                                 BOOL elements_are_ptrs, BOOL check_ebo, void ***out );
extern NTSTATUS opengl_guest_encode_gl_pointer( const umeshu_guest_layout_v1 *layout, TEB *teb,
                                                GLenum pname, GLint attrib_index,
                                                const void *val, PTR32 *out );
extern TEB *opengl_guest_enter_teb64( PTR32 teb32 );
extern void *opengl_guest_decode_tls( PTR32 guest );
extern NTSTATUS opengl_guest_call_unadapted( unixlib_entry_t fn, void *args );
extern NTSTATUS opengl_guest_call_raw_identity( const umeshu_guest_layout_v1 *layout, unixlib_entry_t fn, void *args );
extern NTSTATUS opengl_guest_call_ptrs( unixlib_entry_t fn, void *args,
                                        uint32_t req_mask, const uint8_t *ptr_offsets, unsigned int ptr_count );
extern NTSTATUS opengl_guest_call_with_binding( unixlib_entry_t fn, void *args, GLenum binding_pname,
                                                const uint8_t *ptr_offsets, unsigned int ptr_count );
extern NTSTATUS opengl_guest_call_buffer_data( unixlib_entry_t fn, void *args,
                                               unsigned int size_offset, unsigned int data_offset );
extern NTSTATUS opengl_guest_call_ptr_array( unixlib_entry_t fn, void *args,
                                             BOOL elements_are_ptrs, BOOL check_ebo,
                                             const uint8_t *ptr_offsets, unsigned int ptr_count );
extern void *opengl_guest_copy_wow64_ptr32s( UINT_PTR address, ULONG count );

static inline BOOL opengl_guest_is_window( const umeshu_guest_layout_v1 *layout )
{
    return layout->guest32_mode == UMESHU_GUEST_WINDOW;
}

static inline void *copy_wow64_ptr32s( UINT_PTR address, ULONG count )
{
    ULONG *ptrs = (ULONG *)address;
    void **tmp;

    if (!ptrs || !(tmp = calloc( count, sizeof(*tmp) ))) return NULL;
    while (count--) tmp[count] = ULongToPtr(ptrs[count]);
    return tmp;
}

static inline TEB *get_teb64( ULONG teb32 )
{
    umeshu_guest_layout_v1 layout;
    TEB *teb;

    if (opengl_guest_get_layout( &layout ) != STATUS_SUCCESS) return &umeshu_invalid_teb;
    if (opengl_guest_get_teb64( &layout, teb32, &teb ) != STATUS_SUCCESS) return &umeshu_invalid_teb;
    return teb;
}

extern NTSTATUS return_wow64_string( const void *str, PTR32 *wow64_str );

#endif

extern NTSTATUS process_attach( void *args );
extern NTSTATUS thread_attach( void *args );
extern NTSTATUS process_detach( void *args );
extern NTSTATUS thread_detach( void *args );
extern NTSTATUS set_root_context( void *args );
extern NTSTATUS get_pixel_formats( void *args );
extern void set_current_fbo( TEB *teb, GLenum target, GLuint framebuffer );
extern GLuint get_default_fbo( TEB *teb, GLenum target );
extern void push_default_fbo( TEB *teb );
extern void pop_default_fbo( TEB *teb );
extern void resolve_default_fbo( TEB *teb );

#endif /* __WINE_OPENGL32_UNIX_PRIVATE_H */
