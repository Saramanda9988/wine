/* Exercise the real macdrv transport with an AF_UNIX host and test Win32 callbacks.
 * No running Wine, Cocoa window, GPU or generated Wine headers required.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "mock_windows.h"

static HWND other = (HWND)0x10063;
static int listener, peer;
static BOOL legacy;

static void *accept_connection( void *unused )
{
    struct umeshu_handshake_payload hello;
    struct umeshu_handshake_ack_payload ack = {1280,720,60000,UMESHU_FEATURE_FRAME_RELEASE};
    struct umeshu_surface_delivered_payload surface = {
        1, 101, 1280, 720, UMESHU_BACKEND_GDI_SURFACE, UMESHU_DELIVERY_SHARED_AHB_FALLBACK, 0,
    };
    struct umeshu_packet_header h;
    int attempt = 0;
    do
    {
        assert((peer = accept( listener, NULL, NULL )) >= 0);
        assert(read_all( peer, &h, sizeof(h), now_ms() + 3000 ));
        assert(h.kind == UMESHU_MSG_HANDSHAKE && h.payload_len == sizeof(hello));
        assert(read_all( peer, &hello, sizeof(hello), now_ms() + 3000 ));
        assert(hello.pid == getpid());
        if (attempt++)
        {
            assert(hello.client_role == UMESHU_ROLE_WINEANDROID_DRV);
            break;
        }
        assert(hello.client_role == (UMESHU_ROLE_WINEANDROID_DRV | UMESHU_ROLE_FLAG_FRAME_RELEASE));
        if (!legacy) break;
        close( peer );
        ack.feature_flags = 0;
    } while (1);
    assert(send_packet( peer, UMESHU_MSG_HANDSHAKE_ACK, &ack, sizeof(ack), -1 ));
    assert(send_packet( peer, UMESHU_MSG_SURFACE_DELIVERED, &surface, sizeof(surface), -1 ));
    return NULL;
}

/* Verify the passed descriptor and dimensions, and keep our own read mapping
 * after close to catch overwriting a frame without a release. */
static int receive( unsigned int kind, void *payload, size_t size )
{
    struct umeshu_packet_header h;
    struct iovec iov = {&h, sizeof(h)};
    union { struct cmsghdr align; char bytes[CMSG_SPACE(sizeof(int))]; } control;
    struct msghdr msg = {.msg_iov = &iov, .msg_iovlen = 1, .msg_control = control.bytes,
                         .msg_controllen = sizeof(control.bytes)};
    int fd = -1;
    assert(wait_fd( peer, POLLIN, now_ms() + 3000 ));
    assert(recvmsg( peer, &msg, MSG_WAITALL ) == sizeof(h));
    assert(h.magic == UMESHU_PROTOCOL_MAGIC && h.version == UMESHU_PROTOCOL_VERSION);
    assert(h.kind == kind && h.payload_len == size && h.attached_fds == (kind == UMESHU_MSG_BUFFER_REGISTER));
    if (h.attached_fds)
    {
        struct cmsghdr *c = CMSG_FIRSTHDR( &msg );
        assert(c && c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS && c->cmsg_len == CMSG_LEN(sizeof(fd)));
        memcpy( &fd, CMSG_DATA(c), sizeof(fd) );
    }
    assert(read_all( peer, payload, size, now_ms() + 3000 ));
    return fd;
}

static struct umeshu_window_geometry_payload geometry( uint64_t id, UINT state )
{
    struct umeshu_window_geometry_payload g;
    receive( UMESHU_MSG_WINDOW_GEOMETRY, &g, sizeof(g) );
    assert(g.window_id == id && g.state == state);
    return g;
}

static void send_input( uint64_t id, UINT kind, UINT code )
{
    struct umeshu_input_event_payload e = {id, 40, 30, code, 1, kind, {0}};
    assert(send_packet( peer, UMESHU_MSG_INPUT_EVENT, &e, sizeof(e), -1 ));
}

static void test_pixels(void)
{
    enum { width = 96, height = 64 };
    DWORD rgba[width * height] = {0}, *slots[UMESHU_RING_SLOTS] = {0};
    const RECT rect = {0,0,width,height};
    BITMAPINFO info = {.bmiHeader = {.biWidth = width, .biHeight = -height}};
    struct window_surface surf = {.hwnd = main_window, .alpha_bits = 0xff000000, .color_key = CLR_INVALID};
    unsigned int i;
    for (i = 0; i < UMESHU_RING_SLOTS + 2; ++i)
    {
        struct umeshu_buffer_register_payload r;
        struct umeshu_frame_present_payload f;
        struct umeshu_surface_ack_payload ack;
        unsigned int slot = i % UMESHU_RING_SLOTS;
        RECT dirty = {i,0,i+1,1};
        rgba[i] = 0x962b33;
        assert(umeshu_bridge_flush_surface( &surf, &rect, &dirty, &info, rgba, NULL, 0 ));
        if (i < UMESHU_RING_SLOTS || legacy || slot == 0)
        {
            int fd = receive( UMESHU_MSG_BUFFER_REGISTER, &r, sizeof(r) );
            assert(r.window_id == 1 && r.generation == 101 && r.slot_index == slot);
            assert(r.width == width && r.height == height && r.stride_pixels == width && r.ahb_format == 1);
            if (slots[slot])
            {
                assert(slots[slot][i] == 0xff000000); /* Previous mapping remains unchanged. */
                munmap( slots[slot], sizeof(rgba) );
            }
            slots[slot] = mmap( NULL, sizeof(rgba), PROT_READ, MAP_SHARED, fd, 0 );
            assert(slots[slot] != MAP_FAILED);
            close( fd );
        }
        receive( UMESHU_MSG_FRAME_PRESENT, &f, sizeof(f) );
        assert(f.frame_digest == i+1 && f.slot_index == slot && f.backend == UMESHU_BACKEND_GDI_SURFACE);
        assert(f.dirty_count == 1 && f.dirty_rects[0].width == (i ? 1 : width));
        for (unsigned int j = 0; j <= i; j++) assert(slots[slot][j] == 0xff332b96);
        ack = (struct umeshu_surface_ack_payload){1, f.frame_digest, i ? 101 : 100,
                    UMESHU_SURFACE_ACK_FRAME_PRESENTED, f.backend, getpid(), -1, 0};
        if (!legacy) assert(send_packet( peer, UMESHU_MSG_SURFACE_ACK, &ack, sizeof(ack), -1 ));
        send_input( 1, UMESHU_INPUT_MOUSE_DOWN, UMESHU_MOUSE_LEFT );
        drain_input();
        assert(recipient == main_window && last_input.mi.dx == 140 && last_input.mi.dy == 110);
    }
    for (i = 0; i < UMESHU_RING_SLOTS; ++i) munmap( slots[i], sizeof(rgba) );
}

static void test_windows(void)
{
    struct window_rects rects = {
        .window = {128,90,176,122}, .visible = {128,90,176,122}, .client = {128,90,176,122},
    };
    struct umeshu_window_geometry_payload g;
    uint64_t id = HandleToULong( dialog_hwnd );
    STYLESTRUCT style = {WS_VISIBLE, WS_VISIBLE | WS_DISABLED};
    unsigned int before;

    assert(driver->pOpenGLInit( 0, NULL, NULL ) == STATUS_INVALID_PARAMETER);
    assert(driver->pOpenGLInit( 1, NULL, NULL ) == STATUS_SUCCESS);
    assert(driver->pCreateWindow( panel ));
    driver->pWindowPosChanged( viewport, NULL, NULL, 0, &rects, NULL );
    assert(umeshu_macdrv_window_id( viewport ) == 1);
    assert(driver->pCreateWindow( viewport ));
    driver->pSetWindowStyle( main_window, GWL_STYLE, &style );
    assert(geometry( 1, UMESHU_WINDOW_RESIZED ).reserved & UMESHU_WINDOW_FLAG_DISABLED);
    focused = dialog_hwnd;
    umeshu_bridge_window_changed( dialog_hwnd, &rects, WS_VISIBLE | WS_POPUP );
    assert(umeshu_macdrv_window_id( dialog_hwnd ) == id);
    driver->pSetParent( panel, dialog_hwnd, main_window );
    assert(umeshu_macdrv_window_id( viewport ) == id);
    g = geometry( id, UMESHU_WINDOW_VISIBLE_POPUP );
    assert(g.client_x == 28 && g.client_y == 10 && (g.reserved & UMESHU_WINDOW_FLAG_MODAL));
    assert(driver->pProcessEvents( QS_ALLINPUT ));
    before = input_count;
    send_input( 1, UMESHU_INPUT_MOUSE_DOWN, UMESHU_MOUSE_LEFT );
    drain_input();
    assert(input_count == before);
    send_input( id, UMESHU_INPUT_MOUSE_DOWN, UMESHU_MOUSE_LEFT );
    drain_input();
    assert(input_count == before + 1 && recipient == dialog_hwnd);
    assert(last_input.mi.dx == 140 && last_input.mi.dy == 110);
    send_input( id, UMESHU_INPUT_KEY_DOWN, VK_SPACE );
    drain_input();
    assert(last_input.type == INPUT_KEYBOARD && last_input.ki.wVk == VK_SPACE);
    driver->pDestroyWindow( dialog_hwnd );
    geometry( id, UMESHU_WINDOW_DESTROYED );
    assert(!umeshu_macdrv_window_id( dialog_hwnd ));
    assert(!umeshu_macdrv_window_id( viewport ));
    driver->pSetParent( panel, main_window, dialog_hwnd );
    style = (STYLESTRUCT){WS_VISIBLE | WS_DISABLED, WS_VISIBLE};
    driver->pSetWindowStyle( main_window, GWL_STYLE, &style );
    assert(!geometry( 1, UMESHU_WINDOW_RESIZED ).reserved);

    focused = other;
    umeshu_bridge_window_changed( other, &rects, WS_VISIBLE | WS_CAPTION );
    assert(geometry( 1, UMESHU_WINDOW_VISIBLE_PRIMARY ).width == 48);
    assert(umeshu_macdrv_window_id( other ) == 1 && !umeshu_macdrv_window_id( main_window ));
    assert(!umeshu_macdrv_window_id( viewport ));
    focused = main_window;
    driver->pActivateWindow( main_window, other );
    assert(geometry( 1, UMESHU_WINDOW_VISIBLE_PRIMARY ).width == 96);
    assert(!umeshu_macdrv_window_id( other ) && umeshu_macdrv_window_id( main_window ) == 1);
    assert(umeshu_macdrv_window_id( viewport ) == 1);
    driver->pDestroyWindow( viewport );
    assert(!umeshu_macdrv_window_id( viewport ) && umeshu_macdrv_window_id( panel ) == 1);
    driver->pDestroyWindow( panel );
    driver->pDestroyWindow( other );
    assert(driver->pProcessEvents( QS_ALLINPUT ));
}

int main( int argc, char **argv )
{
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    struct umeshu_surface_ack_payload ack;
    struct window_rects rects = {
        .window = {100,80,196,144}, .visible = {100,80,196,144}, .client = {100,80,196,144},
    };
    struct umeshu_lifecycle_cmd_payload lifecycle = {UMESHU_LIFECYCLE_PREPARE_BACKGROUND, 1};
    int64_t deadline;
    pthread_t server;
    BOOL disconnected = FALSE;

    assert(argc == 3);
    alarm( 15 );
    legacy = !strcmp( argv[2], "legacy" );
    unsetenv( "UMESHU_HOST_SOCKET" );
    setenv( "UMESHU_MACOS_PRESENT", "host", 1 );
    assert(!umeshu_macdrv_host_path());
    setenv( "UMESHU_HOST_SOCKET", argv[1], 1 );
    setenv( "UMESHU_MACOS_PRESENT", "wine", 1 );
    assert(!umeshu_macdrv_host_path());
    unsetenv( "UMESHU_MACOS_PRESENT" );
    assert(!umeshu_macdrv_host_path());
    setenv( "UMESHU_MACOS_PRESENT", "host", 1 );
    assert((listener = socket( AF_UNIX, SOCK_STREAM, 0 )) >= 0);
    assert(strlen(argv[1]) < sizeof(address.sun_path));
    strcpy( address.sun_path, argv[1] );
    assert(!bind( listener, (struct sockaddr *)&address, sizeof(address) ));
    assert(!listen( listener, 2 ));
    assert(!pthread_create( &server, NULL, accept_connection, NULL ));
    assert(!umeshu_macdrv_host_init( umeshu_macdrv_host_path() ));
    assert(!pthread_join( server, NULL ));
    close( listener );
    unlink( argv[1] );
    receive( UMESHU_MSG_SURFACE_ACK, &ack, sizeof(ack) );
    assert(ack.surface_generation == 101 && ack.state == UMESHU_SURFACE_ACK_ATTACHED);
    assert(!pipe( gui.pipe ) && !fcntl( gui.pipe[0], F_SETFL, O_NONBLOCK ));
    umeshu_bridge_window_changed( main_window, &rects, WS_VISIBLE | WS_POPUP );
    assert(focused == main_window && umeshu_macdrv_window_id( main_window ) == 1);
    assert(geometry( 1, UMESHU_WINDOW_VISIBLE_PRIMARY ).width == 96);
    drain_input();
    test_pixels();
    test_windows();
    assert(send_packet( peer, UMESHU_MSG_LIFECYCLE_CMD, &lifecycle, sizeof(lifecycle), -1 ));
    drain_input();
    assert(!umeshu_macdrv_window_id( main_window ));
    lifecycle = (struct umeshu_lifecycle_cmd_payload){UMESHU_LIFECYCLE_RESUME_FOREGROUND, 2};
    assert(send_packet( peer, UMESHU_MSG_LIFECYCLE_CMD, &lifecycle, sizeof(lifecycle), -1 ));
    drain_input();
    assert(umeshu_macdrv_window_id( main_window ) == 1);
    lifecycle = (struct umeshu_lifecycle_cmd_payload){UMESHU_LIFECYCLE_REQUEST_SHUTDOWN, 3};
    assert(send_packet( peer, UMESHU_MSG_LIFECYCLE_CMD, &lifecycle, sizeof(lifecycle), -1 ));
    drain_input();
    assert(closed == main_window);
    close( peer );
    deadline = now_ms() + 3000;
    while (!disconnected && now_ms() < deadline)
    {
        pthread_mutex_lock( &mutex );
        disconnected = control_fd == -1 && !attached && !buffer.bits;
        pthread_mutex_unlock( &mutex );
        if (!disconnected) usleep( 1000 );
    }
    assert(disconnected && !umeshu_macdrv_window_id( main_window ));
    driver->pThreadDetach();
    assert(list_empty( &windows ) && !primary && !gui.first && gui.pipe[0] == -1);
    printf( "macdrv %s: GDI, slot ownership, input, modal, handoff, lifecycle and disconnect passed\n", argv[2] );
    return 0;
}
