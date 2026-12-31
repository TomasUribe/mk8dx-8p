/* The on/off app on the PC. app_test files <release subsdk9> <main.npdm> <tmpdir/> <config.txt>: the renaming, in every state. app_test shot <font> <outdir>: its screens. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../app/source/ui.h"

static char R[256];
static int s_Bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); s_Bad++; } } while (0)

static const char* at(const char* n) { static char p[4][512]; static int i; char* o = p[i++ & 3]; snprintf(o, 512, "%s" MOD_EXEFS "/%s", R, n); return o; }
static void copy(const char* from, const char* to) {
    FILE *a = fopen(from, "rb"), *b = fopen(to, "wb"); char buf[4096]; size_t n;
    if (!a || !b) { perror(from); exit(1); }
    while ((n = fread(buf, 1, sizeof buf, a))) fwrite(buf, 1, n, b);
    fclose(a); fclose(b);
}
static int there(const char* n) { return access(at(n), F_OK) == 0; }
static int same(const char* a, const char* b) { char c[1100]; snprintf(c, sizeof c, "cmp -s '%s' '%s'", a, b); return system(c) == 0; }
static void clear(void) { const char* n[] = { "subsdk9", "main.npdm", "subsdk9.off", "main.npdm.off" }; for (int i = 0; i < 4; i++) { rmdir(at(n[i])); unlink(at(n[i])); } }

static void put(const char* p, const char* s) { FILE* f = fopen(p, "wb"); fwrite(s, 1, strlen(s), f); fclose(f); }
static int is(const char* p, const char* s) { static char b[1 << 16]; FILE* f = fopen(p, "rb"); if (!f) return 0; size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0; return !strcmp(b, s); }

/* the 60 fps setting: the word goes in and out, nothing else in the file changes */
static void fps(const char* config) {
    char p[512], next[520], orig[520], cmd[1600];
    snprintf(p, sizeof p, "%s" MOD_CONFIG, R); snprintf(next, sizeof next, "%s.new", p); snprintf(orig, sizeof orig, "%s.orig", p);
    CHECK(fps60_get(R) == -1 && fps60_set(R, 1));
    snprintf(cmd, sizeof cmd, "mkdir -p '%smk8dx-8p'", R); CHECK(system(cmd) == 0);
    CHECK(fps60_get(R) == -1 && fps60_set(R, 1) && access(p, F_OK));
    copy(config, p); copy(config, orig);   /* the release's */
    CHECK(fps60_get(R) == 0);
    for (int i = 0; i < 3; i++) {
        CHECK(!fps60_set(R, 1) && fps60_get(R) == 1 && !same(p, orig) && !fps60_set(R, 1) && fps60_get(R) == 1);
        snprintf(cmd, sizeof cmd, "[ \"$(diff '%s' '%s' | grep -c '^[<>]')\" = 2 ]", orig, p); CHECK(system(cmd) == 0);
        CHECK(!fps60_set(R, 0) && fps60_get(R) == 0 && same(p, orig) && !fps60_set(R, 0) && same(p, orig));
    }
    CHECK(access(next, F_OK));
    struct { const char *was, *on, *off; } T[] = {
        { "", "redraw60\n", "#redraw60\n" }, { "a b", "a b\nredraw60\n", "a b\n#redraw60\n" }, { "a\r\n#redraw60\r\nb", "a\r\nredraw60\r\nb", "a\r\n#redraw60\r\nb" },
        { "a redraw60 b\n", "a redraw60 b\n", "a          b\n" }, { "redraw60\n#redraw60\n", "redraw60\n#redraw60\n", "        \n#redraw60\n" },
        { "# to try redraw60\nredraw600 xredraw60\n", "# to try redraw60\nredraw600 xredraw60\nredraw60\n", "# to try redraw60\nredraw600 xredraw60\n#redraw60\n" },
        { "a,redraw60#x", "a,redraw60#x", "a,        #x" }, { "  #redraw60", "  redraw60", "  #redraw60" } };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) {
        put(p, T[i].was); CHECK(!fps60_set(R, 1) && fps60_get(R) == 1 && is(p, T[i].on));
        CHECK(!fps60_set(R, 0) && fps60_get(R) == 0 && is(p, T[i].off));
    }
    rename(p, next); CHECK(fps60_get(R) == 0 && !access(p, F_OK) && access(next, F_OK));   /* power lost in between */
    mkdir(next, 0755); put(p, "a"); CHECK(fps60_set(R, 1) && is(p, "a")); rmdir(next);          /* the new file can't be written */
}

static int files(const char* config, const char* sdk, const char* npdm, const char* root) {
    char v[16], cmd[600];
    snprintf(R, sizeof R, "%s", root);
    CHECK(mod_state(R, v, sizeof v) == MOD_MISSING);
    snprintf(cmd, sizeof cmd, "mkdir -p '%s" MOD_EXEFS "'", R); CHECK(system(cmd) == 0);
    CHECK(mod_state(R, v, sizeof v) == MOD_MISSING && !v[0]);
    CHECK(mod_set(R, 1) && mod_set(R, 0));
    copy(sdk, at("subsdk9")); copy(npdm, at("main.npdm"));
    CHECK(mod_state(R, v, sizeof v) == MOD_ON); CHECK(strlen(v) >= 5); printf("version read from the mod: %s\n", v);
    for (int i = 0; i < 3; i++) {
        CHECK(!mod_set(R, 0) && mod_state(R, v, sizeof v) == MOD_OFF && strlen(v) >= 5 && !there("subsdk9") && !there("main.npdm"));
        CHECK(!mod_set(R, 0));
        CHECK(!mod_set(R, 1) && mod_state(R, 0, 0) == MOD_ON && !there("subsdk9.off") && !there("main.npdm.off"));
    }
    CHECK(same(sdk, at("subsdk9")) && same(npdm, at("main.npdm")));
    /* a new release unzipped while off: both sets there */
    mod_set(R, 0); copy(sdk, at("subsdk9")); copy(npdm, at("main.npdm"));
    CHECK(mod_state(R, 0, 0) == MOD_ON && !mod_set(R, 0) && mod_state(R, 0, 0) == MOD_OFF && same(sdk, at("subsdk9.off")));
    /* power lost between the two renames, each way */
    rename(at("main.npdm.off"), at("main.npdm"));
    CHECK(mod_state(R, 0, 0) == MOD_OFF && !mod_set(R, 1) && mod_state(R, 0, 0) == MOD_ON);
    /* the second rename fails: back to before */
    mkdir(at("main.npdm.off"), 0755); copy(npdm, at("main.npdm.off/x"));
    CHECK(mod_set(R, 0) && mod_state(R, 0, 0) == MOD_ON && same(sdk, at("subsdk9")));
    unlink(at("main.npdm.off/x"));
    clear();
    /* one file gone */
    copy(sdk, at("subsdk9")); CHECK(mod_state(R, 0, 0) == MOD_INCOMPLETE && mod_set(R, 0)); clear();
    copy(sdk, at("subsdk9.off")); CHECK(mod_state(R, 0, 0) == MOD_INCOMPLETE && mod_set(R, 1)); clear();
    /* other mods, also a damaged file: never touched */
    copy(npdm, at("subsdk9")); copy(npdm, at("main.npdm"));
    CHECK(mod_state(R, 0, 0) == MOD_FOREIGN && mod_set(R, 0) && mod_set(R, 1) && there("subsdk9"));
    copy(sdk, at("subsdk9.off")); copy(npdm, at("main.npdm.off"));
    CHECK(mod_state(R, 0, 0) == MOD_FOREIGN && mod_set(R, 1) && same(npdm, at("subsdk9")));
    unlink(at("subsdk9")); CHECK(mod_state(R, 0, 0) == MOD_FOREIGN && mod_set(R, 1)); clear();
    FILE* f = fopen(sdk, "rb"); static unsigned char b[1 << 20]; size_t n = fread(b, 1, sizeof b, f); fclose(f);
    srand(1); copy(npdm, at("main.npdm"));
    for (int i = 0; i < 300; i++) {   /* damaged: any answer, no crash (built with the address checker) */
        static unsigned char d[1 << 20]; memcpy(d, b, n); size_t m = i % 3 ? n : rand() % n;
        for (int k = 0; k < 8; k++) d[k < 4 ? rand() % 0x100 : rand() % (int)n] = rand();
        d[0] = 'N'; d[1] = 'S'; d[2] = 'O'; d[3] = '0';
        f = fopen(at("subsdk9"), "wb"); fwrite(d, 1, m, f); fclose(f); mod_state(R, v, sizeof v);
    }
    clear();
    fps(config);
    puts(s_Bad ? "app files: FAILED" : "app files: all ok");
    return s_Bad != 0;
}

/* the moving part keeps to the TV's picture and the switch, at every moment: what it paints elsewhere would stay there */
static void spill(Canvas* c) {
    static uint32_t was[1920 * 1080];
    size_t n = (size_t)c->w * c->h;
    Ui u = { .state = MOD_ON, .version = "0.13.0-beta.5", .time = 1 };
    ui_still(c, &u); memcpy(was, c->px, n * 4);
    for (int k = 0; k <= 100; k++) { u.on = u.fps_on = k / 100.f; u.time += .13; ui_moving(c, &u); }
    int bad = 0;
    for (size_t i = 0; i < n; i++) {
        float x = (i % c->w + .5f) / c->s, y = (i / c->w + .5f) / c->s;
        bool in = (x > 636 && x < 1196 && y > 158 && y < 474) || (x > UiSwitch.x && x < UiSwitch.x + UiSwitch.w && y > UiSwitch.y && y < UiSwitch.y + UiSwitch.h) ||
                  (x > UiFps.x && x < UiFps.x + UiFps.w && y > UiFps.y && y < UiFps.y + UiFps.h);
        bad += !in && was[i] != c->px[i];
    }
    printf("painted outside the TV and the switch at %dp: %d pixels\n", c->h, bad);
    s_Bad += bad > 0;
}

static int shots(const char* font, const char* out) {
    FT_Library ft; FT_Face face;
    if (FT_Init_FreeType(&ft) || FT_New_Face(ft, font, 0, &face)) return 1;
    font_set(face);
    static uint32_t px[1920 * 1080];
    for (int h = 720; h <= 1080; h += 360) spill(&(Canvas){ px, h * 16 / 9, h, h * 16 / 9, h / 720.f, 0, 0, 0, 0 });
    struct { const char* n; ModState s; float on; int e, g, h; UpState up; UpdResult why; } S[] = { { "on", MOD_ON, 1, 0, 0, 720 }, { "off", MOD_OFF, 0, 0, 0, 720 }, { "half", MOD_ON, .5f, 0, 0, 720 },
        { "missing", MOD_MISSING, 0, 0, 0, 720 }, { "foreign", MOD_FOREIGN, 0, 0, 0, 720 }, { "incomplete", MOD_INCOMPLETE, 0, 0, 0, 720 },
        { "error", MOD_OFF, 0, 5, 0, 720 }, { "open", MOD_ON, 1, 0, 1, 720 }, { "on1080", MOD_ON, 1, 0, 0, 1080 },
        { "up_checking", MOD_ON, 1, 0, 0, 720, UP_CHECKING, 0 }, { "up_newest", MOD_ON, 1, 0, 0, 720, UP_NEWEST, 0 }, { "up_found", MOD_ON, 1, 0, 0, 720, UP_FOUND, 0 },
        { "up_loading", MOD_OFF, 0, 0, 0, 720, UP_LOADING, 0 }, { "up_done", MOD_ON, 1, 0, 1, 1080, UP_DONE, 0 }, { "up_offline", MOD_ON, 1, 0, 0, 720, UP_OFFLINE, 0 },
        { "up_card", MOD_MISSING, 0, 0, 0, 720, UP_FAILED, UPD_CARD }, { "up_manual", MOD_ON, 1, 0, 0, 720, UP_FAILED, UPD_MANUAL } };
    for (size_t i = 0; i < sizeof S / sizeof *S; i++) {
        Ui u = { .state = S[i].s, .version = "0.13.0-beta.12", .up = S[i].up, .why = S[i].why, .next = "0.13.0-beta.13", .percent = 47, .error = S[i].e, .game_open = S[i].g, .on = S[i].on, .fps = S[i].h == 1080 || S[i].g, .fps_on = S[i].h == 1080 || S[i].g, .time = 3.3 };
        if (S[i].s == MOD_MISSING || S[i].s == MOD_FOREIGN) u.version[0] = 0;
        Canvas c = { px, S[i].h * 16 / 9, S[i].h, S[i].h * 16 / 9, S[i].h / 720.f, 0, 0, 0, 0 };
        ui_still(&c, &u);
        clock_t t = clock();
        for (int k = 0; k < 20; k++) ui_moving(&c, &u);
        char p[512]; snprintf(p, sizeof p, "%s/%s.rgba", out, S[i].n);
        FILE* f = fopen(p, "wb"); fwrite(px, 4, c.w * c.h, f); fclose(f);
        printf("%s %dx%d moving part %.2f ms\n", S[i].n, c.w, c.h, (clock() - t) * 1000. / CLOCKS_PER_SEC / 20);
    }
    return s_Bad != 0;
}

int main(int n, char** a) {
    if (n == 6 && !strcmp(a[1], "files")) return files(a[5], a[2], a[3], a[4]);
    if (n == 4 && !strcmp(a[1], "shot")) return shots(a[2], a[3]);
    return 2;
}
