/*
 * Umeshu cross-process wire protocol between game process (wineandroid.drv,
 * umeshu_vk_loader, wineaaudio.drv) and host Android process (umeshu-host).
 *
 * Must stay strictly synchronized with crates/umeshu-protocol/src/lib.rs.
 * Any incompatible wire layout change MUST increment UMESHU_PROTOCOL_VERSION.
 */

#ifndef UMESHU_PROTOCOL_H
#define UMESHU_PROTOCOL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UMESHU_PROTOCOL_MAGIC        0x48534D55u /* "UMSH" */
#define UMESHU_PROTOCOL_VERSION      2u
#define UMESHU_MAX_DIRTY_RECTS       16u
#define UMESHU_MAX_SWAPCHAIN_SLOTS   8u

enum umeshu_message_kind {
    UMESHU_MSG_HANDSHAKE         = 1,
    UMESHU_MSG_HANDSHAKE_ACK     = 2,
    UMESHU_MSG_BUFFER_REGISTER   = 3,
    UMESHU_MSG_FRAME_PRESENT     = 4,
    UMESHU_MSG_WINDOW_GEOMETRY   = 5,
    UMESHU_MSG_INPUT_EVENT       = 6,
    UMESHU_MSG_INPUT_ACTIVITY    = 7,
    UMESHU_MSG_LIFECYCLE_CMD     = 8,
    UMESHU_MSG_PERF_REPORT       = 9,
    UMESHU_MSG_SURFACE_DELIVERED = 10,
    UMESHU_MSG_SURFACE_RELEASE   = 11,
    UMESHU_MSG_SURFACE_ACK       = 12,
    UMESHU_MSG_PRODUCER_SWITCH   = 13,
};

enum umeshu_client_role {
    UMESHU_ROLE_WINEANDROID_DRV   = 1,
    UMESHU_ROLE_VULKAN_WSI        = 2,
    UMESHU_ROLE_WINEAAUDIO_DRV    = 3,
    UMESHU_ROLE_EXTERNAL_RENDERER = 4,
    UMESHU_ROLE_EXEC_PROBE        = 5,
};

enum umeshu_surface_backend {
    UMESHU_BACKEND_GDI_SURFACE      = 1,
    UMESHU_BACKEND_VULKAN_SWAPCHAIN = 2,
};

enum umeshu_surface_delivery_mode {
    UMESHU_DELIVERY_BINDER_APARCEL      = 1,
    UMESHU_DELIVERY_BINDER_JAVA_SURFACE = 2,
    UMESHU_DELIVERY_SHARED_AHB_FALLBACK = 3,
};

enum umeshu_surface_release_reason {
    UMESHU_RELEASE_DESTROYED       = 1,
    UMESHU_RELEASE_RECREATED       = 2,
    UMESHU_RELEASE_PRODUCER_SWITCH = 3,
    UMESHU_RELEASE_BACKGROUND      = 4,
    UMESHU_RELEASE_SHUTDOWN        = 5,
};

enum umeshu_surface_ack_state {
    UMESHU_SURFACE_ACK_ATTACHED        = 1,
    UMESHU_SURFACE_ACK_RELEASED        = 2,
    UMESHU_SURFACE_ACK_FAILED          = 3,
    UMESHU_SURFACE_ACK_FRAME_PRESENTED = 4,
};

#define UMESHU_SURFACE_FLAG_USE_TURNIP (1u << 0)

enum umeshu_window_state {
    UMESHU_WINDOW_VISIBLE_PRIMARY = 1,
    UMESHU_WINDOW_RESIZED         = 2,
    UMESHU_WINDOW_DESTROYED       = 3,
    UMESHU_WINDOW_VISIBLE_POPUP   = 4,
};

/* Backward-compatible v2 flag bits carried in umeshu_window_geometry_payload.reserved. */
#define UMESHU_WINDOW_FLAG_POPUP              (1u << 0)
#define UMESHU_WINDOW_FLAG_MODAL              (1u << 1)
#define UMESHU_WINDOW_FLAG_DISABLED           (1u << 2)
#define UMESHU_WINDOW_FLAG_SWAPCHAIN_INACTIVE (1u << 3)

enum umeshu_mouse_button {
    UMESHU_MOUSE_LEFT   = 1,
    UMESHU_MOUSE_RIGHT  = 2,
    UMESHU_MOUSE_MIDDLE = 3,
};

enum umeshu_input_event_kind {
    UMESHU_INPUT_POINTER_MOVE = 1,
    UMESHU_INPUT_MOUSE_DOWN   = 2,
    UMESHU_INPUT_MOUSE_UP     = 3,
    UMESHU_INPUT_MOUSE_WHEEL  = 4,
    UMESHU_INPUT_KEY_DOWN     = 5,
    UMESHU_INPUT_KEY_UP       = 6,
    /* Unicode scalar value in `code` (U+0001..=U+10FFFF, excluding surrogates). */
    UMESHU_INPUT_UNICODE_CHAR = 7,
};

enum umeshu_lifecycle_command {
    UMESHU_LIFECYCLE_RESUME_FOREGROUND  = 1,
    UMESHU_LIFECYCLE_PREPARE_BACKGROUND = 2,
    UMESHU_LIFECYCLE_REQUEST_SHUTDOWN   = 3,
};

#define UMESHU_FEATURE_BUSY_WAIT_THROTTLE (1u << 0)
#define UMESHU_FEATURE_PRESENT_PACER      (1u << 1)

/* Optional macOS frame release, active only if the client sets the role bit
 * AND the host grants the feature in HandshakeAck. Only participating hosts
 * mask the role bit before role dispatch. Other v2 sessions keep digest semantics.
 * Each FramePresent uses frame_digest as a serial. After reading, the host
 * returns SurfaceAck(FRAME_PRESENTED) with matching window_id, surface_generation
 * = generation and frame_number = frame_digest. status_code is zero on success
 * and nonzero on failure. */
#define UMESHU_ROLE_FLAG_FRAME_RELEASE    0x80000000u
#define UMESHU_FEATURE_FRAME_RELEASE      (1u << 2)

struct umeshu_packet_header {
    uint32_t magic;
    uint32_t version;
    uint16_t kind;
    uint16_t attached_fds;
    uint32_t payload_len;
};

struct umeshu_handshake_payload {
    uint32_t pid;
    uint32_t client_role;
};

struct umeshu_handshake_ack_payload {
    uint32_t display_width;
    uint32_t display_height;
    uint32_t max_refresh_mhz;
    uint32_t feature_flags;
};

struct umeshu_dirty_rect {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
};

struct umeshu_buffer_register_payload {
    uint64_t window_id;
    uint32_t slot_index;
    uint32_t generation;
    uint32_t width;
    uint32_t height;
    uint32_t stride_pixels;
    uint32_t ahb_format;
};

struct umeshu_frame_present_payload {
    uint64_t window_id;
    uint64_t frame_digest;
    uint32_t slot_index;
    uint32_t generation;
    uint32_t width;
    uint32_t height;
    uint32_t backend;
    uint32_t dirty_count;
    struct umeshu_dirty_rect dirty_rects[UMESHU_MAX_DIRTY_RECTS];
};

struct umeshu_window_geometry_payload {
    uint64_t window_id;
    int32_t  client_x;
    int32_t  client_y;
    uint32_t width;
    uint32_t height;
    uint32_t state;
    uint32_t reserved;
};

struct umeshu_input_event_payload {
    uint64_t window_id;
    int32_t  x;
    int32_t  y;
    uint32_t code;
    int32_t  value;
    uint8_t  kind;
    uint8_t  reserved[7];
};

struct umeshu_input_activity_payload {
    uint32_t active;
    uint32_t sequence;
};

struct umeshu_lifecycle_cmd_payload {
    uint32_t command;
    uint32_t epoch;
};

struct umeshu_perf_report_payload {
    uint64_t frame_work_ns;
    uint64_t target_duration_ns;
    uint32_t throttled_spins;
    uint32_t deduplicated_frames;
};

struct umeshu_surface_delivered_payload {
    uint64_t window_id;
    uint32_t surface_generation;
    uint32_t width;
    uint32_t height;
    uint32_t producer;
    uint32_t delivery_mode;
    uint32_t flags;
};

struct umeshu_surface_release_payload {
    uint64_t window_id;
    uint32_t surface_generation;
    uint32_t reason;
};

struct umeshu_surface_ack_payload {
    uint64_t window_id;
    uint64_t frame_number;
    uint32_t surface_generation;
    uint32_t state;
    uint32_t producer;
    uint32_t renderer_pid;
    int32_t  active_tile;
    int32_t  status_code;
};

struct umeshu_producer_switch_payload {
    uint64_t window_id;
    uint32_t surface_generation;
    uint32_t target_producer;
    uint32_t flags;
    uint32_t reserved;
};

#ifdef __cplusplus
}
#endif

#endif /* UMESHU_PROTOCOL_H */
