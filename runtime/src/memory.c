/* Guest memory: a reserved window indexed by guest physical address (ppc.h). Only MEM1 and the
 * locked cache are backed. Host: VirtualAlloc / mmap. Switch: the platform layer will map heap pages
 * into a code-memory reservation, as SwitchWakerHD does (platform/switch). */
#include <errno.h>
#include <string.h>

#include "runtime.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__SWITCH__)
#include <sys/mman.h>
#endif

uint8_t* ppc_mem_base_var;

#define WINDOW_SIZE (LOCKED_CACHE_PHYS + LOCKED_CACHE_SIZE)

#ifdef SR_PS5
/* PS5: a title's anonymous mmap draws on its small flexible-memory budget (448 MiB on the test console) and
 * refused the 512 MiB window (errno 12, build 3). As FRR-PS5 (src/ps5_virtual_memory.h): address space from
 * sceKernelReserveVirtualRange at 0x10_0000_0000 (outside RADV's GPU window), the two backed ranges from the
 * direct-memory pool, mapped read-write over the reservation and zeroed. Direct memory comes in 64 KiB units. */
int32_t sceKernelReserveVirtualRange(void** address, size_t length, int flags, size_t alignment);
int32_t sceKernelAllocateDirectMemory(int64_t search_start, int64_t search_end, size_t length, size_t alignment,
                                      int memory_type, int64_t* physical_start);
int32_t sceKernelMapDirectMemory(void** address, size_t length, int protection, int flags, int64_t direct_start,
                                 size_t alignment);
int64_t sceKernelGetDirectMemorySize(void);
#define PS5_PAGE 0x10000ull
#define PS5_UP(x) (((x) + PS5_PAGE - 1) & ~(PS5_PAGE - 1))

static void ps5_back(uint8_t* at, size_t len, const char* what) {
    len = PS5_UP(len);
    int64_t direct = 0;
    int32_t r = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), len, PS5_PAGE, 12 /* CPU */, &direct);
    if (r) rt_fatal("cannot allocate direct memory for %s (%zu bytes, 0x%08X)", what, len, (unsigned)r);
    void* m = at;
    r = sceKernelMapDirectMemory(&m, len, 0x03 /* read, write */, 0x10 /* fixed */, direct, PS5_PAGE);
    if (r || m != at) rt_fatal("cannot map %s at %p (0x%08X, got %p)", what, (void*)at, (unsigned)r, m);
    memset(at, 0, len);  /* direct memory is not zeroed */
}

static uint8_t* ps5_mem_window(void) {
    void* at = (void*)0x1000000000ull;
    int32_t r = sceKernelReserveVirtualRange(&at, PS5_UP(WINDOW_SIZE), 0, PS5_PAGE);
    if (r) rt_fatal("cannot reserve the guest window (sceKernelReserveVirtualRange 0x%08X)", (unsigned)r);
    BOOT_MARK("mem: window reserved");
    uint8_t* w = at;
    ps5_back(w, GUEST_RAM_SIZE, "guest RAM");
    ps5_back(w + LOCKED_CACHE_PHYS, LOCKED_CACHE_SIZE, "the locked cache");
    BOOT_MARK("mem: guest RAM and locked cache backed");
    return w;
}
#endif

#ifndef __SWITCH__
void mem_init(void) {
#ifdef _WIN32
    uint8_t* w = VirtualAlloc(NULL, WINDOW_SIZE, MEM_RESERVE, PAGE_NOACCESS);
    if (!w) rt_fatal("cannot reserve the guest window");
    if (!VirtualAlloc(w, GUEST_RAM_SIZE, MEM_COMMIT, PAGE_READWRITE) ||
        !VirtualAlloc(w + LOCKED_CACHE_PHYS, LOCKED_CACHE_SIZE, MEM_COMMIT, PAGE_READWRITE))
        rt_fatal("cannot back guest memory");
#elif defined(SR_PS5)
    uint8_t* w = ps5_mem_window();
#else
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif
    uint8_t* w = mmap(NULL, WINDOW_SIZE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (w == MAP_FAILED) rt_fatal("cannot reserve the guest window (errno %d)", errno);
    if (mprotect(w, GUEST_RAM_SIZE, PROT_READ | PROT_WRITE) ||
        mprotect(w + LOCKED_CACHE_PHYS, LOCKED_CACHE_SIZE, PROT_READ | PROT_WRITE))
        rt_fatal("cannot back guest memory");
#endif
    ppc_mem_base_var = w;
    rt_log("[mem] guest window at %p (MEM1 %u MiB + locked cache)", (void*)w, MEM1_SIZE >> 20);
}
#endif

void mem_write_bytes(uint32_t ea, const void* src, size_t n) { memcpy(mem_phys(ea), src, n); }
void mem_read_bytes(uint32_t ea, void* dst, size_t n) { memcpy(dst, mem_phys(ea), n); }
