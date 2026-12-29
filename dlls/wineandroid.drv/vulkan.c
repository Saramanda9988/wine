/*
 * Android Vulkan driver implementation
 *
 * Copyright 2026 Umeshu Contributors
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

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <stdlib.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "android.h"
#include "wine/debug.h"
#include "wine/vulkan.h"
#include "wine/vulkan_driver.h"

WINE_DEFAULT_DEBUG_CHANNEL(vulkan);

static struct android_client_surface *impl_from_client_surface( struct client_surface *client )
{
    return CONTAINING_RECORD( client, struct android_client_surface, client );
}

static void android_client_surface_destroy( struct client_surface *client )
{
    struct android_client_surface *surface = impl_from_client_surface( client );
    ANativeWindow *window = __atomic_exchange_n( &surface->window, NULL, __ATOMIC_SEQ_CST );

    TRACE( "%s window %p\n", debugstr_client_surface( client ), window );

    if (window)
    {
        if (!__atomic_load_n( &surface->detached, __ATOMIC_ACQUIRE ))
            umeshu_bridge_detach_vulkan_window( window );
        window->common.decRef( &window->common );
    }
}

/* win32u publishes the client before or after the native surface is created
 * and may reuse an unused client_surface for the same HWND. Pair stores/loads
 * so bind and detach observe each other, and release any previous window on reuse. */
void android_bind_client_surface( struct android_client_surface *surface, ANativeWindow *window )
{
    ANativeWindow *prev;

    if (surface->client.hwnd)
        __atomic_store_n( &surface->detached, FALSE, __ATOMIC_SEQ_CST );
    prev = __atomic_exchange_n( &surface->window, window, __ATOMIC_SEQ_CST );
    if (prev && prev != window)
    {
        umeshu_bridge_detach_vulkan_window( prev );
        prev->common.decRef( &prev->common );
    }
    if (window && __atomic_load_n( &surface->detached, __ATOMIC_SEQ_CST ))
        umeshu_bridge_detach_vulkan_window( window );
}

static void android_client_surface_detach( struct client_surface *client )
{
    struct android_client_surface *surface = impl_from_client_surface( client );
    ANativeWindow *window;

    __atomic_store_n( &surface->detached, TRUE, __ATOMIC_SEQ_CST );
    if ((window = __atomic_load_n( &surface->window, __ATOMIC_SEQ_CST )))
        umeshu_bridge_detach_vulkan_window( window );
}

static void android_client_surface_update( struct client_surface *client )
{
    struct android_client_surface *surface = impl_from_client_surface( client );
    ANativeWindow *window = __atomic_load_n( &surface->window, __ATOMIC_ACQUIRE );

    if (window) umeshu_bridge_update_vulkan_window( window, client->hwnd );
}

static void android_client_surface_present( struct client_surface *client, HDC hdc )
{
    /* Presentation is driven by ANativeWindow::queueBuffer for both Vulkan and EGL. */
}

const struct client_surface_funcs android_client_surface_funcs =
{
    .size = sizeof(struct android_client_surface),
    .destroy = android_client_surface_destroy,
    .detach = android_client_surface_detach,
    .update = android_client_surface_update,
    .present = android_client_surface_present,
};

struct client_surface *ANDROID_CreateClientSurface( HWND hwnd, int pixel_format, BOOL raw )
{
    return client_surface_create( &android_client_surface_funcs, hwnd, pixel_format, raw );
}

static VkResult android_vulkan_surface_create( struct client_surface *client, const struct vulkan_instance *instance,
                                               VkSurfaceKHR *handle )
{
    VkAndroidSurfaceCreateInfoKHR create_info_host;
    struct android_client_surface *surface = impl_from_client_surface( client );
    struct ANativeWindow *window;
    VkResult res;

    TRACE( "%s %p %p\n", debugstr_client_surface( client ), instance, handle );

    if (!instance->p_vkCreateAndroidSurfaceKHR)
    {
        ERR( "vkCreateAndroidSurfaceKHR not available\n" );
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }

    if (!(window = umeshu_bridge_create_vulkan_window( client->hwnd )))
    {
        ERR( "Failed to create Umeshu Vulkan window for hwnd %p\n", client->hwnd );
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    create_info_host.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    create_info_host.pNext = NULL;
    create_info_host.flags = 0;
    create_info_host.window = window;

    res = instance->p_vkCreateAndroidSurfaceKHR( instance->host.instance, &create_info_host, NULL /* allocator */, handle );
    if (res != VK_SUCCESS)
    {
        ERR( "Failed to create vulkan android surface, res=%d\n", res );
        window->common.decRef( &window->common );
        return res;
    }

    android_bind_client_surface( surface, window );

    TRACE( "Created surface=0x%s, client=%p, window=%p\n", wine_dbgstr_longlong(*handle), client, window );
    return VK_SUCCESS;
}

static VkBool32 android_get_physical_device_presentation_support( struct vulkan_physical_device *physical_device,
                                                                  uint32_t index )
{
    TRACE( "%p %u\n", physical_device, index );
    return VK_TRUE;
}

static void android_map_instance_extensions( struct vulkan_instance_extensions *extensions )
{
    if (extensions->has_VK_KHR_win32_surface) extensions->has_VK_KHR_android_surface = 1;
    if (extensions->has_VK_KHR_android_surface) extensions->has_VK_KHR_win32_surface = 1;
}

static void android_map_device_extensions( struct vulkan_device_extensions *extensions )
{
    if (extensions->has_VK_KHR_external_memory_win32) extensions->has_VK_KHR_external_memory_fd = 1;
    if (extensions->has_VK_KHR_external_memory_fd) extensions->has_VK_KHR_external_memory_win32 = 1;
    if (extensions->has_VK_KHR_external_semaphore_win32) extensions->has_VK_KHR_external_semaphore_fd = 1;
    if (extensions->has_VK_KHR_external_semaphore_fd) extensions->has_VK_KHR_external_semaphore_win32 = 1;
    if (extensions->has_VK_KHR_external_fence_win32) extensions->has_VK_KHR_external_fence_fd = 1;
    if (extensions->has_VK_KHR_external_fence_fd) extensions->has_VK_KHR_external_fence_win32 = 1;
}

static const struct vulkan_driver_funcs android_vulkan_driver_funcs =
{
    .p_vulkan_surface_create = android_vulkan_surface_create,
    .p_get_physical_device_presentation_support = android_get_physical_device_presentation_support,
    .p_map_instance_extensions = android_map_instance_extensions,
    .p_map_device_extensions = android_map_device_extensions,
};

/**********************************************************************
 *           ANDROID_VulkanInit
 */
UINT ANDROID_VulkanInit( UINT version, void *vulkan_handle, const struct vulkan_driver_funcs **driver_funcs )
{
    if (version != WINE_VULKAN_DRIVER_VERSION)
    {
        ERR( "version mismatch, win32u wants %u but driver has %u\n", version, WINE_VULKAN_DRIVER_VERSION );
        return STATUS_INVALID_PARAMETER;
    }

    *driver_funcs = &android_vulkan_driver_funcs;
    return STATUS_SUCCESS;
}
