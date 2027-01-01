/*
 * Android OpenGL functions
 *
 * Copyright 2000 Lionel Ulmer
 * Copyright 2005 Alex Woods
 * Copyright 2005 Raphael Junqueira
 * Copyright 2006-2009 Roderick Colenbrander
 * Copyright 2006 Tomas Carnecky
 * Copyright 2013 Matteo Bruni
 * Copyright 2012, 2013, 2014, 2017 Alexandre Julliard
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

#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#include "ntstatus.h"
#include "android.h"
#include "winternl.h"

#include "wine/opengl_driver.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(android);

#define UMESHU_GL_ABI_VERSION 1u

struct umeshu_gl_surface_desc
{
    uint32_t abi_version;
    uint32_t pixel_format_id;
    uint64_t window_id;
    uint64_t native_window;
    uint32_t width;
    uint32_t height;
};
_Static_assert( sizeof(struct umeshu_gl_surface_desc) == 32, "umeshu_gl_surface_desc" );

static const struct egl_platform *egl;
static const struct opengl_funcs *funcs;
static const struct opengl_drawable_funcs android_drawable_funcs;

static BOOL umeshu_gl_active;
static void *umeshu_gl_handle;
static int32_t (*p_umeshu_gl_create_surface)( const struct umeshu_gl_surface_desc *desc, uint64_t *out_surface );
static int32_t (*p_umeshu_gl_destroy_surface)( uint64_t surface );
static int32_t (*p_umeshu_gl_swap_buffers)( uint64_t surface );
static int32_t (*p_umeshu_gl_set_swap_interval)( int32_t interval );

struct gl_drawable
{
    struct opengl_drawable base;
    ANativeWindow  *window;
    uint64_t        pacer_surface;
};

static struct gl_drawable *impl_from_opengl_drawable( struct opengl_drawable *base )
{
    return CONTAINING_RECORD( base, struct gl_drawable, base );
}

static void *opengl_handle;

static EGLConfig egl_config_for_format(int format)
{
    return egl->configs[(format - 1) % egl->config_count];
}

static void android_drawable_destroy( struct opengl_drawable *base )
{
    struct gl_drawable *gl = impl_from_opengl_drawable( base );

    if (gl->pacer_surface && p_umeshu_gl_destroy_surface)
    {
        p_umeshu_gl_destroy_surface( gl->pacer_surface );
        gl->pacer_surface = 0;
    }

    if (umeshu_gl_active)
    {
        if (gl->window)
        {
            gl->window->common.decRef( &gl->window->common );
            gl->window = NULL;
        }
    }
    else
    {
        release_ioctl_window( gl->window );
        gl->window = NULL;
    }
}

static BOOL android_surface_create( struct client_surface *client, int format, struct opengl_drawable **drawable )
{
    struct gl_drawable *gl;

    TRACE( "hwnd %p, format %d, drawable %p\n", client->hwnd, format, drawable );

    if (*drawable)
    {
        EGLint pf = 0;

        FIXME( "Updating drawable %s, multiple surfaces not implemented\n", debugstr_opengl_drawable( *drawable ) );

        gl = impl_from_opengl_drawable( *drawable );
        if (gl->window &&
            funcs->p_eglGetConfigAttrib( egl->display, egl_config_for_format( format ), EGL_NATIVE_VISUAL_ID, &pf ) &&
            pf > 0)
            gl->window->perform( gl->window, NATIVE_WINDOW_SET_BUFFERS_FORMAT, pf );
        gl->base.format = format;

        TRACE( "Updated drawable %s\n", debugstr_opengl_drawable( *drawable ) );
        return TRUE;
    }
    else
    {
        static const int attribs[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
        EGLConfig config = egl_config_for_format( format );
        struct android_client_surface *surface = CONTAINING_RECORD( client, struct android_client_surface, client );

        if (!(gl = opengl_drawable_create( &android_drawable_funcs, format, client, NULL ))) return FALSE;

        if (umeshu_gl_active)
        {
            ANativeWindow *window = umeshu_bridge_create_vulkan_window( client->hwnd );

            if (window)
            {
                EGLint pf = 0;
                if (funcs->p_eglGetConfigAttrib( egl->display, config, EGL_NATIVE_VISUAL_ID, &pf ) && pf > 0)
                    window->perform( window, NATIVE_WINDOW_SET_BUFFERS_FORMAT, pf );

                gl->base.surface = funcs->p_eglCreateWindowSurface( egl->display, config, window, NULL );
                if (!gl->base.surface)
                {
                    ERR( "eglCreateWindowSurface failed for hwnd %p window %p (err=%#x)\n",
                         client->hwnd, window, funcs->p_eglGetError() );
                    window->common.decRef( &window->common );
                    opengl_drawable_release( &gl->base );
                    return FALSE;
                }

                /* Android window surfaces queue only the EGL back buffer.
                 * Match Wine's other EGL drivers so a front-buffer flush
                 * triggers GL_FLUSH_FORCE_SWAP. Leave pbuffers untouched. */
                opengl_drawable_map_buffer( &gl->base, GL_FRONT_LEFT, GL_BACK_LEFT );
                opengl_drawable_map_buffer( &gl->base, GL_FRONT, GL_BACK );
                opengl_drawable_map_buffer( &gl->base, GL_FRONT_AND_BACK, GL_BACK );
                if (gl->base.stereo) opengl_drawable_map_buffer( &gl->base, GL_FRONT_RIGHT, GL_BACK_RIGHT );

                android_bind_client_surface( surface, window );
                window->common.incRef( &window->common );
                gl->window = window;
            }
            else
            {
                gl->base.surface = funcs->p_eglCreatePbufferSurface( egl->display, config, attribs );
                if (!gl->base.surface)
                {
                    ERR( "eglCreatePbufferSurface fallback failed for hwnd %p (err=%#x)\n",
                         client->hwnd, funcs->p_eglGetError() );
                    opengl_drawable_release( &gl->base );
                    return FALSE;
                }
            }

            if (p_umeshu_gl_create_surface)
            {
                struct umeshu_gl_surface_desc desc;
                uint64_t pacer_surface = 0;

                desc.abi_version = UMESHU_GL_ABI_VERSION;
                desc.pixel_format_id = 1;
                desc.window_id = (uint64_t)(uintptr_t)client->hwnd;
                desc.native_window = (uint64_t)(uintptr_t)gl->window;
                desc.width = 1;
                desc.height = 1;
                if (p_umeshu_gl_create_surface( &desc, &pacer_surface ) == 0)
                    gl->pacer_surface = pacer_surface;
            }
        }
        else
        {
            gl->window = get_client_window( client->hwnd );
            if (!has_client_surface( client->hwnd )) gl->base.surface = funcs->p_eglCreatePbufferSurface( egl->display, config, attribs );
            else gl->base.surface = funcs->p_eglCreateWindowSurface( egl->display, config, gl->window, NULL );
        }

        TRACE( "Created drawable %s with client window %p\n", debugstr_opengl_drawable( &gl->base ), gl->window );
        *drawable = &gl->base;
        return TRUE;
    }
}

static void android_init_egl_platform( struct egl_platform *platform )
{
    platform->type = EGL_PLATFORM_ANDROID_KHR;
    platform->native_display = EGL_DEFAULT_DISPLAY;
    egl = platform;
}

static void *android_get_proc_address( const char *name )
{
    void *ptr;
    if (umeshu_gl_active)
    {
        if ((ptr = (void *)funcs->p_eglGetProcAddress( name ))) return ptr;
        return opengl_handle ? dlsym( opengl_handle, name ) : NULL;
    }
    if ((ptr = dlsym( opengl_handle, name ))) return ptr;
    return funcs->p_eglGetProcAddress( name );
}

static BOOL android_drawable_swap( struct opengl_drawable *base )
{
    struct gl_drawable *gl = impl_from_opengl_drawable( base );

    TRACE( "drawable %s surface %p\n", debugstr_opengl_drawable( base ), gl->base.surface );

    funcs->p_eglSwapBuffers( egl->display, gl->base.surface );
    if (umeshu_gl_active && gl->pacer_surface && p_umeshu_gl_swap_buffers)
        p_umeshu_gl_swap_buffers( gl->pacer_surface );
    return TRUE;
}

static void android_drawable_flush( struct opengl_drawable *base, UINT flags )
{
    struct gl_drawable *gl = impl_from_opengl_drawable( base );

    TRACE( "drawable %s, surface %p, flags %#x\n", debugstr_opengl_drawable( base ), gl->base.surface, flags );

    if (umeshu_gl_active && (flags & GL_FLUSH_UPDATED) && gl->window && base->client)
        umeshu_bridge_update_vulkan_window( gl->window, base->client->hwnd );

    if (flags & GL_FLUSH_INTERVAL)
    {
        int interval = base->interval == INT_MIN ? 0 : abs( base->interval );
        funcs->p_eglSwapInterval( egl->display, interval );
        if (umeshu_gl_active && p_umeshu_gl_set_swap_interval)
            p_umeshu_gl_set_swap_interval( interval > 4 ? 4 : interval );
    }
}

static void android_init_extensions( struct opengl_funcs *funcs, BOOLEAN extensions[GL_EXTENSION_COUNT] )
{
    extensions[WGL_EXT_framebuffer_sRGB] = 1;
}

static struct opengl_driver_funcs android_driver_funcs =
{
    .p_init_egl_platform = android_init_egl_platform,
    .p_get_proc_address = android_get_proc_address,
    .p_init_extensions = android_init_extensions,
    .p_surface_create = android_surface_create,
};

static const struct opengl_drawable_funcs android_drawable_funcs =
{
    .size = sizeof(struct gl_drawable),
    .destroy = android_drawable_destroy,
    .flush = android_drawable_flush,
    .swap = android_drawable_swap,
};

/**********************************************************************
 *           ANDROID_OpenGLInit
 */
UINT ANDROID_OpenGLInit( UINT version, const struct opengl_funcs *opengl_funcs, const struct opengl_driver_funcs **driver_funcs )
{
    if (version != WINE_OPENGL_DRIVER_VERSION)
    {
        ERR( "version mismatch, opengl32 wants %u but driver has %u\n", version, WINE_OPENGL_DRIVER_VERSION );
        return STATUS_INVALID_PARAMETER;
    }
    if (!opengl_funcs->egl_handle) return STATUS_NOT_SUPPORTED;

    umeshu_gl_active = umeshu_bridge_is_active();
    if (umeshu_gl_active)
    {
        const char *gl_lib = getenv( "UMESHU_GL_DESKTOP_LIBRARY" );
        const char *pacer_lib = getenv( "UMESHU_GL_LIBRARY" );

        if (gl_lib && *gl_lib)
        {
            if (!(opengl_handle = dlopen( gl_lib, RTLD_NOW | RTLD_LOCAL )))
                WARN( "failed to load %s: %s\n", gl_lib, dlerror() );
        }
        if (!opengl_handle) opengl_handle = dlopen( "libGL.so", RTLD_NOW | RTLD_LOCAL );
        if (!opengl_handle) opengl_handle = dlopen( "libglapi.so", RTLD_NOW | RTLD_LOCAL );

        if (!pacer_lib || !*pacer_lib) pacer_lib = "libumeshu_gl.so";
        if ((umeshu_gl_handle = dlopen( pacer_lib, RTLD_NOW | RTLD_LOCAL )))
        {
            p_umeshu_gl_create_surface = dlsym( umeshu_gl_handle, "umeshu_gl_create_surface" );
            p_umeshu_gl_destroy_surface = dlsym( umeshu_gl_handle, "umeshu_gl_destroy_surface" );
            p_umeshu_gl_swap_buffers = dlsym( umeshu_gl_handle, "umeshu_gl_swap_buffers" );
            p_umeshu_gl_set_swap_interval = dlsym( umeshu_gl_handle, "umeshu_gl_set_swap_interval" );
            if (!p_umeshu_gl_create_surface || !p_umeshu_gl_destroy_surface || !p_umeshu_gl_swap_buffers)
            {
                WARN( "umeshu_gl library %s missing pacing symbols, disabling frame pacer\n", pacer_lib );
                p_umeshu_gl_create_surface = NULL;
                p_umeshu_gl_destroy_surface = NULL;
                p_umeshu_gl_swap_buffers = NULL;
                p_umeshu_gl_set_swap_interval = NULL;
                dlclose( umeshu_gl_handle );
                umeshu_gl_handle = NULL;
            }
            else
            {
                TRACE( "loaded umeshu_gl frame pacer from %s\n", pacer_lib );
            }
        }
    }
    else if (!(opengl_handle = dlopen( SONAME_LIBGLESV2, RTLD_NOW|RTLD_GLOBAL )))
    {
        ERR( "failed to load %s: %s\n", SONAME_LIBGLESV2, dlerror() );
        return STATUS_NOT_SUPPORTED;
    }
    funcs = opengl_funcs;

    android_driver_funcs.p_init_pixel_formats = (*driver_funcs)->p_init_pixel_formats;
    android_driver_funcs.p_describe_pixel_format = (*driver_funcs)->p_describe_pixel_format;
    android_driver_funcs.p_pbuffer_create = (*driver_funcs)->p_pbuffer_create;
    android_driver_funcs.p_context_create = (*driver_funcs)->p_context_create;
    android_driver_funcs.p_context_destroy = (*driver_funcs)->p_context_destroy;
    android_driver_funcs.p_context_activate = (*driver_funcs)->p_context_activate;
    android_driver_funcs.p_texture_export = (*driver_funcs)->p_texture_export;
    android_driver_funcs.p_texture_import = (*driver_funcs)->p_texture_import;

    *driver_funcs = &android_driver_funcs;
    return STATUS_SUCCESS;
}
