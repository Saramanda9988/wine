/* Offscreen CGL output for Umeshu. SPDX-License-Identifier: LGPL-2.1-or-later */
#if 0
#pragma makedep unix
#endif
#include "config.h"
#include <errno.h>
#include <time.h>
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <OpenGL/CGLIOSurface.h>
#include <IOSurface/IOSurface.h>
#include "umeshu_opengl.h"

extern IOSurfaceRef create_io_surface( int width, int height );

void umeshu_gl_release( struct umeshu_gl_target *target )
{
    if (target->fbo) glDeleteFramebuffers( 1, &target->fbo );
    if (target->texture) glDeleteTextures( 1, &target->texture );
    if (target->surface) CFRelease( target->surface );
    target->surface = NULL;
    target->fbo = target->texture = 0;
}

/* Offscreen contexts have no display link. Pace swaps on the render thread;
 * a front buffer flush must not wait for retrace. */
void umeshu_gl_pace( uint64_t *next_swap, int interval )
{
    uint64_t now, period, delay;
    unsigned int refresh = umeshu_macdrv_refresh_mhz();
    struct timespec wait;

    if (!refresh || interval <= 0)
    {
        *next_swap = 0;
        return;
    }
    period = 1000000000000ull / refresh * (interval > 4 ? 4 : interval);
    now = clock_gettime_nsec_np( CLOCK_MONOTONIC );
    if (*next_swap > now)
    {
        delay = *next_swap - now;
        wait.tv_sec = delay / 1000000000;
        wait.tv_nsec = delay % 1000000000;
        while (nanosleep( &wait, &wait ) && errno == EINTR) {}
        now = *next_swap;
    }
    *next_swap = now + period;
}

/* Called on win32u's private thread context, never on the application's
 * context. The IOSurface stays private; the driver sends pixels over the
 * existing release-tracked socket instead of exporting global surface IDs. */
int umeshu_gl_present( struct umeshu_gl_target *target, void *hwnd, int width, int height, int interval, uint64_t *next_swap )
{
    CGLContextObj context = CGLGetCurrentContext();
    GLint draw, binding;
    GLboolean scissor, srgb;
    int result = 0;

    if (!context || width < 1 || height < 1 || width > 16384 || height > 16384) return 0;
    if (target->surface && (IOSurfaceGetWidth( target->surface ) != width ||
                            IOSurfaceGetHeight( target->surface ) != height)) umeshu_gl_release( target );
    if (!target->surface && !(target->surface = create_io_surface( width, height ))) return 0;

    glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &draw );
    glGetIntegerv( GL_TEXTURE_BINDING_RECTANGLE, &binding );
    scissor = glIsEnabled( GL_SCISSOR_TEST );
    srgb = glIsEnabled( GL_FRAMEBUFFER_SRGB );
    glDisable( GL_SCISSOR_TEST );
    glDisable( GL_FRAMEBUFFER_SRGB );
    if (!target->fbo)
    {
        glGenTextures( 1, &target->texture );
        glBindTexture( GL_TEXTURE_RECTANGLE, target->texture );
        if (CGLTexImageIOSurface2D( context, GL_TEXTURE_RECTANGLE, GL_RGBA, width, height,
                                  GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, target->surface, 0 )) goto done;
        glGenFramebuffers( 1, &target->fbo );
        glBindFramebuffer( GL_DRAW_FRAMEBUFFER, target->fbo );
        glFramebufferTexture2D( GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_RECTANGLE,
                                target->texture, 0 );
        glDrawBuffer( GL_COLOR_ATTACHMENT0 );
    }
    else glBindFramebuffer( GL_DRAW_FRAMEBUFFER, target->fbo );
    if (glCheckFramebufferStatus( GL_DRAW_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE ||
        glCheckFramebufferStatus( GL_READ_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE) goto done;
    glBlitFramebuffer( 0, 0, width, height, 0, height, width, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST );
    glFinish();
    if (glGetError() != GL_NO_ERROR) goto done;
    umeshu_gl_pace( next_swap, interval );
    if (IOSurfaceLock( target->surface, kIOSurfaceLockReadOnly, NULL )) goto done;
    result = umeshu_macdrv_publish_gl( hwnd, width, height, IOSurfaceGetBaseAddress( target->surface ),
                                      IOSurfaceGetBytesPerRow( target->surface ) );
    IOSurfaceUnlock( target->surface, kIOSurfaceLockReadOnly, NULL );
done:
    glBindFramebuffer( GL_DRAW_FRAMEBUFFER, draw );
    glBindTexture( GL_TEXTURE_RECTANGLE, binding );
    if (!result) umeshu_gl_release( target );
    if (scissor) glEnable( GL_SCISSOR_TEST );
    if (srgb) glEnable( GL_FRAMEBUFFER_SRGB );
    return result;
}
