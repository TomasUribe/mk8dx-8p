#include "config.hpp"

#include "picks.hpp"

#include <cstring>
#include <string_view>
#include <nn/fs.hpp>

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

    bool Load() {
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
