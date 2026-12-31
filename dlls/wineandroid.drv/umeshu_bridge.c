/* Standalone Android GDI driver transport. SPDX-License-Identifier: LGPL-2.1-or-later */
#if 0
#pragma makedep unix
#endif
#include "config.h"
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <linux/memfd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "android.h"
#include "umeshu_protocol.h"
#include "wine/debug.h"
#include "wine/server.h"

/* Wine 12 stripped native_handle_t / ANativeWindowBuffer details from android_native.h. */
#ifndef ANDROID_NATIVE_BUFFER_MAGIC
#define ANDROID_NATIVE_BUFFER_MAGIC ANDROID_NATIVE_MAKE_CONSTANT('_','b','f','r')
#endif

typedef struct native_handle
{
    int version;
    int numFds;
    int numInts;
    int data[0];
} native_handle_t;

typedef const native_handle_t *buffer_handle_t;

struct ANativeWindowBuffer
{
    struct android_native_base_t common;
    int width;
    int height;
    int stride;
    int format;
    int usage;
    void *reserved[2];
    buffer_handle_t handle;
    void *reserved_proc[8];
};

WINE_DEFAULT_DEBUG_CHANNEL(android);

#define CHECK_SIZE(name, n) _Static_assert(sizeof(struct umeshu_##name) == (n), #name)
CHECK_SIZE(packet_header, 16);
CHECK_SIZE(handshake_payload, 8);
CHECK_SIZE(handshake_ack_payload, 16);
CHECK_SIZE(buffer_register_payload, 32);
CHECK_SIZE(frame_present_payload, 296);
CHECK_SIZE(window_geometry_payload, 32);
CHECK_SIZE(input_event_payload, 32);
CHECK_SIZE(lifecycle_cmd_payload, 8);
CHECK_SIZE(surface_delivered_payload, 32);
CHECK_SIZE(surface_release_payload, 16);
CHECK_SIZE(surface_ack_payload, 40);

_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "v2 wire byte order");

/* Wine and the host both run little-endian. Each direction has one reader;
 * the state mutex serializes complete outgoing messages, including short writes. */
static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime( CLOCK_MONOTONIC, &ts );
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int wait_fd( int fd, short events, int64_t deadline )
{
    struct pollfd p = {fd, events, 0};
    int ret;
    do
    {
        int64_t left = deadline < 0 ? -1 : deadline - now_ms();
        if (deadline >= 0 && left <= 0) return 0;
        ret = poll( &p, 1, (int)left );
    } while (ret < 0 && errno == EINTR);
    return ret > 0 && (p.revents & events);
}

static int read_all( int fd, void *buf, size_t size, int64_t deadline )
{
    char *p = buf;
    while (size && wait_fd( fd, POLLIN, deadline ))
    {
        ssize_t n = recv( fd, p, size, MSG_DONTWAIT );
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) break;
        p += n;
        size -= n;
    }
    return !size;
}

static int send_packet( int fd, uint16_t kind, const void *payload, size_t size, int right )
{
    struct umeshu_packet_header h = {UMESHU_PROTOCOL_MAGIC, UMESHU_PROTOCOL_VERSION, kind, right >= 0, size};
    union { struct cmsghdr align; char bytes[CMSG_SPACE(sizeof(int))]; } control;
    char packet[sizeof(h) + sizeof(struct umeshu_frame_present_payload)];
    struct iovec iov = {packet, sizeof(h) + size};
    struct msghdr msg = {0};
    int64_t deadline = now_ms() + 3000;

    if (fd < 0 || size > sizeof(packet) - sizeof(h)) return 0;
    memcpy( packet, &h, sizeof(h) );
    memcpy( packet + sizeof(h), payload, size );
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    if (right >= 0)
    {
        struct cmsghdr *c;
        memset( &control, 0, sizeof(control) );
        msg.msg_control = control.bytes;
        msg.msg_controllen = sizeof(control.bytes);
        c = CMSG_FIRSTHDR( &msg );
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy( CMSG_DATA(c), &right, sizeof(right) );
    }
    while (iov.iov_len && wait_fd( fd, POLLOUT, deadline ))
    {
        ssize_t n = sendmsg( fd, &msg, MSG_NOSIGNAL | MSG_DONTWAIT );
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) break;
        msg.msg_control = NULL; /* SCM_RIGHTS travels with the first byte only. */
        msg.msg_controllen = 0;
        iov.iov_base = (char *)iov.iov_base + n;
        iov.iov_len -= n;
    }
    if (iov.iov_len) shutdown( fd, SHUT_RDWR );
    return !iov.iov_len;
}

union control_payload
{
    struct umeshu_handshake_ack_payload hello;
    struct umeshu_surface_delivered_payload delivery;
    struct umeshu_surface_release_payload release;
    struct umeshu_input_event_payload input;
    struct umeshu_lifecycle_cmd_payload lifecycle;
    struct umeshu_window_geometry_payload geometry;
    struct umeshu_producer_switch_payload producer;
    struct umeshu_input_activity_payload activity;
};

static uint16_t read_packet( int fd, union control_payload *p, int64_t deadline )
{
    struct umeshu_packet_header h;
    size_t size;
    if (!read_all( fd, &h, sizeof(h), deadline ) || h.magic != UMESHU_PROTOCOL_MAGIC ||
        h.version != UMESHU_PROTOCOL_VERSION || h.attached_fds) return 0;
    switch (h.kind)
    {
    case UMESHU_MSG_HANDSHAKE_ACK: size = sizeof(p->hello); break;
    case UMESHU_MSG_SURFACE_DELIVERED: size = sizeof(p->delivery); break;
    case UMESHU_MSG_SURFACE_RELEASE: size = sizeof(p->release); break;
    case UMESHU_MSG_LIFECYCLE_CMD: size = sizeof(p->lifecycle); break;
    case UMESHU_MSG_INPUT_EVENT: size = sizeof(p->input); break;
    case UMESHU_MSG_WINDOW_GEOMETRY: size = sizeof(p->geometry); break;
    case UMESHU_MSG_PRODUCER_SWITCH: size = sizeof(p->producer); break;
    case UMESHU_MSG_INPUT_ACTIVITY: size = sizeof(p->activity); break;
    default: return 0;
    }
    return h.payload_len == size && read_all( fd, p, size, deadline ) ? h.kind : 0;
}

/* A native pthread has no Wine TEB. Wake the owning Wine message queue and
 * perform all win32u operations there. Queues belong to GUI threads. */
enum lifecycle_action
{
    ACTION_BACKGROUND = WM_WINE_FIRST_DRIVER_MSG + 1,
    ACTION_FOREGROUND,
    ACTION_KEEP_ONSCREEN,
    ACTION_CLOSE,
};

struct action
{
    struct action *next;
    HWND hwnd;
    UINT msg;
    uint64_t epoch;
    struct umeshu_input_event_payload input;
};
struct gui_queue
{
    int pipe[2];
    struct action *first, *last;
    unsigned int count;
};
static __thread struct gui_queue gui = {.pipe = {-1, -1}};

struct bridge_window
{
    struct list entry;
    HWND hwnd;
    struct gui_queue *queue;
    HWND owner;
    BOOL minimized, popup, disabled, owner_disabled;
    struct window_rects rects;
    RECT last_clamped_client;
    struct umeshu_vk_window *vk;
    uint64_t vk_epoch, vk_slots[UMESHU_MAX_SWAPCHAIN_SLOTS];
    uint32_t vk_generation;
};
static struct list windows = LIST_INIT(windows);
static struct bridge_window *primary;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static int control_fd = -1;
static BOOL enabled, foreground = TRUE, attached, full_redraw, close_pending;
static struct umeshu_handshake_ack_payload display;
static struct umeshu_surface_delivered_payload delivery;
static uint64_t frame_number, input_epoch;
static ANativeWindow *native_window, *pending_window;
static uint32_t pending_generation;
static typeof(ANativeWindow_acquire) *acquire_window;
static typeof(ANativeWindow_release) *release_window;
static typeof(ANativeWindow_lock) *lock_window;
static typeof(ANativeWindow_unlockAndPost) *post_window;
static typeof(ANativeWindow_setBuffersGeometry) *set_geometry;
static int (*create_shared_memory)( const char *, size_t );

struct AHardwareBuffer;

struct umeshu_ahb_desc
{
    uint32_t width;
    uint32_t height;
    uint32_t layers;
    uint32_t format;
    uint64_t usage;
    uint32_t stride;
    uint32_t rfu0;
    uint64_t rfu1;
};
_Static_assert(sizeof(struct umeshu_ahb_desc) == 40, "AHardwareBuffer_Desc");

#define UMESHU_AHB_FORMAT_R8G8B8A8_UNORM     1u
#define UMESHU_AHB_USAGE_GPU_SAMPLED_IMAGE   (1ULL << 8)
#define UMESHU_AHB_USAGE_GPU_FRAMEBUFFER     (1ULL << 9)
#define UMESHU_AHB_USAGE_COMPOSER_OVERLAY    (1ULL << 11)
#define UMESHU_AHB_USAGE_REQUIRED            (UMESHU_AHB_USAGE_GPU_SAMPLED_IMAGE | \
                                              UMESHU_AHB_USAGE_GPU_FRAMEBUFFER | \
                                              UMESHU_AHB_USAGE_COMPOSER_OVERLAY)

static int  (*ahb_allocate)( const struct umeshu_ahb_desc *desc, struct AHardwareBuffer **out );
static void (*ahb_acquire)( struct AHardwareBuffer *buffer );
static void (*ahb_release)( struct AHardwareBuffer *buffer );
static void (*ahb_describe)( const struct AHardwareBuffer *buffer, struct umeshu_ahb_desc *out );
static int  (*ahb_send_handle)( const struct AHardwareBuffer *buffer, int socket_fd );
static struct ANativeWindowBuffer *(*ahb_to_anb)( struct AHardwareBuffer *buffer );
static const void *(*ahb_get_native_handle)( const struct AHardwareBuffer *buffer );

#define UMESHU_RING_SLOTS 4
struct damage_region
{
    RECT rects[UMESHU_MAX_DIRTY_RECTS];
    unsigned int count;
    BOOL collapsed;
};

struct shared_slot
{
    DWORD *bits;
    size_t size;
    uint32_t generation;
    int width, height;
    struct damage_region pending;
};

static struct
{
    DWORD *bits;
    size_t size;
    int width, height;
    uint32_t slot;
    uint64_t window_id;
    uintptr_t surface_id;
} buffer = {.slot = UMESHU_RING_SLOTS - 1};
static struct shared_slot ring_slots[UMESHU_RING_SLOTS];

BOOL umeshu_bridge_is_active(void) { return enabled; }

static BOOL init_gui_queue(void)
{
    HANDLE handle;
    int fds[2], status;
    if (gui.pipe[0] >= 0) return TRUE;
    if (pipe2( fds, O_NONBLOCK | O_CLOEXEC )) return FALSE;
    if (!(status = wine_server_fd_to_handle( fds[0], GENERIC_READ | SYNCHRONIZE, 0, &handle )))
    {
        SERVER_START_REQ( set_queue_fd )
        {
            req->handle = wine_server_obj_handle( handle );
            status = wine_server_call( req );
        }
        SERVER_END_REQ;
        NtClose( handle );
    }
    if (status)
    {
        close( fds[0] );
        close( fds[1] );
        return FALSE;
    }
    memcpy( gui.pipe, fds, sizeof(fds) );
    return TRUE;
}

/* Protected by mutex. */
static struct bridge_window *find_window( HWND hwnd )
{
    struct bridge_window *w;
    LIST_FOR_EACH_ENTRY( w, &windows, struct bridge_window, entry ) if (w->hwnd == hwnd) return w;
    return NULL;
}

/* The session primary keeps its historical alias. Popup ids must match in
 * geometry, buffer registrations, frame submissions and targeted input. */
static uint64_t window_id( const struct bridge_window *w )
{
    return w->popup ? HandleToULong( w->hwnd ) : 1;
}

/* One wake byte per non-empty queue. */
static void enqueue_window( struct bridge_window *w, UINT msg, const struct umeshu_input_event_payload *input )
{
    struct gui_queue *q;
    struct action *a;
    ssize_t n;
    if (!w) return;
    q = w->queue;
    if (input && input->kind == UMESHU_INPUT_POINTER_MOVE && q->last && !q->last->msg &&
        q->last->hwnd == w->hwnd && q->last->epoch == input_epoch && q->last->input.kind == input->kind)
    {
        q->last->input = *input;
        return;
    }
    if (q->count >= 4096 || !(a = calloc( 1, sizeof(*a) )))
    {
        if (control_fd >= 0) shutdown( control_fd, SHUT_RDWR );
        return;
    }
    a->hwnd = w->hwnd;
    a->msg = msg;
    a->epoch = input_epoch;
    if (input) a->input = *input;
    if (q->last) q->last->next = a;
    else
    {
        do n = write( q->pipe[1], "w", 1 ); while (n < 0 && errno == EINTR);
        q->first = a;
    }
    q->last = a;
    q->count++;
}

static void enqueue( UINT msg, const struct umeshu_input_event_payload *input )
{
    struct bridge_window *w = primary;

    if (msg == WM_ANDROID_REFRESH)
    {
        LIST_FOR_EACH_ENTRY( w, &windows, struct bridge_window, entry )
            if (w->popup || w == primary) enqueue_window( w, msg, NULL );
        return;
    }
    if (input && input->window_id > 1)
    {
        LIST_FOR_EACH_ENTRY( w, &windows, struct bridge_window, entry )
            if (w->popup && window_id( w ) == input->window_id)
            {
                enqueue_window( w, msg, input );
                return;
            }
        return;
    }
    enqueue_window( w, msg, input );
}

static void inject( HWND hwnd, const RECT *client, const struct umeshu_input_event_payload *e )
{
    static const DWORD down[] = {0, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN};
    static const DWORD up[] = {0, MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
    INPUT in = {0};
    HWND focus = NtUserGetForegroundWindow();

    /* Keep untargeted broadcasts and cross-window keyboard input restricted to
     * the local foreground window. When foreground is NULL or owned by another
     * process (e.g. explorer.exe or a closed splash/video window), activate the
     * host-selected target window so input cannot deadlock on lost focus. */
    if (hwnd != focus)
    {
        BOOL local;
        if (!e->window_id) return;
        pthread_mutex_lock( &mutex );
        local = focus && !!find_window( focus );
        pthread_mutex_unlock( &mutex );
        if (local)
        {
            if (e->kind > UMESHU_INPUT_MOUSE_WHEEL) return;
        }
        else
        {
            NtUserSetForegroundWindowInternal( hwnd );
        }
    }
    switch (e->kind)
    {
    case UMESHU_INPUT_KEY_DOWN:
    case UMESHU_INPUT_KEY_UP:
        if (!e->code || e->code > 255) return;
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = e->code; /* Win32 VK, not Android KeyEvent.KEYCODE_*. */
        in.ki.wScan = ANDROID_MapVirtualKeyEx( e->code, MAPVK_VK_TO_VSC_EX, 0 );
        if (in.ki.wScan & 0xff00) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        in.ki.wScan &= 0xff;
        if (e->kind == UMESHU_INPUT_KEY_UP) in.ki.dwFlags |= KEYEVENTF_KEYUP;
        NtUserSendHardwareInput( 0, 0, &in, 0 ); /* route to keyboard focus */
        return;
    case UMESHU_INPUT_UNICODE_CHAR:
    {
        WORD units[2];
        unsigned int count = 0, i;
        if (!e->code || e->code > 0x10ffffu || (e->code >= 0xd800u && e->code <= 0xdfffu)) return;
        if (e->code <= 0xffffu)
        {
            units[count++] = (WORD)e->code;
        }
        else
        {
            uint32_t cp = e->code - 0x10000u;
            units[count++] = (WORD)(0xd800u + (cp >> 10));
            units[count++] = (WORD)(0xdc00u + (cp & 0x3ffu));
        }
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = 0;
        for (i = 0; i < count; ++i)
        {
            in.ki.wScan = units[i];
            in.ki.dwFlags = KEYEVENTF_UNICODE;
            NtUserSendHardwareInput( 0, 0, &in, 0 );
            in.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
            NtUserSendHardwareInput( 0, 0, &in, 0 );
        }
        return;
    }
    case UMESHU_INPUT_MOUSE_DOWN:
    case UMESHU_INPUT_MOUSE_UP:
        if (!e->code || e->code >= ARRAY_SIZE(down)) return;
        in.mi.dwFlags = e->kind == UMESHU_INPUT_MOUSE_DOWN ? down[e->code] : up[e->code];
        break;
    case UMESHU_INPUT_MOUSE_WHEEL:
        in.mi.dwFlags = MOUSEEVENTF_WHEEL;
        in.mi.mouseData = e->value;
        break;
    case UMESHU_INPUT_POINTER_MOVE: break;
    default: return;
    }
    in.type = INPUT_MOUSE;
    /* NtUserSendHardwareInput takes physical desktop pixels, including for
     * ABSOLUTE. NtUserSendInput's 16-bit normalization does not apply. */
    in.mi.dx = min( (int64_t)client->left + max( 0, e->x ), (int64_t)client->right - 1 );
    in.mi.dy = min( (int64_t)client->top + max( 0, e->y ), (int64_t)client->bottom - 1 );
    in.mi.dwFlags |= MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
    NtUserSendHardwareInput( hwnd, 0, &in, 0 );
}

/* Keep visible top-level client rects inside virtual_screen_rect so wineserver's
 * desktop cursor clip cannot make part of the game window unreachable (e.g. when a
 * game restores saved window coordinates from a larger PC monitor, or when a 1080p
 * windowed game's title bar pushes its bottom edge past the phone screen height). */
static BOOL compute_onscreen_window_pos( const struct window_rects *rects, int *out_x, int *out_y )
{
    const RECT *vr = &virtual_screen_rect;
    const RECT *wr = &rects->window;
    const RECT *cr = &rects->client;
    int sw = vr->right - vr->left, sh = vr->bottom - vr->top;
    int cw = cr->right - cr->left, ch = cr->bottom - cr->top;
    int ww = wr->right - wr->left, wh = wr->bottom - wr->top;
    int dx = 0, dy = 0, nx, ny;

    if (sw <= 0 || sh <= 0 || cw <= 0 || ch <= 0) return FALSE;
    if (cw <= sw)
    {
        if (cr->left < vr->left) dx = vr->left - cr->left;
        else if (cr->right > vr->right) dx = vr->right - cr->right;
    }
    else if (cr->left != vr->left) dx = vr->left - cr->left;

    if (ch <= sh)
    {
        if (cr->top < vr->top) dy = vr->top - cr->top;
        else if (cr->bottom > vr->bottom) dy = vr->bottom - cr->bottom;
    }
    else if (cr->top != vr->top) dy = vr->top - cr->top;

    if (!dx && !dy) return FALSE;
    nx = wr->left + dx;
    ny = wr->top + dy;
    if (ww <= sw)
    {
        if (nx < vr->left) nx = vr->left;
        else if (nx + ww > vr->right) nx = vr->right - ww;
    }
    if (wh <= sh)
    {
        if (ny < vr->top) ny = vr->top;
        else if (ny + wh > vr->bottom) ny = vr->bottom - wh;
    }
    if (nx == wr->left && ny == wr->top) return FALSE;
    *out_x = nx;
    *out_y = ny;
    return TRUE;
}

/* Run on the owning GUI thread, outside the bridge mutex. The application
 * may veto SC_CLOSE or display a modal confirmation window. */
static void request_window_close( HWND hwnd )
{
    HMENU menu;

    if ((NtUserGetClassLongW( hwnd, GCL_STYLE ) & CS_NOCLOSE) ||
        (NtUserGetWindowLongW( hwnd, GWL_STYLE ) & WS_DISABLED)) return;
    if ((menu = NtUserGetSystemMenu( hwnd, FALSE )))
    {
        UINT state = NtUserThunkedMenuItemInfo( menu, SC_CLOSE, MF_BYCOMMAND, NtUserGetMenuState, NULL, NULL );
        if (state == ~0u || (state & (MF_DISABLED | MF_GRAYED))) return;
    }
    NtUserPostMessage( hwnd, WM_SYSCOMMAND, SC_CLOSE, 0 );
}

BOOL umeshu_bridge_process_events(void)
{
    struct action *a, *next;
    char byte;
    if (gui.pipe[0] < 0) return TRUE;
    pthread_mutex_lock( &mutex );
    while (read( gui.pipe[0], &byte, 1 ) < 0 && errno == EINTR) {}
    a = gui.first;
    gui.first = gui.last = NULL;
    gui.count = 0;
    pthread_mutex_unlock( &mutex );
    for (; a; a = next)
    {
        RECT client;
        struct bridge_window *w;
        BOOL valid, minimized;
        next = a->next;
        pthread_mutex_lock( &mutex );
        w = find_window( a->hwnd );
        valid = w && (w == primary || (w->popup && !w->minimized)) &&
                (a->msg || (!w->disabled && a->epoch == input_epoch && foreground && attached));
        minimized = valid && w->minimized;
        if (valid) client = w->rects.client;
        pthread_mutex_unlock( &mutex );
        if (valid)
        {
            if (minimized && !a->msg && a->input.kind == UMESHU_INPUT_MOUSE_DOWN)
            {
                /* The host sends input only to the selected peer. */
                NtUserPostMessage( a->hwnd, WM_SYSCOMMAND, SC_RESTORE, 0 );
            }
            else if (a->msg == ACTION_FOREGROUND || a->msg == ACTION_BACKGROUND)
            {
                BOOL active = a->msg == ACTION_FOREGROUND;
                HWND focus = NtUserGetForegroundWindow();
                if (active && !minimized && a->hwnd != focus)
                {
                    BOOL local;
                    pthread_mutex_lock( &mutex );
                    local = focus && !!find_window( focus );
                    pthread_mutex_unlock( &mutex );
                    if (!local) NtUserSetForegroundWindowInternal( a->hwnd );
                }
                if (a->hwnd == NtUserGetForegroundWindow())
                {
                    if (active && minimized)
                        NtUserPostMessage( a->hwnd, WM_SYSCOMMAND, SC_RESTORE, 0 );
                    else
                    {
                        NtUserPostMessage( a->hwnd, WM_ACTIVATEAPP, active, 0 );
                        NtUserPostMessage( a->hwnd, WM_NCACTIVATE, active, 0 );
                        NtUserPostMessage( a->hwnd, WM_ACTIVATE,
                                           MAKEWPARAM( active ? WA_ACTIVE : WA_INACTIVE, minimized ), 0 );
                    }
                }
            }
            else if (a->msg == ACTION_CLOSE)
                request_window_close( a->hwnd );
            else if (a->msg == ACTION_KEEP_ONSCREEN)
            {
                int nx = 0, ny = 0;
                BOOL move = FALSE;
                pthread_mutex_lock( &mutex );
                if ((w = find_window( a->hwnd )) && !w->minimized)
                    move = compute_onscreen_window_pos( &w->rects, &nx, &ny );
                pthread_mutex_unlock( &mutex );
                if (move)
                {
                    UINT ctx = NtUserSetThreadDpiAwarenessContext( NTUSER_DPI_PER_MONITOR_AWARE );
                    NtUserSetWindowPos( a->hwnd, 0, nx, ny, 0, 0,
                                        SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE );
                    NtUserSetThreadDpiAwarenessContext( ctx );
                }
            }
            else if (a->msg) NtUserPostMessage( a->hwnd, a->msg, 0, 0 );
            else inject( a->hwnd, &client, &a->input );
        }
        free( a );
    }
    return TRUE;
}

/* All window state and outgoing packets are serialized by mutex. In
 * particular the native control reader never needs to call win32u. */
static void send_geometry( const struct bridge_window *w, UINT state, uint32_t flags )
{
    const RECT *r = &w->rects.client;
    struct umeshu_window_geometry_payload g = {
        .window_id = window_id( w ),
        .client_x = r->left, .client_y = r->top,
        .width = (uint32_t)r->right - r->left, .height = (uint32_t)r->bottom - r->top,
        .state = state, .reserved = flags,
    };

    if (w->disabled) g.reserved |= UMESHU_WINDOW_FLAG_DISABLED;
    if (w->popup)
    {
        g.reserved |= UMESHU_WINDOW_FLAG_POPUP;
        if (w->owner_disabled || (primary && primary->disabled)) g.reserved |= UMESHU_WINDOW_FLAG_MODAL;
        if (state != UMESHU_WINDOW_DESTROYED) g.state = UMESHU_WINDOW_VISIBLE_POPUP;
    }
    send_packet( control_fd, UMESHU_MSG_WINDOW_GEOMETRY, &g, sizeof(g), -1 );
}

/* The host raises each popup on receipt. Replay bottom to top so a style
 * change on an outer dialog cannot cover the active nested dialog. */
static void update_popups(void)
{
    struct bridge_window *w;
    LIST_FOR_EACH_ENTRY_REV( w, &windows, struct bridge_window, entry )
        if (w->popup) send_geometry( w, UMESHU_WINDOW_VISIBLE_POPUP, 0 );
}

static void set_disabled( HWND hwnd, BOOL disabled )
{
    struct bridge_window *w;
    BOOL changed = FALSE;

    LIST_FOR_EACH_ENTRY( w, &windows, struct bridge_window, entry )
    {
        if (w->hwnd == hwnd && w->disabled != disabled)
        {
            w->disabled = disabled;
            if (w == primary) send_geometry( w, UMESHU_WINDOW_RESIZED, 0 );
            changed = TRUE;
        }
        if (w->owner == hwnd && w->owner_disabled != disabled)
        {
            w->owner_disabled = disabled;
            changed = TRUE;
        }
    }
    if (changed) update_popups();
}

void umeshu_bridge_set_disabled( HWND hwnd, BOOL disabled )
{
    pthread_mutex_lock( &mutex );
    set_disabled( hwnd, disabled );
    pthread_mutex_unlock( &mutex );
}

static void deactivate_vulkan( struct bridge_window *w )
{
    if (!w->vk) return;
    w->vk = NULL;
    full_redraw = TRUE;
    /* Popup AHB frames never set the host's session-wide swapchain flag. */
    if (w != primary) return;
    send_geometry( w, UMESHU_WINDOW_RESIZED, UMESHU_WINDOW_FLAG_SWAPCHAIN_INACTIVE );
}

static void select_window( struct bridge_window *w )
{
    BOOL switched = primary != w;
    if (switched)
    {
        if (primary) deactivate_vulkan( primary );
        ++input_epoch;
        primary = w;
        if (w) memset( w->vk_slots, 0, sizeof(w->vk_slots) );
    }
    full_redraw = TRUE;
    if (w && !w->minimized)
    {
        send_geometry( w, UMESHU_WINDOW_VISIBLE_PRIMARY, 0 );
        enqueue_window( w, WM_ANDROID_REFRESH, NULL );
        if (close_pending)
        {
            close_pending = FALSE;
            enqueue_window( w, ACTION_CLOSE, NULL );
        }
    }
    if (switched) update_popups();
}

static void discard_buffer(void);

static void forget_window( struct bridge_window *w )
{
    list_remove( &w->entry );
    if ((w == primary || w->popup) && buffer.window_id == window_id( w )) discard_buffer();
    if (w == primary)
    {
        struct bridge_window *next = NULL, *candidate;
        LIST_FOR_EACH_ENTRY( candidate, &windows, struct bridge_window, entry )
        {
            if (candidate->popup) continue;
            next = candidate;
            if (!candidate->minimized) break;
        }
        if (!next)
        {
            LIST_FOR_EACH_ENTRY( candidate, &windows, struct bridge_window, entry )
            {
                if (candidate->owner) continue;
                next = candidate;
                if (!candidate->minimized) break;
            }
            if (next && next->popup)
            {
                send_geometry( next, UMESHU_WINDOW_DESTROYED, 0 );
                next->popup = FALSE;
            }
        }
        select_window( next );
        if (!next) send_geometry( w, UMESHU_WINDOW_DESTROYED, 0 );
    }
    else if (w->popup) send_geometry( w, UMESHU_WINDOW_DESTROYED, 0 );
    free( w );
}

void umeshu_bridge_destroy_window( HWND hwnd )
{
    struct bridge_window *w;
    pthread_mutex_lock( &mutex );
    if ((w = find_window( hwnd ))) forget_window( w );
    pthread_mutex_unlock( &mutex );
}

void umeshu_bridge_activate( HWND hwnd, HWND previous )
{
    struct bridge_window *w;
    if (!enabled) return;
    pthread_mutex_lock( &mutex );
    if ((w = find_window( hwnd )))
    {
        list_remove( &w->entry );
        list_add_head( &windows, &w->entry );
        if (w->popup) send_geometry( w, UMESHU_WINDOW_VISIBLE_POPUP, 0 );
        else select_window( w );
    }
    pthread_mutex_unlock( &mutex );
}

void umeshu_bridge_window_changed( HWND hwnd, const struct window_rects *rects, UINT style )
{
    struct bridge_window *w, *parent;
    HWND focus, owner;
    UINT exstyle;
    BOOL dialog, borderless, app_window, owner_disabled, changed, activate_primary = FALSE;
    BOOL minimized = !!(style & WS_MINIMIZE);
    BOOL disabled = !!(style & WS_DISABLED);
    if (!(style & WS_VISIBLE) || (style & WS_CHILD) || (!minimized && IsRectEmpty( &rects->client )) ||
        NtUserGetAncestor( hwnd, GA_PARENT ) != NtUserGetDesktopWindow())
    {
        umeshu_bridge_destroy_window( hwnd );
        return;
    }
    if (NtUserGetWindowThread( hwnd, NULL ) != GetCurrentThreadId() || !init_gui_queue()) return;
    focus = NtUserGetForegroundWindow();
    owner = NtUserGetWindowRelative( hwnd, GW_OWNER );
    owner_disabled = owner && (NtUserGetWindowLongW( owner, GWL_STYLE ) & WS_DISABLED);
    exstyle = NtUserGetWindowLongW( hwnd, GWL_EXSTYLE );
    dialog = (exstyle & WS_EX_DLGMODALFRAME) ||
             NtUserGetClassLongW( hwnd, GCW_ATOM ) == 32770; /* #32770 */
    borderless = (style & WS_POPUP) && EqualRect( &rects->client, &virtual_screen_rect );
    app_window = !owner && !dialog && ((exstyle & WS_EX_APPWINDOW) || (style & WS_CAPTION) == WS_CAPTION);
    pthread_mutex_lock( &mutex );
    if (!(w = find_window( hwnd )))
    {
        if (minimized || !(w = calloc( 1, sizeof(*w) ))) goto done;
        w->hwnd = hwnd;
        w->queue = &gui;
        /* Choose the role on first show. A borderless or captioned unowned
         * app window remains a primary candidate across focus/fullscreen toggles. */
        w->popup = primary && !primary->minimized &&
                   (owner || dialog || ((style & WS_POPUP) && ((!borderless && !app_window) || primary->disabled)));
        w->disabled = disabled;
        list_add_head( &windows, &w->entry );
    }
    if (minimized && w->popup)
    {
        forget_window( w );
        goto done;
    }
    if (owner && (parent = find_window( owner ))) owner_disabled |= parent->disabled;
    changed = w->minimized != minimized || !EqualRect( &w->rects.client, &rects->client ) ||
              !EqualRect( &w->rects.visible, &rects->visible ) ||
              w->owner != owner || w->owner_disabled != owner_disabled;
    if (w == primary && w->minimized != minimized) ++input_epoch;
    w->minimized = minimized;
    /* Keep the last useful client rectangle for minimized input/restore. */
    if (!minimized) w->rects = *rects;
    w->owner = owner;
    w->owner_disabled = owner_disabled;
    if (w->disabled != disabled) set_disabled( hwnd, disabled );
    if (minimized) deactivate_vulkan( w );
    else if (w->popup)
    {
        if (changed)
        {
            update_popups();
            enqueue_window( w, WM_ANDROID_REFRESH, NULL );
        }
    }
    else if (!primary || (w != primary && hwnd == focus) || (w == primary && changed))
    {
        select_window( w );
        if (!focus && foreground) activate_primary = TRUE;
    }
    if (!minimized && (w == primary || w->popup))
    {
        int nx, ny;
        if (compute_onscreen_window_pos( &w->rects, &nx, &ny ))
        {
            if (!EqualRect( &w->last_clamped_client, &w->rects.client ))
            {
                w->last_clamped_client = w->rects.client;
                enqueue_window( w, ACTION_KEEP_ONSCREEN, NULL );
            }
        }
        else SetRectEmpty( &w->last_clamped_client );
    }
done:
    pthread_mutex_unlock( &mutex );
    if (activate_primary) NtUserSetForegroundWindowInternal( hwnd );
}

void umeshu_bridge_thread_detach(void)
{
    struct bridge_window *w, *next;
    struct action *a;
    if (gui.pipe[0] < 0) return;
    pthread_mutex_lock( &mutex );
    LIST_FOR_EACH_ENTRY_SAFE( w, next, &windows, struct bridge_window, entry )
        if (w->queue == &gui) forget_window( w );
    while ((a = gui.first))
    {
        gui.first = a->next;
        free( a );
    }
    gui.last = NULL;
    gui.count = 0;
    close( gui.pipe[0] );
    close( gui.pipe[1] );
    gui.pipe[0] = gui.pipe[1] = -1;
    pthread_mutex_unlock( &mutex );
}

static void discard_ring_slots(void)
{
    unsigned int i;
    for (i = 0; i < UMESHU_RING_SLOTS; ++i)
    {
        if (ring_slots[i].bits) munmap( ring_slots[i].bits, ring_slots[i].size );
        memset( &ring_slots[i], 0, sizeof(ring_slots[i]) );
    }
    buffer.slot = UMESHU_RING_SLOTS - 1;
}

static void discard_buffer(void)
{
    discard_ring_slots();
    if (buffer.bits) munmap( buffer.bits, buffer.size );
    buffer.bits = NULL;
    full_redraw = TRUE;
}

static void drop_surface(void)
{
    struct bridge_window *w;

    /* The host releases its presenter with the delivery. A late disconnect
     * from this generation must not invalidate a replacement presenter. */
    LIST_FOR_EACH_ENTRY( w, &windows, struct bridge_window, entry ) w->vk = NULL;
    if (native_window) release_window( native_window );
    native_window = NULL;
    attached = FALSE;
    ++input_epoch;
    discard_buffer();
}

static void acknowledge( unsigned int state )
{
    struct umeshu_surface_ack_payload ack = {.window_id = 1, .frame_number = frame_number,
        .surface_generation = delivery.surface_generation, .state = state, .producer = delivery.producer,
        .renderer_pid = getpid(), .active_tile = -1};
    send_packet( control_fd, UMESHU_MSG_SURFACE_ACK, &ack, sizeof(ack), -1 );
}

static void *control_reader( void *unused )
{
    union control_payload p;
    uint16_t kind;
    int fd = control_fd;
    while ((kind = read_packet( fd, &p, -1 )))
    {
        pthread_mutex_lock( &mutex );
        switch (kind)
        {
        case UMESHU_MSG_SURFACE_DELIVERED:
            if (p.delivery.window_id != 1 || !p.delivery.surface_generation ||
                p.delivery.surface_generation < delivery.surface_generation) break;
            if (p.delivery.surface_generation == delivery.surface_generation && !attached) break;
            if (p.delivery.surface_generation != delivery.surface_generation) drop_surface();
            delivery = p.delivery;
            if (delivery.producer != UMESHU_BACKEND_GDI_SURFACE &&
                delivery.producer != UMESHU_BACKEND_VULKAN_SWAPCHAIN) { drop_surface(); break; }
            if (pending_window && pending_generation <= delivery.surface_generation)
            {
                if (pending_generation == delivery.surface_generation)
                {
                    if (native_window) release_window( native_window );
                    native_window = pending_window;
                    discard_buffer();
                }
                else release_window( pending_window );
                pending_window = NULL;
            }
            attached = full_redraw = TRUE;
            acknowledge( UMESHU_SURFACE_ACK_ATTACHED );
            enqueue( WM_ANDROID_REFRESH, NULL );
            break;
        case UMESHU_MSG_SURFACE_RELEASE:
            if (p.release.window_id == 1 && delivery.surface_generation &&
                p.release.surface_generation == delivery.surface_generation)
            {
                drop_surface();
                acknowledge( UMESHU_SURFACE_ACK_RELEASED );
            }
            break;
        case UMESHU_MSG_LIFECYCLE_CMD:
            switch (p.lifecycle.command)
            {
            case UMESHU_LIFECYCLE_PREPARE_BACKGROUND:
                if (foreground) enqueue( ACTION_BACKGROUND, NULL );
                foreground = FALSE;
                ++input_epoch;
                break;
            case UMESHU_LIFECYCLE_RESUME_FOREGROUND:
                if (!foreground) enqueue( ACTION_FOREGROUND, NULL );
                foreground = full_redraw = TRUE;
                enqueue( WM_ANDROID_REFRESH, NULL );
                break;
            case UMESHU_LIFECYCLE_REQUEST_SHUTDOWN:
                /* A request can precede creation of the first window. */
                if (primary) enqueue( ACTION_CLOSE, NULL );
                else close_pending = TRUE;
                break;
            }
            break;
        case UMESHU_MSG_INPUT_EVENT:
            if (attached && foreground)
                enqueue( 0, &p.input );
            break;
        }
        pthread_mutex_unlock( &mutex );
    }
    pthread_mutex_lock( &mutex );
    drop_surface();
    if (pending_window) release_window( pending_window );
    pending_window = NULL;
    close( control_fd );
    control_fd = -1;
    pthread_mutex_unlock( &mutex );
    return NULL;
}

BOOL umeshu_bridge_init( const char *path )
{
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    struct umeshu_handshake_payload hello = {getpid(), UMESHU_ROLE_WINEANDROID_DRV};
    union control_payload p;
    pthread_t reader;
    void *android, *native;
    int fd;
    if (strlen(path) >= sizeof(addr.sun_path)) return FALSE;
    strcpy( addr.sun_path, path );
    if ((fd = socket( AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0 )) < 0) return FALSE;
    if (connect( fd, (struct sockaddr *)&addr, sizeof(addr) ) ||
        !send_packet( fd, UMESHU_MSG_HANDSHAKE, &hello, sizeof(hello), -1 ) ||
        read_packet( fd, &p, now_ms() + 3000 ) != UMESHU_MSG_HANDSHAKE_ACK) goto fail;
    display = p.hello;
    screen_width = display.display_width ? min( display.display_width, 32767 ) : 1280;
    screen_height = display.display_height ? min( display.display_height, 32767 ) : 720;
    android = dlopen( "libandroid.so", RTLD_NOW | RTLD_LOCAL );
    native = dlopen( "libnativewindow.so", RTLD_NOW | RTLD_LOCAL );
#define RESOLVE(ptr, name) do { ptr = native ? dlsym( native, #name ) : NULL; \
                                if (!ptr && android) ptr = dlsym( android, #name ); } while (0)
    RESOLVE( acquire_window, ANativeWindow_acquire );
    RESOLVE( release_window, ANativeWindow_release );
    RESOLVE( set_geometry, ANativeWindow_setBuffersGeometry );
    RESOLVE( lock_window, ANativeWindow_lock );
    RESOLVE( post_window, ANativeWindow_unlockAndPost );
    RESOLVE( ahb_allocate, AHardwareBuffer_allocate );
    RESOLVE( ahb_acquire, AHardwareBuffer_acquire );
    RESOLVE( ahb_release, AHardwareBuffer_release );
    RESOLVE( ahb_describe, AHardwareBuffer_describe );
    RESOLVE( ahb_send_handle, AHardwareBuffer_sendHandleToUnixSocket );
    RESOLVE( ahb_to_anb, _ZN7android38AHardwareBuffer_to_ANativeWindowBufferEP15AHardwareBuffer );
    RESOLVE( ahb_get_native_handle, AHardwareBuffer_getNativeHandle );
#undef RESOLVE
    if (android) create_shared_memory = dlsym( android, "ASharedMemory_create" );
    control_fd = fd;
    if (pthread_create( &reader, NULL, control_reader, NULL )) goto fail;
    pthread_detach( reader );
    enabled = TRUE; /* immutable once published to Wine */
    return TRUE;
fail:
    close( fd );
    control_fd = -1;
    return FALSE;
}

/* The Binder recipient passes a process-local reference for this delivery.
 * The socket metadata carries no pointer. Retain our own reference until release. */
__attribute__((visibility("default"))) BOOL umeshu_bridge_attach_native_window( uint32_t generation, ANativeWindow *window )
{
    BOOL ok;
    pthread_mutex_lock( &mutex );
    ok = control_fd >= 0 && window && generation &&
         (generation > delivery.surface_generation || (attached && generation == delivery.surface_generation)) &&
         acquire_window && release_window && lock_window && post_window && set_geometry;
    if (ok)
    {
        acquire_window( window );
        if (generation == delivery.surface_generation)
        {
            if (native_window) release_window( native_window );
            native_window = window;
            discard_buffer();
            enqueue( WM_ANDROID_REFRESH, NULL );
        }
        else if (!pending_window || generation >= pending_generation)
        {
            /* Binder delivery can precede the matching socket notification. */
            if (pending_window) release_window( pending_window );
            pending_generation = generation;
            pending_window = window;
        }
        else { release_window( window ); ok = FALSE; }
    }
    pthread_mutex_unlock( &mutex );
    return ok;
}

static BOOL prepare_buffer( uint64_t id, int width, int height )
{
    size_t size;
    void *bits;
    if (buffer.bits && buffer.window_id == id && width == buffer.width && height == buffer.height) return TRUE;
    if (width <= 0 || height <= 0 || width > 32767 || height > 32767 ||
        (size_t)width * height > SIZE_MAX / sizeof(DWORD)) return FALSE;
    size = (size_t)width * height * sizeof(DWORD);
    if (id == 1 && native_window && set_geometry( native_window, width, height, WINDOW_FORMAT_RGBA_8888 )) return FALSE;
    bits = mmap( NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0 );
    if (bits == MAP_FAILED) return FALSE;
    discard_buffer();
    buffer.window_id = id;
    buffer.bits = bits;
    buffer.size = size;
    buffer.width = width;
    buffer.height = height;
    return TRUE;
}

static void union_rect( RECT *dst, const RECT *a, const RECT *b )
{
    if (IsRectEmpty( a )) { *dst = *b; return; }
    if (IsRectEmpty( b )) { *dst = *a; return; }
    dst->left = min( a->left, b->left );
    dst->top = min( a->top, b->top );
    dst->right = max( a->right, b->right );
    dst->bottom = max( a->bottom, b->bottom );
}

static RECT damage_bounds( const struct damage_region *region )
{
    RECT bounds = region->rects[0];
    unsigned int i;

    for (i = 1; i < region->count; ++i) union_rect( &bounds, &bounds, &region->rects[i] );
    return bounds;
}

/* All input runs are in client coordinates. Keep overflow bounded even on
 * noisy frames with many isolated pixels. */
static void add_damage( struct damage_region *region, RECT rect )
{
    unsigned int i = 0;

    rect.left = max( 0, rect.left );
    rect.top = max( 0, rect.top );
    rect.right = min( buffer.width, rect.right );
    rect.bottom = min( buffer.height, rect.bottom );
    if (IsRectEmpty( &rect )) return;

    if (region->collapsed)
    {
        union_rect( region->rects, region->rects, &rect );
        return;
    }
    while (i < region->count)
    {
        RECT *other = &region->rects[i];
        LONG dx = min( rect.right, other->right ) - max( rect.left, other->left );
        LONG dy = min( rect.bottom, other->bottom ) - max( rect.top, other->top );

        if (dx < 0 || dy < 0 || (!dx && !dy))
        {
            ++i;
            continue;
        }
        union_rect( &rect, &rect, other );
        *other = region->rects[--region->count];
        i = 0; /* The union can now touch an earlier rectangle. */
    }
    if (region->count == UMESHU_MAX_DIRTY_RECTS)
    {
        RECT bounds = damage_bounds( region );
        union_rect( &rect, &rect, &bounds );
        region->count = 0;
        region->collapsed = TRUE;
    }
    region->rects[region->count++] = rect;
}

static void copy_rect_pixels( DWORD *dst, const DWORD *src, int width, const RECT *r )
{
    int y, row_w = r->right - r->left;
    if (row_w <= 0 || r->bottom <= r->top) return;
    if (r->left == 0 && r->right == width)
    {
        memcpy( dst + (size_t)r->top * width,
                src + (size_t)r->top * width,
                (size_t)(r->bottom - r->top) * width * sizeof(DWORD) );
        return;
    }
    for (y = r->top; y < r->bottom; ++y)
        memcpy( dst + (size_t)y * width + r->left,
                src + (size_t)y * width + r->left,
                (size_t)row_w * sizeof(DWORD) );
}

/* Reuse a ring of persistent shared-memory slots registered once per
 * (generation, width, height) so steady-state frames avoid per-frame
 * memfd_create, page faults, mmap/munmap, and SCM_RIGHTS fd passing. */
static BOOL publish_ring_frame( struct bridge_window *w, const struct damage_region *damage )
{
    uint32_t next_slot = (buffer.slot + 1) % UMESHU_RING_SLOTS;
    struct shared_slot *slot = &ring_slots[next_slot];
    unsigned int i, j;

    /* Each existing slot must catch up on every update since its last use.
     * Only this frame's changes go into the presentation packet. */
    for (i = 0; i < UMESHU_RING_SLOTS; ++i)
    {
        if (!ring_slots[i].bits) continue;
        for (j = 0; j < damage->count; ++j) add_damage( &ring_slots[i].pending, damage->rects[j] );
    }

    if (!slot->bits || slot->generation != delivery.surface_generation ||
        slot->width != buffer.width || slot->height != buffer.height)
    {
        struct umeshu_buffer_register_payload reg = {
            .window_id = buffer.window_id,
            .generation = delivery.surface_generation,
            .width = buffer.width,
            .height = buffer.height,
            .stride_pixels = buffer.width,
            .slot_index = next_slot,
            .ahb_format = WINDOW_FORMAT_RGBA_8888,
        };
        void *bits;
        int fd = -1;

        if (slot->bits) munmap( slot->bits, slot->size );
        memset( slot, 0, sizeof(*slot) );
#ifdef __NR_memfd_create
        fd = syscall( __NR_memfd_create, "umeshu_gdi", MFD_CLOEXEC );
        if (fd >= 0 && ftruncate( fd, buffer.size )) { close( fd ); fd = -1; }
#endif
        if (fd < 0 && create_shared_memory) fd = create_shared_memory( "umeshu_gdi", buffer.size );
        if (fd < 0) return FALSE;
        bits = mmap( NULL, buffer.size, PROT_WRITE | PROT_READ, MAP_SHARED, fd, 0 );
        if (bits == MAP_FAILED)
        {
            close( fd );
            return FALSE;
        }
        memcpy( bits, buffer.bits, buffer.size );
        if (!send_packet( control_fd, UMESHU_MSG_BUFFER_REGISTER, &reg, sizeof(reg), fd ))
        {
            close( fd );
            munmap( bits, buffer.size );
            return FALSE;
        }
        close( fd );
        w->vk_slots[next_slot] = 0;
        slot->bits = bits;
        slot->size = buffer.size;
        slot->generation = delivery.surface_generation;
        slot->width = buffer.width;
        slot->height = buffer.height;
    }
    else
    {
        for (i = 0; i < slot->pending.count; ++i)
            copy_rect_pixels( slot->bits, buffer.bits, buffer.width, &slot->pending.rects[i] );
        slot->pending.count = 0;
        slot->pending.collapsed = FALSE;
    }
    __atomic_thread_fence( __ATOMIC_RELEASE );
    buffer.slot = next_slot;
    return TRUE;
}

/* Android may return a larger damage rectangle after acquiring an older
 * queue buffer. The backing image contains all retained client pixels. */
static BOOL umeshu_bridge_present_native_window( const RECT *dirty )
{
    ARect r = {dirty->left, dirty->top, dirty->right, dirty->bottom};
    ANativeWindow_Buffer dest;
    BOOL valid;
    int y;
    if (lock_window( native_window, &dest, &r )) return FALSE;
    valid = dest.bits && dest.format == WINDOW_FORMAT_RGBA_8888 && dest.stride >= dest.width &&
            dest.width == buffer.width && dest.height == buffer.height && r.left >= 0 && r.top >= 0 &&
            r.left <= r.right && r.top <= r.bottom && r.right <= dest.width && r.bottom <= dest.height;
    if (valid)
        for (y = r.top; y < r.bottom; ++y)
            memcpy( (DWORD *)dest.bits + (size_t)y * dest.stride + r.left,
                    buffer.bits + (size_t)y * buffer.width + r.left, (r.right - r.left) * sizeof(DWORD) );
    return !post_window( native_window ) && valid;
}

/* DIB coordinates are relative to the bitmap origin. Region rectangles are
 * relative to the visible window. Host pixels start at the client origin. */
BOOL umeshu_bridge_flush_surface( struct window_surface *surface, const RECT *rect, const RECT *dirty,
                                  const BITMAPINFO *info, const DWORD *bits, const RECT *clips, UINT count )
{
    struct bridge_window *w;
    struct umeshu_frame_present_payload frame = {.backend = UMESHU_BACKEND_GDI_SURFACE};
    struct damage_region changed = {0};
    unsigned int i;
    RECT crop, damage, area, client;
    const RECT *band = clips;
    int x, y, width, height, src_width = info->bmiHeader.biWidth;
    BYTE alpha = surface->alpha_bits >> 24;
    BOOL ok = TRUE, use_native;
    HWND focus = NtUserGetForegroundWindow();

    pthread_mutex_lock( &mutex );
    if (!foreground || !attached || !(w = find_window( surface->hwnd )) ||
        w->minimized || (!w->popup && (w != primary || (focus && focus != w->hwnd)))) goto done;
    frame.window_id = window_id( w );
    use_native = !w->popup && native_window;
    client = w->rects.client;
    if ((uint32_t)client.right - client.left > 32767 || (uint32_t)client.bottom - client.top > 32767 ||
        (int64_t)client.left - w->rects.visible.left < INT_MIN || (int64_t)client.right - w->rects.visible.left > INT_MAX ||
        (int64_t)client.top - w->rects.visible.top < INT_MIN || (int64_t)client.bottom - w->rects.visible.top > INT_MAX)
    {
        ok = FALSE;
        goto done;
    }
    width = client.right - client.left;
    height = client.bottom - client.top;
    if (!(ok = prepare_buffer( frame.window_id, width, height ))) goto done;
    if (buffer.surface_id != (uintptr_t)surface) full_redraw = TRUE;
    buffer.surface_id = (uintptr_t)surface;
    SetRect( &crop, client.left - w->rects.visible.left, client.top - w->rects.visible.top,
             client.right - w->rects.visible.left, client.bottom - w->rects.visible.top );
    if (full_redraw)
    {
        memset( buffer.bits, 0, buffer.size );
        damage = *rect;
    }
    else
    {
        /* Clip in DIB coordinates before translating the dirty endpoints. */
        SetRect( &damage, max( 0, dirty->left ), max( 0, dirty->top ),
                 min( (int64_t)rect->right - rect->left, dirty->right ),
                 min( (int64_t)rect->bottom - rect->top, dirty->bottom ) );
        if (IsRectEmpty( &damage )) goto done;
        OffsetRect( &damage, rect->left, rect->top );
    }
    SetRect( &area, max( damage.left, crop.left ), max( damage.top, crop.top ),
             min( damage.right, crop.right ), min( damage.bottom, crop.bottom ) );
    if (!IsRectEmpty( &area ))
    {
        if (!surface->clip_region && !surface->alpha_mask && alpha == 255 && surface->color_key == CLR_INVALID)
        {
            for (y = area.top; y < area.bottom; ++y)
            {
                const DWORD *src = bits + (size_t)(y - rect->top) * src_width + (area.left - rect->left);
                DWORD *dst = buffer.bits + (size_t)(y - crop.top) * width + (area.left - crop.left);
                int n = area.right - area.left;
                if (full_redraw)
                {
                    for (x = 0; x < n; ++x)
                    {
                        DWORD p = src[x];
                        dst[x] = 0xff000000u | ((p & 0x00ff0000u) >> 16) | (p & 0x0000ff00u) | ((p & 0x000000ffu) << 16);
                    }
                }
                else
                {
                    int first = -1, left = area.left - crop.left, row = y - crop.top;
                    for (x = 0; x < n; ++x)
                    {
                        DWORD p = src[x];
                        DWORD rgba = 0xff000000u | ((p & 0x00ff0000u) >> 16) | (p & 0x0000ff00u) | ((p & 0x000000ffu) << 16);
                        if (dst[x] != rgba)
                        {
                            dst[x] = rgba;
                            if (first < 0) first = x;
                        }
                        else if (first >= 0)
                        {
                            add_damage( &changed, (RECT){left + first, row, left + x, row + 1} );
                            first = -1;
                        }
                    }
                    if (first >= 0) add_damage( &changed, (RECT){left + first, row, left + n, row + 1} );
                }
            }
        }
        else
        {
            for (y = area.top; y < area.bottom; ++y)
            {
                const DWORD *src = bits + (size_t)(y - rect->top) * src_width + (area.left - rect->left);
                size_t index = (size_t)(y - crop.top) * width + (area.left - crop.left);
                const RECT *span;
                int first = -1, row = y - crop.top;
                if (clips) while (band < clips + count && band->bottom <= y) ++band;
                span = band;
                for (x = area.left; x < area.right; ++x, ++src, ++index)
                {
                    DWORD pixel = *src, r = (pixel >> 16) & 255, g = (pixel >> 8) & 255, b = pixel & 255;
                    DWORD a = surface->alpha_mask ? pixel >> 24 : alpha;
                    if (!surface->alpha_mask && alpha != 255) { r = r * a / 255; g = g * a / 255; b = b * a / 255; }
                    if (clips) while (span < clips + count && span->top <= y && span->right <= x) ++span;
                    if ((surface->clip_region && (!span || span == clips + count || span->top > y || span->left > x)) ||
                        (pixel & 0xffffff) == surface->color_key) pixel = 0;
                    else pixel = (a << 24) | (b << 16) | (g << 8) | r;
                    if (buffer.bits[index] != pixel)
                    {
                        buffer.bits[index] = pixel;
                        if (!full_redraw && first < 0) first = x - crop.left;
                    }
                    else if (first >= 0)
                    {
                        add_damage( &changed, (RECT){first, row, x - crop.left, row + 1} );
                        first = -1;
                    }
                }
                if (first >= 0) add_damage( &changed, (RECT){first, row, area.right - crop.left, row + 1} );
            }
        }
    }
    if (full_redraw) add_damage( &changed, (RECT){0, 0, width, height} );
    if (!changed.count) goto done;
    if (use_native)
    {
        /* ANativeWindow_lock accepts a single in/out rectangle. */
        damage = damage_bounds( &changed );
        ok = umeshu_bridge_present_native_window( &damage );
    }
    else if ((ok = publish_ring_frame( w, &changed )))
    {
        frame.frame_digest = frame_number + 1;
        frame.slot_index = buffer.slot;
        frame.generation = delivery.surface_generation;
        frame.width = width;
        frame.height = height;
        frame.dirty_count = changed.count;
        for (i = 0; i < changed.count; ++i)
        {
            const RECT *r = &changed.rects[i];
            frame.dirty_rects[i] = (struct umeshu_dirty_rect){r->left, r->top, r->right - r->left, r->bottom - r->top};
        }
        ok = send_packet( control_fd, UMESHU_MSG_FRAME_PRESENT, &frame, sizeof(frame), -1 );
    }
    full_redraw = !ok;
    if (ok)
    {
        ++frame_number;
        if (use_native) acknowledge( UMESHU_SURFACE_ACK_FRAME_PRESENTED );
    }
done:
    pthread_mutex_unlock( &mutex );
    return ok;
}

/* Virtual ANativeWindow backed by AHardwareBuffer slots for Vulkan WSI.
 * Lock order: never hold both vk_window->lock and the global bridge mutex
 * simultaneously so deadlocks with control_reader or GDI flushes are impossible. */
enum
{
    UMESHU_NWQ_CONSUMER_USAGE_BITS               = 10,
    UMESHU_NWQ_STICKY_TRANSFORM                  = 11,
    UMESHU_NWQ_DEFAULT_DATASPACE                 = 12,
    UMESHU_NWQ_BUFFER_AGE                        = 13,
    UMESHU_NWQ_LAST_DEQUEUE_DURATION             = 14,
    UMESHU_NWQ_LAST_QUEUE_DURATION               = 15,
    UMESHU_NWQ_LAYER_COUNT                       = 16,
    UMESHU_NWQ_IS_VALID                          = 17,
    UMESHU_NWQ_FRAME_TIMESTAMPS_SUPPORTS_PRESENT = 18,
    UMESHU_NWQ_CONSUMER_IS_PROTECTED             = 19,
    UMESHU_NWQ_DATASPACE                         = 20,
    UMESHU_NWQ_MAX_BUFFER_COUNT                  = 21,
};

enum
{
    UMESHU_NWP_SET_BUFFERS_STICKY_TRANSFORM      = 17,
    UMESHU_NWP_SET_BUFFERS_DATASPACE             = 19,
    UMESHU_NWP_SET_SURFACE_DAMAGE                = 20,
    UMESHU_NWP_SET_SHARED_BUFFER_MODE            = 21,
    UMESHU_NWP_SET_AUTO_REFRESH                  = 22,
    UMESHU_NWP_GET_NEXT_FRAME_ID                 = 24,
    UMESHU_NWP_ENABLE_FRAME_TIMESTAMPS           = 25,
    UMESHU_NWP_GET_COMPOSITOR_TIMING             = 26,
    UMESHU_NWP_GET_FRAME_TIMESTAMPS              = 27,
    UMESHU_NWP_GET_WIDE_COLOR_SUPPORT            = 28,
    UMESHU_NWP_GET_HDR_SUPPORT                   = 29,
    UMESHU_NWP_SET_USAGE64                       = 30,
    UMESHU_NWP_GET_CONSUMER_USAGE64              = 31,
    UMESHU_NWP_SET_BUFFERS_SMPTE2086_METADATA    = 32,
    UMESHU_NWP_SET_BUFFERS_CTA861_3_METADATA     = 33,
    UMESHU_NWP_SET_BUFFERS_HDR10_PLUS_METADATA   = 34,
    UMESHU_NWP_SET_AUTO_PREROTATION              = 35,
    UMESHU_NWP_SET_DEQUEUE_TIMEOUT               = 37,
    UMESHU_NWP_SET_FRAME_RATE                    = 40,
    UMESHU_NWP_ALLOCATE_BUFFERS                  = 45,
    UMESHU_NWP_SET_FRAME_TIMELINE_INFO           = 48,
    UMESHU_NWP_SET_BUFFERS_ADDITIONAL_OPTIONS    = 50,
};

#define UMESHU_DEFAULT_VK_BUFFER_COUNT  4u
#define UMESHU_MIN_SLOT_REUSE_NS        34000000LL /* ~2 display refreshes at 60 Hz */
#define UMESHU_FENCE_WAIT_TIMEOUT_MS    1000

static uint64_t next_vk_slot_id;

struct umeshu_vk_slot
{
    struct AHardwareBuffer *ahb;
    struct ANativeWindowBuffer *anb;
    struct ANativeWindowBuffer anb_fallback;
    uint32_t width;
    uint32_t height;
    uint32_t req_format;
    uint32_t ahb_format;
    uint64_t usage;
    uint32_t stride;
    uint64_t id;
    int64_t last_present_ns;
    BOOL dequeued;
};

static int64_t vk_monotonic_now_ns( void )
{
    struct timespec ts;
    clock_gettime( CLOCK_MONOTONIC, &ts );
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void vk_sleep_ns( int64_t duration_ns )
{
    struct timespec ts;
    if (duration_ns <= 0) return;
    ts.tv_sec = (time_t)(duration_ns / 1000000000LL);
    ts.tv_nsec = (long)(duration_ns % 1000000000LL);
    while (nanosleep( &ts, &ts ) == -1 && errno == EINTR) {}
}

/* Returns >0 when signaled cleanly, 0 on timeout, <0 on error/POLLERR. */
static int vk_wait_sync_fd( int fd, int timeout_ms )
{
    struct pollfd pfd;
    int rc;

    if (fd < 0) return 1;
    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    do
    {
        rc = poll( &pfd, 1, timeout_ms );
    } while (rc < 0 && errno == EINTR);
    if (rc <= 0) return rc;
    if (pfd.revents & (POLLERR | POLLNVAL)) return -1;
    return 1;
}

static void vk_fallback_anb_ref( struct android_native_base_t *base )
{
    (void)base;
}

struct umeshu_vk_window
{
    struct ANativeWindow base;
    int32_t ref;
    pthread_mutex_t lock;
    HWND hwnd; /* top-level target, protected by the bridge mutex */
    uint32_t user_width;
    uint32_t user_height;
    uint32_t default_width;
    uint32_t default_height;
    uint32_t format;
    uint64_t usage;
    uint32_t buffer_count;
    uint32_t next_slot;
    int swap_interval;
    int connected_api;
    uint64_t next_frame_id;
    uint64_t epoch; /* atomic, advanced on disconnect before dropping slots */
    BOOL detached;  /* protected by the bridge mutex */
    struct umeshu_vk_slot slots[UMESHU_MAX_SWAPCHAIN_SLOTS];
};

_Static_assert(offsetof(struct umeshu_vk_window, base) == 0, "umeshu_vk_window base offset");

static void vk_window_get_hwnd_size( HWND hwnd, uint32_t *out_w, uint32_t *out_h )
{
    RECT rc;
    if (hwnd && NtUserGetClientRect( hwnd, &rc, NtUserGetDpiForWindow( hwnd ) ) &&
        rc.right > rc.left && rc.bottom > rc.top)
    {
        *out_w = (uint32_t)(rc.right - rc.left);
        *out_h = (uint32_t)(rc.bottom - rc.top);
        return;
    }
    *out_w = screen_width ? screen_width : 1280;
    *out_h = screen_height ? screen_height : 720;
}

static void vk_window_inc_ref( struct android_native_base_t *base )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)base;
    __atomic_add_fetch( &win->ref, 1, __ATOMIC_RELAXED );
}

/* Detach is permanent. An API disconnect instead retires one swapchain
 * and may be followed by a reconnect on the same native window. */
static void release_vulkan_surface( struct umeshu_vk_window *win, BOOL detach, uint64_t epoch )
{
    struct bridge_window *w;

    pthread_mutex_lock( &mutex );
    if (detach) win->detached = TRUE;
    if ((w = find_window( win->hwnd )) && w->vk == win && (detach || w->vk_epoch == epoch))
    {
        deactivate_vulkan( w );
        enqueue_window( w, WM_ANDROID_REFRESH, NULL );
    }
    pthread_mutex_unlock( &mutex );
}

void umeshu_bridge_detach_vulkan_window( struct ANativeWindow *window )
{
    if (window) release_vulkan_surface( (struct umeshu_vk_window *)window, TRUE, 0 );
}

static void vk_window_dec_ref( struct android_native_base_t *base )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)base;
    if (__atomic_sub_fetch( &win->ref, 1, __ATOMIC_ACQ_REL ) == 0)
    {
        unsigned int i;
        umeshu_bridge_detach_vulkan_window( &win->base );
        for (i = 0; i < UMESHU_MAX_SWAPCHAIN_SLOTS; ++i)
        {
            if (win->slots[i].ahb) ahb_release( win->slots[i].ahb );
        }
        pthread_mutex_destroy( &win->lock );
        free( win );
    }
}

static int vk_window_set_swap_interval( struct ANativeWindow *window, int interval )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)window;
    pthread_mutex_lock( &win->lock );
    win->swap_interval = interval;
    pthread_mutex_unlock( &win->lock );
    return 0;
}

static int vk_window_query( const struct ANativeWindow *window, int what, int *value )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)window;
    int ret = 0;

    if (!value) return -EINVAL;
    pthread_mutex_lock( &win->lock );
    switch (what)
    {
    case NATIVE_WINDOW_WIDTH:
        *value = (int)(win->user_width ? win->user_width : win->default_width);
        break;
    case NATIVE_WINDOW_HEIGHT:
        *value = (int)(win->user_height ? win->user_height : win->default_height);
        break;
    case NATIVE_WINDOW_FORMAT:
        *value = (int)(win->format ? win->format : UMESHU_AHB_FORMAT_R8G8B8A8_UNORM);
        break;
    case NATIVE_WINDOW_MIN_UNDEQUEUED_BUFFERS:
        *value = win->buffer_count >= 4 ? 2 : 1;
        break;
    case NATIVE_WINDOW_QUEUES_TO_WINDOW_COMPOSER:
        *value = 1;
        break;
    case NATIVE_WINDOW_CONCRETE_TYPE:
        *value = 1;
        break;
    case NATIVE_WINDOW_DEFAULT_WIDTH:
        *value = (int)win->default_width;
        break;
    case NATIVE_WINDOW_DEFAULT_HEIGHT:
        *value = (int)win->default_height;
        break;
    case NATIVE_WINDOW_TRANSFORM_HINT:
        *value = 0;
        break;
    case NATIVE_WINDOW_CONSUMER_RUNNING_BEHIND:
        *value = 0;
        break;
    case UMESHU_NWQ_CONSUMER_USAGE_BITS:
        *value = (int)UMESHU_AHB_USAGE_REQUIRED;
        break;
    case UMESHU_NWQ_STICKY_TRANSFORM:
    case UMESHU_NWQ_DEFAULT_DATASPACE:
    case UMESHU_NWQ_BUFFER_AGE:
    case UMESHU_NWQ_LAST_DEQUEUE_DURATION:
    case UMESHU_NWQ_LAST_QUEUE_DURATION:
    case UMESHU_NWQ_FRAME_TIMESTAMPS_SUPPORTS_PRESENT:
    case UMESHU_NWQ_CONSUMER_IS_PROTECTED:
    case UMESHU_NWQ_DATASPACE:
        *value = 0;
        break;
    case UMESHU_NWQ_LAYER_COUNT:
    case UMESHU_NWQ_IS_VALID:
        *value = 1;
        break;
    case UMESHU_NWQ_MAX_BUFFER_COUNT:
        *value = UMESHU_MAX_SWAPCHAIN_SLOTS;
        break;
    default:
        WARN( "unsupported vk window query %d\n", what );
        ret = -EINVAL;
        break;
    }
    pthread_mutex_unlock( &win->lock );
    return ret;
}

static int vk_window_perform( struct ANativeWindow *window, int operation, ... )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)window;
    struct AHardwareBuffer *to_release[UMESHU_MAX_SWAPCHAIN_SLOTS];
    unsigned int release_count = 0, i;
    uint64_t retired_epoch = 0;
    va_list ap;
    int ret = 0;

    va_start( ap, operation );
    pthread_mutex_lock( &win->lock );
    switch (operation)
    {
    case NATIVE_WINDOW_SET_USAGE:
        win->usage = (uint32_t)va_arg( ap, int );
        break;
    case UMESHU_NWP_SET_USAGE64:
        win->usage = va_arg( ap, uint64_t );
        break;
    case NATIVE_WINDOW_SET_BUFFER_COUNT:
    {
        size_t count = va_arg( ap, size_t );
        if (count < 1) count = 1;
        if (count > UMESHU_MAX_SWAPCHAIN_SLOTS) count = UMESHU_MAX_SWAPCHAIN_SLOTS;
        win->buffer_count = (uint32_t)count;
        if (win->next_slot >= win->buffer_count) win->next_slot = 0;
        break;
    }
    case NATIVE_WINDOW_SET_BUFFERS_DIMENSIONS:
    case NATIVE_WINDOW_SET_BUFFERS_USER_DIMENSIONS:
    {
        int w = va_arg( ap, int );
        int h = va_arg( ap, int );
        if (w < 0 || h < 0) { ret = -EINVAL; break; }
        win->user_width = (uint32_t)w;
        win->user_height = (uint32_t)h;
        break;
    }
    case NATIVE_WINDOW_SET_BUFFERS_GEOMETRY:
    {
        int w = va_arg( ap, int );
        int h = va_arg( ap, int );
        int fmt = va_arg( ap, int );
        if (w < 0 || h < 0) { ret = -EINVAL; break; }
        win->user_width = (uint32_t)w;
        win->user_height = (uint32_t)h;
        win->format = fmt > 0 ? (uint32_t)fmt : UMESHU_AHB_FORMAT_R8G8B8A8_UNORM;
        break;
    }
    case NATIVE_WINDOW_SET_BUFFERS_FORMAT:
    {
        int fmt = va_arg( ap, int );
        win->format = fmt > 0 ? (uint32_t)fmt : UMESHU_AHB_FORMAT_R8G8B8A8_UNORM;
        break;
    }
    case NATIVE_WINDOW_CONNECT:
    case NATIVE_WINDOW_API_CONNECT:
        win->connected_api = va_arg( ap, int );
        break;
    case NATIVE_WINDOW_DISCONNECT:
    case NATIVE_WINDOW_API_DISCONNECT:
        (void)va_arg( ap, int );
        win->connected_api = 0;
        win->next_slot = 0;
        win->next_frame_id = 1;
        retired_epoch = __atomic_fetch_add( &win->epoch, 1, __ATOMIC_ACQ_REL );
        for (i = 0; i < UMESHU_MAX_SWAPCHAIN_SLOTS; ++i)
        {
            if (win->slots[i].ahb) to_release[release_count++] = win->slots[i].ahb;
            memset( &win->slots[i], 0, sizeof(win->slots[i]) );
        }
        break;
    case NATIVE_WINDOW_SET_CROP:
    case NATIVE_WINDOW_SET_POST_TRANSFORM_CROP:
        (void)va_arg( ap, const android_native_rect_t * );
        break;
    case NATIVE_WINDOW_SET_BUFFERS_TRANSFORM:
    case NATIVE_WINDOW_SET_SCALING_MODE:
    case UMESHU_NWP_SET_BUFFERS_STICKY_TRANSFORM:
    case UMESHU_NWP_SET_BUFFERS_DATASPACE:
    case UMESHU_NWP_SET_SHARED_BUFFER_MODE:
    case UMESHU_NWP_SET_AUTO_REFRESH:
    case UMESHU_NWP_ENABLE_FRAME_TIMESTAMPS:
    case UMESHU_NWP_SET_AUTO_PREROTATION:
        (void)va_arg( ap, int );
        break;
    case NATIVE_WINDOW_SET_BUFFERS_TIMESTAMP:
    case UMESHU_NWP_SET_DEQUEUE_TIMEOUT:
        (void)va_arg( ap, int64_t );
        break;
    case UMESHU_NWP_SET_SURFACE_DAMAGE:
        (void)va_arg( ap, size_t );
        (void)va_arg( ap, const android_native_rect_t * );
        break;
    case UMESHU_NWP_GET_NEXT_FRAME_ID:
    {
        uint64_t *out = va_arg( ap, uint64_t * );
        if (out) *out = win->next_frame_id;
        break;
    }
    case UMESHU_NWP_GET_COMPOSITOR_TIMING:
    {
        int64_t *deadline = va_arg( ap, int64_t * );
        int64_t *interval = va_arg( ap, int64_t * );
        int64_t *latency = va_arg( ap, int64_t * );
        if (deadline) *deadline = -1;
        if (interval) *interval = 16666667;
        if (latency) *latency = -1;
        break;
    }
    case UMESHU_NWP_GET_FRAME_TIMESTAMPS:
    {
        int k;
        (void)va_arg( ap, uint64_t );
        for (k = 0; k < 9; ++k)
        {
            int64_t *ts = va_arg( ap, int64_t * );
            if (ts) *ts = -1;
        }
        break;
    }
    case UMESHU_NWP_SET_BUFFERS_SMPTE2086_METADATA:
    case UMESHU_NWP_SET_BUFFERS_CTA861_3_METADATA:
        (void)va_arg( ap, const void * );
        break;
    case UMESHU_NWP_SET_BUFFERS_HDR10_PLUS_METADATA:
        (void)va_arg( ap, size_t );
        (void)va_arg( ap, const void * );
        break;
    case UMESHU_NWP_SET_FRAME_RATE:
    case UMESHU_NWP_ALLOCATE_BUFFERS:
    case UMESHU_NWP_SET_FRAME_TIMELINE_INFO:
    case UMESHU_NWP_SET_BUFFERS_ADDITIONAL_OPTIONS:
        break;
    case UMESHU_NWP_GET_WIDE_COLOR_SUPPORT:
    case UMESHU_NWP_GET_HDR_SUPPORT:
    {
        bool *out = va_arg( ap, bool * );
        if (out) *out = false;
        break;
    }
    case UMESHU_NWP_GET_CONSUMER_USAGE64:
    {
        uint64_t *out = va_arg( ap, uint64_t * );
        if (out) *out = UMESHU_AHB_USAGE_REQUIRED;
        break;
    }
    default:
        WARN( "unsupported vk window perform op %d\n", operation );
        ret = -ENOSYS;
        break;
    }
    pthread_mutex_unlock( &win->lock );
    va_end( ap );

    if (operation == NATIVE_WINDOW_DISCONNECT || operation == NATIVE_WINDOW_API_DISCONNECT)
        release_vulkan_surface( win, FALSE, retired_epoch );
    for (i = 0; i < release_count; ++i) ahb_release( to_release[i] );
    return ret;
}

/* Prepare the handle without holding either lock. The registration and
 * its first frame are then sent together under the bridge mutex. */
static int vk_window_slot_fd( struct AHardwareBuffer *ahb )
{
    int pair[2], err;

    if (socketpair( AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair )) return -1;
    err = ahb_send_handle( ahb, pair[0] );
    close( pair[0] );
    if (!err) return pair[1];
    close( pair[1] );
    ERR( "AHardwareBuffer_sendHandleToUnixSocket failed: %d\n", err );
    return -1;
}

static int vk_window_dequeue_buffer( struct ANativeWindow *window, struct ANativeWindowBuffer **out_buf, int *out_fence )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)window;
    struct AHardwareBuffer *ahb = NULL, *old_ahb = NULL;
    struct ANativeWindowBuffer *anb = NULL;
    uint32_t count, i, chosen = UMESHU_MAX_SWAPCHAIN_SLOTS;
    uint32_t w, h, fmt, stride, ahb_fmt;
    uint64_t usage, epoch;
    int64_t last_present_ns = 0;
    BOOL need_alloc;

    if (!out_buf || !out_fence) return -EINVAL;

    pthread_mutex_lock( &win->lock );
    epoch = __atomic_load_n( &win->epoch, __ATOMIC_RELAXED );
    count = win->buffer_count;
    if (count < 1 || count > UMESHU_MAX_SWAPCHAIN_SLOTS) count = UMESHU_DEFAULT_VK_BUFFER_COUNT;
    for (i = 0; i < count; ++i)
    {
        uint32_t idx = (win->next_slot + i) % count;
        if (!win->slots[idx].dequeued)
        {
            chosen = idx;
            break;
        }
    }
    if (chosen >= count)
    {
        pthread_mutex_unlock( &win->lock );
        return -EAGAIN;
    }

    w = win->user_width ? win->user_width : win->default_width;
    h = win->user_height ? win->user_height : win->default_height;
    if (!w) w = screen_width ? screen_width : 1280;
    if (!h) h = screen_height ? screen_height : 720;
    fmt = win->format ? win->format : UMESHU_AHB_FORMAT_R8G8B8A8_UNORM;
    usage = win->usage | UMESHU_AHB_USAGE_REQUIRED;

    win->slots[chosen].dequeued = TRUE;
    win->next_slot = (chosen + 1) % count;

    need_alloc = !win->slots[chosen].ahb ||
                 !win->slots[chosen].anb ||
                 win->slots[chosen].width != w ||
                 win->slots[chosen].height != h ||
                 win->slots[chosen].req_format != fmt ||
                 win->slots[chosen].usage != usage;

    if (need_alloc)
    {
        old_ahb = win->slots[chosen].ahb;
        win->slots[chosen].ahb = NULL;
        win->slots[chosen].anb = NULL;
        win->slots[chosen].last_present_ns = 0;
    }
    else
    {
        anb = win->slots[chosen].anb;
        last_present_ns = win->slots[chosen].last_present_ns;
    }
    pthread_mutex_unlock( &win->lock );

    if (old_ahb) ahb_release( old_ahb );

    if (!need_alloc && last_present_ns > 0)
    {
        int64_t elapsed = vk_monotonic_now_ns() - last_present_ns;
        if (elapsed >= 0 && elapsed < UMESHU_MIN_SLOT_REUSE_NS)
            vk_sleep_ns( UMESHU_MIN_SLOT_REUSE_NS - elapsed );
    }

    if (need_alloc)
    {
        struct umeshu_ahb_desc req = {
            .width = w,
            .height = h,
            .layers = 1,
            .format = fmt,
            .usage = usage,
        };
        struct umeshu_ahb_desc desc;
        int err;

        if ((err = ahb_allocate( &req, &ahb )) != 0 || !ahb)
        {
            ERR( "AHardwareBuffer_allocate(%ux%u fmt=%u usage=0x%llx) failed: %d\n",
                 w, h, fmt, (unsigned long long)usage, err );
            pthread_mutex_lock( &win->lock );
            if (epoch == __atomic_load_n( &win->epoch, __ATOMIC_RELAXED )) win->slots[chosen].dequeued = FALSE;
            pthread_mutex_unlock( &win->lock );
            return -ENOMEM;
        }

        memset( &desc, 0, sizeof(desc) );
        ahb_describe( ahb, &desc );
        stride = desc.stride ? desc.stride : w;
        ahb_fmt = desc.format ? desc.format : fmt;

        if (ahb_to_anb)
        {
            struct ANativeWindowBuffer *candidate = ahb_to_anb( ahb );
            if (candidate && (unsigned)candidate->common.magic == ANDROID_NATIVE_BUFFER_MAGIC && candidate->handle)
                anb = candidate;
        }
        if (!anb && ahb_get_native_handle)
        {
            const void *native_handle = ahb_get_native_handle( ahb );
            if (native_handle)
            {
                struct ANativeWindowBuffer *fb = &win->slots[chosen].anb_fallback;
                pthread_mutex_lock( &win->lock );
                if (epoch != __atomic_load_n( &win->epoch, __ATOMIC_RELAXED )) goto retired;
                memset( fb, 0, sizeof(*fb) );
                fb->common.magic = ANDROID_NATIVE_BUFFER_MAGIC;
                fb->common.version = sizeof(*fb);
                fb->common.incRef = vk_fallback_anb_ref;
                fb->common.decRef = vk_fallback_anb_ref;
                fb->width = (int)(desc.width ? desc.width : w);
                fb->height = (int)(desc.height ? desc.height : h);
                fb->stride = (int)stride;
                fb->format = (int)ahb_fmt;
                fb->usage = (int)(desc.usage ? (desc.usage & 0xffffffffu) : (usage & 0xffffffffu));
                fb->reserved[0] = (void *)(uintptr_t)(desc.layers ? desc.layers : 1);
                fb->handle = (buffer_handle_t)native_handle;
                fb->reserved_proc[0] = (void *)(uintptr_t)(desc.usage ? desc.usage : usage);
                pthread_mutex_unlock( &win->lock );
                anb = fb;
            }
        }
        if (!anb)
        {
            ERR( "failed to convert AHardwareBuffer %p to ANativeWindowBuffer (to_anb=%p get_handle=%p)\n",
                 ahb, ahb_to_anb, ahb_get_native_handle );
            ahb_release( ahb );
            pthread_mutex_lock( &win->lock );
            if (epoch == __atomic_load_n( &win->epoch, __ATOMIC_RELAXED )) win->slots[chosen].dequeued = FALSE;
            pthread_mutex_unlock( &win->lock );
            return -EINVAL;
        }

        pthread_mutex_lock( &win->lock );
        if (epoch != __atomic_load_n( &win->epoch, __ATOMIC_RELAXED )) goto retired;
        win->slots[chosen].id = __atomic_add_fetch( &next_vk_slot_id, 1, __ATOMIC_RELAXED );
        win->slots[chosen].ahb = ahb;
        win->slots[chosen].anb = anb;
        win->slots[chosen].width = w;
        win->slots[chosen].height = h;
        win->slots[chosen].req_format = fmt;
        win->slots[chosen].ahb_format = ahb_fmt;
        win->slots[chosen].usage = usage;
        win->slots[chosen].stride = stride;
        pthread_mutex_unlock( &win->lock );
    }

    if (epoch != __atomic_load_n( &win->epoch, __ATOMIC_ACQUIRE )) return -ENODEV;
    *out_buf = anb;
    *out_fence = -1;
    return 0;

retired:
    pthread_mutex_unlock( &win->lock );
    ahb_release( ahb );
    return -ENODEV;
}

/* Host slots are shared between AHB and GDI for each window. Cache the
 * actual allocation id, not just the delivery generation: GDI or another
 * swapchain may have replaced the registration since the last queue. */
static BOOL present_vk_slot( struct umeshu_vk_window *win, uint64_t epoch, uint64_t id,
                             struct AHardwareBuffer *ahb, struct umeshu_buffer_register_payload *reg )
{
    struct umeshu_frame_present_payload frame = { .backend = UMESHU_BACKEND_VULKAN_SWAPCHAIN, .dirty_count = 1 };
    struct bridge_window *w;
    uint32_t index = reg->slot_index;
    int fd = -1;
    BOOL sent = FALSE;

    pthread_mutex_lock( &mutex );
    for (;;)
    {
        if (control_fd < 0 || !foreground || !attached || !delivery.surface_generation ||
            win->detached || epoch != __atomic_load_n( &win->epoch, __ATOMIC_ACQUIRE ) ||
            !(w = find_window( win->hwnd )) || w->minimized || (w != primary && !w->popup)) goto done;

        reg->window_id = window_id( w );
        reg->generation = delivery.surface_generation;
        if (w->vk_generation != reg->generation)
        {
            memset( w->vk_slots, 0, sizeof(w->vk_slots) );
            w->vk_generation = reg->generation;
        }
        if (w->vk_slots[index] == id) break;
        if (fd >= 0)
        {
            if (!send_packet( control_fd, UMESHU_MSG_BUFFER_REGISTER, reg, sizeof(*reg), fd )) goto done;
            w->vk_slots[index] = id;
            if (index < UMESHU_RING_SLOTS && buffer.window_id == reg->window_id)
                ring_slots[index].generation = 0;
            break;
        }
        pthread_mutex_unlock( &mutex );
        if ((fd = vk_window_slot_fd( ahb )) < 0) return FALSE;
        pthread_mutex_lock( &mutex );
    }

    frame.window_id = reg->window_id;
    frame.frame_digest = frame_number + 1;
    frame.slot_index = index;
    frame.generation = reg->generation;
    frame.width = reg->width;
    frame.height = reg->height;
    frame.dirty_rects[0] = (struct umeshu_dirty_rect){0, 0, frame.width, frame.height};
    if ((sent = send_packet( control_fd, UMESHU_MSG_FRAME_PRESENT, &frame, sizeof(frame), -1 )))
    {
        ++frame_number;
        w->vk = win;
        w->vk_epoch = epoch;
    }
done:
    pthread_mutex_unlock( &mutex );
    if (fd >= 0) close( fd );
    return sent;
}

static int vk_window_queue_buffer( struct ANativeWindow *window, struct ANativeWindowBuffer *buffer, int fence_fd )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)window;
    struct AHardwareBuffer *ahb = NULL;
    uint32_t chosen = UMESHU_MAX_SWAPCHAIN_SLOTS, i;
    struct umeshu_buffer_register_payload reg = {0};
    uint64_t id = 0, epoch;
    BOOL fence_ok = TRUE;
    int64_t presented_ns = 0;

    pthread_mutex_lock( &win->lock );
    epoch = __atomic_load_n( &win->epoch, __ATOMIC_RELAXED );
    for (i = 0; i < UMESHU_MAX_SWAPCHAIN_SLOTS; ++i)
    {
        if (win->slots[i].ahb && win->slots[i].anb == buffer)
        {
            chosen = i;
            ahb = win->slots[i].ahb;
            ahb_acquire( ahb ); /* disconnect may release the slot during the fence wait */
            id = win->slots[i].id;
            reg.slot_index = i;
            reg.width = win->slots[i].width;
            reg.height = win->slots[i].height;
            reg.stride_pixels = win->slots[i].stride;
            reg.ahb_format = win->slots[i].ahb_format;
            break;
        }
    }
    pthread_mutex_unlock( &win->lock );

    if (chosen >= UMESHU_MAX_SWAPCHAIN_SLOTS)
    {
        if (fence_fd >= 0) close( fence_fd );
        return -EINVAL;
    }

    /* Wait for GPU rendering & cache flushes to complete before handing the AHB to
     * SurfaceFlinger (matching umeshu_vk_loader.cpp). This provides GPU backpressure
     * for Mesa EGL/Zink (which passes __DRI2_NOTHROTTLE_SWAPBUFFER) and avoids piling
     * unsignaled KGSL fences onto SurfaceFlinger. */
    if (fence_fd >= 0)
    {
        int wait_rc = vk_wait_sync_fd( fence_fd, UMESHU_FENCE_WAIT_TIMEOUT_MS );
        close( fence_fd );
        fence_fd = -1;
        if (wait_rc <= 0)
        {
            static int64_t last_warn_ns;
            int64_t now = vk_monotonic_now_ns();
            int64_t prev = __atomic_load_n( &last_warn_ns, __ATOMIC_RELAXED );
            if (!prev || now - prev >= 1000000000LL)
            {
                WARN( "vk_window_queue_buffer slot %u fence wait %s (rc=%d), dropping frame\n",
                      chosen, wait_rc == 0 ? "timed out" : "failed", wait_rc );
                __atomic_store_n( &last_warn_ns, now, __ATOMIC_RELAXED );
            }
            fence_ok = FALSE;
        }
    }

    if (fence_ok && present_vk_slot( win, epoch, id, ahb, &reg )) presented_ns = vk_monotonic_now_ns();

    pthread_mutex_lock( &win->lock );
    if (win->slots[chosen].id == id)
    {
        if (presented_ns > 0) win->slots[chosen].last_present_ns = presented_ns;
        win->slots[chosen].dequeued = FALSE;
        win->next_frame_id++;
    }
    pthread_mutex_unlock( &win->lock );
    ahb_release( ahb );

    return 0;
}

static int vk_window_cancel_buffer( struct ANativeWindow *window, struct ANativeWindowBuffer *buffer, int fence_fd )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)window;
    unsigned int i;

    pthread_mutex_lock( &win->lock );
    for (i = 0; i < UMESHU_MAX_SWAPCHAIN_SLOTS; ++i)
    {
        if (win->slots[i].ahb && win->slots[i].anb == buffer)
        {
            win->slots[i].dequeued = FALSE;
            break;
        }
    }
    pthread_mutex_unlock( &win->lock );

    if (fence_fd >= 0) close( fence_fd );
    return 0;
}

static int vk_window_dequeue_buffer_deprecated( struct ANativeWindow *window, struct ANativeWindowBuffer **buffer )
{
    int fence = -1, ret = vk_window_dequeue_buffer( window, buffer, &fence );
    if (fence >= 0) close( fence );
    return ret;
}

static int vk_window_lock_buffer_deprecated( struct ANativeWindow *window, struct ANativeWindowBuffer *buffer )
{
    return 0;
}

static int vk_window_queue_buffer_deprecated( struct ANativeWindow *window, struct ANativeWindowBuffer *buffer )
{
    return vk_window_queue_buffer( window, buffer, -1 );
}

static int vk_window_cancel_buffer_deprecated( struct ANativeWindow *window, struct ANativeWindowBuffer *buffer )
{
    return vk_window_cancel_buffer( window, buffer, -1 );
}

struct ANativeWindow *umeshu_bridge_create_vulkan_window( HWND hwnd )
{
    struct umeshu_vk_window *win;

    if (!enabled || !ahb_allocate || !ahb_acquire || !ahb_release || !ahb_describe || !ahb_send_handle ||
        (!ahb_to_anb && !ahb_get_native_handle))
    {
        WARN( "Umeshu Vulkan bridge unavailable (enabled=%d, ahb=%d%d%d%d%d anb=%d%d)\n",
              enabled, !!ahb_allocate, !!ahb_acquire, !!ahb_release, !!ahb_describe, !!ahb_send_handle,
              !!ahb_to_anb, !!ahb_get_native_handle );
        return NULL;
    }

    if (!(win = calloc( 1, sizeof(*win) ))) return NULL;
    if (pthread_mutex_init( &win->lock, NULL ) != 0)
    {
        free( win );
        return NULL;
    }

    win->base.common.magic             = ANDROID_NATIVE_WINDOW_MAGIC;
    win->base.common.version           = sizeof(struct ANativeWindow);
    win->base.common.incRef            = vk_window_inc_ref;
    win->base.common.decRef            = vk_window_dec_ref;
    win->base.minSwapInterval          = 0;
    win->base.maxSwapInterval          = 1;
    win->base.xdpi                     = 96.0f;
    win->base.ydpi                     = 96.0f;
    win->base.setSwapInterval          = vk_window_set_swap_interval;
    win->base.dequeueBuffer_DEPRECATED = vk_window_dequeue_buffer_deprecated;
    win->base.lockBuffer_DEPRECATED    = vk_window_lock_buffer_deprecated;
    win->base.queueBuffer_DEPRECATED   = vk_window_queue_buffer_deprecated;
    win->base.query                    = vk_window_query;
    win->base.perform                  = vk_window_perform;
    win->base.cancelBuffer_DEPRECATED  = vk_window_cancel_buffer_deprecated;
    win->base.dequeueBuffer            = vk_window_dequeue_buffer;
    win->base.queueBuffer              = vk_window_queue_buffer;
    win->base.cancelBuffer             = vk_window_cancel_buffer;

    win->ref = 1;
    win->hwnd = NtUserGetAncestor( hwnd, GA_ROOT );
    if (!win->hwnd) win->hwnd = hwnd;
    win->format = UMESHU_AHB_FORMAT_R8G8B8A8_UNORM;
    win->buffer_count = UMESHU_DEFAULT_VK_BUFFER_COUNT;
    win->next_frame_id = 1;
    vk_window_get_hwnd_size( hwnd, &win->default_width, &win->default_height );

    TRACE( "created virtual ANativeWindow %p for hwnd %p (%ux%u)\n",
           &win->base, hwnd, win->default_width, win->default_height );
    return &win->base;
}

void umeshu_bridge_update_vulkan_window( struct ANativeWindow *window, HWND hwnd )
{
    struct umeshu_vk_window *win = (struct umeshu_vk_window *)window;
    struct bridge_window *w;
    HWND root;
    RECT rc;

    if (!win || !hwnd) return;
    /* A child surface can move to another top-level window without a
     * native API disconnect. Release its old target before retargeting. */
    root = NtUserGetAncestor( hwnd, GA_ROOT );
    pthread_mutex_lock( &mutex );
    if (root && root != win->hwnd && !win->detached)
    {
        if ((w = find_window( win->hwnd )) && w->vk == win)
        {
            deactivate_vulkan( w );
            enqueue_window( w, WM_ANDROID_REFRESH, NULL );
        }
        win->hwnd = root;
    }
    pthread_mutex_unlock( &mutex );
    if (NtUserGetClientRect( hwnd, &rc, NtUserGetDpiForWindow( hwnd ) ) &&
        rc.right > rc.left && rc.bottom > rc.top)
    {
        pthread_mutex_lock( &win->lock );
        win->default_width = (uint32_t)(rc.right - rc.left);
        win->default_height = (uint32_t)(rc.bottom - rc.top);
        pthread_mutex_unlock( &win->lock );
    }
}
