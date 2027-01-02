/* Native test boundary for the macdrv host mode. SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef UMESHU_TEST_WINDOWS_H
#define UMESHU_TEST_WINDOWS_H

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include "ntstatus.h"
#include "wine/gdi_driver.h"

/* Supply only the Unix driver interfaces used here. No mock of the protocol,
 * packet reader, window state, GDI conversions or event queue. */
#define __WINE_MACDRV_H
static HWND main_window = (HWND)0x10023, dialog_hwnd = (HWND)0x10043;
static HWND panel = (HWND)0x10223, viewport = (HWND)0x10423;
static HWND focused, recipient, closed;
static INPUT last_input;
static unsigned int input_count;
static unsigned int redraw_count, expose_count, activate_app_true_count, sc_restore_count, key_up_count;
static UINT last_post_msg;
static WORD last_key_up_vk;
static const struct user_driver_funcs *driver;

static BOOL hardware( HWND hwnd, const INPUT *input )
{
    recipient = hwnd;
    last_input = *input;
    ++input_count;
    if (input->type == INPUT_KEYBOARD && (input->ki.dwFlags & KEYEVENTF_KEYUP))
    {
        ++key_up_count;
        last_key_up_vk = input->ki.wVk;
    }
    return TRUE;
}

static void post( HWND hwnd, UINT msg, WPARAM wp )
{
    last_post_msg = msg;
    if (msg == WM_SYSCOMMAND && wp == SC_CLOSE) closed = hwnd;
    if (msg == WM_SYSCOMMAND && wp == SC_RESTORE) ++sc_restore_count;
    if (msg == WM_ACTIVATEAPP && wp) ++activate_app_true_count;
}

static BOOL mock_redraw_window( HWND hwnd, const RECT *rect, HRGN hrgn, UINT flags )
{
    (void)hwnd;
    (void)rect;
    (void)hrgn;
    (void)flags;
    ++redraw_count;
    return TRUE;
}

static BOOL mock_expose_window_surface( HWND hwnd, UINT flags, const RECT *rect )
{
    (void)hwnd;
    (void)flags;
    (void)rect;
    ++expose_count;
    return TRUE;
}

#define NtUserGetForegroundWindow() focused
#define NtUserSetForegroundWindowInternal(hwnd) ((void)(focused = (hwnd)))
#define NtUserSendHardwareInput(hwnd,flags,input,lp) hardware(hwnd, input)
#define NtUserMapVirtualKeyEx(code,type,layout) (code)
#define NtUserPostMessage(hwnd,msg,wp,lp) post(hwnd, msg, wp)
#define NtUserGetClassLongW(hwnd,offset) ((hwnd) == dialog_hwnd ? 32770 : 0)
#define NtUserGetWindowLongW(hwnd,offset) ((offset) == GWL_STYLE && ((hwnd) == panel || (hwnd) == viewport) ? WS_CHILD : 0)
#define NtUserGetSystemMenu(hwnd,revert) NULL
#define NtUserGetAncestor(hwnd,kind) ((hwnd) == panel ? main_window : (hwnd) == viewport ? panel : (HWND)0x10001)
#define NtUserGetDesktopWindow() ((HWND)0x10001)
#define NtUserGetWindowThread(hwnd,proc) 1
#define NtUserGetWindowRelative(hwnd,rel) ((hwnd) == dialog_hwnd ? main_window : NULL)
#define NtUserSetThreadDpiAwarenessContext(ctx) ((void)(ctx), 0)
#define NtUserSetWindowPos(hwnd,after,x,y,w,h,flags) abort()
#undef GetCurrentThreadId
#define GetCurrentThreadId() 1
#define wine_server_fd_to_handle(fd,access,attr,handle) (*(handle) = NULL, abort_unexpected_call())
#define __wine_set_user_driver(funcs,ver) ((void)(driver = (funcs)))
#define macdrv_CreateClientSurface NULL
#define macdrv_VulkanInit NULL
static UINT macdrv_OpenGLInit( UINT version, const struct opengl_funcs *funcs,
                               const struct opengl_driver_funcs **driver_funcs )
{
    return version ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
}
#define NtUserClipCursor(rect) abort()
#define NtUserSetCursorPos(x,y) abort()
#define NtUserGetSystemDpiForProcess(proc) 96
#define NtUserRedrawWindow(hwnd,rect,hrgn,flags) mock_redraw_window(hwnd, rect, hrgn, flags)
#define NtUserExposeWindowSurface(hwnd,flags,rect) mock_expose_window_surface(hwnd, flags, rect)
#define window_surface_create(funcs,hwnd,rect,info,alpha) ((void)(funcs), (void)(info), NULL)
#define window_surface_release(surface) abort()
#undef ERR
#define ERR(...) fprintf(stderr, __VA_ARGS__)
static int abort_unexpected_call(void) { abort(); }

#include "../umeshu_host.c"

static void drain_input(void)
{
    assert(wait_fd( gui.pipe[0], POLLIN, now_ms() + 3000 ));
    assert(driver->pProcessEvents( QS_ALLINPUT ));
}

#endif
