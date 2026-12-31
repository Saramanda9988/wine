/* Proportional video rectangle clipping. SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef __WINE_VIDEO_RECT_H
#define __WINE_VIDEO_RECT_H

/* Clip both rectangles to preserve the original scaling. Round the visible
 * source outwards and allow differences up to the full unsigned LONG range. */
static inline BOOL video_clip_rect(RECT *src, RECT *dst, const RECT *bounds)
{
    RECT clipped;
    ULONGLONG sw, sh, dw, dh;

    clipped.left = max(dst->left, bounds->left);
    clipped.top = max(dst->top, bounds->top);
    clipped.right = min(dst->right, bounds->right);
    clipped.bottom = min(dst->bottom, bounds->bottom);
    if (IsRectEmpty(src) || IsRectEmpty(&clipped)) return FALSE;

    sw = (LONGLONG)src->right - src->left;
    sh = (LONGLONG)src->bottom - src->top;
    dw = (LONGLONG)dst->right - dst->left;
    dh = (LONGLONG)dst->bottom - dst->top;
    src->left += (LONGLONG)(((LONGLONG)clipped.left - dst->left) * sw / dw);
    src->top += (LONGLONG)(((LONGLONG)clipped.top - dst->top) * sh / dh);
    src->right -= (LONGLONG)(((LONGLONG)dst->right - clipped.right) * sw / dw);
    src->bottom -= (LONGLONG)(((LONGLONG)dst->bottom - clipped.bottom) * sh / dh);
    *dst = clipped;
    return TRUE;
}

#endif
