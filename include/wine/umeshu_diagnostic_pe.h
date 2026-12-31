/* Caller-owned, pointer-free records shared by the native and WOW64 Unix tables. */
#ifndef WINE_UMESHU_DIAGNOSTIC_PE_H
#define WINE_UMESHU_DIAGNOSTIC_PE_H

#include "wine/umeshu_diagnostic.h"

extern void __cdecl __wine_umeshu_diagnostic( struct umeshu_diagnostic *event );

static inline void umeshu_report( unsigned int kind, unsigned int status, ULONG_PTR address,
                                  const char *module, const char *detail )
{
    struct umeshu_diagnostic event = {0};
    unsigned int i;

    event.kind = kind;
    event.status = status;
    event.address = address;
    if (module)
    {
        for (i = 0; i < sizeof(event.module) - 1 && module[i]; ++i) event.module[i] = module[i];
        if (module[i]) event.flags |= UMESHU_DIAGNOSTIC_TRUNCATED;
    }
    if (detail)
    {
        for (i = 0; i < sizeof(event.detail) - 1 && detail[i]; ++i) event.detail[i] = detail[i];
        if (detail[i]) event.flags |= UMESHU_DIAGNOSTIC_TRUNCATED;
    }
    __wine_umeshu_diagnostic( &event );
}

#endif
