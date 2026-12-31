#include "pause.hpp"
#include "pace.hpp"
#include "selscreen.hpp"

#include <cstring>
#include <initializer_list>

#include "config.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "layout.hpp"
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
        u32 s_SinceResume = 100;   /* ticks */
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
                    /* the select screens' copies borrow free ids, the parts cursor's this one: a byte of it read as "paused" on a console,
                     * and players 5-8's assist buttons there counted twice (semsem, beta 6) */
                    if (u8* page = At<u8**>(mgr, 0x30)[id]; page != nullptr && At<uintptr_t>(page, 0) == Base() + game::RacePageVtable)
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
         * Players 5-8's assists (smart steering, motion steering, auto-accelerate). A player's own live in their Player: +0x208 motion
         * steering (mirrored to the controller's +0x394, which HumanSource::fill copies into the input as "add the gyro"), +0x209
         * auto-accelerate, +0x20C smart steering (read by the driver unit setup 1728A0). racers.cpp / drive58.cpp give these to karts 5-8.
         */
        struct Assist { u8 tilt, accel; u32 smart; };
        Assist s_Assist[4] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 } };   /* like players 1-4: smart steering on */

        Assist Get(u8* pl) { return { pl[0x208], pl[0x209], At<u32>(pl, 0x20C) }; }

        /* only for the length of a call into the game's switches: no setMotionSteer, just its byte */
        void Put(u8* pl, const Assist& a) {
            pl[0x208] = a.tilt;
            pl[0x209] = a.accel;
            At<u32>(pl, 0x20C) = a.smart;
            if (u8* ctrl = At<u8*>(pl, game::PlayerController))
                ctrl[0x394] = a.tilt;
        }

        u8* LocalPlayer(s32 k) {
            u8* ls = reinterpret_cast<u8* (*)(u32)>(Base() + game::LocalSlotGet.offset)(static_cast<u32>(k));
            return ls != nullptr ? reinterpret_cast<u8* (*)(u8*)>(Base() + game::LocalSlotPlayer.offset)(ls) : nullptr;
        }

        /*
         * The pause menu as on Switch 2 (footage: 9EMv4FRLoIA 1:27, 8 players): every player has a panel with their assists in their own
         * column, the top row's along the top edge, the bottom row's along the bottom edge, 3/4 of the 4-player size; Resume / Quit in the middle.
         * The game's page (Race_Pause 0x6F) has four panels; players 5-8's come from a second copy of that page that shows nothing else and
         * takes no input (AddPanels). Its switches belong to local slots 0-3; whatever they do is done with player 5 + slot's settings in
         * that slot's Player (SwitchUpdate, Press).
         */
        u32 s_PanelId = 0;
        u8* s_Panels = nullptr;
        bool s_PanelsIn = false;
        bool s_PanelsTicked = false;   /* by the scene's own update, since the last frame */
        u8* s_Switch[4][3] = {};   /* player 5 + slot's smart steering, motion, auto-accelerate */
        f32 s_CellX[8] = {};
        bool s_HaveCells = false;

        u8* PageById(u32 id) {
            u8* mgr = reinterpret_cast<u8* (*)()>(Base() + game::UiManager.offset)();
            return mgr != nullptr && id != 0 && id < At<u32>(mgr, 0x28) ? At<u8**>(mgr, 0x30)[id] : nullptr;
        }
        bool IsPanels(u8* page) { return page != nullptr && s_PanelId != 0 && At<u32>(page, game::PageId) == s_PanelId; }
        /* the page a layout part (its +0x30 base) is on */
        u8* PageOf(u8* part) { return At<u8*>(part + 0x30, 0x20); }

        u32 PadStyle(s32 k) { return nn::hid::GetNpadStyleSet(drive::FirstPad + static_cast<u32>(k)).bits; }

        /* the motion switch's picture (51C440's table F2A700): 0 the console, 1 a pair of Joy-Con, 2 / 3 the left / right one, 4 Pro Controller */
        f32 ControllerFrame(u32 style) {
            return style & npad::StyleFullKey ? 4.0f : style & npad::StyleJoyDual ? 1.0f : style & npad::StyleJoyLeft ? 2.0f
                 : style & npad::StyleJoyRight ? 3.0f : 0.0f;
        }

/* a switch's button: 0 L / Y / R, 1 SL / the left one of the four / SR on a sideways Joy-Con (rc_Pause's BtnIconPtn) */
        f32 ButtonFrame(u32 style) { return style & (npad::StyleFullKey | npad::StyleJoyDual) ? 0.0f : style & (npad::StyleJoyLeft | npad::StyleJoyRight) ? 1.0f : 0.0f; }

        u8* Find(u8* part, const char* name) {
            struct SafeString { uintptr_t vtable; const char* str; } n {
                *reinterpret_cast<uintptr_t*>(Base() + game::SafeStringVtableGot) + 0x10, name };
            return part != nullptr ? reinterpret_cast<u8* (*)(u8*, SafeString*)>(Base() + game::FindPane.offset)(part + 0x30, &n) : nullptr;
        }

        constexpr f32 PanelScale = 0.75f, PanelY = 317.0f;
        constexpr f32 DefaultX[4] = { -480.0f, -160.0f, 160.0f, 480.0f };

        /* the pane `name` under `p` (three levels: enough for a panel's own frame and groups) */
        u8* ChildPane(u8* p, const char* name, s32 depth = 0) {
            if (p == nullptr || depth > 3)
                return nullptr;
            u8* head = p + 0x20;
            s32 guard = 0;
            for (u8* node = At<u8*>(head, 0); node != nullptr && node != head && guard++ < 32; node = At<u8*>(node, 0)) {
                u8* c = node - 8;
                if (!std::strcmp(reinterpret_cast<const char*>(c + game::PaneName), name))
                    return c;
                if (u8* f = ChildPane(c, name, depth + 1))
                    return f;
            }
            return nullptr;
        }

        void Hide(u8* pane) {
            if (pane != nullptr)
                pane[game::PaneFlags] &= ~1;
        }

        /* players first + 1 .. first + 4's panels to the middle of their cells' columns, at the edge of their row (player 4 is in the bottom row with 5-6 players); every frame, the page's
         * own way-in animation moves some of these panes */
        void PlacePanels(u8* page, s32 first) {
            u8* part = At<u8*>(page, game::PausePagePart);
            if (part == nullptr || config::g_RequestedPlayers <= 4)
                return;
            for (s32 k = 0; k < 4; k++) {
                char name[] = "L_SwitchBtns_00";
                name[14] = static_cast<char>('0' + k);
                u8* pane = Find(part, name);
                if (pane == nullptr)
                    continue;
                At<f32>(pane, game::PaneTranslate) = s_HaveCells ? s_CellX[first + k] : DefaultX[k];
                At<f32>(pane, game::PaneTranslate + 4) = first + k < layout::GridColumns(config::g_RequestedPlayers) ? PanelY : -PanelY;
                At<f32>(pane, 0x48) = PanelScale;
                At<f32>(pane, 0x4C) = PanelScale;
            }
            if (first == 0)
                return;
            /* player 5 has the three buttons players 2-4 have: the map switch (X) is player 1's. Panel 0's frame takes panel 1's size. */
            u8* p0 = Find(part, "L_SwitchBtns_00");
            u8* p1 = Find(part, "L_SwitchBtns_01");
            Hide(ChildPane(p0, "L_SwitchBtn_03"));
            if (u8* c = ChildPane(p0, "N_SwitchBtnC_00"))
                At<f32>(c, game::PaneTranslate) = 0.0f;
            if (p1 != nullptr)
                for (const char* n : { "W_Blur_00", "W_GyroBtnBase_00", "W_GyroBtnBaseEmb_00", "W_CtrlBGHl_02", "W_CtrlBGSh_02", "W_CtrlBG_02" }) {
                    u8* a = ChildPane(p0, n);
                    u8* b = ChildPane(p1, n);
                    if (a != nullptr && b != nullptr)
                        At<u64>(a, game::PaneSize) = At<u64>(b, game::PaneSize);
                }
            u8* button = Find(part, "L_Btn_00");
            Hide(button);
            Hide(Find(part, "L_Btn_01"));
            /* the veil over the race: a part of its own beside this one, under the page's root pane */
            u8* top = button;
            while (top != nullptr && At<u8*>(top, 0x18) != nullptr)
                top = At<u8*>(top, 0x18);
            if (top != nullptr) {
                u8* head = top + 0x20;
                s32 guard = 0;
                for (u8* node = At<u8*>(head, 0); node != nullptr && node != head && guard++ < 16; node = At<u8*>(node, 0))
                    if (!std::strcmp(reinterpret_cast<const char*>(node - 8 + game::PaneName), "rc_BG_Cmn_00"))
                        Hide(node - 8);
            }
        }

        /* player 5 + k pressed an assist button: what the game does for players 1-4's (51CC2C): value, sound, the switch's animation */
        void Press(s32 k, s32 kind) {
            u8* sw = PageById(s_PanelId) == s_Panels && s_Panels != nullptr ? s_Switch[k][kind] : nullptr;
            u8* pl = sw != nullptr ? LocalPlayer(k) : nullptr;
            if (pl != nullptr) {
                if (sw[0xD1] == 0)
                    return;   /* greyed out (200cc auto-accelerate ...) */
                Assist own = Get(pl);
                Put(pl, s_Assist[k]);
                reinterpret_cast<void (*)(u8*)>(Base() + game::PauseSwitchToggle.offset)(sw);
                s_Assist[k] = Get(pl);
                Put(pl, own);
            } else if (kind == 0) {
                s_Assist[k].smart ^= 1;
            } else if (kind == 2) {
                s_Assist[k].accel ^= 1;
            }
            LOG("pause58: player %d switched assists: smart steering %u, auto-accelerate %d, motion %d", k + 5, s_Assist[k].smart,
                s_Assist[k].accel, s_Assist[k].tilt);
        }

        u64 s_LastLR[4] = {};

        void PollAssists() {
            for (s32 k = 0; k < drive::MaxExtra && k < 4; k++) {
                u32 style;
                npad::StateRaw st;
                u64 raw = npad::Read(drive::FirstPad + static_cast<u32>(k), style, st) ? (st.buttons & (npad::L | npad::R | npad::Y)) : 0;
                static u64 s_Raw[4] = {};
                u64 b = raw | (s_LastLR[k] & s_Raw[k]);   /* let go only when up in two reads: a bad one would switch twice */
                s_Raw[k] = raw;
                u64 down = b & ~s_LastLR[k];
                s_LastLR[k] = b;
                if (down & npad::L)
                    Press(k, 0);
                if (down & npad::Y)
                    Press(k, 1);
                if (down & npad::R)
                    Press(k, 2);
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
        if (!config::Get().pause58 || slot < 0 || slot >= drive::MaxExtra || s_Pending >= 0 || s_Paused || s_SinceResume < 10)   /* the Plus that resumes is no new request */
            return;
        s_PendingAge = 0;
        s_Pending = slot;
    }

    bool Paused() { return s_Paused; }
    bool RacePaused() {
        u8* race = RacePage();
        return race != nullptr && PausedNow(race);
    }
    u8* CurrentRacePage() { return RacePage(); }

    static void Defaults() {   /* assist58 (testing): players 5-8 start with auto-accelerate on, too */
        static bool s_Done = false;
        if (s_Done || !config::Get().assist58)
            return;
        s_Done = true;
        for (auto& a : s_Assist)
            a.accel = 1;
    }

    /*
     * The parts screen's Plus / Minus window has the same three switches, on local slots 0-3. While players 5-8's copy of the screen is switched in
     * (selscreen EnterB / ExitB), the slots' Players hold their settings; before that, player 6 switched player 2's auto-accelerate.
     */
    static Assist s_SlotOwn[4] = {};
    void AssistsIn(s32 k, u8* pl) {
        Defaults();
        s_SlotOwn[k] = Get(pl);
        Put(pl, s_Assist[k]);
    }
    void AssistsOut(s32 k, u8* pl) {
        Assist now = Get(pl);
        if (now.smart != s_Assist[k].smart || now.accel != s_Assist[k].accel || now.tilt != s_Assist[k].tilt)
            LOG("player %d's assists on the parts screen: smart steering %u, auto-accelerate %d, motion %d", 5 + k, now.smart, now.accel, now.tilt);
        s_Assist[k] = now;
        Put(pl, s_SlotOwn[k]);
    }

    /*
     * Player 1's and player 5's windows on the parts screen are both local slot 0's: with both open, a press reached both switches (player 1's setting
     * went there and back, player 5's picture changed). Players 5-8's presses are handed out in their own context only, players 1-4's outside it.
     */
    bool SwitchTakesPress(u8* sw) {
        bool b = selscreen::InB();
        if (selscreen::IsPanelsB(PageOf(sw)) != b)
            return false;
        s32 slot = At<s32>(sw, 0xC8), which = At<s32>(sw, 0xCC);
        if (!b || slot < 0 || slot > 3 || which < 0 || which > 3)
            return true;
        /* players 5-8's presses stay readable until the next read: one press, one switch */
        static u32 s_Done[4][4] = {};
        u32 now = selscreen::PressSerial(slot);
        if (s_Done[slot][which] == now)
            return false;
        s_Done[slot][which] = now;
        return true;
    }

    u32 Assists(s32 player) {
        u8* pl = player < 4 ? LocalPlayer(player) : nullptr;
        if (player < 4 && pl == nullptr)
            return 0;
        Assist a = player < 4 ? Get(pl) : s_Assist[player - 4];
        return (a.smart != 0) | (a.accel != 0) << 1 | (a.tilt != 0) << 2;
    }

    void SetSmartSteering14(s32 k, bool on) {
        u8* pl = LocalPlayer(k);
        if (pl != nullptr) {
            LOG("pause58: player %d's smart steering %u -> %d", k + 1, At<u32>(pl, 0x20C), on);
            At<u32>(pl, 0x20C) = on;
        }
    }

    u8* RaceState() {
        u8* race = RacePage();
        u8* info = race != nullptr ? At<u8*>(race, game::RacePageInfo) : nullptr;
        /* outside a race the page's info slot can hold a small number (1 on the character screen: the stateprobe log then read
         * address 0x39, emulator log "Unmapped Read8 @0x39..0x3C") */
        return reinterpret_cast<uintptr_t>(info) >= 0x10000 ? info + game::RaceInfoMode : nullptr;
    }


    void ForgetPanels() {
        s_PanelId = 0;
        s_Panels = nullptr;
        s_PanelsIn = false;
        s_HaveCells = false;
        for (auto& row : s_Switch)
            for (u8*& sw : row)
                sw = nullptr;
    }

    void PanelsId(u32 id) { s_PanelId = id; }

    void PanelsOpened(u8* page) {
        s_Panels = page;
        if (page == nullptr)
            s_PanelId = 0;
    }

    void SetCell(s32 player, f32 x) {
        if (player < 0 || player >= 8)
            return;
        s_CellX[player] = x;
        s_HaveCells = true;
    }

    /*
     * Every button letter is there eight times (L_BtnIconL_00 .. _07), one per player colour; a panel's colour animation shows the one of its
     * slot, and that one gets the controller's frames (SL / SR). On the extra page the copies k and k + 4 change names, so its panels work on
     * players 5-8's: once, when the page's layout is there and before the first switch looks its panes up.
     */
    static u8* s_Creating = nullptr;

    static s32 SwapLetters(u8* pane, char from, char to, s32 depth) {
        if (pane == nullptr || depth > 8)
            return 0;
        s32 n = 0;
        char* name = reinterpret_cast<char*>(pane + game::PaneName);
        if (!std::strncmp(name, "L_BtnIcon", 9) && std::strlen(name) == 13) {
            if (name[12] == from || name[12] == to) {
                name[12] = name[12] == from ? to : from;
                n++;
            }
            return n;
        }
        u8* head = pane + 0x20;
        s32 guard = 0;
        for (u8* node = At<u8*>(head, 0); node != nullptr && node != head && guard++ < 64; node = At<u8*>(node, 0))
            n += SwapLetters(node - 8, from, to, depth + 1);
        return n;
    }

    void BeforeSwitchNew() {
        u8* page = s_Creating;
        if (page == nullptr)
            return;
        s_Creating = nullptr;
        s32 n = 0;
        for (s32 k = 0; k < 4; k++) {
            char name[20];
            std::snprintf(name, sizeof(name), "L_SwitchBtns_%02d", k);
            n += SwapLetters(Find(At<u8*>(page, game::PausePagePart), name), static_cast<char>('0' + k), static_cast<char>('4' + k), 0);
        }
        LOG("pause58: %d button letters are players 5-8's", n);
    }

    void PageCreate(u8* page, void (*orig)(u8*)) {
        if (!IsPanels(page)) {
            orig(page);
            return;
        }
        /* its panels are for the players from the 5th on: the page asks the race settings for the number of local players (+0x188) */
        s32* count = reinterpret_cast<s32*>(reinterpret_cast<u8* (*)()>(Base() + game::RaceInfoCur)() + 0x188);
        s32 all = *count, extra = static_cast<s32>(config::g_RequestedPlayers) - 4;
        *count = extra < 1 ? 1 : extra > 4 ? 4 : extra;
        s_Creating = page;
        orig(page);
        s_Creating = nullptr;
        *count = all;
        /* not an input owner: the page update (8BD6D8) stops at the topmost one, which must be the game's own page. Below that one it isn't
         * updated: DrivePanels. */
        At<u32>(page, 0x18C) &= ~3u;
        At<u32>(page, 0x190) = 0;      /* nor any player's focus page */
        PlacePanels(page, 4);
    }

    void PageSetup(u8* page, void (*orig)(u8*)) {
        if (!IsPanels(page)) {
            orig(page);
            if (At<u32>(page, game::PageId) == game::PausePageId)
                PlacePanels(page, 0);
            return;
        }
        /* what the setup does besides reading controllers: the page's group of parts is shown, in its multiplayer form */
        reinterpret_cast<void (*)(u8*)>(Base() + game::PartGroupShow.offset)(page + 0x1D0);
        page[0x51E] = 1;                  /* closes by itself: no resume call, no sound (53E4A4, 53E50C) */
        At<u32>(page, 0x1A8) = 0;         /* listens to no controller */
        PlacePanels(page, 4);
    }

    bool IsPanelsPage(u8* page) { return page != nullptr && page == s_Panels && s_PanelsIn; }

    void PageTicked(u8* page) {
        if (page == s_Panels)
            s_PanelsTicked = true;
    }

    static void DrivePanels() {
        bool ticked = s_PanelsTicked;
        s_PanelsTicked = false;
        u8* own = PageById(game::PausePageId);
        if (config::Get().verbose && own != nullptr && s_Panels != nullptr) {   /* the two pages' states, whenever one changes */
            static u32 s_Was = 0;
            static u32 s_Frame = 0;
            u32 now = (At<u32>(own, 0x120) & 0xFF) | (At<u32>(s_Panels, 0x120) & 0xFF) << 8 | own[0x158] << 16 | s_Panels[0x158] << 20 | s_PanelsIn << 24 | PausedNow(RacePage()) << 25;
            s_Frame++;
            if (now != s_Was)
                LOG("pausepages: frame %u: state %d / %d, on the list %d / %d, in %d, paused %d", s_Frame, At<s32>(own, 0x120), At<s32>(s_Panels, 0x120), own[0x158], s_Panels[0x158], s_PanelsIn,
                    PausedNow(RacePage()));
            s_Was = now;
        }
        if (s_PanelsIn && own != nullptr && s_Panels != nullptr && PageById(s_PanelId) == s_Panels) {   /* opens and closes with the game's page */
            auto up = [](u8* p) { return At<s32>(p, 0x120) >= 3 && At<s32>(p, 0x120) <= 5; };
            /*
             * The game's page closes in two parts: "Resume" flashes for 10 frames, then its parts fade out (54FC24, second part, +0x128), 10 more. This one closed at once and without
             * the fade (its +0x51E skips that): players 5-8's panels stood there until the race went on (semsem, 0.13.0-beta.9).
             */
            if (up(own) && !up(s_Panels)) {
                reinterpret_cast<void (*)(u8*, void*)>(Base() + game::PageOpen.offset)(s_Panels, nullptr);
            } else if (up(s_Panels) && (At<s32>(own, 0x120) >= 7 || (At<s32>(own, 0x120) == 6 && At<u32>(own, 0x128) != 0))) {
                reinterpret_cast<void (*)(u8*, void*)>(Base() + game::PageClose.offset)(s_Panels, nullptr);
                reinterpret_cast<void (*)(u8*)>(Base() + game::PartGroupHide.offset)(s_Panels + 0x1D0);
            }
        }
        /* Closed (state 8) and the game's page gone: off the active list until the next pause, so that it can't lie above the results' menu. (semsem, 0.13.0-beta.4: a
         * pause, then stuck at "Next Race". Not reproduced in the emulator, with or without this, so not known to be the cause.) */
        if (s_PanelsIn && own != nullptr && own[0x158] == 0 && s_Panels != nullptr && PageById(s_PanelId) == s_Panels && At<s32>(s_Panels, 0x120) >= 8) {
            u8* mgr = reinterpret_cast<u8* (*)()>(Base() + game::UiManager.offset)();
            s32 key = static_cast<s32>(s_PanelId);
            reinterpret_cast<void (*)(u8*, s32*)>(Base() + game::UiDeactivate.offset)(mgr, &key);
            s_PanelsIn = false;
            return;
        }
        if (ticked || !s_PanelsIn || s_Panels == nullptr || PageById(s_PanelId) != s_Panels || s_Panels[0x158] == 0)
            return;
        reinterpret_cast<void (*)(u8*)>(Base() + game::PageTick.offset)(s_Panels);
        s_PanelsTicked = false;
    }

    void OnShow(u8* page, s32 arg, bool show) {
        if (page == nullptr || At<u32>(page, game::PageId) != game::PausePageId || s_Panels == nullptr || PageById(s_PanelId) != s_Panels)
            return;
        if (show) {   /* on top of the game's page every time: that one is put on the list again for each pause, and its veil would lie over these */
            u8* mgr = reinterpret_cast<u8* (*)()>(Base() + game::UiManager.offset)();
            s32 key = static_cast<s32>(s_PanelId);
            if (s_PanelsIn)
                reinterpret_cast<void (*)(u8*, s32*)>(Base() + game::UiDeactivate.offset)(mgr, &key);
            s_PanelsIn = true;
            reinterpret_cast<void (*)(u8*, s32*, u32)>(Base() + game::UiActivate.offset)(mgr, &key, 1);
        }
        reinterpret_cast<void (*)(u8*, s32)>(Base() + (show ? game::PageShow.offset : game::PageHide.offset))(s_Panels, arg);
    }

    void SwitchUpdate(u8* sw, bool flag, void (*orig)(u8*, bool)) {
        s32 k = At<s32>(sw, 0xC8), kind = At<s32>(sw, 0xCC);
        u8* pl = k >= 0 && k < 4 && kind >= 0 && kind < 3 && IsPanels(PageOf(sw)) ? LocalPlayer(k) : nullptr;
        if (pl == nullptr || At<u8*>(pl, game::PlayerController) == nullptr) {
            orig(sw, flag);
            u8* page = PageOf(sw);
            u8** pics = At<u8**>(sw, 0x70);
            if (kind == 1 && k >= 0 && k < 4 && selscreen::IsPanelsB(page) && pics != nullptr && At<u32>(sw, 0x68) >= 3)   /* the parts screen: player 5 + k's controller */
                reinterpret_cast<void (*)(f32, u8*, s32)>(Base() + game::AnimSetFrameAt.offset)(ControllerFrame(PadStyle(k)), pics[2], 0);
            if (k == 0 && kind == 0 && page != nullptr && At<u32>(page, game::PageId) == game::PausePageId)
                PlacePanels(page, 0);
            return;
        }
        /* The per-frame update (flag 0) redraws only when the controller's kind changed; the first one of a switch is forced. */
        bool fresh = s_Switch[k][kind] != sw;
        s_Switch[k][kind] = sw;
        if (k == 0 && kind == 0)
            PlacePanels(PageOf(sw), 4);
        At<u32>(sw, 0x88) &= ~0xFu;   /* its buttons are read by PollAssists, not from controllers No1-No4 */
        Assist own = Get(pl);
        Put(pl, s_Assist[k]);
        orig(sw, flag || fresh);
        Put(pl, own);
        u8** anims = At<u8**>(sw, 0x70);
        if (anims == nullptr || At<u32>(sw, 0x68) < 3)
            return;
        auto frame = reinterpret_cast<void (*)(f32, u8*, s32)>(Base() + game::AnimSetFrameAt.offset);
        if (kind == 1)
            frame(ControllerFrame(PadStyle(k)), anims[2], 0);
    }

    void ButtonIconUpdate(u8* icon, void (*orig)(u8*)) {
        s32 k = At<s32>(icon, 0xB4);
        u8** anims = At<u8**>(icon, 0x70);
        if (k < 0 || k >= 4 || At<s32>(icon, 0xB8) == 2 || anims == nullptr || anims[0] == nullptr
            || !(IsPanels(PageOf(icon)) || selscreen::IsPanelsB(PageOf(icon)))) {
            orig(icon);
            return;
        }
        /* what the game's does, for this player's controller instead of the slot's: set the frame when it is another one */
        f32 want = ButtonFrame(PadStyle(k));
        u8* anim = At<u8*>(anims[0], 0x18);
        if (anim == nullptr || At<f32>(anim, 0x20) != want)
            reinterpret_cast<void (*)(f32, u8*, s32)>(Base() + game::AnimSetFrameAt.offset)(want, anims[0], 0);
    }

    bool AutoAccelerate(s32 slot) { Defaults(); return slot >= 0 && slot < 4 && s_Assist[slot].accel != 0; }
    bool MotionSteering(s32 slot) { Defaults(); return slot >= 0 && slot < 4 && s_Assist[slot].tilt != 0; }
    bool SmartSteering(s32 slot) { Defaults(); return slot >= 0 && slot < 4 && s_Assist[slot].smart != 0; }

    void AfterPadRead(u32 id, u32 style, npad::StateRaw& st) {
        /* The pause owner is always slot 0: its cursor and input run the menu. */
        if (id != 0 || !s_Handover || s_Pad < 0)
            return;
        u32 menuStyle;
        npad::StateRaw menu;
        if (!npad::Read(static_cast<u32>(s_Pad), menuStyle, menu))
            menu = {};
        npad::HandOver(style, st, menu);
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
            selscreen::TintPauseCursor(-1);
            return;
        }
        DrivePanels();
        bool paused = PausedNow(race);
        if (paused) {
            s_Paused = true;
            s_Pending = -1;   /* two players' Plus at once, or a Plus during the pause: it paused the race a second time right after the resume */
            PollAssists();
            selscreen::TintPauseCursor(s_Pad >= 0 ? s_Pad - static_cast<s32>(drive::FirstPad) : -1);
            /* Hand the menu over once the button that paused is released: its press edge would resume at once on slot 0. */
            if (s_Pad >= 0 && !s_Handover && PauseButtonUp(s_Pad)) {
                s_Handover = true;
                LOG("pause58: player %d's controller now runs the pause menu", s_Pad - static_cast<s32>(drive::FirstPad) + 5);
            }
            return;
        }
        if (s_Paused || s_Pad >= 0) {
            if (s_Pad >= 0)
                LOG("pause58: race goes on, controller No1 is player 1's again");
            s_Paused = false;
            s_Pad = -1;
            s_Handover = false;
            s_Pending = -1;
            s_SinceResume = 0;
            selscreen::TintPauseCursor(-1);
        }
        s_SinceResume++;
        s32 slot = s_Pending;
        if (slot < 0)
            return;
        if (++s_PendingAge > MaxAge) {
            s_Pending = -1;
            return;
        }
        /* Not now (still racing the countdown / intro / finish, or the game's cooldown after the last resume): try again next tick. */
        if (!RacingNow(race) || race[game::RacePauseOwner] != 0 || pace::CatchingUp())
            return;
        s_Pending = -1;
        /* Same call as the game's own event handler (5379B0) makes for slot 0's Plus: owner byte = slot + 1 = 1. */
        reinterpret_cast<void (*)(u8*, u8)>(Base() + game::RacePause.offset)(race, 1);
        if (PausedNow(race)) {
            s_Pad = static_cast<s32>(drive::FirstPad) + slot;
            s_Handover = false;
            s_Paused = true;
            LOG("pause58: player %d paused the race (owner slot 1 -> pad No%d takes over when its button is up)", 5 + slot, s_Pad + 1);
        } else {
            LOG("pause58: player %d's pause request was refused by the Race page", 5 + slot);
        }
    }
}
