#pragma once

#include <common.hpp>

/*
 * Players 5-8 drive CPU karts 4..7 (`drive58`).
 *
 * For each driven kart the unit's CPU flag (+0xD3) is cleared, so every frame the game asks the
 * kart's human source to fill its input struct (unit+0x170). The human fill (179940) is hooked:
 * for driven karts the mod writes that struct itself from controller No5-No8; every other kart
 * goes through the game's own fill.
 */
namespace mk8p::drive {
    constexpr s32 FirstKart = 4;
    constexpr s32 MaxExtra = 4;
    /*
     * At most 3 extra players get a human-style unit (7 human-style karts in all). Run 23 (emulator): an 8th one (kart 7, or
     * kart 8 when the fourth extra player is moved there) crashes the game when the race starts: a loop over the karts
     * calls a method on a bad object at its 8th iteration. Player 8 therefore follows kart 7 as an ordinary AI kart (its
     * camera made active by `cam58`, its HUD page bound to kart 7), not a controllable one.
     */
    constexpr s32 MaxHuman = 3;
    constexpr s32 ExtraKart(s32 slot) { return FirstKart + slot; }
    constexpr u32 FirstPad = 4; /* No5 */

    /* New race (director or kart count changed): take over karts 4..3+extra. */
    void OnRaceStart(u8* director);

    /* Fills `input` for a driven kart and returns true; false = let the game fill it. */
    bool FillInput(u8* unit, u8* input);

    /*
     * Driver unit ctor (`human58`): for karts 4..3+extra the racer info's type is shown as human (0)
     * while the unit is built, so the unit, its camera and its stats are a player's. Returns the
     * type to restore (-1 = untouched).
     */
    s32 BeforeUnitCtor(s32 kartIndex, u8* racerInfo);
    void AfterUnitCtor(s32 kartIndex, u8* racerInfo, s32 savedType);

    /*
     * Item owner input step (`items58`): for a driven kart, writes the player's item button and stick Y
     * into the owner and raises the unit's CPU flag so the step reads them (players 5-8 have no Player
     * controller). Returns the unit to restore afterwards (nullptr = not a driven kart).
     */
    u8* BeforeItemInput(u8* owner);
    void AfterItemInput(u8* unit);
}
