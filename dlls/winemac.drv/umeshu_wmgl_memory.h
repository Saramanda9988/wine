/* WineMetalGL buffer storage for translated Windows processes.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef MACDRV_UMESHU_WMGL_MEMORY_H
#define MACDRV_UMESHU_WMGL_MEMORY_H

#include "wine/umeshu_gl_memory.h"

static inline BOOL umeshu_wmgl_layout( umeshu_guest_layout_v1 *layout )
{
    return !__wine_umeshu_guest_layout( layout, sizeof(*layout), UMESHU_GUEST_ABI_VERSION ) &&
           !umeshu_guest_validate( layout );
}

static inline BOOL umeshu_wmgl_has_guest(void)
{
    umeshu_guest_layout_v1 layout;
    return umeshu_wmgl_layout( &layout );
}

/* Metal wraps these guest pages without copying. Allocate from the upper
 * end of the process range, away from the usual Windows heap allocations. */
static inline void *umeshu_wmgl_alloc( size_t size )
{
    umeshu_guest_layout_v1 layout;
    SIZE_T length = size;
    void *ptr = NULL;

    if (!size || !umeshu_wmgl_layout( &layout )) return NULL;
    if (layout.guest_bits == 32)
    {
        if (umeshu_gl_alloc_guest_span( &layout, &ptr, &length, MEM_TOP_DOWN )) return NULL;
    }
    /* On ARM64EC, FEX checks guest page permissions too. The system's
     * own Metal allocations have no entry in Wine's virtual memory map. */
    else if (NtAllocateVirtualMemory( GetCurrentProcess(), &ptr, 0, &length,
                                      MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE )) return NULL;
    return ptr;
}

/* The core queues GPU completion releases for the next application-thread
 * allocation. Only free an entire reservation owned by this process. */
static inline void umeshu_wmgl_free( void *ptr, size_t size )
{
    umeshu_guest_layout_v1 layout;
    uint32_t guest;
    SIZE_T length = 0;

    if (!ptr || !size || !umeshu_wmgl_layout( &layout )) return;
    if (layout.guest_bits == 32 &&
        umeshu_guest_encode_span32( &layout, (uintptr_t)ptr, size, &guest ) != UMESHU_GUEST_OK) return;
    NtFreeVirtualMemory( GetCurrentProcess(), &ptr, &length, MEM_RELEASE );
}
#endif
