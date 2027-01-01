/* Offscreen CGL output for Umeshu. SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef UMESHU_OPENGL_H
#define UMESHU_OPENGL_H

#include <stddef.h>
#include <stdint.h>

struct umeshu_gl_target
{
    struct __IOSurface *surface;
    unsigned int fbo, texture;
};

extern void umeshu_gl_pace( uint64_t *next_swap, int interval );
extern int umeshu_gl_present( struct umeshu_gl_target *target, void *hwnd, int width, int height, int interval, uint64_t *next_swap );
extern void umeshu_gl_release( struct umeshu_gl_target *target );
extern int umeshu_macdrv_publish_gl( void *hwnd, int width, int height, const uint32_t *bgra, size_t stride );
extern unsigned int umeshu_macdrv_refresh_mhz(void);

#endif
