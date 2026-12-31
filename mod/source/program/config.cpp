#include "config.hpp"

#include "hwtest.hpp"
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

        struct Word { const char* name; bool Flags::* flag; };
#define F(name) { #name, &Flags::name },
        constexpr Word Words[] = {
            F(unlock) F(split4) F(trace) F(ctrlfix) F(share) F(crashlog) F(cap4) F(npad8) F(probe) F(skipapplet) F(keep58)
            F(inputtrace) F(drive58) F(view5) F(halfviews) F(viewprobe) F(racerprobe) F(copypicks) F(camprobe) F(cam58)
            F(human58) F(items58) F(views58) F(bind58) F(hudalt) F(hudtest) F(sel58) F(sel8) F(dual8) F(showb) F(podium58)
            F(rateprobe) F(layers58) F(occl58) F(xhide58) F(wide58) F(podium8) F(pause58) F(assist58) F(rumble58) F(padcpu58)
            F(wait58) F(stateprobe) F(camhalf1) F(widebattle58) F(hudcol58) F(autodrive58) F(podium8chars) F(cap58)
            F(drivemanual) F(padstack) F(applet8) F(slow58) F(phase58) F(ahead58) F(target58) F(noclip58) F(flip58)
            F(frametrace) F(blank58) F(hud58) F(grid58) F(spare58) F(iconstress) F(vpad58) F(selprobe) F(slotprobe) F(hwtest) F(vmirror58) F(steady58)
            F(randpicks58) F(verbose) F(realspeed) F(calcprof) F(p1wild) F(nosndsteps) F(spread58) F(sndprobe) F(sndlog) F(nobgm) F(wind58) F(sound58) F(redraw60) F(full58) F(turbo) F(windtest) F(lan4) F(lansolo)
        };
#undef F

        /* words that are no flag (a typo switches a feature off without a trace otherwise): logged with the flags */
        char s_Unknown[200];
        size_t s_UnknownLen = 0;
        bool s_Truncated = false;

        void Apply(std::string_view tok) {
            for (const Word& w : Words)
                if (tok == w.name) {
                    s_Flags.*w.flag = true;
                    if (tok == "randpicks58")
                        picks::SetRandom(true);
                    return;
                }
            if (tok == "autodrive14") {
                s_Flags.autodrive58 = true;
                s_Flags.autodrive14 = true;
            } else if (tok.size() == 9 && tok.substr(0, 8) == "sndsolo=" && tok[8] >= '0' && tok[8] <= '9') {
                s_Flags.sndsolo = tok[8] - '0';
            } else if (tok.size() >= 10 && tok.size() <= 11 && tok.substr(0, 9) == "testitem=" && tok[9] >= '0' && tok[9] <= '9') {
                s_Flags.testitem = tok[9] - '0';
                if (tok.size() == 11 && tok[10] >= '0' && tok[10] <= '9')
                    s_Flags.testitem = s_Flags.testitem * 10 + (tok[10] - '0');
            } else if (tok.size() == 7 && tok.substr(0, 6) == "block=" && tok[6] >= '0' && tok[6] <= '9') {
                s_Flags.block58 = static_cast<u32>(tok[6] - '0');
            } else if (tok.size() == 9 && tok.substr(0, 7) == "fpscap=" && tok[7] >= '1' && tok[7] <= '9' && tok[8] >= '0' && tok[8] <= '9') {
                s_Flags.fpscap = static_cast<u32>((tok[7] - '0') * 10 + (tok[8] - '0'));
            } else if (tok.size() == 6 && tok.substr(0, 5) == "hide=" && tok[5] >= '0' && tok[5] <= '9') {
                s_Flags.hide58 = static_cast<u32>(tok[5] - '0');
            } else if (!picks::ParseToken(tok) && s_UnknownLen + tok.size() + 2 < sizeof(s_Unknown)) {   /* p5=.. p8= */
                s_Unknown[s_UnknownLen++] = ' ';
                std::memcpy(s_Unknown + s_UnknownLen, tok.data(), tok.size());
                s_UnknownLen += tok.size();
                s_Unknown[s_UnknownLen] = 0;
            }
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

    void LogFlags(bool hadConfig) {
        char buf[400];
        size_t n = 0;
        auto flush = [&] {
            LOG("config %s:%s", hadConfig ? "read" : "missing (defaults written)", n != 0 ? buf : " no flags");
            n = 0;
        };
        for (const Word& w : Words) {
            if (!(s_Flags.*w.flag))
                continue;
            if (n + std::strlen(w.name) + 4 > sizeof(buf))
                flush();
            n += static_cast<size_t>(snprintf(buf + n, sizeof(buf) - n, " %s=1", w.name));
        }
        if (n + 24 > sizeof(buf))
            flush();
        n += static_cast<size_t>(snprintf(buf + n, sizeof(buf) - n, " block=%u hide=%u", s_Flags.block58, s_Flags.hide58));
        flush();
        if (s_UnknownLen != 0)
            LOG("config: unknown words (typos?):%s", s_Unknown);
        if (s_Truncated)
            LOG("config: the file is longer than 16 KB: its end was not read");
    }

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
        /* Closing from HOME can leave either marker behind. Allow one retry before falling back.
         * The old "1" markers count as one interruption. Old off files also recover after a stable start. */
        constexpr const char* PodiumGuardPath = "sd:/mk8dx-8p/podiumguard.txt";
        constexpr const char* PodiumOffPath = "sd:/mk8dx-8p/podiumoff.txt";
        bool s_PodiumArmed = false;
        bool s_PodiumRetry = false;
        constexpr const char* BootGuardPath = "sd:/mk8dx-8p/bootguard.txt";
        constexpr const char* BootOffPath = "sd:/mk8dx-8p/bootoff.txt";
        bool s_BootArmed = false;
        bool s_PodiumsOff = false;

        bool RetryGuard(const char* path, const char* offPath) {
            char marker[4];
            if (ReadSmall(path, marker, sizeof(marker)) < 0)
                return false;
            if (marker[0] != '2')
                return true;
            nn::fs::DeleteFile(path);
            WriteWhole(offPath, "1\n", 2);
            LOG("loadguard: two interruptions in a row (%s)", path);
            return false;
        }

        void WriteStage(s32 stage) {
            char buf[8];
            if (stage <= 0)
                nn::fs::DeleteFile(GuardStagePath);
            else
                WriteWhole(GuardStagePath, buf, static_cast<size_t>(snprintf(buf, sizeof(buf), "%d\n", static_cast<int>(stage))));
        }

        u32 s_BootFrames = 0;
        s32 s_GuardStage = 0;
        bool s_LoadRetry = false;   /* the last race load was interrupted once: this is its second try */
        bool s_GuardArmed = false;
    }

    /*
     * Load guard (0.9.8): a race load that hangs leaves loadguard.txt behind (written when the shared layout is first applied, removed when the
     * race's first frame runs). So does closing the game from HOME in those two seconds: the first time the race is only tried again. Two in a
     * row move guardstage.txt one stage up, whose features are off: 1 = wide mode (with the podiums that need its files), 2 = hud58 (and the
     * frame trace), 3 = grid58, steady58 and blank58, 4 = every shared view (plain 4 screens). A race that loads takes it one stage down again
     * for the next start. The hardware test goes up at the first one and stays there.
     */
    void ApplyGuard() {
        if (s_Flags.hwtest && hwtest::FreshStart())   /* an automatic test starts with everything on */
            for (const char* p : { GuardPath, GuardStagePath, PodiumGuardPath, PodiumOffPath, BootGuardPath, BootOffPath })
                nn::fs::DeleteFile(p);
        char buf[16];
        s32 stage = 0;
        if (ReadSmall(GuardStagePath, buf, sizeof(buf)) > 0)
            for (const char* p = buf; *p >= '0' && *p <= '9'; p++)
                stage = stage * 10 + (*p - '0');
        char mark[16];
        if (ReadSmall(GuardPath, mark, sizeof(mark)) >= 0) {
            s_LoadRetry = mark[0] != '2' && !s_Flags.hwtest;
            if (s_LoadRetry) {
                LOG("loadguard: the last race load never finished: trying once more");
            } else {
                nn::fs::DeleteFile(GuardPath);
                if (stage < 4)
                    stage++;
                WriteStage(stage);
                LOG("loadguard: two race loads in a row never finished -> stage %d", stage);
            }
        }
        s_GuardStage = stage;
        s_PodiumRetry = RetryGuard(PodiumGuardPath, PodiumOffPath);
        bool bootRetry = RetryGuard(BootGuardPath, BootOffPath);
        if ((s_Flags.podium8chars && ReadSmall(PodiumOffPath, mark, sizeof(mark)) >= 0) ||
            (s_Flags.podium58 && ReadSmall(BootOffPath, mark, sizeof(mark)) >= 0)) {
            s_PodiumsOff = true;
            s_Flags.podium58 = false;   /* without reloads, karts 4-7 would keep players 1-4's released files */
            s_Flags.podium8chars = false;
            LOG("loadguard: podium58 and podium8chars off for this start");
        }
        if (stage >= 1 && s_Flags.layers58) {   /* their karts and characters are loaded for eight views: a read from nowhere without them */
            s_Flags.podium58 = false;
            s_Flags.podium8chars = false;
        }
        if (s_Flags.podium58 && !s_BootArmed) {
            s_BootArmed = true;
            WriteWhole(BootGuardPath, bootRetry ? "2\n" : "1\n", 2);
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
            LOG("loadguard: stage %d: %s%s switched off until a race has loaded", stage, wide ? (stage > base ? "wide mode (layers58 wide58 podium8), " : "wide mode (layers58 wide58 podium8)") : "",
                stage - base <= 0 ? "" : (stage - base == 1 ? "hud58" : (stage - base == 2 ? "hud58, grid58, steady58, blank58" : "hud58 and every shared view")));
    }

    s32 GuardStage() { return s_GuardStage; }

    void GuardArm() {
        if (s_GuardArmed)
            return;
        s_GuardArmed = true;
        if (s_GuardStage < 4 && (s_Flags.hud58 || s_Flags.grid58 || s_Flags.views58 || s_Flags.layers58))
            WriteWhole(GuardPath, s_LoadRetry ? "2\n" : "1\n", 2);
    }

    void BootGuardTick() {
        if ((!s_BootArmed && !s_PodiumsOff) || ++s_BootFrames < 600)
            return;
        if (s_PodiumsOff) {   /* this start is fine without them: the next one tries them again */
            s_PodiumsOff = false;
            nn::fs::DeleteFile(BootOffPath);
            nn::fs::DeleteFile(PodiumOffPath);
            LOG("loadguard: 10 s of menu frames without the podiums: back on at the next start");
            return;
        }
        s_BootArmed = false;
        nn::fs::DeleteFile(BootGuardPath);
        LOG("loadguard: 10 s of menu frames: boot guard removed");
    }

    void PodiumGuardArm() {
        if (s_PodiumArmed)
            return;
        s_PodiumArmed = true;
        WriteWhole(PodiumGuardPath, s_PodiumRetry ? "2\n" : "1\n", 2);
    }

    void PodiumGuardDisarm() {
        if (!s_PodiumArmed)
            return;
        s_PodiumArmed = false;
        s_PodiumRetry = false;
        nn::fs::DeleteFile(PodiumGuardPath);
    }

    void GuardDisarm() {
        if (!s_GuardArmed)
            return;
        s_GuardArmed = false;
        s_LoadRetry = false;
        nn::fs::DeleteFile(GuardPath);
        static bool s_Lowered = false;   /* one stage per start */
        if (s_GuardStage > 0 && !s_Lowered && !s_Flags.hwtest) {
            s_Lowered = true;
            WriteStage(s_GuardStage - 1);
            LOG("loadguard: this race loaded: stage %d at the next start", s_GuardStage - 1);
        }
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
        s_Truncated = size > static_cast<long>(sizeof(buf));
        size_t n = std::min<size_t>(size, sizeof(buf));
        nn::fs::ReadFile(h, 0, buf, n);
        nn::fs::CloseFile(h);
        Parse(buf, n);
        return true;
    }
}
