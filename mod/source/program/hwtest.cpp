#include "hwtest.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <nn/fs.hpp>

#include "config.hpp"
#include "game.hpp"
#include "gpupool.hpp"
#include "selscreen.hpp"
#include "hud.hpp"
#include "pause.hpp"
#include "sd_log.hpp"
#include "share.hpp"
#include "lib.hpp"

namespace nn::fs {
    Result DeleteFile(char const* path);
    Result RenameFile(char const* from, char const* to);
}
namespace nn::oe {
    int GetOperationMode();
    /* not imported by the game: weak, so a missing one is a null pointer and not a mod that doesn't load */
    void ReportUserIsActive() __attribute__((weak));
}

namespace mk8p::hwtest {
    namespace {
        using namespace npad;

        constexpr const char* ReportPath = "sd:/mk8dx-8p/hwtest-report.txt";
        constexpr const char* StatePath = "sd:/mk8dx-8p/hwtest-state.txt";

        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        enum Mode { Race, Battle };
        struct Scenario {
            s32 players;
            Mode mode;
            s32 cup;        /* steps to the right on the cup screen */
            u32 seconds;    /* of racing before the pause test */
            bool full;      /* to the finish and the results, then the next race */
        };
        /* the 8-player part early (it matters most), the longest last */
        constexpr Scenario Scenarios[] = {
            { 4, Race, 0, 25, false },
            { 8, Race, 0, 60, false },
            { 5, Race, 1, 40, false },
            { 6, Race, 2, 40, false },
            { 7, Race, 3, 40, false },
            { 8, Battle, 0, 60, false },
            { 2, Race, 1, 20, false },
            { 8, Race, 0, 45, true },
        };
        constexpr s32 Count = static_cast<s32>(sizeof(Scenarios) / sizeof(Scenarios[0]));

        enum Phase { Title, Menu, ModeList, Characters, Rules, Loading, Racing, Pausing, Paused, Resuming, Racing2, QuitPause, Quitting, Finishing,
                     Results, Bail, Over };
        constexpr const char* PhaseName[] = { "title screen", "main menu", "mode list", "character and kart select", "rules and course", "race loading",
                                              "racing", "pausing", "pause menu", "going on after the pause", "racing after the pause", "second pause",
                                              "quitting", "racing to the finish", "results", "going back to the main menu", "over" };

        bool s_On = false;               /* the flag */
        volatile bool s_Active = false;  /* the virtual controllers are in */
        u64 (*s_Real)() = nullptr;
        const char* s_Version = "?";

        s32 s_Index = 0, s_Deaths = 0;   /* the state file: scenario, how often it died */
        s32 s_Passed = 0, s_Failed = 0;
        Phase s_Phase = Title;
        u64 s_PhaseAt = 0, s_Next = 0, s_T0 = 0;
        s32 s_Step = 0;
        bool s_Problem = false;
        bool s_SecondRace = false;       /* after a full race: its next one */

        /* the menu cursor as the script left it: the game keeps it for the length of a boot */
        s32 s_MenuRow = 0, s_MenuCount = 2, s_ModeRow = 0;   /* (mode list: 0 Grand Prix, 1 VS race, 2 Battle) */

        volatile bool s_Shown[256] = {};
        volatile u64 s_ShownAt[256] = {};
        volatile bool s_SetupSeen = false;
        volatile u64 s_ScreenAt = 0;     /* the controller screen was skipped then */

        /* the one button press of the moment */
        volatile u32 s_PressPads = 0;
        volatile u64 s_PressButtons = 0, s_PressFrom = 0, s_PressTo = 0;
        volatile bool s_Drive = false;   /* the race pattern instead */
        volatile u64 s_DriveFrom = 0;

        /* race measurements */
        volatile u32 s_RaceFrames = 0;
        f32 s_Pos[8][3] = {};
        volatile f32 s_Dist[8] = {};
        volatile bool s_Measure = false;
        u32 s_FpsShown = 0, s_FpsFrom = 0, s_FpsFrames = 0;
        u64 s_FpsAt = 0, s_FpsFromAt = 0;
        u32 s_FpsMin = 0;
        s32 s_HudMin = 0, s_ViewMin = 0;
        u32 s_BadStart = 0, s_BoxesBefore = 0;
        s32 s_Colour = 0, s_Assists = 0;
        u32 s_AssistWas[2] = {};
        u32 s_ColourWas[2] = {};

        u64 Now() { return sdlog::NowMs(); }

        void Append(const char* data, size_t len) {
            nn::fs::CreateFile(ReportPath, 0);
            nn::fs::FileHandle h {};
            if (nn::fs::OpenFile(&h, ReportPath, nn::fs::OpenMode_Write | nn::fs::OpenMode_Append) != 0)
                return;
            long size = 0;
            nn::fs::GetFileSize(&size, h);
            nn::fs::WriteFile(h, size, data, len, nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush));
            nn::fs::CloseFile(h);
        }

        [[gnu::format(printf, 1, 2)]] void Report(const char* fmt, ...) {
            char line[320];
            va_list va;
            va_start(va, fmt);
            s32 n = std::vsnprintf(line, sizeof(line) - 1, fmt, va);
            va_end(va);
            n = std::clamp<s32>(n, 0, sizeof(line) - 2);
            LOG("hwtest: %s", line);
            line[n++] = '\n';
            Append(line, static_cast<size_t>(n));
        }

        /* the state file as scripts/deploy-sd.sh and the ready-made SD folder bring it: start from the first test */
        bool Fresh(const char* state) { return std::strncmp(state, "new", 3) == 0; }

        void SaveState(const char* phase) {
            char buf[96];
            s32 n = std::snprintf(buf, sizeof(buf), "%d %d %d %d %s\n", s_Index, s_Deaths, s_Passed, s_Failed, phase);
            nn::fs::DeleteFile(StatePath);
            nn::fs::FileHandle h {};
            if (nn::fs::CreateFile(StatePath, n) == 0 && nn::fs::OpenFile(&h, StatePath, nn::fs::OpenMode_Write) == 0) {
                nn::fs::WriteFile(h, 0, buf, n, nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush));
                nn::fs::CloseFile(h);
            }
        }

        const Scenario& Now_() { return Scenarios[s_Index < Count ? s_Index : Count - 1]; }
        u32 AllPads() { return (1u << Now_().players) - 1u; }

        void Describe(char* out, size_t cap, s32 i) {
            const Scenario& s = Scenarios[i];
            std::snprintf(out, cap, "Test %d of %d: %d players, %s", i + 1, Count, s.players,
                          s.mode == Battle ? "Balloon Battle" : s.full ? "a whole race and the next one" : "VS race");
        }

        void Go(Phase p, u64 wait = 0) {
            s_Phase = p;
            s_PhaseAt = Now();
            s_Next = s_PhaseAt + wait;
            s_Step = 0;
            SaveState(PhaseName[p]);
            LOG("hwtest: test %d: %s", s_Index + 1, PhaseName[p]);
        }

        void Press(u32 pads, u64 buttons, u64 then, u64 hold = 130) {
            u64 t = Now();
            s_PressTo = 0;
            s_PressPads = pads;
            s_PressButtons = buttons;
            s_PressFrom = t;
            s_PressTo = t + hold;
            s_Next = t + hold + then;
        }

        void Check(bool ok, const char* what) {
            Report("  %s  %s", ok ? "ok  " : "FAIL", what);
            if (!ok)
                s_Problem = true;
        }

        u32 Seconds() { return static_cast<u32>((Now() - s_PhaseAt) / 1000); }

        bool RaceRuns() {
            u8* st = pause::RaceState();
            return st != nullptr && *reinterpret_cast<s32*>(st) == 6;
        }

        void Memory(const char* when) {
            u64 total = 0, used = 0;
            svcGetInfo(&total, 6, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&used, 7, CUR_PROCESS_HANDLE, 0);
            Report("        memory %s: %lu of %lu MB used; %s", when, used >> 20, total >> 20, nn::oe::GetOperationMode() == 0 ? "handheld" : "docked");
        }

        /* before the 2-player race: the 8-player character screen and back (its pages must not be left behind in that race) */
        bool s_Detour = false;

        void StartScenario() {
            s_Detour = Now_().players == 2;
            char what[96];
            Describe(what, sizeof(what), s_Index);
            Report("%s", "");
            Report("%s%s", what, s_Deaths > 0 ? " (again)" : "");
            const auto& f = config::Get();
            if (Now_().players > 4 && config::GuardStage() > 0)
                Report("        reduced by the load guard (stage %d): %s%s", config::GuardStage(), f.layers58 ? "" : "time-shared views instead of 8 real ones",
                       f.hud58 ? "" : ", no HUD for players 5-8");
            s_Problem = false;
            s_SecondRace = false;
        }

        void Finish(const char* why) {
            s_Active = false;
            s_Drive = false;
            Report("%s", "");
            Report("%s: %d passed, %d failed, %d not run.", why, s_Passed, s_Failed, std::max(0, Count - s_Passed - s_Failed));
            Report("Your controller works again; to run the test again, start the game anew and hold + and - for 2 seconds in its first menu.");
            s_Phase = Over;
            SaveState("over");
        }

        /* the scenario is over (the main menu is up, or the script has to get there) */
        void EndScenario() {
            (s_Problem ? s_Failed : s_Passed)++;
            char what[96];
            Describe(what, sizeof(what), s_Index);
            Report("%s  %s", s_Problem ? "FAILED" : "PASSED", what);
            s_Index++;
            s_Deaths = 0;
            if (s_Index >= Count) {
                Finish("The test is complete");
                return;
            }
            StartScenario();
        }

        /* for the log: what the UI is doing, and whether a save is running */
        void LogPages() {
            uintptr_t base = exl::util::modules::GetTargetStart();
            u8* mgr = reinterpret_cast<u8* (*)()>(base + game::UiManager.offset)();
            if (mgr == nullptr)
                return;
            /* the active pages from the bottom up: a dialog opens only when those above the page with the input (+0x18C) are in state 4 or 5 (8BD480) */
            u8** active = At<u8**>(mgr, 0xB58);
            for (s32 i = 0; active != nullptr && i < At<s32>(mgr, 0xB50) && i < 64; i++)
                if (u8* p = active[i])
                    LOG("stuck: active %d: page %u (%p, class %lx): state %d -> %d, %d frames, ticks %d, owns input %d", i, At<u32>(p, game::PageId), p,
                        At<uintptr_t>(p, 0) - base, At<s32>(p, 0x120), At<s32>(p, 0x124), At<s32>(p, 0x130), p[0x158], At<u32>(p, 0x18C) & 3);
            if (u8* pp = At<u8**>(mgr, 0x30)[111])
                LOG("stuck: pause page: choice %d, owner %d, closing %d", At<s32>(pp, 0x518), pp[0x51C], pp[0x51E]);
            if (u8* save = reinterpret_cast<u8* (*)()>(base + 0x8ACEB4)())
                LOG("stuck: save manager: writing %d, allowed %d, kind %d", save[0x4C0], save[0x4EC], At<s32>(save, 0xF4));
        }

        void Stuck(const char* what) {
            LogPages();
            Report("  FAIL  stuck: %s (%u s in \"%s\")", what, Seconds(), PhaseName[s_Phase]);
            s_Problem = true;
            s_Drive = false;
            Go(Bail, 500);
        }

        void WaitForRestart() {
            Report("Close Mario Kart and start it again: the test goes on by itself.");
            s_Active = false;
            s_Drive = false;
            s_Phase = Over;
        }

        void MeasureStart() {
            for (auto& d : s_Dist)
                d = 0;
            std::memset(s_Pos, 0, sizeof(s_Pos));
            s_FpsMin = 999;
            s_FpsFrom = s_FpsShown = share::ShownFrames();
            s_FpsFromAt = s_FpsAt = Now();
            s_FpsFrames = s_RaceFrames;
            s_HudMin = s_ViewMin = 99;
            s_BadStart = hud::SlotDisagreements();
            s_Measure = true;
            s_Drive = true;
            s_DriveFrom = Now();
        }

        void MeasureTick() {
            u64 t = Now();
            if (t - s_FpsAt < 2000)
                return;
            u32 shown = share::ShownFrames();
            s_FpsMin = std::min(s_FpsMin, static_cast<u32>((shown - s_FpsShown) * 1000 / (t - s_FpsAt)));
            s_FpsShown = shown;
            s_FpsAt = t;
            s_HudMin = std::min(s_HudMin, hud::ExtraPagesUp());
            s32 views = 0;
            for (s32 k = 0; k < 4; k++)
                views += share::ExtraLayer(k) != nullptr;
            s_ViewMin = std::min(s_ViewMin, views);
        }

        void MeasureEnd() {
            s_Measure = false;
            u64 ms = std::max<u64>(1, Now() - s_FpsFromAt);
            u64 steps = (s_RaceFrames - s_FpsFrames) * 1000ul / ms;
            Report("        speed: %lu pictures/s on average, %u at the slowest; game logic %lu steps/s (60 = full speed)",
                   (share::ShownFrames() - s_FpsFrom) * 1000ul / ms, s_FpsMin == 999 ? 0 : s_FpsMin, steps);
            if (config::Get().realspeed)
                Check(steps >= 57 && steps <= 62, "the game runs at full speed whatever the picture rate");
            char line[160];
            s32 n = 0, moved = 0, players = Now_().players;
            for (s32 k = 0; k < players; k++) {
                n += std::snprintf(line + n, sizeof(line) - n, " P%d %d", k + 1, static_cast<s32>(s_Dist[k]));
                moved += s_Dist[k] > 1500.0f;
            }
            Report("        distance driven:%s", line);
            Check(moved == players, "every player's kart drives with its own controller");
            if (players > 4) {
                const auto& f = config::Get();
                if (f.hud58)
                    Check(s_HudMin >= players - 4, "players 5-8 have their own HUD");
                if (f.layers58) {
                    Check(s_ViewMin >= players - 4, "players 5-8 have their own 3D view");
                    Check(gpupool::SlotsSafe(), "enough free texture slots for all views");   /* else pink / white cells of players 2-4 */
                    gpupool::Describe(line, sizeof(line));
                    LOG("hwtest: texture slots: %s", line);
                }
                u32 bad = hud::SlotDisagreements() - s_BadStart;
                Check(bad == 0, "item boxes show what the players hold");
            }
            Memory("in the race");
        }

        void OnRacing() {   /* the race runs: driving, measured */
            if (s_Step == 0) {
                s_Step = 1;
                MeasureStart();
            }
            MeasureTick();
        }

        s32 s_MainMenus = 0;   /* how often the main menu was opened */

        /* the stop / start combination on a real controller */
        void Combo() {
            static u64 s_Since = 0, s_Poll = 0;
            static bool s_Done = false;
            u64 t = Now();
            if (t - s_Poll < 100)
                return;
            s_Poll = t;
            bool held = s_Real != nullptr && (s_Real() & (Plus | Minus)) == (Plus | Minus);
            if (!held) {
                s_Since = 0;
                s_Done = false;
                return;
            }
            if (s_Since == 0)
                s_Since = t;
            if (s_Done || t - s_Since < 2000)
                return;
            s_Done = true;
            if (s_Active) {
                Finish("Stopped with + and -");
            } else if (s_Phase == Over && s_MainMenus <= (s_Shown[33] ? 1 : 0)) {   /* title screen or the first main menu: the script has to know where the cursor is */
                s_Index = s_Deaths = s_Passed = s_Failed = 0;
                Report("%s", "");
                Report("Started again with + and -.");
                StartScenario();
                s_MenuRow = 0;
                Go(s_Shown[33] ? Menu : Title, 3000);
                s_Active = true;
            }
        }

        void Step() {
            const Scenario& sc = Now_();
            u64 t = Now();
            switch (s_Phase) {
            case Title:
                if (s_Shown[33]) {
                    Go(Menu, 14000);   /* the menu ignores input while it fades in */
                    break;
                }
                if (Seconds() > 240)
                    Finish("The main menu never opened");
                else
                    Press(1, L | R, 3500);
                break;
            case Menu: {
                const s32 players = s_Detour ? 8 : sc.players;
                if (s_Shown[36]) {
                    if (config::g_RequestedPlayers == players) {
                        Go(ModeList, 3500);
                        break;
                    }
                    s_MenuRow = 1;
                    s_MenuCount = config::g_RequestedPlayers;
                    Press(1, B, 5000);
                    break;
                }
                if (Seconds() > 150) {
                    Report("  FAIL  no way through the main menu");
                    s_Problem = true;
                    Finish("Stopped");
                    break;
                }
                if (!s_Shown[33]) {   /* the wrong row: back */
                    if (t - s_ShownAt[33] > 6000)
                        Press(1, B, 4000);
                    break;
                }
                if (s_MenuRow == 0) {
                    s_MenuRow = 1;
                    Press(1, Down, 2500);
                } else if (s_MenuCount != players) {
                    bool up = s_MenuCount < players;
                    s_MenuCount += up ? 1 : -1;
                    Press(1, up ? Right : Left, 800);
                } else {
                    Press(1, A, 6000);
                }
                break;
            }
            case ModeList:
                if (s_Shown[46] || s_Shown[45]) {
                    Go(Characters, 5000);
                    break;
                }
                if (Seconds() > 45) {
                    Stuck("the character screen never opened");
                    break;
                }
                {
                    s32 row = sc.mode == Battle ? 2 : 1;
                    if (s_ModeRow != row) {
                        Press(1, s_ModeRow < row ? Down : Up, 2000);
                        s_ModeRow += s_ModeRow < row ? 1 : -1;
                        break;
                    }
                    if (s_Step < row)   /* Battle: Balloon Battle is the first of the next list */
                        Press(1, A, 6000);
                    else
                        s_Next = t + 1000;
                }
                s_Step++;
                break;
            case Characters:
                if (s_Detour) {
                    if (Seconds() >= 6) {
                        s_Detour = false;
                        Report("        8 players' character screen opened, now back and on with %d players", sc.players);
                        Go(Menu, 0);   /* goes back by itself */
                    }
                    break;
                }
                if (s_Shown[50] || s_Shown[52] || s_Shown[54] || s_Shown[55] || s_Shown[58]) {
                    s_Colour = s_Assists = 0;
                    if (sc.players > 4) {
                        /* the game remembers the last colour, and the list goes round: another one than before is what counts */
                        Check(selscreen::BColour(0, 0x10) != s_ColourWas[0] && (sc.players < 8 || selscreen::BColour(3, 4) != s_ColourWas[1]), "players 5-8 can choose a character's colour");
                        Check(selscreen::EmptyBoxes() == s_BoxesBefore, "players 5-8's kart and glider boxes all have a picture");
                        s_BoxesBefore = selscreen::EmptyBoxes();
                    }
                    Memory("after the character screen");
                    Go(Rules, 1500);
                    break;
                }
                if (Seconds() > 120) {
                    Stuck("the character and kart screen never ended");
                    break;
                }
                if (s_Step < 7) {   /* player n + 1 goes n steps to the right: everybody has another character */
                    s_Step++;
                    u32 pads = 0;
                    for (s32 p = s_Step; p < sc.players; p++)
                        pads |= 1u << p;
                    if (pads != 0) {
                        Press(pads, Right, 450);
                        break;
                    }
                    s_Step = 7;
                }
                /* normally through after 4 presses each: somebody stands on a character this copy doesn't own (the last column); one to the left */
                if (s_Step >= 19 && s_Step % 5 == 4) {
                    s_Step++;
                    Press(AllPads(), Left, 600);
                    break;
                }
                /*
                 * More than four players: players 2, 8 (Yoshi), 4 and 5 (Shy Guy) take another colour than the first: A opens their lists, right,
                 * A takes it. Before that B closes them once, and player 8 tries Birdo (closed with B, too; without the Booster Course Pass the
                 * pick is refused).
                 */
                if (sc.players > 4 && s_Colour < 10) {
                    static const struct { u32 pads; u64 key; u64 wait; } Way[] = {
                        { 0x80, A, 1200 }, { 0x80, B, 1200 }, { 0xFE, Down, 700 }, { 0x12, Left, 700 }, { 0x80, Right, 700 }, { 0x9A, A, 1300 }, { 0x9A, B, 1300 }, { 0x9A, A, 1300 }, { 0x9A, Right, 900 }, { 0x9A, A, 1500 } };
                    if (s_Colour == 5) {   /* on their characters, no list open yet */
                        s_ColourWas[0] = selscreen::BColour(0, 0x10);
                        s_ColourWas[1] = selscreen::BColour(3, 4);
                    }
                    const auto& w = Way[s_Colour++];
                    Press(w.pads & AllPads(), w.key, w.wait);
                    break;
                }
                /* the last player's window on the parts screen, with that of the player on the same local slot (four before) open, too: every switch there
                 * and back, then the other player's smart steering; nobody else's settings may move.
                 * (the game has no auto-accelerate in battles, for anybody) */
                if (sc.players > 4 && selscreen::Phase() == 1 && s_Assists < 11) {
                    static const struct { u64 key, wait; } Way[] = { { 0, 2000 }, { Plus, 1200 }, { L, 700 }, { R, 700 }, { Y, 700 }, { Y, 700 }, { R, 700 }, { L, 700 }, { L, 700 }, { L, 700 }, { Plus, 1000 } };
                    const s32 last = sc.players - 1;
                    if (s_Assists == 0 || s_Assists == 5 || s_Assists == 8 || s_Assists == 9) {
                        u32 others = 0;
                        for (s32 p = 0; p < last; p++)
                            others = others << 3 | pause::Assists(p);
                        const u32 own = pause::Assists(last);
                        LOG("hwtest: assists: the others' %o, player %d's %o", others, last + 1, own);
                        if (s_Assists == 0) {
                            s_AssistWas[0] = others;
                            s_AssistWas[1] = own;
                        } else if (s_Assists == 5) {
                            Check((own ^ s_AssistWas[1]) == (sc.mode == Battle ? 5u : 7u) && others == s_AssistWas[0], "the last player's assist buttons on the parts screen switch their own settings");
                        } else if (s_Assists == 9) {   /* the players before `last` are packed three bits each, player last - 1 lowest: the mate is three up */
                            Check(own == s_AssistWas[1] && others == (s_AssistWas[0] ^ 1u << 3 * 3), "with both windows open, player 1-4's button switches only theirs");
                        } else {
                            Check(own == s_AssistWas[1] && others == s_AssistWas[0], "and back");
                        }
                    }
                    const s32 step = s_Assists++;
                    const auto& w = Way[step];
                    Press(w.key == Plus ? 1u << last | 1u << (last - 4) : step == 8 || step == 9 ? 1u << (last - 4) : 1u << last, w.key, w.wait);
                    break;
                }
                /* players 1-4 and 5-8 in turns; character, then three times for the parts */
                Press(s_Step++ % 2 == 1 || sc.players <= 4 ? AllPads() & 0xF : AllPads() & 0xF0, A, 1400);
                break;
            case Rules:
                if (s_SetupSeen) {
                    Go(Loading, 0);
                    break;
                }
                if (Seconds() > 90) {
                    Stuck("no race started from the rules and course screens");
                    break;
                }
                if (s_Shown[54] && s_Step < sc.cup) {
                    s_Step++;
                    Press(1, Right, 900);
                } else {
                    Press(1, A, 2800);
                }
                break;
            case Loading:
                if (RaceRuns()) {
                    Report("  ok    the race loaded and started (%u s with the course intro)", Seconds());
                    Go(s_SecondRace ? Racing : sc.full ? Finishing : Racing, 0);
                    break;
                }
                if (Seconds() > 180) {   /* the state file still says "race loading": the next start counts it like a hang (load guard, the same test again) */
                    Report("  FAIL  the race never started");
                    WaitForRestart();
                } else if (s_Shown[110] && t - s_ShownAt[110] > 4000) {
                    Press(1, A, 3000);   /* the flight over the course */
                }
                break;
            case Racing: {
                OnRacing();
                u32 secs = s_SecondRace ? 15 : sc.seconds;
                if (Seconds() < secs)
                    break;
                MeasureEnd();
                Go(Pausing, 0);
                break;
            }
            case Pausing:      /* the last player pauses */
            case QuitPause: {  /* another one does */
                if (pause::Paused() || s_Shown[111] || s_Shown[129]) {
                    s_Drive = false;
                    Go(s_Phase == Pausing ? Paused : Quitting, 2500);
                    break;
                }
                if (Seconds() > 25) {
                    Stuck("the pause menu never came");
                    break;
                }
                if (s_Drive) {   /* everybody lets go first: a held A would pick "Resume" at once */
                    s_Drive = false;
                    s_Next = t + 400;
                    break;
                }
                s32 p = s_Phase == Pausing ? sc.players - 1 : sc.players > 4 ? 4 : 0;
                Press(1u << p, Plus, 2500);
                break;
            }
            case Paused:
                if (s_Step == 0)
                    Check(true, sc.players > 4 ? "the last player (5-8) pauses the race" : "the last player pauses the race");
                /* one player's assist buttons there and back (the last one, then player 1 or 3): nobody else's settings may move */
                if (s_Step < 8) {
                    const s32 p = s_Step < 4 ? sc.players - 1 : sc.players > 3 ? 2 : 0;
                    u32 all = 0;
                    for (s32 i = 0; i < sc.players; i++)
                        all = all << 3 | pause::Assists(i);
                    if (s_Step % 4 == 0)
                        s_AssistWas[0] = all;
                    else if (s_Step % 4 == 2) {
                        LOG("hwtest: assists in the pause menu: %o, now %o", s_AssistWas[0], all);
                        Check((all ^ s_AssistWas[0]) == (sc.mode == Battle ? 1u : 3u) << 3 * (sc.players - 1 - p), s_Step < 4 ? "the last player's assist buttons in the pause menu switch their own settings"
                                                                                                    : "another player's do, too");
                    }
                    Press(1u << p, s_Step % 2 == 0 ? L : R, 700);
                    s_Step++;
                    break;
                }
                /* everybody's assist buttons twice: smart steering, auto-accelerate */
                if (s_Step < 12) {
                    Press(AllPads(), s_Step < 10 ? L : R, 700);
                    s_Step++;
                    break;
                }
                Go(Resuming, 0);
                break;
            case Resuming:
                if (!s_Shown[111] && !s_Shown[129] && !pause::Paused() && RaceRuns()) {
                    Check(true, "the pausing player goes on with the race");
                    Go(Racing2, 0);
                    s_Drive = true;
                    break;
                }
                if (Seconds() > 25) {
                    Stuck("the race never went on after the pause");
                    break;
                }
                Press(1u << (sc.players - 1), A, 3500);
                break;
            case Racing2:
                if (Seconds() >= 6)
                    Go(QuitPause, 0);
                break;
            case Quitting:
                if (s_Shown[33]) {
                    Check(true, "another player quits to the main menu");
                    s_Drive = false;
                    s_SetupSeen = false;
                    EndScenario();
                    if (s_Phase != Over)
                        Go(Menu, 9000);
                    break;
                }
                if (Seconds() > 60) {
                    Stuck("quitting never led to the main menu");
                    break;
                }
                {
                    u32 pad = 1u << (sc.players > 4 ? 4 : 0);
                    if (s_Step == 0)
                        Press(pad, Down, 900);
                    else if (s_Step < 3)
                        Press(pad, A, 1800);
                    else
                        s_Next = t + 500;
                    s_Step++;
                }
                break;
            case Finishing: {
                OnRacing();
                if (s_Step == 1 && Seconds() >= sc.seconds) {
                    MeasureEnd();
                    s_Step = 2;   /* from here the game's driver takes over (AutoDrive) */
                }
                s32 done = 0;
                for (s32 k = 0; k < sc.players; k++)
                    done += share::Finished(k);
                if (done == sc.players) {
                    Report("  ok    all %d players finished the race (%u s)", sc.players, Seconds());
                    s_Drive = false;
                    s_SetupSeen = false;
                    Go(Results, 9000);
                    break;
                }
                if (Seconds() > 660)
                    Stuck("not every player finished");
                break;
            }
            case Results:
                if (s_SetupSeen) {
                    Check(true, "the results came and the next race was started");
                    s_SecondRace = true;
                    Go(Loading, 0);
                    break;
                }
                if (Seconds() > 120) {
                    Stuck("the results never led to the next race");
                    break;
                }
                Press(1, A, 3500);
                break;
            case Bail:
                if (s_Shown[33]) {
                    s_SetupSeen = false;
                    EndScenario();
                    if (s_Phase != Over)
                        Go(Menu, 9000);
                    break;
                }
                if (Seconds() > 60) {
                    /* the next start of the game goes on with the next test */
                    EndScenario();
                    if (s_Phase == Over)
                        break;
                    SaveState("restart");
                    WaitForRestart();
                    break;
                }
                /* a race: pause and quit; menus: back */
                if (RaceRuns() || pause::Paused()) {
                    static const u64 Keys[] = { Plus, Down, A, A };
                    Press(1, Keys[s_Step++ & 3], 2000);
                } else {
                    Press(1, B, 1800);
                }
                break;
            case Over:
                break;
            }
        }
    }

    bool Active() { return s_Active; }
    bool Virtual(u32 id) { return s_Active && (id < 8 || id == 0x20); }
    /* the handheld controls are away: a console held in the hands plays like a docked one */
    u32 Style(u32 id) { return id < 8 ? StyleFullKey : 0; }

    void State(u32 id, StateRaw* st) {
        *st = {};
        u64 t = Now();
        st->sampling = static_cast<s64>(t / 5);
        if (id >= 8)
            return;
        st->attributes = 1;   /* connected */
        if (t >= s_PressFrom && t < s_PressTo) {
            if (s_PressPads & (1u << id))
                st->buttons = s_PressButtons;
            return;
        }
        if (!s_Drive || static_cast<s32>(id) >= Now_().players)
            return;
        /* driving: accelerate, sway a little (each player at another time; smart steering keeps the kart on the course), use items now and
         * then, drift, look back */
        u64 d = t - s_DriveFrom + id * 1170;
        st->buttons = A;
        s32 phase = static_cast<s32>(d % 4400);
        s32 tri = phase < 2200 ? phase : 4400 - phase;       /* 0..2200..0 */
        st->lx = (tri - 1100) * (StickMax / 3300);           /* +- a third */
        if (config::Get().p1wild && id == 0 && t - s_DriveFrom > 9000) {   /* straight on into the next wall, and on against it */
            st->lx = 0;
            return;
        }
        if (d % 6000 < 150)
            st->buttons |= L;
        if (d % 13000 < 500)
            st->buttons |= R;
        if (d % 17000 < 400)
            st->buttons |= X;
    }

    void OnPage(s32 id, bool show) {
        if (!s_On || id < 0 || id >= 256)
            return;
        s_Shown[id] = show;
        s_ShownAt[id] = Now();
        if (id == 33 && show)
            s_MainMenus++;
    }

    void ControllerScreenSkipped() { s_ScreenAt = Now(); }

    void OnRaceSetup() { s_SetupSeen = true; }

    bool AutoDrive() { return s_Active && s_Phase == Finishing && s_Step == 2; }

    void RaceFrame(u8* dir) {
        if (!s_On || dir == nullptr)
            return;
        s_RaceFrames = s_RaceFrames + 1;
        if (!s_Measure || s_RaceFrames % 30 != 0)
            return;
        s32 n = At<s32>(dir, game::DirectorKartCount);
        for (s32 k = 0; k < 8 && k < n; k++) {
            u8* kart = At<u8**>(dir, game::DirectorKarts)[k];
            u8* unit = kart != nullptr ? At<u8*>(kart, game::KartInfo) : nullptr;
            if (unit == nullptr)
                continue;
            const f32* p = &At<f32>(unit, game::UnitPosition);
            f32 x = p[0] - s_Pos[k][0], z = p[2] - s_Pos[k][2];
            f32 step = __builtin_sqrtf(x * x + z * z);
            if ((s_Pos[k][0] != 0 || s_Pos[k][2] != 0) && step < 3000.0f)
                s_Dist[k] = s_Dist[k] + step;
            s_Pos[k][0] = p[0];
            s_Pos[k][2] = p[2];
        }
    }

    void Tick() {
        if (!s_On)
            return;
        /*
         * The controller screen is a system applet: the game switches players 1-4's input off (7C6218) before it, and when the applet has gone
         * and the game is in front again, PlayerMgr +0x204 is set; its calc (86B0BC) then gives the controllers to the players and switches the
         * input on. Without the applet nothing sets it (run 4: the menu stood still for good), so do that here.
         */
        if (s_ScreenAt != 0 && Now() - s_ScreenAt > 400) {
            s_ScreenAt = 0;
            if (u8* mgr = reinterpret_cast<u8* (*)()>(exl::util::modules::GetTargetStart() + game::GetPlayerMgr)())
                __atomic_store_n(&At<s32>(mgr, 0x204), 1, __ATOMIC_RELEASE);
        }
        Combo();
        if (!s_Active)
            return;
        static u64 s_Awake = 0;
        u64 t = Now();
        if (t - s_Awake > 20000) {   /* nobody touches the console: keep it from going to sleep */
            s_Awake = t;
            if (nn::oe::ReportUserIsActive != nullptr)
                nn::oe::ReportUserIsActive();
        }
        if (t >= s_Next)
            Step();
    }

    bool FreshStart() {
        char buf[16] = {};
        nn::fs::FileHandle h {};
        if (nn::fs::OpenFile(&h, StatePath, nn::fs::OpenMode_Read) != 0)
            return true;
        nn::fs::ReadFile(h, 0, buf, 3);
        nn::fs::CloseFile(h);
        return Fresh(buf);
    }

    void Init(const char* version, u64 (*realButtons)()) {
        if (!config::Get().hwtest)
            return;
        s_On = true;
        s_Real = realButtons;
        s_Version = version;
        s_T0 = Now();
        char buf[128] = {};
        nn::fs::FileHandle h {};
        bool have = nn::fs::OpenFile(&h, StatePath, nn::fs::OpenMode_Read) == 0;
        if (have) {
            long size = 0;
            nn::fs::GetFileSize(&size, h);
            nn::fs::ReadFile(h, 0, buf, std::min<size_t>(size, sizeof(buf) - 1));
            nn::fs::CloseFile(h);
        }
        if (!have || Fresh(buf)) {
            nn::fs::DeleteFile(ReportPath);
            Report("mk8dx-8p %s: automatic test on the console, %d tests", version, Count);
            StartScenario();
        } else {
            s32 v[4] = {}, i = 0;
            const char* p = buf;
            for (; i < 4; i++) {
                while (*p == ' ')
                    p++;
                for (; *p >= '0' && *p <= '9'; p++)
                    v[i] = v[i] * 10 + (*p - '0');
            }
            while (*p == ' ')
                p++;
            char* nl = std::strchr(buf, '\n');
            if (nl != nullptr)
                *nl = 0;
            s_Index = v[0];
            s_Deaths = v[1];
            s_Passed = v[2];
            s_Failed = v[3];
            if (std::strcmp(p, "over") == 0 || s_Index >= Count) {
                s_Phase = Over;
                LOG("hwtest: the test is over (sd:/mk8dx-8p/hwtest-report.txt); + and - for 2 s runs it again");
                return;
            }
            bool waiting = std::strcmp(p, PhaseName[Menu]) == 0 || std::strcmp(p, PhaseName[Bail]) == 0 || std::strcmp(p, PhaseName[Title]) == 0;
            /* keep the log of the start that ended early: the log only remembers one */
            char kept[64];
            std::snprintf(kept, sizeof(kept), "sd:/mk8dx-8p/hwtest-log-%d-%d.txt", s_Index + 1, s_Deaths + 1);
            nn::fs::DeleteFile(kept);
            nn::fs::RenameFile(sdlog::PrevPath, kept);
            if (std::strcmp(p, "restart") == 0) {
                StartScenario();
                Go(Title, 20000);
                s_Active = true;
                return;
            }
            s_Deaths++;
            Report("  %s  the game ended (crash, hang or closed) at: %s; its log is %s", waiting ? "note" : "FAIL", p, kept + 4);
            /* a crash while loading makes the load guard switch parts of the mod off: the same test again with less */
            bool again = waiting ? s_Deaths < 3 : (std::strcmp(p, PhaseName[Loading]) == 0 && config::GuardStage() > 0 && s_Deaths <= 4);
            if (!again) {
                s_Problem = true;
                char what[96];
                Describe(what, sizeof(what), s_Index);
                Report("FAILED  %s", what);
                s_Failed++;
                s_Index++;
                s_Deaths = 0;
            }
            if (s_Index >= Count) {
                Finish("The test is complete");
                return;
            }
            StartScenario();
        }
        Go(Title, 20000);
        s_Active = true;
    }
}
