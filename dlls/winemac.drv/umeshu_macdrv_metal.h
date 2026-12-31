/* Native Unix ABI shared with DXMT. */
#ifndef UMESHU_MACDRV_METAL_H
#define UMESHU_MACDRV_METAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UMESHU_MACDRV_METAL_ABI_VERSION 1u

/* Host transport ID for a visible window, or zero when not presenting. */
extern __attribute__((visibility("default"))) uint64_t umeshu_macdrv_window_id(void *hwnd);

/* The caller owns one surface reference. Both layer pointers are borrowed
 * until release_surface, which must follow all uses of the handle and layer.
 * Sizes are in pixels. Window operations require a Wine thread. */
struct umeshu_macdrv_metal_api_v1
{
    uint32_t version;
    uint32_t struct_size;
    void *(*acquire_surface)(void *hwnd, void *mtl_device, void **out_metal_layer);
    void (*release_surface)(void *surface_handle);
    void *(*get_metal_layer)(void *surface_handle);
    int (*resize_surface)(void *surface_handle, uint32_t width, uint32_t height);
    int (*get_client_size)(void *hwnd, uint32_t *out_width, uint32_t *out_height);
};

extern __attribute__((visibility("default"))) const struct umeshu_macdrv_metal_api_v1 umeshu_macdrv_metal_v1;

#ifdef __cplusplus
}
#endif

#endif
