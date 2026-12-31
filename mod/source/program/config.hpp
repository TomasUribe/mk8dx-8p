#pragma once

#include <common.hpp>

/*
 * Feature flags from sd:/mk8dx-8p/config.txt: whole tokens separated by spaces,
 * commas or newlines; '#' starts a comment. A missing file means the defaults and
 * is written out with them so it can be edited.
 */
namespace mk8p::config {
    constexpr const char* Path = "sd:/mk8dx-8p/config.txt";

    struct Flags {
        bool unlock = false;   /* skip the "Switch 2 only" dialog for 5-8 players */
        bool split4 = false;   /* give 5-8 players the 4-way split setup the game uses for 3-4 */
        bool trace = false;    /* log menu events, page transitions, controller applet calls */
        bool ctrlfix = false;  /* GetFreeController searches every controller object, not just ids 0-3 */
        bool share = false;    /* if none is free, share one instead of returning NULL (crash) */
        bool crashlog = false; /* log the abort reason / exception context to log.txt when the game crashes */
        bool cap4 = false;     /* picking 5-8 runs the game as 4 local players (the rest become CPU-kart drivers) */
        bool npad8 = false;    /* keep controller slots No1-No8 + handheld supported in every mode */
        bool probe = false;    /* in races: log the kart table and button changes on controllers No5-No8 */
        bool skipapplet = false; /* with more than 4 picked, skip the controller screen. FREEZES the menu (run 4): the
                                    game waits for the applet's focus change. Kept only for experiments. */
        bool keep58 = false;   /* with more than 4 players picked, ignore disconnects of controllers No5-No8 */
        bool inputtrace = false; /* in races: log controller 1 buttons -> action flags -> kart 0 input on change */
        bool drive58 = false;  /* players 5-8 drive CPU karts 4..7 with controllers No5-No8 */
        bool view5 = false;    /* experiment: player 4's screen follows kart 5 (player 5) */
        bool halfviews = false; /* experiment: the 4 quadrant views use the left half of their quadrant */
        bool viewprobe = false; /* log the view configuration and screen slots at race start */
        bool racerprobe = false; /* log the 12 racer configs (character / kart parts) during race loading */
        bool copypicks = false; /* players 5-8 get the same character and kart parts as players 1-4 */
        bool camprobe = false; /* log camera-to-view binding and, in races, camera and kart positions once a second */
        bool cam58 = false;    /* karts 5-8 get a player (active) kart camera, built as for players 1-4 */
        bool human58 = false;  /* karts 5-8's driver units are built as human ones (camera, stats) */
        bool items58 = false;  /* players 5-8 use items: their button / stick feed the karts' item owners */
        bool views58 = false;  /* quadrant v shows player v+1 (left half) and player v+5 (right half), see share.hpp */
        bool bind58 = false;   /* views58 by rebinding the views every frame (fallback method) */
        bool flip58 = false;   /* views58 with the halves' cameras swapped (if they come out on the wrong side) */
        bool slow58 = false;   /* views58 switches every two shown frames (run 12: state is taken every other frame) */
        bool phase58 = false;  /* slow58 pairs start on an odd shown-frame count */
        bool ahead58 = false;  /* views58 applies the next pair's camera one frame early (on the uncaptured frame) */
        bool target58 = false; /* the shared views' target kart follows the half too (course visibility, HUD data) */
        bool noclip58 = false; /* shared quarters ignore course clip areas (run 13: track pieces hidden for player 5) */
        s32 testitem = -1;     /* testitem=N (testing): player 1's item boxes always give item N (5 = Blooper) */
        u32 block58 = 0;       /* block=N: frames per half (0 = 2, or 3 with steady58) */
        u32 hide58 = 1;        /* hide=N: frames at the start of each block the shared layer is hidden (blank58) */
        bool applet8 = false;  /* the controller prompt of a 5-8 player start is called for up to 8 players (keeps pads 5-8 connected) */
        bool padstack = false; /* probe: call chains of the controller state reads (who reads the pads in menus) */
        bool layers58 = false; /* views58: players 5-8 drawn by four extra 3D layers every frame instead of sharing players 1-4's */
        bool occl58 = false;   /* layers58 experiment: clear bit 0 of the model view calc mask */
        bool xhide58 = false;
        bool podium8 = false;
        bool autodrive58 = false;   /* testing: every kart drives itself after the countdown (races finish without input) */
        bool podium8chars = false;   /* podium58: karts 5-8 of the character screen's podium show players 5-8's characters (podium guard in config.cpp) */
        bool wide58 = false;   /* layers58: models get 8 real view slots */
        bool cap58 = false;    /* layers58 experiment: cap the model view calc count at 4 */  /* layers58 experiment: extra layers placed but never made visible */
        bool rateprobe = false; /* probe: scene calc rates */
        bool podium58 = false; /* dual8: the menu builds 8 podium karts (players 5-8's 3D podiums) */
        bool showb = false;    /* dual8 debug: leave B's icon sprites visible */
        bool drivemanual = false; /* dual8 debug: move B's cursors from pads 5-8 directly instead of through the game's input words */
        bool dual8 = false;    /* sel8: instance B of the select pages for players 5-8 (all 8 pick at once), experimental */
        bool sel8 = false;     /* 8-panel select screen (Switch 2 style), experimental */
        bool sel58 = false;    /* players 5-8 pick in a second round of the select screens (experimental) */
        bool hudtest = false;  /* experiment: hud58 shows only player v+5's HUD pane (does the extra page draw at all?) */
        bool hudalt = false;   /* experiment: the shared quadrants' HUD alternates between both players too */
        bool blank58 = false;  /* views58 + slow58: shared views draw only on the second frame of each pair (Minus switches it) */
        bool grid58 = false;   /* 5-8 players: Switch 2's grids (3x2 for 5-6, 4x2 for 7-8) instead of split quarters */
        bool iconstress = false; /* test: dual8's parts icon requests for players 5-8 use 6 extra distinct characters (heap headroom check) */
        bool spare58 = false;  /* layers58 + grid58, 5 / 7 players: Switch 2's spare cell (bottom right, a chase camera on the leader) */
        bool steady58 = false; /* slow58 + blank58: 3 frames per half (2 shown), so no pairing can freeze a view (~10 pictures/s) */
        bool vpad58 = false;   /* players 5-8 without a controller are driven by a virtual autopilot pad (testing) */
        bool vmirror58 = false; /* ... or by a copy of player 1's pad */
        bool randpicks58 = false; /* players 5-8 get random characters and kart parts every race (config p5=..p8= fields win) */
        bool selprobe = false; /* probe: log every UI page opened / shown / hidden (names), to map the character / kart select flow */
        bool hwtest = false;   /* the automatic test for a real console: virtual controllers and a script (hwtest.cpp) */
        bool slotprobe = false; /* probe: log what every player holds and what their item box shows, and every disagreement */
        bool hudcol58 = false; /* hud58: players 5 and 6 get the red / blue team colours on their item box, lap and coin parts (Switch 2: red, blue) */
        bool autodrive14 = false; /* testing: autodrive58 for players 1-4 only (do players 5-8 get cut off when 1-4 finish?) */
        bool stateprobe = false; /* probe: log the race state word's address once a race runs */
        bool camhalf1 = false; /* test: the shared views always take kart v+4's camera (does the picture follow the camera at all?) */
        bool widebattle58 = false; /* layers58 + wide58 set up at boot, but used only in battles (races keep the time-shared views58) */
        bool wait58 = false;   /* the race also waits for players 5-8 to finish (they used to be cut off when players 1-4 were done) */
        bool padcpu58 = false; /* a player 5-8 whose controller is gone for 3 s gets the CPU to drive their kart until it is back */
        bool rumble58 = false; /* players 5-8's controllers rumble (hits, spins, boosts) like players 1-4's */
        bool assist58 = false; /* testing: players 5-8 start with smart steering and auto-accelerate on */
        bool pause58 = false;  /* players 5-8 can pause the race (Plus / Minus on their controller); that controller then runs the pause menu */
        bool hud58 = false;    /* views58: a race HUD for players 5-8 (an extra RaceView page per shared quarter) */
        bool verbose = false;  /* the periodic and per-button log lines too (each line is an SD card write on a game thread) */
        bool realspeed = false; /* full game speed below 60 pictures a second: the race runs the missing logic steps (pace.cpp) */
        bool p1wild = false;    /* testing (hwtest): player 1 without smart steering, stuck at walls like on the console */
        bool nosndsteps = false; /* testing: catch-up steps without the sound jobs (0.11.4+ until 2026-12-24) */
        bool spread58 = false;  /* players 5-8's views are recorded on whichever core is free, not all after player 1's (layers58) */
        bool full58 = false;    /* players 5-8's views are drawn in every frame even when players 1-4's take turns (share.cpp AlternateExtraViews) */
        bool redraw60 = false;  /* 3 and more views: each is drawn anew in every frame, not every other one (off: more work for the graphics chip) */
        s32 sndsolo = -1;      /* testing: only the sounds of this kart (0-9) start */
        bool nobgm = false;    /* testing: no music and no course sounds */
        bool sound58 = false;   /* players 5-8 hear their own kart like players 1-4 (sounds.hpp) */
        bool wind58 = false;    /* 5-8 players: the wind noise of several slipstreams at once is as loud as that of one */
        bool lan4 = false;     /* wireless and LAN play with up to 4 players on this console (main menu: 1p to 4p) */
        bool lansolo = false;  /* testing, lan4: a network race starts with this console alone (the game: "StandaloneAfterFixedPlayer") */
        bool windtest = false;  /* testing: every kart starts a slipstream's wind and keeps it; wind58 off and on every 2.5 s */
        bool sndlog = false;    /* testing: the name of every sound effect of a race, with its time */
        bool sndprobe = false;  /* log how the race's sound treats every kart */
        bool calcprof = false;  /* testing: what a race's logic step spends its time on, logged at the end of the race (pace.cpp) */
        u32 fpscap = 0;         /* testing: at most this many pictures a second in races (0 = off) */
        bool turbo = false;     /* testing: nine logic steps a picture while a race runs, to reach its end quickly (needs realspeed) */
        bool frametrace = false; /* probe: per-frame order of the calc / camera / draw steps around race start and pauses */
    };

    /* Player count picked in the title menu (2-8), before cap4 lowers it. 0 = none yet. */
    inline s32 g_RequestedPlayers = 0;

    const Flags& Get();
    void LogFlags(bool hadConfig);   /* the flags that are on, and words the file has that are no flag */
    /* Reads the file (SD must be mounted). Returns false if the file was missing (defaults used). */
    bool Load();
    /* Load guard (see ApplyGuard): arm when a 5-8 player race starts loading, disarm at its first frame. */
    void GuardArm();
    void GuardDisarm();
    /* podium8chars: a podium kart reload is running (armed) / all done (disarmed); see config.cpp */
    void PodiumGuardArm();
    /* every UI scene update: removes the boot guard after ~10 s */
    void BootGuardTick();
    void PodiumGuardDisarm();
    s32 GuardStage();
    /*
     * Bisecting without the PC: if sd:/mk8dx-8p/bisect.txt exists, each boot takes its next non-comment line
     * (a whole config on one line) instead of config.txt, round robin (bisect-next.txt keeps the index), and
     * notes go to bisect-results.txt. Returns the line's index, -1 when not bisecting.
     */
    s32 BisectIndex();
    void BisectNote(const char* text);
}
