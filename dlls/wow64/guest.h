/* Shared by the two native WoW64 service tables. */
#ifndef WINE_WOW64_GUEST_H
#define WINE_WOW64_GUEST_H

#include "wine/umeshu_guest_private.h"

/* A snapshot of the one layout published by ntdll for this Wine process.
 * Only the development PE build has a non-identity hot path. */
extern umeshu_guest_layout_v1 wow64_layout;

static inline BOOL guest_window_active(void)
{
#if defined(__aarch64__) && defined(UMESHU_GUEST_EXPERIMENTAL) && UMESHU_GUEST_EXPERIMENTAL
    return wow64_layout.base != 0;
#else
    return FALSE;
#endif
}

static inline void *guest_buffer( ULONG ptr, SIZE_T size )
{
    uint64_t host;

    if (!guest_window_active()) return ULongToPtr( ptr );
    if (umeshu_guest_decode_optional32( &wow64_layout, ptr, size ? size : 1, &host ))
        RtlRaiseStatus( STATUS_ACCESS_VIOLATION );
    return (void *)(ULONG_PTR)host;
}

static inline void *guest_ptr( ULONG ptr )
{
    return guest_buffer( ptr, 1 );
}

static inline ULONG guest_addr( const void *ptr )
{
    uint32_t guest;

    if (!ptr || !guest_window_active()) return PtrToUlong( ptr );
    if (umeshu_guest_encode_span32( &wow64_layout, (ULONG_PTR)ptr, 1, &guest ))
        RtlRaiseStatus( STATUS_ACCESS_VIOLATION );
    return guest;
}

/* Only the target process may apply its displacement. */
static inline void *target_ptr( HANDLE process, ULONG guest )
{
    if (!guest_window_active() || !RtlIsCurrentProcess( process )) return ULongToPtr( guest );
    return guest_ptr( guest );
}

static inline ULONG target_addr( HANDLE process, const void *ptr )
{
    if (!guest_window_active()) return PtrToUlong( ptr );
    if (RtlIsCurrentProcess( process )) return guest_addr( ptr );
    if ((ULONG_PTR)ptr > MAXDWORD) RtlRaiseStatus( STATUS_INTEGER_OVERFLOW );
    return PtrToUlong( ptr );
}

static inline ULONG get_ulong( UINT **args ) { return *(*args)++; }
static inline HANDLE get_handle( UINT **args ) { return LongToHandle( *(*args)++ ); }
static inline void *get_ptr( UINT **args ) { return guest_ptr( *(*args)++ ); }

/* Read a pointer and the following byte count as a single operand pair. */
static inline void *get_buffer( UINT **args, ULONG *size )
{
    ULONG guest = get_ulong( args );
    *size = get_ulong( args );
    return guest_buffer( guest, *size );
}

static inline void **addr_32to64( void **addr, ULONG *addr32 )
{
    if (!addr32) return NULL;
    *addr = guest_ptr( *addr32 );
    return addr;
}

static inline void put_addr( ULONG *addr32, void *addr )
{
    if (addr32) *addr32 = guest_addr( addr );
}

#endif
