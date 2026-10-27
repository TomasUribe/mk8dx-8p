#pragma once

#include <common.hpp>

/* Racer configs (character / kart parts) for players 5-8 (see docs/RE-NOTES.md "Racers"). */
namespace mk8p::racers {
    /* Racer manager load step `phase` (1-12) is about to run (copypicks, racerprobe). */
    void BeforeLoadPhase(u8* mgr, s32 phase);
}
