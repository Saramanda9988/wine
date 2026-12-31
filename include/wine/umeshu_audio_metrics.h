/* Opt-in audio evidence. Only non-audio control and timer threads publish.
 * Each driver is loaded once per Wine process. Device callbacks update totals
 * without locking or retaining any application audio. */
#ifndef WINE_UMESHU_AUDIO_METRICS_H
#define WINE_UMESHU_AUDIO_METRICS_H

#include <stdatomic.h>
#include <time.h>
#include "wine/umeshu_diagnostic_unix.h"

_Static_assert(__atomic_always_lock_free(8, 0), "audio counters must be lock free");
_Static_assert(__atomic_always_lock_free(4, 0), "audio flags must be lock free");

static _Atomic unsigned int umeshu_audio_mode;
static _Atomic uint64_t umeshu_audio_samples, umeshu_audio_callbacks, umeshu_audio_last_report;
static _Atomic uint32_t umeshu_audio_underruns;

static inline void umeshu_audio_configure(void)
{
    const char *enabled = getenv("UMESHU_AUDIO_METRICS");
    const char *mute = getenv("UMESHU_AUDIO_METRICS_MUTE");
    if (enabled && !strcmp(enabled, "1"))
        atomic_store_explicit(&umeshu_audio_mode, mute && !strcmp(mute, "1") ? 2 : 1, memory_order_release);
}

static inline unsigned int umeshu_audio_measure(void)
{
    return atomic_load_explicit(&umeshu_audio_mode, memory_order_acquire);
}

/* Count individual nonzero channel samples. Both IEEE signs of zero, NaN and
 * infinity are excluded. Packed 24-bit integer samples may be unaligned. */
static inline uint64_t umeshu_pcm_nonzero(const void *buffer, size_t samples, unsigned int bits,
                                         int floating)
{
    const unsigned char *p = buffer;
    size_t i;
    uint64_t count = 0;
    if (floating && bits == 32)
    {
        for (i = 0; i < samples; i++)
        {
            uint32_t word;
            memcpy(&word, p + i * 4, sizeof(word));
            word &= 0x7fffffff;
            count += word && word < 0x7f800000;
        }
    }
    else if (floating && bits == 64)
    {
        for (i = 0; i < samples; i++)
        {
            uint64_t word;
            memcpy(&word, p + i * 8, sizeof(word));
            word &= UINT64_C(0x7fffffffffffffff);
            count += word && word < UINT64_C(0x7ff0000000000000);
        }
    }
    else if (!floating && bits == 8)
        for (i = 0; i < samples; i++) count += p[i] != 128;
    else if (!floating && (bits == 16 || bits == 24 || bits == 32))
        for (i = 0; i < samples; i++, p += bits / 8)
            count += !!(p[0] | p[1] | (bits >= 24 ? p[2] : 0) | (bits == 32 ? p[3] : 0));
    return count;
}

static inline void umeshu_audio_observe(uint64_t samples, unsigned int underruns)
{
    atomic_fetch_add_explicit(&umeshu_audio_samples, samples, memory_order_relaxed);
    atomic_fetch_add_explicit(&umeshu_audio_underruns, underruns, memory_order_relaxed);
    atomic_fetch_add_explicit(&umeshu_audio_callbacks, 1, memory_order_release);
}

/* Send at most four cumulative reports per second, plus a final control-thread
 * snapshot. A dropped report is replaced by the next one. */
static inline void umeshu_audio_publish(int final)
{
    struct umeshu_diagnostic event = {0};
    struct timespec ts;
    uint64_t now, last;

    if (!umeshu_audio_measure() || !atomic_load_explicit(&umeshu_audio_callbacks, memory_order_acquire)) return;
    if (!final)
    {
        if (clock_gettime(CLOCK_MONOTONIC, &ts)) return;
        now = (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
        last = atomic_load_explicit(&umeshu_audio_last_report, memory_order_relaxed);
        if (now - last < 250 || !atomic_compare_exchange_strong_explicit(&umeshu_audio_last_report,
                &last, now, memory_order_relaxed, memory_order_relaxed)) return;
    }
    event.kind = UMESHU_DIAG_AUDIO_METRICS;
    event.address = atomic_load_explicit(&umeshu_audio_samples, memory_order_relaxed);
    event.flags = UMESHU_DIAGNOSTIC_AUDIO_UNDERRUNS;
    event.status = atomic_load_explicit(&umeshu_audio_underruns, memory_order_relaxed);
    umeshu_diagnostic_emit(&event);
}
#endif
