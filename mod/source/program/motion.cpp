#include "motion.hpp"

#include <cstring>

#include "game.hpp"
#include "lib.hpp"
#include "sd_log.hpp"

namespace mk8p::motion {
    namespace {
        template<typename T>
        T& At(void* base, ptrdiff_t offset) { return *reinterpret_cast<T*>(static_cast<u8*>(base) + offset); }
        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }
        template<typename F>
        F Fn(uintptr_t offset) { return reinterpret_cast<F>(Base() + offset); }

        constexpr s32 Extra = 4, FirstBlock = 4;
        constexpr ptrdiff_t PadBlock = 0xC40;   /* the manager's per controller: +0x60 buttons, +0x80 sensors, +0x98 sampling number */
        alignas(16) u8 s_Pad[Extra][game::PadObjSize];
        u8* s_Owner = nullptr;
        bool s_Logged[Extra] = {};

        u8* Player1() { return Fn<u8* (*)(s32)>(game::ControllerByIdx.offset)(0); }

        /* the way 7C53EC builds players 1-4's. Its motion filter allocates: only at boot, right after theirs (a race's threads have no heap: abort) */
        void Build(u8* owner) {
            uintptr_t vt = *reinterpret_cast<uintptr_t*>(Base() + game::PadObjVtableGot);
            for (s32 k = 0; k < Extra; k++) {
                u8* p = s_Pad[k];
                std::memset(p, 0, game::PadObjSize);
                Fn<void (*)(u8*, u8*, s32)>(game::PadObjBase)(p, owner, FirstBlock + k);
                At<uintptr_t>(p, 0) = vt + 0x10;
                At<uintptr_t>(p, 0x180) = vt + 0x68;
                Fn<void (*)(u8*)>(game::PadObjFilter)(p + 0x188);
                Fn<void (*)(u8*)>(game::PadObjReset)(p);
            }
            s_Owner = owner;
        }
    }

    void AfterPadsCreate(u8* owner) {
        Build(owner);
        /* the manager has nine controller blocks (No1-No8, handheld) and polls No1 up to this many (5FC03C); 7C53EC sets 4 */
        if (u8* mgr = Fn<u8* (*)(u8*, s32)>(game::ControllerDevice)(owner, 0xE); mgr != nullptr && At<u32>(mgr, 0x28) == 4)
            At<u32>(mgr, 0x28) = FirstBlock + Extra;
    }

    bool Tilt(s32 slot, f32& x) {
        u8* ctrl = slot >= 0 && slot < Extra ? Player1() : nullptr;
        u8* pad = ctrl != nullptr ? At<u8*>(ctrl, 0x158) : nullptr;
        u8* owner = pad != nullptr && At<uintptr_t>(pad, 0) == *reinterpret_cast<uintptr_t*>(Base() + game::PadObjVtableGot) + 0x10
                  ? At<u8*>(pad, 0x140) : nullptr;
        if (owner == nullptr || owner != s_Owner) {
            if (!s_Logged[slot]) {
                s_Logged[slot] = true;
                LOG("motion58: player %d: no pad object (owner %p, built for %p)", 5 + slot, owner, s_Owner);
            }
            return false;
        }
        u8* mgr = Fn<u8* (*)(u8*, s32)>(game::ControllerDevice)(owner, 0xE);
        if (mgr == nullptr)
            return false;
        u8* block = mgr + (FirstBlock + slot) * PadBlock;
        if (At<s32>(block, 0x80) < 1 || At<s64>(block, 0x98) < 1) {
            if (!s_Logged[slot]) {
                s_Logged[slot] = true;
                LOG("motion58: player %d's controller gives no motion (%d sensors, sample %ld): the stick steers", 5 + slot, At<s32>(block, 0x80),
                    At<s64>(block, 0x98));
            }
            return false;
        }
        u8* p = s_Pad[slot];
        Fn<void (*)(u8*, u32, u32)>(game::PadObjCalc)(p, 0, 0);
        x = At<f32>(p, 0x120);
        if (!s_Logged[slot]) {
            s_Logged[slot] = true;
            LOG("motion58: player %d steers with motion (%d sensors, tilt %d)", 5 + slot, At<s32>(block, 0x80), static_cast<s32>(x * 1000.0f));
        }
        return true;
    }

    bool Flipped() {
        u8* ctrl = Player1();
        return ctrl != nullptr && ctrl[0x363] != 0;
    }
}
