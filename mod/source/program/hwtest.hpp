#pragma once

#include <common.hpp>
#include "npad.hpp"

/*
 * `hwtest`: the automatic test for a real console without eight controllers. While it runs, the controller reads (nn::hid::GetNpadStyleSet /
 * GetNpadState, hooked in main.cpp) answer with eight virtual full controllers, and a script that follows the pages the game shows walks through
 * the menus, races with 2-8 players, pauses, quits, and writes sd:/mk8dx-8p/hwtest-report.txt. Its place is kept in hwtest-state.txt, so after
 * a crash the next game start says where it died and goes on. Plus + Minus held for 2 s on a real controller stops it (or starts it again).
 */
namespace mk8p::hwtest {
    void Init(const char* version, u64 (*realButtons)());   /* config is loaded, before the hooks */
    bool FreshStart();   /* the next Init starts from the first test (config.cpp then forgets what the load guards switched off) */
    bool Active();
    /* Is controller `id` virtual now? Then its style / state. */
    bool Virtual(u32 id);
    u32 Style(u32 id);
    void State(u32 id, npad::StateRaw* st);

    void Tick();                     /* every UI scene update */
    void OnPage(s32 id, bool show);
    void OnRaceSetup();              /* the menus are done: a race starts loading */
    void RaceFrame(u8* director);    /* every kart director frame (menus and title demo too) */
    /* the game asked for the system's controller screen and got "everybody is connected" instead (its applet thread) */
    void ControllerScreenSkipped();
    /* the full race: a while in, the game's own driver takes the players' karts to the finish (share::AutoDriveAll) */
    bool AutoDrive();
}
