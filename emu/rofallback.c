/*
 * LD_PRELOAD shim for emu/mirror.sh: Eden opens every NAND file read-write, which fails on a read-only drive (EROFS). Such an open is tried
 * again read-only. Writes to the drive stay impossible (the kernel refuses them).
 *   gcc -shared -fPIC -O2 -o rofallback.so emu/rofallback.c -ldl
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

typedef FILE *(*fopen_t)(const char *, const char *);

static FILE *open_with(const char *sym, const char *path, const char *mode) {
    fopen_t real = (fopen_t)dlsym(RTLD_NEXT, sym);
    FILE *f = real(path, mode);
    if (f == NULL && errno == EROFS && mode[0] == 'r' && strchr(mode, '+') != NULL)
        f = real(path, "rb");
    return f;
}

FILE *fopen(const char *path, const char *mode) { return open_with("fopen", path, mode); }
FILE *fopen64(const char *path, const char *mode) { return open_with("fopen64", path, mode); }
