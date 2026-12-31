#include "lib.hpp"
#include "loggers.hpp"
#include "sd_log.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <nn/fs.hpp>
#include <nn/os.hpp>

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

    /*
     * Each line was written and flushed by the thread that logged it: about 5 ms on a console's SD card, sometimes 100-700 ms (semsem's log, 0.13.0-beta.9: every pause and resume of
     * players 5-6 stood still on its own log line). Once the game runs, lines go into this ring and a thread of its own writes them.
     */
    namespace {
        constexpr u32 RingSize = 0x20000;   /* a power of two */
        char s_Ring[RingSize];
        std::atomic<u32> s_Head { 0 }, s_Tail { 0 }, s_Lost { 0 };   /* written by the loggers (under s_Lock) / by the writer (under s_Writing) */
        std::atomic<bool> s_Async { false };
        std::atomic_flag s_Writing = ATOMIC_FLAG_INIT;
        std::atomic<u32> s_Failed { 0 };  /* the last write that failed: its result */
        std::atomic<u32> s_Turns { 0 };   /* of the writer's loop */
        nn::os::ThreadType s_Thread;
        alignas(0x1000) u8 s_Stack[0x4000];

        void ToFile(const char* data, size_t len) {
            auto opt = nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush);
            if (Result r = nn::fs::WriteFile(s_File, s_Pos, data, len, opt); r == 0)
                s_Pos += len;
            else
                s_Failed = r;
        }

        void Drain() {   /* the caller has s_Writing */
            for (;;) {
                u32 tail = s_Tail.load(std::memory_order_relaxed), head = s_Head.load(std::memory_order_acquire);
                if (tail == head)
                    return;
                u32 at = tail & (RingSize - 1);
                u32 n = std::min(head - tail, RingSize - at);
                ToFile(s_Ring + at, n);
                s_Tail.store(tail + n, std::memory_order_release);
            }
        }

        void Writer(void*) {
            for (;;) {
                svcSleepThread(20000000);
                if (!s_Async)
                    return;
                s_Turns++;
                if (s_Tail.load(std::memory_order_relaxed) == s_Head.load(std::memory_order_acquire) || s_Writing.test_and_set(std::memory_order_acquire))
                    continue;
                Drain();
                if (u32 lost = s_Lost.exchange(0)) {
                    char line[48];
                    ToFile(line, std::snprintf(line, sizeof(line), "(%u log lines lost: too many at once)\n", lost));
                }
                s_Writing.clear(std::memory_order_release);
            }
        }
    }

    void GoAsync() {
        if (s_Async || !s_Open)
            return;
        if (nn::os::CreateThread(&s_Thread, Writer, nullptr, s_Stack, sizeof(s_Stack), 12) != 0)
            return;   /* as before, then. (Priority above the game's threads: it must still write when one of those hangs in a loop; it is nearly always waiting.) */
        nn::os::SetThreadName(&s_Thread, "mk8p log");
        {
            Guard g;
            s_Async = true;
        }
        nn::os::StartThread(&s_Thread);
    }

    void Watch() {
        static u32 s_WasTail = 0, s_WasTurns = 0;
        static u64 s_Since = 0;
        if (u32 r = s_Failed.exchange(0))
            LOG("sdlog: a write failed: %x at %ld", r, s_Pos);
        if (!s_Async)
            return;
        u32 tail = s_Tail.load(std::memory_order_acquire), turns = s_Turns.load();
        u64 now = NowMs();
        if (tail == s_Head.load(std::memory_order_acquire) || tail != s_WasTail || s_Since == 0) {
            s_WasTail = tail;
            s_WasTurns = turns;
            s_Since = now;
            return;
        }
        if (now - s_Since < 3000)
            return;
        bool busy = s_Writing.test_and_set(std::memory_order_acquire);
        if (!busy) {   /* it isn't in the middle of a write: from here on each line is written by who logs it, as before */
            Guard g;
            Drain();
            s_Async = false;
            s_Writing.clear(std::memory_order_release);
        }
        s_Since = now;
        LOG("sdlog: the writer has not written for 3 s (%u turns, %s)", turns - s_WasTurns, busy ? "in a write" : "taken over");
    }

    void Flush() {
        if (!s_Async)
            return;
        for (s32 i = 0; i < 200; i++) {   /* the writer may be in the middle of a write */
            if (!s_Writing.test_and_set(std::memory_order_acquire)) {
                Drain();
                s_Writing.clear(std::memory_order_release);
                return;
            }
            svcSleepThread(5000000);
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
    if (!s_Async) {
        WriteLocked(string.data(), string.size());
        return;
    }
    u32 head = s_Head.load(std::memory_order_relaxed), len = static_cast<u32>(string.size());
    if (len > RingSize - (head - s_Tail.load(std::memory_order_acquire))) {
        s_Lost++;
        return;
    }
    for (u32 done = 0; done < len;) {
        u32 at = (head + done) & (RingSize - 1), n = std::min(len - done, RingSize - at);
        std::memcpy(s_Ring + at, string.data() + done, n);
        done += n;
    }
    s_Head.store(head + len, std::memory_order_release);
}
