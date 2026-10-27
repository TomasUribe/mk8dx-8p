#include "ftrace.hpp"

#include <cstdio>
#include <cstring>

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include "share.hpp"
#include "lib.hpp"

namespace mk8p::ftrace {
    namespace {
        struct Entry {
            u32 tick;       /* low 32 bits of the 19.2 MHz counter */
            u8 ev;          /* 0 until written */
            u8 thread;      /* index into s_Threads */
            u16 frame;      /* views58's pairing clock */
            u16 draws;      /* shown frames */
            u16 value;
        };
        constexpr u32 Cap = 1024;   /* ~60 frames at ~15 events a frame */
        constexpr u32 MaxThreads = 8;
        constexpr u32 PauseFrames = 30;   /* shown frames without a race frame */

        Entry s_Buf[Cap];
        volatile bool s_Open = false;
        volatile bool s_Full = false;   /* a closed window waiting to be written */
        u32 s_Next = 0;
        u32 s_Window = 0;
        const char* s_Why = "";
        u64 s_Threads[MaxThreads] = {};

        u32 s_RaceFrames = 0;     /* race frames since the race started */
        u32 s_LastRaceDraw = 0;   /* shown frames at the last race frame */
        bool s_InRace = false;
        Counts s_Counts = {};

        /* The physical counter, as nn::os::GetSystemTick reads it. Run 15: Horizon doesn't let games read the
         * virtual one (cntvct_el0); the first event of a window killed the game. */
        u64 Ticks() {
            u64 t;
            asm volatile("mrs %0, cntpct_el0" : "=r"(t));
            return t;
        }

        u64 ThreadId() {
            u64 t;
            asm volatile("mrs %0, tpidrro_el0" : "=r"(t));
            return t;
        }

        u8 ThreadIndex() {
            u64 t = ThreadId();
            for (u32 i = 0; i < MaxThreads; i++) {
                u64 cur = __atomic_load_n(&s_Threads[i], __ATOMIC_RELAXED);
                if (cur == t)
                    return static_cast<u8>(i);
                if (cur == 0) {
                    u64 expected = 0;
                    if (__atomic_compare_exchange_n(&s_Threads[i], &expected, t, false, __ATOMIC_RELAXED,
                                                    __ATOMIC_RELAXED) || expected == t)
                        return static_cast<u8>(i);
                }
            }
            return 9;
        }

        void OpenWindow(const char* why) {
            if (s_Open || s_Full)
                return;   /* the last window isn't written yet */
            std::memset(s_Buf, 0, sizeof(s_Buf));
            s_Why = why;
            s_Window++;
            __atomic_store_n(&s_Next, 0u, __ATOMIC_RELAXED);
            s_Open = true;
        }

        void Write() {
            s_Open = false;
            u32 n = __atomic_load_n(&s_Next, __ATOMIC_RELAXED);
            if (n > Cap)
                n = Cap;
            if (n == 0) {
                s_Full = false;
                return;
            }
            const Entry& first = s_Buf[0];
            LOG("frametrace %u (%s): %u events from race frame %u, pairing clock %u, shown frame %u; "
                "threads 0=%lx 1=%lx 2=%lx 3=%lx 4=%lx 5=%lx 6=%lx 7=%lx",
                s_Window, s_Why, n, s_RaceFrames, first.frame, first.draws, s_Threads[0], s_Threads[1], s_Threads[2],
                s_Threads[3], s_Threads[4], s_Threads[5], s_Threads[6], s_Threads[7]);
            /* Each event: <us since the first><event><thread>:<pairing clock>/<shown frames>/<value>, the clocks
             * relative to the first event. */
            char line[512];
            s32 len = 0;
            u32 inLine = 0;
            for (u32 i = 0; i < n; i++) {
                const Entry& e = s_Buf[i];
                if (e.ev != 0) {
                    u32 us = static_cast<u32>(static_cast<u64>(e.tick - first.tick) * 10 / 192);
                    len += snprintf(line + len, sizeof(line) - len, " %u%c%u:%d/%d/%u", us, e.ev, e.thread,
                                    static_cast<s16>(e.frame - first.frame), static_cast<s16>(e.draws - first.draws),
                                    e.value);
                    inLine++;
                }
                if (inLine == 12 || (i + 1 == n && inLine > 0)) {
                    LOG("  ft%u%s", s_Window, line);
                    len = 0;
                    inLine = 0;
                }
            }
            s_Full = false;
        }
    }

    bool On() { return config::Get().frametrace; }

    void Record(Event e, u32 value) {
        if (!s_Open)
            return;
        u32 i = __atomic_fetch_add(&s_Next, 1u, __ATOMIC_RELAXED);
        if (i >= Cap) {
            s_Open = false;
            s_Full = true;
            return;
        }
        Entry& en = s_Buf[i];
        en.tick = static_cast<u32>(Ticks());
        en.thread = ThreadIndex();
        en.frame = static_cast<u16>(share::PairClock());
        en.draws = static_cast<u16>(share::ShownFrames());
        en.value = static_cast<u16>(value);
        __atomic_store_n(&en.ev, static_cast<u8>(e), __ATOMIC_RELEASE);
    }

    void OnRaceFrame(bool newRace) {
        if (!On())
            return;
        u32 draws = share::ShownFrames();
        if (newRace) {
            if (s_Open || s_Full)
                Write();   /* the last race's window */
            s_RaceFrames = 0;
            s_InRace = true;
        } else {
            s_RaceFrames++;
            /* The race logic stops while paused and shown frames go on (run 13). */
            if (draws - s_LastRaceDraw > PauseFrames)
                OpenWindow("after a pause");
        }
        s_LastRaceDraw = draws;
        if (s_RaceFrames == 1000)
            OpenWindow("race running");
        else if (s_RaceFrames == 3000)
            OpenWindow("later in the race");
        Record(RaceFrame, s_RaceFrames);
    }

    void OnSync() {
        if (!On() || !s_InRace)
            return;
        bool paused = share::ShownFrames() - s_LastRaceDraw > PauseFrames;
        if (paused && (s_Full || (s_Open && __atomic_load_n(&s_Next, __ATOMIC_RELAXED) > 0)))
            Write();
    }

    void OnFrameCalc(u8* sys) {
        s_Counts.frameCalcs++;
        Record(FrameCalc, sys != nullptr ? sys[game::FrameCounter] : 0xFFFF);
        if (sys != nullptr) {
            Record(SysFlags, *reinterpret_cast<u32*>(sys + 0x1B8) & 0xFFFF);
            u32 n = *reinterpret_cast<u32*>(sys + 0x30);
            u8** renderers = *reinterpret_cast<u8***>(sys + 0x38);
            if (renderers != nullptr && n > 0 && n <= 8) {
                if (renderers[0] != nullptr)
                    Record(RenderFlags0, *reinterpret_cast<u32*>(renderers[0] + 0xCB0) & 0xFFFF);
                if (n > 1 && renderers[1] != nullptr)
                    Record(RenderFlags1, *reinterpret_cast<u32*>(renderers[1] + 0xCB0) & 0xFFFF);
            }
        }
        u8* l = share::TraceLayer();
        if (l != nullptr)
            Record(LayerState, l[game::LayerFlags] | static_cast<u32>(l[0x82]) << 8);
    }

    void OnPairShift() {
        if (On())
            OpenWindow("after Plus");
    }

    void OnDrawGate(bool drawn) {
        if (drawn)
            s_Counts.gatesDrawn++;
        else
            s_Counts.gatesSkipped++;
        Record(DrawGate, drawn ? 1 : 0);
    }

    void OnCalcFrame(bool begin) {
        if (begin)
            s_Counts.calcFrames++;
        Record(begin ? CalcBegin : CalcEnd, 0);
    }

    void OnCalcCommand() {
        s_Counts.calcCommands++;
        Record(CalcCommand, 0);
    }

    Counts Get() { return s_Counts; }
}
