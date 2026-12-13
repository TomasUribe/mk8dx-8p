#pragma once

#include <common.hpp>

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
    /* The game's read of controller `id` is answered with this controller (No1 while a player 5-8's pause menu is up). */
    u32 PadFor(u32 id);
    /* A pause is up (the Race page's owner byte says so). */
    bool Paused();
    /* the race state word (race page +0x2E8 -> +0x38: 6 racing, 7 finished), or null */
    u8* RaceState();
    /* Player 5 + slot turned auto-accelerate on in their pause menu (the drive58 input then holds Accelerate). */
    bool AutoAccelerate(s32 slot);
    /* A pause menu switch of player panel 1-4 updates: shows player 5-8's setting there for a while after they switched it. */
    void SwitchUpdate(u8* sw, bool flag, void (*orig)(u8*, bool));
    /* ... smart steering (given to the game through Player 4 + slot's +0x208, racers.cpp) */
    bool SmartSteering(s32 slot);
}
