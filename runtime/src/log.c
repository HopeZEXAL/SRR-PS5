/* Logging to stderr (on the Switch a file on the SD card, fully buffered: platform_switch.c).
 * The buffer is flushed at most once a second, on fatal errors and at exit: flushing every line
 * to the SD card made bursts of log lines (a save logged per card command) freeze the game. */
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "runtime.h"

#ifdef __ANDROID__
#include <android/log.h>
#endif

#ifdef SR_PS5
/* PS5 (2026-11-28): the game thread never writes the log file. Once the log in /data passed about 5 MB,
 * each once-a-second flush took 0.6-0.85 s and froze the game for it (frames of 800 ms, ~17 minutes into a
 * session with SR_DVDLOG's lines). rt_log now copies the line into a 2 MB ring; a thread writes the ring to
 * the file every 200 ms. A full ring drops lines (counted in the log) instead of waiting. */
#include <pthread.h>
#include <string.h>
#include <time.h>
#define LOG_RING (2u << 20)
static char g_ring[LOG_RING];
static size_t g_rhead, g_rtail;  /* bytes written into / taken from the ring, since start */
static unsigned g_rdropped;
static int g_rthread;            /* 1 the writer runs, -1 it could not start (write directly) */
static pthread_mutex_t g_rlock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_wlock = PTHREAD_MUTEX_INITIALIZER;  /* one writer to the file at a time */

static void ring_put(const char* s, size_t n) {
    for (size_t i = 0; i < n;) {
        size_t at = g_rhead % LOG_RING, k = LOG_RING - at;
        if (k > n - i) k = n - i;
        memcpy(g_ring + at, s + i, k);
        g_rhead += k;
        i += k;
    }
}

static void log_drain(void) {
    static char out[256 << 10];
    pthread_mutex_lock(&g_wlock);
    for (;;) {
        pthread_mutex_lock(&g_rlock);
        if (g_rdropped && LOG_RING - (g_rhead - g_rtail) >= 80) {
            char note[80];
            int k = snprintf(note, sizeof note, "[log] %u lines dropped (the file writes fell behind)\n", g_rdropped);
            ring_put(note, (size_t)k);
            g_rdropped = 0;
        }
        size_t n = g_rhead - g_rtail;
        if (n > sizeof out) n = sizeof out;
        for (size_t i = 0; i < n;) {
            size_t at = (g_rtail + i) % LOG_RING, k = LOG_RING - at;
            if (k > n - i) k = n - i;
            memcpy(out + i, g_ring + at, k);
            i += k;
        }
        g_rtail += n;
        pthread_mutex_unlock(&g_rlock);
        if (!n) break;
        fwrite(out, 1, n, stderr);
    }
    fflush(stderr);
    pthread_mutex_unlock(&g_wlock);
}

static void* log_thread(void* arg) {
    (void)arg;
    struct timespec ts = {0, 200000000};
    for (;;) {
        nanosleep(&ts, NULL);
        log_drain();
    }
    return NULL;
}

void rt_log(const char* fmt, ...) {
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
    line[n++] = '\n';
    pthread_mutex_lock(&g_rlock);
    if (!g_rthread) {
        pthread_t t;
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
        g_rthread = pthread_create(&t, &a, log_thread, NULL) == 0 ? 1 : -1;
        if (g_rthread > 0) atexit(log_drain);
    }
    if (g_rthread < 0) {  /* no writer thread: as before, straight to the file */
        pthread_mutex_unlock(&g_rlock);
        fwrite(line, 1, (size_t)n, stderr);
        return;
    }
    size_t room = LOG_RING - (g_rhead - g_rtail);
    if (room >= (size_t)n) ring_put(line, (size_t)n);
    else g_rdropped++;
    pthread_mutex_unlock(&g_rlock);
}
void rt_log_flush(void) {
    if (g_rthread > 0) log_drain();
    else fflush(stderr);
}
#else
void rt_log_flush(void) { fflush(stderr); }
void rt_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
#ifdef __ANDROID__
    {   /* also to logcat (tag "sonicriders"): adb logcat follows the game live */
        char buf[1024];
        va_list ap2;
        va_copy(ap2, ap);
        vsnprintf(buf, sizeof buf, fmt, ap2);
        va_end(ap2);
        __android_log_write(ANDROID_LOG_INFO, "sonicriders", buf);
    }
#elif defined(SR_IOS)
    {   /* stderr is the log file in Documents (platform_host.c); stdout reaches the Mac live
         * (tools/ios_run.py run: devicectl --console); flushed with the log below */
        va_list ap2;
        va_copy(ap2, ap);
        vfprintf(stdout, fmt, ap2);
        va_end(ap2);
        fputc('\n', stdout);
    }
#endif
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    static _Atomic uint64_t last;
    static int sync = -1;  /* SR_LOGSYNC: flush every line (finding where a hang stops) */
    if (sync < 0) sync = getenv("SR_LOGSYNC") != NULL;
    uint64_t now = rt_ticks();
    if (sync || now - atomic_load(&last) >= 40500000ull) {
        atomic_store(&last, now);
        fflush(stderr);
#ifdef SR_IOS
        fflush(stdout);
#endif
    }
}
#endif

_Noreturn void rt_fatal(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
#ifdef __ANDROID__
    {
        char buf[1024];
        va_list ap2;
        va_copy(ap2, ap);
        vsnprintf(buf, sizeof buf, fmt, ap2);
        va_end(ap2);
        __android_log_print(ANDROID_LOG_FATAL, "sonicriders", "FATAL: %s", buf);
    }
#endif
#ifdef SR_PS5
    {
        char buf[1024] = "FATAL: ";
        va_list ap2;
        va_copy(ap2, ap);
        vsnprintf(buf + 7, sizeof buf - 7, fmt, ap2);
        va_end(ap2);
        BOOT_MARK(buf);  /* the boot trace keeps it even when the log could not be opened */
    }
    if (g_rthread > 0) log_drain();  /* what rt_log has queued, before the fatal line */
#endif
#ifdef SR_IOS
    {
        va_list ap2;
        va_copy(ap2, ap);
        fputs("FATAL: ", stdout);
        vfprintf(stdout, fmt, ap2);
        va_end(ap2);
        fputc('\n', stdout);
        fflush(stdout);
    }
#endif
    fputs("FATAL: ", stderr);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
    abort();
}
