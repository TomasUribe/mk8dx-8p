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
     * Every extra player gets a human-style unit. Up to 0.9.x an 8th human-style kart crashed the race start (run 23): race
     * audio keeps human karts in a 4-slot array without a bound (game::AudioHumanReg); the mod now keeps humans 5-8 out of it.
     */
    constexpr s32 MaxHuman = 4;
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
    void SetUnit0(u8* unit);   /* p1wild */
    void AfterUnitCtor(s32 kartIndex, u8* racerInfo, s32 savedType);

    /*
     * Item owner input step (`items58`): for a driven kart, writes the player's item button and stick Y
     * into the owner and raises the unit's CPU flag so the step reads them (players 5-8 have no Player
     * controller). Returns the unit to restore afterwards (nullptr = not a driven kart).
     */
    u8* BeforeItemInput(u8* owner);
    void AfterItemInput(u8* unit);
    void AfterAssistSetup(u8* unit);   /* players 5-8's auto-accelerate */
    s32 RumbleIndex(s32 kart);   /* rumble58: the controller index a pattern for this kart goes to, -1 = none of players 5-8 */
    /* rumble58: called every UI scene update; turns players 5-8's motors off when the race input stops (race over, pause, menus) */
    void RumbleWatchdog();
    /* padcpu58: every race frame; a player 5-8 without a controller for 3 s gets the CPU to drive, until the controller is back. */
    void PadWatch();
}
