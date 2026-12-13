#include "config.hpp"

#include "picks.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

#include <cstdio>
#include <cstring>
#include <string_view>
#include <nn/fs.hpp>

namespace nn::fs {
    Result DeleteFile(char const* path);
}

namespace mk8p::config {
    namespace {
        Flags s_Flags {};

        constexpr const char DefaultText[] =
            "# mk8dx-8p feature flags (whole words; delete a word to turn it off)\n"
            "unlock\n"
            "split4\n"
            "trace\n"
            "cap4\n"
            "npad8\n"
            "probe\n"
            "keep58\n"
            "inputtrace\n"
            "crashlog\n";

        void Apply(std::string_view tok) {
            if (tok == "unlock") s_Flags.unlock = true;
            else if (tok == "split4") s_Flags.split4 = true;
            else if (tok == "trace") s_Flags.trace = true;
            else if (tok == "ctrlfix") s_Flags.ctrlfix = true;
            else if (tok == "share") s_Flags.share = true;
            else if (tok == "crashlog") s_Flags.crashlog = true;
            else if (tok == "cap4") s_Flags.cap4 = true;
            else if (tok == "npad8") s_Flags.npad8 = true;
            else if (tok == "probe") s_Flags.probe = true;
            else if (tok == "skipapplet") s_Flags.skipapplet = true;
            else if (tok == "keep58") s_Flags.keep58 = true;
            else if (tok == "inputtrace") s_Flags.inputtrace = true;
            else if (tok == "drive58") s_Flags.drive58 = true;
            else if (tok == "view5") s_Flags.view5 = true;
            else if (tok == "halfviews") s_Flags.halfviews = true;
            else if (tok == "viewprobe") s_Flags.viewprobe = true;
            else if (tok == "racerprobe") s_Flags.racerprobe = true;
            else if (tok == "copypicks") s_Flags.copypicks = true;
            else if (tok == "camprobe") s_Flags.camprobe = true;
            else if (tok == "cam58") s_Flags.cam58 = true;
            else if (tok == "human58") s_Flags.human58 = true;
            else if (tok == "items58") s_Flags.items58 = true;
            else if (tok == "views58") s_Flags.views58 = true;
            else if (tok == "bind58") s_Flags.bind58 = true;
            else if (tok == "hudalt") s_Flags.hudalt = true;
            else if (tok == "hudtest") s_Flags.hudtest = true;
            else if (tok == "sel58") s_Flags.sel58 = true;
            else if (tok == "sel8") s_Flags.sel8 = true;
            else if (tok == "dual8") s_Flags.dual8 = true;
            else if (tok == "showb") s_Flags.showb = true;
            else if (tok == "podium58") s_Flags.podium58 = true;
            else if (tok == "rateprobe") s_Flags.rateprobe = true;
            else if (tok == "layers58") s_Flags.layers58 = true;
            else if (tok == "occl58") s_Flags.occl58 = true;
            else if (tok == "xhide58") s_Flags.xhide58 = true;
            else if (tok == "wide58") s_Flags.wide58 = true;
            else if (tok == "podium8") s_Flags.podium8 = true;
            else if (tok == "pause58") s_Flags.pause58 = true;
            else if (tok == "assist58") s_Flags.assist58 = true;
            else if (tok == "rumble58") s_Flags.rumble58 = true;
            else if (tok == "padcpu58") s_Flags.padcpu58 = true;
            else if (tok == "wait58") s_Flags.wait58 = true;
            else if (tok == "stateprobe") s_Flags.stateprobe = true;
            else if (tok == "camhalf1") s_Flags.camhalf1 = true;
            else if (tok == "widebattle58") s_Flags.widebattle58 = true;
            else if (tok == "autodrive14") { s_Flags.autodrive58 = true; s_Flags.autodrive14 = true; }
            else if (tok == "hudcol58") s_Flags.hudcol58 = true;
            else if (tok == "autodrive58") s_Flags.autodrive58 = true;
            else if (tok == "podium8chars") s_Flags.podium8chars = true;
            else if (tok == "cap58") s_Flags.cap58 = true;
            else if (tok == "drivemanual") s_Flags.drivemanual = true;
            else if (tok == "padstack") s_Flags.padstack = true;
            else if (tok == "applet8") s_Flags.applet8 = true;
            else if (tok == "hudswap") s_Flags.hudswap = true;
            else if (tok == "slow58") s_Flags.slow58 = true;
            else if (tok == "phase58") s_Flags.phase58 = true;
            else if (tok == "ahead58") s_Flags.ahead58 = true;
            else if (tok == "target58") s_Flags.target58 = true;
            else if (tok == "noclip58") s_Flags.noclip58 = true;
            else if (tok == "flip58") s_Flags.flip58 = true;
            else if (tok == "frametrace") s_Flags.frametrace = true;
            else if (tok == "blank58") s_Flags.blank58 = true;
            else if (tok == "hud58") s_Flags.hud58 = true;
            else if (tok == "grid58") s_Flags.grid58 = true;
            else if (tok == "spare58") s_Flags.spare58 = true;
            else if (tok == "iconstress") s_Flags.iconstress = true;
            else if (tok == "vpad58") s_Flags.vpad58 = true;
            else if (tok == "selprobe") s_Flags.selprobe = true;
            else if (tok == "randpicks58") { s_Flags.randpicks58 = true; picks::SetRandom(true); }
            else if (tok == "vmirror58") s_Flags.vmirror58 = true;
            else if (tok == "steady58") s_Flags.steady58 = true;
            else if (tok.substr(0, 6) == "block=") s_Flags.block58 = static_cast<u32>(tok[6] - '0');
            else if (tok.substr(0, 5) == "hide=") s_Flags.hide58 = static_cast<u32>(tok[5] - '0');
            else picks::ParseToken(tok);   /* p5=.. p8= */
        }

        void Parse(const char* text, size_t len) {
            size_t i = 0;
            while (i < len) {
                char c = text[i];
                if (c == '#') {
                    while (i < len && text[i] != '\n') i++;
                    continue;
                }
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',') {
                    i++;
                    continue;
                }
                size_t start = i;
                while (i < len && !std::strchr(" \t\r\n,#", text[i])) i++;
                Apply(std::string_view(text + start, i - start));
            }
        }
    }

    const Flags& Get() { return s_Flags; }

    namespace {
        constexpr const char* BisectPath = "sd:/mk8dx-8p/bisect.txt";
        constexpr const char* BisectNextPath = "sd:/mk8dx-8p/bisect-next.txt";
        constexpr const char* BisectResultsPath = "sd:/mk8dx-8p/bisect-results.txt";
        s32 s_BisectIndex = -1;

        /* Reads a whole small file into buf (NUL-terminated); returns its length or -1. */
        long ReadSmall(const char* path, char* buf, size_t cap) {
            nn::fs::FileHandle h {};
            if (nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Read) != 0)
                return -1;
            long size = 0;
            nn::fs::GetFileSize(&size, h);
            size_t n = std::min<size_t>(size, cap - 1);
            nn::fs::ReadFile(h, 0, buf, n);
            nn::fs::CloseFile(h);
            buf[n] = 0;
            return static_cast<long>(n);
        }

        void WriteWhole(const char* path, const char* data, size_t len) {
            nn::fs::DeleteFile(path);
            nn::fs::FileHandle h {};
            if (nn::fs::CreateFile(path, len) == 0 && nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Write) == 0) {
                nn::fs::WriteFile(h, 0, data, len, nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush));
                nn::fs::CloseFile(h);
            }
        }

        void Append(const char* path, const char* data, size_t len) {
            nn::fs::CreateFile(path, 0);
            nn::fs::FileHandle h {};
            if (nn::fs::OpenFile(&h, path, nn::fs::OpenMode_Write | nn::fs::OpenMode_Append) != 0)
                return;
            long size = 0;
            nn::fs::GetFileSize(&size, h);
            nn::fs::WriteFile(h, size, data, len, nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush));
            nn::fs::CloseFile(h);
        }

        /* bisect.txt: the next config line; parses it and returns true. */
        bool LoadBisect() {
            static char lines[0x1000];
            long n = ReadSmall(BisectPath, lines, sizeof(lines));
            if (n <= 0)
                return false;
            const char* starts[32];
            size_t lens[32];
            s32 count = 0;
            for (long i = 0; i < n && count < 32;) {
                long j = i;
                while (j < n && lines[j] != '\n' && lines[j] != '\r')
                    j++;
                if (j > i && lines[i] != '#') {
                    starts[count] = lines + i;
                    lens[count] = static_cast<size_t>(j - i);
                    count++;
                }
                i = j + 1;
            }
            if (count == 0)
                return false;
            char num[16];
            s32 next = 0;
            if (ReadSmall(BisectNextPath, num, sizeof(num)) > 0)
                for (const char* p = num; *p >= '0' && *p <= '9'; p++)
                    next = next * 10 + (*p - '0');
            s_BisectIndex = next % count;
            s32 after = (s_BisectIndex + 1) % count;
            s32 len = snprintf(num, sizeof(num), "%d\n", after);
            WriteWhole(BisectNextPath, num, static_cast<size_t>(len));
            Parse(starts[s_BisectIndex], lens[s_BisectIndex]);
            char note[0x400];
            s32 m = snprintf(note, sizeof(note), "boot: config %d of %d: %.*s\n", s_BisectIndex + 1, count,
                             static_cast<int>(lens[s_BisectIndex]), starts[s_BisectIndex]);
            Append(BisectResultsPath, note, static_cast<size_t>(m));
            return true;
        }
    }

    namespace {
        constexpr const char* GuardPath = "sd:/mk8dx-8p/loadguard.txt";
        constexpr const char* GuardStagePath = "sd:/mk8dx-8p/guardstage.txt";
        /* podium guard: written while players 5-8's podium karts reload on the character screen; still there at the next start (a hang or a
         * crash mid-reload) -> podiumoff.txt, and podium8chars stays off until scripts/deploy-sd.sh removes it */
        constexpr const char* PodiumGuardPath = "sd:/mk8dx-8p/podiumguard.txt";
        constexpr const char* PodiumOffPath = "sd:/mk8dx-8p/podiumoff.txt";
        bool s_PodiumArmed = false;
        /* boot guard: with podium58, written at the start and removed after ~30 s of menu frames; still there at the next start (the game
         * died early: the 8-kart menu's intermittent null reads, see docs/STATUS.md) -> bootoff.txt, podium58 / podium8chars off */
        constexpr const char* BootGuardPath = "sd:/mk8dx-8p/bootguard.txt";
        constexpr const char* BootOffPath = "sd:/mk8dx-8p/bootoff.txt";
        bool s_BootArmed = false;
        u32 s_BootFrames = 0;
        s32 s_GuardStage = 0;
        bool s_GuardArmed = false;
    }

    /*
     * Load guard (0.9.8): a race load that hangs leaves loadguard.txt behind (written when the shared layout
     * is first applied, removed when the race's first frame runs). The next game start sees it, moves one
     * stage up in guardstage.txt and switches that stage's features off for the boot: 1 = hud58 (and the
     * frame trace), 2 = grid58, steady58 and blank58, 3 = every shared view (plain 4 screens). The stage
     * stays until scripts/deploy-sd.sh removes the file.
     */
    void ApplyGuard() {
        char buf[16];
        s32 stage = 0;
        if (ReadSmall(GuardStagePath, buf, sizeof(buf)) > 0)
            for (const char* p = buf; *p >= '0' && *p <= '9'; p++)
                stage = stage * 10 + (*p - '0');
        char mark[16];
        if (ReadSmall(GuardPath, mark, sizeof(mark)) >= 0) {
            nn::fs::DeleteFile(GuardPath);
            if (stage < 4)
                stage++;
            s32 len = snprintf(buf, sizeof(buf), "%d\n", stage);
            WriteWhole(GuardStagePath, buf, static_cast<size_t>(len));
            LOG("loadguard: the last race load never finished -> stage %d", stage);
        }
        s_GuardStage = stage;
        char pm[16];
        if (ReadSmall(PodiumGuardPath, pm, sizeof(pm)) >= 0) {
            nn::fs::DeleteFile(PodiumGuardPath);
            WriteWhole(PodiumOffPath, "1\n", 2);
            LOG("loadguard: players 5-8's podium karts never finished reloading last time -> podium8chars off");
        }
        if (s_Flags.podium8chars && ReadSmall(PodiumOffPath, pm, sizeof(pm)) >= 0) {
            s_Flags.podium8chars = false;
            LOG("loadguard: podium8chars off (podiumoff.txt; scripts/deploy-sd.sh resets it)");
        }
        if (ReadSmall(BootGuardPath, pm, sizeof(pm)) >= 0) {
            nn::fs::DeleteFile(BootGuardPath);
            WriteWhole(BootOffPath, "1\n", 2);
            LOG("loadguard: the last start never reached 30 s in the menus -> podium58 off");
        }
        if (s_Flags.podium58 && ReadSmall(BootOffPath, pm, sizeof(pm)) >= 0) {
            s_Flags.podium58 = false;
            s_Flags.podium8chars = false;
            LOG("loadguard: podium58 and podium8chars off (bootoff.txt; scripts/deploy-sd.sh resets it)");
        }
        if (s_Flags.podium58 && !s_BootArmed) {
            s_BootArmed = true;
            WriteWhole(BootGuardPath, "1\n", 2);
        }
        /* wide mode (layers58) is the newest and heaviest part of a 5-8 player race: the first thing to go (back to the time-shared views
         * when the config has them) */
        bool wide = s_Flags.layers58;
        if (stage >= 1 && wide) {
            s_Flags.layers58 = false;
            s_Flags.wide58 = false;
            s_Flags.podium8 = false;
            s_Flags.spare58 = false;
        }
        if (stage >= (wide ? 2 : 1)) {
            s_Flags.hud58 = false;
            s_Flags.frametrace = false;
        }
        s32 base = wide ? 1 : 0;   /* the old stages, one later with wide mode */
        if (stage >= 2 + base) {
            s_Flags.grid58 = false;
            s_Flags.steady58 = false;
            s_Flags.blank58 = false;
        }
        if (stage >= 3 + base) {
            s_Flags.views58 = false;
            s_Flags.bind58 = false;
        }
        if (stage > 0)
            LOG("loadguard: stage %d: %s%s switched off (scripts/deploy-sd.sh resets it)", stage, wide ? (stage > base ? "wide mode (layers58 wide58 podium8), " : "wide mode (layers58 wide58 podium8)") : "",
                stage - base <= 0 ? "" : (stage - base == 1 ? "hud58" : (stage - base == 2 ? "hud58, grid58, steady58, blank58" : "hud58 and every shared view")));
    }

    s32 GuardStage() { return s_GuardStage; }

    void GuardArm() {
        if (s_GuardArmed)
            return;
        s_GuardArmed = true;
        if (s_GuardStage < 4 && (s_Flags.hud58 || s_Flags.grid58 || s_Flags.views58 || s_Flags.layers58))
            WriteWhole(GuardPath, "1\n", 2);
    }

    void BootGuardTick() {
        if (!s_BootArmed || ++s_BootFrames < 1800)
            return;
        s_BootArmed = false;
        nn::fs::DeleteFile(BootGuardPath);
        LOG("loadguard: 30 s of menu frames: boot guard removed");
    }

    void PodiumGuardArm() {
        if (s_PodiumArmed)
            return;
        s_PodiumArmed = true;
        WriteWhole(PodiumGuardPath, "1\n", 2);
    }

    void PodiumGuardDisarm() {
        if (!s_PodiumArmed)
            return;
        s_PodiumArmed = false;
        nn::fs::DeleteFile(PodiumGuardPath);
    }

    void GuardDisarm() {
        if (!s_GuardArmed)
            return;
        s_GuardArmed = false;
        nn::fs::DeleteFile(GuardPath);
    }

    s32 BisectIndex() { return s_BisectIndex; }

    void BisectNote(const char* text) {
        if (s_BisectIndex < 0)
            return;
        char note[0x200];
        s32 m = snprintf(note, sizeof(note), "  config %d: %s\n", s_BisectIndex + 1, text);
        Append(BisectResultsPath, note, static_cast<size_t>(m));
    }

    bool LoadBase();

    bool Load() {
        bool had = LoadBase();
        ApplyGuard();
        return had;
    }

    bool LoadBase() {
        if (LoadBisect())
            return true;
        static char buf[0x4000];   /* was 0x800: play-dual8.txt grew past 2 KB and its last flags were silently dropped (2026-12-12) */
        nn::fs::FileHandle h {};
        if (nn::fs::OpenFile(&h, Path, nn::fs::OpenMode_Read) != 0) {
            Parse(DefaultText, sizeof(DefaultText) - 1);
            if (nn::fs::CreateFile(Path, sizeof(DefaultText) - 1) == 0 &&
                nn::fs::OpenFile(&h, Path, nn::fs::OpenMode_Write) == 0) {
                nn::fs::WriteFile(h, 0, DefaultText, sizeof(DefaultText) - 1,
                                  nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush));
                nn::fs::CloseFile(h);
            }
            return false;
        }
        long size = 0;
        nn::fs::GetFileSize(&size, h);
        size_t n = std::min<size_t>(size, sizeof(buf));
        nn::fs::ReadFile(h, 0, buf, n);
        nn::fs::CloseFile(h);
        Parse(buf, n);
        return true;
    }
}
