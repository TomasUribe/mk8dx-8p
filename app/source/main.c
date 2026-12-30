/* mk8dx-8p on and off: a homebrew app that renames the mod's two files. See files.h, ui.h. */
#include <math.h>
#include <string.h>
#include <switch.h>
#include "ui.h"

#define GAME 0x0100152000022000ul
#define ROOT "sdmc:/"

static bool game_open(void) {
    u64 pid = 0, program = 0;
    return R_SUCCEEDED(pmdmntGetApplicationProcessId(&pid)) && R_SUCCEEDED(pminfoGetProgramId(&program, pid)) && program == GAME;
}

static bool in(const Area* a, float x, float y) { return x >= a->x && x < a->x + a->w && y >= a->y && y < a->y + a->h; }

int main(void) {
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
        bool flip = down & HidNpadButton_A, fps = down & HidNpadButton_Y, quit = down & HidNpadButton_Plus;
        if (touch.count) { touched = true; tx = touch.touches[0].x; ty = touch.touches[0].y; }
        else if (touched) {    /* lifted: acts where the finger last was */
            touched = false;
            flip |= in(&UiSwitch, tx, ty) || in(&UiAction, tx, ty);
            fps |= in(&UiFps, tx, ty) || in(&UiFpsAction, tx, ty);
            quit |= in(&UiExit, tx, ty);
        }
        if (quit) break;

        if (flip && ui_can_switch(&ui)) {
            appletBeginBlockingHomeButton(0);
            ui.error = mod_set(ROOT, ui.state == MOD_OFF);
            fsdevCommitDevice("sdmc");
            appletEndBlockingHomeButton();
            ui.state = mod_state(ROOT, ui.version, sizeof ui.version);   /* what the card says now, not what was asked for */
            still = true;
        }
        if (fps && ui_can_fps(&ui)) {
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

    if (height) framebufferClose(&fb);
    FT_Done_Face(face);
    FT_Done_FreeType(ft);
    plExit();
    if (info) pminfoExit();
    if (pm) pmdmntExit();
    return 0;
}
