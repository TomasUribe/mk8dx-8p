/* The app's updater on the PC. update_test <release.zip> <its version> <tmpdir/>: everything but the network. update_test net <tmpdir/> <installed version>: GitHub for real. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../app/source/files.h"
#include "../app/source/net.h"
#include "../app/source/update.h"

static int s_Bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); s_Bad++; } } while (0)

/* the power goes at the s_Cut-th change on the card (-1: never) */
static int s_Cut = -1;
int __real_rename(const char*, const char*); int __real_remove(const char*);
static void step(void) { if (s_Cut >= 0 && s_Cut-- == 0) _exit(77); }
int __wrap_rename(const char* a, const char* b) {
    step();
    struct stat s;
    if (!stat(b, &s)) { errno = EEXIST; return -1; }   /* as on FAT */
    return __real_rename(a, b);
}
int __wrap_remove(const char* p) { step(); return __real_remove(p); }

static char R[256];
static int sh(const char* f, const char* a, const char* b) { char c[2000]; snprintf(c, sizeof c, f, R, a, b); return system(c); }
static char* slurp(const char* p, size_t* n) {
    FILE* f = fopen(p, "rb"); if (!f) { perror(p); exit(1); }
    fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f);
    char* d = malloc(*n + 1); if (fread(d, 1, *n, f) != *n) exit(1);
    d[*n] = 0; fclose(f); return d;
}

static void versions(void) {
    const char* up[] = { "", "0.12.0", "0.12.1", "0.13.0-beta.2", "0.13.0-beta.9", "0.13.0-beta.10", "0.13.0-beta.11", "0.13.0", "0.13.1-beta.1", "0.13.1", "0.20.0", "1.0.0" };
    int n = sizeof up / sizeof *up;
    for (int i = 0; i < n; i++) for (int k = 0; k < n; k++) CHECK(upd_compare(up[i], up[k]) == (i > k) - (i < k));
    char h[65];
    sha256_hex("", 0, h); CHECK(!strcmp(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, h); CHECK(!strcmp(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
}

#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
static void entry(char* o, const char* v, const char* pre, const char* draft, const char* host, const char* digest) {
    sprintf(o + strlen(o), "%s{\"tag_name\":\"v%s\",\"prerelease\":%s,\"draft\":%s,\"body\":\"\\\"tag_name\\\": \\\"v9.9.9\\\"\",\"assets\":[{\"name\":\"x\",\"size\":1000,\"digest\":%s,"
            "\"browser_download_url\":\"https://%s/TomasUribe/mk8dx-8p/releases/download/v%s/mk8dx-8p-%s.zip\"}]}", o[1] ? "," : "", v, pre, draft, digest, host, v, v);
}
static void list(void) {
    char j[8000] = "["; Release r;
    entry(j, "0.13.0-beta.9", "true", "false", "github.com", "\"sha256:" SHA "\""); entry(j, "0.13.0-beta.12", "true", "false", "github.com", "\"sha256:" SHA "\"");
    entry(j, "0.13.0-beta.13", "true", "true", "github.com", "\"sha256:" SHA "\""); entry(j, "0.13.0-beta.14", "true", "false", "example.com", "\"sha256:" SHA "\"");
    entry(j, "0.13.0-beta.15", "true", "false", "github.com", "null"); entry(j, "0.12.1", "false", "false", "github.com", "\"sha256:" SHA "\"");
    entry(j, "0.12.0", "false", "false", "github.com", "\"sha256:" SHA "\""); entry(j, "../../x", "false", "false", "github.com", "\"sha256:" SHA "\"");
    strcat(j, "]");
    #define PICK(i, c) upd_pick(j, strlen(j), i, c, &r)
    CHECK(PICK("0.13.0-beta.11", "0.13.0-beta.11") == 1 && !strcmp(r.version, "0.13.0-beta.12") && r.size == 1000 && !strcmp(r.sha256, SHA) && !strncmp(r.url, UPD_FROM, strlen(UPD_FROM)));
    CHECK(PICK("0.13.0-beta.12", "0.13.0-beta.12") == 0 && PICK("0.12.1", "0.12.1") == 0);   /* stable stays stable */
    CHECK(PICK("0.12.0", "0.12.0") == 1 && !strcmp(r.version, "0.12.1"));
    CHECK(PICK("", "0.13.0-beta.12") == 1 && !strcmp(r.version, "0.13.0-beta.12") && PICK("", "0.12.1") == 1 && !strcmp(r.version, "0.12.1"));
    for (size_t i = 0; i < strlen(j); i++) CHECK(upd_pick(j, i, "", "0.12.1", &r) == -1);
    CHECK(upd_pick("{\"message\":\"rate limit\"}", 24, "", "", &r) == -1 && upd_pick("[]", 2, "", "", &r) == 0 && upd_pick("[1,{},{\"tag_name\":3}]", 21, "", "", &r) == 0);
}

static void config(void) {
    struct { const char *user, *before, *now, *want; } T[] = {
        { "a\nb\n#redraw60\n", "a\nb\n#redraw60\n", "a\nc\n#redraw60\nd\n", "a\nc\n#redraw60\nd\n" },            /* untouched: the new file */
        { "a\nb\nredraw60\n", "a\nb\n#redraw60\n", "a\nc\n#redraw60\nd\n", "a\nc\nredraw60\nd\n" },              /* and 60 fps on */
        { "a\r\nredraw60\r\n", "a\n#redraw60\n", "a\nc\n", "a\nc\n\nredraw60\n" },
        { "a\np5=yoshi\nredraw60\n", "a\nb\n#redraw60\n", "a\nb\nc\n#redraw60\n", "a\np5=yoshi\nredraw60\n# added by an update\nc\n" },   /* b was taken out by the player: stays out */
        { "a\nold # note\nx", "a\nold\n", "a\n", "a\n    # note\nx" },
        { "block=2\nz\n", "block=3\n", "block=4 new\n", "block=2\nz\n# added by an update\nnew\n" },              /* set by the player */
        { "block=3\nz\n", "block=3\n", "block=4\n", "       \nz\n# added by an update\nblock=4\n" },              /* ours, changed by us */
        { "a # b\nz", "a\n", "a b\n", "a # b\nz\n# added by an update\nb\n" }, { "x", NULL, "a\nb\n", "x" }, { "", "a\n", "a\nb\n", "# added by an update\nb\n" } };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) {
        char* o = upd_config(T[i].user, T[i].before, T[i].now);
        if (strcmp(o, T[i].want)) { printf("FAIL config %zu: <%s>\n", i, o); s_Bad++; }
        free(o);
    }
}

#define EX MOD_EXEFS
/* a card with an older install: other bytes in every file, the settings edited */
static void card(const char* state, const char* app) {
    sh("rm -rf '%s'*", "", "");
    sh("cd '%s' && mkdir -p " EX " mk8dx-8p switch \"$(dirname '%s')\" && cp ../old/subsdk9 ../old/main.npdm " EX "/%s", app, "");
    if (!strcmp(state, "off")) sh("cd '%s'/" EX " && mv subsdk9 subsdk9.off && mv main.npdm main.npdm.off", "", "");
    if (!strcmp(state, "none")) sh("rm '%s'" EX "/*", "", "");
    if (!strcmp(state, "foreign")) sh("echo other > '%s'" EX "/subsdk9", "", "");
    sh("cd '%s' && cp ../new/mk8dx-8p/config.txt mk8dx-8p/config.default.txt && sed 's/^#redraw60/redraw60/; s/^wind58$//' mk8dx-8p/config.default.txt > mk8dx-8p/config.txt && echo p5=yoshi >> mk8dx-8p/config.txt && echo old > '%s' && echo log > mk8dx-8p/log.txt; cp mk8dx-8p/config.txt ../user.txt", app, "");
}
static int updated(const char* state, const char* app) {
    const char* end = strcmp(state, "off") ? "" : ".off";
    char c[1500];
    snprintf(c, sizeof c, "cd '%s' && cmp " EX "/subsdk9%s ../new/" EX "/subsdk9 && cmp " EX "/main.npdm%s ../new/" EX "/main.npdm && cmp '%s' ../new/switch/mk8dx-8p.nro && cmp mk8dx-8p/config.txt ../user.txt"
             " && cmp mk8dx-8p/config.default.txt ../new/mk8dx-8p/config.txt && [ ! -e mk8dx-8p/update ] && [ \"$(ls " EX " | wc -l)\" = 2 ] && grep -q log mk8dx-8p/log.txt", R, end, end, app);
    return system(c) == 0;
}
static int kept(void) { return sh("cd '%s' && cmp " EX "/subsdk9 ../old/subsdk9 && cmp mk8dx-8p/config.txt ../user.txt && [ ! -e mk8dx-8p/update ]", "", "") == 0; }

static void install(const char* zip, const char* version) {
    size_t n; char* z = slurp(zip, &n); char v[32];
    Release r = { .size = n }; strcpy(r.version, version); sha256_hex(z, n, r.sha256);
    const char *app = "switch/mk8dx-8p.nro", *deep = "switch/games/8 players/my app.nro";
    const char* S[] = { "on", "off", "none" };
    for (int i = 0; i < 3; i++) for (int k = 0; k < 2; k++) {
        const char* a = k ? deep : app;
        card(S[i], a); CHECK(upd_apply(R) == 0);
        CHECK(upd_stage(R, z, n, &r, a) == UPD_OK && upd_apply(R) == 1 && updated(S[i], a) && upd_apply(R) == 0);
        CHECK(mod_state(R, v, sizeof v) == (i == 1 ? MOD_OFF : MOD_ON) && !strcmp(v, version) && fps60_get(R) == 1);
    }
    /* a power cut at each change on the card, then again during the repair; the app's next start (or the one after) finishes it */
    int cuts = 0;
    for (int i = 0; i < 2; i++) for (int k = 0;; k++) {
        card(S[i], app); CHECK(upd_stage(R, z, n, &r, app) == UPD_OK);
        int st, again = 0;
        for (int t = 0; t < 2; t++) {
            pid_t p = fork();
            if (!p) { s_Cut = t ? k % 5 : k; _exit(upd_apply(R) == 1 ? 0 : 1); }
            waitpid(p, &st, 0); again = WEXITSTATUS(st) == 77;
            if (!t && !again) goto done;
            if (!again) break;
        }
        upd_apply(R); cuts++;
        if (!updated(S[i], app)) { printf("FAIL power cut %d (%s)\n", k, S[i]); s_Bad++; }
        continue;
    done:
        CHECK(WEXITSTATUS(st) == 0 && updated(S[i], app) && k > 10); break;
    }
    printf("power cuts tried: %d\n", cuts);
    /* cut off while it was being laid out: nothing of it goes in */
    card("on", app); CHECK(upd_stage(R, z, n, &r, app) == UPD_OK); sh("rm '%s'mk8dx-8p/update/ready", "", ""); CHECK(upd_apply(R) == 0 && kept());
    card("on", app); CHECK(upd_stage(R, z, n, &r, app) == UPD_OK); sh("printf 'on\\nswitch/mk8' > '%s'mk8dx-8p/update/ready", "", ""); CHECK(upd_apply(R) == 0 && kept());

    /* what must not go in */
    card("on", app); r.size--; CHECK(upd_stage(R, z, n, &r, app) == UPD_DAMAGED && kept()); r.size++;
    r.sha256[5] ^= 1; CHECK(upd_stage(R, z, n, &r, app) == UPD_DAMAGED && kept()); r.sha256[5] ^= 1;
    strcpy(r.version, "0.13.0"); CHECK(upd_stage(R, z, n, &r, app) == UPD_DAMAGED && kept()); strcpy(r.version, version);
    card("foreign", app); CHECK(upd_stage(R, z, n, &r, app) == UPD_FOREIGN && sh("grep -q other '%s'" EX "/subsdk9", "", "") == 0);
    card("on", app); sh("echo x > '%s'mk8dx-8p/update", "", ""); CHECK(upd_stage(R, z, n, &r, app) == UPD_CARD || kept());
    /* damaged zips with a right checksum: an answer, no crash, nothing half-done */
    srand(3); card("on", app);
    int ok = 0;
    for (int i = 0; i < 400; i++) {
        size_t m = i % 4 ? n : rand() % n; char* d = malloc(m + 1); memcpy(d, z, m);
        if (m > 700) for (int k = 0; k < 3; k++) d[m - 1 - rand() % (i % 2 ? 1200 : 22) % m] = rand();
        Release q = r; q.size = m; sha256_hex(d, m, q.sha256);
        UpdResult u = upd_stage(R, d, m, &q, app);
        if (u == UPD_OK) { ok++; sh("rm -r '%s'mk8dx-8p/update", "", ""); }
        CHECK(kept()); free(d);
    }
    printf("damaged zips: 400 tried, %d were still whole\n", ok);
    /* a file the app has no place for; a path that leads out */
    const char* odd[] = { "atmosphere/contents/0100152000022000/romfs/x", "../x", "mk8dx-8p/../../x", "mk8dx-8p/new.bin" };
    for (size_t i = 0; i < 4; i++) {
        char c[1200]; snprintf(c, sizeof c, "python3 -I -c 'import sys,zipfile,shutil; shutil.copy(sys.argv[1],sys.argv[2]); z=zipfile.ZipFile(sys.argv[2],\"a\"); z.writestr(sys.argv[3],\"x\")' '%s' '%s../odd.zip' '%s'", zip, R, odd[i]);
        CHECK(system(c) == 0); snprintf(c, sizeof c, "%s../odd.zip", R);
        size_t m; char* d = slurp(c, &m); Release q = r; q.size = m; sha256_hex(d, m, q.sha256);
        CHECK(upd_stage(R, d, m, &q, app) == UPD_MANUAL && kept()); free(d);
    }
    free(z);
}

static int net(const char* installed) {
    char* d; size_t n; NetProgress p = {0}; Release r;
    if (!net_get(UPD_LIST, UPD_LIST_LIMIT, &d, &n, &p)) { puts("net: no list"); return 1; }
    int got = upd_pick(d, n, installed, installed, &r); free(d);
    printf("net: above %s: %d %s (%zu bytes)\n", installed, got, got == 1 ? r.version : "-", got == 1 ? r.size : 0);
    if (got != 1) return got != 0;
    if (!net_get(r.url, UPD_ZIP_LIMIT, &d, &n, &p)) { puts("net: no zip"); return 1; }
    char h[65]; sha256_hex(d, n, h); free(d);
    CHECK(n == r.size && !strcmp(h, r.sha256));
    CHECK(!net_get("http://github.com/", 1 << 20, &d, &n, &p) && !net_get("https://expired.badssl.com/", 1 << 20, &d, &n, &p) && !net_get(r.url, 1000, &d, &n, &p));
    p.stop = true; CHECK(!net_get(r.url, UPD_ZIP_LIMIT, &d, &n, &p));
    puts(s_Bad ? "net: FAILED" : "net: all ok");
    return s_Bad != 0;
}

int main(int n, char** a) {
    if (n == 3 && !strcmp(a[1], "net")) return net(a[2]);
    if (n != 4) return 2;
    snprintf(R, sizeof R, "%s", a[3]);
    versions(); list(); config(); install(a[1], a[2]);
    puts(s_Bad ? "updater: FAILED" : "updater: all ok");
    return s_Bad != 0;
}
