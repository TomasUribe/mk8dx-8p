#include "config.hpp"

#include "picks.hpp"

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
            else if (tok == "steady58") s_Flags.steady58 = true;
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

    s32 BisectIndex() { return s_BisectIndex; }

    void BisectNote(const char* text) {
        if (s_BisectIndex < 0)
            return;
        char note[0x200];
        s32 m = snprintf(note, sizeof(note), "  config %d: %s\n", s_BisectIndex + 1, text);
        Append(BisectResultsPath, note, static_cast<size_t>(m));
    }

    bool Load() {
        if (LoadBisect())
            return true;
        static char buf[0x800];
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
