/* Centralized WoW64 guest-window pointer hooks for vulkan_thunks.c.
 * Active only for WoW64 conversion helpers and thunk32_* implementations;
 * non-memory Win32 handles (HANDLE/HWND/HINSTANCE) and guest callbacks/markers
 * explicitly use wine_vk_raw_ulong_to_ptr / wine_vk_raw_ptr_to_ulong.
 */
#ifndef UMESHU_WINEVULKAN_WOW64_BEGIN_H
#define UMESHU_WINEVULKAN_WOW64_BEGIN_H

/* The generated performance-sensitive void functions bypass the ordinary
 * NTSTATUS wrappers. In experimental builds, enter the same guest scope
 * before any handle or nested pointer conversion. */
#if defined(_WIN64) && defined(UMESHU_GUEST_EXPERIMENTAL) && UMESHU_GUEST_EXPERIMENTAL
#define WINE_VK_GUEST_PERF(name, scalar) \
    static void name##_impl(void *); \
    static NTSTATUS name(void *args) \
    { return wine_vk_guest_call_perf(name##_impl, args, scalar, #name); } \
    static void name##_impl(void *args)
#else
#define WINE_VK_GUEST_PERF(name, scalar) static void name(void *args)
#endif

#ifdef _WIN64
#undef UlongToPtr
#define UlongToPtr(x) wine_vk_guest_decode_ptr((uint32_t)(x))

#undef PtrToUlong
#define PtrToUlong(x) wine_vk_guest_encode_ptr((x), 1)
#endif

#endif /* UMESHU_WINEVULKAN_WOW64_BEGIN_H */
