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

static BOOL umeshu_bridge_present_native_window( const RECT *dirty );

#include "umeshu_bridge.h"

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
        w->gpu_active = TRUE;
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
