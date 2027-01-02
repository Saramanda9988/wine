/* Common host window routing, Wine event queues and GDI transport.
 * Included by the Android and macOS Unix drivers, each with its own transport state.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef __WINE_UMESHU_BRIDGE_H
#define __WINE_UMESHU_BRIDGE_H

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
#ifdef __APPLE__
    struct umeshu_surface_ack_payload ack;
#endif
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
#ifdef __APPLE__
    case UMESHU_MSG_SURFACE_ACK: size = sizeof(p->ack); break;
#endif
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
    BOOL minimized, popup, disabled, owner_disabled, gpu_active;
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
static uint32_t held_vks[8];
static uint8_t held_buttons;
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
#ifdef __APPLE__
    uint64_t in_flight;
#endif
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
#ifdef __APPLE__
    if (pipe( fds )) return FALSE;
    if (fcntl( fds[0], F_SETFD, FD_CLOEXEC ) || fcntl( fds[1], F_SETFD, FD_CLOEXEC ) ||
        fcntl( fds[0], F_SETFL, O_NONBLOCK ) || fcntl( fds[1], F_SETFL, O_NONBLOCK ))
    {
        close( fds[0] );
        close( fds[1] );
        return FALSE;
    }
#else
    if (pipe2( fds, O_NONBLOCK | O_CLOEXEC )) return FALSE;
#endif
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

BOOL umeshu_bridge_window_is_gpu_active( HWND hwnd )
{
    struct bridge_window *w;
    BOOL active;

    pthread_mutex_lock( &mutex );
    w = find_window( hwnd );
    active = w && (w->gpu_active || w->vk != NULL);
    pthread_mutex_unlock( &mutex );
    return active;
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

    if (msg == WM_WINE_FIRST_DRIVER_MSG)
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
#ifdef __APPLE__
                struct umeshu_input_event_payload local = *input;
                if (primary && input->kind <= UMESHU_INPUT_MOUSE_WHEEL)
                {
                    local.x -= w->rects.client.left - primary->rects.client.left;
                    local.y -= w->rects.client.top - primary->rects.client.top;
                }
                enqueue_window( w, msg, &local );
#else
                enqueue_window( w, msg, input );
#endif
                return;
            }
        return;
    }
    enqueue_window( w, msg, input );
}

static void release_held_inputs( HWND hwnd, const RECT *client )
{
    static const DWORD up[] = {0, MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
    unsigned int vk, b;

    (void)client;
    for (vk = 1; vk < 256; ++vk)
    {
        if (held_vks[vk >> 5] & (1u << (vk & 31)))
        {
            INPUT in = {0};
            held_vks[vk >> 5] &= ~(1u << (vk & 31));
            in.type = INPUT_KEYBOARD;
            in.ki.wVk = vk;
#ifdef __APPLE__
            in.ki.wScan = NtUserMapVirtualKeyEx( vk, MAPVK_VK_TO_VSC_EX, 0 );
#else
            in.ki.wScan = ANDROID_MapVirtualKeyEx( vk, MAPVK_VK_TO_VSC_EX, 0 );
#endif
            if (in.ki.wScan & 0xff00) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
            in.ki.wScan &= 0xff;
            in.ki.dwFlags |= KEYEVENTF_KEYUP;
            NtUserSendHardwareInput( 0, 0, &in, 0 );
        }
    }
    for (b = 1; b < ARRAY_SIZE(up); ++b)
    {
        if (held_buttons & (1u << b))
        {
            INPUT in = {0};
            held_buttons &= (uint8_t)~(1u << b);
            in.type = INPUT_MOUSE;
            in.mi.dwFlags = up[b];
            NtUserSendHardwareInput( hwnd, 0, &in, 0 );
        }
    }
}

static void inject( HWND hwnd, const RECT *client, const struct umeshu_input_event_payload *e )
{
    static const DWORD down[] = {0, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN};
    static const DWORD up[] = {0, MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
    INPUT in = {0};
    HWND focus = NtUserGetForegroundWindow();
    BOOL is_release = e->kind == UMESHU_INPUT_KEY_UP || e->kind == UMESHU_INPUT_MOUSE_UP;

    /* Keep untargeted broadcasts and cross-window keyboard input restricted to
     * the local foreground window. When foreground is NULL or owned by another
     * process (e.g. explorer.exe or a closed splash/video window), activate the
     * host-selected target window so input cannot deadlock on lost focus.
     * Release events always proceed without stealing focus so keys/buttons
     * cannot get stuck across focus loss or backgrounding. */
    if (hwnd != focus && !is_release)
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
        if (e->kind == UMESHU_INPUT_KEY_DOWN) held_vks[e->code >> 5] |= 1u << (e->code & 31);
        else held_vks[e->code >> 5] &= ~(1u << (e->code & 31));
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = e->code; /* Win32 VK, not Android KeyEvent.KEYCODE_*. */
#ifdef __APPLE__
        in.ki.wScan = NtUserMapVirtualKeyEx( e->code, MAPVK_VK_TO_VSC_EX, 0 );
#else
        in.ki.wScan = ANDROID_MapVirtualKeyEx( e->code, MAPVK_VK_TO_VSC_EX, 0 );
#endif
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
        if (e->kind == UMESHU_INPUT_MOUSE_DOWN) held_buttons |= (uint8_t)(1u << e->code);
        else held_buttons &= (uint8_t)~(1u << e->code);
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
        BOOL valid, minimized, is_release;
        next = a->next;
        is_release = !a->msg && (a->input.kind == UMESHU_INPUT_KEY_UP || a->input.kind == UMESHU_INPUT_MOUSE_UP);
        pthread_mutex_lock( &mutex );
        w = find_window( a->hwnd );
        valid = w && (w == primary || (w->popup && !w->minimized)) &&
                (a->msg || is_release || (!w->disabled && a->epoch == input_epoch && foreground && attached));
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
                if (!active) release_held_inputs( a->hwnd, &client );
                if (active && a->hwnd != focus)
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
                    NtUserPostMessage( a->hwnd, WM_ACTIVATEAPP, active, 0 );
                    NtUserPostMessage( a->hwnd, WM_NCACTIVATE, active, 0 );
                    NtUserPostMessage( a->hwnd, WM_ACTIVATE,
                                       MAKEWPARAM( active ? WA_ACTIVE : WA_INACTIVE, minimized ), 0 );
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

#ifdef __APPLE__
    /* The framework positions and hit-tests layers relative to the primary client. */
    if (primary)
    {
        g.client_x -= primary->rects.client.left;
        g.client_y -= primary->rects.client.top;
    }
#endif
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
    w->gpu_active = FALSE;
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
        enqueue_window( w, WM_WINE_FIRST_DRIVER_MSG, NULL );
        if (close_pending)
        {
            close_pending = FALSE;
            enqueue_window( w, ACTION_CLOSE, NULL );
        }
    }
#ifdef __APPLE__
    update_popups(); /* Offsets also change when the primary moves. */
#else
    if (switched) update_popups();
#endif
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
            enqueue_window( w, WM_WINE_FIRST_DRIVER_MSG, NULL );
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
    if (list_empty( &windows ))
    {
        memset( held_vks, 0, sizeof(held_vks) );
        held_buttons = 0;
    }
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
#ifndef __APPLE__
    if (native_window) release_window( native_window );
    native_window = NULL;
#endif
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
#ifndef __APPLE__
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
#endif
            attached = full_redraw = TRUE;
            acknowledge( UMESHU_SURFACE_ACK_ATTACHED );
            enqueue( WM_WINE_FIRST_DRIVER_MSG, NULL );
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
                enqueue( WM_WINE_FIRST_DRIVER_MSG, NULL );
                break;
            case UMESHU_LIFECYCLE_REQUEST_SHUTDOWN:
                /* A request can precede creation of the first window. */
                if (primary) enqueue( ACTION_CLOSE, NULL );
                else close_pending = TRUE;
                break;
            }
            break;
#ifdef __APPLE__
        case UMESHU_MSG_SURFACE_ACK:
            if (p.ack.state == UMESHU_SURFACE_ACK_FRAME_PRESENTED &&
                p.ack.surface_generation == delivery.surface_generation && p.ack.window_id == buffer.window_id &&
                p.ack.frame_number && (display.feature_flags & UMESHU_FEATURE_FRAME_RELEASE))
            {
                unsigned int i;
                for (i = 0; i < UMESHU_RING_SLOTS; ++i)
                    if (ring_slots[i].in_flight == p.ack.frame_number)
                    {
                        ring_slots[i].in_flight = 0;
                        if (p.ack.status_code) full_redraw = TRUE;
                        break;
                    }
            }
            break;
#endif
        case UMESHU_MSG_INPUT_EVENT:
            if ((attached && foreground) || p.input.kind == UMESHU_INPUT_KEY_UP ||
                p.input.kind == UMESHU_INPUT_MOUSE_UP)
                enqueue( 0, &p.input );
            break;
        }
        pthread_mutex_unlock( &mutex );
    }
    pthread_mutex_lock( &mutex );
    drop_surface();
#ifndef __APPLE__
    if (pending_window) release_window( pending_window );
    pending_window = NULL;
#endif
    close( control_fd );
    control_fd = -1;
    pthread_mutex_unlock( &mutex );
    return NULL;
}

static BOOL prepare_buffer( uint64_t id, int width, int height )
{
    size_t size;
    void *bits;
    if (buffer.bits && buffer.window_id == id && width == buffer.width && height == buffer.height) return TRUE;
    if (width <= 0 || height <= 0 || width > 32767 || height > 32767 ||
        (size_t)width * height > SIZE_MAX / sizeof(DWORD)) return FALSE;
    size = (size_t)width * height * sizeof(DWORD);
#ifndef __APPLE__
    if (id == 1 && native_window && set_geometry( native_window, width, height, WINDOW_FORMAT_RGBA_8888 )) return FALSE;
#endif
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
static BOOL reserve_ring_slot( struct bridge_window *w, const struct damage_region *damage )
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

    /* A busy slot may be replaced but never overwritten. SCM_RIGHTS keeps
     * its old mapping alive at the consumer. Without release notifications
     * every registration is single-use. */
    if (!slot->bits || slot->generation != delivery.surface_generation ||
#ifdef __APPLE__
        slot->in_flight ||
#endif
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
#ifdef __APPLE__
        fd = create_shared_memory( buffer.size );
#else
        if (fd < 0 && create_shared_memory) fd = create_shared_memory( "umeshu_gdi", buffer.size );
#endif
        if (fd < 0) return FALSE;
        bits = mmap( NULL, buffer.size, PROT_WRITE | PROT_READ, MAP_SHARED, fd, 0 );
        if (bits == MAP_FAILED)
        {
            close( fd );
            return FALSE;
        }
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
        add_damage( &slot->pending, (RECT){0, 0, buffer.width, buffer.height} );
    }
    buffer.slot = next_slot;
    return TRUE;
}

static BOOL submit_ring_slot( struct umeshu_frame_present_payload *frame, const struct damage_region *damage )
{
    struct shared_slot *slot = &ring_slots[buffer.slot];
    unsigned int i;

    slot->pending.count = 0;
    slot->pending.collapsed = FALSE;
    frame->frame_digest = frame_number + 1;
    frame->slot_index = buffer.slot;
    frame->generation = delivery.surface_generation;
    frame->width = buffer.width;
    frame->height = buffer.height;
    frame->dirty_count = damage->count;
    for (i = 0; i < damage->count; ++i)
    {
        const RECT *r = &damage->rects[i];
        frame->dirty_rects[i] = (struct umeshu_dirty_rect){r->left, r->top, r->right - r->left, r->bottom - r->top};
    }
    __atomic_thread_fence( __ATOMIC_RELEASE );
    if (!send_packet( control_fd, UMESHU_MSG_FRAME_PRESENT, frame, sizeof(*frame), -1 )) return FALSE;
#ifdef __APPLE__
    slot->in_flight = frame->frame_digest;
#endif
    return TRUE;
}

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
#ifdef __APPLE__
    use_native = FALSE;
#else
    use_native = !w->popup && native_window;
#endif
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
#ifndef __APPLE__
    if (use_native)
    {
        /* ANativeWindow_lock accepts a single in/out rectangle. */
        damage = damage_bounds( &changed );
        ok = umeshu_bridge_present_native_window( &damage );
    }
    else
#endif
    if ((ok = reserve_ring_slot( w, &changed )))
    {
        struct shared_slot *slot = &ring_slots[buffer.slot];
        for (i = 0; i < slot->pending.count; ++i)
            copy_rect_pixels( slot->bits, buffer.bits, buffer.width, &slot->pending.rects[i] );
        ok = submit_ring_slot( &frame, &changed );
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

#endif
