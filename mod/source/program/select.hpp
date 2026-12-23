#pragma once

#include <common.hpp>

/*
 * `sel58`: character / kart selection for players 5-8 by a second round of the game's own 4-player select screens.
 *
 * With cap4 the game runs 4 local players, so its select screens (CharaM2 / PartsM2 on the 3-4 player setup) have 4 panels and read the
 * 4 local players' controllers. When the first round finishes (the parts screen decides, the page flow goes on to the team /
 * course pages) this sends the flow back to the character screen once more, with the pad manager's blocks 1-4 replaced by the
 * state of controllers No5-No8, so players 5-8 use the same panels; their results go to racer configs 4-7. Round 1's results
 * are put back first. See docs/SELECTION-PLAN.md.
 */
namespace mk8p::sel {
    bool On();
    /* The race settings object (seen when the title menu stores the player count): the select screens keep their results in it. */
    void SetSettings(u8* settings);
    u8* Settings();
    /* A new player count was picked in the title menu (or a race started): forget everything. */
    void Reset();

    /*
     * The page flow is about to switch `self` to state `target` (Page::transition, called from main+`caller`). Returns true
     * and the transition to run instead when this is the end of a select round that needs another one.
     */
    bool OnTransition(u8* self, u8* target, uintptr_t caller, u8*& replaceSelf, u8*& replaceTarget);

    /* A UI page was shown: in round 2 the pad remap starts when the character screen is up (not during the controller check before it). */
    void OnPageShown(s32 id);
    void OnPageHidden(s32 id);

    /*
     * Controller reads (nn::hid::GetNpadStyleSet / GetNpadState): in round 2 the game's reads of controllers No1-No4 are
     * answered with No5-No8's, so its own pad manager, controller check and menu see players 5-8's pads as the four local
     * ones. Everything else (this mod's own reads of No5-No8, the handheld id) is untouched.
     */
    u32 PadId(u32 id);
    /* dual8: the select flow of players 5-8 is running (its calc): slot i reads pad i + 4. */
    void SetBContext(bool on);
    /* Round 2 is on: the select screens show players 5-8 (panel colours / labels). */
    bool InRound2();
    s32 Round();
    /* A character or kart parts select screen is up (sel58 probe window). */
    bool SelectUp();
    bool KartsUp();   /* a character or parts screen is up, with any number of players */
    /* A race is being set up: the select screens are over whatever page came last (only the VS rules and course pages say so themselves; in Grand
     * Prix and Battle the menu's podium setup, racers 5-8 typed human, leaked into the race's load and players 5-8 could lose their karts). */
    void OnRaceSetup();

    /* Round 2's picks for extra player s (0..3): {body, tire, glider, character}, or nullptr. */
    const u32* ExtraPick(s32 s);
    /* dual8: players 5-8's picks from the single select screen */
    bool HasColours(u32 chara);
    void SetExtraPick(s32 s, u32 body, u32 tire, u32 glider, u32 chara, u32 variant);
}
