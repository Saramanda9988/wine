/* Shared BGRA surface allocation for GDI, Metal and CGL.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#if 0
#pragma makedep unix
#endif
#include "config.h"
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>

IOSurfaceRef create_io_surface(int width, int height)
{
    CFStringRef keys[] = { kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement, kIOSurfacePixelFormat };
    CFNumberRef values[4];
    CFDictionaryRef properties;
    IOSurfaceRef surface;
    uint32_t surface_width = width, surface_height = height;
    uint32_t bytes_per_element = 4, pixel_format = 'BGRA';

    values[0] = CFNumberCreate(NULL, kCFNumberSInt32Type, &surface_width);
    values[1] = CFNumberCreate(NULL, kCFNumberSInt32Type, &surface_height);
    values[2] = CFNumberCreate(NULL, kCFNumberSInt32Type, &bytes_per_element);
    values[3] = CFNumberCreate(NULL, kCFNumberSInt32Type, &pixel_format);
    properties = CFDictionaryCreate(NULL, (const void **)keys, (const void **)values, sizeof(keys) / sizeof(keys[0]),
                                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    surface = IOSurfaceCreate(properties);
    CFRelease(properties);
    CFRelease(values[0]);
    CFRelease(values[1]);
    CFRelease(values[2]);
    CFRelease(values[3]);
    return surface;
}
