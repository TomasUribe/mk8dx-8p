#include "drive58.hpp"

#include <cstring>

#include "config.hpp"
#include "game.hpp"
#include "motion.hpp"
#include "npad.hpp"
#include "pause.hpp"
#include "sd_log.hpp"
#include "share.hpp"
#include "lib.hpp"

namespace mk8p::drive {
    namespace {
        using namespace npad;

        /* Kart input struct (unit+0x170), as the game's human fill writes it (see RE-NOTES). */
        enum InputBit : u32 {
            Accelerate = 0x1,
            Brake      = 0x2,
            Drift      = 0x8,
            Hop        = 0x10,  /* only on the first frame of the drift press */
            Item       = 0x200,
            LookBack   = 0x400,
        };
        /* (input +0x4: motion steering, the controller's +0x35C: HumanSource::stick then adds the gyro) */
        constexpr ptrdiff_t InHorn     = 0x7;   /* u8: the item button, when it is the horn's */
        constexpr ptrdiff_t InSteerX   = 0xC;   /* f32, -1..1 */
        constexpr ptrdiff_t InSteerY   = 0x10;
        constexpr ptrdiff_t InStickX   = 0x14;   /* the stick, or the tilt with motion steering */
        constexpr ptrdiff_t InMotion   = 0x4;    /* u8 */
        constexpr ptrdiff_t InOnlyStick = 0x18;  /* the stick with motion steering, else 0 */
        constexpr ptrdiff_t InEnd      = 0x24;

        /* The race's buttons (run 5: A and Y accelerate, B brakes, X looks back). npad::Read turns a sideways Joy-Con into the same layout. */
        constexpr u64 AccelerateB = A | Y, BrakeB = B, DriftB = R | ZR, ItemB = L | ZL, LookBackB = X;

        u8* s_Unit[MaxExtra] = {};
        s32 s_Extra = 0;
        /* Karts whose unit `human58` built as human this race (bit per kart index). */
        u32 s_BuiltHuman = 0;
        /* Last item button / stick Y read for each driven kart (items58). */
        bool s_ItemHeld[MaxExtra] = {};
        volatile bool s_ItemReady[MaxExtra] = {};   /* an item to use, or one in use: the button is not the horn's */
        bool s_HornMuted[MaxExtra] = {}, s_ItemWas[MaxExtra] = {};
        u64 s_LastButtons[MaxExtra] = {};
        f32 s_StickY[MaxExtra] = {};
        u8* s_Unit0 = nullptr;   /* kart 0's driver unit (p1wild) */
        u8 s_SavedCpuFlag = 0;
        u32 s_VFrame[MaxExtra] = {};      /* frames a virtual pad has been driving (vpad58 pattern clock) */
        bool s_VLogged[MaxExtra] = {};
        bool s_DriftHeld[MaxExtra] = {};
        u32 s_LastBits[MaxExtra] = {};

        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        f32 Axis(s32 v) {
            f32 f = static_cast<f32>(v) / StickMax;
            return f < -1.0f ? -1.0f : (f > 1.0f ? 1.0f : f);
        }
    }

    namespace {
        /* padcpu58 (PadWatch), per race: units can be rebuilt at the same address */
        u32 s_Gone[MaxExtra] = {};
        bool s_ByUs[MaxExtra] = {};
    }

    void OnRaceStart(u8* director) {
        s_Extra = 0;
        std::memset(s_Gone, 0, sizeof(s_Gone));
        std::memset(s_ByUs, 0, sizeof(s_ByUs));
        std::memset(s_Unit, 0, sizeof(s_Unit));
        s32 extra = config::g_RequestedPlayers - 4;
        if (!config::Get().drive58 || extra <= 0)
            return;
        s32 count = At<s32>(director, game::DirectorKartCount);
        u8** karts = At<u8**>(director, game::DirectorKarts);
        for (s32 slot = 0; slot < extra && slot < MaxHuman; slot++) {
            s32 k = ExtraKart(slot);
            if (k >= count || karts[k] == nullptr)
                break;
            u8* unit = At<u8*>(karts[k], game::KartInfo);
            if (unit == nullptr || (unit[game::KartInfoIsCpu] == 0 && (s_BuiltHuman & (1u << k)) == 0)) {
                LOG("drive58: kart[%d] is not a CPU kart; stopping at %d extra players", k, slot);
                break;
            }
            /* With the CPU flag cleared the game calls unit+0x10 (human source) every frame. */
            if (At<u8*>(unit, game::UnitHumanSource) == nullptr) {
                LOG("drive58: kart[%d] has no human input source; it stays CPU", k);
                break;
            }
            unit[game::KartInfoIsCpu] = 0;
            s_Unit[slot] = unit;
            s_DriftHeld[slot] = false;
            s_LastBits[slot] = ~0u;
            s_VFrame[slot] = 0;
            s_VLogged[slot] = false;
            s_Extra = slot + 1;
            LOG("drive58: player %d drives kart[%d] with controller No%d", 5 + slot, k, FirstPad + slot + 1);
        }
    }

    static u32 s_FillTicks2[4] = {};
    static volatile u32 s_FillTicks = 0;   /* FillInput calls (race logic thread); the watchdog stops the motors when they stop */

    constexpr u32 IdleLimit = 6;
    static volatile u32 s_Idle = IdleLimit;   /* scene updates without race input */

    /* rumble58: a pattern for kart k, whose controller the game doesn't know: the stand-in's index for a player 5-8 with a controller, else -1. Not in the menus: the karts on
     * the podiums land there too, and s_Unit is the last race's. */
    s32 RumbleIndex(s32 k) {
        s32 slot = k - FirstKart;
        if (s_Idle >= IdleLimit || slot < 0 || slot >= s_Extra || s_Unit[slot] == nullptr || s_Unit[slot][game::KartInfoIsCpu] != 0)
            return -1;
        u32 style;
        StateRaw st;
        return Read(FirstPad + static_cast<u32>(slot), style, st) ? motion::RumbleIndex(slot) : -1;
    }

    /*
     * padcpu58: a player 5-8 whose controller is gone for 3 s hands the kart to the game's AI (Kart::setCpu 16D9AC, the switch the game
     * uses itself); when the controller is back the kart is theirs again (DriverUnit::setCpu(unit, 0), 1730AC: +0xD2 / +0xD3 cleared).
     * Every race frame.
     */
    void PadWatch() {
        for (s32 slot = 0; slot < s_Extra; slot++) {
            u8* unit = s_Unit[slot];
            if (unit == nullptr)
                continue;
            u32 style;
            StateRaw st;
            bool here = Read(FirstPad + static_cast<u32>(slot), style, st);
            s_Gone[slot] = here ? 0 : s_Gone[slot] + 1;
            u8* kart = At<u8*>(unit, 8);
            if (!s_ByUs[slot] && s_Gone[slot] == 180 && unit[game::KartInfoIsCpu] == 0 && kart != nullptr) {
                reinterpret_cast<void (*)(u8*, bool)>(exl::util::modules::GetTargetStart() + game::KartSetCpu.offset)(kart, false);
                s_ByUs[slot] = true;
                LOG("padcpu58: player %d's controller is gone: the CPU drives kart[%d]", 5 + slot, 4 + slot);
            } else if (s_ByUs[slot] && here) {
                reinterpret_cast<void (*)(u8*, u32)>(exl::util::modules::GetTargetStart() + game::DriverUnitSetCpu.offset)(unit, 0);
                s_ByUs[slot] = false;
                LOG("padcpu58: player %d's controller is back: kart[%d] is theirs again", 5 + slot, 4 + slot);
            }
        }
    }

    void RumbleWatchdog() {
        static u32 s_Seen = 0;
        u32 t = s_FillTicks;
        s_Idle = t == s_Seen ? s_Idle + 1 : 0;
        s_Seen = t;
        if (s_Idle != IdleLimit)   /* six scene updates without race input (race over, paused, menus): motors off once */
            return;
        motion::RumbleStop();
    }

    bool FillInput(u8* unit, u8* input) {
        s32 slot = -1;
        for (s32 i = 0; i < s_Extra; i++)
            if (s_Unit[i] == unit)
                slot = i;
        if (slot < 0) {
            static u8* s_Seen[4] = {};
            if (config::Get().stateprobe)
                for (s32 i = 0; i < 4; i++) {
                    if (s_Seen[i] == unit) break;
                    if (s_Seen[i] == nullptr) { s_Seen[i] = unit; LOG("drive58: human unit %d %p, input at %p", i, unit, input); break; }
                }
            return false;
        }

        std::memset(input, 0, InEnd);
        u32 style;
        StateRaw st;
        bool real = Read(FirstPad + slot, style, st);
        bool have = real;
        /*
         * Virtual pads (0.9.8), for testing 5-8 players with the controllers at hand: a slot without a
         * connected controller is driven by `vmirror58` (the pad of player 1, copied) or `vpad58` (an
         * autopilot: accelerates, weaves, pulses the item button every ~6 s).
         */
        if (!real) {
            const auto& f = config::Get();
            if (f.vmirror58 && Read(0, style, st)) {
                have = true;
            } else if (f.vpad58 || f.vmirror58) {
                u32 t = s_VFrame[slot]++ + static_cast<u32>(slot) * 70;
                s32 phase = static_cast<s32>(t % 260);
                s32 tri = phase < 130 ? phase : 260 - phase;   /* 0..130..0 */
                st = {};
                st.buttons = A;
                if ((t % 360) < 8)
                    st.buttons |= L;
                st.lx = (tri - 65) * (StickMax / 130);          /* about +-0.5 of the stick */
                style = 1;
                have = true;
            }
            if (have && !s_VLogged[slot]) {
                s_VLogged[slot] = true;
                LOG("drive58: player %d has no controller: %s", 5 + slot, f.vmirror58 ? "mirrors player 1's pad" : "virtual autopilot pad");
            }
        }
        u32 bits = 0;
        if (have) {
            u64 b = st.buttons;
            if (b & AccelerateB) bits |= Accelerate;
            if (b & BrakeB)      bits |= Brake;
            if (b & LookBackB)   bits |= LookBack;
            if (b & ItemB)
                bits |= Item;
            /* The item button sounds the horn, but not for a press that has an item to use: the game mutes it in the player's controller
             * (7C8B60, marks at +0x370, the press at +0x35E), which players 5-8 don't have. */
            bool item = (b & ItemB) != 0;
            bool horn = item && !s_ItemReady[slot] && !s_HornMuted[slot];
            if (!item)
                s_HornMuted[slot] = false;
            else if (!horn)
                s_HornMuted[slot] = true;
            if (horn)
                input[InHorn] = 1;
            if (item != s_ItemWas[slot]) {
                s_ItemWas[slot] = item;
                if (item && (config::Get().verbose || config::Get().inputtrace))
                    LOG("items58: player %d presses the item button: %s", 5 + slot, horn ? "horn" : "item, no horn");
            }
            if (real && config::Get().npad8)
                bits |= motion::Update(slot);   /* shaking the controller: a trick, as for players 1-4 */
            bool drift = (b & DriftB) != 0;
            if (drift)
                bits |= s_DriftHeld[slot] ? Drift : (Drift | Hop);
            s_DriftHeld[slot] = drift;
            f32 x = Axis(st.lx);
            f32 y = Axis(st.ly);
            f32 flip = motion::Flipped() ? -1.0f : 1.0f;
            x *= flip;
            At<f32>(input, InStickX) = x;
            f32 tilt = 0.0f;
            if (pause::MotionSteering(slot) && motion::Tilt(slot, tilt)) {   /* HumanSource::stick, 179EC8 */
                tilt *= flip;
                input[InMotion] = 1;
                At<f32>(input, InStickX) = tilt;
                At<f32>(input, InOnlyStick) = x;
                x += tilt;
                f32 len = __builtin_sqrtf(x * x + y * y);
                if (len > 1.0f) {
                    x /= len;
                    y /= len;
                }
            }
            At<f32>(input, InSteerX) = x;
            At<f32>(input, InSteerY) = y;
        }
        /*
         * Smart steering from player 5 + slot's pause menu. The driver unit setup 1728A0 turns it on from the Player's +0x20C (unit +0x1CC
         * bit 0x2000 and the kart's assist object +0xA0), but the game calls it with "player index < 4", so for players 5-8 it always
         * switched it off. Run it with the flag on whenever the unit's bit and the player's setting differ (race start, respawn, a switch).
         */
        if (config::Get().p1wild && slot == 0 && s_Unit0 != nullptr && (At<u32>(s_Unit0, 0x1CC) & 0x2000u) != 0) {
            struct Result { u32 w[8]; };
            pause::SetSmartSteering14(0, false);
            (void)reinterpret_cast<Result (*)(u8*, bool)>(exl::util::modules::GetTargetStart() + game::UnitAssistSetup.offset)(s_Unit0, true);
            LOG("p1wild: player 1's unit bit now %d", (At<u32>(s_Unit0, 0x1CC) & 0x2000u) != 0);
        }
        {
            bool want = pause::SmartSteering(slot), on = (At<u32>(unit, 0x1CC) & 0x2000u) != 0;
            if (want != on) {
                struct Result { u32 w[8]; };
                (void)reinterpret_cast<Result (*)(u8*, bool)>(exl::util::modules::GetTargetStart() + game::UnitAssistSetup.offset)(unit, true);
                LOG("drive58: player %d's smart steering %s (unit bit now %d)", 5 + slot, want ? "on" : "off", (At<u32>(unit, 0x1CC) & 0x2000u) != 0);
            }
        }
        if (real && config::Get().rumble58) {
            s_FillTicks = s_FillTicks + 1;
            motion::RumbleFrame(slot);
        }
        if (config::Get().stateprobe && (s_FillTicks2[slot]++ % 600) == 0) {   /* players 5-8's karts read controller 0 (player 1's): smart steering is per controller (+0x394) */
            u8* src = At<u8*>(unit, game::UnitHumanSource);
            s32 idx = src ? At<s32>(src, 8) : -1;
            u8* ctrl = idx >= 0 ? reinterpret_cast<u8* (*)(s32)>(exl::util::modules::GetTargetStart() + 0x8ACF3C)(idx) : nullptr;
            LOG("drive58: player %d unit %p src %p controller %d = %p, +0xEF %d, input at %p", 5 + slot, unit, src, idx, ctrl, unit[0xEF], input);
        }
        if (config::Get().stateprobe) {   /* the rocket start's charge (unit +0x1E0, 0..1; full = overheated) as the countdown (+0x29C == 0) leaves it */
            static f32 s_Charge[MaxExtra] = {};
            if (At<s32>(unit, 0x29C) == 0) {
                s_Charge[slot] = At<f32>(unit, 0x1E0);
            } else if (s_Charge[slot] >= 0.0f) {
                LOG("drive58: player %d starts with charge %d / 1000, auto-accelerate %d", 5 + slot, static_cast<s32>(s_Charge[slot] * 1000.0f), unit[game::UnitAutoAccelerate]);
                s_Charge[slot] = -1.0f;
            }
        }
        s_ItemHeld[slot] = (bits & Item) != 0;
        /* The game never reads controllers 5-8's Plus / Minus: Plus shifts views58's frame pairs by one (run 15:
         * toggles the flicker off and on), Minus switches blank58 on and off. */
        /* pause58: Plus / Minus pause the race instead (the game's own pause button is either of them), for the player who pressed it. */
        bool pausing = config::Get().pause58;
        if (real && (st.buttons & (Plus | Minus)) != 0 && (s_LastButtons[slot] & (Plus | Minus)) == 0 && pausing)
            pause::Request(slot);
        if (!pausing) {
            if (real && (st.buttons & Plus) != 0 && (s_LastButtons[slot] & Plus) == 0)
                share::TogglePhase(5 + slot);
            if (real && (st.buttons & Minus) != 0 && (s_LastButtons[slot] & Minus) == 0)
                share::ToggleBlank(5 + slot);
        }
        s_LastButtons[slot] = have ? st.buttons : 0;
        s_StickY[slot] = At<f32>(input, InSteerY);
        At<u32>(input, 0) = bits;
        if (bits != s_LastBits[slot]) {
            s_LastBits[slot] = bits;
            if (config::Get().verbose || config::Get().inputtrace)
                LOG("drive58: player %d style=%x buttons=%lx -> input %03x steer=%d", 5 + slot, have ? style : 0,
                st.buttons, bits, static_cast<s32>(At<f32>(input, InSteerX) * 1000.0f));
        }
        return true;
    }

    /*
     * Run 9: a CPU-built unit keeps CPU behaviour wherever the game checks unit+0xD2 (CPU stat row,
     * inactive camera, and controller 5's item presses only sounded the horn), so the unit is built
     * as a human one instead. Under cap4 karts 4..7 are never local players' karts.
     */
    s32 BeforeUnitCtor(s32 k, u8* info) {
        if (k == 0) {
            /* Karts are built in order: a new race. Forget the last race's units before anything (the
             * item step) could touch them; OnRaceStart takes the new ones over. */
            s_BuiltHuman = 0;
            s_Extra = 0;
            std::memset(s_Unit, 0, sizeof(s_Unit));
            for (s32 i = 0; i < MaxExtra; i++)
                s_ItemReady[i] = s_HornMuted[i] = false;
        }
        const auto& f = config::Get();
        s32 extra = config::g_RequestedPlayers - 4;
        if (!f.human58 || !f.drive58 || info == nullptr || extra <= 0)
            return -1;
        s32 slot = k - FirstKart;
        if (slot < 0 || slot >= extra || slot >= MaxHuman)
            return -1;
        s32 type = At<s32>(info, game::RacerInfoType);
        if (type != 1)
            return -1;   /* only CPU racers */
        At<s32>(info, game::RacerInfoType) = 0;
        return type;
    }

    void SetUnit0(u8* unit) { s_Unit0 = unit; }

    void AfterUnitCtor(s32 k, u8* info, s32 saved) {
        if (saved < 0)
            return;
        At<s32>(info, game::RacerInfoType) = saved;
        s_BuiltHuman |= 1u << k;
        LOG("human58: kart %d's driver unit built as a human one (racer type %d restored)", k, saved);
    }

    /*
     * Run 9 (CPU unit): the step waited for the CPU driver's request, which never comes with the AI
     * off. Run 10 (human unit): it looked for the Player's controller, which players 5-8 don't have.
     * Both runs: L only sounded the horn (that edge comes from input+7, see 1300F8).
     */
    u8* BeforeItemInput(u8* owner) {
        if (!config::Get().items58 || owner == nullptr)
            return nullptr;
        s32 slot = At<s32>(owner, game::ItemOwnerKart) - FirstKart;
        if (slot < 0 || slot >= s_Extra || s_Unit[slot] == nullptr)
            return nullptr;
        u8* box = At<u8*>(owner, game::ItemOwnerBox);   /* as 3FD4C-3FE60 for players 1-4 */
        s_ItemReady[slot] = (box != nullptr && box[game::ItemBoxState] == game::ItemBoxReady) || At<s32>(owner, game::ItemOwnerInUse) >= 0 || At<u8*>(owner, game::ItemOwnerThrown) != nullptr;
        u8* unit = s_Unit[slot];
        if (unit[game::KartInfoIsCpu] != 0)
            return nullptr;   /* driven by the CPU (autodrive58, padcpu58): its AI uses the items (emulator battle: players 5-8 scored 0) */
        u8 held = s_ItemHeld[slot] ? 1 : 0;
        if (held != owner[game::ItemOwnerUse]) {
            static s32 s_Logged = 0;
            if (config::Get().verbose && s_Logged++ < 40)
                LOG("items58: player %d item button %s (stick y %d)", 5 + slot, held ? "down" : "up",
                    static_cast<s32>(s_StickY[slot] * 1000.0f));
        }
        owner[game::ItemOwnerUse] = held;
        At<f32>(owner, game::ItemOwnerDir) = s_StickY[slot];
        s_SavedCpuFlag = unit[game::UnitCpuFlag];
        unit[game::UnitCpuFlag] = 1;
        return unit;
    }

    /*
     * Auto-accelerate from player 5 + slot's pause menu (pause58): the game's own flag, which it takes from the Player of players 1-4 only. Up to 0.13.0-beta.4
     * the mod held Accelerate itself, also in the countdown: too early for the rocket start, so the engine overheated and the camera shook.
     */
    void AfterAssistSetup(u8* unit) {
        for (s32 slot = 0; slot < s_Extra; slot++)
            if (s_Unit[slot] == unit && unit != nullptr) {
                u8 on = pause::AutoAccelerate(slot) && unit[game::KartInfoIsCpu] == 0 ? 1 : 0;
                unit[game::UnitAutoAccelerate] = on;
                static u8 s_Was[MaxExtra] = {};
                if (on != s_Was[slot]) {
                    s_Was[slot] = on;
                    LOG("drive58: player %d's auto-accelerate %s", 5 + slot, on ? "on" : "off");
                }
            }
    }

    void AfterItemInput(u8* unit) {
        if (unit != nullptr)
            unit[game::UnitCpuFlag] = s_SavedCpuFlag;
    }
}
