#include "motion.hpp"

#include <cstring>

#include "config.hpp"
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

    namespace {
        bool s_Calced[Extra] = {};   /* Update ran in this race step and the controller has sensors */
        constexpr ptrdiff_t Actions = 0x114;   /* pads: the raw buttons; controllers: the game's actions */
        constexpr ptrdiff_t ActionMasks = 0x240;   /* controllers: the raw buttons of each action */
        constexpr u32 ShakeBits = 0xF000000, FirstTrick = 4, Tricks = 4;   /* 7C7F3C: a shake one way or the other, on two axes, set for one calc */
    }

    /*
     * The pad's own calc, once per race step: its shake detector counts calls. A shake is four raw buttons there; the game's controllers turn them into actions
     * 4-7 (7CF8C8, masks +0x240) and HumanSource::fill (179940) into input bits 0x20-0x100: a trick without R.
     */
    u32 Update(s32 slot) {
        s_Calced[slot] = false;
        u8* ctrl = Player1();
        u8* pad = ctrl != nullptr ? At<u8*>(ctrl, 0x158) : nullptr;
        u8* owner = pad != nullptr && At<uintptr_t>(pad, 0) == *reinterpret_cast<uintptr_t*>(Base() + game::PadObjVtableGot) + 0x10
                  ? At<u8*>(pad, 0x140) : nullptr;
        if (owner == nullptr || owner != s_Owner) {
            if (!s_Logged[slot]) {
                s_Logged[slot] = true;
                LOG("motion58: player %d: no pad object (owner %p, built for %p)", 5 + slot, owner, s_Owner);
            }
            return 0;
        }
        u8* mgr = Fn<u8* (*)(u8*, s32)>(game::ControllerDevice)(owner, 0xE);
        if (mgr == nullptr)
            return 0;
        u8* p = s_Pad[slot];
        Fn<void (*)(u8*, u32, u32)>(game::PadObjCalc)(p, 0, 0);
        u8* block = mgr + (FirstBlock + slot) * PadBlock;
        s_Calced[slot] = At<s32>(block, 0x80) >= 1 && At<s64>(block, 0x98) >= 1;
        if (!s_Logged[slot]) {
            s_Logged[slot] = true;
            LOG("motion58: player %d's controller: %d sensors, sample %ld%s", 5 + slot, At<s32>(block, 0x80), At<s64>(block, 0x98), s_Calced[slot] ? "" : ": the stick steers, no shaking");
            for (u32 a = 0; config::Get().stateprobe && slot == 0 && a < 32; a += 8) {
                u32* m = &At<u32>(ctrl, ActionMasks) + a;
                LOG("motion58: player 1's actions %2u-: %x %x %x %x %x %x %x %x (of %d)", a, m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], At<s32>(ctrl, 0x100));
            }
        }
        u32 raw = At<u32>(p, Actions) & ShakeBits, bits = 0;
        for (u32 t = 0; raw != 0 && t < Tricks; t++)
            if ((raw & (&At<u32>(ctrl, ActionMasks))[FirstTrick + t]) != 0)
                bits |= 0x20u << t;
        static u32 s_Shakes[Extra] = {};
        if (raw != 0 && (s_Shakes[slot]++ == 0 || config::Get().stateprobe))
            LOG("motion58: player %d shakes: %x -> input %x", 5 + slot, raw, bits);
        return bits;
    }

    bool Tilt(s32 slot, f32& x) {
        if (slot < 0 || slot >= Extra || !s_Calced[slot])
            return false;
        x = At<f32>(s_Pad[slot], 0x120);
        return true;
    }

    namespace {
        constexpr s32 FirstIndex = 0x40;
        constexpr s32 NoPattern = 0x1C, Steering = 9;
        alignas(16) u8 s_Ctrl[Extra][0x400] = {};
        s32& Pattern(s32 slot) { return At<s32>(s_Ctrl[slot], 0x364); }
        s32& Age(s32 slot) { return At<s32>(s_Ctrl[slot], 0x368); }
    }

    s32 RumbleIndex(s32 slot) {
        if (slot < 0 || slot >= Extra || s_Owner == nullptr)
            return -1;
        u8* c = s_Ctrl[slot];
        if (At<u8*>(c, 0x158) == nullptr) {
            At<u8*>(c, 0x158) = s_Pad[slot];
            c[0x160] = 1;   /* in use; +0x238 and +0x34C stay 0 */
            Pattern(slot) = NoPattern;
            Age(slot) = 0x14;
        }
        static bool s_Told[Extra] = {};
        if (!s_Told[slot]) {
            s_Told[slot] = true;
            /* 7CAC10 plays a pattern on the manager's motors for the pad's block (+0x84 how many), once the pad says it is connected (vtable +0x28) */
            u8* pad = s_Pad[slot];
            u8* mgr = Fn<u8* (*)(u8*, s32)>(game::ControllerDevice)(s_Owner, 0xE);
            bool there = (*reinterpret_cast<bool (**)(u8*)>(At<uintptr_t>(pad, 0) + 0x28))(pad);
            LOG("rumble58: player %d gets the game's rumble: %d motors (player 1: %d), pad kind %d, block %d, connected %d", 5 + slot,
                mgr != nullptr ? At<s32>(mgr + (FirstBlock + slot) * PadBlock, 0x84) : -1, mgr != nullptr ? At<s32>(mgr, 0x84) : -1, pad[0x17D], At<s32>(pad, 0x178), there);
        }
        return FirstIndex + slot;
    }

    u8* RumbleController(u32 index) { return index - FirstIndex < static_cast<u32>(Extra) ? s_Ctrl[index - FirstIndex] : nullptr; }

    /* Does a pattern arrive at the motors? player = 7CAC10's object: 18 vibration targets at +0x48D8, two a controller. Players 5-8: one line each, the first time
     * (semsem's console, 0.13.0-beta.4: no rumble for 5 and 6 although the log had them set up). stateprobe: everybody's, and how often. */
    void RumbleProbe(u8* player) {
        static u32 s_Count[18] = {};
        bool all = config::Get().stateprobe;
        for (s32 n = all ? 0 : 2 * FirstBlock; n < (all ? 18 : 2 * config::g_RequestedPlayers); n++) {
            if (!all && s_Count[n] != 0)
                continue;
            f32 v[4] = {};
            Fn<void (*)(u8*, f32*)>(0xB54220)(player + 0x48D8 + n * 0x48, v);   /* VibrationTarget::GetActualVibration: low amp, low freq, high amp, high freq */
            if (v[0] > 0.01f || v[2] > 0.01f)
                if (u32 c = ++s_Count[n]; c == 1 || c == 30 || c % 600 == 0)
                    LOG("rumble58: motor %d of controller No%d ran in %u frames (now %d %d of 1000)", n % 2, n / 2 + 1, c, static_cast<s32>(v[0] * 1000), static_cast<s32>(v[2] * 1000));
        }
    }

    void RumbleFrame(s32 slot) {   /* 7C868C */
        if (At<u8*>(s_Ctrl[slot], 0x158) == nullptr || Age(slot) > 0x13)
            return;
        if (++Age(slot) > 3 && Pattern(slot) == Steering)
            Pattern(slot) = NoPattern;
    }

    void RumbleStop() {
        for (s32 k = 0; k < Extra; k++)
            if (At<u8*>(s_Ctrl[k], 0x158) != nullptr) {
                Fn<void (*)(u8*)>(game::RumbleStop)(s_Ctrl[k]);
                Pattern(k) = NoPattern;
                Age(k) = 0x14;
            }
    }

    bool Flipped() {
        u8* ctrl = Player1();
        return ctrl != nullptr && ctrl[0x363] != 0;
    }
}
