/* Centralized WoW64 guest-window pointer translation hooks for unix_thunks.c.
 * Active only inside the #ifdef _WIN64 WoW64 thunk definitions section of unix_thunks.c;
 * unix_guest_wow64_end.h restores standard macros before defining special wrappers and
 * overriding __wine_unix_call_wow64_funcs[] entries.
 */
#ifndef UMESHU_OPENGL_WOW64_BEGIN_H
#define UMESHU_OPENGL_WOW64_BEGIN_H

#undef ULongToPtr
#define ULongToPtr(x) opengl_guest_decode_tls( (PTR32)(x) )

#undef get_teb64
#define get_teb64(x) opengl_guest_enter_teb64( (PTR32)(x) )

#undef copy_wow64_ptr32s
#define copy_wow64_ptr32s(addr, cnt) opengl_guest_copy_wow64_ptr32s( (addr), (cnt) )

#endif /* UMESHU_OPENGL_WOW64_BEGIN_H */
