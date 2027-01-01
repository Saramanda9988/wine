/* WineMetalGL driver for Umeshu's offscreen macOS host.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#if 0
#pragma makedep unix
#endif

#include "config.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include "macdrv.h"
#include "wine/umeshu_diagnostic_unix.h"
#include "umeshu_opengl.h"
#include "umeshu_wmgl_memory.h"

WINE_DEFAULT_DEBUG_CHANNEL(wgl);

/* Subset of WineMetalGL's include/winemetalgl/driver.h, ABI version 1.
 * All calls are native. Keep the Wine PE entry points and the opengl32
 * WoW64 marshaler, including its distinction between pointers and offsets. */
#define WMGL_ABI_VERSION 1
struct wmgl_pixel_format
{
    int draw_to_window, draw_to_pbuffer, double_buffer, stereo;
    int color_bits, red_bits, green_bits, blue_bits, alpha_bits;
    int red_shift, green_shift, blue_shift, alpha_shift;
    int depth_bits, stencil_bits, accum_bits, aux_buffers;
    int sample_buffers, samples, srgb_capable, float_components;
    int max_pbuffer_width, max_pbuffer_height, max_pbuffer_pixels;
};

struct wmgl_context;
struct wmgl_surface;

static struct
{
    int (*initialize)( unsigned int );
    unsigned int (*get_pixel_formats)( struct wmgl_pixel_format *, unsigned int, unsigned int * );
    void *(*get_proc_address)( const char * );
    void (*set_buffer_memory)( void *(*)(size_t), void (*)(void *, size_t) );
    struct wmgl_context *(*context_create)( int, struct wmgl_context *, const int *, int * );
    void (*context_destroy)( struct wmgl_context * );
    int (*make_current)( struct wmgl_context *, struct wmgl_surface *, struct wmgl_surface * );
    struct wmgl_surface *(*surface_create_window)( void *, int, int, int );
    struct wmgl_surface *(*surface_create_pbuffer)( int, int, int );
    void (*surface_destroy)( struct wmgl_surface * );
    void (*surface_flush)( struct wmgl_surface *, unsigned int, int, int, int );
    int (*surface_present_bytes)( struct wmgl_surface *, void *, size_t, size_t, int, int );
} wmgl;

static struct wmgl_pixel_format *formats;
static unsigned int count;

static UINT fail_graphics( const char *message )
{
    MESSAGE( "umeshu-wgl: %s\n", message );
    umeshu_diagnostic_send( UMESHU_DIAG_GRAPHICS_FAILED, E_FAIL, 0, "winemac.drv", message );
    return STATUS_UNSUCCESSFUL;
}

static UINT init_pixel_formats( UINT *onscreen )
{
    count = wmgl.get_pixel_formats( NULL, 0, onscreen );
    if (!count || count > 65535 || !(formats = calloc( count, sizeof(*formats) )) ||
        wmgl.get_pixel_formats( formats, count, onscreen ) != count || !*onscreen || *onscreen > count)
    {
        free( formats );
        formats = NULL;
        fail_graphics( "WineMetalGL pixel formats unavailable" );
        return 0;
    }
    return count;
}

static BOOL describe_pixel_format( int format, struct wgl_pixel_format *desc )
{
    const struct wmgl_pixel_format *pf;
    PIXELFORMATDESCRIPTOR *pfd = &desc->pfd;

    if (format < 1 || format > count) return FALSE;
    pf = &formats[format - 1];

    memset( desc, 0, sizeof(*desc) );
    pfd->nSize = sizeof(*pfd);
    pfd->nVersion = 1;
    pfd->dwFlags = PFD_SUPPORT_OPENGL | PFD_SUPPORT_COMPOSITION;
    if (pf->draw_to_window) pfd->dwFlags |= PFD_DRAW_TO_WINDOW;
    if (pf->double_buffer) pfd->dwFlags |= PFD_DOUBLEBUFFER;
    if (pf->stereo) pfd->dwFlags |= PFD_STEREO;
    pfd->iPixelType = PFD_TYPE_RGBA;
    pfd->cColorBits = pf->color_bits;
    pfd->cRedBits = pf->red_bits;
    pfd->cGreenBits = pf->green_bits;
    pfd->cBlueBits = pf->blue_bits;
    pfd->cAlphaBits = pf->alpha_bits;
    pfd->cRedShift = pf->red_shift;
    pfd->cGreenShift = pf->green_shift;
    pfd->cBlueShift = pf->blue_shift;
    pfd->cAlphaShift = pf->alpha_shift;
    pfd->cDepthBits = pf->depth_bits;
    pfd->cStencilBits = pf->stencil_bits;
    pfd->cAccumBits = pf->accum_bits;
    pfd->cAccumRedBits = pfd->cAccumGreenBits = pfd->cAccumBlueBits = pfd->cAccumAlphaBits = pf->accum_bits / 4;
    pfd->cAuxBuffers = pf->aux_buffers;

    desc->swap_method = WGL_SWAP_UNDEFINED_ARB;
    desc->pixel_type = pf->float_components ? WGL_TYPE_RGBA_FLOAT_ARB : WGL_TYPE_RGBA_ARB;
    desc->draw_to_pbuffer = pf->draw_to_pbuffer;
    desc->max_pbuffer_pixels = pf->max_pbuffer_pixels;
    desc->max_pbuffer_width = pf->max_pbuffer_width;
    desc->max_pbuffer_height = pf->max_pbuffer_height;
    desc->sample_buffers = pf->sample_buffers;
    desc->samples = pf->samples;
    desc->framebuffer_srgb_capable = pf->srgb_capable;
    desc->float_components = pf->float_components;
    return TRUE;
}

static void init_extensions( struct opengl_funcs *funcs, BOOLEAN extensions[GL_EXTENSION_COUNT] )
{
    funcs->guest_buffer_memory = TRUE;
}

static struct opengl_context *context_create( const struct opengl_context_attrs *attrs, struct opengl_context *share )
{
    struct opengl_context *context;
    int error = 0;
    /* The internal Wine root can request a profile without a version. WGL
     * profile masks take effect from 3.2. Earlier requests are compatible. */
    int flags[] =
    {
        WGL_CONTEXT_MAJOR_VERSION_ARB, attrs->major < 0 ? 3 : attrs->major,
        WGL_CONTEXT_MINOR_VERSION_ARB, attrs->major < 0 ? 2 : max( attrs->minor, 0 ),
        WGL_CONTEXT_PROFILE_MASK_ARB, attrs->profile,
        WGL_CONTEXT_FLAGS_ARB, attrs->flags,
        WGL_CONTEXT_OPENGL_NO_ERROR_ARB, attrs->no_error,
        0
    };

    if (!(context = calloc( 1, sizeof(*context) ))) return NULL;
    context->host_context = wmgl.context_create( attrs->format, share ? share->host_context : NULL, flags, &error );
    if (!context->host_context)
    {
        WARN( "WineMetalGL context refused %s, error %d\n", debugstr_opengl_context_attrs( attrs ), error );
        if (error == 1) RtlSetLastWin32Error( ERROR_INVALID_VERSION_ARB );
        else if (error == 2) RtlSetLastWin32Error( ERROR_INVALID_PROFILE_ARB );
        else if (error == 4) RtlSetLastWin32Error( ERROR_INCOMPATIBLE_DEVICE_CONTEXTS_ARB );
        else RtlSetLastWin32Error( ERROR_INVALID_PARAMETER );
        free( context );
        return NULL;
    }
    return context;
}

static BOOL context_destroy( struct opengl_context *context )
{
    wmgl.context_destroy( context->host_context );
    free( context );
    return TRUE;
}

struct wmgl_drawable
{
    struct opengl_drawable base;
    struct wmgl_surface *surface;
    void *buffer;
    size_t length;
    uint64_t next_swap;
};

static const struct opengl_drawable_funcs surface_funcs;

static struct wmgl_drawable *get_drawable( struct opengl_drawable *base )
{
    return CONTAINING_RECORD( base, struct wmgl_drawable, base );
}

static BOOL context_activate( struct opengl_context *context, struct opengl_drawable *draw, struct opengl_drawable *read )
{
    if ((draw && draw->funcs != &surface_funcs) || (read && read->funcs != &surface_funcs)) return FALSE;
    return context->host_context && wmgl.make_current( context->host_context, draw ? get_drawable( draw )->surface : NULL,
                                                       read ? get_drawable( read )->surface : NULL );
}

static BOOL cleanup_thread(void)
{
    return wmgl.make_current( NULL, NULL, NULL );
}

static void surface_destroy( struct opengl_drawable *base )
{
    struct wmgl_drawable *drawable = get_drawable( base );

    if (drawable->surface) wmgl.surface_destroy( drawable->surface );
    if (drawable->buffer) munmap( drawable->buffer, drawable->length );
}

/* The core wraps page-aligned host memory as a shared Metal buffer and
 * resolves the surface into top-down BGRA. The driver's presentation
 * socket retains its own copy until acknowledged by the Umeshu host. */
static BOOL present( struct opengl_drawable *base, int interval )
{
    struct wmgl_drawable *drawable = get_drawable( base );
    SIZE size = base->virtual_size;
    size_t stride, length, page = getpagesize();

    if (!base->client || !base->hwnd || size.cx <= 0 || size.cy <= 0) return TRUE;
    if (size.cx > 16384 || size.cy > 16384) goto failed;
    stride = ((size_t)size.cx * 4 + 255) & ~(size_t)255;
    length = (stride * size.cy + page - 1) & ~(page - 1);
    if (drawable->length < length)
    {
        void *buffer = mmap( NULL, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0 );
        if (buffer == MAP_FAILED) goto failed;
        if (drawable->buffer) munmap( drawable->buffer, drawable->length );
        drawable->buffer = buffer;
        drawable->length = length;
    }

    umeshu_gl_pace( &drawable->next_swap, interval );
    if (wmgl.surface_present_bytes( drawable->surface, drawable->buffer, drawable->length, stride, size.cx, size.cy ) &&
        umeshu_macdrv_publish_gl( base->hwnd, size.cx, size.cy, drawable->buffer, stride ))
        return TRUE;
failed:
    umeshu_diagnostic_send( UMESHU_DIAG_PRESENT_FAILED, E_FAIL, 0, "winemac.drv",
                            "WineMetalGL offscreen render or host presentation failed" );
    return FALSE;
}

static BOOL surface_swap( struct opengl_drawable *base )
{
    return present( base, allow_vsync && base->doublebuffer ? base->interval : 0 );
}

static void surface_flush( struct opengl_drawable *base, UINT flags )
{
    struct wmgl_drawable *drawable = get_drawable( base );
    SIZE size = base->virtual_size;

    if ((flags & GL_FLUSH_UPDATED) && size.cx <= 16384 && size.cy <= 16384)
        wmgl.surface_flush( drawable->surface, GL_FLUSH_UPDATED, max( 1, size.cx ), max( 1, size.cy ), 0 );
    if (base->client && (flags & GL_FLUSH_PRESENT)) present( base, 0 );
}

static const struct opengl_drawable_funcs surface_funcs =
{
    .size = sizeof(struct wmgl_drawable),
    .destroy = surface_destroy,
    .flush = surface_flush,
    .swap = surface_swap,
};

static BOOL surface_create( struct client_surface *client, int format, struct opengl_drawable **out )
{
    struct wmgl_drawable *drawable;
    SIZE size;

    if (!(drawable = opengl_drawable_create( &surface_funcs, format, client, NULL ))) return FALSE;
    size = drawable->base.virtual_size;
    if (size.cx <= 16384 && size.cy <= 16384)
        drawable->surface = wmgl.surface_create_window( NULL, format, max( 1, size.cx ), max( 1, size.cy ) );
    if (!drawable->surface)
    {
        opengl_drawable_release( &drawable->base );
        return FALSE;
    }
    *out = &drawable->base;
    return TRUE;
}

static BOOL pbuffer_create( HDC hdc, int format, SIZE size, BOOL largest, GLenum texture_format, GLenum texture_target,
                            GLint max_level, struct opengl_drawable **out )
{
    struct wmgl_drawable *drawable;

    if (texture_format || max_level) return FALSE;
    if (!(drawable = opengl_drawable_create( &surface_funcs, format, NULL, &size ))) return FALSE;
    drawable->surface = wmgl.surface_create_pbuffer( format, size.cx, size.cy );
    if (!drawable->surface)
    {
        opengl_drawable_release( &drawable->base );
        return FALSE;
    }
    *out = &drawable->base;
    return TRUE;
}

static D3DKMT_HANDLE texture_export( GLuint texture, D3DKMT_HANDLE *global ) { return 0; }
static BOOL texture_import( GLuint texture, D3DKMT_HANDLE local, SIZE size ) { return FALSE; }

UINT umeshu_wmgl_init( const char *library, const struct opengl_driver_funcs **driver_funcs )
{
    static struct opengl_driver_funcs driver =
    {
        .p_init_pixel_formats = init_pixel_formats,
        .p_describe_pixel_format = describe_pixel_format,
        .p_init_extensions = init_extensions,
        .p_surface_create = surface_create,
        .p_context_create = context_create,
        .p_context_destroy = context_destroy,
        .p_context_activate = context_activate,
        .p_pbuffer_create = pbuffer_create,
        .p_texture_export = texture_export,
        .p_texture_import = texture_import,
        .p_cleanup_thread = cleanup_thread,
        .handles_virtual_size = TRUE,
    };
    void *handle;
    struct wmgl_context *probe;
    const GLubyte *(*get_string)( GLenum );
    const char *renderer, *version;
    const char *failure = NULL;
    int error;

    if (!umeshu_bridge_is_active()) return fail_graphics( "WineMetalGL requires host presentation" );
    if (*library != '/') return fail_graphics( "WineMetalGL requires an absolute library name" );
    if (setenv( "WINEMETALGL_CRASH_HANDLER", "0", 1 )) return fail_graphics( "WineMetalGL crash handler setup failed" );
    if (!(handle = dlopen( library, RTLD_NOW | RTLD_LOCAL )))
    {
        ERR( "dlopen(%s) failed: %s\n", library, dlerror() );
        return fail_graphics( "WineMetalGL core could not be loaded" );
    }

#define LOAD(name) \
    if (!(wmgl.name = dlsym( handle, "wmgl_" #name ))) \
        return fail_graphics( "WineMetalGL core is missing wmgl_" #name )
    LOAD(initialize);
    LOAD(get_pixel_formats);
    LOAD(get_proc_address);
    LOAD(set_buffer_memory);
    LOAD(context_create);
    LOAD(context_destroy);
    LOAD(make_current);
    LOAD(surface_create_window);
    LOAD(surface_create_pbuffer);
    LOAD(surface_destroy);
    LOAD(surface_flush);
    LOAD(surface_present_bytes);
#undef LOAD

    if (wmgl.initialize( WMGL_ABI_VERSION )) return fail_graphics( "WineMetalGL core ABI mismatch" );
    if (!umeshu_wmgl_has_guest()) return fail_graphics( "WineMetalGL requires a valid Wine guest address layout" );
    wmgl.set_buffer_memory( umeshu_wmgl_alloc, umeshu_wmgl_free );

    /* The core postpones device creation until its first context. Report
     * failure here, before win32u starts querying the driver's GL table. */
    if (!(probe = wmgl.context_create( 1, NULL, NULL, &error )))
        return fail_graphics( "WineMetalGL could not create a Metal context" );
    get_string = wmgl.get_proc_address( "glGetString" );
    if (!get_string || !wmgl.make_current( probe, NULL, NULL ))
        failure = "WineMetalGL could not activate its probe context";
    else
    {
        renderer = (const char *)get_string( GL_RENDERER );
        version = (const char *)get_string( GL_VERSION );
        if (!renderer || !*renderer || !version || !*version)
            failure = "WineMetalGL renderer or GL version unavailable";
        else
        {
            MESSAGE( "umeshu-wgl: WineMetalGL renderer %s, OpenGL %s\n", debugstr_a(renderer), debugstr_a(version) );
            if (strcasestr( renderer, "llvmpipe" ) || strcasestr( renderer, "softpipe" ) ||
                strcasestr( renderer, "SwiftShader" ) || strcasestr( renderer, "software rasterizer" ))
                failure = "WineMetalGL software renderer rejected";
        }
        wmgl.make_current( NULL, NULL, NULL );
    }
    wmgl.context_destroy( probe );
    if (failure) return fail_graphics( failure );

    driver.p_get_proc_address = wmgl.get_proc_address;
    *driver_funcs = &driver;
    TRACE( "WineMetalGL driver initialized with Wine-managed buffers\n" );
    return STATUS_SUCCESS;
}
