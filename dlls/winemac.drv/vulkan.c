/* Mac Driver Vulkan implementation
 *
 * Copyright 2017 Roderick Colenbrander
 * Copyright 2018 Andrew Eikum for CodeWeavers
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

/* NOTE: If making changes here, consider whether they should be reflected in
 * the other drivers. */

#if 0
#pragma makedep unix
#endif

#include "config.h"
#include "macdrv.h"

#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>

WINE_DEFAULT_DEBUG_CHANNEL(vulkan);

struct umeshu_pending_vulkan_surface
{
    const void *layer;
    struct macdrv_client_surface *surface;
    HWND hwnd;
    HWND root_hwnd;
    struct umeshu_pending_vulkan_surface *next;
};

static pthread_mutex_t umeshu_vulkan_surface_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t umeshu_vulkan_resize_mutex = PTHREAD_MUTEX_INITIALIZER;
static struct umeshu_pending_vulkan_surface *umeshu_pending_vulkan_surfaces;

static int get_host_client_extent(HWND hwnd, uint32_t *out_width, uint32_t *out_height)
{
    RECT rect;

    if (!hwnd || !NtUserIsWindow(hwnd)) return -ENOENT;
    if (!NtUserGetClientRect(hwnd, &rect, NtUserGetWinMonitorDpi(hwnd, MDT_RAW_DPI)))
        return -EINVAL;
    if (out_width) *out_width = rect.right > rect.left ? (uint32_t)(rect.right - rect.left) : 0;
    if (out_height) *out_height = rect.bottom > rect.top ? (uint32_t)(rect.bottom - rect.top) : 0;
    return 0;
}

__attribute__((visibility("default")))
int umeshu_macdrv_vulkan_host_active(void)
{
    return umeshu_bridge_is_active() ? 1 : 0;
}

__attribute__((visibility("default")))
void *umeshu_macdrv_vulkan_surface_hwnd(const void *metal_layer, void **out_root_hwnd)
{
    struct umeshu_pending_vulkan_surface *entry;
    HWND hwnd = NULL;
    HWND root_hwnd = NULL;

    if (out_root_hwnd) *out_root_hwnd = NULL;
    if (!metal_layer || !umeshu_bridge_is_active()) return NULL;

    pthread_mutex_lock(&umeshu_vulkan_surface_mutex);
    for (entry = umeshu_pending_vulkan_surfaces; entry; entry = entry->next)
    {
        if (entry->layer == metal_layer)
        {
            hwnd = entry->hwnd;
            root_hwnd = entry->root_hwnd;
            break;
        }
    }
    pthread_mutex_unlock(&umeshu_vulkan_surface_mutex);

    if (out_root_hwnd) *out_root_hwnd = root_hwnd;
    return hwnd;
}

__attribute__((visibility("default")))
void *umeshu_macdrv_vulkan_surface_acquire(const void *metal_layer, void **out_hwnd, void **out_root_hwnd)
{
    struct umeshu_pending_vulkan_surface *entry;
    struct macdrv_client_surface *surface = NULL;
    HWND hwnd = NULL;
    HWND root_hwnd = NULL;

    if (out_hwnd) *out_hwnd = NULL;
    if (out_root_hwnd) *out_root_hwnd = NULL;
    if (!metal_layer || !umeshu_bridge_is_active()) return NULL;

    pthread_mutex_lock(&umeshu_vulkan_surface_mutex);
    for (entry = umeshu_pending_vulkan_surfaces; entry; entry = entry->next)
    {
        if (entry->layer == metal_layer)
        {
            surface = entry->surface;
            hwnd = entry->hwnd;
            root_hwnd = entry->root_hwnd;
            if (surface) client_surface_add_ref(&surface->client);
            break;
        }
    }
    pthread_mutex_unlock(&umeshu_vulkan_surface_mutex);

    if (out_hwnd) *out_hwnd = hwnd;
    if (out_root_hwnd) *out_root_hwnd = root_hwnd;
    return surface;
}

__attribute__((visibility("default")))
void umeshu_macdrv_vulkan_surface_release(void *surface_handle)
{
    struct macdrv_client_surface *surface = surface_handle;

    if (surface) client_surface_release(&surface->client);
}

__attribute__((visibility("default")))
int umeshu_macdrv_vulkan_surface_sync_extent(void *surface_handle, uint32_t *out_width, uint32_t *out_height)
{
    struct macdrv_client_surface *surface = surface_handle;
    HWND hwnd;
    uint32_t width = 0, height = 0;
    int rc;

    if (out_width) *out_width = 0;
    if (out_height) *out_height = 0;
    if (!surface || !umeshu_bridge_is_active()) return -EINVAL;

    hwnd = __atomic_load_n(&surface->client.hwnd, __ATOMIC_RELAXED);
    rc = get_host_client_extent(hwnd, &width, &height);
    if (rc < 0) return rc;

    if (width && height && surface->metal_swapchain)
    {
        bool resized;

        pthread_mutex_lock(&umeshu_vulkan_resize_mutex);
        resized = macdrv_resize_swapchain(surface->metal_swapchain, CGSizeMake(width, height));
        pthread_mutex_unlock(&umeshu_vulkan_resize_mutex);
        if (!resized) return -EIO;
    }

    if (out_width) *out_width = width;
    if (out_height) *out_height = height;
    return 0;
}

__attribute__((visibility("default")))
int umeshu_macdrv_vulkan_surface_get_extent(void *surface_handle, uint32_t *out_width, uint32_t *out_height)
{
    struct macdrv_client_surface *surface = surface_handle;
    HWND hwnd;

    if (out_width) *out_width = 0;
    if (out_height) *out_height = 0;
    if (!surface || !umeshu_bridge_is_active()) return -EINVAL;

    hwnd = __atomic_load_n(&surface->client.hwnd, __ATOMIC_RELAXED);
    return get_host_client_extent(hwnd, out_width, out_height);
}

static const struct vulkan_driver_funcs macdrv_vulkan_driver_funcs;

static VkResult macdrv_vulkan_surface_create(struct client_surface *client, const struct vulkan_instance *instance, VkSurfaceKHR *handle)
{
    VkResult res;
    struct macdrv_client_surface *surface = impl_from_client_surface(client);
    CAMetalLayer *layer;
    struct umeshu_pending_vulkan_surface pending;
    bool host_active = !!umeshu_bridge_is_active();

    TRACE("%s %p %p\n", debugstr_client_surface(client), instance, handle);

    if (!macdrv_client_surface_acquire_metal_swapchain(surface)) return VK_ERROR_INCOMPATIBLE_DRIVER;

    layer = macdrv_swapchain_get_layer(surface->metal_swapchain);
    if (host_active)
    {
        uint32_t width = 0, height = 0;
        CGSize initial_size = CGSizeMake(1, 1);

        /* Sync the offscreen CAMetalLayer to the current Win32 client rect (covering
         * recycled client_surfaces), falling back to 1x1 only while the window is empty. */
        if (get_host_client_extent(client->hwnd, &width, &height) == 0 && width && height)
            initial_size = CGSizeMake(width, height);
        pthread_mutex_lock(&umeshu_vulkan_resize_mutex);
        macdrv_resize_swapchain(surface->metal_swapchain, initial_size);
        pthread_mutex_unlock(&umeshu_vulkan_resize_mutex);

        pending.layer = layer;
        pending.surface = surface;
        pending.hwnd = client->hwnd;
        pending.root_hwnd = NtUserGetAncestor(client->hwnd, GA_ROOT);
        if (!pending.root_hwnd) pending.root_hwnd = client->hwnd;

        pthread_mutex_lock(&umeshu_vulkan_surface_mutex);
        pending.next = umeshu_pending_vulkan_surfaces;
        umeshu_pending_vulkan_surfaces = &pending;
        pthread_mutex_unlock(&umeshu_vulkan_surface_mutex);
    }

    if (instance->p_vkCreateMetalSurfaceEXT)
    {
        VkMetalSurfaceCreateInfoEXT create_info_host;
        create_info_host.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
        create_info_host.pNext = NULL;
        create_info_host.flags = 0; /* reserved */
        create_info_host.pLayer = layer;

        res = instance->p_vkCreateMetalSurfaceEXT(instance->host.instance, &create_info_host, NULL /* allocator */, handle);
    }
    else if (instance->p_vkCreateMacOSSurfaceMVK)
    {
        VkMacOSSurfaceCreateInfoMVK create_info_host;
        create_info_host.sType = VK_STRUCTURE_TYPE_MACOS_SURFACE_CREATE_INFO_MVK;
        create_info_host.pNext = NULL;
        create_info_host.flags = 0; /* reserved */
        create_info_host.pView = layer;

        res = instance->p_vkCreateMacOSSurfaceMVK(instance->host.instance, &create_info_host, NULL /* allocator */, handle);
    }
    else
    {
        res = VK_ERROR_EXTENSION_NOT_PRESENT;
    }

    if (host_active)
    {
        struct umeshu_pending_vulkan_surface **link;

        pthread_mutex_lock(&umeshu_vulkan_surface_mutex);
        for (link = &umeshu_pending_vulkan_surfaces; *link; link = &(*link)->next)
        {
            if (*link == &pending)
            {
                *link = pending.next;
                break;
            }
        }
        pthread_mutex_unlock(&umeshu_vulkan_surface_mutex);
    }

    if (res) return res;

    TRACE("Created surface=0x%s\n", wine_dbgstr_longlong(*handle));
    return VK_SUCCESS;
}

static VkBool32 macdrv_get_physical_device_presentation_support(struct vulkan_physical_device *physical_device,
        uint32_t index)
{
    TRACE("%p %u\n", physical_device, index);

    return VK_TRUE;
}

static BOOL use_VK_EXT_metal_surface;

static void macdrv_map_instance_extensions(struct vulkan_instance_extensions *extensions)
{
    if (use_VK_EXT_metal_surface)
    {
        if (extensions->has_VK_KHR_win32_surface) extensions->has_VK_EXT_metal_surface = 1;
        if (extensions->has_VK_EXT_metal_surface) extensions->has_VK_KHR_win32_surface = 1;
    }
    else
    {
        if (extensions->has_VK_KHR_win32_surface) extensions->has_VK_MVK_macos_surface = 1;
        if (extensions->has_VK_MVK_macos_surface) extensions->has_VK_KHR_win32_surface = 1;
    }
}

static void macdrv_map_device_extensions(struct vulkan_device_extensions *extensions)
{
}

static const struct vulkan_driver_funcs macdrv_vulkan_driver_funcs =
{
    .p_vulkan_surface_create = macdrv_vulkan_surface_create,
    .p_get_physical_device_presentation_support = macdrv_get_physical_device_presentation_support,
    .p_map_instance_extensions = macdrv_map_instance_extensions,
    .p_map_device_extensions = macdrv_map_device_extensions,
};

UINT macdrv_VulkanInit(UINT version, void *vulkan_handle, const struct vulkan_driver_funcs **driver_funcs)
{
    if (version != WINE_VULKAN_DRIVER_VERSION)
    {
        ERR("version mismatch, win32u wants %u but driver has %u\n", version, WINE_VULKAN_DRIVER_VERSION);
        return STATUS_INVALID_PARAMETER;
    }

    use_VK_EXT_metal_surface = !!dlsym(vulkan_handle, "vkCreateMetalSurfaceEXT");

    *driver_funcs = &macdrv_vulkan_driver_funcs;
    return STATUS_SUCCESS;
}
