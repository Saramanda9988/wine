/* Native Wine components only. PE32 obtains the Windows address, never a host VA. */
#ifndef WINE_UMESHU_GUEST_PRIVATE_H
#define WINE_UMESHU_GUEST_PRIVATE_H

#include "umeshu_guest.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef WINE_UNIX_LIB
NTSYSAPI NTSTATUS CDECL __wine_umeshu_guest_layout( umeshu_guest_layout_v1 *out, UINT size, UINT version );
#else
NTSYSAPI NTSTATUS WINAPI __wine_umeshu_guest_layout( umeshu_guest_layout_v1 *out, UINT size, UINT version );
#endif
NTSYSAPI struct _KUSER_SHARED_DATA * CDECL __wine_umeshu_user_shared_data(void);

#ifdef __cplusplus
}
#endif

/* Native experimental modules follow S. PE32 and production modules keep
 * their constant address and require no additional call in the timer loop. */
static inline const struct _KUSER_SHARED_DATA *guest_user_shared_data(void)
{
#if defined(_WIN64) && defined(UMESHU_GUEST_EXPERIMENTAL) && UMESHU_GUEST_EXPERIMENTAL
    return __wine_umeshu_user_shared_data();
#else
    return (const struct _KUSER_SHARED_DATA *)UMESHU_GUEST_SHARED_ADDRESS;
#endif
}

#endif
