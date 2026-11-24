/* PS5: a title cannot change its working folder (chdir into /data/srr-ps5 is refused; FRR-PS5 found the
 * same: absolute paths only), but the runtime opens everything by relative name (sonicriders.log, saves/,
 * baserom/, mods/, env.txt, vk_pipeline_cache.bin ...). ps5/link_title.sh links with --wrap for each file
 * function below, so every caller (the runtime, SDL, RADV) gets relative paths under /data/srr-ps5. */
#include <dirent.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SRR_ROOT "/data/srr-ps5"

/* path made absolute in buf (relative ones under SRR_ROOT, "./" dropped); absolute ones as they are */
static const char* fix(const char* path, char* buf, size_t n) {
    if (!path || path[0] == '/') return path;
    while (path[0] == '.' && path[1] == '/') path += 2;
    if (!strcmp(path, ".") || !path[0]) return SRR_ROOT;
    snprintf(buf, n, SRR_ROOT "/%s", path);
    return buf;
}
#define FIX(p) char b_##p[1024]; p = fix(p, b_##p, sizeof b_##p)

FILE* __real_fopen(const char*, const char*);
FILE* __wrap_fopen(const char* path, const char* mode) { FIX(path); return __real_fopen(path, mode); }

FILE* __real_freopen(const char*, const char*, FILE*);
FILE* __wrap_freopen(const char* path, const char* mode, FILE* f) { FIX(path); return __real_freopen(path, mode, f); }

int __real_open(const char*, int, ...);
int __wrap_open(const char* path, int flags, ...) {
    int mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    FIX(path);
    return __real_open(path, flags, mode);
}

DIR* __real_opendir(const char*);
DIR* __wrap_opendir(const char* path) { FIX(path); return __real_opendir(path); }

int __real_mkdir(const char*, mode_t);
int __wrap_mkdir(const char* path, mode_t mode) { FIX(path); return __real_mkdir(path, mode); }

int __real_stat(const char*, struct stat*);
int __wrap_stat(const char* path, struct stat* st) { FIX(path); return __real_stat(path, st); }

int __real_remove(const char*);
int __wrap_remove(const char* path) { FIX(path); return __real_remove(path); }

int __real_unlink(const char*);
int __wrap_unlink(const char* path) { FIX(path); return __real_unlink(path); }

int __real_rmdir(const char*);
int __wrap_rmdir(const char* path) { FIX(path); return __real_rmdir(path); }

int __real_rename(const char*, const char*);
int __wrap_rename(const char* from, const char* to) {
    FIX(from);
    FIX(to);
    return __real_rename(from, to);
}
