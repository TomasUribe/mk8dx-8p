#pragma once

#include <common.hpp>

#include <string_view>

/*
 * Character and kart parts for players 5-8 from the config file:
 *   p5=yoshi                       character only (parts stay the CPU slot's)
 *   p6=funkykong/prancer/roller/mktvparafoil
 *   p7=shyguy@3/7/0/1              names or numbers; @N = colour variant
 * Names are the English ones, lower case without spaces or punctuation (docs/DETAILS.md "Picks"); the ids are
 * the game's own (characters 412B5C, parts 40C5F4: index - 1 in those name tables).
 */
namespace mk8p::picks {
    struct Pick {
        s32 character = -1;
        s32 body = -1;
        s32 tire = -1;
        s32 glider = -1;
        s32 variant = -1;
    };

    /* A config token "p5=..".."p8=..": stores it and returns true (errors are kept for LogAll). */
    bool ParseToken(std::string_view tok);
    /* randpicks58: players 5-8 get random picks, re-rolled with `seed` at every call of Reroll. */
    void SetRandom(bool on);
    void Reroll(u64 seed);
    /* Player 5+s's pick (the config's, or with randpicks58 the roll with the config's fields on top), or nullptr if there is none. */
    const Pick* For(s32 s);
    /* Logs what was read (after the config line). */
    void LogAll();
    /* Character name for logs ("?" if unknown). */
    const char* CharacterName(s32 id);
}
