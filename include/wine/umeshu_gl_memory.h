/* Addressable OpenGL storage shared by opengl32 and native Wine drivers.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef WINE_UMESHU_GL_MEMORY_H
#define WINE_UMESHU_GL_MEMORY_H

#include "wine/umeshu_guest_private.h"

/* Bounds use Windows coordinates. ntdll selects the native address in
 * this process's window. Keep that full address until a PE32 return. */
static inline NTSTATUS umeshu_gl_alloc_guest_span( const umeshu_guest_layout_v1 *layout,
                                                    void **memory, SIZE_T *size, ULONG flags )
{
    MEM_ADDRESS_REQUIREMENTS req = {0};
    MEM_EXTENDED_PARAMETER ext = {0};
    SIZE_T length = *size;
    uint32_t guest;
    void *ptr = NULL;
    NTSTATUS status;

    if (!length || length > layout->guest_end) return STATUS_NO_MEMORY;
    req.LowestStartingAddress = (void *)(uintptr_t)layout->allocation_granularity;
    req.HighestEndingAddress = (void *)(uintptr_t)(layout->guest_end - 1);
    ext.Type = MemExtendedParameterAddressRequirements;
    ext.Pointer = &req;
    status = NtAllocateVirtualMemoryEx( GetCurrentProcess(), &ptr, &length,
                                        MEM_RESERVE | MEM_COMMIT | flags, PAGE_READWRITE, &ext, 1 );
    if (status) return status;

    if (umeshu_guest_encode_span32( layout, (uintptr_t)ptr, length, &guest ) != UMESHU_GUEST_OK)
    {
        SIZE_T free_size = 0;
        NtFreeVirtualMemory( GetCurrentProcess(), &ptr, &free_size, MEM_RELEASE );
        return STATUS_NO_MEMORY;
    }
    *memory = ptr;
    *size = length;
    return STATUS_SUCCESS;
}
#endif
