/* PS5 C library gaps, force-included into every PS5 source (tools/ps5_build.py -include). */
#pragma once
#include <time.h>

/* C11 timespec_get: the PS5's libc has clock_gettime but not this (the runtime's waits pass its
 * TIME_UTC times to cnd_timedwait, which counts on CLOCK_REALTIME, as C11 says) */
#ifndef TIME_UTC
#define TIME_UTC 1
static inline int timespec_get(struct timespec* ts, int base) {
    if (base != TIME_UTC || clock_gettime(CLOCK_REALTIME, ts) != 0) return 0;
    return base;
}
#endif
