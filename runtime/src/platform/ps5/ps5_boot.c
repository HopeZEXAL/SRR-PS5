/* PS5 boot trace: runs before every other static constructor and writes /data/srr-ps5/boot-trace.txt with
 * plain system calls (nothing buffered), so a start that dies before the game's own log exists, or before
 * the log is flushed, can still be followed. A crash signal is written there and to crash.log with the
 * faulting code's offset in the title (llvm-symbolizer on build/ps5/title/llvm-pie.elf). Same idea as
 * FRR-PS5's ps5/compat/ps5_boot_trace.c. */
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/ucontext.h>
#include <unistd.h>

int sceKernelDebugOutText(int channel, const char* text);
int backtrace(void** buffer, int size);
extern char __ehdr_start; /* the title's load address (lld) */
extern const char g_build_version[];

static int trace_fd = -1;
static int crash_fd = -1;

static void put(const char* text) {
    size_t n = strlen(text);
    if (trace_fd >= 0) (void)!write(trace_fd, text, n);
    if (crash_fd >= 0) (void)!write(crash_fd, text, n);
    sceKernelDebugOutText(0, text); /* klog, for anyone watching it */
}

static void put_hex(const char* label, uint64_t v) {
    char b[64];
    size_t n = strlen(label);
    memcpy(b, label, n);
    b[n++] = '0';
    b[n++] = 'x';
    for (int s = 60; s >= 0; s -= 4) b[n++] = "0123456789abcdef"[(v >> s) & 15];
    b[n++] = ' ';
    b[n] = 0;
    put(b);
}

/* main.c / render_vk.c call this at each start-up stage */
void ps5_boot_mark(const char* stage) {
    put("boot: ");
    put(stage);
    put("\n");
    if (trace_fd >= 0) fsync(trace_fd);
}

static void crashed(int sig, siginfo_t* info, void* context) {
    const ucontext_t* uc = (const ucontext_t*)context;
    const uint64_t base = (uint64_t)(uintptr_t)&__ehdr_start;
    const uint64_t pc = (uint64_t)uc->uc_mcontext.mc_rip;
    crash_fd = open("/data/srr-ps5/crash.log", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    put("CRASH (build ");
    put(g_build_version);
    put(")\n");
    put_hex("signal=", (uint64_t)sig);
    put_hex("fault_address=", (uint64_t)(uintptr_t)info->si_addr);
    put_hex("pc_offset=", pc - base);
    put("\n");
    const uint64_t sp = (uint64_t)uc->uc_mcontext.mc_rsp;
    put_hex("rsp=", sp);
    put_hex("rax=", (uint64_t)uc->uc_mcontext.mc_rax);
    put_hex("rdi=", (uint64_t)uc->uc_mcontext.mc_rdi);
    put_hex("rsi=", (uint64_t)uc->uc_mcontext.mc_rsi);
    put("\n");
    void* frames[24];
    int count = backtrace(frames, 24);
    for (int i = 0; i < count; i++) {
        put_hex("  frame_offset=", (uint64_t)(uintptr_t)frames[i] - base);
        put("\n");
    }
    /* return addresses on the stack (works when backtrace cannot unwind from the handler) */
    if (sp && !(sp & 7)) {
        const uint64_t* st = (const uint64_t*)(uintptr_t)sp;
        for (int i = 0; i < 96; i++)
            if (st[i] > base && st[i] - base < 0x8000000) {
                put_hex("  stack_code_offset=", st[i] - base);
                put("\n");
            }
    }
    if (trace_fd >= 0) fsync(trace_fd);
    if (crash_fd >= 0) {
        fsync(crash_fd);
        close(crash_fd);
        crash_fd = -1;
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

__attribute__((constructor(101))) static void boot_start(void) {
    mkdir("/data/srr-ps5", 0777);
    trace_fd = open("/data/srr-ps5/boot-trace.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    put("boot: first constructor, build ");
    put(g_build_version);
    put("\n");
    put_hex("boot: title_base=", (uint64_t)(uintptr_t)&__ehdr_start);
    put("\n");
    struct sigaction a;
    memset(&a, 0, sizeof a);
    a.sa_sigaction = crashed;
    a.sa_flags = SA_SIGINFO;
    sigemptyset(&a.sa_mask);
    const int sigs[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
    for (unsigned i = 0; i < sizeof sigs / sizeof sigs[0]; i++) sigaction(sigs[i], &a, 0);
    if (trace_fd >= 0) fsync(trace_fd);
}
