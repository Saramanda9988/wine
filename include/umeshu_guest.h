/* Private, in-process ABI. Only the address-space owner publishes a layout.
 * Never copy it into diagnostics, shared memory, a PE32 object or a socket. */
#ifndef UMESHU_GUEST_H
#define UMESHU_GUEST_H

#include <stdint.h>

#define UMESHU_GUEST_ABI_VERSION 1u
#define UMESHU_GUEST_WINDOW_SIZE UINT64_C(0x100000000)
#define UMESHU_GUEST_SHARED_ADDRESS UINT64_C(0x7ffe0000)
/* In relocated x64 mode S begins a private 128 KiB reservation aligned to 64 KiB.
 * Only the initial host page is readable. The upper 64 KiB guard records
 * the original guest offset of an invalid access without revealing S. */
#define UMESHU_GUEST_SHARED_RESERVATION_SIZE UINT64_C(0x20000)
#define UMESHU_GUEST_FAULT_OFFSET UINT64_C(0x10000)
#define UMESHU_GUEST_IDENTITY 0u
#define UMESHU_GUEST_WINDOW 1u
#define UMESHU_GUEST_FIXED 0u
#define UMESHU_GUEST_RELOCATED 1u

typedef struct umeshu_guest_layout_v1
{
    uint32_t abi_version;
    uint32_t struct_size;
    uint64_t instance_id;       /* nonzero, scoped to this host process */
    uint64_t generation;        /* nonzero, changes before reuse */
    uint64_t base;              /* zero except in a 32-bit window */
    uint64_t guest_end;         /* exclusive address limit */
    uint64_t shared_data;       /* native read-only view S */
    uint32_t guest_bits;        /* 32 or 64 */
    uint32_t guest32_mode;      /* IDENTITY for 64-bit */
    uint32_t shared_data_mode;
    uint32_t host_page_size;
    uint32_t guest_page_size;   /* 4096 */
    uint32_t allocation_granularity; /* 65536 */
} umeshu_guest_layout_v1;

/* Optional native-only query for a 16 KiB host. Each byte describes one
 * 4 KiB guest page. The owner keeps the table mapped for the process lifetime.
 * Two inaccessible windows retain the fault offset and read/write intent,
 * including atomic instructions whose first host access is a read. */
#define UMESHU_GUEST_SUBPAGE_ABI 0x10001u
/* Optional 64-bit variant. protections points to one page-table pointer
 * per 4 GiB, each non-null table contains one byte per 4 KiB. fault_base
 * lies in a permanently inaccessible page of the private S reservation.
 * A faulting 8-byte load encodes the original address register and intent. */
#define UMESHU_GUEST_SUBPAGE64_ABI 0x10002u
/* Optional ARM64EC query. protections is a contiguous, process-lifetime
 * view of the same bytes, indexed by guest address >> 12. Unmapped pages
 * read as zero. The directory query and its fault encoding remain valid. */
#define UMESHU_GUEST_SUBPAGE64_FLAT_ABI 0x10003u
#define UMESHU_GUEST_SUBPAGE64_WRITE 256u
#define UMESHU_GUEST_SUBPAGE64_TAIL 512u
#define UMESHU_GUEST_V_READ      0x01u
#define UMESHU_GUEST_V_WRITE     0x02u
#define UMESHU_GUEST_V_EXEC      0x04u
#define UMESHU_GUEST_V_WRITECOPY 0x08u
#define UMESHU_GUEST_V_GUARD     0x10u
#define UMESHU_GUEST_V_COMMIT    0x20u

typedef struct umeshu_guest_subpages_v1
{
    uint32_t abi_version;
    uint32_t struct_size;
    uint64_t instance_id;
    uint64_t generation;
    uint64_t protections;
    uint64_t fault_base;
} umeshu_guest_subpages_v1;

enum umeshu_guest_status
{
    UMESHU_GUEST_OK = 0,
    UMESHU_GUEST_BAD_ABI = 1,
    UMESHU_GUEST_BAD_LAYOUT = 2,
    UMESHU_GUEST_STALE = 3,
    UMESHU_GUEST_EMPTY = 4,
    UMESHU_GUEST_OUT_OF_RANGE = 5,
    UMESHU_GUEST_OVERFLOW = 6
};

enum umeshu_guest_access
{
    UMESHU_GUEST_ORDINARY = 0,
    UMESHU_GUEST_SHARED_READ = 1,
    UMESHU_GUEST_CROSSING = 2,
    UMESHU_GUEST_WRITE_FAULT = 3
};

/* Requires a validated ABI prefix and page geometry. */
static inline uint64_t umeshu_guest_shared_span(const umeshu_guest_layout_v1 *layout)
{
    return layout->guest_bits == 64 && layout->shared_data_mode == UMESHU_GUEST_RELOCATED ?
        UMESHU_GUEST_SHARED_RESERVATION_SIZE : layout->host_page_size;
}

/* No fields are read past the version/size prefix on an ABI mismatch.
 * The caller pins the current layout and its mappings throughout each use. */
static inline enum umeshu_guest_status umeshu_guest_validate(const umeshu_guest_layout_v1 *layout)
{
    if (!layout || layout->abi_version != UMESHU_GUEST_ABI_VERSION ||
        layout->struct_size != sizeof(*layout))
        return UMESHU_GUEST_BAD_ABI;
    if (!layout->instance_id || !layout->generation ||
        layout->guest_page_size != 4096 || layout->allocation_granularity != 65536 ||
        layout->host_page_size < layout->guest_page_size ||
        layout->host_page_size > layout->allocation_granularity ||
        (layout->host_page_size & (layout->host_page_size - 1)) ||
        layout->guest_end < UMESHU_GUEST_SHARED_ADDRESS + layout->guest_page_size ||
        (layout->guest_end & (layout->guest_page_size - 1)) ||
        (layout->shared_data & (layout->host_page_size - 1)) ||
        (layout->shared_data_mode == UMESHU_GUEST_FIXED ?
            layout->shared_data != UMESHU_GUEST_SHARED_ADDRESS :
            layout->shared_data_mode != UMESHU_GUEST_RELOCATED ||
            layout->shared_data < UMESHU_GUEST_WINDOW_SIZE))
        return UMESHU_GUEST_BAD_LAYOUT;
    if (layout->guest_bits == 64 && layout->shared_data_mode == UMESHU_GUEST_RELOCATED &&
        (layout->shared_data & (layout->allocation_granularity - 1)))
        return UMESHU_GUEST_BAD_LAYOUT;
    if (layout->shared_data > UINT64_MAX - umeshu_guest_shared_span(layout))
        return UMESHU_GUEST_OVERFLOW;
    if (layout->guest_bits == 32)
    {
        if (layout->guest_end > UMESHU_GUEST_WINDOW_SIZE ||
            (layout->base & (UMESHU_GUEST_WINDOW_SIZE - 1)) ||
            layout->guest32_mode != (layout->base ? UMESHU_GUEST_WINDOW : UMESHU_GUEST_IDENTITY))
            return UMESHU_GUEST_BAD_LAYOUT;
        if (layout->base > UINT64_MAX - UMESHU_GUEST_WINDOW_SIZE)
            return UMESHU_GUEST_OVERFLOW;
        if (layout->shared_data >= layout->base &&
            layout->shared_data - layout->base < UMESHU_GUEST_WINDOW_SIZE &&
            layout->shared_data - layout->base != UMESHU_GUEST_SHARED_ADDRESS)
            return UMESHU_GUEST_BAD_LAYOUT;
    }
    else if (layout->guest_bits != 64 || layout->guest32_mode != UMESHU_GUEST_IDENTITY ||
             layout->base || layout->guest_end <= UMESHU_GUEST_WINDOW_SIZE)
        return UMESHU_GUEST_BAD_LAYOUT;
    return UMESHU_GUEST_OK;
}

/* Use the live owner, never the snapshot captured by an asynchronous caller. */
static inline enum umeshu_guest_status umeshu_guest_check_instance(
    const umeshu_guest_layout_v1 *layout, uint64_t instance_id, uint64_t generation)
{
    enum umeshu_guest_status status = umeshu_guest_validate(layout);
    if (status != UMESHU_GUEST_OK) return status;
    return layout->instance_id == instance_id && layout->generation == generation ?
        UMESHU_GUEST_OK : UMESHU_GUEST_STALE;
}

/* Raw address arithmetic. Zero is an address, not an optional pointer.
 * Validation of the entire reservation guarantees that base + guest + len fits.
 * The owner still checks committed pages, permissions and object lifetime. */
static inline enum umeshu_guest_status umeshu_guest_decode_span32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, uint64_t len, uint64_t *host)
{
    enum umeshu_guest_status status = umeshu_guest_validate(layout);
    if (status != UMESHU_GUEST_OK) return status;
    if (!host || layout->guest_bits != 32) return UMESHU_GUEST_BAD_LAYOUT;
    if (!len) return UMESHU_GUEST_EMPTY;
    if (guest >= layout->guest_end || len > layout->guest_end - guest)
        return UMESHU_GUEST_OUT_OF_RANGE;
    *host = layout->base + guest;
    return UMESHU_GUEST_OK;
}

static inline enum umeshu_guest_status umeshu_guest_encode_span32(
    const umeshu_guest_layout_v1 *layout, uint64_t host, uint64_t len, uint32_t *guest)
{
    uint64_t offset;
    enum umeshu_guest_status status = umeshu_guest_validate(layout);
    if (status != UMESHU_GUEST_OK) return status;
    if (!guest || layout->guest_bits != 32) return UMESHU_GUEST_BAD_LAYOUT;
    if (!len) return UMESHU_GUEST_EMPTY;
    if (host < layout->base) return UMESHU_GUEST_OUT_OF_RANGE;
    offset = host - layout->base;
    if (offset >= layout->guest_end || len > layout->guest_end - offset)
        return UMESHU_GUEST_OUT_OF_RANGE;
    *guest = (uint32_t)offset;
    return UMESHU_GUEST_OK;
}

/* Only for API parameters for which NULL means "absent". */
static inline enum umeshu_guest_status umeshu_guest_decode_optional32(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, uint64_t len, uint64_t *host)
{
    enum umeshu_guest_status status;
    if (guest) return umeshu_guest_decode_span32(layout, guest, len, host);
    status = umeshu_guest_validate(layout);
    if (status != UMESHU_GUEST_OK) return status;
    if (!host || layout->guest_bits != 32) return UMESHU_GUEST_BAD_LAYOUT;
    *host = 0;
    return UMESHU_GUEST_OK;
}

/* A bound may equal guest_end. Interpret ZeroBits and other sentinels first. */
static inline enum umeshu_guest_status umeshu_guest_translate_limit32(
    const umeshu_guest_layout_v1 *layout, uint64_t limit, uint64_t *host)
{
    enum umeshu_guest_status status = umeshu_guest_validate(layout);
    if (status != UMESHU_GUEST_OK) return status;
    if (!host || layout->guest_bits != 32) return UMESHU_GUEST_BAD_LAYOUT;
    if (limit > layout->guest_end) return UMESHU_GUEST_OUT_OF_RANGE;
    *host = layout->base + limit;
    return UMESHU_GUEST_OK;
}

/* 64-bit guests only. Crossing instructions require per-instruction handling.
 * A fault or crossing never produces a usable host address. */
static inline enum umeshu_guest_status umeshu_guest_classify_shared_access(
    const umeshu_guest_layout_v1 *layout, uint64_t guest, uint64_t len, int write_access,
    enum umeshu_guest_access *access, uint64_t *host)
{
    uint64_t end;
    enum umeshu_guest_status status = umeshu_guest_validate(layout);
    if (status != UMESHU_GUEST_OK) return status;
    if (!access || !host || layout->guest_bits != 64) return UMESHU_GUEST_BAD_LAYOUT;
    if (!len) return UMESHU_GUEST_EMPTY;
    if (guest >= layout->guest_end || len > layout->guest_end - guest)
        return UMESHU_GUEST_OUT_OF_RANGE;
    end = UMESHU_GUEST_SHARED_ADDRESS + layout->guest_page_size;
    if (guest >= end || guest + len <= UMESHU_GUEST_SHARED_ADDRESS)
    {
        /* Hide both the private alias and unused host-page padding. */
        if (guest < layout->shared_data + umeshu_guest_shared_span(layout) &&
            guest + len > layout->shared_data)
            return UMESHU_GUEST_OUT_OF_RANGE;
        *access = UMESHU_GUEST_ORDINARY;
        *host = guest;
    }
    else if (guest < UMESHU_GUEST_SHARED_ADDRESS || guest + len > end)
    {
        *access = UMESHU_GUEST_CROSSING;
        *host = 0;
    }
    else if (write_access)
    {
        *access = UMESHU_GUEST_WRITE_FAULT;
        *host = 0;
    }
    else
    {
        *access = UMESHU_GUEST_SHARED_READ;
        *host = layout->shared_data + (guest - UMESHU_GUEST_SHARED_ADDRESS);
    }
    return UMESHU_GUEST_OK;
}

#endif /* UMESHU_GUEST_H */
