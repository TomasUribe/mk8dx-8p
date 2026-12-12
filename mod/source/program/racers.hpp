#pragma once

#include <common.hpp>

/* Racer configs (character / kart parts) for players 5-8 (see docs/RE-NOTES.md "Racers"). */
namespace mk8p::racers {
    /* Racer manager load step `phase` (1-12) is about to run (racerprobe; remembers the manager). */
    void BeforeLoadPhase(u8* mgr, s32 phase);
    /*
     * A racer info setter is about to apply `cfg` (copypicks): returns the config to pass on, which for
     * the CPU slots of players 5-8 is a copy carrying players 1-4's character and kart parts.
     */
    const u8* ConfigForSetter(const u8* cfg, const char* setter);
    /* Every race frame: the racer entries the results / rankings read (8ACE28, +0x21C character) get players 5-8's picks. */
    void SyncEntries();
}
