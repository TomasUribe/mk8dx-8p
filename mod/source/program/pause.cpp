#include "pause.hpp"
#include "selscreen.hpp"

#include <initializer_list>

#include "config.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "npad.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

namespace mk8p::pause {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }

        /* Requested by a driven kart's input step (race logic thread), taken by Tick on the UI thread. -1 = none. */
        volatile s32 s_Pending = -1;
        u32 s_PendingAge = 0;
        /* The pad that runs the pause menu: set once the pause started, live (s_Handover) when its pause button is up again. */
        volatile s32 s_Pad = -1;
        volatile bool s_Handover = false;
        volatile bool s_Paused = false;
        /* A request that cannot start yet (the game's cooldown after a resume, a race that is not running) is dropped after this many ticks. */
        constexpr u32 MaxAge = 90;

        u8* RacePage() {
            u8* mgr = reinterpret_cast<u8* (*)()>(Base() + game::UiManager.offset)();
            if (mgr == nullptr)
                return nullptr;
            for (u32 id : { game::RacePageId, game::RacePageIdAlt }) {
                if (id < At<u32>(mgr, 0x28))
                    if (u8* page = At<u8**>(mgr, 0x30)[id])
                        return page;
            }
            return nullptr;
        }

        /* Page+0x3F3 is the pausing slot + 1 while a pause is up; the resume leaves a negative cooldown there (535D3C stores 0xF6). */
        bool PausedNow(u8* race) { return static_cast<s8>(race[game::RacePauseOwner]) > 0; }

        bool RacingNow(u8* race) {
            u8* info = At<u8*>(race, game::RacePageInfo);
            return At<s32>(race, game::RacePageState) == 5 && reinterpret_cast<uintptr_t>(info) >= 0x10000 && At<s32>(info, game::RaceInfoMode) == 6;
        }

        /*
         * Players 5-8's assists (smart steering, auto-accelerate, motion steering). The pause menu's switches (51CD34) edit the pause owner's
         * Player: slot 0 = player 1 while one of players 5-8 runs the menu. So for the pause their settings sit in player 1's Player
         * (+0x208 motion steering, mirrored to its controller's +0x394, which HumanSource::fill copies into the input as "add the gyro";
         * +0x209 auto-accelerate; +0x20C smart steering, read by the driver unit setup 1728A0), and go back on resume.
         */
        struct Assist { u8 tilt, accel; u32 smart; };
        Assist s_Assist[4] = {};
        Assist s_Saved = {};
        bool s_Swapped = false;

        u8* Player1() {
            u8* mgr = reinterpret_cast<u8* (*)()>(Base() + game::GetPlayerMgr)();
            if (mgr == nullptr)
                return nullptr;
            u8** players = *reinterpret_cast<u8***>(mgr + game::PlayerMgrPlayers + 8);
            return players != nullptr ? players[0] : nullptr;
        }

        void Put(u8* pl, const Assist& a) {
            pl[0x208] = a.tilt;
            pl[0x209] = a.accel;
            At<u32>(pl, 0x20C) = a.smart;
            if (u8* ctrl = At<u8*>(pl, game::PlayerController))
                reinterpret_cast<void (*)(u8*, bool)>(Base() + game::CtrlSetMotion.offset)(ctrl, a.tilt != 0);
        }

        Assist Get(u8* pl) { return { pl[0x208], pl[0x209], At<u32>(pl, 0x20C) }; }   /* tilt, accel, smart */

        void SwapIn(s32 slot) {
            u8* pl = Player1();
            if (pl == nullptr || s_Swapped)
                return;
            s_Saved = Get(pl);
            Put(pl, s_Assist[slot]);
            s_Swapped = true;
        }

        void SwapOut(s32 slot) {
            u8* pl = Player1();
            if (pl == nullptr || !s_Swapped)
                return;
            s_Assist[slot] = Get(pl);
            Put(pl, s_Saved);
            s_Swapped = false;
            LOG("pause58: player %d's assists: smart steering %u, auto-accelerate %d, motion %d", slot + 5, s_Assist[slot].smart,
                s_Assist[slot].accel, s_Assist[slot].tilt);
        }

        /*
         * Players 1-4 switch their own assists in the pause menu with L (smart steering) and R (auto-accelerate) on their panel. Players
         * 5-8 have no panel yet: while paused, each of them (except the menu's owner, whose switches go through Player 1) switches theirs
         * with L / R on their own controller.
         */
        u64 s_LastLR[4] = {};
        /* Frames left that player panel k shows player 5 + k's switches (after they switched one), and player k's own settings then. */
        s32 s_Show[4] = {};
        Assist s_Own[4] = {};
        constexpr s32 ShowFrames = 180;

        void PollAssists(s32 owner) {
            for (s32 k = 0; k < drive::MaxExtra && k < 4; k++) {
                u32 style;
                npad::StateRaw st;
                u64 b = npad::Read(drive::FirstPad + static_cast<u32>(k), style, st) ? (st.buttons & (npad::L | npad::R)) : 0;
                u64 down = b & ~s_LastLR[k];
                s_LastLR[k] = b;
                if (k == owner || down == 0)
                    continue;
                if (down & npad::L)
                    s_Assist[k].smart ^= 1;
                if (down & npad::R)
                    s_Assist[k].accel ^= 1;
                s_Show[k] = ShowFrames;
                LOG("pause58: player %d switched assists: smart steering %u, auto-accelerate %d", k + 5, s_Assist[k].smart, s_Assist[k].accel);
            }
        }

        bool PauseButtonUp(s32 pad) {
            u32 style;
            npad::StateRaw st;
            if (!npad::Read(static_cast<u32>(pad), style, st))
                return true;   /* gone: nothing to wait for */
            return (st.buttons & (npad::Plus | npad::Minus)) == 0;
        }
    }

    void Request(s32 slot) {
        if (!config::Get().pause58 || slot < 0 || slot >= drive::MaxExtra || s_Pending >= 0)
            return;
        s_PendingAge = 0;
        s_Pending = slot;
    }

    bool Paused() { return s_Paused; }

    u8* RaceState() {
        u8* race = RacePage();
        u8* info = race != nullptr ? At<u8*>(race, game::RacePageInfo) : nullptr;
        /* outside a race the page's info slot can hold a small number (1 on the character screen: the stateprobe log then read
         * address 0x39, emulator log "Unmapped Read8 @0x39..0x3C") */
        return reinterpret_cast<uintptr_t>(info) >= 0x10000 ? info + game::RaceInfoMode : nullptr;
    }

    static void Defaults() {   /* assist58 (testing): players 5-8 start with smart steering and auto-accelerate on */
        static bool s_Done = false;
        if (s_Done || !config::Get().assist58)
            return;
        s_Done = true;
        for (auto& a : s_Assist) { a.smart = 1; a.accel = 1; }
    }

    void SwitchUpdate(u8* sw, bool flag, void (*orig)(u8*, bool)) {
        s32 k = At<s32>(sw, 0xC8);
        if (k < 0 || k >= 4) {
            orig(sw, flag);
            return;
        }
        /* The per-frame update (flag 0) redraws a switch only when the game's own state changed; a flip forces it (flag 1) whenever
         * what the switch shows changes: start, another press, end. */
        constexpr s32 MaxSw = 16;
        static u8* s_Sw[MaxSw] = {};
        static u32 s_Sig[MaxSw] = {};
        s32 i = 0;
        while (i < MaxSw && s_Sw[i] != nullptr && s_Sw[i] != sw)
            i++;
        if (i == MaxSw)
            i = 0;   /* a new page's switches: start over */
        if (s_Sw[i] != sw) {
            s_Sw[i] = sw;
            s_Sig[i] = 0;
            for (s32 j = i + 1; j < MaxSw; j++)
                s_Sw[j] = nullptr;
        }
        u8* ls = s_Paused && s_Show[k] > 0 ? reinterpret_cast<u8* (*)(u32)>(Base() + game::LocalSlotGet.offset)(static_cast<u32>(k)) : nullptr;
        u8* pl = ls != nullptr ? reinterpret_cast<u8* (*)(u8*)>(Base() + game::LocalSlotPlayer.offset)(ls) : nullptr;
        u8* ctrl = pl != nullptr ? At<u8*>(pl, game::PlayerController) : nullptr;
        Assist own = pl != nullptr ? Get(pl) : Assist{};
        /* The panel's own player switched one of theirs meanwhile: back to their settings. */
        if (ctrl != nullptr && s_Show[k] < ShowFrames &&
            (own.accel != s_Own[k].accel || own.smart != s_Own[k].smart || ctrl[0x394] != s_Own[k].tilt))
            s_Show[k] = 0;
        if (ctrl == nullptr || s_Show[k] <= 0) {
            bool redraw = s_Sig[i] != 0;   /* a flip just ended */
            s_Sig[i] = 0;
            orig(sw, flag || redraw);
            return;
        }
        s_Own[k] = { ctrl[0x394], own.accel, own.smart };
        u32 sig = 0x100u | (s_Assist[k].accel ? 1u : 0u) | (s_Assist[k].smart ? 2u : 0u) | (s_Assist[k].tilt ? 4u : 0u);
        bool redraw = sig != s_Sig[i];
        if (redraw && At<s32>(sw, 0xCC) == 0)
            LOG("pause58: panel %d shows player %d's switches (smart steering %u, auto-accelerate %d)", k + 1, k + 5, s_Assist[k].smart,
                s_Assist[k].accel);
        s_Sig[i] = sig;
        /* Only the fields the switch reads, put back right after (no setMotionSteer call: just its byte). */
        u8 tilt = ctrl[0x394];
        pl[0x209] = s_Assist[k].accel;
        At<u32>(pl, 0x20C) = s_Assist[k].smart;
        ctrl[0x394] = s_Assist[k].tilt;
        orig(sw, flag || redraw);
        pl[0x209] = own.accel;
        At<u32>(pl, 0x20C) = own.smart;
        ctrl[0x394] = tilt;
    }

    bool AutoAccelerate(s32 slot) { Defaults(); return slot >= 0 && slot < 4 && s_Assist[slot].accel != 0; }
    bool SmartSteering(s32 slot) { Defaults(); return slot >= 0 && slot < 4 && s_Assist[slot].smart != 0; }

    u32 PadFor(u32 id) {
        /* Only the first slot's reads are handed over: the pause owner is always slot 0 (its cursor and input run the menu). */
        if (id == 0 && s_Handover && s_Pad >= 0)
            return static_cast<u32>(s_Pad);
        return id;
    }

    void Tick() {
        if (!config::Get().pause58)
            return;
        u8* race = RacePage();
        if (race == nullptr) {
            s_Pending = -1;
            s_Pad = -1;
            s_Handover = false;
            s_Paused = false;
            return;
        }
        bool paused = PausedNow(race);
        if (paused) {
            static bool s_Dumped = false;
            if (config::Get().stateprobe && !s_Dumped) {
                s_Dumped = true;
                selscreen::DumpPageTree(111);
                for (u32 v = 0; v < 4; v++)
                    selscreen::DumpPageTree(game::RaceViewPageId + v);
            }
            s_Paused = true;
            for (s32& t : s_Show)
                if (t > 0)
                    t--;
            PollAssists(s_Pad >= 0 ? s_Pad - static_cast<s32>(drive::FirstPad) : -1);
            /* Hand the menu over once the button that paused is released: its press edge would resume at once on slot 0. */
            if (s_Pad >= 0 && !s_Handover && PauseButtonUp(s_Pad)) {
                s_Handover = true;
                LOG("pause58: player %d's controller now runs the pause menu", s_Pad - static_cast<s32>(drive::FirstPad) + 5);
            }
            return;
        }
        if (s_Paused || s_Pad >= 0) {
            for (s32& t : s_Show)
                t = 0;
            if (s_Pad >= 0) {
                SwapOut(s_Pad - static_cast<s32>(drive::FirstPad));
                LOG("pause58: race goes on, controller No1 is player 1's again");
            }
            s_Paused = false;
            s_Pad = -1;
            s_Handover = false;
        }
        s32 slot = s_Pending;
        if (slot < 0)
            return;
        if (++s_PendingAge > MaxAge) {
            s_Pending = -1;
            return;
        }
        /* Not now (still racing the countdown / intro / finish, or the game's cooldown after the last resume): try again next tick. */
        if (!RacingNow(race) || race[game::RacePauseOwner] != 0)
            return;
        s_Pending = -1;
        /* Same call as the game's own event handler (5379B0) makes for slot 0's Plus: owner byte = slot + 1 = 1. */
        reinterpret_cast<void (*)(u8*, u8)>(Base() + game::RacePause.offset)(race, 1);
        if (PausedNow(race)) {
            s_Pad = static_cast<s32>(drive::FirstPad) + slot;
            SwapIn(slot);
            s_Handover = false;
            s_Paused = true;
            LOG("pause58: player %d paused the race (owner slot 1 -> pad No%d takes over when its button is up)", 5 + slot, s_Pad + 1);
        } else {
            LOG("pause58: player %d's pause request was refused by the Race page", 5 + slot);
        }
    }
}
