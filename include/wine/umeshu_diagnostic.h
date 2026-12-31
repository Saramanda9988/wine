/* Dedicated diagnostic datagrams. Canonical copy in umeshu-protocol/include.
 * Independent of the graphics stream, one 256-byte record per datagram.
 * Little endian; char fields contain bounded UTF-8, zero padded. */
#ifndef UMESHU_DIAGNOSTIC_H
#define UMESHU_DIAGNOSTIC_H

#include <stdint.h>

#define UMESHU_DIAGNOSTIC_MAGIC 0x47444d55u /* UMDG */
#define UMESHU_DIAGNOSTIC_VERSION 1u
#define UMESHU_DIAGNOSTIC_SOCKET_ENV "UMESHU_DIAGNOSTIC_SOCKET"
#define UMESHU_DIAGNOSTIC_SYSTEM_PROCESS 1u
#define UMESHU_DIAGNOSTIC_TRUNCATED 2u
#define UMESHU_DIAGNOSTIC_VK_RESULT 4u
#define UMESHU_DIAGNOSTIC_AUDIO_UNDERRUNS 8u

enum umeshu_diagnostic_kind
{
    UMESHU_DIAG_PROCESS_STARTED = 1,
    UMESHU_DIAG_PROCESS_EXITED = 2,
    UMESHU_DIAG_DLL_LOAD_FAILED = 3,
    UMESHU_DIAG_LOADER_INIT_FAILED = 4,
    UMESHU_DIAG_MISSING_EXPORT_CALLED = 5,
    UMESHU_DIAG_UNHANDLED_EXCEPTION = 6,
    UMESHU_DIAG_FAIL_FAST = 7,
    UMESHU_DIAG_FEX_ASSERT = 8,
    UMESHU_DIAG_FEX_UNIMPLEMENTED = 9,
    UMESHU_DIAG_ERROR_DIALOG = 10,
    UMESHU_DIAG_AAUDIO_FAILED = 11,
    UMESHU_DIAG_COREAUDIO_FAILED = 12,
    UMESHU_DIAG_MEDIA_DECODER_FAILED = 13,
    UMESHU_DIAG_GRAPHICS_FAILED = 14,
    UMESHU_DIAG_PRESENT_FAILED = 15,
    UMESHU_DIAG_GUEST_ADDRESS_SPACE_UNAVAILABLE = 16,
    UMESHU_DIAG_WINDOW_SHOWN = 17,
    /* Per-process totals: address = non-silent channel samples, status = ring
     * underruns when the AUDIO_UNDERRUNS flag is set. No sample data. */
    UMESHU_DIAG_AUDIO_METRICS = 18
};

struct umeshu_diagnostic
{
    uint32_t magic;
    uint16_t version;
    uint16_t kind;
    uint32_t pid;
    uint32_t guest_pid;
    uint32_t guest_tid;
    uint32_t parent_guest_pid;
    uint32_t status;
    uint32_t flags;
    uint64_t address;
    char module[96];
    char detail[120];
};

#endif
