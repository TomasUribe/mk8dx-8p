#include "files.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PATH 512
#define SIZE_LIMIT (32u << 20)

static void path_of(char* out, const char* root, const char* name) { snprintf(out, PATH, "%s" MOD_EXEFS "/%s", root, name); }

static int exists(const char* p) { struct stat s; return stat(p, &s) == 0; }

static uint32_t u32_at(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

/* one LZ4 block; 0 = malformed */
static int lz4(const uint8_t* in, size_t n, uint8_t* out, size_t cap) {
    size_t i = 0, o = 0;
    while (i < n) {
        uint8_t token = in[i++], b;
        size_t run = token >> 4;
        if (run == 15) do { if (i >= n) return 0; b = in[i++]; run += b; } while (b == 255);
        if (run > n - i || run > cap - o) return 0;
        memcpy(out + o, in + i, run);
        i += run; o += run;
        if (i == n) break;                 /* the last run has no match */
        if (n - i < 2) return 0;
        size_t back = in[i] | in[i + 1] << 8;
        i += 2;
        run = token & 15;
        if (run == 15) do { if (i >= n) return 0; b = in[i++]; run += b; } while (b == 255);
        run += 4;
        if (!back || back > o || run > cap - o) return 0;
        for (; run; run--, o++) out[o] = out[o - back];
    }
    return o == cap;
}

/* does the module's read-only data say "mk8dx-8p <number>"? 1 = ours, 0 = not ours, -1 = can't read it */
int mod_file_version(const char* path, char* version, size_t len) {
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    int result = -1;
    uint8_t *file = NULL, *ro = NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) goto done;
    if (size < 0x100 || size > (long)SIZE_LIMIT) { result = 0; goto done; }
    file = malloc(size);
    if (!file || fread(file, 1, size, f) != (size_t)size) goto done;
    result = 0;
    if (memcmp(file, "NSO0", 4)) goto done;
    uint32_t flags = u32_at(file + 0xC), off = u32_at(file + 0x20), raw = u32_at(file + 0x28), packed = u32_at(file + 0x64);
    if (!(flags & 2)) packed = raw;
    if (raw > SIZE_LIMIT || off > (uint32_t)size || packed > (uint32_t)size - off) goto done;
    ro = calloc(1, (size_t)raw + 1);
    if (!ro) { result = -1; goto done; }
    if (flags & 2) { if (!lz4(file + off, packed, ro, raw)) goto done; }
    else memcpy(ro, file + off, raw);
    static const char mark[] = "mk8dx-8p ";
    const size_t m = sizeof(mark) - 1;
    for (size_t i = 0; i + m < raw; i++) {
        if (ro[i] != 'm' || memcmp(ro + i, mark, m) || ro[i + m] < '0' || ro[i + m] > '9') continue;
        result = 1;
        if (version && len) {
            size_t k = 0;
            for (const uint8_t* c = ro + i + m; k + 1 < len && ((*c >= '0' && *c <= '9') || *c == '.' || (k && (*c == '-' || (*c >= 'a' && *c <= 'z')))); c++) version[k++] = *c;
            version[k] = 0;
        }
        break;
    }
done:
    free(ro); free(file); fclose(f);
    return result;
}

ModState mod_state(const char* root, char* version, size_t len) {
    char sdk[PATH], npdm[PATH], sdk_off[PATH], npdm_off[PATH];
    path_of(sdk, root, "subsdk9"); path_of(npdm, root, "main.npdm");
    path_of(sdk_off, root, "subsdk9.off"); path_of(npdm_off, root, "main.npdm.off");
    if (version && len) version[0] = 0;
    /* the active files count first: a new release unzipped while the mod was off leaves both sets, and the new one is on */
    if (exists(sdk)) {
        if (mod_file_version(sdk, version, len) != 1) return MOD_FOREIGN;
        return exists(npdm) ? MOD_ON : MOD_INCOMPLETE;
    }
    int have_sdk = exists(sdk_off), have_npdm = exists(npdm_off);
    if (!have_sdk && !have_npdm) return exists(npdm) ? MOD_FOREIGN : MOD_MISSING;
    if (have_sdk && mod_file_version(sdk_off, version, len) != 1) return MOD_FOREIGN;
    /* only main.npdm active: beside our own switched-off pair it is another mod's; without one, a switch was cut short (power loss) */
    if (exists(npdm)) return have_sdk && !have_npdm ? MOD_OFF : MOD_FOREIGN;
    return have_sdk && have_npdm ? MOD_OFF : MOD_INCOMPLETE;
}

/* rename over an older file of that name (FAT refuses that by itself) */
int file_move(const char* from, const char* to) {
    if (exists(to) && remove(to)) return errno ? errno : EIO;
    return rename(from, to) ? (errno ? errno : EIO) : 0;
}

int mod_set(const char* root, int on) {
    char sdk[PATH], npdm[PATH], sdk_off[PATH], npdm_off[PATH];
    path_of(sdk, root, "subsdk9"); path_of(npdm, root, "main.npdm");
    path_of(sdk_off, root, "subsdk9.off"); path_of(npdm_off, root, "main.npdm.off");
    ModState now = mod_state(root, NULL, 0);
    if (now == (on ? MOD_ON : MOD_OFF)) return 0;
    if (now != (on ? MOD_OFF : MOD_ON)) return EINVAL;
    /* the code never stands there without its npdm, not even if the console loses power in between: npdm first on, last off */
    const char *a = on ? npdm_off : sdk, *a2 = on ? npdm : sdk_off, *b = on ? sdk_off : npdm, *b2 = on ? sdk : npdm_off;
    int moved = !on || exists(a), e = moved ? file_move(a, a2) : 0;   /* a cut-short switch left main.npdm in place already */
    if (e) return e;
    e = file_move(b, b2);
    if (e && moved) rename(a2, a);
    return e;
}

#define CONFIG_LIMIT (64u << 10)
static const char Word[] = "redraw60";
#define WORD (sizeof(Word) - 1)

static int gap(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ','; }

/* the next redraw60 from i on that counts (no comment, a word of its own); n = none */
static size_t find_word(const char* t, size_t n, size_t i) {
    while (i < n) {
        if (t[i] == '#') { while (i < n && t[i] != '\n') i++; continue; }
        if (gap(t[i])) { i++; continue; }
        size_t from = i;
        while (i < n && !gap(t[i]) && t[i] != '#') i++;
        if (i - from == WORD && !memcmp(t + from, Word, WORD)) return from;
    }
    return n;
}

/* a line that is only "#redraw60": where its # is; n = none */
static size_t find_off(const char* t, size_t n) {
    for (size_t i = 0; i < n; i++) {
        size_t k = i;
        while (k < n && (t[k] == ' ' || t[k] == '\t')) k++;
        if (n - k > WORD && t[k] == '#' && !memcmp(t + k + 1, Word, WORD) && (k + 1 + WORD == n || t[k + 1 + WORD] == '\r' || t[k + 1 + WORD] == '\n')) return k;
        while (i < n && t[i] != '\n') i++;
    }
    return n;
}

static void config_paths(const char* root, char* path, char* next) {
    snprintf(path, PATH, "%s" MOD_CONFIG, root); snprintf(next, PATH, "%s" MOD_CONFIG ".new", root);
    if (!exists(path) && exists(next)) rename(next, path);   /* power lost between the two steps of fps60_set */
}

/* with room for one more line; NULL = can't */
static char* config_read(const char* path, size_t* n) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    char* t = malloc(CONFIG_LIMIT + 32);
    size_t got = t ? fread(t, 1, CONFIG_LIMIT + 1, f) : 0;
    int bad = ferror(f);
    fclose(f);
    if (!t || bad || got > CONFIG_LIMIT) { free(t); if (!errno) errno = EIO; return NULL; }
    *n = got;
    return t;
}

int fps60_get(const char* root) {
    char path[PATH], next[PATH];
    size_t n;
    config_paths(root, path, next);
    char* t = config_read(path, &n);
    if (!t) return -1;
    int on = find_word(t, n, 0) < n;
    free(t);
    return on;
}

int fps60_set(const char* root, int on) {
    char path[PATH], next[PATH];
    size_t n, i;
    config_paths(root, path, next);
    errno = 0;
    char* t = config_read(path, &n);
    if (!t) return errno ? errno : EIO;
    if (on && find_word(t, n, 0) == n) {
        if ((i = find_off(t, n)) < n) { memmove(t + i, t + i + 1, n - i - 1); n--; }
        else { if (n && t[n - 1] != '\n') t[n++] = '\n'; memcpy(t + n, "redraw60\n", WORD + 1); n += WORD + 1; }
    } else if (!on) {
        while ((i = find_word(t, n, 0)) < n) {
            size_t a = i, b = i + WORD;
            while (a && (t[a - 1] == ' ' || t[a - 1] == '\t')) a--;
            while (b < n && (t[b] == ' ' || t[b] == '\t')) b++;
            int alone = (!a || t[a - 1] == '\n') && (b == n || t[b] == '\r' || t[b] == '\n');
            if (alone && find_off(t, n) == n) { memmove(t + i + 1, t + i, n - i); t[i] = '#'; n++; }
            else memset(t + i, ' ', WORD);
        }
    }
    /* the new file is complete on the card before the old one goes */
    FILE* f = fopen(next, "wb");
    int e = f ? 0 : errno ? errno : EIO;
    if (f && fwrite(t, 1, n, f) != n) e = errno ? errno : EIO;
    if (f && fclose(f) && !e) e = errno ? errno : EIO;
    free(t);
    if (!e) e = file_move(next, path);
    if (e && exists(path)) remove(next);
    return e;
}
