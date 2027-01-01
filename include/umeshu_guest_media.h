/* Private, in-process Wine Unix helper for Umeshu audio/media native bridges.
 *
 * Translates inner 32-bit WoW64 guest pointers exactly once at the Unix call
 * boundary using the authoritative layout from __wine_umeshu_guest_layout().
 * Real-time audio callbacks must never call functions in this header.
 */
#ifndef UMESHU_GUEST_MEDIA_H
#define UMESHU_GUEST_MEDIA_H

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef WINE_UNIX_LIB
#include "wine/umeshu_guest_private.h"
#else
#include "umeshu_guest.h"
#endif

#ifndef _WINDEF_
#ifndef __WINE_WINTERNL_H
#ifndef CDECL
#define CDECL
#endif
typedef uint32_t UINT;
typedef int32_t NTSTATUS;
typedef uint16_t WCHAR;
#endif
#endif

#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS              ((NTSTATUS)0x00000000)
#endif
#ifndef STATUS_UNSUCCESSFUL
#define STATUS_UNSUCCESSFUL         ((NTSTATUS)0xC0000001)
#endif
#ifndef STATUS_INFO_LENGTH_MISMATCH
#define STATUS_INFO_LENGTH_MISMATCH ((NTSTATUS)0xC0000004)
#endif
#ifndef STATUS_ACCESS_VIOLATION
#define STATUS_ACCESS_VIOLATION     ((NTSTATUS)0xC0000005)
#endif
#ifndef STATUS_INVALID_HANDLE
#define STATUS_INVALID_HANDLE       ((NTSTATUS)0xC0000008)
#endif
#ifndef STATUS_INVALID_PARAMETER
#define STATUS_INVALID_PARAMETER    ((NTSTATUS)0xC000000D)
#endif
#ifndef STATUS_NO_MEMORY
#define STATUS_NO_MEMORY            ((NTSTATUS)0xC0000017)
#endif
#ifndef STATUS_BUFFER_TOO_SMALL
#define STATUS_BUFFER_TOO_SMALL     ((NTSTATUS)0xC0000023)
#endif
#ifndef STATUS_REVISION_MISMATCH
#define STATUS_REVISION_MISMATCH    ((NTSTATUS)0xC0000059)
#endif
#ifndef STATUS_INTEGER_OVERFLOW
#define STATUS_INTEGER_OVERFLOW     ((NTSTATUS)0xC0000095)
#endif
#ifndef STATUS_DEVICE_NOT_READY
#define STATUS_DEVICE_NOT_READY     ((NTSTATUS)0xC00000A3)
#endif
#ifndef STATUS_NOT_SUPPORTED
#define STATUS_NOT_SUPPORTED        ((NTSTATUS)0xC00000BB)
#endif

#define UMESHU_GUEST_MEDIA_MAX_STR_BYTES  65536u
#define UMESHU_GUEST_MEDIA_MAX_WSTR_CHARS 32768u

typedef NTSTATUS (CDECL *umeshu_guest_layout_query_fn)(umeshu_guest_layout_v1 *out, UINT size, UINT version);

typedef struct umeshu_guest_media_owner
{
    uint64_t instance_id;
    uint64_t generation;
    uint32_t active;
} umeshu_guest_media_owner;

static inline NTSTATUS umeshu_guest_media_status_to_nt(enum umeshu_guest_status st)
{
    switch (st)
    {
    case UMESHU_GUEST_OK:           return STATUS_SUCCESS;
    case UMESHU_GUEST_BAD_ABI:      return STATUS_REVISION_MISMATCH;
    case UMESHU_GUEST_BAD_LAYOUT:   return STATUS_REVISION_MISMATCH;
    case UMESHU_GUEST_STALE:        return STATUS_INVALID_HANDLE;
    case UMESHU_GUEST_EMPTY:        return STATUS_INVALID_PARAMETER;
    case UMESHU_GUEST_OUT_OF_RANGE: return STATUS_ACCESS_VIOLATION;
    case UMESHU_GUEST_OVERFLOW:     return STATUS_INTEGER_OVERFLOW;
    default:                        return STATUS_UNSUCCESSFUL;
    }
}

static inline NTSTATUS umeshu_guest_media_resolve_layout(
    umeshu_guest_layout_query_fn query_fn, int want_wow64,
    const char *env_guest32, const char *env_shared,
    umeshu_guest_layout_v1 *out)
{
    umeshu_guest_layout_v1 layout;
    int env_window = 0, env_relocated = 0;
    NTSTATUS status;

    if (!out) return STATUS_INVALID_PARAMETER;

    if (env_guest32 && env_guest32[0])
    {
        if (!strcmp(env_guest32, "window"))
            env_window = 1;
        else if (strcmp(env_guest32, "identity"))
            return STATUS_INVALID_PARAMETER;
    }
    if (env_shared && env_shared[0])
    {
        if (!strcmp(env_shared, "relocated"))
            env_relocated = 1;
        else if (strcmp(env_shared, "fixed"))
            return STATUS_INVALID_PARAMETER;
    }

    if (query_fn)
    {
        memset(&layout, 0, sizeof(layout));
        status = query_fn(&layout, (UINT)sizeof(layout), UMESHU_GUEST_ABI_VERSION);
        if (status != STATUS_SUCCESS) return status;
        if (umeshu_guest_validate(&layout) != UMESHU_GUEST_OK)
            return STATUS_REVISION_MISMATCH;
        /* Native tables operate on host pointers even when a PE32 process
         * loads its native helper. Only WoW64 tables require a 32-bit layout. */
        if (want_wow64 && layout.guest_bits != 32u)
            return STATUS_REVISION_MISMATCH;
        if (want_wow64 && env_window && layout.guest32_mode != UMESHU_GUEST_WINDOW)
            return STATUS_NOT_SUPPORTED;
        if (env_relocated && layout.shared_data_mode != UMESHU_GUEST_RELOCATED)
            return STATUS_NOT_SUPPORTED;
        *out = layout;
        return STATUS_SUCCESS;
    }

    /* Missing layout provider is only permitted in confirmed legacy identity mode. */
    if (env_window || env_relocated)
        return STATUS_NOT_SUPPORTED;

    memset(out, 0, sizeof(*out));
    out->abi_version = UMESHU_GUEST_ABI_VERSION;
    out->struct_size = (uint32_t)sizeof(*out);
    out->instance_id = 1;
    out->generation = 1;
    out->base = 0;
    out->guest_end = want_wow64 ? UMESHU_GUEST_WINDOW_SIZE : UINT64_C(0x00007ffffffe0000);
    out->shared_data = UMESHU_GUEST_SHARED_ADDRESS;
    out->guest_bits = want_wow64 ? 32u : 64u;
    out->guest32_mode = UMESHU_GUEST_IDENTITY;
    out->shared_data_mode = UMESHU_GUEST_FIXED;
    out->host_page_size = 4096u;
    out->guest_page_size = 4096u;
    out->allocation_granularity = 65536u;
    return STATUS_SUCCESS;
}

static inline NTSTATUS umeshu_guest_media_get_layout(umeshu_guest_layout_v1 *out, int want_wow64)
{
#ifdef WINE_UNIX_LIB
    /* Wine validates environment policy once, before publishing the layout.
     * The native modules link ntdll.so and must never invent an identity
     * layout when that module is absent or its ABI is incompatible. */
    return umeshu_guest_media_resolve_layout(
        __wine_umeshu_guest_layout, want_wow64, NULL, NULL, out);
#else
    /* Standalone legacy hosts have no ntdll. Only identity is supported. */
    return umeshu_guest_media_resolve_layout(
        NULL, want_wow64, getenv("UMESHU_GUEST32_MODE"), getenv("UMESHU_SHARED_DATA_MODE"), out);
#endif
}

static inline int umeshu_guest_media_is_window32(const umeshu_guest_layout_v1 *layout)
{
    return layout && layout->guest_bits == 32u &&
           layout->guest32_mode == UMESHU_GUEST_WINDOW && layout->base != 0;
}

static inline void umeshu_guest_media_owner_bind(
    umeshu_guest_media_owner *owner, const umeshu_guest_layout_v1 *layout)
{
    if (!owner) return;
    if (!layout)
    {
        memset(owner, 0, sizeof(*owner));
        return;
    }
    owner->instance_id = layout->instance_id;
    owner->generation = layout->generation;
    owner->active = 1u;
}

static inline NTSTATUS umeshu_guest_media_owner_check(
    const umeshu_guest_media_owner *owner, const umeshu_guest_layout_v1 *live)
{
    enum umeshu_guest_status st;

    if (!owner || !owner->active) return STATUS_INVALID_HANDLE;
    st = umeshu_guest_check_instance(live, owner->instance_id, owner->generation);
    return umeshu_guest_media_status_to_nt(st);
}

/* Required non-NULL 32-bit guest pointer. Zero is rejected (never mapped to base). */
static inline enum umeshu_guest_status umeshu_guest_media_decode_required32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, uint64_t len, void **out)
{
    uint64_t host = 0;
    enum umeshu_guest_status st;

    if (!out) return UMESHU_GUEST_BAD_LAYOUT;
    *out = NULL;
    if (!guest)
    {
        st = umeshu_guest_validate(layout);
        if (st != UMESHU_GUEST_OK) return st;
        if (layout->guest_bits != 32u) return UMESHU_GUEST_BAD_LAYOUT;
        return UMESHU_GUEST_OUT_OF_RANGE;
    }
    st = umeshu_guest_decode_span32(layout, guest, len, &host);
    if (st != UMESHU_GUEST_OK) return st;
    *out = (void *)(uintptr_t)host;
    return UMESHU_GUEST_OK;
}

/* Optional 32-bit guest pointer: zero maps to NULL, nonzero requires [guest, guest + len). */
static inline enum umeshu_guest_status umeshu_guest_media_decode_optional32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, uint64_t len, void **out)
{
    uint64_t host = 0;
    enum umeshu_guest_status st;

    if (!out) return UMESHU_GUEST_BAD_LAYOUT;
    *out = NULL;
    st = umeshu_guest_decode_optional32(layout, guest, len, &host);
    if (st != UMESHU_GUEST_OK) return st;
    *out = (void *)(uintptr_t)host;
    return UMESHU_GUEST_OK;
}

/* Variable-length buffer: len == 0 yields NULL (still rejecting out-of-window nonzero guest). */
static inline enum umeshu_guest_status umeshu_guest_media_decode_buffer32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, uint64_t len,
    int allow_null_when_nonzero, void **out)
{
    uint64_t host = 0;
    enum umeshu_guest_status st;

    if (!out) return UMESHU_GUEST_BAD_LAYOUT;
    *out = NULL;
    if (!len)
    {
        if (!guest)
        {
            st = umeshu_guest_validate(layout);
            if (st != UMESHU_GUEST_OK) return st;
            if (layout->guest_bits != 32u) return UMESHU_GUEST_BAD_LAYOUT;
            return UMESHU_GUEST_OK;
        }
        /* Reject out-of-window nonzero pointers even when caller length is zero. */
        st = umeshu_guest_decode_span32(layout, guest, 1, &host);
        return st;
    }
    if (!guest)
    {
        if (!allow_null_when_nonzero)
        {
            st = umeshu_guest_validate(layout);
            if (st != UMESHU_GUEST_OK) return st;
            if (layout->guest_bits != 32u) return UMESHU_GUEST_BAD_LAYOUT;
            return UMESHU_GUEST_OUT_OF_RANGE;
        }
        return umeshu_guest_media_decode_optional32(layout, 0, len, out);
    }
    return umeshu_guest_media_decode_required32(layout, guest, len, out);
}

static inline enum umeshu_guest_status umeshu_guest_media_decode_array32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, uint64_t count,
    uint64_t elem_size, int optional, void **out)
{
    if (!out) return UMESHU_GUEST_BAD_LAYOUT;
    *out = NULL;
    if (!elem_size) return UMESHU_GUEST_EMPTY;
    if (count > UINT64_MAX / elem_size) return UMESHU_GUEST_OVERFLOW;
    if (!count)
        return umeshu_guest_media_decode_buffer32(layout, guest, 0, optional, out);
    if (optional)
        return umeshu_guest_media_decode_optional32(layout, guest, count * elem_size, out);
    return umeshu_guest_media_decode_required32(layout, guest, count * elem_size, out);
}

/* Bounded NUL-terminated ASCII/UTF-8 string inside the 32-bit guest window. */
static inline enum umeshu_guest_status umeshu_guest_media_decode_cstr32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, int optional,
    size_t max_bytes, const char **out)
{
    void *host = NULL;
    uint64_t avail;
    size_t scan_len;
    enum umeshu_guest_status st;

    if (!out) return UMESHU_GUEST_BAD_LAYOUT;
    *out = NULL;
    if (!guest)
    {
        if (!optional)
        {
            st = umeshu_guest_validate(layout);
            if (st != UMESHU_GUEST_OK) return st;
            if (layout->guest_bits != 32u) return UMESHU_GUEST_BAD_LAYOUT;
            return UMESHU_GUEST_OUT_OF_RANGE;
        }
        return umeshu_guest_media_decode_optional32(layout, 0, 1, &host);
    }
    if (!max_bytes) return UMESHU_GUEST_EMPTY;
    st = umeshu_guest_media_decode_required32(layout, guest, 1, &host);
    if (st != UMESHU_GUEST_OK) return st;
    avail = layout->guest_end - guest;
    scan_len = avail < (uint64_t)max_bytes ? (size_t)avail : max_bytes;
    if (!memchr(host, '\0', scan_len)) return UMESHU_GUEST_OUT_OF_RANGE;
    *out = (const char *)host;
    return UMESHU_GUEST_OK;
}

/* Bounded NUL-terminated UTF-16 WCHAR string inside the 32-bit guest window. */
static inline enum umeshu_guest_status umeshu_guest_media_decode_wstr32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, int optional,
    size_t max_chars, const WCHAR **out)
{
    void *host = NULL;
    const WCHAR *str;
    uint64_t avail_chars;
    size_t scan_chars, i;
    enum umeshu_guest_status st;

    if (!out) return UMESHU_GUEST_BAD_LAYOUT;
    *out = NULL;
    if (!guest)
    {
        if (!optional)
        {
            st = umeshu_guest_validate(layout);
            if (st != UMESHU_GUEST_OK) return st;
            if (layout->guest_bits != 32u) return UMESHU_GUEST_BAD_LAYOUT;
            return UMESHU_GUEST_OUT_OF_RANGE;
        }
        return umeshu_guest_media_decode_optional32(layout, 0, sizeof(WCHAR), &host);
    }
    if (!max_chars) return UMESHU_GUEST_EMPTY;
    st = umeshu_guest_media_decode_required32(layout, guest, sizeof(WCHAR), &host);
    if (st != UMESHU_GUEST_OK) return st;
    avail_chars = (layout->guest_end - guest) / sizeof(WCHAR);
    scan_chars = avail_chars < (uint64_t)max_chars ? (size_t)avail_chars : max_chars;
    str = (const WCHAR *)host;
    for (i = 0; i < scan_chars; ++i)
    {
        if (str[i] == 0)
        {
            *out = str;
            return UMESHU_GUEST_OK;
        }
    }
    return UMESHU_GUEST_OUT_OF_RANGE;
}

/* Encode a host span back to a 32-bit guest pointer. NULL encodes to 0.
 * A non-NULL host span must fit completely inside [base, base + guest_end) and
 * must not alias guest address 0. */
static inline enum umeshu_guest_status umeshu_guest_media_encode_span32(
    const umeshu_guest_layout_v1 *layout, const void *host_ptr, uint64_t len, uint32_t *guest_out)
{
    uint32_t encoded = 0;
    enum umeshu_guest_status st;

    if (!guest_out) return UMESHU_GUEST_BAD_LAYOUT;
    *guest_out = 0;
    if (!host_ptr)
    {
        st = umeshu_guest_validate(layout);
        if (st != UMESHU_GUEST_OK) return st;
        if (layout->guest_bits != 32u) return UMESHU_GUEST_BAD_LAYOUT;
        return UMESHU_GUEST_OK;
    }
    st = umeshu_guest_encode_span32(layout, (uint64_t)(uintptr_t)host_ptr, len, &encoded);
    if (st != UMESHU_GUEST_OK) return st;
    if (!encoded) return UMESHU_GUEST_OUT_OF_RANGE;
    *guest_out = encoded;
    return UMESHU_GUEST_OK;
}

/* Checked byte size for packed or strided raw video frames (Y / NV12 / I420 / YV12). */
static inline NTSTATUS umeshu_guest_media_video_span_bytes(
    uint32_t width, int32_t signed_height, uint32_t bytes_per_pixel,
    int is_nv12, int is_yuv420p, uint32_t plane_align, int32_t stride,
    uint32_t *required_bytes)
{
    uint64_t h, aligned_w, aligned_h, row_bytes, uv_row_bytes, uv_h;
    uint64_t y_stride, uv_stride, total, uv_bytes;

    if (!width || !signed_height || signed_height == INT32_MIN || !bytes_per_pixel ||
        !required_bytes || stride == INT32_MIN)
        return STATUS_INVALID_PARAMETER;
    if (plane_align > 65535u || (plane_align & (plane_align + 1u)))
        return STATUS_INVALID_PARAMETER;

    h = signed_height < 0 ? (uint64_t)(-(int64_t)signed_height) : (uint64_t)signed_height;
    aligned_w = ((uint64_t)width + plane_align) & ~(uint64_t)plane_align;
    aligned_h = ((uint64_t)h + plane_align) & ~(uint64_t)plane_align;
    if (is_nv12 || is_yuv420p)
        aligned_h = (aligned_h + 1u) & ~(uint64_t)1u;

    row_bytes = (uint64_t)width * bytes_per_pixel;
    uv_row_bytes = is_nv12 ? (((uint64_t)width + 1u) & ~(uint64_t)1u) :
                   is_yuv420p ? ((uint64_t)width + 1u) / 2u : 0u;
    uv_h = (aligned_h + 1u) / 2u;

    if (stride != 0)
    {
        uint64_t abs_stride = stride < 0 ? (uint64_t)(-(int64_t)stride) : (uint64_t)stride;
        uv_stride = is_nv12 ? abs_stride : is_yuv420p ? (abs_stride + 1u) / 2u : 0u;
        if (abs_stride < row_bytes || ((is_nv12 || is_yuv420p) && uv_stride < uv_row_bytes))
            return STATUS_INVALID_PARAMETER;
        y_stride = abs_stride;
    }
    else
    {
        y_stride = (aligned_w * bytes_per_pixel + 3u) & ~(uint64_t)3u;
        uv_stride = is_nv12 ? y_stride :
                    is_yuv420p ? (((aligned_w + 1u) / 2u + 3u) & ~(uint64_t)3u) : 0u;
    }

    if (y_stride > UINT32_MAX || aligned_h > UINT32_MAX || y_stride > UINT32_MAX / aligned_h)
        return STATUS_INTEGER_OVERFLOW;
    total = y_stride * aligned_h;

    if (is_nv12 || is_yuv420p)
    {
        uint64_t uv_planes = is_nv12 ? 1u : 2u;
        if (uv_stride > UINT32_MAX || uv_h > UINT32_MAX ||
            uv_stride > UINT32_MAX / uv_h)
            return STATUS_INTEGER_OVERFLOW;
        uv_bytes = uv_stride * uv_h;
        if (uv_bytes > UINT32_MAX / uv_planes || uv_bytes * uv_planes > UINT32_MAX - total)
            return STATUS_INTEGER_OVERFLOW;
        total += uv_bytes * uv_planes;
    }

    *required_bytes = (uint32_t)total;
    return STATUS_SUCCESS;
}

#ifdef WAVE_FORMAT_EXTENSIBLE
static inline enum umeshu_guest_status umeshu_guest_media_decode_waveformat32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, const WAVEFORMATEX **out)
{
    void *base_ptr = NULL;
    const WAVEFORMATEX *fmt;
    enum umeshu_guest_status st;

    if (!out) return UMESHU_GUEST_BAD_LAYOUT;
    *out = NULL;
    st = umeshu_guest_media_decode_required32(layout, guest, sizeof(WAVEFORMATEX), &base_ptr);
    if (st != UMESHU_GUEST_OK) return st;
    fmt = (const WAVEFORMATEX *)base_ptr;
    if (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE)
    {
        void *ext_ptr = NULL;
        st = umeshu_guest_media_decode_required32(layout, guest, sizeof(WAVEFORMATEXTENSIBLE), &ext_ptr);
        if (st != UMESHU_GUEST_OK) return st;
    }
    *out = fmt;
    return UMESHU_GUEST_OK;
}
#endif

#if defined(WINE_UNIX_LIB) && defined(MEM_COMMIT)
static inline NTSTATUS umeshu_guest_media_alloc_buffer(
    const umeshu_guest_layout_v1 *wow64_layout, ULONG_PTR identity_zero_bits,
    SIZE_T requested_bytes, void **out_buf)
{
    SIZE_T alloc_size = requested_bytes;
    void *buf = NULL;
    NTSTATUS status;

    if (!out_buf || !requested_bytes) return STATUS_INVALID_PARAMETER;
    *out_buf = NULL;

    if (!wow64_layout)
    {
        status = NtAllocateVirtualMemory(NtCurrentProcess(), &buf, 0, &alloc_size,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!status) *out_buf = buf;
        return status;
    }

    if (umeshu_guest_validate(wow64_layout) != UMESHU_GUEST_OK || wow64_layout->guest_bits != 32u)
        return STATUS_REVISION_MISMATCH;

    if (umeshu_guest_media_is_window32(wow64_layout))
    {
        MEM_ADDRESS_REQUIREMENTS req;
        MEM_EXTENDED_PARAMETER param;
        /* Address requirements are Windows bounds. map_view selects this
         * instance's window before returning the native buffer below. */
        const uint64_t low = wow64_layout->allocation_granularity;
        const uint64_t high_excl = wow64_layout->guest_end;

        if (high_excl <= low || requested_bytes > high_excl - low) return STATUS_NO_MEMORY;

        memset(&req, 0, sizeof(req));
        req.LowestStartingAddress = (void *)(uintptr_t)low;
        req.HighestEndingAddress = (void *)(uintptr_t)(high_excl - 1u);

        memset(&param, 0, sizeof(param));
        param.Type = MemExtendedParameterAddressRequirements;
        param.Pointer = &req;

        status = NtAllocateVirtualMemoryEx(NtCurrentProcess(), &buf, &alloc_size,
                                           MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE, &param, 1);
    }
    else
    {
        status = NtAllocateVirtualMemory(NtCurrentProcess(), &buf, identity_zero_bits, &alloc_size,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }

    if (status) return status;

    {
        uint32_t guest_addr = 0;
        if (umeshu_guest_media_encode_span32(wow64_layout, buf, requested_bytes, &guest_addr) != UMESHU_GUEST_OK)
        {
            SIZE_T free_size = 0;
            NtFreeVirtualMemory(NtCurrentProcess(), &buf, &free_size, MEM_RELEASE);
            return STATUS_NO_MEMORY;
        }
    }

    *out_buf = buf;
    return STATUS_SUCCESS;
}
#endif

#endif /* UMESHU_GUEST_MEDIA_H */
