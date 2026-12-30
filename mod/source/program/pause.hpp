#pragma once

#include <common.hpp>
#include "npad.hpp"

/*
 * `pause58`: players 5-8 can pause the race.
 *
 * The game only reads the pause button (Plus or Minus) of the four local UI slots, so controllers No5-No8 never pause. The Race page
 * (UI page 0x69) starts a pause with `requestPause(page, slot + 1)` (53529C): it stores slot + 1 at page+0x3F3 and goes to the pause
 * state; the pause page then lights the cursor of that one slot only (53E0BC: bit per slot in its slot mask, `Grid::cursorOn` for it),
 * so only that slot's controller can operate the menu. For a player 5-8 this calls the same function with owner 1 (slot 0) from the UI
 * scene update (where the game's own event handler calls it) and answers the game's reads of controller No1 with the pausing player's
 * controller until the race goes on, so that player, not player 1, runs the menu. See docs/FEATURES-8P.md.
 */
namespace mk8p::pause {
    /* A controller No(5 + slot) pressed Plus / Minus in a race (any thread): pause on that player's behalf. */
    void Request(s32 slot);
    /* Every UI scene update (UI thread): starts a requested pause, keeps the controller hand-over in step with the pause. */
    void Tick();
    /* A pause is up (the Race page's owner byte says so). */
    bool Paused();
    bool RacePaused();          /* asks the Race page, whoever paused */
    u8* CurrentRacePage();      /* or null */
    /* the race state word (race page +0x2E8 -> +0x38: 6 racing, 7 finished), or null */
    u8* RaceState();
    void SetSmartSteering14(s32 k, bool on);   /* players 1-4, before the race loads (hwtest) */
    /* Player 5 + slot turned auto-accelerate on in their pause menu (the drive58 input then holds Accelerate). */
    /* players 5-8's settings in local slot k's Player (parts screen), and back out */
    void AssistsIn(s32 k, u8* pl);
    void AssistsOut(s32 k, u8* pl);
    bool SwitchTakesPress(u8* sw);   /* parts screen: is this press for this switch's player? */
    u32 Assists(s32 player);   /* 0-7: bit 0 smart steering, 1 auto-accelerate, 2 motion steering */
    bool AutoAccelerate(s32 slot);
    /* After a controller read of the game's (raw state in `style`): on the pausing player 5-8's controller L, R, X, Y stay player 1's own. */
    void AfterPadRead(u32 id, u32 style, npad::StateRaw& st);

    /* Players 5-8's assist panels: a second copy of the pause page (hud::AfterUiSetup opens it), see pause.cpp. */
    void ForgetPanels();
    void PanelsId(u32 id);            /* the page id it will be created under */
    void PanelsOpened(u8* page);
    void SetCell(s32 player, f32 x);  /* grid58: the centre of a player's cell, layout units from the screen's centre */
    void PageCreate(u8* page, void (*orig)(u8*));
    void PageSetup(u8* page, void (*orig)(u8*));
    bool IsPanelsPage(u8* page);   /* players 5-8's panels of the race's pause menu */
    void PageTicked(u8* page);   /* (8BC378 ran for it) */
    void OnShow(u8* page, s32 arg, bool show);
    void BeforeSwitchNew();
    void SwitchUpdate(u8* sw, bool flag, void (*orig)(u8*, bool));
    void ButtonIconUpdate(u8* icon, void (*orig)(u8*));
    /* ... smart steering (given to the game through Player 4 + slot's +0x208, racers.cpp) */
    bool SmartSteering(s32 slot);
    /* ... motion steering (motion.cpp) */
    bool MotionSteering(s32 slot);
}
