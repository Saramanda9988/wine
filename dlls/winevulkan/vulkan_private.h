/* Wine Vulkan ICD private data structures
 *
 * Copyright 2017 Roderick Colenbrander
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#ifndef __WINE_VULKAN_PRIVATE_H
#define __WINE_VULKAN_PRIVATE_H

#include <pthread.h>

#include "vulkan_loader.h"
#include "vulkan_thunks.h"

#include "wine/rbtree.h"
#ifdef _WIN64
#include "wine/umeshu_guest_private.h"
#endif

extern const struct vulkan_funcs *vk_funcs;

struct wine_instance
{
    struct vulkan_instance obj;

    struct list utils_messengers;
    struct list report_callbacks;

    struct rb_tree objects;
    pthread_rwlock_t objects_lock;
};

struct wine_cmd_pool
{
    VULKAN_OBJECT_HEADER( VkCommandPool, command_pool );
};

#ifdef _WIN64
extern NTSTATUS wine_vk_guest_get_layout(umeshu_guest_layout_v1 *out);
extern BOOL wine_vk_guest_is_window(void);
extern void *wine_vk_guest_decode_ptr(uint32_t guest);
extern uint32_t wine_vk_guest_encode_ptr(const void *host, uint64_t len);
extern NTSTATUS wine_vk_guest_decode_optional(const umeshu_guest_layout_v1 *layout, uint32_t guest, uint64_t len, void **out);
extern NTSTATUS wine_vk_guest_decode_required(const umeshu_guest_layout_v1 *layout, uint32_t guest, uint64_t len, void **out);
extern NTSTATUS wine_vk_guest_decode_cstring(const umeshu_guest_layout_v1 *layout, uint32_t guest, const char **out);
extern NTSTATUS wine_vk_guest_encode_span(const umeshu_guest_layout_v1 *layout, const void *host, uint64_t len, uint32_t *out);
extern struct vk_command_pool *wine_vk_command_pool_from_handle(VkCommandPool handle);
extern NTSTATUS wine_vk_guest_call_perf(void (*fn)(void *), void *args, BOOL scalar, const char *name);
extern NTSTATUS wine_vk_guest_call_unadapted(unixlib_entry_t fn, void *args, const char *name);
extern NTSTATUS wine_vk_guest_call_adapted(unixlib_entry_t fn, void *args,
                                           uint32_t req_mask, uint32_t pnext_mask,
                                           const uint8_t *ptr_offsets, unsigned int ptr_count);
extern NTSTATUS wine_vk_guest_call_cmdpool(unixlib_entry_t fn, void *args,
                                           unsigned int cmdpool_offset,
                                           uint32_t req_mask, uint32_t pnext_mask,
                                           const uint8_t *ptr_offsets, unsigned int ptr_count);
extern NTSTATUS wine_vk_guest_call_map_memory(unixlib_entry_t fn, void *args);
extern NTSTATUS wine_vk_guest_call_map_memory2(unixlib_entry_t fn, void *args, BOOL is_khr);
extern NTSTATUS wine_vk_guest_set_error(NTSTATUS err);

static inline void *wine_vk_raw_ulong_to_ptr(uint32_t raw)
{
    return (void *)(uintptr_t)raw;
}

static inline uint32_t wine_vk_raw_ptr_to_ulong(const void *raw)
{
    return (uint32_t)(uintptr_t)raw;
}
#endif

static inline struct wine_cmd_pool *wine_cmd_pool_from_handle(VkCommandPool handle)
{
#ifdef _WIN64
    struct vk_command_pool *pool = wine_vk_command_pool_from_handle(handle);
#else
    struct vk_command_pool *pool = command_pool_from_handle(handle);
#endif
    if (!pool) return NULL;
    return (struct wine_cmd_pool *)(UINT_PTR)pool->obj.unix_handle;
}

BOOL wine_vk_is_type_wrapped(VkObjectType type);

NTSTATUS init_vulkan(void *args);
NTSTATUS wow64_init_vulkan(void *args);

NTSTATUS vk_is_available_instance_function(void *arg);
NTSTATUS vk_is_available_device_function(void *arg);
NTSTATUS vk_is_available_instance_function32(void *arg);
NTSTATUS vk_is_available_device_function32(void *arg);

struct conversion_context
{
    char buffer[2048];
    uint32_t used;
    struct list alloc_entries;
};

static inline void init_conversion_context(struct conversion_context *pool)
{
    pool->used = 0;
    list_init(&pool->alloc_entries);
}

static inline void free_conversion_context(struct conversion_context *pool)
{
    struct list *entry, *next;
    LIST_FOR_EACH_SAFE(entry, next, &pool->alloc_entries)
        free(entry);
}

static inline void *conversion_context_alloc(struct conversion_context *pool, size_t size)
{
    if (pool->used + size <= sizeof(pool->buffer))
    {
        void *ret = pool->buffer + pool->used;
        pool->used += (size + sizeof(UINT64) - 1) & ~(sizeof(UINT64) - 1);
        return ret;
    }
    else
    {
        struct list *entry;
        if (!(entry = malloc(sizeof(*entry) + size)))
            return NULL;
        list_add_tail(&pool->alloc_entries, entry);
        return entry + 1;
    }
}

struct wine_deferred_operation
{
    VULKAN_OBJECT_HEADER( VkDeferredOperationKHR, deferred_operation );
    struct conversion_context ctx; /* to keep params alive. */
};

static inline struct wine_deferred_operation *wine_deferred_operation_from_handle(
        VkDeferredOperationKHR handle)
{
    return (struct wine_deferred_operation *)(uintptr_t)handle;
}

typedef UINT32 PTR32;

typedef struct
{
    VkStructureType sType;
    PTR32 pNext;
} VkBaseInStructure32;

typedef struct
{
    VkStructureType sType;
    PTR32 pNext;
} VkBaseOutStructure32;

static inline void *find_next_struct32(void *s, VkStructureType t)
{
    VkBaseOutStructure32 *header;

#ifdef _WIN64
    for (header = s; header; header = wine_vk_guest_decode_ptr(header->pNext))
#else
    for (header = s; header; header = UlongToPtr(header->pNext))
#endif
    {
        if (header->sType == t)
            return header;
    }

    return NULL;
}

static inline void *find_next_struct(const void *s, VkStructureType t)
{
    VkBaseOutStructure *header;

    for (header = (VkBaseOutStructure *)s; header; header = header->pNext)
    {
        if (header->sType == t)
            return header;
    }

    return NULL;
}

#endif /* __WINE_VULKAN_PRIVATE_H */
