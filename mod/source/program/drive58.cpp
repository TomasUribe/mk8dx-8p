#include "drive58.hpp"

#include <cstring>

#include "config.hpp"
#include "game.hpp"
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
        constexpr ptrdiff_t InItemHeld = 0x7;   /* u8, set with Item */
        constexpr ptrdiff_t InSteerX   = 0xC;   /* f32, -1..1 */
        constexpr ptrdiff_t InSteerY   = 0x10;
        constexpr ptrdiff_t InStickX   = 0x14;
        constexpr ptrdiff_t InEnd      = 0x24;

        /*
         * Buttons per controller style. Single Joy-Con (R) sideways is measured (run 5); the others
         * use the same button positions the game used there (A-position accelerates, B-position
         * brakes, X-position looks back, Y-position also accelerates) and are verified by run 6.
         */
        struct Mapping {
            u64 accelerate, brake, drift, item, lookBack;
            bool rightStick;
        };
        constexpr Mapping FullKeyMap  { A | Y,     B,    R | ZR,  L | ZL,  X,     false };
        constexpr Mapping JoyRightMap { X | B,     A,    RightSR, RightSL, Y,     true };
        constexpr Mapping JoyLeftMap  { Down | Up, Left, LeftSR,  LeftSL,  Right, false };

        const Mapping* MappingFor(u32 style) {
            if (style & ((1 << 0) | (1 << 2))) return &FullKeyMap;  /* full key, Joy-Con pair */
            if (style & (1 << 4)) return &JoyRightMap;
            if (style & (1 << 3)) return &JoyLeftMap;
            return nullptr;
        }

        u8* s_Unit[MaxExtra] = {};
        s32 s_Extra = 0;
        /* Karts whose unit `human58` built as human this race (bit per kart index). */
        u32 s_BuiltHuman = 0;
        /* Last item button / stick Y read for each driven kart (items58). */
        bool s_ItemHeld[MaxExtra] = {};
        u64 s_LastButtons[MaxExtra] = {};
        f32 s_StickY[MaxExtra] = {};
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

    void OnRaceStart(u8* director) {
        s_Extra = 0;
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

    /*
     * rumble58: players 5-8's controllers rumble like players 1-4's. The game's human input fill (179990) computes a level per frame from
     * the driver unit's flags (+0x1CC) and hands it to the controller (7C8904): 0 none; hit / spin (flags & 0x18): 2, or 1 with bit 3;
     * boost (flags & 0x800080): 2 when the body's boost value (+0x28 -> +0x274) is >= 1, else 1. Karts 4-7 take their input from
     * FillInput instead, so the same level goes straight to their pad (nn::hid vibration, sent when it changes).
     */
    namespace {
        nn::hid::VibrationDeviceHandle s_Vib[MaxExtra][2] = {};
        s32 s_VibCount[MaxExtra] = {};
        u32 s_VibStyle[MaxExtra] = {};
        s32 s_VibLevel[MaxExtra] = {};
        u32 s_FillTicks2[4] = {};
        volatile u32 s_FillTicks = 0;   /* FillInput calls (race logic thread); the watchdog stops the motors when they stop */

        s32 RumbleLevel(u8* unit) {
            u32 f = At<u32>(unit, 0x1CC);
            if ((f & 0x18) != 0)
                return (f & 0x8) == 0 ? 2 : 1;
            if ((f & 0x800080) == 0)
                return 0;
            u8* body = At<u8*>(unit, 0x28);
            return body != nullptr && At<f32>(body, 0x274) >= 1.0f ? 2 : 1;
        }

        void Rumble(s32 slot, u32 style, s32 level) {
            if (style == 0)
                return;
            if (s_VibStyle[slot] != style) {   /* (re)fetch the pad's motors when its style changes */
                s_VibStyle[slot] = style;
                u32 id = FirstPad + static_cast<u32>(slot);
                nn::util::BitFlagSet<32, nn::hid::NpadStyleTag> st{ { style } };
                s_VibCount[slot] = nn::hid::GetVibrationDeviceHandles(s_Vib[slot], 2, id, st);
                for (s32 i = 0; i < s_VibCount[slot] && i < 2; i++)
                    nn::hid::InitializeVibrationDevice(s_Vib[slot][i]);
                s_VibLevel[slot] = -1;
                LOG("rumble58: player %d's controller has %d vibration motors", 5 + slot, s_VibCount[slot]);
            }
            if (level == s_VibLevel[slot])
                return;
            s_VibLevel[slot] = level;
            static const f32 Amp[3] = { 0.0f, 0.22f, 0.45f };
            nn::hid::VibrationValue v{ Amp[level], 160.0f, Amp[level], 320.0f };
            for (s32 i = 0; i < s_VibCount[slot] && i < 2; i++)
                nn::hid::SendVibrationValue(s_Vib[slot][i], v);
        }
    }

    /*
     * padcpu58: a player 5-8 whose controller is gone for 3 s hands the kart to the game's AI (Kart::setCpu 16D9AC, the switch the game
     * uses itself); when the controller is back the kart is theirs again (DriverUnit::setCpu(unit, 0), 1730AC: +0xD2 / +0xD3 cleared).
     * Every race frame.
     */
    void PadWatch() {
        static u32 s_Gone[MaxExtra] = {};
        static bool s_ByUs[MaxExtra] = {};
        static u8* s_For[MaxExtra] = {};
        for (s32 slot = 0; slot < s_Extra; slot++) {
            u8* unit = s_Unit[slot];
            if (unit == nullptr)
                continue;
            if (s_For[slot] != unit) {   /* a new race: new units */
                s_For[slot] = unit;
                s_Gone[slot] = 0;
                s_ByUs[slot] = false;
            }
            u32 style;
            StateRaw st;
            bool here = Read(FirstPad + static_cast<u32>(slot), style, st) && MappingFor(style) != nullptr;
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
        static u32 s_Seen = 0, s_Idle = 0;
        u32 t = s_FillTicks;
        s_Idle = t == s_Seen ? s_Idle + 1 : 0;
        s_Seen = t;
        if (s_Idle != 6)   /* six scene updates without race input (race over, paused, menus): motors off once */
            return;
        for (s32 slot = 0; slot < MaxExtra; slot++)
            if (s_VibLevel[slot] > 0) {
                nn::hid::VibrationValue v{ 0.0f, 160.0f, 0.0f, 320.0f };
                for (s32 i = 0; i < s_VibCount[slot] && i < 2; i++)
                    nn::hid::SendVibrationValue(s_Vib[slot][i], v);
                s_VibLevel[slot] = 0;
            }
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
        const Mapping* m = real ? MappingFor(style) : nullptr;
        /*
         * Virtual pads (0.9.8), for testing 5-8 players with the controllers at hand: a slot without a
         * connected controller is driven by `vmirror58` (the pad of player 1, copied) or `vpad58` (an
         * autopilot: accelerates, weaves, pulses the item button every ~6 s).
         */
        if (!real && m == nullptr) {
            const auto& f = config::Get();
            if (f.vmirror58 && Read(0, style, st)) {
                m = MappingFor(style);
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
                m = &FullKeyMap;
            }
            if (m != nullptr && !s_VLogged[slot]) {
                s_VLogged[slot] = true;
                LOG("drive58: player %d has no controller: %s", 5 + slot, f.vmirror58 ? "mirrors player 1's pad" : "virtual autopilot pad");
            }
        }
        u32 bits = 0;
        if (m != nullptr) {
            u64 b = st.buttons;
            if (b & m->accelerate) bits |= Accelerate;
            if (b & m->brake)      bits |= Brake;
            if (b & m->lookBack)   bits |= LookBack;
            if (b & m->item) {
                bits |= Item;
                input[InItemHeld] = 1;
            }
            bool drift = (b & m->drift) != 0;
            if (drift)
                bits |= s_DriftHeld[slot] ? Drift : (Drift | Hop);
            s_DriftHeld[slot] = drift;
            f32 x = Axis(m->rightStick ? st.rx : st.lx);
            f32 y = Axis(m->rightStick ? st.ry : st.ly);
            At<f32>(input, InSteerX) = x;
            At<f32>(input, InSteerY) = y;
            At<f32>(input, InStickX) = x;
        }
        /*
         * Smart steering from player 5 + slot's pause menu. The driver unit setup 1728A0 turns it on from the Player's +0x20C (unit +0x1CC
         * bit 0x2000 and the kart's assist object +0xA0), but the game calls it with "player index < 4", so for players 5-8 it always
         * switched it off. Run it with the flag on whenever the unit's bit and the player's setting differ (race start, respawn, a switch).
         */
        {
            bool want = pause::SmartSteering(slot), have = (At<u32>(unit, 0x1CC) & 0x2000u) != 0;
            if (want != have) {
                struct Result { u32 w[8]; };
                (void)reinterpret_cast<Result (*)(u8*, bool)>(exl::util::modules::GetTargetStart() + game::UnitAssistSetup)(unit, true);
                LOG("drive58: player %d's smart steering %s (unit bit now %d)", 5 + slot, want ? "on" : "off", (At<u32>(unit, 0x1CC) & 0x2000u) != 0);
            }
        }
        /* auto-accelerate from player 5 + slot's pause menu (pause58): Accelerate held unless braking */
        if (m != nullptr && pause::AutoAccelerate(slot) && (bits & Brake) == 0)
            bits |= Accelerate;
        if (real && config::Get().rumble58) {
            s_FillTicks = s_FillTicks + 1;
            Rumble(slot, style, RumbleLevel(unit));
        }
        if (config::Get().stateprobe && (s_FillTicks2[slot]++ % 600) == 0) {   /* players 5-8's karts read controller 0 (player 1's): smart steering is per controller (+0x394) */
            u8* src = At<u8*>(unit, game::UnitHumanSource);
            s32 idx = src ? At<s32>(src, 8) : -1;
            u8* ctrl = idx >= 0 ? reinterpret_cast<u8* (*)(s32)>(exl::util::modules::GetTargetStart() + 0x8ACF3C)(idx) : nullptr;
            LOG("drive58: player %d unit %p src %p controller %d = %p, +0xEF %d, input at %p", 5 + slot, unit, src, idx, ctrl, unit[0xEF], input);
        }
        s_ItemHeld[slot] = (bits & Item) != 0;
        /* The game never reads controllers 5-8's Plus / Minus: Plus shifts views58's frame pairs by one (run 15:
         * toggles the flicker off and on), Minus switches blank58 on and off. */
        /* pause58: Plus / Minus pause the race instead (the game's own pause button is either of them), for the player who pressed it. */
        bool pausing = config::Get().pause58;
        if (real && m != nullptr && (st.buttons & (Plus | Minus)) != 0 && (s_LastButtons[slot] & (Plus | Minus)) == 0 && pausing)
            pause::Request(slot);
        if (!pausing) {
            if (real && m != nullptr && (st.buttons & Plus) != 0 && (s_LastButtons[slot] & Plus) == 0)
                share::TogglePhase(5 + slot);
            if (real && m != nullptr && (st.buttons & Minus) != 0 && (s_LastButtons[slot] & Minus) == 0)
                share::ToggleBlank(5 + slot);
        }
        s_LastButtons[slot] = m != nullptr ? st.buttons : 0;
        s_StickY[slot] = At<f32>(input, InSteerY);
        At<u32>(input, 0) = bits;
        if (bits != s_LastBits[slot]) {
            s_LastBits[slot] = bits;
            LOG("drive58: player %d style=%x buttons=%lx -> input %03x steer=%d", 5 + slot, m ? style : 0,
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
        u8* unit = s_Unit[slot];
        if (unit[game::KartInfoIsCpu] != 0)
            return nullptr;   /* driven by the CPU (autodrive58, padcpu58): its AI uses the items (emulator battle: players 5-8 scored 0) */
        u8 held = s_ItemHeld[slot] ? 1 : 0;
        if (held != owner[game::ItemOwnerUse]) {
            static s32 s_Logged = 0;
            if (s_Logged++ < 40)
                LOG("items58: player %d item button %s (stick y %d)", 5 + slot, held ? "down" : "up",
                    static_cast<s32>(s_StickY[slot] * 1000.0f));
        }
        owner[game::ItemOwnerUse] = held;
        At<f32>(owner, game::ItemOwnerDir) = s_StickY[slot];
        s_SavedCpuFlag = unit[game::UnitCpuFlag];
        unit[game::UnitCpuFlag] = 1;
        return unit;
    }

    void AfterItemInput(u8* unit) {
        if (unit != nullptr)
            unit[game::UnitCpuFlag] = s_SavedCpuFlag;
    }
}
