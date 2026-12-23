#include "gpupool.hpp"

#include <cstdio>

#include "lib.hpp"
#include "game.hpp"
#include "sd_log.hpp"

/*
 * The renderer's texture descriptors: a ring of slots (allocator 6290BC, release 629264). A released slot is free at once, although the GPU may
 * still draw with it; all that protects it is that the cursor has to move half the ring before the slot is given out again. With all but a
 * few slots taken the cursor passes half the ring (4096 of 8192) within one frame, the slot gets another texture's descriptor too early, and
 * a view is drawn with wrong data: players 2-4's cells pink or white (2026-12-23, console and emulator).
 * So the ring is made four times as large when the game sets up its graphics.
 */
namespace mk8p::gpupool {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        constexpr u32 Descriptors = 0x8000 + 0x400;    /* a ring of 32768 instead of 8192 (32 + 16 bytes a slot) */

        u32 s_Taken = 0;               /* slots handed out since the last race frame */
        u32 s_Failed = 0;              /* slot 0 handed out: none free */
        u32 s_Frames = 0;
        u32 s_Most = 0, s_MostUsed = 0, s_Size = 0;
        bool s_Race = false;

#ifdef SLOT_STRESS
        /* test only: keep all but SLOT_STRESS slots taken, as after many races */
        void Stress(u8* m) {
            u32 n = At<u32>(m, 0x180), used = At<u32>(m, 0x19C);
            u8* slots = At<u8*>(m, 0x188);
            u32 want = n - SLOT_STRESS, held = 0;
            for (u32 k = 0; k < n && used + held < want; k++) {
                s32 idle = -1;
                if (__atomic_compare_exchange_n(reinterpret_cast<s32*>(slots + 16 * k), &idle, 1, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
                    held++;
            }
            __atomic_add_fetch(&At<u32>(m, 0x19C), held, __ATOMIC_RELAXED);
            LOG("texslots: stress, %u slots held, %u were in use", held, used);
        }
#endif

        /* the graphics driver's settings: +8 texture descriptors (the ring is the largest power of two that fits after the reserved 256) */
        HOOK_DEFINE_TRAMPOLINE(DriverInit) {
            static void Callback(u8* self, u8* settings) {
                u32& n = At<u32>(settings, 8);
                LOG("texslots: the game asks for %u descriptors", n);
#ifndef SLOT_STRESS
                if (n < Descriptors)
                    n = Descriptors;
#endif
                Orig(self, settings);
            }
        };

        HOOK_DEFINE_TRAMPOLINE(SlotAlloc) {
            static s32 Callback(u8* mgr, void* tex, void* view, void* name) {
                s32 r = Orig(mgr, tex, view, name);
                __atomic_add_fetch(&s_Taken, 1, __ATOMIC_RELAXED);
                if (r == 0)
                    __atomic_add_fetch(&s_Failed, 1, __ATOMIC_RELAXED);
                return r;
            }
        };
    }

    void SetRace(bool on) {
        if (on != s_Race) {
            s_Race = on;
            s_Frames = s_Most = s_MostUsed = 0;
        }
        u8** ref = *reinterpret_cast<u8***>(exl::util::modules::GetTargetStart() + game::GpuManagerRef);
        u8* m = ref != nullptr ? *ref : nullptr;
        if (!on || m == nullptr)
            return;
        u32 used = At<u32>(m, 0x19C), step = __atomic_exchange_n(&s_Taken, 0, __ATOMIC_RELAXED);
        s_Size = At<u32>(m, 0x180);
#ifdef SLOT_STRESS
        if (s_Frames == 0)
            Stress(m);
#endif
        static u64 s_At = 0;
        u64 at = svcGetSystemTick(), gap = at - s_At;
        s_At = at;
        if (s_Frames++ == 0 || gap > 19200000 / 10)   /* more than 0.1 s since the last race frame: a pause, not one frame's use */
            return;
        s_Most = step > s_Most ? step : s_Most;
        s_MostUsed = used > s_MostUsed ? used : s_MostUsed;
        if (s_Frames % 300 == 2)
            LOG("texslots: %u slots, %u in use (most %u), %u taken this frame (most %u), none free %u times; samplers %u of %d", s_Size, used,
                s_MostUsed, step, s_Most, s_Failed, At<u16>(m, 0x198), At<s32>(m, 0x158));
    }

    /*
     * There was always a free slot, and a released one waits at least three frames: the cursor passes half the ring first, at worst over all the
     * slots in use, so half the ring minus those have to be handed out before.
     */
    bool SlotsSafe() { return s_Frames > 60 && s_Failed == 0 && s_Size / 2 >= s_MostUsed + 3 * s_Most; }

    void Describe(char* out, size_t size) {
        std::snprintf(out, size, "%u slots, most in use %u, most per frame %u, none free %u times", s_Size, s_MostUsed, s_Most, s_Failed);
    }

    void Install() {   /* when the game mounts its files: just before it sets up its graphics */
        DriverInit::InstallAtOffset(game::GraphicsDriverInit.offset);
        SlotAlloc::InstallAtOffset(game::TextureSlotAlloc.offset);
    }
}
