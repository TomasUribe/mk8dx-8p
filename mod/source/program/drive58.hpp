#pragma once

#include <common.hpp>

/*
 * Players 5-8 drive CPU karts 4..7 (`drive58`).
 *
 * For each driven kart: clear the unit's CPU flag (+0xD3) so the human source fills its input,
 * answer kartIndex->controllerIndex (8ACF8C) with 4+slot, and answer controllerIndex->controller
 * (8ACF3C) with a mod-owned controller block filled every frame from nn::hid No5-No8.
 */
namespace mk8p::drive {
    constexpr s32 FirstKart = 4;
    constexpr s32 MaxExtra = 4;
    constexpr s32 FirstFakeController = 4;

    /* New race (director or kart count changed): pick karts 4..3+extra and take them over. */
    void OnRaceStart(u8* director, uintptr_t mainBase);
    /* Every frame, before the game reads input: refresh the fake controllers. */
    void Update();

    /* -1 if the kart isn't driven by players 5-8, else its fake controller index (4..7). */
    s32 ControllerIndexForKart(s32 kartIndex);
    /* nullptr unless idx is one of our fake controller indexes. */
    u8* FakeController(s32 idx);
}
