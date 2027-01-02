/*
 * WoW64 syscall wrapping
 *
 * Copyright 2021 Alexandre Julliard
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

#include <stdarg.h>

#include "ntstatus.h"
#include "windef.h"
#include "winbase.h"
#include "winnt.h"
#include "winternl.h"
#include "rtlsupportapi.h"
#include "wow64win_private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(wow);

static void DECLSPEC_NORETURN stub_syscall( const char *name )
{
    EXCEPTION_RECORD record;

    record.ExceptionCode    = EXCEPTION_WINE_STUB;
    record.ExceptionFlags   = EXCEPTION_NONCONTINUABLE;
    record.ExceptionRecord  = NULL;
    record.ExceptionAddress = stub_syscall;
    record.NumberParameters = 2;
    record.ExceptionInformation[0] = (ULONG_PTR)"win32u";
    record.ExceptionInformation[1] = (ULONG_PTR)name;
    for (;;) RtlRaiseException( &record );
}

#define SYSCALL_STUB(name) NTSTATUS WINAPI wow64_ ## name( UINT *args ) { stub_syscall( #name ); }
ALL_SYSCALL_STUBS

static void * const win32_syscalls[] =
{
#define SYSCALL_ENTRY(id,name,args) wow64_ ## name,
    ALL_SYSCALLS32
#undef SYSCALL_ENTRY
};

static BYTE arguments[ARRAY_SIZE(win32_syscalls)] =
{
#define SYSCALL_ENTRY(id,name,args) args,
    ALL_SYSCALLS32
#undef SYSCALL_ENTRY
};

const SYSTEM_SERVICE_TABLE sdwhwin32 =
{
    (ULONG_PTR *)win32_syscalls,
    NULL,
    ARRAY_SIZE(win32_syscalls),
    arguments
};


umeshu_guest_layout_v1 wow64_layout;

/* Unreviewed Win32k services that return NTSTATUS (or Win32 error codes where
 * 0 means success) must not fall through to the generic 0 return in wow64,
 * otherwise callers treat 0 as STATUS_SUCCESS / ERROR_SUCCESS. */
static NTSTATUS WINAPI unsupported_guest_ntstatus( UINT *args )
{
    WARN( "unsupported NTSTATUS Win32k service in guest window mode\n" );
    set_last_error32( ERROR_NOT_SUPPORTED );
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS WINAPI unsupported_guest_winerror( UINT *args )
{
    WARN( "unsupported Win32 error Win32k service in guest window mode\n" );
    set_last_error32( ERROR_NOT_SUPPORTED );
    return ERROR_NOT_SUPPORTED;
}

/* Each entry has explicit pointer semantics. In particular, the kernel graphics
 * descriptors, async transfers and callback registration APIs are excluded.
 * Index by generated service identifiers, never by the host syscall number. */
enum
{
#define SYSCALL_ENTRY(id,name,args) slot_ ## name = (id) & 0xfff,
    ALL_SYSCALLS32
#undef SYSCALL_ENTRY
};

static void * const guest_syscalls[ARRAY_SIZE(win32_syscalls)] =
{
#define ENTRY(name) [slot_ ## name] = wow64_ ## name
    ENTRY( NtUserAssociateInputContext ), ENTRY( NtUserCreateInputContext ),
    ENTRY( NtUserDestroyInputContext ), ENTRY( NtUserUpdateInputContext ),
    ENTRY( NtUserQueryInputContext ), ENTRY( NtUserWaitMessage ),
    ENTRY( NtUserBeginPaint ), ENTRY( NtUserBuildHwndList ),
    ENTRY( NtUserCallHwnd ),
    ENTRY( NtUserCallHwndParam ), ENTRY( NtUserCallMsgFilter ),
    ENTRY( NtUserCallNextHookEx ), ENTRY( NtUserCallNoParam ),
    ENTRY( NtUserCallOneParam ), ENTRY( NtUserCallTwoParam ),
    ENTRY( NtUserClipCursor ), ENTRY( NtUserCreateMenu ),
    ENTRY( NtUserCreatePopupMenu ),
    ENTRY( NtUserDeleteMenu ), ENTRY( NtUserDestroyMenu ),
    ENTRY( NtUserDrawMenuBar ),
    ENTRY( NtUserEnableMenuItem ), ENTRY( NtUserCheckMenuItem ),
    ENTRY( NtUserGetSystemMenu ), ENTRY( NtUserRemoveMenu ),
    ENTRY( NtUserSetMenu ), ENTRY( NtUserSetMenuContextHelpId ),
    ENTRY( NtUserSetMenuDefaultItem ), ENTRY( NtUserSetSystemMenu ),
    ENTRY( NtUserThunkedMenuInfo ), ENTRY( NtUserThunkedMenuItemInfo ),
    ENTRY( NtUserCreateWindowEx ), ENTRY( NtUserDestroyWindow ),
    ENTRY( NtUserDisableThreadIme ), ENTRY( NtUserDispatchMessage ),
    ENTRY( NtUserEnableWindow ), ENTRY( NtUserEndPaint ),
    ENTRY( NtUserEnumDisplayDevices ),
    ENTRY( NtUserEnumDisplayMonitors ), ENTRY( NtUserEnumDisplaySettings ),
    ENTRY( NtUserFindWindowEx ), ENTRY( NtUserGetAncestor ),
    ENTRY( NtUserFindExistingCursorIcon ), ENTRY( NtUserGetProcessDefaultLayout ),
    ENTRY( NtUserSetProcessDefaultLayout ), ENTRY( NtUserSetCursorIconData ),
    ENTRY( NtUserDestroyCursor ), ENTRY( NtUserSetTimer ),
    ENTRY( NtUserGetAsyncKeyState ), ENTRY( NtUserGetAtomName ),
    ENTRY( NtUserGetClassInfoEx ), ENTRY( NtUserGetClassName ),
    ENTRY( NtUserGetClipCursor ), ENTRY( NtUserGetCursor ),
    ENTRY( NtUserGetCursorPos ), ENTRY( NtUserGetDC ),
    ENTRY( NtUserGetDCEx ), ENTRY( NtUserGetDpiForMonitor ),
    ENTRY( NtUserGetForegroundWindow ), ENTRY( NtUserGetKeyState ),
    ENTRY( NtUserGetKeyboardLayout ), ENTRY( NtUserGetKeyboardState ),
    ENTRY( NtUserGetMessage ), ENTRY( NtUserGetMessagePos ),
    ENTRY( NtUserGetProcessDpiAwarenessContext ), ENTRY( NtUserGetProcessWindowStation ),
    ENTRY( NtUserGetProp ), ENTRY( NtUserGetQueueStatus ),
    ENTRY( NtUserGetSystemDpiForProcess ), ENTRY( NtUserGetThreadDesktop ),
    ENTRY( NtUserGetThreadState ), ENTRY( NtUserGetUpdateRect ),
    ENTRY( NtUserGetUpdateRgn ), ENTRY( NtUserGetWindowDC ),
    ENTRY( NtUserGetWindowPlacement ), ENTRY( NtUserInitializeClientPfnArrays ),
    ENTRY( NtUserInternalGetWindowText ), ENTRY( NtUserInvalidateRect ),
    ENTRY( NtUserInvalidateRgn ), ENTRY( NtUserKillTimer ),
    ENTRY( NtUserMapVirtualKeyEx ), ENTRY( NtUserMessageCall ),
    ENTRY( NtUserMoveWindow ), ENTRY( NtUserMsgWaitForMultipleObjectsEx ),
    ENTRY( NtUserPeekMessage ), ENTRY( NtUserPostMessage ),
    ENTRY( NtUserPostQuitMessage ), ENTRY( NtUserPostThreadMessage ),
    ENTRY( NtUserQueryWindow ), ENTRY( NtUserRedrawWindow ),
    ENTRY( NtUserRegisterClassExWOW ), ENTRY( NtUserRegisterWindowMessage ),
    ENTRY( NtUserReleaseCapture ), ENTRY( NtUserReleaseDC ),
    ENTRY( NtUserRemoveProp ), ENTRY( NtUserSendInput ),
    ENTRY( NtUserSetActiveWindow ),
    ENTRY( NtUserSetCapture ), ENTRY( NtUserSetClassLong ),
    ENTRY( NtUserSetClassLongPtr ), ENTRY( NtUserSetClipboardViewer ),
    ENTRY( NtUserSetCursor ),
    ENTRY( NtUserSetCursorPos ), ENTRY( NtUserSetFocus ),
    ENTRY( NtUserSetForegroundWindow ), ENTRY( NtUserSetParent ),
    ENTRY( NtUserSetProcessDpiAwarenessContext ), ENTRY( NtUserSetProp ),
    ENTRY( NtUserSetWindowLong ), ENTRY( NtUserSetWindowLongPtr ),
    ENTRY( NtUserSetWindowFNID ),
    ENTRY( NtUserSetWindowPlacement ), ENTRY( NtUserSetWindowPos ),
    ENTRY( NtUserSetWindowsHookEx ),
    ENTRY( NtUserShowCursor ), ENTRY( NtUserShowWindow ),
    ENTRY( NtUserShowWindowAsync ), ENTRY( NtUserSystemParametersInfo ),
    ENTRY( NtUserSystemParametersInfoForDpi ), ENTRY( NtUserTrackMouseEvent ),
    ENTRY( NtUserTranslateMessage ),
    ENTRY( NtUserUnhookWindowsHook ), ENTRY( NtUserUnhookWindowsHookEx ),
    ENTRY( NtUserUnregisterClass ), ENTRY( NtUserValidateRect ),
    ENTRY( NtUserValidateRgn ), ENTRY( NtUserWindowFromDC ),
    ENTRY( NtUserWindowFromPoint ),
    ENTRY( NtGdiCombineRgn ), ENTRY( NtGdiComputeXformCoefficients ),
    ENTRY( NtGdiGetRandomRgn ), ENTRY( NtGdiTransformPoints ),
    ENTRY( NtGdiGetGlyphIndicesW ), ENTRY( NtGdiGetFontData ),
    ENTRY( NtGdiGetCharABCWidthsW ), ENTRY( NtGdiGetCharWidthW ),
    ENTRY( NtGdiGetOutlineTextMetricsInternalW ), ENTRY( NtGdiExtCreatePen ),
    ENTRY( NtGdiRectVisible ), ENTRY( NtGdiPtVisible ),
    ENTRY( NtGdiGetTextExtentExW ), ENTRY( NtGdiEnumFonts ),
    ENTRY( NtGdiCreatePatternBrushInternal ),
    ENTRY( NtGdiOpenDCW ), ENTRY( NtGdiHfontCreate ),
    ENTRY( NtGdiBitBlt ), ENTRY( NtGdiCreateBitmap ),
    ENTRY( NtGdiCreateCompatibleBitmap ), ENTRY( NtGdiCreateCompatibleDC ),
    ENTRY( NtGdiCreateDIBSection ), ENTRY( NtGdiCreateDIBitmapInternal ),
    ENTRY( NtGdiCreatePen ), ENTRY( NtGdiCreateRectRgn ),
    ENTRY( NtGdiCreateSolidBrush ),
    ENTRY( NtGdiDdDDICloseAdapter ), ENTRY( NtGdiDdDDICreateDCFromMemory ),
    ENTRY( NtGdiDdDDICreateDevice ), ENTRY( NtGdiDdDDIDestroyDCFromMemory ),
    ENTRY( NtGdiDdDDIDestroyDevice ), ENTRY( NtGdiDdDDIEscape ),
    ENTRY( NtGdiDdDDIOpenAdapterFromDeviceName ),
    ENTRY( NtGdiDdDDIOpenAdapterFromHdc ),
    ENTRY( NtGdiDdDDIOpenAdapterFromLuid ),
    ENTRY( NtGdiDdDDIQueryAdapterInfo ),
    ENTRY( NtGdiDdDDIQueryVideoMemoryInfo ),
    ENTRY( NtGdiDdDDISetVidPnSourceOwner ),
    ENTRY( NtGdiDeleteObjectApp ),
    ENTRY( NtGdiDescribePixelFormat ), ENTRY( NtGdiEqualRgn ),
    ENTRY( NtGdiExtCreateRegion ), ENTRY( NtGdiExtGetObjectW ),
    ENTRY( NtGdiExtSelectClipRgn ), ENTRY( NtGdiExtTextOutW ),
    ENTRY( NtGdiFlush ), ENTRY( NtGdiGetAndSetDCDword ),
    ENTRY( NtGdiGetAppClipBox ), ENTRY( NtGdiGetBitmapBits ),
    ENTRY( NtGdiGetDCDword ), ENTRY( NtGdiGetDCObject ),
    ENTRY( NtGdiGetDCPoint ), ENTRY( NtGdiGetDeviceCaps ),
    ENTRY( NtGdiGetDeviceGammaRamp ),
    ENTRY( NtGdiGetPixel ), ENTRY( NtGdiGetRegionData ),
    ENTRY( NtGdiGetRgnBox ),
    ENTRY( NtGdiGetTextMetricsW ), ENTRY( NtGdiIntersectClipRect ),
    ENTRY( NtGdiLineTo ), ENTRY( NtGdiMoveTo ), ENTRY( NtGdiOffsetRgn ),
    ENTRY( NtGdiPatBlt ), ENTRY( NtGdiPtInRegion ),
    ENTRY( NtGdiRectInRegion ), ENTRY( NtGdiRectangle ),
    ENTRY( NtGdiRestoreDC ), ENTRY( NtGdiSaveDC ),
    ENTRY( NtGdiSelectBitmap ), ENTRY( NtGdiSelectBrush ),
    ENTRY( NtGdiSelectFont ), ENTRY( NtGdiSelectPen ),
    ENTRY( NtGdiSetBitmapBits ), ENTRY( NtGdiSetDIBitsToDeviceInternal ),
    ENTRY( NtGdiSetDeviceGammaRamp ),
    ENTRY( NtGdiSetPixel ), ENTRY( NtGdiSetPixelFormat ),
    ENTRY( NtGdiSetRectRgn ), ENTRY( NtGdiStretchBlt ),
    ENTRY( NtGdiStretchDIBitsInternal ), ENTRY( NtGdiSwapBuffers ),
#undef ENTRY
#define UNSUPPORTED_NTSTATUS(name) [slot_ ## name] = unsupported_guest_ntstatus
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIAcquireKeyedMutex ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIAcquireKeyedMutex2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICheckOcclusion ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICheckVidPnExclusiveOwnership ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICreateAllocation ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICreateAllocation2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICreateKeyedMutex ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICreateKeyedMutex2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICreateSynchronizationObject ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDICreateSynchronizationObject2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIDestroyAllocation ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIDestroyAllocation2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIDestroyKeyedMutex ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIDestroySynchronizationObject ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIEnumAdapters ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIEnumAdapters2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenKeyedMutex ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenKeyedMutex2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenKeyedMutexFromNtHandle ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenNtHandleFromName ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenResource ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenResource2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenResourceFromNtHandle ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenSyncObjectFromNtHandle ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenSyncObjectFromNtHandle2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenSyncObjectNtHandleFromName ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIOpenSynchronizationObject ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIQueryResourceInfo ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIQueryResourceInfoFromNtHandle ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIQueryStatistics ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIReleaseKeyedMutex ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIReleaseKeyedMutex2 ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDISetQueuedLimit ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIShareObjects ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDISignalSynchronizationObjectFromCpu ),
    UNSUPPORTED_NTSTATUS( NtGdiDdDDIWaitForSynchronizationObjectFromCpu ),
    UNSUPPORTED_NTSTATUS( NtUserBuildHimcList ),
    UNSUPPORTED_NTSTATUS( NtUserBuildNameList ),
    UNSUPPORTED_NTSTATUS( NtUserBuildPropList ),
    UNSUPPORTED_NTSTATUS( NtUserDisplayConfigGetDeviceInfo ),
    UNSUPPORTED_NTSTATUS( NtUserSetClipboardData ),
#undef UNSUPPORTED_NTSTATUS
#define UNSUPPORTED_WINERROR(name) [slot_ ## name] = unsupported_guest_winerror
    UNSUPPORTED_WINERROR( NtUserGetDisplayConfigBufferSizes ),
    UNSUPPORTED_WINERROR( NtUserQueryDisplayConfig ),
#undef UNSUPPORTED_WINERROR
};

const SYSTEM_SERVICE_TABLE __wine_umeshu_sdwhwin32_v1 =
{
    (ULONG_PTR *)guest_syscalls,
    NULL,
    ARRAY_SIZE(guest_syscalls),
    arguments
};


BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, void *reserved )
{
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    if (__wine_umeshu_guest_layout( &wow64_layout, sizeof(wow64_layout), UMESHU_GUEST_ABI_VERSION ) ||
        umeshu_guest_validate( &wow64_layout ) || (wow64_layout.base && !guest_window_active()))
        return FALSE;
    LdrDisableThreadCalloutsForDll( inst );
    if (guest_window_active()) init_guest_callbacks();
    NtCurrentTeb()->Peb->KernelCallbackTable = user_callbacks;
    return TRUE;
}
