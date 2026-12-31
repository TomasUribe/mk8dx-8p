#include "update.h"
#include "files.h"
#include <ctype.h>
#include <errno.h>
#include <jansson.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define PATH 512
#define STAGE "mk8dx-8p/update"
#define READY STAGE "/ready"          /* written last: on or off, and the app's path */
#define DEFAULTS "config.default.txt" /* the release's settings as they came, to tell the player's changes from ours */

/* ---- SHA-256 (FIPS 180-4) ---- */
static uint32_t ror(uint32_t v, int n) { return v >> n | v << (32 - n); }
static void sha_block(uint32_t* h, const uint8_t* p) {
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, h, sizeof v);
    for (int i = 0; i < 64; i++) {
        uint32_t a = v[7] + (ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
        uint32_t b = (ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 7 * 4); v[4] += a; v[0] = a + b;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
}
void sha256_hex(const void* data, size_t n, char out[65]) {
    uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    const uint8_t* p = data;
    size_t left = n;
    for (; left >= 64; left -= 64, p += 64) sha_block(h, p);
    uint8_t end[128] = {0};
    if (left) memcpy(end, p, left);
    end[left] = 0x80;
    size_t m = left < 56 ? 64 : 128;
    for (int i = 0; i < 8; i++) end[m - 1 - i] = (uint64_t)n * 8 >> 8 * i;
    for (size_t i = 0; i < m; i += 64) sha_block(h, end + i);
    for (int i = 0; i < 8; i++) sprintf(out + 8 * i, "%08x", (unsigned)h[i]);
}

/* ---- versions and the list of releases ---- */
int upd_compare(const char* a, const char* b) {
    if (!*a || !*b) return !!*a - !!*b;
    for (int i = 0; i < 3; i++) {
        char *ea, *eb;
        unsigned long x = strtoul(a, &ea, 10), y = strtoul(b, &eb, 10);
        if (x != y) return x < y ? -1 : 1;
        a = *ea == '.' ? ea + 1 : ea; b = *eb == '.' ? eb + 1 : eb;
    }
    if (!*a || !*b) return !*a - !*b;   /* a release is newer than its betas */
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            unsigned long x = strtoul(a, (char**)&a, 10), y = strtoul(b, (char**)&b, 10);
            if (x != y) return x < y ? -1 : 1;
        } else if (*a != *b) return *a < *b ? -1 : 1;
        else a++, b++;
    }
    return !!*a - !!*b;
}

static int version_ok(const char* v) {
    if (!isdigit((unsigned char)*v) || strlen(v) >= sizeof(((Release*)0)->version)) return 0;
    for (; *v; v++) if (!isdigit((unsigned char)*v) && *v != '.' && *v != '-' && !(*v >= 'a' && *v <= 'z')) return 0;
    return 1;
}

int upd_pick(const char* json, size_t n, const char* installed, const char* channel, Release* out) {
    json_t* list = json_loadb(json, n, 0, NULL);
    if (!json_is_array(list)) { json_decref(list); return -1; }
    int found = 0, betas = strchr(channel, '-') != NULL;
    size_t i, k;
    json_t *r, *a;
    json_array_foreach(list, i, r) {
        const char* tag = json_string_value(json_object_get(r, "tag_name"));
        if (!tag || tag[0] != 'v' || !version_ok(tag + 1) || !json_is_false(json_object_get(r, "draft"))) continue;
        const char* v = tag + 1;
        if (!betas && (strchr(v, '-') || !json_is_false(json_object_get(r, "prerelease")))) continue;
        if (upd_compare(v, found ? out->version : installed) <= 0) continue;
        char url[256];
        snprintf(url, sizeof url, UPD_FROM "v%s/mk8dx-8p-%s.zip", v, v);   /* only the project's own file, whatever else the list says */
        json_array_foreach(json_object_get(r, "assets"), k, a) {
            const char *u = json_string_value(json_object_get(a, "browser_download_url")), *d = json_string_value(json_object_get(a, "digest"));
            json_int_t size = json_integer_value(json_object_get(a, "size"));
            if (!u || strcmp(u, url) || !d || strncmp(d, "sha256:", 7) || strlen(d) != 71 || size <= 0 || size > UPD_ZIP_LIMIT) continue;
            strcpy(out->version, v); strcpy(out->url, url); strcpy(out->sha256, d + 7);
            out->size = size;
            found = 1;
        }
    }
    json_decref(list);
    return found;
}

/* ---- the settings file ---- */
static int gap(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ','; }
/* the next word that counts, from *p on; 0 = none */
static size_t word(const char** p, const char** w) {
    const char* t = *p;
    for (;;) {
        while (*t && gap(*t)) t++;
        if (*t != '#') break;
        while (*t && *t != '\n') t++;
    }
    *w = t;
    while (*t && !gap(*t) && *t != '#') t++;
    *p = t;
    return t - *w;
}
/* the word itself, or (key) one that sets the same thing: block=3, block=4 */
static const char* has(const char* text, const char* w, size_t n, int key) {
    if (key) { const char* e = memchr(w, '=', n); if (e) n = e - w + 1; else key = 0; }
    const char* o;
    for (size_t m; (m = word(&text, &o));) if ((key ? m >= n : m == n) && !memcmp(o, w, n)) return o;
    return NULL;
}
static int is_fps(const char* w, size_t n) { return n == 8 && !memcmp(w, "redraw60", 8); }

/* the same text but for the 60 fps line, which the app switches */
static int untouched(const char* a, const char* b) {
    while (*a || *b) {
        size_t n = strcspn(a, "\r\n"), m = strcspn(b, "\r\n");
        int fa = is_fps(a + (*a == '#'), n - (*a == '#')), fb = is_fps(b + (*b == '#'), m - (*b == '#'));
        if (!(fa && fb) && (n != m || memcmp(a, b, n))) return 0;
        a += n; b += m;
        a += *a == '\r'; b += *b == '\r'; a += *a == '\n'; b += *b == '\n';
    }
    return 1;
}

char* upd_config(const char* user, const char* before, const char* now) {
    size_t n = strlen(user), size = n + strlen(now) * 2 + 128, len, m;
    char* out = malloc(size);
    if (!out) return NULL;
    const char *p, *w;
    if (!before) return strcpy(out, user);
    if (untouched(user, before)) {   /* never edited: the new file as it is, with their 60 fps setting */
        strcpy(out, now);
        int on = has(user, "redraw60", 8, 0) != NULL;
        if (on && !has(out, "redraw60", 8, 0)) {
            for (char* l = out; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
                if (*l == '#' && is_fps(l + 1, strcspn(l + 1, "\r\n"))) { memmove(l, l + 1, strlen(l)); return out; }
            strcat(out, "\nredraw60\n");
        }
        return out;
    }
    strcpy(out, user);
    /* dropped by the release */
    for (p = before; (m = word(&p, &w));) {
        if (has(now, w, m, 0) || is_fps(w, m)) continue;
        const char* old;
        while ((old = has(out, w, m, 0))) memset(out + (old - out), ' ', m);
    }
    /* new in the release, and not something the player has set themselves */
    int head = 0;
    len = strlen(out);
    for (p = now; (m = word(&p, &w));) {
        if (has(before, w, m, 0) || has(out, w, m, 1) || is_fps(w, m)) continue;
        if (!head) { len += sprintf(out + len, "%s# added by an update\n", len && out[len - 1] != '\n' ? "\n" : ""); head = 1; }
        memcpy(out + len, w, m); len += m; out[len++] = '\n'; out[len] = 0;
    }
    return out;
}

/* ---- files ---- */
static char* read_all(const char* path, size_t limit, size_t* n) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* t = size >= 0 && (size_t)size <= limit ? malloc((size_t)size + 1) : NULL;
    if (t && fread(t, 1, size, f) != (size_t)size) { free(t); t = NULL; }
    fclose(f);
    if (t) { t[size] = 0; if (n) *n = size; }
    return t;
}
/* written, and read back from the card */
static int write_all(const char* path, const void* data, size_t n) {
    errno = 0;
    FILE* f = fopen(path, "wb");
    int ok = f && fwrite(data, 1, n, f) == n;
    if (f && fclose(f)) ok = 0;
    if (ok) {
        size_t m = 0;
        char* back = read_all(path, n, &m);
        ok = back && m == n && !memcmp(back, data, n);
        free(back);
    }
    if (!ok && !errno) errno = EIO;
    return ok;
}
static int make_dirs(const char* root, const char* dir) {
    char p[PATH];
    size_t base = strlen(root);
    snprintf(p, sizeof p, "%s%s", root, dir);
    for (char* c = p + base;; c++) {
        if (*c != '/' && *c) continue;
        char was = *c;
        *c = 0;
        struct stat s;
        if (stat(p, &s) && mkdir(p, 0777) && errno != EEXIST) return 0;
        *c = was;
        if (!was) return 1;
    }
}
static int stage_file(const char* root, const char* name, const void* data, size_t n) {
    char p[PATH];
    snprintf(p, sizeof p, "%s" STAGE "/%s", root, name);
    return write_all(p, data, n);
}

/* ---- the zip ---- */
static uint32_t le(const uint8_t* p, int n) { uint32_t v = 0; while (n--) v = v << 8 | p[n]; return v; }

typedef struct { char name[128]; uint8_t* data; size_t size; } Entry;   /* data has a 0 behind it */

/* 1 = got one, 0 = no more, -1 = damaged. *at: where to go on (0 at first) */
static int zip_next(const uint8_t* z, size_t n, size_t* at, Entry* e) {
    if (n < 22) return -1;
    size_t end = n - 22;
    while (le(z + end, 4) != 0x06054b50) if (!end-- || n - end > 22 + 65535) return -1;
    size_t dir = le(z + end + 16, 4), stop = dir + (size_t)le(z + end + 12, 4), i = *at ? *at : dir;
    if (stop > end || i > stop) return -1;
    if (i == stop) return 0;
    if (stop - i < 46 || le(z + i, 4) != 0x02014b50) return -1;
    unsigned flags = le(z + i + 8, 2), how = le(z + i + 10, 2), name = le(z + i + 28, 2);
    size_t packed = le(z + i + 20, 4), size = le(z + i + 24, 4), local = le(z + i + 42, 4), next = i + 46 + name + le(z + i + 30, 2) + le(z + i + 32, 2);
    if (next > stop || name >= sizeof e->name || (flags & 1) || size > UPD_ZIP_LIMIT || local > dir || dir - local < 30 || le(z + local, 4) != 0x04034b50) return -1;
    memcpy(e->name, z + i + 46, name); e->name[name] = 0;
    if (strlen(e->name) != name) return -1;
    size_t from = local + 30 + le(z + local + 26, 2) + le(z + local + 28, 2);
    if (from > dir || packed > dir - from || (how != 0 && how != 8) || (how == 0 && packed != size)) return -1;
    if (!(e->data = malloc(size + 1))) return -1;
    if (how == 0) memcpy(e->data, z + from, size);
    else {
        z_stream s = { .next_in = (Bytef*)z + from, .avail_in = packed, .next_out = e->data, .avail_out = size + 1 };
        int ok = inflateInit2(&s, -MAX_WBITS) == Z_OK && inflate(&s, Z_FINISH) == Z_STREAM_END && s.total_out == size;
        inflateEnd(&s);
        if (!ok) { free(e->data); return -1; }
    }
    if (crc32(0, e->data, size) != le(z + i + 16, 4)) { free(e->data); return -1; }
    e->data[size] = 0; e->size = size;
    *at = next;
    return 1;
}

static void clear_stage(const char* root) {
    static const char* N[] = { "ready", "subsdk9", "main.npdm", "mk8dx-8p.nro", "config.txt", DEFAULTS, "README.txt", "LICENSE.txt" };   /* ready goes first */
    char p[PATH];
    for (size_t i = 0; i < sizeof N / sizeof *N; i++) { snprintf(p, sizeof p, "%s" STAGE "/%s", root, N[i]); remove(p); }
    snprintf(p, sizeof p, "%s" STAGE, root); rmdir(p);
}

UpdResult upd_stage(const char* root, const void* zip, size_t n, const Release* r, const char* app) {
    char hex[65], p[PATH], q[PATH], v[32];
    sha256_hex(zip, n, hex);
    if (n != r->size || strcmp(hex, r->sha256)) return UPD_DAMAGED;
    ModState state = mod_state(root, NULL, 0);
    if (state == MOD_FOREIGN) return UPD_FOREIGN;
    clear_stage(root);
    if (!make_dirs(root, STAGE)) return UPD_CARD;

    UpdResult result = UPD_OK;
    Entry e;
    size_t at = 0;
    int got, have = 0;
    char* now = NULL;
    while (result == UPD_OK && (got = zip_next(zip, n, &at, &e))) {
        if (got < 0) { result = UPD_DAMAGED; break; }
        const char* name = strrchr(e.name, '/');
        if (name && !name[1]) { free(e.data); continue; }   /* a folder */
        if (!strcmp(e.name, MOD_EXEFS "/subsdk9")) have |= 1;
        else if (!strcmp(e.name, MOD_EXEFS "/main.npdm")) have |= 2;
        else if (!strcmp(e.name, "switch/mk8dx-8p.nro")) { have |= 4; if (e.size < 0x80 || memcmp(e.data + 0x10, "NRO0", 4)) result = UPD_DAMAGED; }
        else if (!strcmp(e.name, "mk8dx-8p/config.txt")) { have |= 8; free(now); now = (char*)e.data; if (strlen(now) != e.size) result = UPD_DAMAGED; continue; }
        else if (strcmp(e.name, "mk8dx-8p/" DEFAULTS) && strcmp(e.name, "mk8dx-8p/README.txt") && strcmp(e.name, "mk8dx-8p/LICENSE.txt")) result = UPD_MANUAL;
        if (result == UPD_OK && !stage_file(root, name + 1, e.data, e.size)) result = UPD_CARD;
        free(e.data);
    }
    if (result == UPD_OK && have != 15) result = UPD_DAMAGED;
    if (result == UPD_OK) {
        snprintf(p, sizeof p, "%s" STAGE "/subsdk9", root);
        if (mod_file_version(p, v, sizeof v) != 1 || strcmp(v, r->version)) result = UPD_DAMAGED;
    }
    if (result == UPD_OK) {
        fps60_get(root);   /* (finishes a change of the settings that was cut off) */
        snprintf(p, sizeof p, "%s" MOD_CONFIG, root); snprintf(q, sizeof q, "%smk8dx-8p/" DEFAULTS, root);
        struct stat s;
        int there = !stat(p, &s);
        char *user = there ? read_all(p, 64u << 10, NULL) : NULL, *before = read_all(q, 64u << 10, NULL);
        char* merged = user ? upd_config(user, before, now) : NULL;
        const char* text = merged ? merged : there ? NULL : now;   /* a settings file that can't be read stays */
        if ((text && !stage_file(root, "config.txt", text, strlen(text))) || !stage_file(root, DEFAULTS, now, strlen(now))) result = UPD_CARD;
        free(user); free(before); free(merged);
    }
    free(now);
    if (result == UPD_OK) {
        snprintf(q, sizeof q, "%s" MOD_EXEFS "/subsdk9.off", root); snprintf(v, sizeof v, "%s", state == MOD_OFF || (state == MOD_INCOMPLETE && !access(q, F_OK)) ? "off" : "on");
        snprintf(p, sizeof p, "%s\n%s\n", v, app);
        if (!stage_file(root, "ready", p, strlen(p))) result = UPD_CARD;
    }
    if (result != UPD_OK) { int e2 = errno; clear_stage(root); errno = e2; }
    return result;
}

int upd_apply(const char* root) {
    char p[PATH], from[PATH], to[PATH], app[256], dir[256];
    struct stat s;
    snprintf(p, sizeof p, "%s" READY, root);
    char* ready = read_all(p, PATH, NULL);
    if (!ready) {
        snprintf(p, sizeof p, "%s" STAGE, root);
        if (!stat(p, &s)) clear_stage(root);   /* cut off before it was complete */
        return 0;
    }
    char on[8];
    int ok = sscanf(ready, "%7[^\n]\n%255[^\n]", on, app) == 2 && (!strcmp(on, "on") || !strcmp(on, "off")) && ready[strlen(ready) - 1] == '\n';
    free(ready);
    if (!ok) { clear_stage(root); return 0; }
    const char* off = strcmp(on, "on") ? ".off" : "";
    struct { const char *name, *dir, *as, *end; } M[] = {   /* the app itself last: it is what finishes a cut-off update */
        { "main.npdm", MOD_EXEFS "/", "main.npdm", off }, { "subsdk9", MOD_EXEFS "/", "subsdk9", off }, { "config.txt", "mk8dx-8p/", "config.txt", "" }, { DEFAULTS, "mk8dx-8p/", DEFAULTS, "" },
        { "README.txt", "mk8dx-8p/", "README.txt", "" }, { "LICENSE.txt", "mk8dx-8p/", "LICENSE.txt", "" }, { "mk8dx-8p.nro", "", app, "" } };
    if (!make_dirs(root, MOD_EXEFS)) return -1;
    snprintf(dir, sizeof dir, "%s", app);
    char* slash = strrchr(dir, '/');
    if (slash) { *slash = 0; if (!make_dirs(root, dir)) return -1; }
    for (size_t i = 0; i < sizeof M / sizeof *M; i++) {
        snprintf(from, sizeof from, "%s" STAGE "/%s", root, M[i].name);
        if (stat(from, &s)) continue;   /* went in before the power was lost, or there was none */
        snprintf(to, sizeof to, "%s%s%s%s", root, M[i].dir, M[i].as, M[i].end);
        errno = 0;
        int e = file_move(from, to);
        if (e) { errno = e; return -1; }
    }
    clear_stage(root);
    return 1;
}
