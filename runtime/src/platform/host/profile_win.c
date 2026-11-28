/* Sampling profiler for the desktop build (Windows), for finding the hot spots of the recompiled game
 * code and the runtime: SR_PROFILE=1 samples the instruction pointer of every thread that runs guest
 * code (registered by sched.c / main.c) about every millisecond; profile_dump() (the watchdog, or
 * exit) writes build/profile.txt as "offset-in-executable count" lines, which tools/profile_report.py
 * maps to functions with the linker map (build/host/sonicriders.map). SR_PROFILE_WINDOW=FROM,TO samples
 * only between those VI fields (e.g. one race); SR_PROFILE_OUT=path writes there instead (parallel
 * runs). Other platforms: no-ops. */
#include <stdio.h>
#include <stdlib.h>

#include "runtime.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <timeapi.h>

#define MAX_THREADS 64
#define BUCKETS (1u << 20)  /* hashed offsets */

static HANDLE g_threads[MAX_THREADS];
static volatile LONG g_nthreads;
static int g_on = -1;
static uintptr_t g_base, g_size;
static struct { uint32_t off, count; } g_hist[BUCKETS];
static volatile LONG64 g_samples;
static int g_outside;  /* SR_PROFILE=2 */
static uint32_t g_win_from, g_win_to = 0xFFFFFFFFu;  /* SR_PROFILE_WINDOW (VI fields) */

static int profiling(void) {
    if (g_on < 0) {
        const char* e = getenv("SR_PROFILE");
        g_on = e != NULL;
        g_outside = e && atoi(e) == 2;
        const char* w = getenv("SR_PROFILE_WINDOW");
        if (w) sscanf(w, "%u,%u", &g_win_from, &g_win_to);
    }
    return g_on;
}

void profile_register_thread(void) {
    if (!profiling()) return;
    HANDLE h;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, 0))
        return;
    LONG i = InterlockedIncrement(&g_nthreads) - 1;
    if (i < MAX_THREADS) g_threads[i] = h;
}

static void add(uint32_t off) {
    uint32_t k = (off * 2654435761u) & (BUCKETS - 1);
    for (uint32_t n = 0; n < BUCKETS; n++, k = (k + 1) & (BUCKETS - 1)) {
        if (g_hist[k].count == 0) g_hist[k].off = off;
        if (g_hist[k].off == off) {
            g_hist[k].count++;
            return;
        }
    }
}

static DWORD WINAPI sampler(LPVOID arg) {
    (void)arg;
    timeBeginPeriod(1);
    for (;;) {
        Sleep(1);
        uint32_t field = vi_field_count();
        if (field < g_win_from || field >= g_win_to) continue;
        LONG n = g_nthreads < MAX_THREADS ? g_nthreads : MAX_THREADS;
        for (LONG i = 0; i < n; i++) {
            HANDLE h = g_threads[i];
            if (SuspendThread(h) == (DWORD)-1) continue;
            CONTEXT ctx;
            ctx.ContextFlags = CONTEXT_FULL;
            if (GetThreadContext(h, &ctx)) {
                uintptr_t ip = (uintptr_t)ctx.Rip;
                if (ip >= g_base && ip < g_base + g_size) {  /* running in the executable */
                    add((uint32_t)(ip - g_base));
                    InterlockedIncrement64(&g_samples);
                } else if (g_outside) {
                    /* SR_PROFILE=2: time in Windows/C-library DLLs goes to the first executable frame
                     * that called it (tagged with the top bit), found by unwinding the stack */
                    for (int depth = 0; depth < 48; depth++) {
                        DWORD64 img;
                        PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(ctx.Rip, &img, NULL);
                        if (!fe) {  /* leaf function: the return address is at [rsp] */
                            ctx.Rip = *(DWORD64*)ctx.Rsp;
                            ctx.Rsp += 8;
                        } else {
                            void* hd;
                            DWORD64 est;
                            RtlVirtualUnwind(UNW_FLAG_NHANDLER, img, ctx.Rip, fe, &ctx, &hd, &est, NULL);
                        }
                        ip = (uintptr_t)ctx.Rip;
                        if (!ip) break;
                        if (ip >= g_base && ip < g_base + g_size) {
                            add((uint32_t)(ip - g_base) | 0x80000000u);
                            InterlockedIncrement64(&g_samples);
                            break;
                        }
                    }
                }
            }
            ResumeThread(h);
        }
    }
    return 0;
}

void profile_start(void) {
    if (!profiling()) return;
    HMODULE m = GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)m;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((uint8_t*)m + dos->e_lfanew);
    g_base = (uintptr_t)m;
    g_size = nt->OptionalHeader.SizeOfImage;
    CloseHandle(CreateThread(NULL, 0, sampler, NULL, 0, NULL));
    rt_log("[profile] sampling the game threads (SR_PROFILE)");
}

void profile_dump(void) {
    if (!profiling()) return;
    const char* out = getenv("SR_PROFILE_OUT");
    if (!out) out = "build/profile.txt";
    FILE* f = fopen(out, "w");
    if (!f) return;
    for (uint32_t k = 0; k < BUCKETS; k++)
        if (g_hist[k].count) fprintf(f, "%X %u\n", g_hist[k].off, g_hist[k].count);
    fclose(f);
    rt_log("[profile] %lld samples written to %s (tools/profile_report.py)", (long long)g_samples, out);
}
#elif defined(SR_PS5)
/* PS5 hitch profiler (2026-11-28): a thread samples g_ppc_cur_fn (the guest function entered last on the
 * game core, or a PROF_* tag, ppc.h) every millisecond into a 4 s ring; when a frame takes over 50 ms,
 * gx_render.c's [hitch] line is followed by the functions the game core was in during that frame. A sample
 * is charged to the last function entered, so it names a callee or the loop's own function: enough to see
 * which guest code a long frame went to. */
#include <time.h>
#include "ppc.h"
#define HP_RING 4096u
static struct { uint32_t fn, lr; uint64_t t; } g_hp[HP_RING];
static volatile uint32_t g_hp_n;

static int hp_thread(void* arg) {
    (void)arg;
    struct timespec ts = {0, 1000000};
    for (;;) {
        nanosleep(&ts, NULL);
        uint32_t fn = g_ppc_cur_fn, lr = fn >= 0xF0000000u ? 0 : g_ppc_cur_lr;
        uint32_t i = g_hp_n % HP_RING;
        g_hp[i].fn = fn;
        g_hp[i].lr = lr;
        g_hp[i].t = rt_ticks();
        __atomic_store_n(&g_hp_n, g_hp_n + 1, __ATOMIC_RELEASE);
    }
    return 0;
}

/* gx_render.c, after a [hitch] line: where the game core was since `since` (rt_ticks) */
void profile_hitch_report(uint64_t since) {
    static struct { uint32_t fn, lr, count; } top[64];
    int nt = 0;
    uint32_t total = 0, end = __atomic_load_n(&g_hp_n, __ATOMIC_ACQUIRE);
    for (uint32_t k = 0; k < HP_RING && k < end; k++) {
        uint32_t i = (end - 1 - k) % HP_RING;
        if (g_hp[i].t < since) break;
        total++;
        int j = 0;
        while (j < nt && !(top[j].fn == g_hp[i].fn && top[j].lr == g_hp[i].lr)) j++;
        if (j == nt) {
            if (nt == 64) continue;
            top[nt].fn = g_hp[i].fn;
            top[nt].lr = g_hp[i].lr;
            top[nt++].count = 0;
        }
        top[j].count++;
    }
    if (!total) return;
    char line[400];
    int n = snprintf(line, sizeof line, "[hitch]   game core (%u samples):", total);
    for (int r = 0; r < 6; r++) {
        int b = -1;
        for (int j = 0; j < nt; j++)
            if (top[j].count && (b < 0 || top[j].count > top[b].count)) b = j;
        if (b < 0) break;
        n += snprintf(line + n, sizeof line - n, " %08X<%08X %.0f%%", top[b].fn, top[b].lr, 100.0 * top[b].count / total);
        top[b].count = 0;
        if (n >= (int)sizeof line - 40) break;
    }
    rt_log("%s", line);
}

void profile_register_thread(void) {}
void profile_start(void) { rt_thread_start(hp_thread, NULL); }
void profile_dump(void) {}
#else
void profile_register_thread(void) {}
void profile_start(void) {}
void profile_dump(void) {}
#endif
