#pragma once

#include <common.hpp>

/* Racer configs (character / kart parts) for players 5-8 (see docs/RE-NOTES.md "Racers"). */
namespace mk8p::racers {
    /*
     * The game's Players are about to be written into the race setup (869A14). Players 5-8 drive karts 5-8, CPU racers; with the "No COM" rule
     * the game adds none, so the missing ones are enabled here as the game does it (picks: player k-4's until ConfigForSetter gives them
     * their own). Everything after (setup, racer manager, records, icons) comes from the Players.
     */
    void BeforePlayersCommit(u8* players);
    void BeforeRaceCount(u8* setup);   /* 86EDB4, once per race: log line */

    void BeforeLoadPhase(u8* mgr, s32 phase);
    /*
     * A racer info setter is about to apply `cfg` (copypicks): returns the config to pass on, which for
     * the CPU slots of players 5-8 is a copy carrying players 1-4's character and kart parts.
     */
    const u8* ConfigForSetter(const u8* cfg, const char* setter);
    /* Every race frame: the racer entries the results / rankings read (8ACE28, +0x21C character) get players 5-8's picks. */
    void SyncEntries();
    /*
     * A driver model with a Mii character (0x1D / 0x34) takes its head from its racer entry: players 5-8's get the user's Mii, the one the
     * character screen gives players 1-4 (4C5664). Returns the entry to use, never null.
     */
    u8* DriverMii(s32 kart, u8* entry);
    /* the character is a Mii and the user has none */
    bool PodiumPick(s32 s, u32& chara, u32& body, u32& tire, u32& glider);   /* what podium kart 4 + s shows */
    bool MiiMissing(u32 character);
}
