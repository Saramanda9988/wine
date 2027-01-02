/* Umeshu offscreen Mac driver. SPDX-License-Identifier: LGPL-2.1-or-later */
#if 0
#pragma makedep unix
#endif
#include "config.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "macdrv.h"
#include "wine/umeshu_diagnostic_unix.h"
#include "umeshu_macdrv_metal.h"
#include "umeshu_opengl.h"
#include "../wineandroid.drv/umeshu_protocol.h"

WINE_DEFAULT_DEBUG_CHANNEL(macdrv);

const char *umeshu_macdrv_host_path(void)
{
    const char *path = getenv( "UMESHU_HOST_SOCKET" );
    const char *mode = getenv( "UMESHU_MACOS_PRESENT" );
    return path && *path && mode && !strcmp( mode, "host" ) ? path : NULL;
}

/* Back every registration with an unlinked file. The FD is sent once, the
 * mapped pixels are reused only after a matching frame release. */
static int create_shared_memory( size_t size )
{
    char path[] = "/tmp/umeshu-gdi.XXXXXX";
    int fd = mkstemp( path );
    if (fd < 0) return -1;
    if (unlink( path ) || fcntl( fd, F_SETFD, FD_CLOEXEC ) || ftruncate( fd, size ))
    {
        close( fd );
        return -1;
    }
    return fd;
}

static RECT virtual_screen_rect;
#define WINDOW_FORMAT_RGBA_8888 1u
#include "../wineandroid.drv/umeshu_bridge.h"

/* Keep the direct parent, so SetParent also moves nested swapchains. Child
 * windows share a top-level surface and never register independent geometry.
 * win32u calls pDestroyWindow for thread teardown as well. */
static struct child_window
{
    struct child_window *next;
    HWND hwnd, parent;
} *children[256];

static struct child_window **child_slot( HWND hwnd )
{
    struct child_window **slot = &children[(HandleToULong( hwnd ) >> 1) % ARRAY_SIZE(children)];
    while (*slot && (*slot)->hwnd != hwnd) slot = &(*slot)->next;
    return slot;
}

static void track_parent( HWND hwnd, HWND parent )
{
    struct child_window **slot, *child;
    if (parent && parent == NtUserGetDesktopWindow()) parent = NULL;
    pthread_mutex_lock( &mutex );
    slot = child_slot( hwnd );
    child = *slot;
    if (!parent && child)
    {
        *slot = child->next;
        free( child );
    }
    else if (parent && (child || (child = calloc( 1, sizeof(*child) ))))
    {
        child->hwnd = hwnd;
        child->parent = parent;
        *slot = child;
    }
    pthread_mutex_unlock( &mutex );
}

/* Called also by the graphics producers on non-Wine threads. No NtUser
 * functions may be used here. The primary ID remains 1 across handoffs. */
static struct bridge_window *presentation_window( HWND hwnd )
{
    struct bridge_window *w;
    struct child_window *child;
    unsigned int depth = 0;

    /* Bound transient cycles during concurrent reparenting. */
    while (depth++ < 256 && (child = *child_slot( hwnd ))) hwnd = child->parent;
    if (attached && foreground && (w = find_window( hwnd )) && !w->minimized && (w == primary || w->popup))
        return w;
    return NULL;
}

uint64_t umeshu_macdrv_window_id( void *hwnd )
{
    struct bridge_window *w;
    uint64_t id = 0;

    if (!enabled) return 0;
    pthread_mutex_lock( &mutex );
    if ((w = presentation_window( hwnd )))
    {
        w->gpu_active = TRUE;
        id = window_id( w );
    }
    pthread_mutex_unlock( &mutex );
    return id;
}

unsigned int umeshu_macdrv_refresh_mhz(void)
{
    return display.max_refresh_mhz;
}

/* The host uses the swapchain category for GPU-produced frames, just as for
 * Metal. Reuse the control socket and its slot release tracking for WGL.
 * No buffer is made global and no GL work runs under the bridge mutex. */
int umeshu_macdrv_publish_gl( void *hwnd, int width, int height, const uint32_t *bgra, size_t stride )
{
    struct umeshu_frame_present_payload frame = {.backend = UMESHU_BACKEND_VULKAN_SWAPCHAIN};
    struct damage_region damage = {0};
    struct bridge_window *w;
    BOOL ok = TRUE;
    int x, y;

    if (!bgra || width <= 0 || height <= 0 || stride < (size_t)width * 4 || stride % 4) return FALSE;
    pthread_mutex_lock( &mutex );
    if (!(w = presentation_window( hwnd ))) goto done;
    w->gpu_active = TRUE;
    frame.window_id = window_id( w );
    if (!(ok = prepare_buffer( frame.window_id, width, height ))) goto done;
    add_damage( &damage, (RECT){0, 0, width, height} );
    if (!(ok = reserve_ring_slot( w, &damage ))) goto done;
    for (y = 0; y < height; y++)
    {
        const uint32_t *src = bgra + y * (stride / 4);
        DWORD *dst = ring_slots[buffer.slot].bits + (size_t)y * width;
        for (x = 0; x < width; x++)
        {
            uint32_t pixel = src[x];
            dst[x] = 0xff000000u | ((pixel & 0xff0000) >> 16) | (pixel & 0xff00) | ((pixel & 0xff) << 16);
        }
    }
    /* GL updates the slot only; the next GDI frame must refresh its retained image. */
    full_redraw = TRUE;
    if ((ok = submit_ring_slot( &frame, &damage ))) ++frame_number;
done:
    pthread_mutex_unlock( &mutex );
    return ok;
}

static UINT update_displays( const struct gdi_device_manager *manager, void *param )
{
    const DWORD flags = DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | DISPLAY_DEVICE_PRIMARY_DEVICE |
                        DISPLAY_DEVICE_VGA_COMPATIBLE;
    struct pci_id pci_id = {0};
    struct gdi_monitor monitor = {.rc_monitor = virtual_screen_rect, .rc_work = virtual_screen_rect};
    DEVMODEW mode = {
        .dmSize = sizeof(mode),
        .dmFields = DM_DISPLAYORIENTATION | DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL |
                    DM_DISPLAYFLAGS | DM_DISPLAYFREQUENCY,
        .dmBitsPerPel = 32,
        .dmPelsWidth = virtual_screen_rect.right,
        .dmPelsHeight = virtual_screen_rect.bottom,
        .dmDisplayFrequency = display.max_refresh_mhz ? max( 1, display.max_refresh_mhz / 1000 ) : 60,
    };
    DEVMODEW current = mode;

    current.dmFields |= DM_POSITION;
    manager->add_gpu( NULL, &pci_id, NULL, param );
    manager->add_source( "Default", flags, NtUserGetSystemDpiForProcess( NULL ), param );
    manager->add_monitor( &monitor, param );
    manager->add_modes( &current, 1, &mode, param );
    return STATUS_SUCCESS;
}

struct host_surface
{
    struct window_surface base;
    RECT *clips;
    UINT count;
};

static void set_clip( struct window_surface *surface, const RECT *rects, UINT count )
{
    struct host_surface *s = CONTAINING_RECORD( surface, struct host_surface, base );
    free( s->clips );
    s->clips = NULL;
    s->count = 0;
    if (count && (s->clips = malloc( count * sizeof(*rects) )))
    {
        memcpy( s->clips, rects, count * sizeof(*rects) );
        s->count = count;
    }
}

static BOOL flush( struct window_surface *surface, const RECT *rect, const RECT *dirty,
                   const BITMAPINFO *color_info, const void *color_bits, BOOL shape_changed,
                   const BITMAPINFO *shape_info, const void *shape_bits )
{
    struct host_surface *s = CONTAINING_RECORD( surface, struct host_surface, base );
    return umeshu_bridge_flush_surface( surface, rect, dirty, color_info, color_bits, s->clips, s->count );
}

static void destroy( struct window_surface *surface )
{
    struct host_surface *s = CONTAINING_RECORD( surface, struct host_surface, base );
    free( s->clips );
}

static BOOL create_surface( HWND hwnd, BOOL layered, const RECT *rect, struct window_surface **surface )
{
    static const struct window_surface_funcs funcs = {
        .size = sizeof(struct host_surface), .set_clip = set_clip, .flush = flush, .destroy = destroy,
    };
    int width = rect->right - rect->left, height = rect->bottom - rect->top;
    BITMAPINFO info = { .bmiHeader = {
        .biSize = sizeof(BITMAPINFOHEADER), .biWidth = width, .biHeight = -height,
        .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB, .biSizeImage = (UINT)width * height * 4,
    } };

    if (*surface && (*surface)->funcs == &funcs) return TRUE;
    if (*surface) window_surface_release( *surface );
    *surface = window_surface_create( &funcs, hwnd, rect, &info, 0 );
    return !!*surface;
}

static BOOL create_window( HWND hwnd )
{
    if (hwnd == NtUserGetDesktopWindow())
    {
        UINT context = NtUserSetThreadDpiAwarenessContext( NTUSER_DPI_PER_MONITOR_AWARE );
        NtUserClipCursor( NULL );
        NtUserSetCursorPos( virtual_screen_rect.right / 2, virtual_screen_rect.bottom / 2 );
        NtUserSetThreadDpiAwarenessContext( context );
    }
    else track_parent( hwnd, NtUserGetAncestor( hwnd, GA_PARENT ) );
    return TRUE;
}

static void destroy_window( HWND hwnd )
{
    track_parent( hwnd, NULL );
    umeshu_bridge_destroy_window( hwnd );
}

static BOOL window_pos_changing( HWND hwnd, UINT flags, BOOL shaped, const struct window_rects *rects )
{
    return NtUserGetAncestor( hwnd, GA_PARENT ) == NtUserGetDesktopWindow();
}

static void window_pos_changed( HWND hwnd, HWND after, HWND owner, UINT flags,
                                const struct window_rects *rects, struct window_surface *surface )
{
    UINT style = NtUserGetWindowLongW( hwnd, GWL_STYLE );
    /* The first position callback precedes WM_CREATE and pCreateWindow. */
    if (style & WS_CHILD) track_parent( hwnd, NtUserGetAncestor( hwnd, GA_PARENT ) );
    umeshu_bridge_window_changed( hwnd, rects, style );
}

static void set_parent( HWND hwnd, HWND parent, HWND old_parent )
{
    track_parent( hwnd, parent );
    if (parent != NtUserGetDesktopWindow()) umeshu_bridge_destroy_window( hwnd );
}

static void set_style( HWND hwnd, INT offset, STYLESTRUCT *style )
{
    if (offset != GWL_STYLE) return;
    if ((style->styleOld & WS_VISIBLE) && !(style->styleNew & WS_VISIBLE))
        umeshu_bridge_destroy_window( hwnd );
    else if ((style->styleOld ^ style->styleNew) & WS_DISABLED)
        umeshu_bridge_set_disabled( hwnd, !!(style->styleNew & WS_DISABLED) );
}

static LRESULT window_message( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
    if (msg == WM_WINE_FIRST_DRIVER_MSG)
    {
        if (umeshu_bridge_window_is_gpu_active( hwnd ))
            NtUserRedrawWindow( hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN );
        else
            NtUserExposeWindowSurface( hwnd, 0, NULL );
    }
    return 0;
}

static BOOL process_events( DWORD mask )
{
    return umeshu_bridge_process_events();
}

static UINT host_opengl_init( UINT version, const struct opengl_funcs *funcs,
                              const struct opengl_driver_funcs **driver )
{
    UINT status = macdrv_OpenGLInit( version, funcs, driver );
    /* WineMetalGL reports the exact reason for a failed driver startup. */
    if (status && status != STATUS_UNSUCCESSFUL)
        umeshu_diagnostic_send( UMESHU_DIAG_GRAPHICS_FAILED, status, 0, "winemac.drv",
                                "OpenGL initialization failed for the offscreen host" );
    return status;
}

static const struct user_driver_funcs host_funcs = {
    .dc_funcs.priority = GDI_PRIORITY_GRAPHICS_DRV,
    .pUpdateDisplayDevices = update_displays,
    .pCreateWindow = create_window,
    .pActivateWindow = umeshu_bridge_activate,
    .pThreadDetach = umeshu_bridge_thread_detach,
    .pDestroyWindow = destroy_window,
    .pProcessEvents = process_events,
    .pSetParent = set_parent,
    .pSetWindowStyle = set_style,
    .pWindowMessage = window_message,
    .pWindowPosChanging = window_pos_changing,
    .pCreateClientSurface = macdrv_CreateClientSurface,
    .pCreateWindowSurface = create_surface,
    .pWindowPosChanged = window_pos_changed,
    .pVulkanInit = macdrv_VulkanInit,
    .pOpenGLInit = host_opengl_init,
};

static int connect_host( const char *path, uint32_t role )
{
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    struct umeshu_handshake_payload hello = {getpid(), role};
    union control_payload p;
    int fd;

    if (strlen(path) >= sizeof(addr.sun_path)) return -1;
    strcpy( addr.sun_path, path );
    if ((fd = socket( AF_UNIX, SOCK_STREAM, 0 )) < 0) return -1;
    if (fcntl( fd, F_SETFD, FD_CLOEXEC ) || connect( fd, (struct sockaddr *)&addr, sizeof(addr) ) ||
        !send_packet( fd, UMESHU_MSG_HANDSHAKE, &hello, sizeof(hello), -1 ) ||
        read_packet( fd, &p, now_ms() + 3000 ) != UMESHU_MSG_HANDSHAKE_ACK)
    {
        close( fd );
        return -1;
    }
    display = p.hello;
    return fd;
}

NTSTATUS umeshu_macdrv_host_init( const char *path )
{
    pthread_t reader;
    union control_payload p;

    control_fd = connect_host( path, UMESHU_ROLE_WINEANDROID_DRV | UMESHU_ROLE_FLAG_FRAME_RELEASE );
    /* Older hosts reject the role extension. Reconnect with a plain role
     * and publish immutable mappings instead of assuming buffer release. */
    if (control_fd < 0) control_fd = connect_host( path, UMESHU_ROLE_WINEANDROID_DRV );
    if (control_fd < 0) goto failed;

    if (!display.display_width || !display.display_height || display.display_width > 16384 ||
        display.display_height > 16384 ||
        read_packet( control_fd, &p, now_ms() + 3000 ) != UMESHU_MSG_SURFACE_DELIVERED ||
        p.delivery.window_id != 1 || !p.delivery.surface_generation ||
        p.delivery.producer != UMESHU_BACKEND_GDI_SURFACE) goto failed;

    delivery = p.delivery;
    SetRect( &virtual_screen_rect, 0, 0, display.display_width, display.display_height );
    attached = full_redraw = TRUE;
    acknowledge( UMESHU_SURFACE_ACK_ATTACHED );
    if (pthread_create( &reader, NULL, control_reader, NULL )) goto failed;
    pthread_detach( reader );
    enabled = TRUE;
    __wine_set_user_driver( &host_funcs, WINE_GDI_DRIVER_VERSION );
    return STATUS_SUCCESS;
failed:
    ERR( "Umeshu host connection or surface delivery failed\n" );
    if (control_fd >= 0) close( control_fd );
    control_fd = -1;
    return STATUS_UNSUCCESSFUL;
}
