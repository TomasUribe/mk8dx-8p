# 4 local players per console in LAN / wireless play

The wish (GBAtemp, December 2026): 12 players on 3 consoles, 4 on each screen. The game allows 1 or 2 players per console in wireless
and LAN play. These notes say what limits it and what the mod changes. **The flag `lan4` is part of the everyday settings
(`configs/play-dual8.txt`), but it has only run in emulators, never on real consoles.**

## State (2026-12-25, two Eden emulators in one private network)

With the everyday settings the main menu's Wireless / LAN Play row has 1p, 2p, 3p and 4p. Players 3 and 4 get their own podium on the
character and kart screens, a Mii of their own (the console's next unused ones) and a name tag.

What ran with this build:

| Players per console | Result |
|---|---|
| 4 + 4 | lobby, votes, race starts with 8 racers |
| 4 + 3 | lobby, votes, a whole 3-lap race with 7 racers (only the console with 4 drove), results, both back at the next vote |
| 4 + 1 | lobby, votes, race starts with 5 racers |
| 4 alone, 3 alone (`lansolo`) | race starts with 4 and 3 racers |

An earlier build (flags `unlock lan4` only) also finished a 3-lap race with 4 + 1, showed the results and went on to the next vote.

Not tested:

- real consoles (speed, memory, a real network) and local wireless instead of LAN play
- a room with a console that doesn't have the mod
- 3 consoles / 12 players; 4 + 2 players
- hits between consoles (shells, bananas), battle mode, a console that leaves, lost network packets
- controllers one by one: all pads of an emulator got the same buttons

## Bugs found on the way

- **A race with exactly 4 racers crashed (77EB30) with the everyday settings.** `podium58` took it for the menu's podium scene, which also has 4
  racers. It now checks the kind of scene, too. This was not only a LAN bug: a local VS race with 4 players and "No COM" crashed the same way
  (0.12.1 has this bug), and loads now
- "Communication error" when somebody joined 3 or 4 players: their records don't fit in one network packet. They go out two at a time
- After a game with 5-8 players the player count stayed when another row of the main menu was chosen

## What limits the game

The network library (Pia) takes up to 4 players per console, the race lists have 12 entries, and the table from local player to network player
has 4. The limit of 2 is in the menus and in a few constants:

| Where (in the game version the mod supports) | What | Changed to |
|---|---|---|
| 4DA0F4, 4DA100, 4DA2E0 | local players of "wireless, 2 players" | the number chosen |
| 852348 | "is this a pair?" (== 2) | > 1 |
| 84CDE8 | records for this console's players (null pointer in the lobby when it runs out) | 4 |
| 8380B4 | what the console tells the session about its players | 4 |
| 397414 | the message with the players' records (0x118 + 0x10 bytes each) holds 0x442 bytes: 4 players gave a "communication error" when somebody joined | two at a time, in turns (it is repeated until everybody has it) |
| pages 2D, 30 | 2-player character / kart screens | the 3-4 player ones (2E, 31) |
| 7E7950 | the menu's views: kind 6 = two podiums | kind 2 = four |
| 4DC608 | "Select a second Mii" gives player 2 a Mii and a name | the same for players 3 and 4 |
| 84B98C, 849874 | the network module's copies of the two local Miis; index 2 and 3 fell on player 1's | kept |
| `LanOneOrTwo` in game.hpp: 424E94, 424F10, 4615E4, 46168C, 4E2D70, 4F8C10, 4FAD20, 532810 | "single player mode ? 1 : 2" | ? 1 : the number chosen in the menu (written when it is chosen) |

424E94 was the last blocker: it hands in the character picks of the local players. Players 3 and 4 never did, so the lobby waited forever at
"Please wait...".

## Testing with one console

`lansolo` lets one console play alone. The game disconnects when nobody else is in the room, at 829754 (lobby) and 829EA4 (race), and it greys out
OK at 4F8C10. It is for tests only. The race then ends right after the start, with 2 players as well as with 4.

In Eden: airplane mode off and a network interface that isn't `lo`.

## Testing with two emulators on one PC

- each Eden has its own data folder and runs in its own network namespace (`unshare -Urn`, a veth pair 10.77.0.1 / 10.77.0.2, no way out, no root)
- one Eden takes 5.4 GB, too much for two on a 16 GB PC. About 2.4 GB of it are pages full of zeros: `punch.c` stops Eden for a moment and
  punches them out of its guest memory file. Then it needs about 2.9 GB. Both run under a systemd memory limit
- the scripts are in `~/.cache/mk8dx-emu2/lan-scripts` (not in the repo)

## Next steps

1. Real consoles: 4 + 1 or 4 + 2, 4 + 4, then 3 x 4.
2. A room with a console without the mod.
3. Battle mode, several races in a row, a console that leaves.
