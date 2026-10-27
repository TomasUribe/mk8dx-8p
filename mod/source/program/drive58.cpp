#include "drive58.hpp"

#include <cstring>

#include "config.hpp"
#include "game.hpp"
#include "npad.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

namespace mk8p::drive {
    namespace {
        /*
         * Button -> controller action flags (+0x114) and +0x8 bits, for the fake controllers.
         * To be filled from run 4's inputtrace (controller 1 presses vs ctrl114/ctrl8 changes).
         * Until then MappingVerified stays false and no kart is taken over.
         */
        struct ActionBit {
            u64 buttons;   /* any of these held sets the bit */
            u32 action114;
            u32 flags8;
        };
        constexpr ActionBit ActionMap[] = {
            { 0, 0, 0 },
        };
        constexpr bool MappingVerified = false;

        alignas(16) u8 s_Ctrl[MaxExtra][game::CtrlBlockSize];
        void* s_Vtable[64];
        s32 s_Extra = 0;
        s32 s_KartOfSlot[MaxExtra] = { -1, -1, -1, -1 };

        u64 NopVirtual() { return 0; }

        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        void InitBlocks() {
            for (auto& v : s_Vtable)
                v = reinterpret_cast<void*>(&NopVirtual);
            for (s32 i = 0; i < MaxExtra; i++) {
                std::memset(s_Ctrl[i], 0, sizeof(s_Ctrl[i]));
                At<void*>(s_Ctrl[i], 0) = s_Vtable;
                At<s32>(s_Ctrl[i], game::ControllerSlot) = FirstFakeController + i;
            }
        }
    }

    void OnRaceStart(u8* director, uintptr_t mainBase) {
        (void)mainBase;
        s_Extra = 0;
        for (auto& k : s_KartOfSlot)
            k = -1;
        s32 extra = config::g_RequestedPlayers - 4;
        if (!config::Get().drive58 || extra <= 0)
            return;
        if (!MappingVerified) {
            LOG("drive58: button mapping not verified yet; karts stay CPU");
            return;
        }
        s32 count = At<s32>(director, game::DirectorKartCount);
        u8** karts = At<u8**>(director, game::DirectorKarts);
        InitBlocks();
        for (s32 slot = 0; slot < extra && slot < MaxExtra; slot++) {
            s32 k = FirstKart + slot;
            if (k >= count || karts[k] == nullptr)
                break;
            u8* unit = At<u8*>(karts[k], game::KartInfo);
            if (unit == nullptr || unit[game::KartInfoIsCpu] == 0) {
                LOG("drive58: kart[%d] is not a CPU kart; stopping at %d extra players", k, slot);
                break;
            }
            unit[game::KartInfoIsCpu] = 0;
            s_KartOfSlot[slot] = At<s32>(karts[k], game::KartIndex);
            s_Extra = slot + 1;
            LOG("drive58: player %d (controller No%d) drives kart[%d] (kart index %d)", 5 + slot, 5 + slot, k,
                s_KartOfSlot[slot]);
        }
    }

    void Update() {
        for (s32 slot = 0; slot < s_Extra; slot++) {
            u8* c = s_Ctrl[slot];
            u32 style;
            npad::StateRaw st;
            bool on = npad::Read(FirstFakeController + slot, style, st);
            u32 a114 = 0, f8 = 0;
            if (on) {
                for (const auto& m : ActionMap) {
                    if (st.buttons & m.buttons) {
                        a114 |= m.action114;
                        f8 |= m.flags8;
                    }
                }
            }
            At<u32>(c, game::CtrlActionFlags) = a114;
            At<u32>(c, game::CtrlFlags8) = f8;
            At<f32>(c, game::CtrlStickX) = on ? static_cast<f32>(st.lx) / npad::StickMax : 0.0f;
            At<f32>(c, game::CtrlStickY) = on ? static_cast<f32>(st.ly) / npad::StickMax : 0.0f;
        }
    }

    s32 ControllerIndexForKart(s32 kartIndex) {
        for (s32 slot = 0; slot < s_Extra; slot++)
            if (s_KartOfSlot[slot] == kartIndex)
                return FirstFakeController + slot;
        return -1;
    }

    u8* FakeController(s32 idx) {
        s32 slot = idx - FirstFakeController;
        return (slot >= 0 && slot < s_Extra) ? s_Ctrl[slot] : nullptr;
    }
}
