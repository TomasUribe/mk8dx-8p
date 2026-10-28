#include "sd_log.hpp"

#include <atomic>
#include <cstring>
#include <nn/fs.hpp>

namespace nn::fs {
    Result DeleteFile(char const* path);
    Result RenameFile(char const* from, char const* to);
}

namespace mk8p::sdlog {
    namespace {
        constexpr size_t PendingSize = 0x4000;
        char s_Pending[PendingSize];
        size_t s_PendingLen = 0;

        nn::fs::FileHandle s_File {};
        s64 s_Pos = 0;
        bool s_Open = false;
        std::atomic_flag s_Lock = ATOMIC_FLAG_INIT;

        struct Guard {
            /* Sleep 0.2 ms a round: svcSleepThread(0) only yields to threads of the same priority, and a log writer held up on the SD
             * card (or preempted) at a lower priority than a spinning logger never ran (emulator, 2026-10-28: the game hung with the
             * log stopped in the middle of a menu transition). */
            Guard()  { while (s_Lock.test_and_set(std::memory_order_acquire)) svcSleepThread(200000); }
            ~Guard() { s_Lock.clear(std::memory_order_release); }
        };

        void WriteLocked(const char* data, size_t len) {
            if (!s_Open) {
                size_t n = std::min(len, PendingSize - s_PendingLen);
                std::memcpy(s_Pending + s_PendingLen, data, n);
                s_PendingLen += n;
                return;
            }
            auto opt = nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush);
            if (nn::fs::WriteFile(s_File, s_Pos, data, len, opt) == 0)
                s_Pos += len;
        }
    }

    u64 NowMs() {
        u64 tick;
        asm volatile("mrs %0, cntpct_el0" : "=r"(tick));
        return tick / 19200;
    }

    bool IsOpen() { return s_Open; }

    bool Open() {
        Guard g;
        if (s_Open)
            return true;
        if (nn::fs::MountSdCardForDebug("sd") != 0)
            return false;
        nn::fs::CreateDirectory(Dir);
        nn::fs::DeleteFile(PrevPath);
        nn::fs::RenameFile(LogPath, PrevPath);
        if (nn::fs::CreateFile(LogPath, 0) != 0)
            return false;
        if (nn::fs::OpenFile(&s_File, LogPath, nn::fs::OpenMode_Write | nn::fs::OpenMode_Append) != 0)
            return false;
        s_Open = true;
        s_Pos = 0;
        WriteLocked(s_Pending, s_PendingLen);
        s_PendingLen = 0;
        return true;
    }
}

void SdLogger::LogRaw(std::string_view string) {
    using namespace mk8p::sdlog;
    Guard g;
    WriteLocked(string.data(), string.size());
}
