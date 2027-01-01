/* Check the actual win32u drawable lifecycle without booting a Windows process.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#define WINE_NO_DEBUG_MSGS
#define WINE_NO_TRACE_MSGS
#include "../opengl.c"
#include <stdio.h>

static struct client_surface client;
static unsigned int returns;
static BOOL wrapped, fail;
static struct opengl_drawable *held;

WND *get_win_ptr( HWND hwnd ) { return WND_DESKTOP; }

struct client_surface *get_unused_client_surface( HWND hwnd, int format, BOOL raw )
{
    assert( !client.ref );
    client.hwnd = hwnd;
    client.ref = 1;
    return &client;
}

HWND get_client_surface_window( struct client_surface *surface ) { return surface->hwnd; }

BOOL client_surface_get_size( struct client_surface *surface, SIZE *virt, SIZE *monitor )
{
    *virt = *monitor = (SIZE){320, 240};
    return TRUE;
}

void client_surface_add_ref( struct client_surface *surface ) { ++surface->ref; }

void client_surface_release( struct client_surface *surface )
{
    assert( surface->ref > 0 );
    --surface->ref;
}

void use_window_client_surface( struct client_surface *surface, BOOL use )
{
    if (use) return;
    ++returns;
    client_surface_add_ref( surface ); /* unused_surfaces owns one reference */
}

BOOL emulate_modeset;
static void destroy( struct opengl_drawable *drawable ) {}
static BOOL present( struct opengl_drawable *drawable, SIZE size ) { return TRUE; }

static BOOL create( struct client_surface *surface, int format, struct opengl_drawable **out )
{
    static const struct opengl_drawable_funcs basic = { .size = sizeof(struct opengl_drawable), .destroy = destroy };
    static const struct opengl_drawable_funcs host = { .size = sizeof(struct opengl_drawable), .destroy = destroy,
                                                        .present_fbo = present };
    struct opengl_drawable *drawable = opengl_drawable_create( wrapped ? &host : &basic, format, surface, NULL );

    if (fail)
    {
        opengl_drawable_release( drawable ); /* e.g., eglCreateWindowSurface failed */
        return FALSE;
    }
    *out = drawable;
    return TRUE;
}

int main(void)
{
    static const struct opengl_driver_funcs driver = { .p_surface_create = create };
    struct wgl_pixel_format format = {0};
    struct opengl_drawable *drawable;
    unsigned int i, failures = 0;

    driver_funcs = &driver;
    pixel_formats = &format;
    format.pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL;
    format.pfd.cColorBits = 24;
    formats_count = 1;
    for (i = 0; i < 5; ++i)
    {
        returns = 0;
        wrapped = i == 1 || i == 3;
        fail = i == 2;
        emulate_modeset = i == 4;
        drawable = get_window_unused_drawable( (HWND)0x1234, 1, FALSE );
        assert( !!drawable == !fail );
        if (wrapped || emulate_modeset) assert( drawable->funcs == &framebuffer_surface_funcs );
        if (i == 3)
        {
            /* A thread context can still own the driver drawable after the wrapper dies. */
            held = framebuffer_from_opengl_drawable( drawable )->target;
            opengl_drawable_add_ref( held );
        }
        if (drawable) opengl_drawable_release( drawable );
        if (held)
        {
            assert( !returns && client.ref == 1 );
            opengl_drawable_release( held );
            held = NULL;
        }
        printf( "case=%u returns=%u refs=%d\n", i, returns, (int)client.ref );
        if (returns != 1 || client.ref != 1) ++failures;
        while (client.ref) client_surface_release( &client );
    }
    return !!failures;
}
