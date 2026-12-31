/* mk8dx-8p on, off and up to date: a homebrew app that renames the mod's two files and fetches new releases when asked to. See files.h, update.h, ui.h. */
#include <curl/curl.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include "net.h"
#include "ui.h"

#define GAME 0x0100152000022000ul
#define ROOT "sdmc:/"

static bool game_open(void) {
    u64 pid = 0, program = 0;
    return R_SUCCEEDED(pmdmntGetApplicationProcessId(&pid)) && R_SUCCEEDED(pminfoGetProgramId(&program, pid)) && program == GAME;
}

static bool in(const Area* a, float x, float y) { return x >= a->x && x < a->x + a->w && y >= a->y && y < a->y + a->h; }

/* The network's part runs beside the picture. Nothing is asked of the network before the player presses X. */
static struct {
    pthread_t thread;
    bool running, load;       /* load: fetch and lay out `release`; otherwise look for one */
    volatile bool done;
    NetProgress net;
    Release release;
    char installed[32], app[256];
    UpState result;
    UpdResult why;
} s_Job;

static void* job(void* unused) {
    char* data = NULL;
    size_t n = 0;
    s_Job.result = UP_OFFLINE;
    NifmInternetConnectionStatus status;
    bool online = false;
    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
        online = R_SUCCEEDED(nifmGetInternetConnectionStatus(NULL, NULL, &status)) && status == NifmInternetConnectionStatus_Connected;
        nifmExit();
    }
    if (online && R_SUCCEEDED(socketInitializeDefault())) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        bool ok = net_get(s_Job.load ? s_Job.release.url : UPD_LIST, s_Job.load ? UPD_ZIP_LIMIT : UPD_LIST_LIMIT, &data, &n, &s_Job.net);
        curl_global_cleanup();
        socketExit();
        if (ok && !s_Job.load) {
            int found = upd_pick(data, n, s_Job.installed, s_Job.installed[0] ? s_Job.installed : APP_VERSION, &s_Job.release);
            s_Job.result = found > 0 ? UP_FOUND : found ? UP_OFFLINE : UP_NEWEST;
        } else if (ok) {
            s_Job.why = upd_stage(ROOT, data, n, &s_Job.release, s_Job.app);
            s_Job.result = s_Job.why == UPD_OK ? UP_DONE : UP_FAILED;
        }
        free(data);
    }
    s_Job.done = true;
    return unused;
}

static bool job_start(bool load, const char* installed) {
    s_Job.load = load; s_Job.done = false; s_Job.net = (NetProgress){0};
    snprintf(s_Job.installed, sizeof s_Job.installed, "%s", installed);
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 256 << 10);
    s_Job.running = !pthread_create(&s_Job.thread, &a, job, NULL);
    pthread_attr_destroy(&a);
    return s_Job.running;
}

static int apply(void) {
    appletBeginBlockingHomeButton(0);
    int r = upd_apply(ROOT);
    fsdevCommitDevice("sdmc");
    appletEndBlockingHomeButton();
    return r;
}

int main(int argc, char** argv) {
    /* where this app is on the card, below its root: the update replaces it there */
    const char* self = argc > 0 && !strncmp(argv[0], ROOT, strlen(ROOT)) ? argv[0] + strlen(ROOT) : "";
    size_t end = strlen(self);
    snprintf(s_Job.app, sizeof s_Job.app, "%s", end > 4 && end < sizeof s_Job.app && !strcmp(self + end - 4, ".nro") ? self : "switch/mk8dx-8p.nro");
    apply();   /* an update that was cut off by a power loss */

    PadState pad;
    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    padInitializeAny(&pad);
    hidInitializeTouchScreen();
    bool pm = R_SUCCEEDED(pmdmntInitialize()), info = pm && R_SUCCEEDED(pminfoInitialize());

    PlFontData font;
    FT_Library ft;
    FT_Face face;
    if (R_FAILED(plInitialize(PlServiceType_User)) || R_FAILED(plGetSharedFontByType(&font, PlSharedFontType_Standard)) || FT_Init_FreeType(&ft)
        || FT_New_Memory_Face(ft, font.address, font.size, 0, &face))
        return 1;
    font_set(face);

    Ui ui = {0};
    ui.state = mod_state(ROOT, ui.version, sizeof ui.version);
    ui.game_open = info && game_open();
    ui.on = ui.state == MOD_ON;
    ui.fps = fps60_get(ROOT);
    ui.fps_on = ui.fps == 1;

    Framebuffer fb;
    int height = 0;            /* of the picture: 1080 on a TV, 720 on the console's own screen */
    bool still = true, touched = false;
    float tx = 0, ty = 0;
    u64 start = armGetSystemTick(), last = start, checked = start;

    while (appletMainLoop()) {
        int want = appletGetOperationMode() == AppletOperationMode_Console ? 1080 : 720;
        if (want != height) {
            if (height) framebufferClose(&fb);
            height = want;
            framebufferCreate(&fb, nwindowGetDefault(), height * 16 / 9, height, PIXEL_FORMAT_RGBA_8888, 2);
            framebufferMakeLinear(&fb);
            still = true;
        }

        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad), now = armGetSystemTick();
        HidTouchScreenState touch = {0};
        hidGetTouchScreenStates(&touch, 1);
        bool flip = down & HidNpadButton_A, fps = down & HidNpadButton_Y, update = down & HidNpadButton_X, quit = down & HidNpadButton_Plus;
        if (touch.count) { touched = true; tx = touch.touches[0].x; ty = touch.touches[0].y; }
        else if (touched) {    /* lifted: acts where the finger last was */
            touched = false;
            flip |= in(&UiSwitch, tx, ty) || in(&UiAction, tx, ty);
            fps |= in(&UiFps, tx, ty) || in(&UiFpsAction, tx, ty);
            update |= in(&UiUpdate, tx, ty);
            quit |= in(&UiExit, tx, ty);
        }
        if (quit) break;

        if (update && ui_can_update(&ui)) {
            if (ui.up == UP_DONE) {
                char path[300];
                snprintf(path, sizeof path, ROOT "%s", s_Job.app);
                if (envHasNextLoad()) envSetNextLoad(path, path);
                break;
            }
            bool load = ui.up == UP_FOUND;
            ui.percent = 0;
            ui.up = !job_start(load, ui.version) ? UP_OFFLINE : load ? UP_LOADING : UP_CHECKING;
            still = true;
        }
        if (s_Job.running && s_Job.done) {
            pthread_join(s_Job.thread, NULL);
            s_Job.running = false;
            ui.up = s_Job.result; ui.why = s_Job.why;
            strcpy(ui.next, s_Job.release.version);
            if (ui.up == UP_DONE && apply() != 1) { ui.up = UP_FAILED; ui.why = UPD_CARD; }
            ui.state = mod_state(ROOT, ui.version, sizeof ui.version);
            ui.fps = fps60_get(ROOT);
            still = true;
        }
        if (ui.up == UP_LOADING && s_Job.release.size) {
            int percent = s_Job.net.got * 100 / s_Job.release.size;
            static u64 shown;   /* the whole still part is drawn again for it: twice a second is enough */
            if (percent != ui.percent && armTicksToNs(now - shown) > 500000000ul) { ui.percent = percent; shown = now; still = true; }
        }
        bool busy = ui.up == UP_LOADING;   /* the files stay as they are while an update is laid out for them */
        if (flip && !busy && ui_can_switch(&ui)) {
            appletBeginBlockingHomeButton(0);
            ui.error = mod_set(ROOT, ui.state == MOD_OFF);
            fsdevCommitDevice("sdmc");
            appletEndBlockingHomeButton();
            ui.state = mod_state(ROOT, ui.version, sizeof ui.version);   /* what the card says now, not what was asked for */
            still = true;
        }
        if (fps && !busy && ui_can_fps(&ui)) {
            appletBeginBlockingHomeButton(0);
            ui.error = fps60_set(ROOT, !ui.fps);
            fsdevCommitDevice("sdmc");
            appletEndBlockingHomeButton();
            ui.fps = fps60_get(ROOT);
            still = true;
        }
        if (armTicksToNs(now - checked) > 1000000000ul) {
            checked = now;
            bool open = info && game_open();
            if (open != ui.game_open) { ui.game_open = open; still = true; }
        }

        float dt = armTicksToNs(now - last) / 1e9f, goal = ui.state == MOD_ON;
        last = now;
        if (dt > .1f) dt = .1f;
        ui.on = goal > ui.on ? fminf(goal, ui.on + dt / .4f) : fmaxf(goal, ui.on - dt / .4f);
        ui.fps_on = ui.fps == 1 ? fminf(1, ui.fps_on + dt / .25f) : fmaxf(0, ui.fps_on - dt / .25f);
        bool held = ui_can_switch(&ui) && ((padGetButtons(&pad) & HidNpadButton_A) || (touched && in(&UiSwitch, tx, ty)));
        ui.press += ((held ? 1.f : 0.f) - ui.press) * .35f;
        ui.time = armTicksToNs(now - start) / 1e9;

        u32 stride;
        Canvas c = { framebufferBegin(&fb, &stride), height * 16 / 9, height, 0, height / 720.f, 0, 0, 0, 0 };
        c.stride = stride / 4;
        if (still) ui_still(&c, &ui);   /* the linear buffer keeps its content from frame to frame */
        still = false;
        ui_moving(&c, &ui);
        framebufferEnd(&fb);
    }

    if (s_Job.running) { s_Job.net.stop = true; pthread_join(s_Job.thread, NULL); }   /* (what it laid out goes in at the next start) */
    if (height) framebufferClose(&fb);
    FT_Done_Face(face);
    FT_Done_FreeType(ft);
    plExit();
    if (info) pminfoExit();
    if (pm) pmdmntExit();
    return 0;
}
