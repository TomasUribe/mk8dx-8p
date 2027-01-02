#include "selscreen.hpp"

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include <cstdio>
#include <cstring>
#include <functional>

#include "select.hpp"
#include "npad.hpp"
#include "pause.hpp"
#include "lib.hpp"

namespace mk8p::selscreen {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }

        template<typename F>
        F Fn(const game::Site& s) { return reinterpret_cast<F>(Base() + s.offset); }

        constexpr u32 PanelsPage = 22;           /* Lyt_CharaPartsM2: banners + part strips, 4 panels */
        constexpr ptrdiff_t PanelsLayoutPart = 0x1D0;
        constexpr u32 SpareFirst = 63, SpareLast = 255;

        u8* s_Scene = nullptr;
        s32 s_Layer = 10;
        u32 s_PendingId = 0;
        u32 s_CopyId = 0;
        u8* s_Copy = nullptr;
        u8* s_Orig = nullptr;
        bool s_Active = false;
        bool s_Shown = false;
        s32 s_ColouredFor = 0;
        s32 s_ColourFrames = 0;
        s32 s_ShowArg = 3;

        /* dual8: page ids whose copies make instance B: panels, the four CharaList pages, the select flow. */
        /* panels, CharaList0..3, the character cursor page (table index 13), the character flow, the parts flow, the parts cursor page */
        constexpr u32 BIds[] = { 22, 40, 41, 42, 43, 13, 46, 49, 14 };   /* a page finds its slot from its id: CharaList0 = 0x28 */
        constexpr s32 BCount = 9;
        constexpr s32 KCursor = 5, KChara = 6, KParts = 7, KPCursor = 8;
        s32 s_Phase = 0;            /* 0 character screen, 1 kart parts */
        bool s_PartsStarted = false;
    bool s_BackPending = false;   /* players 1-4 go back to the characters: the parts windows close first */
        u8* s_BPages[BCount] = {};
        u32 s_BSpare[BCount] = {};
        u8* s_ASaved[BCount] = {};
        u8 s_BPicks[0x40] = {};
        u8 s_APicks[0x40] = {};
        /* the colour each local player last chose per character (settings +0x2014: Yoshi, Shy Guy, Metal/Gold, Inkling, Link, Birdo, Villager; 4 words
         * each): without copies players 5-8 got players 1-4's colours and changed them */
        u8 s_BColours[0x70] = {};
        u8 s_AColours[0x70] = {};
        bool s_HaveColours = false;
        bool s_BReady = false;
        bool s_InB = false;
        u32 s_BEdge[4] = {}, s_BRep[4] = {};     /* pads 5-8 as the game's UI input words (LocalSlot +0x10 press, +0x14 press or repeat) */
        u32 s_ASlotIn[4][2] = {};
        /* the four local Player objects' picks (+0x20C .. +0x21F: flag, body, tire, glider, character): players 5-8's while B is switched in */
        constexpr ptrdiff_t PlPick = 0x20C;
        constexpr size_t PlPickSize = 0x18;   /* flag, body, tire, glider, character, colour variant (Yoshi, Birdo, Shy Guy ...) */
        u8 s_BPlayer[4][PlPickSize] = {};
        u8 s_APlayer[4][PlPickSize] = {};

        u8* PlayerObj(s32 k) {
            u8* mgr = reinterpret_cast<u8* (*)()>(exl::util::modules::GetTargetStart() + game::GetPlayerMgr)();
            if (mgr == nullptr)
                return nullptr;
            u8** players = *reinterpret_cast<u8***>(mgr + game::PlayerMgrPlayers + 8);
            return players != nullptr ? players[k] : nullptr;
        }
        s32 s_Depth = 0;
        bool s_BStarted = false;
        s32 s_CursorsIn = 0;   /* ticks since players 5-8's cursors got their places */

        /*
         * The menu scene and its pages stay in memory for the whole session, also during a race, and so do the copies: the race only needs
         * their ids. They are kept and put back at the next character screen; made anew for each race (5 MB from the menu's heap, never
         * given back) the third screen ran out of memory. The flow state they had when new is put back with them.
         */
        struct KeptPages {
            u8* scene;
            u8* orig;
            u8* page[BCount];
            uintptr_t vtable[BCount];
        };
        KeptPages s_Kept = {};

        struct NewState {
            s32 state[BCount];
            u8 running[BCount];
            u32 flags18c[BCount], flags190[BCount], flags1a8[BCount];
            u8 charaInit;
            u64 charaSlot[4], partsSlot[4];
            u32 charaGrid[4], partsGrid[4];
        };
        NewState s_New = {};

        /* the select flows' own objects have the grid at +0x1B0; the other pages only have the common part up to +0x1A8 */
        void CopyNewState(bool save) {
            auto move = [save](auto& kept, auto& live) {
                if (save)
                    kept = live;
                else
                    live = kept;
            };
            for (s32 k = 0; k < BCount; k++) {
                u8* p = s_BPages[k];
                move(s_New.state[k], At<s32>(p, 0x120));
                move(s_New.running[k], At<u8>(p, 0x158));
                move(s_New.flags18c[k], At<u32>(p, 0x18C));
                move(s_New.flags190[k], At<u32>(p, 0x190));
            }
            u8* chara = s_BPages[KChara];
            u8* parts = s_BPages[KParts];
            move(s_New.flags1a8[KChara], At<u32>(chara, 0x1A8));
            move(s_New.flags1a8[KParts], At<u32>(parts, 0x1A8));
            move(s_New.charaInit, At<u8>(chara, 0x8C5));
            for (s32 k = 0; k < 4; k++) {
                move(s_New.charaSlot[k], At<u64>(chara, 0x904 + 8 * k));
                move(s_New.partsSlot[k], At<u64>(parts, 0x460 + 8 * k));
                if (u8* grid = At<u8*>(chara, 0x1B0))
                    move(s_New.charaGrid[k], At<u32>(grid, 0x28 + 0x20 * k));
                if (u8* grid = At<u8*>(parts, 0x1B0))
                    move(s_New.partsGrid[k], At<u32>(grid, 0x28 + 0x20 * k));
            }
        }
        constexpr ptrdiff_t PicksOff = 0x1FB4;
        constexpr ptrdiff_t ColoursOff = 0x2014;

        u8* Manager() { return Fn<u8* (*)()>(game::UiManager)(); }

        u8* PageById(u8* mgr, u32 id) {
            if (mgr == nullptr || id >= At<u32>(mgr, 0x28))
                return nullptr;
            return At<u8**>(mgr, 0x30)[id];
        }

        u8* DrawTable(u8* mgr, u32 id) {
            if (mgr == nullptr || id >= At<u32>(mgr, 0x38))
                return nullptr;
            return At<u8*>(mgr, 0x40) + id;
        }

        /* The layout's root pane: layout part (page+0x1D0) +0x30 -> +0x10 layout -> +0x18 root pane. */
        u8* RootPane(u8* page) {
            u8* part = page != nullptr ? At<u8*>(page, PanelsLayoutPart) : nullptr;
            u8* layout = part != nullptr ? At<u8*>(part + 0x30, 0x10) : nullptr;
            return layout != nullptr ? At<u8*>(layout, 0x18) : nullptr;
        }

        /* Pane SRT (nn::ui2d::Pane): translate f32 x3 at +0x30, rotate x3 at +0x3C, scale x2 at +0x48, size at +0x50. */
        [[maybe_unused]] void Place(u8* pane, f32 ty, f32 sy) {
            if (pane == nullptr)
                return;
            At<f32>(pane, game::PaneTranslate + 4) = ty;
            At<f32>(pane, 0x4C) = sy;
        }
    }

    /*
     * Probe: the pane tree of page 22's layout. nn::ui2d::Pane (guess, checked by the dump): +0x08 / +0x10 sibling links,
     * +0x18 parent, +0x20.. children list, name somewhere in the first 0x100 bytes; the dump prints the offset of the name.
     */
    static void DumpPane(u8* p, s32 depth, s32& n) {
        if (p == nullptr || depth > 4 || n > 300)
            return;
        n++;
        /* the pane name: the first printable run of >= 3 chars at a 4-aligned offset */
        const char* name = "?";
        s32 noff = -1;
        for (s32 off = 0x60; off < 0x100 && noff < 0; off += 4) {
            const char* c = reinterpret_cast<const char*>(p + off);
            s32 k = 0;
            while (k < 24 && c[k] >= 0x20 && c[k] < 0x7F) k++;
            if (k >= 3 && c[k] == 0) { name = c; noff = off; }
        }
        f32* t = reinterpret_cast<f32*>(p + game::PaneTranslate);
        f32* sz = reinterpret_cast<f32*>(p + game::PaneSize);
        LOG("vt %lx pane %*s%s @%p (name +%x) t(%d,%d) s(%d.%02d,%d.%02d) size(%d,%d) flags %02x", *reinterpret_cast<uintptr_t*>(p) - Base(), depth * 2, "", name, p, noff,
            (s32)t[0], (s32)t[1], (s32)At<f32>(p, 0x48), (s32)(At<f32>(p, 0x48) * 100) % 100, (s32)At<f32>(p, 0x4C),
            (s32)(At<f32>(p, 0x4C) * 100) % 100, (s32)sz[0], (s32)sz[1], p[game::PaneFlags]);
        /* children: an intrusive list whose head is in the pane; try +0x20 (head node: next at +0, prev at +8),
         * nodes at child+0x08 */
        if (name[0] == 'L' && name[1] == '_' && name[2] == 'C' && name[3] == 'h' && name[4] == 'a' && name[5] == 'r' && name[6] == 'a' && name[7] == '_')
            return;   /* the 48 character icons of the grid */
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        s32 guard = 0;
        while (node != nullptr && node != head && guard++ < 60) {
            DumpPane(node - 0x08, depth + 1, n);
            node = At<u8*>(node, 0);
        }
    }

    /* char[24] at a fixed place in every pane (nn::ui2d::Pane): these searches run over whole pages every frame of the select screens */
    static const char* PaneName(u8* p) { return reinterpret_cast<const char*>(p + game::PaneName); }

    /* Depth-first search through the pane tree (into part layouts too, unlike findPane): the nth pane named `name` under `p`. */
    static u8* FindDeep(u8* p, const char* name, s32& nth, s32 depth = 0) {
        if (p == nullptr || depth > 10)
            return nullptr;
        if (!std::strncmp(PaneName(p), name, 24) && nth-- == 0)
            return p;
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        s32 guard = 0;
        while (node != nullptr && node != head && guard++ < 80) {
            if (u8* r = FindDeep(node - 0x08, name, nth, depth + 1))
                return r;
            node = At<u8*>(node, 0);
        }
        return nullptr;
    }

    /* Probe: the pane tree of UI page `id` (layout part +0x1D0 -> +0x30 -> +0x10 layout -> +0x18 root). */
    void DumpPageTree(u32 id) {
        u8* mgr = Fn<u8* (*)()>(game::UiManager)();
        u8* page = mgr != nullptr && id < At<u32>(mgr, 0x28) ? At<u8**>(mgr, 0x30)[id] : nullptr;
        u8* part = page != nullptr ? At<u8*>(page, PanelsLayoutPart) : nullptr;
        u8* lay = part != nullptr ? At<u8*>(part + 0x30, 0x10) : nullptr;
        LOG("panes of page %u (%p, part %p, layout %p):", id, page, part, lay);
        /* the root pane: a pointer among the page object's first 0x1000 bytes to a pane named "RootPane" */
        u8* root = nullptr;
        for (s32 off = 0; off < 0x1000 && page != nullptr && root == nullptr; off += 8) {
            uintptr_t v = At<uintptr_t>(page, off);
            if (v < 0x2000000000ull || v > 0x2400000000ull || (v & 7) != 0)
                continue;
            if (!std::strcmp(PaneName(reinterpret_cast<u8*>(v)), "RootPane")) {
                root = reinterpret_cast<u8*>(v);
                LOG("  RootPane at page +0x%x", off);
            }
        }
        s32 n = 0;
        if (root != nullptr)
            DumpPane(root, 0, n);
    }

    static void DumpIcon(u8* p, s32 depth, s32& n) {
        if (p == nullptr || depth > 6 || n > 80)
            return;
        n++;
        const char* name = "?";
        for (s32 off = 0x60; off < 0x100; off += 4) {
            const char* s = reinterpret_cast<const char*>(p + off);
            s32 k = 0;
            while (k < 24 && s[k] >= 0x20 && s[k] < 0x7F) k++;
            if (k >= 3 && s[k] == 0) { name = s; break; }
        }
        f32* t = reinterpret_cast<f32*>(p + game::PaneTranslate);
        f32* sz = reinterpret_cast<f32*>(p + game::PaneSize);
        LOG("icon %*s%s t(%d,%d) size(%d,%d) flags %02x", depth * 2, "", name, (s32)t[0], (s32)t[1], (s32)sz[0], (s32)sz[1], p[game::PaneFlags]);
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        s32 guard = 0;
        while (node != nullptr && node != head && guard++ < 60) {
            DumpIcon(node - 0x08, depth + 1, n);
            node = At<u8*>(node, 0);
        }
    }

    static void DumpTree(u8* root) {
        s32 n = 0;
        LOG("sel8: pane tree of page 22 (root %p):", root);
        DumpPane(root, 0, n);
    }

    /* A pane of page `page`'s layout by name (the page's layout part +0x30, findPane 8AD8E8). */
    static u8* Find(u8* page, const char* name) {
        u8* part = page != nullptr ? At<u8*>(page, PanelsLayoutPart) : nullptr;
        if (part == nullptr)
            return nullptr;
        struct SafeString { uintptr_t vtable; const char* str; } n {
            *reinterpret_cast<uintptr_t*>(Base() + game::SafeStringVtableGot) + 0x10, name };
        return Fn<u8* (*)(u8*, SafeString*)>(game::FindPane)(part + 0x30, &n);
    }

    static void SetSrt(u8* pane, f32 x, f32 y, f32 scale) {
        if (pane == nullptr)
            return;
        if (At<f32>(pane, game::PaneTranslate) != x || At<f32>(pane, game::PaneTranslate + 4) != y || At<f32>(pane, 0x48) != scale)
            pane[game::PaneFlags] |= 0x10;   /* its matrices have to be worked out again */
        At<f32>(pane, game::PaneTranslate) = x;
        At<f32>(pane, game::PaneTranslate + 4) = y;
        At<f32>(pane, 0x48) = scale;
        At<f32>(pane, 0x4C) = scale;
    }


    /* dual8: instance B's grid shows only its cursors: hide every character icon pane (names L_Chara_NN) under the page's layout. */
    static void HideIcons(u8* p, s32 depth, s32& n) {
        if (p == nullptr || depth > 8 || n > 1500)
            return;
        n++;
        const char* name = PaneName(p);
        if (!std::strncmp(name, "L_Chara_", 8))
            p[game::PaneFlags] |= 1;   /* B's icon parts start hidden (the grid page shows them for A); their cursors need them visible */
        /* instance B's icon parts keep only their cursor (N_Cursor_00): the sprite panes under them are hidden */
        if (!config::Get().showb && (!std::strcmp(name, "B_Btn_00") || !std::strcmp(name, "N_Btn_OnOff") || !std::strncmp(name, "P_Base_", 7) || !std::strcmp(name, "P_Chara_00"))) {
            p[game::PaneFlags] &= ~1;
            return;
        }
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        s32 guard = 0;
        while (node != nullptr && node != head && guard++ < 80) {
            HideIcons(node - 0x08, depth + 1, n);
            node = At<u8*>(node, 0);
        }
    }


    /*
     * Switch 2 colours for players 5-8 (docs/TARGET-LAYOUT.md "Player colours"). The Switch 1 banners are Window panes whose content has four vertex colours
     * (pane +0xF0, RGBA bytes, top-left, top-right, bottom-left, bottom-right): a light top and a saturated bottom, e.g. P1 FFE100 / FF6400, P3 FF5050 / FF0000.
     */
    struct Grad { u8 tr, tg, tb, br, bg, bb; };
    constexpr Grad Colours58[4] = {   /* tuned in Eden against the sampled Switch 2 banners */
        { 0xE8, 0x12, 0x12, 0xA0, 0x00, 0x00 },   /* P5 red    #E43938 */
        { 0x00, 0x74, 0xFF, 0x00, 0x30, 0xE0 },   /* P6 blue   #129CF9 */
        { 0x90, 0x10, 0xFF, 0x48, 0x00, 0xE0 },   /* P7 purple #AB39F9 */
        { 0xF8, 0x4C, 0x28, 0xE0, 0x28, 0x00 },   /* P8 orange #F07F56 */
    };

    static void SetVtx(u8* pane, ptrdiff_t off, const Grad& g) {
        if (pane == nullptr)
            return;
        u8* v = pane + off;
        for (s32 i = 0; i < 4; i++) {
            bool top = i < 2;
            v[i * 4 + 0] = top ? g.tr : g.br;
            v[i * 4 + 1] = top ? g.tg : g.bg;
            v[i * 4 + 2] = top ? g.tb : g.bb;
            /* alpha byte kept */
        }
    }

    /* B's four name banners (players 5-8): every W_NameBG_0n variant of L_Name_0k gets player 5 + k's colour (only the visible one draws). */
    static void ColourBanners58(u8* page) {
        u8* root = RootPane(page);
        for (s32 k = 0; k < 4 && k < config::g_RequestedPlayers - 4 && root != nullptr; k++) {   /* an absent player's stays the game's grey */
            char nm[16];
            std::snprintf(nm, sizeof(nm), "L_Name_%02d", k);
            s32 nth = 0;
            u8* name = FindDeep(root, nm, nth);
            for (s32 v = 0; v < 5 && name != nullptr; v++) {
                char bg[16];
                std::snprintf(bg, sizeof(bg), "W_NameBG_%02d", v);
                s32 n2 = 0;
                SetVtx(FindDeep(name, bg, n2), 0xF0, Colours58[k]);
            }
        }
    }


    /* Cursor frames: Picture panes P_BtnCursorBase_0n / P_BtnCursorGlw_0n (the four corners) carry the slot colour as four vertex colours at +0xE8 (P1 FFC800, P2 00FFFF). */
    constexpr u8 Cursor58[4][3] = { { 0xD0, 0x00, 0x00 }, { 0x10, 0x50, 0xFF }, { 0x78, 0x14, 0xFF }, { 0xFF, 0x46, 0x04 } };

    static void ColourCursorTree(u8* p, s32 k, s32 depth) {
        if (p == nullptr || depth > 8)
            return;
        const char* nm = PaneName(p);
        if (!std::strncmp(nm, "P_BtnCursorBase_", 16) || !std::strncmp(nm, "P_BtnCursorGlw_", 15)) {
            for (s32 i = 0; i < 4; i++) {
                u8* v = p + 0xE8 + i * 4;
                v[0] = Cursor58[k][0];
                v[1] = Cursor58[k][1];
                v[2] = Cursor58[k][2];
            }
        }
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        s32 guard = 0;
        while (node != nullptr && node != head && guard++ < 40) {
            ColourCursorTree(node - 0x08, k, depth + 1);
            node = At<u8*>(node, 0);
        }
    }

    /* The pause menu's cursor is the first slot's, whoever of players 5-8 paused (pause.cpp): in that player's colour until the race goes on. */
    constexpr u32 KCursorId = 13;
    static u8 s_CursorKept[24][16];
    static s32 s_CursorPanes = 0;
    static s32 s_CursorTint = -1;

    static void TintSlotCursor(u8* p, s32 k, bool keep, s32& n, s32 depth) {
        if (p == nullptr || depth > 8)
            return;
        const char* nm = PaneName(p);
        if (n < 24 && (!std::strncmp(nm, "P_BtnCursorBase_", 16) || !std::strncmp(nm, "P_BtnCursorGlw_", 15))) {
            u8* v = p + 0xE8;
            if (keep)
                std::memcpy(s_CursorKept[n], v, 16);
            if (k < 0 && n < s_CursorPanes)
                std::memcpy(v, s_CursorKept[n], 16);
            for (s32 i = 0; i < 4 && k >= 0; i++)
                std::memcpy(v + i * 4, Cursor58[k], 3);
            n++;
        }
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        s32 guard = 0;
        while (node != nullptr && node != head && guard++ < 40) {
            TintSlotCursor(node - 0x08, k, keep, n, depth + 1);
            node = At<u8*>(node, 0);
        }
    }

    void TintPauseCursor(s32 slot) {
        if ((slot < 0 && s_CursorTint < 0) || slot >= 4)
            return;
        u8* mgr = Fn<u8* (*)()>(game::UiManager)();
        u8* page = mgr != nullptr && At<u32>(mgr, 0x28) > KCursorId ? At<u8**>(mgr, 0x30)[KCursorId] : nullptr;
        u8* o = page != nullptr ? At<u8*>(page, 0x1D0) : nullptr;
        u8* lay = o != nullptr ? At<u8*>(o + 0x30, 0x10) : nullptr;
        u8* root = lay != nullptr ? At<u8*>(lay, 0x18) : nullptr;
        if (root == nullptr)
            return;
        s32 n = 0;
        TintSlotCursor(root, slot, slot >= 0 && s_CursorTint < 0, n, 0);
        if (slot >= 0 && s_CursorTint < 0)
            s_CursorPanes = n;
        if (slot != s_CursorTint)
            LOG("pause58: the menu's cursor in %s colour (%d pictures)", slot < 0 ? "player 1's" : "the pausing player's", n);
        s_CursorTint = slot;
    }

    constexpr s32 CursorsReady = 4;
    static void ColourCursors58(u8* cursorPage) {
        s32 need = config::g_RequestedPlayers - 4;
        for (s32 k = 0; k < 4 && cursorPage != nullptr; k++) {
            u8* o = At<u8*>(cursorPage, 0x1D0 + 8 * k);
            u8* lay = o != nullptr ? At<u8*>(o + 0x30, 0x10) : nullptr;
            u8* root = lay != nullptr ? At<u8*>(lay, 0x18) : nullptr;
            if (root == nullptr)
                continue;
            ColourCursorTree(root, k, 0);
            /* a player 5-8 slot nobody plays: no cursor. And none before they have their places (0.7 s, all in the middle of the screen until then) */
            static bool s_Hidden[4] = {};   /* by us, not by the game: the same copy may serve 7 players first and then 8 (found by dmagal1252-cmyk) */
            if (k >= need || s_CursorsIn < CursorsReady) {
                root[game::PaneFlags] &= ~1;
                s_Hidden[k] = true;
            } else if (s_CursorsIn == CursorsReady || s_Hidden[k]) {
                root[game::PaneFlags] |= 1;
                s_Hidden[k] = false;
            }
        }
    }


    /*
     * Players 5-8's panel groups (N_Player_00..03 of B's page) in their Switch 2 colours: every saturated vertex colour of a Picture (+0xE8) or Window content (+0xF0) pane
     * below the group gets the player's hue, keeping its saturation and brightness (the game paints these from players 1-4's colours). Banners (L_Name_0n) are set exactly
     * by ColourBanners58.
     */
    constexpr uintptr_t VtPicture = 0x12BF298, VtWindow = 0x12BF8E8;
    constexpr s32 Hue58[4] = { 2, 231, 265, 6 };   /* degrees in linear light (what vertex colours are): on screen Switch 2's frames, (237,58,18), (68,112,223), (153,25,224), (235,92,39) */

    static void Rehue(u8* rgb, s32 hue) {
        s32 r = rgb[0], g = rgb[1], b = rgb[2];
        s32 mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
        s32 mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
        if (mx == 0 || (mx - mn) * 100 < mx * 30)
            return;   /* white / grey / black: keep */
        if (hue < 0) {   /* an empty slot: light grey, darker where the colour was darker (Switch 2's "----" banner and strip) */
            u8 grey = static_cast<u8>(0x90 + (mx * 0x5C) / 0xFF);
            rgb[0] = rgb[1] = rgb[2] = grey;
            return;
        }
        s32 v = mx, c = mx - mn;
        s32 hp = hue % 360;
        s32 x = c * (60 - ((hp % 120) > 60 ? (hp % 120) - 60 : 60 - (hp % 120))) / 60;
        s32 rr = 0, gg = 0, bb = 0;
        if (hp < 60) { rr = c; gg = x; }
        else if (hp < 120) { rr = x; gg = c; }
        else if (hp < 180) { gg = c; bb = x; }
        else if (hp < 240) { gg = x; bb = c; }
        else if (hp < 300) { rr = x; bb = c; }
        else { rr = c; bb = x; }
        s32 m = v - c;
        rgb[0] = static_cast<u8>(rr + m);
        rgb[1] = static_cast<u8>(gg + m);
        rgb[2] = static_cast<u8>(bb + m);
    }

    /* A window's three switches: the button letters are in the player's colour, the pictures (yellow arrows) the same for everybody. */
    static void TintLetters(u8* p, s32 hue, s32 depth) {
        if (p == nullptr || depth > 12)
            return;
        if (!std::strncmp(PaneName(p), "P_BtnIcon_", 10) && *reinterpret_cast<uintptr_t*>(p) - Base() == VtPicture)
            for (s32 i = 0; i < 4; i++) Rehue(p + 0xE8 + i * 4, hue);
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        for (s32 guard = 0; node != nullptr && node != head && guard < 80; guard++, node = At<u8*>(node, 0))
            TintLetters(node - 0x08, hue, depth + 1);
    }

    static void TintTree(u8* p, s32 hue, s32 depth) {
        if (p == nullptr || depth > 12)
            return;
        const char* nm = PaneName(p);
        if (!std::strncmp(nm, "L_SwitchBtns_", 13)) {
            TintLetters(p, hue, 0);
            return;
        }
        if (!std::strncmp(nm, "L_Name_", 7) && hue >= 0) {   /* banners: ColourBanners58 (an empty slot's goes grey with the rest) */
            s32 nth = 0;
            TintTree(FindDeep(p, "N_DetailIcon_00", nth), hue, depth + 1);   /* but the -/+ hint beside them is one of these, */
            nth = 0;
            TintTree(FindDeep(p, "N_Parameter_All_00", nth), hue, depth + 1);   /* and so are the bars of its window */
            return;
        }
        if (!std::strncmp(nm, "T_Parameter_", 12)) {   /* the window's words: a text has its colour in its material (+0x148 -> +0xC) */
            if (u8* material = At<u8*>(p, 0x148))
                Rehue(material + 0xC, hue);
            return;
        }
        uintptr_t vt = *reinterpret_cast<uintptr_t*>(p) - Base();
        if (vt == VtPicture)
            for (s32 i = 0; i < 4; i++) Rehue(p + 0xE8 + i * 4, hue);
        else if (vt == VtWindow)
            for (s32 i = 0; i < 4; i++) Rehue(p + 0xF0 + i * 4, hue);
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        s32 guard = 0;
        while (node != nullptr && node != head && guard++ < 80) {
            TintTree(node - 0x08, hue, depth + 1);
            node = At<u8*>(node, 0);
        }
    }

    static u8* s_IconHolder = nullptr;

    static void LogIconHeap(const char* when) {
        u8* h = s_IconHolder;
        if (h == nullptr)
            return;
        for (ptrdiff_t off : { 0x8, 0x10 }) {
            u8* heap = At<u8*>(h, off);
            if (heap == nullptr)
                continue;
            uintptr_t* vt = *reinterpret_cast<uintptr_t**>(heap);
            u64 size = reinterpret_cast<u64 (*)(u8*)>(vt[0x70 / 8])(heap);
            u64 free = reinterpret_cast<u64 (*)(u8*)>(vt[0x78 / 8])(heap);
            LOG("dual8: parts icon heap +%lx (%s): vtable main+%lx size %lu free %lu; requests %u / %u, flag +70 %d", static_cast<long>(off), when,
                reinterpret_cast<uintptr_t>(vt) - exl::util::modules::GetTargetStart(), static_cast<unsigned long>(size), static_cast<unsigned long>(free),
                At<u32>(h, 0x48), At<u32>(h, 0x38), h[0x70]);
        }
    }

    /*
     * The holder's request list (+0x38 capacity 64, +0x40 entries, +0x48 count) is full with players 1-4 (16 colour icons a character), and 4104A8
     * past the end overwrote entry 0 (emulator: 64 -> 112 of 64). It now points at a list of 128 here (the holder lives as long as the game; 40C360
     * only clears it). Its texture heap (+0x10, 7.1 MB) holds 57 of them; it is made larger when the game creates it (IconHeapSize). Players
     * 5-8's characters are added one by one while the distinct icons fit (shared characters / colour groups cost nothing); the others
     * show the part in another loaded colour (FallbackIcons) instead of an empty box.
     */
    constexpr u32 IconListCap = 128;
    constexpr u32 IconBytes = 126000;   /* one icon at most (57 fit into 7.1 MB, 58 did not: player 8's boxes stayed empty) */
    alignas(8) u32 s_IconList[IconListCap] = {};
    u32 s_IconOk = 0xF;   /* players 5-8 whose colour icons were requested */
    u32 s_IconOf[4][56];  /* the icons of players 5-8, to look at what was really loaded */
    u32 s_IconNum[4] = {};
    bool s_IconCheck = false;

    void IconHeapSize(u32& size, u32& list) {
        uintptr_t base = exl::util::modules::GetTargetStart();
        u8** mgr = *reinterpret_cast<u8***>(base + game::HeapMgrRef);
        u8* heap = mgr != nullptr && *mgr != nullptr ? reinterpret_cast<u8* (*)(u8*)>(base + game::HeapCurrent)(*mgr) : nullptr;
        if (heap == nullptr)
            return;
        constexpr u32 Wanted = 0xD80000, Keep = 0x1000000;   /* 112 icons (8 characters); what has to stay free in one piece */
        u64 most = reinterpret_cast<u64 (*)(u8*, s32)>((*reinterpret_cast<uintptr_t**>(heap))[0x80 / 8])(heap, 8);
        u32 now = most >= static_cast<u64>(Wanted) + Keep ? Wanted : size;
        LOG("dual8: parts icon memory %x (the game's %x; its heap has %lx free in one piece)", now, size, static_cast<unsigned long>(most));
        if (now > size) {
            size = now;
            list = IconListCap;   /* also the number of loaded icons it can hold (+8: 24 bytes each) */
        }
    }

    u32 s_IconShown = 1000, s_EmptyBoxes = 0;

    u32 EmptyBoxes() { return s_EmptyBoxes; }

    /* after loading: an icon that did not fit has no entry in the holder's table (+0x20): that player's parts show in a loaded colour */
    static void CheckIcons() {
        u8* h = s_IconHolder;
        if (!s_IconCheck || h == nullptr || h[0x70] != 0 || At<u32>(h, 0x48) != 0)
            return;
        s_IconCheck = false;
        for (s32 k = 0; k < 4; k++) {
            u32 missing = 0;
            for (u32 i = 0; i < s_IconNum[k]; i++)
                missing += s_IconOf[k][i] < At<u32>(h, 0x18) && At<void**>(h, 0x20)[s_IconOf[k][i]] == nullptr;
            if (missing != 0) {
                s_IconOk &= ~(1u << k);
                LOG("dual8: %u of %u parts icons of player %d did not load", missing, s_IconNum[k], k + 5);
            }
        }
        LogIconHeap("loaded");
        s_IconShown = 0;
    }

    static u32 DropRepeats(u8* holder) {
        u32 n = At<u32>(holder, 0x48), m = 0;
        for (u32 i = 0; i < n && i < IconListCap; i++) {
            bool dup = false;
            for (u32 j = 0; j < m && !dup; j++)
                dup = s_IconList[j] == s_IconList[i];
            if (!dup)
                s_IconList[m++] = s_IconList[i];
        }
        At<u32>(holder, 0x48) = m;
        return m;
    }

    void BeforeIconCommit(u8* holder) {
        s_IconHolder = holder;
        s32 extra = config::g_RequestedPlayers - 4;
        if (!s_BReady || holder == nullptr || extra <= 0)
            return;
        if (At<u32*>(holder, 0x40) != s_IconList) {
            u32 cap = At<u32>(holder, 0x38), n = At<u32>(holder, 0x48);
            if (cap == 0 || cap > IconListCap || n > cap || At<u32*>(holder, 0x40) == nullptr)
                return;
            std::memcpy(s_IconList, At<u32*>(holder, 0x40), cap * sizeof(u32));
            At<u32*>(holder, 0x40) = s_IconList;
            At<u32>(holder, 0x38) = IconListCap;
            LOG("dual8: parts icon request list: room for %u (was %u)", IconListCap, cap);
        }
        u32 before = DropRepeats(holder);
        uintptr_t base = exl::util::modules::GetTargetStart();
        s32 added = 0;
        s_IconOk = 0;
        std::memset(s_IconNum, 0, sizeof(s_IconNum));
        s_IconCheck = true;
        auto free = [](u8* heap) { return reinterpret_cast<u64 (*)(u8*)>((*reinterpret_cast<uintptr_t**>(heap))[0x78 / 8])(heap); };
        u32 budget = 56;
        if (u8* entries = At<u8*>(holder, 0x8), *heap = At<u8*>(holder, 0x10); entries != nullptr && heap != nullptr)
            budget = static_cast<u32>(std::min(free(heap) / IconBytes, free(entries) / 24));
        for (s32 k = 0; k < 4 && k < extra; k++) {
            /* B's pick fields: live in the Player objects while B is switched in, else B's copy */
            u8 pick[PlPickSize];
            u8* pl = PlayerObj(k);
            std::memcpy(pick, s_InB && pl != nullptr ? pl + PlPick : s_BPlayer[k], PlPickSize);
            u32 chara = At<u32>(pick, 0x10);
            if (config::Get().iconstress)
                chara = 20 + static_cast<u32>(k);
            if (chara >= 0x40)
                continue;
            u32 variant = reinterpret_cast<u32 (*)(u8*)>(base + game::PartsVariant)(pick + 4);
            u32 n0 = At<u32>(holder, 0x48);
            if (n0 + 56 > IconListCap)   /* 4104A8 asks for up to 41 bodies + 15 gliders */
                break;
            reinterpret_cast<void (*)(u8*, u32*, u32)>(base + game::IconRequest)(holder, &chara, variant);
            u32 num = std::min<u32>(At<u32>(holder, 0x48) - n0, 56);
            std::memcpy(s_IconOf[k], s_IconList + n0, num * sizeof(u32));
            if (DropRepeats(holder) > budget) {
                At<u32>(holder, 0x48) = n0;   /* doesn't fit: this player's parts show in a loaded colour (FallbackIcons) */
            } else {
                added++;
                s_IconOk |= 1u << k;
                s_IconNum[k] = num;
            }
        }
        LOG("dual8: parts icons: %u for players 1-4, %u with %d of players 5-%d (at most %u)", before, At<u32>(holder, 0x48), added, 4 + extra, budget);
        LogIconHeap("commit");
    }

    /*
     * A player 5-8 whose colour icons didn't fit: their reels look the icons up for a character whose icons are loaded (player 1's), so the
     * boxes show the right part in that colour instead of nothing. The reel keeps the character for its lookups at +0x278 (474BF0 sets it on
     * every refill, so it is put back each frame); a change redraws the reel's items (+0x14).
     */
    static void FallbackIcons() {
        CheckIcons();
        /* once the strips are filled: each player's kart and glider picture has to be a loaded one, else its box is empty */
        if (s_IconShown < 90 && ++s_IconShown == 90 && s_Phase == 1 && s_PartsStarted && s_BPages[KParts] != nullptr)
            for (s32 k = 0; k < 4 && k < config::g_RequestedPlayers - 4; k++)
                for (ptrdiff_t off : { 0x3D0, 0x3F0 }) {
                    u8* r = k < static_cast<s32>(At<u32>(s_BPages[KParts], off)) ? At<u8**>(s_BPages[KParts], off + 8)[k] : nullptr;
                    if (r == nullptr)
                        continue;
                    u32 c = At<u32>(r, 0x278), v = At<u32>(r, 0x27C);
                    u32 idx = reinterpret_cast<u32 (*)(u8*, s32, s32, u32*, u32)>(Base() + game::IconIndex)(s_IconHolder, At<u32>(r, 0x274), 0, &c, v);
                    if (idx < At<u32>(s_IconHolder, 0x18) && At<void**>(s_IconHolder, 0x20)[idx] == nullptr) {
                        s_EmptyBoxes++;
                        LOG("dual8: player %d's %s picture %x (character %u, colour %u) is not loaded", k + 5, off == 0x3D0 ? "kart" : "glider", idx, c, v);
                    }
                }
        if (s_Phase != 1 || !s_PartsStarted || s_BPages[KParts] == nullptr)
            return;
        u8* b = s_BPages[KParts];
        u8* p1 = PlayerObj(0);
        if (p1 == nullptr || s_InB)
            return;
        u32 shown = At<u32>(p1, PlPick + 0x10);   /* player 1's character: its icons are always loaded */
        for (s32 k = 0; k < 4 && k < config::g_RequestedPlayers - 4; k++) {
            if (s_IconOk & (1u << k))
                continue;
            for (ptrdiff_t off : { 0x3D0, 0x3E0, 0x3F0 })
                if (k < static_cast<s32>(At<u32>(b, off)))
                    if (u8* r = At<u8**>(b, off + 8)[k])
                        if (At<u32>(r, 0x278) != shown) {
                            At<u32>(r, 0x278) = shown;
                            for (s32 i = 0; i < At<s32>(r, 0x280) && i < 6; i++)
                                r[0x288 + i * 0x18 + 0x14] = 1;
                        }
        }
    }

    s32 BColumn(s32 k) {
        u8* b = s_Phase == 1 && s_PartsStarted ? s_BPages[KParts] : nullptr;
        u8* grid = b != nullptr && k >= 0 && k < 4 ? At<u8*>(b, 0x1B0) : nullptr;
        if (grid == nullptr)
            return -1;
        /* the grid's cells: three a player */
        s32 cell = At<s32>(grid, 0x30 + 0x20 * k) - 3 * k;
        return cell >= 0 && cell < 3 ? cell : -1;
    }

    bool BPartsReady(s32 k) { return s_Phase == 1 && k >= 0 && k < 4 && s_BPages[KParts] != nullptr && At<s32>(s_BPages[KParts], 0x460 + 8 * k) == 3; }

    bool IsPanelsB(u8* page) { return page != nullptr && s_BReady && page == s_BPages[0]; }
    u32 BColour(s32 k, u32 chara) {
        if (k < 0 || k >= 4 || At<u32>(s_BPlayer[k], 0x10) != chara || !sel::HasColours(chara))
            return 0;
        return s_BPlayer[k][0x14];
    }

    /* Characters that share a cell of the grid; their list decides between them (4BBD18's kinds 5, 6, 7, 9). */
    static bool SameCell(u32 a, u32 b) {
        static constexpr u32 Pairs[][2] = { { 0x0D, 0x25 }, { 0x1F, 0x2B }, { 0x20, 0x24 }, { 0x29, 0x2A } };
        for (auto& p : Pairs)
            if ((a == p[0] || a == p[1]) && (b == p[0] || b == p[1]))
                return true;
        return false;
    }

    bool BPick(s32 k, u32& chara, u32& body, u32& tire, u32& glider) {
        if (k < 0 || k >= 4)
            return false;
        /* s_BPicks mirrors settings +0x1FB4: the characters under the cursors (+0x00), characters (+0x10), bodies (+0x20), tires (+0x30) */
        chara = At<u32>(s_BPicks, 4 * k);
        if (SameCell(chara, At<u32>(s_BPlayer[k], 0x10)))
            chara = At<u32>(s_BPlayer[k], 0x10);
        body = At<u32>(s_BPicks, 0x20 + 4 * k);
        tire = At<u32>(s_BPicks, 0x30 + 4 * k);
        /* on the parts screen the Player object has all three as the player goes through them (what the menu reloads players 1-4's karts from) */
        glider = At<u32>(s_BPlayer[k], 0xC);
        if (s_Phase == 1 && s_PartsStarted) {
            if (At<u32>(s_BPlayer[k], 4) < 0x100)
                body = At<u32>(s_BPlayer[k], 4);
            if (At<u32>(s_BPlayer[k], 8) < 0x100)
                tire = At<u32>(s_BPlayer[k], 8);
        }
        return chara < 0x40;
    }

    static void TintGroups58(u8* page) {
        u8* root = RootPane(page);
        for (s32 k = 0; k < 4 && root != nullptr; k++) {
            char nm[16];
            std::snprintf(nm, sizeof(nm), "N_Player_%02d", k);
            s32 nth = 0;
            u8* grp = FindDeep(root, nm, nth);
            /* rows of players 5-8 nobody plays: the game's empty slot ("----" banner, empty strip), in grey as on Switch 2 */
            TintTree(grp, k < config::g_RequestedPlayers - 4 ? Hue58[k] : -1, 0);
            /* its name: "----" (the parts screen writes it; the character screen kept the default character's name) */
            /* and until players 5-8's half has been set up (about a second after the screen comes): the layout's own sample text ("Peach Rosa Metálico") */
            bool empty = k >= config::g_RequestedPlayers - 4;
            static bool s_Dashes[4] = {};
            static char16_t s_Name[4][32] = {};   /* what "----" went over: the game writes a name only when the cursor moves, and with one player more this one counts */
            if (grp != nullptr && s_Phase == 0 && (empty || !s_BStarted || s_Dashes[k])) {
                char ln[16];
                std::snprintf(ln, sizeof(ln), "L_Name_%02d", k);
                s32 n1 = 0, n2 = 0;
                u8* name = FindDeep(grp, ln, n1);
                u8* text = name != nullptr ? FindDeep(name, "T_Name_00", n2) : nullptr;
                const char16_t* now = text != nullptr ? At<const char16_t*>(text, game::TextBoxString) : nullptr;
                if (now == nullptr)
                    continue;
                bool dashes = now[0] == u'-' && now[1] == u'-';
                const char16_t* put = u"";
                if (empty) {
                    if (!dashes && now[0] != 0) {
                        s32 i = 0;
                        for (; i < 31 && now[i] != 0; i++)
                            s_Name[k][i] = now[i];
                        s_Name[k][i] = 0;
                    }
                    put = u"----";
                } else if (s_BStarted) {
                    s_Dashes[k] = false;
                    if (!dashes)
                        continue;
                    put = s_Name[k];
                }
                if (empty)
                    s_Dashes[k] = true;
                reinterpret_cast<void (*)(u8*, const char16_t*)>(Base() + game::UiSetText)(text, put);
            }
        }
    }


    /*
     * Players 5-8's podium stand-in: the Switch 1 menu draws four 3D podiums (players 1-4). For players 5-8 the per-player CameraPlay frame of B's panels
     * (L_CameraPlay_0k, where the camera picture would replace the podium) shows the face of the character under the player's cursor: its P_Base_00 picture
     * takes texture map 0 (material +0x50 / +0x58; material = pane +0xE0) of that grid cell's icon (P_Chara_00 of the cell's part in B's grid).
     */
    /* World position of a pane: translate + parent's world (scale multiplies): enough for the panel tree (no rotations). */
    static void PaneWorld(u8* p, f32& x, f32& y, f32& s) {
        x = 0; y = 0; s = 1;
        u8* chain[16];
        s32 n = 0;
        for (u8* q = p; q != nullptr && n < 16; q = At<u8*>(q, 0x18))
            chain[n++] = q;
        for (s32 i = n - 1; i >= 0; i--) {
            u8* q = chain[i];
            x += s * At<f32>(q, game::PaneTranslate);
            y += s * At<f32>(q, game::PaneTranslate + 4);
            s *= At<f32>(q, 0x48);
        }
    }

    static void FacePodiums58(u8* panels, u8* grid, bool on) {
        u8* root = RootPane(panels);
        if (root == nullptr || grid == nullptr)
            return;
        s32 need = config::g_RequestedPlayers - 4;
        for (s32 k = 0; k < 4; k++) {
            char nm[16];
            std::snprintf(nm, sizeof(nm), "L_Chara_%02d", 44 + k);
            s32 nth = 0;
            u8* carrierPart = FindDeep(root, nm, nth);
            s32 n2 = 0;
            u8* onoff = carrierPart != nullptr ? FindDeep(carrierPart, "N_Btn_OnOff", n2) : nullptr;
            s32 n3 = 0;
            u8* pic = onoff != nullptr ? FindDeep(onoff, "P_Chara_00", n3) : nullptr;
            if (pic == nullptr)
                continue;
            if (!on || k >= need) {
                onoff[game::PaneFlags] &= ~1;
                continue;
            }
            /* the character under player 5+k's cursor: its grid icon's texture */
            u32 cell = At<u32>(grid, 0x30 + 0x20 * k);
            if (cell >= At<u32>(grid, 0x10))
                continue;
            u8* cellObj = At<u8**>(grid, 0x18)[cell];
            u8* part = cellObj != nullptr ? At<u8*>(cellObj, 0x10) : nullptr;
            u8* proot = part != nullptr ? At<u8*>(part, 0x18) : nullptr;
            s32 n4 = 0;
            u8* face = proot != nullptr ? FindDeep(proot, "P_Chara_00", n4) : nullptr;
            if (face == nullptr)
                continue;
            u8* fm = At<u8*>(face, 0xE0);
            u8* pm = At<u8*>(pic, 0xE0);
            if (fm == nullptr || pm == nullptr)
                continue;
            At<u64>(pm, 0x50) = At<u64>(fm, 0x50);
            At<u64>(pm, 0x58) = At<u64>(fm, 0x58);
            /* visible chain down to the picture, its siblings hidden */
            onoff[game::PaneFlags] |= 1;
            for (const char* nmv : { "N_Btn_00", "N_TktOnOff_00" }) {
                s32 n5 = 0;
                if (u8* q = FindDeep(onoff, nmv, n5)) q[game::PaneFlags] |= 1;
            }
            s32 n6 = 0;
            if (u8* dlc = FindDeep(onoff, "P_DlcNewIcon_00", n6)) dlc[game::PaneFlags] &= ~1;
            pic[game::PaneFlags] |= 1;
            /* where: above player 5+k's banner, like a podium (rows 3-4: B's N_Player_0k group, column side) */
            char gn[16];
            std::snprintf(gn, sizeof(gn), "N_Player_%02d", k);
            s32 n7 = 0;
            u8* group = FindDeep(root, gn, n7);
            if (group == nullptr)
                continue;
            f32 gx, gy, gs;
            PaneWorld(group, gx, gy, gs);
            f32 tx = gx + ((k % 2 == 0) ? -70.0f : 70.0f), ty = gy + 25.0f;   /* layout units: where the 3D podiums of rows 1-2 sit relative to their banners */
            /* the picture's parent world transform, then the local translate that lands it on (tx, ty) at a podium-like size */
            u8* parent = At<u8*>(pic, 0x18);
            f32 px, py, ps;
            PaneWorld(parent, px, py, ps);
            if (ps <= 0.0f)
                continue;
            At<f32>(pic, game::PaneTranslate) = (tx - px) / ps;
            At<f32>(pic, game::PaneTranslate + 4) = (ty - py) / ps;
            f32 want = 0.78f / ps;   /* about a podium's size */
            At<f32>(pic, 0x48) = want;
            At<f32>(pic, 0x4C) = want;
        }
    }


    void EnterB();
    void ExitB();

    /*
     * The Switch 2 arrangement (TARGET-LAYOUT.md "Menus"): one character grid in the centre, four rows of half-size player panels on
     * each side, left P1 P3 P5 P7, right P2 P4 P6 P8. Page 22's panels are groups N_Player_00..03 (P1 top left, P2 top right, P3 bottom
     * left, P4 bottom right; layout space 1280 x 720, centre origin, y up). The original page gives rows 1-2, the copy rows 3-4; the
     * copy's grid and button hint are hidden.
     */
    constexpr f32 ViewScale = 0.95f;   /* the kart pictures, on top of the panel's scale */
    /* As measured in Switch 2 footage (9EMv4FRLoIA 0:08-0:24, 1280 x 720): the banners' centres at x 160 / 1120, y 146, 304, 462, 620, about
     * 183 x 22. A banner sits 170 beside and 132 below its group's origin (panel units).
     * 5 and 6 players: three rows instead of four (YFqs2kucoyE 0:22-0:56, 6 players): banners at y 194, 404, 612, about 207 x 25, and part strips
     * of 256 x 178, cut less. */
    constexpr f32 NameScale = 1.3f;   /* the banner, on top of the panel's scale */
    struct Metrics {
        f32 panel;          /* the panels' scale */
        f32 colX, row0, step;   /* the groups' places: +-colX, row n at row0 - n * step */
        f32 reel, reelCut, reelX, reelY;
        f32 winX, winY;     /* the "Ready!" window */
        f32 ready;
        f32 stats;          /* the - / + window above the banner */
    };
    constexpr Metrics Rows4 = { 0.5f, 395.0f, 280.0f, 158.0f, 1.52f, 0.55f, 464.0f, -21.0f, 1.35f, 0.78f, 1.15f, 0.75f };
    constexpr Metrics Rows3 = { 0.565f, 384.0f, 240.0f, 209.0f, 1.40f, 0.85f, 441.0f, 53.0f, 1.35f, 1.21f, 1.034f, 0.92f };
    static const Metrics& Lay() { return config::g_RequestedPlayers <= 6 ? Rows3 : Rows4; }
    static f32 RowY(s32 row) { return Lay().row0 - static_cast<f32>(row) * Lay().step; }
    f32 RowStep2() { return 2.0f * Lay().step; }

    /*
     * The part reels, as in the same footage: a 252 x 93 window beside the podium (x 351-603 / 677-929, 11 above the banner) with one part a
     * reel and slivers of the next ones, where the Switch 1 strip is nearly square and shows three. So the strip (691 x 536 units) is scaled to
     * the width and its height cut: the frame, the glass and the lines get lower, and each picture (a reel's pictures all cover its whole
     * 200 x 460 window, the parts scroll in their texture coordinates) shows only the middle of its texture.
     */

    struct Strip {
        u8* slot = nullptr;      /* L_KartSlot_0k */
        u8* ready = nullptr;     /* L_KartPartsOKWin_0k */
        u8* window = nullptr;    /* its frame */
        u8* cover = nullptr;     /* N_Cover_00, P_Grid_00, W_KSFrameBase_01 */
        u8* grid = nullptr;
        u8* frame = nullptr;
        u8* base = nullptr;      /* N_KartSlctBase_00, all of it: takes the scale, as the slot's own is animated */
    };
    static Strip s_Strips[2][4];
    static u8* s_StripPage[2] = {};   /* WideReels: the pages (root panes) whose strips are cut */
    static f32 s_StripCut[2] = { 1.0f, 1.0f };   /* and by how much */

    /* the strips' height as a part of the game's, from whatever it is now */
    static void CutStrips(u8* root, bool copy, f32 target) {
        Strip* strips = s_Strips[copy ? 1 : 0];
        f32& cut = s_StripCut[copy ? 1 : 0];
        if (s_StripPage[copy ? 1 : 0] != root)
            cut = 1.0f;   /* a new page: as the game made it */
        if (s_StripPage[copy ? 1 : 0] != root || cut != target) {
            s_StripPage[copy ? 1 : 0] = root;
            const f32 was = cut, ratio = target / cut;
            cut = target;
            for (s32 k = 0; k < 4; k++) {
                Strip& s = strips[k];
                s = Strip{};
                char name[24];
                auto find = [](u8* p, const char* n, s32 nth = 0) { return p != nullptr ? FindDeep(p, n, nth) : nullptr; };
                std::snprintf(name, sizeof(name), "L_KartSlot_%02d", k);
                s.slot = find(root, name);
                std::snprintf(name, sizeof(name), "L_KartPartsOKWin_%02d", k);
                s.ready = find(root, name);
                s.window = find(s.ready, "N_Win_00");
                s.base = find(s.slot, "N_KartSlctBase_00");
                s.cover = find(s.slot, "N_Cover_00");
                s.grid = find(s.slot, "P_Grid_00");
                s.frame = find(s.slot, "W_KSFrameBase_01");
                if (s.cover != nullptr)
                    At<f32>(s.cover, 0x4C) *= ratio;
                if (s.grid != nullptr)
                    At<f32>(s.grid, 0x4C) *= ratio;
                if (s.frame != nullptr)
                    At<f32>(s.frame, game::PaneSize + 4) *= ratio;
                auto crop = [&](u8* pic) {   /* the middle of the texture only */
                    if (pic == nullptr || *reinterpret_cast<uintptr_t*>(pic) - Base() != VtPicture || pic[0xF9] == 0)
                        return;
                    f32* uv = At<f32*>(pic, 0x100);   /* the four corners' texture coordinates: 0 0, 1 0, 0 1, 1 1 */
                    if (uv == nullptr || uv[1] != 0.5f - 0.5f * was || uv[5] != 0.5f + 0.5f * was)
                        return;
                    At<f32>(pic, game::PaneSize + 4) *= ratio;
                    uv[1] = uv[3] = 0.5f - 0.5f * cut;
                    uv[5] = uv[7] = 0.5f + 0.5f * cut;
                };
                for (const char* reel : { "L_Body_00", "L_Tire_00", "L_Glider_00" })
                    for (s32 i = 0; i < 4; i++) {
                        std::snprintf(name, sizeof(name), "P_Img_%02d", i);
                        crop(find(find(s.slot, reel), name));
                        std::snprintf(name, sizeof(name), "P_NewIcon_%02d", i);   /* the badge on it (new part, Mii emblem) */
                        crop(find(find(s.slot, reel), name));
                    }
            }
        }
    }

    /* An opacity set between two pictures counts from the next one on, the flag at once. Only what was hidden here is shown again. */
    static bool s_SlotHidden[4] = {}, s_BoxHidden[4] = {};
    static void HideWhileClosed(u8* pane, bool& hidden, bool closed) {
        if (closed && (pane[game::PaneFlags] & 1) != 0) {
            pane[game::PaneFlags] &= ~1;
            hidden = true;
        } else if (!closed && hidden) {
            pane[game::PaneFlags] |= 1;
            hidden = false;
        }
    }

    static void WideReels(u8* page, bool copy) {
        Strip* strips = s_Strips[copy ? 1 : 0];
        u8* root = RootPane(page);
        if (root == nullptr)
            return;
        const Metrics& m = Lay();
        CutStrips(root, copy, m.reelCut);
        for (s32 k = 0; k < 4; k++) {
            Strip& s = strips[k];
            f32 x = (k % 2 == 0) ? m.reelX : -m.reelX;
            if (s.base != nullptr) {
                At<f32>(s.base, 0x48) = m.reel;
                At<f32>(s.base, 0x4C) = m.reel;
            }
            if (s.slot != nullptr) {
                At<f32>(s.slot, game::PaneTranslate) = x;
                At<f32>(s.slot, game::PaneTranslate + 4) = m.reelY;
            }
            /* the windows open and close (the slot's opacity and size) with players 1-4's, picture for picture */
            u8* lead = s_Strips[0][0].slot;
            if (copy && s_Phase == 1 && s_PartsStarted && s.slot != nullptr && lead != nullptr && s_StripPage[0] == RootPane(s_Orig)) {
                s.slot[game::PaneAlpha] = lead[game::PaneAlpha];
                At<f32>(s.slot, 0x48) = At<f32>(lead, 0x48);
                At<f32>(s.slot, 0x4C) = At<f32>(lead, 0x4C);
                s.slot[game::PaneFlags] |= game::PaneMtxDirty;
                HideWhileClosed(s.slot, s_SlotHidden[k], lead[game::PaneAlpha] == 0);
                if (s_BackPending && s.ready != nullptr && s.ready[game::PaneAlpha] > lead[game::PaneAlpha])
                    s.ready[game::PaneAlpha] = lead[game::PaneAlpha];
            }
            if (s.ready != nullptr && s.window != nullptr) {
                At<f32>(s.ready, game::PaneTranslate) = x;
                At<f32>(s.ready, game::PaneTranslate + 4) = m.reelY + 4.0f;
                At<f32>(s.ready, 0x48) = m.ready;
                At<f32>(s.ready, 0x4C) = m.ready;
                At<f32>(s.window, 0x48) = m.winX;
                At<f32>(s.window, 0x4C) = m.winY;
            }
        }
    }

    /*
     * The - / + window with a kart's values is taller than the step between four rows: the top one left the screen, the others covered the name above (GitHub issue 3; the
     * sizes and the foot are dmagal1252-cmyk's, tried on a console). It shrinks towards the banner. What the pane holds is the layout's own place unless it is what was
     * put there last, so a page made anew, or another number of rows, starts from the right one.
     */
    static void FitStats(u8* name, bool copy, s32 k) {
        constexpr f32 Foot = 23.0f;   /* the window's lower edge, in the banner's units */
        struct Place { f32 x, y, scale; bool operator==(const Place&) const = default; };
        struct Fit { u8* pane; Place own, put; };
        static Fit s_Fit[2][4] = {};
        s32 nth = 0;
        u8* pane = FindDeep(name, "N_Parameter_All_00", nth);
        if (pane == nullptr)
            return;
        Fit& fit = s_Fit[copy][k];
        Place now = { At<f32>(pane, game::PaneTranslate), At<f32>(pane, game::PaneTranslate + 4), At<f32>(pane, 0x48) };
        if (fit.pane != pane || now != fit.put)
            fit.pane = pane, fit.own = now;
        f32 s = Lay().stats;
        fit.put = { s * fit.own.x, Foot + s * (fit.own.y - Foot), s * fit.own.scale };
        SetSrt(pane, fit.put.x, fit.put.y, fit.put.scale);
    }

    /*
     * Players 1-4's page is the game's own and stays open for the next choice of players: with 1-4 players after 5-8 it kept the small panels, names and part strips over
     * the karts. What Arrange moves on it is remembered before the first time and put back when it is shown to 4 players or fewer.
     */
    struct Placed { u8* pane; f32 x, y, sx, sy; };
    static Placed s_Placed[32];
    static s32 s_NPlaced = 0;
    static u8* s_PlacedPage = nullptr;   /* its root pane */

    static void KeepPlaces(u8* page) {
        u8* root = RootPane(page);
        if (root == nullptr || root == s_PlacedPage)
            return;
        s_PlacedPage = root;
        s_NPlaced = 0;
        auto keep = [](u8* pane) {
            if (pane != nullptr && s_NPlaced < 32)
                s_Placed[s_NPlaced++] = { pane, At<f32>(pane, game::PaneTranslate), At<f32>(pane, game::PaneTranslate + 4), At<f32>(pane, 0x48), At<f32>(pane, 0x4C) };
        };
        auto in = [](u8* p, const char* n) { s32 nth = 0; return p != nullptr ? FindDeep(p, n, nth) : nullptr; };
        for (s32 k = 0; k < 4; k++) {
            char n[24];
            auto named = [&](const char* format) { std::snprintf(n, sizeof(n), format, k); return n; };
            keep(Find(page, named("N_Player_%02d")));
            u8* name = Find(page, named("L_Name_%02d"));
            keep(name);
            keep(in(name, "N_Parameter_All_00"));
            u8* slot = in(root, named("L_KartSlot_%02d"));
            keep(slot);
            keep(in(slot, "N_KartSlctBase_00"));
            u8* ready = in(root, named("L_KartPartsOKWin_%02d"));
            keep(ready);
            keep(in(ready, "N_Win_00"));
        }
    }

    static void PutPlacesBack(u8* page) {
        u8* root = RootPane(page);
        if (root == nullptr || root != s_PlacedPage)
            return;
        CutStrips(root, false, 1.0f);
        for (s32 i = 0; i < s_NPlaced; i++) {
            const Placed& e = s_Placed[i];
            At<f32>(e.pane, game::PaneTranslate) = e.x;
            At<f32>(e.pane, game::PaneTranslate + 4) = e.y;
            At<f32>(e.pane, 0x48) = e.sx;
            At<f32>(e.pane, 0x4C) = e.sy;
            e.pane[game::PaneFlags] |= game::PaneMtxDirty;
        }
        root[game::PaneFlags] |= game::PaneMtxDirty;
        LOG("sel8: %d panes of players 1-4's page back in the game's places", s_NPlaced);
        s_PlacedPage = nullptr;
    }

    static void Arrange(u8* page, bool copy, s32 firstRow) {
        if (!copy)
            KeepPlaces(page);
        static const char* const Groups[4] = { "N_Player_00", "N_Player_01", "N_Player_02", "N_Player_03" };
        for (s32 k = 0; k < 4; k++) {
            s32 row = (k / 2) + firstRow;
            f32 x = (k % 2 == 0) ? -Lay().colX : Lay().colX;
            u8* group = Find(page, Groups[k]);
            SetSrt(group, x, RowY(row), Lay().panel);
            if (copy && group != nullptr) {   /* 5 and 6 players: no fourth row */
                static bool hidden[4] = {};
                bool gone = config::g_RequestedPlayers <= 6 && k >= 2;
                if (gone)
                    group[game::PaneFlags] &= ~1;
                else if (hidden[k])
                    group[game::PaneFlags] |= 1;
                hidden[k] = gone;
            }
            char ln[16];
            std::snprintf(ln, sizeof(ln), "L_Name_%02d", k);
            if (u8* name = Find(page, ln)) {
                At<f32>(name, 0x48) = NameScale;
                At<f32>(name, 0x4C) = NameScale;
                FitStats(name, copy, k);
            }
        }
        WideReels(page, copy);
        /* another number of rows on pages that are kept from the last time: everything moves (seen: 5 players after 8, player 5's strip over player 3's) */
        static f32 s_For[2] = {};
        static u32 s_Fresh[2] = {};
        if (s_For[copy] != Lay().panel) {
            s_For[copy] = Lay().panel;
            s_Fresh[copy] = 30;
        }
        if (u8* root = RootPane(page); s_Fresh[copy] > 0 && root != nullptr) {
            s_Fresh[copy]--;
            root[game::PaneFlags] |= 0x10;
        }
        if (copy && config::Get().dual8) {
            s32 n = 0;
            HideIcons(Find(page, "N_Chara_00"), 0, n);
            for (const char* name : { "N_ConSuppo_00", "W_GlassBoard_00" })   /* the glass behind the grid: this one would lie over the first page's icons */
                if (u8* pane = Find(page, name))
                    pane[game::PaneFlags] &= ~1;
        } else if (copy) {
            for (const char* name : { "N_Chara_00", "N_ConSuppo_00" })
                if (u8* pane = Find(page, name))
                    pane[game::PaneFlags] &= ~1;
        }
    }

    bool On() { return config::Get().sel8 && config::g_RequestedPlayers > 4; }

    /* The menu opens its pages once at boot, before a player count is picked: remember page 22's scene and layer then, open the
     * copy the first time page 22 is shown after a 5-8 player pick. */
    void AfterOpen(u8* scene, s32 id, s32 layer) {
        if (static_cast<u32>(id) != PanelsPage || !config::Get().sel8 || scene == nullptr)
            return;
        s_Scene = scene;
        s_Layer = layer;
        s_PlacedPage = s_StripPage[0] = nullptr;   /* a new page, maybe where the last one was */
        LOG("sel8: page 22 opened by scene %p, layer %d", scene, layer);
        s_Copy = nullptr;
        s_CopyId = 0;
        s_Kept = {};
    }

    /*
     * The first texture (material +0x50 / +0x58) of each picture on players 5-8's panels as the layout made it. The part strips show icons from a heap
     * that is emptied for each race and each parts screen; the kept page would draw freed ones until its setup runs.
     */
    struct PictureTexture {
        u8* material;
        u64 texture[2];
    };
    constexpr s32 MaxPictures = 8192;
    PictureTexture s_NewTextures[MaxPictures];
    s32 s_NNewTextures = 0;

    static void SaveTextures(u8* p, s32 depth) {
        if (p == nullptr || depth > 16)
            return;
        u8* material = At<uintptr_t>(p, 0) == Base() + game::PicturePaneVtable ? At<u8*>(p, 0xE0) : nullptr;
        if (material != nullptr && (At<u32>(material, 0x14) & 3) != 0 && At<u8*>(material, 0x18) == material + 0x50 && s_NNewTextures < MaxPictures)
            s_NewTextures[s_NNewTextures++] = { material, { At<u64>(material, 0x50), At<u64>(material, 0x58) } };
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        for (s32 guard = 0; node != nullptr && node != head && guard < 200; guard++) {
            SaveTextures(node - 0x08, depth + 1);
            node = At<u8*>(node, 0);
        }
    }

    /* Which panes of players 5-8's kart windows are visible on the first character screen: afterwards the "Ready!" plates stay up. */
    struct PaneShown {
        u8* pane;
        u8 visible, alpha;
        f32 place[10];   /* translate, rotate, scale, size (+0x30 .. +0x57) */
    };
    constexpr s32 MaxWindowPanes = 1024;
    PaneShown s_NewShown[MaxWindowPanes];
    s32 s_NNewShown = 0;
    s32 s_NNewStrips = 0;   /* of them the part strips'; the "Ready!" plates' follow */
    f32 s_NewCut = 1.0f;   /* the strips' cut (CutStrips) that the saved sizes have */

    static void SaveShown(u8* p, s32 depth) {
        if (p == nullptr || depth > 16)
            return;
        if (s_NNewShown < MaxWindowPanes) {
            PaneShown& e = s_NewShown[s_NNewShown++];
            e = { p, static_cast<u8>(p[game::PaneFlags] & 1), p[game::PaneAlpha], {} };
            std::memcpy(e.place, p + game::PaneTranslate, sizeof(e.place));
        }
        u8* head = p + 0x20;
        u8* node = At<u8*>(head, 0);
        for (s32 guard = 0; node != nullptr && node != head && guard < 200; guard++) {
            SaveShown(node - 0x08, depth + 1);
            node = At<u8*>(node, 0);
        }
    }

    static void CreateB(u8* mgr, u32 panelsSpare);
    static bool ReopenKept(u8* mgr);

    static void OpenCopy() {
        u8* mgr = Manager();
        u8* reg = Fn<u8* (*)()>(game::UiPageRegistry)();
        if (mgr == nullptr || reg == nullptr || s_Scene == nullptr) {
            LOG("sel8: can't open the copy (manager %p, registry %p, scene %p)", mgr, reg, s_Scene);
            return;
        }
        s_Orig = PageById(mgr, PanelsPage);
        if (ReopenKept(mgr))
            return;
        s_StripPage[0] = s_StripPage[1] = nullptr;   /* new pages, maybe at the old ones' addresses */
        u32 sid = 0;
        for (u32 i = SpareFirst; i <= SpareLast; i++)
            if (i < At<u32>(mgr, 0x28) && PageById(mgr, i) == nullptr && DrawTable(mgr, i) != nullptr) {
                sid = i;
                break;
            }
        if (sid == 0 || s_Orig == nullptr) {
            LOG("sel8: no free page id for the players 5-8 panels (original %p)", s_Orig);
            return;
        }
        /*
         * The layout file comes from the page id (the registry's name for it), so the copy is created as page 22 by the UI manager's
         * own createPage (726330: factory, init with page 22's layout, stored at pages[22]), then moved to the spare id and page 22's
         * original put back. The scene's opened-id range (+0x20 / +0x24, closed by id range on exit, 8B3B3C) is widened to cover it.
         */
        u8** pages = At<u8**>(mgr, 0x30);
        auto create = Fn<u8* (*)(u8*, u8*, u32, s32, u32, u8*)>(game::UiCreatePage);
        u8* copy = create(mgr, At<u8*>(s_Scene, 0x10), PanelsPage, s_Layer, 0, nullptr);   /* like openPage 8B3CB0: x1 = *(scene + 0x10) */
        pages[PanelsPage] = s_Orig;
        if (copy != nullptr) {
            pages[sid] = copy;
            At<u32>(copy, game::PageId) = sid;
            if (At<s32>(s_Scene, 0x20) > static_cast<s32>(sid)) At<s32>(s_Scene, 0x20) = static_cast<s32>(sid);
            if (At<s32>(s_Scene, 0x24) < static_cast<s32>(sid)) At<s32>(s_Scene, 0x24) = static_cast<s32>(sid);
        }
        s_Copy = PageById(mgr, sid);
        s_CopyId = s_Copy != nullptr ? sid : 0;
        s_Active = false;
        LOG("sel8: players 5-8 panel page %p (id %u, kind %d) next to %p (kind %d), layer %d", s_Copy, sid,
            s_Copy != nullptr ? At<s32>(s_Copy, game::PageKind) : -1, s_Orig, At<s32>(s_Orig, game::PageKind), s_Layer);
        if (s_Copy != nullptr)
            *DrawTable(mgr, sid) = 0xFF;
        if (s_Copy != nullptr && config::Get().dual8)
            CreateB(mgr, sid);
    }


    /* dual8: the other pages of instance B. Each is created as its original id (the id picks the layout / class), moved to a spare id, and the original put
     * back. While they are created the page table already holds B's earlier pages, so a page that looks up its neighbours by id finds B's. */
    static void CreateB(u8* mgr, u32 panelsSpare) {
        u8** pages = At<u8**>(mgr, 0x30);
        auto create = Fn<u8* (*)(u8*, u8*, u32, s32, u32, u8*)>(game::UiCreatePage);
        LOG("dual8: page table size %u, draw table size %u", At<u32>(mgr, 0x28), At<u32>(mgr, 0x38));
        s_BReady = false;
        s_BStarted = false;
        s_Phase = 0;
        s_PartsStarted = false;
        s_BackPending = false;
        s_BPages[0] = s_Copy;
        s_BSpare[0] = panelsSpare;
        u8* origs[BCount] = {};
        u8* saved[BCount] = {};
        for (s32 k = 0; k < BCount; k++) {
            origs[k] = PageById(mgr, BIds[k]);
            saved[k] = origs[k];
        }
        /* page 22 slot: B's panels while the rest are created */
        pages[BIds[0]] = s_BPages[0];
        bool ok = true;
        for (s32 k = 1; k < BCount && ok; k++) {
            u32 sid = 0;
            for (u32 i = SpareFirst; i <= SpareLast; i++) {
                bool taken = false;
                for (s32 j = 0; j < k; j++)
                    if (s_BSpare[j] == i) taken = true;
                if (!taken && i < At<u32>(mgr, 0x28) && PageById(mgr, i) == nullptr && DrawTable(mgr, i) != nullptr) { sid = i; break; }
            }
            if (sid == 0 || origs[k] == nullptr) { ok = false; LOG("dual8: no spare id / original for page %u", BIds[k]); break; }
            s32 layer = BIds[k] == 13 ? 12 : s_Layer;   /* the shared cursor page sits on layer 12 (ui: open page log), the rest on 10 */
            u8* p = create(mgr, At<u8*>(s_Scene, 0x10), BIds[k], layer, 0, nullptr);
            pages[BIds[k]] = origs[k];
            if (p == nullptr) { ok = false; LOG("dual8: createPage %u failed", BIds[k]); break; }
            s_BPages[k] = p;
            s_BSpare[k] = sid;
            pages[sid] = p;
            At<u32>(p, game::PageId) = sid;
            if (At<s32>(s_Scene, 0x20) > static_cast<s32>(sid)) At<s32>(s_Scene, 0x20) = static_cast<s32>(sid);
            if (At<s32>(s_Scene, 0x24) < static_cast<s32>(sid)) At<s32>(s_Scene, 0x24) = static_cast<s32>(sid);
            *DrawTable(mgr, sid) = 0xFF;
            /* B's page k is the table entry for the next creations */
            pages[BIds[k]] = p;
            LOG("dual8: page %u copy %p at spare id %u (vtable main+%lx)", BIds[k], p, sid, *reinterpret_cast<uintptr_t*>(p) - Base());
        }
        for (s32 k = 0; k < BCount; k++)
            pages[BIds[k]] = saved[k];   /* A's again */
        if (!ok)
            return;
        std::memset(s_BPicks, 0xFF, sizeof(s_BPicks));
        /* players 5-8 start as guests do: player 5 like player 2, not with the parts player 1 last used */
        for (s32 k = 0; k < 4; k++)
            if (u8* pl = PlayerObj(k == 0 ? 1 : k))
                std::memcpy(s_BPlayer[k], pl + PlPick, PlPickSize);
        s_BReady = true;
        CopyNewState(true);
        s_NNewShown = 0;
        s_NNewTextures = 0;
        SaveTextures(RootPane(s_BPages[0]), 0);
        LOG("dual8: %d pictures on the panels copy%s", s_NNewTextures, s_NNewTextures == MaxPictures ? " (more than fit)" : "");
        LOG("dual8: instance B ready: flow %p (panels field %p, A's %p)", s_BPages[5], At<u8*>(s_BPages[5], 0x728), At<u8*>(saved[5], 0x728));
    }

    /* the pages of the last character screen again (see KeptPages) */
    static bool ReopenKept(u8* mgr) {
        KeptPages kept = s_Kept;
        s_Kept = {};
        if (kept.scene == nullptr || kept.scene != s_Scene || kept.orig != s_Orig || !config::Get().dual8)
            return false;
        for (s32 k = 0; k < BCount; k++)
            if (kept.page[k] == nullptr || At<uintptr_t>(kept.page[k], 0) != kept.vtable[k]) {
                LOG("dual8: kept page %u is not there any more", BIds[k]);
                return false;
            }
        u32 ids[BCount] = {};
        s32 n = 0;
        for (u32 i = SpareFirst; i <= SpareLast && n < BCount; i++)
            if (i < At<u32>(mgr, 0x28) && PageById(mgr, i) == nullptr && DrawTable(mgr, i) != nullptr)
                ids[n++] = i;
        if (n < BCount) {
            LOG("dual8: only %d free page ids for the kept pages", n);
            return false;
        }
        u8** pages = At<u8**>(mgr, 0x30);
        for (s32 k = 0; k < BCount; k++) {
            s_BPages[k] = kept.page[k];
            s_BSpare[k] = ids[k];
            pages[ids[k]] = kept.page[k];
            At<u32>(kept.page[k], game::PageId) = ids[k];
            *DrawTable(mgr, ids[k]) = 0xFF;
            if (At<s32>(s_Scene, 0x20) > static_cast<s32>(ids[k])) At<s32>(s_Scene, 0x20) = static_cast<s32>(ids[k]);
            if (At<s32>(s_Scene, 0x24) < static_cast<s32>(ids[k])) At<s32>(s_Scene, 0x24) = static_cast<s32>(ids[k]);
        }
        s_Copy = s_BPages[0];
        s_CopyId = s_BSpare[0];
        s_Active = false;
        /* players 5-8 had all decided when the race began */
        u8* bf = s_BPages[KChara];
        for (s32 k = 0; k < 4; k++)
            if (At<s32>(bf, 0x904 + 8 * k) == 7)
                Fn<void (*)(u8*, u32)>(game::CellUndecide)(bf, k);
        CopyNewState(false);
        for (s32 i = 0; i < s_NNewTextures; i++) {
            At<u64>(s_NewTextures[i].material, 0x50) = s_NewTextures[i].texture[0];
            At<u64>(s_NewTextures[i].material, 0x58) = s_NewTextures[i].texture[1];
        }
        /* The saved sizes are those of the first game's number of rows. Back to that cut first, or the pictures' texture coordinates and s_StripCut
         * stay at the last game's (seen: 7 players after 6, strips 5-7 thinner than 1-4). */
        if (u8* root = RootPane(s_BPages[0]); s_NNewShown > 0 && root != nullptr && s_StripPage[1] == root)
            CutStrips(root, true, s_NewCut);
        for (s32 i = 0; i < s_NNewShown; i++) {
            const PaneShown& e = s_NewShown[i];
            u8* p = e.pane;
            const f32* now = At<f32[10]>(p, game::PaneTranslate);
            if (config::Get().selprobe && ((p[game::PaneFlags] & 1) != e.visible || p[game::PaneAlpha] != e.alpha || std::memcmp(now, e.place, sizeof(e.place)) != 0))
                LOG("dual8: pane %.24s: shown %d alpha %d t %d %d s%% %d %d size %d %d -> %d %d t %d %d s%% %d %d size %d %d", PaneName(p), p[game::PaneFlags] & 1,
                    p[game::PaneAlpha], (s32)now[0], (s32)now[1], (s32)(now[6] * 100), (s32)(now[7] * 100), (s32)now[8], (s32)now[9], e.visible, e.alpha,
                    (s32)e.place[0], (s32)e.place[1], (s32)(e.place[6] * 100), (s32)(e.place[7] * 100), (s32)e.place[8], (s32)e.place[9]);
            p[game::PaneFlags] = static_cast<u8>((p[game::PaneFlags] & ~1) | e.visible | game::PaneMtxDirty);
            p[game::PaneAlpha] = e.alpha;
            std::memcpy(p + game::PaneTranslate, e.place, sizeof(e.place));
        }
        s_BStarted = false;
        s_Phase = 0;
        s_PartsStarted = false;
        s_BackPending = false;
        /* s_BPicks stays as it was: the screen's setup puts each cursor on the last character, as for players 1-4. Cleared, players 5-8 started on Mario
         * after every race (semsem, 0.13.0-beta.13). */
        s_BReady = true;
        LOG("dual8: the kept pages are back at ids %u-%u (panels %p, flow %p)", ids[0], ids[BCount - 1], s_Copy, bf);
        return true;
    }

    bool InB() { return s_InB; }

    bool IsBPage(u8* page) {
        if (!s_BReady || page == nullptr)
            return false;
        for (s32 k = 1; k < BCount; k++)
            if (s_BPages[k] == page)
                return true;
        return false;
    }

    /* The menu scene closes its pages (8B3B3C): instance B's copies (and sel8's panels copy) sit at spare ids it doesn't own, so they are closed here first,
     * or they keep ids the race needs (hud58's extra RaceView pages, the race's own pages at 101..). */
    /*
     * The copies leave the scene's active list when the select screen does. Left there, the parts cursor page stayed in state 1 after players went back
     * from the 5-8 player character screen, above the page with the input: the game opens a dialog only when every page up there is in state 4 or 5
     * (8BD480), so the "Quit?" question of the next race's pause menu never came.
     */
    /*
     * The colour lists (CharaList0..3, pages 40-43): A on a character with colours moves the flow to its state +0x660 + 0x28 * slot, which puts that
     * slot's list page on the scene's active list. Players 5-8's copies do the same in B's context. The scene may only draw them: they are ticked in
     * UpdateB, and while the scene updates its pages they own no input (they would take players 1-4's pads).
     */
    static bool s_ListOpen[4] = {};
    static bool s_NotOwned = false;

    static s32 ActiveCount(u8* page) {
        u8* mgr = Manager();
        if (mgr == nullptr || page == nullptr)
            return 0;
        u8** list = At<u8**>(mgr, 0xB58);
        s32 n = 0;
        for (s32 i = 0; list != nullptr && i < At<s32>(mgr, 0xB50); i++)
            n += list[i] == page;
        return n;
    }
    static bool OnActiveList(u8* page) { return ActiveCount(page) > 0; }

    bool ActiveInB(u8* mgr, s32 id) { return InB() && id >= 0 && IsPanelsB(PageById(mgr, id)) && OnActiveList(PageById(mgr, id)); }

    bool IsBList(u8* page) {
        for (s32 k = 0; k < 4; k++)
            if (s_BReady && page != nullptr && s_BPages[1 + k] == page)
                return true;
        return false;
    }

    /*
     * The boxes over the player's own kart, above the banner, as on Switch 2 (E3PGUMdxj9o 0:47-0:60: about 118 x 110 of 1280 x 720 with eight players;
     * YFqs2kucoyE 0:30-0:37: 158 x 150, its middle 97 above the banner's, with six). The game puts them where a four-player panel's kart is.
     */
    static void PlaceLists() {
        if (config::g_RequestedPlayers <= 4)
            return;
        const Metrics& m = Lay();
        const bool three = config::g_RequestedPlayers <= 6;
        for (s32 k = 0; k < 8; k++) {
            u8* page = k < 4 ? PageById(Manager(), 40 + k) : (s_ListOpen[k - 4] ? s_BPages[1 + k - 4] : nullptr);
            if (page == nullptr || At<u8>(page, 0x158) == 0)
                continue;
            u8* root = RootPane(page);
            if (root == nullptr)
                continue;
            /* the game sets the root pane's x and the next pane's scale again every frame: the other one of each is ours */
            s32 nth = 0;
            u8* all = FindDeep(root, "N_All_00", nth);
            if (all == nullptr)
                continue;
            const f32 scale = three ? 0.61f : 0.46f, x = (k % 2 == 0) ? -480.0f : 480.0f;
            At<f32>(root, game::PaneTranslate + 4) = RowY(k / 2) - 132.0f * m.panel + (three ? 97.0f : 71.0f);
            At<f32>(root, 0x48) = scale;
            At<f32>(root, 0x4C) = scale;
            At<f32>(all, game::PaneTranslate) = (x - At<f32>(root, game::PaneTranslate)) / scale;
            root[game::PaneFlags] |= 0x10;
            /*
             * The player's cursor: the game copies the cell's matrix to it (8ADFB0) before the moved panes' matrices are worked out, so the frame
             * stood beside the box. Its place comes from the panes themselves here.
             */
            u8* grid = At<u8*>(page, 0x1B0);
            u8* cursors = k < 4 ? s_ASaved[KCursor] : s_BPages[KCursor];
            u8* cursor = cursors != nullptr ? At<u8*>(cursors, 0x1D0 + 8 * (k % 4)) : nullptr;
            u8* lay = cursor != nullptr ? At<u8*>(cursor + 0x30, 0x10) : nullptr;
            u8* frame = lay != nullptr ? At<u8*>(lay, 0x18) : nullptr;
            if (grid == nullptr || frame == nullptr || At<u32>(grid, 0x28 + 0x20 * (k % 4)) < 4)
                continue;
            u32 cell = At<u32>(grid, 0x30 + 0x20 * (k % 4));
            u8* part = cell < At<u32>(grid, 0x10) ? At<u8**>(grid, 0x18)[cell] : nullptr;
            if (part == nullptr)
                continue;
            /* the one cell is a window of its own (4555DC): columns +0xB8, rows +0xBC, items +0xC0 (0x18 each, the first field the item), chosen +0x168 */
            u8* win = part - 0x30;
            u32 cols = At<u32>(win, 0xB8), rows = At<u32>(win, 0xBC), cx = At<u32>(win, 0x168), cy = At<u32>(win, 0x16C);
            if (cx >= cols || cy >= rows || cols > 64 || rows > 16 || At<u8*>(win, 0xC0) == nullptr)
                continue;
            u8* item = At<u8*>(At<u8*>(win, 0xC0) + (cx + cols * cy) * 0x18, 0);
            if (item == nullptr)
                continue;
            u8* pane = At<u8*>(item + 0x30, 0x70);
            if (pane == nullptr && At<u8*>(item + 0x30, 0x10) != nullptr)
                pane = At<u8*>(At<u8*>(item + 0x30, 0x10), 0x18);   /* (8AE154's order) */
            if (pane == nullptr)
                continue;
            f32 px, py, ps;
            PaneWorld(pane, px, py, ps);
            At<f32>(frame, 0x7C) = px;
            At<f32>(frame, 0x8C) = py;
        }
    }

    void AfterPlaceCursors(u8* grid) {
        if (!On() || !s_BReady || !s_Shown || grid == nullptr)
            return;
        for (s32 k = 0; k < 4; k++)
            if (u8* page = PageById(Manager(), 40 + k); page != nullptr && At<u8*>(page, 0x1B0) == grid) {
                PlaceLists();
                return;
            }
    }

    static u32 s_ListInput[4][2] = {};
    void BeforeSceneUpdate() {
        for (s32 k = 0; k < 4 && s_BReady; k++)
            if (u8* p = s_ListOpen[k] ? s_BPages[1 + k] : nullptr) {
                s_ListInput[k][0] = At<u32>(p, 0x18C);
                s_ListInput[k][1] = At<u32>(p, 0x190);
                At<u32>(p, 0x18C) &= ~3u;
                At<u32>(p, 0x190) = 0;
            }
    }
    static void AfterSceneUpdate() {
        for (s32 k = 0; k < 4 && s_BReady; k++)
            if (u8* p = s_ListOpen[k] ? s_BPages[1 + k] : nullptr) {
                At<u32>(p, 0x18C) = s_ListInput[k][0];
                At<u32>(p, 0x190) = s_ListInput[k][1];
            }
    }

    static void LeaveActiveList() {
        u8* mgr = Manager();
        if (mgr == nullptr || !s_Active)
            return;
        s_Active = false;
        s32 n = 0;
        auto leave = [&](u32 id, u8* page) {
            if (id == 0 || page == nullptr || PageById(mgr, id) != page || At<u8>(page, 0x158) == 0)
                return;
            s32 key = static_cast<s32>(id);
            for (s32 guard = 0; guard < 4 && (guard == 0 || OnActiveList(page)); guard++)   /* every entry of it */
                Fn<void (*)(u8*, s32*)>(game::UiDeactivate)(mgr, &key);
            n++;
        };
        leave(s_CopyId, s_Copy);
        if (s_BReady)
            for (s32 k : { KCursor, KPCursor })
                leave(s_BSpare[k], s_BPages[k]);
        for (s32 k = 0; k < 4; k++) {
            if (s_BReady && s_ListOpen[k])
                leave(s_BSpare[1 + k], s_BPages[1 + k]);
            s_ListOpen[k] = false;
        }
        LOG("dual8: select screen gone: %d copies off the active list", n);
    }

    /* A race is loading: instance B's table entries are dropped so their ids are free (hud58's extra RaceView pages need them); the pages are kept. */
    void ForgetPages() {
        u8* mgr = Manager();
        if (mgr == nullptr)
            return;
        if (s_BReady && s_Copy != nullptr) {
            s_Kept.scene = s_Scene;
            s_Kept.orig = s_Orig;
            for (s32 k = 0; k < BCount; k++) {
                s_Kept.page[k] = s_BPages[k];
                s_Kept.vtable[k] = s_BPages[k] != nullptr ? At<uintptr_t>(s_BPages[k], 0) : 0;
            }
        }
        LeaveActiveList();   /* by id: before the ids go */
        u8** pages = At<u8**>(mgr, 0x30);
        s32 n = 0;
        for (s32 k = 1; k < BCount; k++)
            if (s_BSpare[k] != 0 && PageById(mgr, s_BSpare[k]) == s_BPages[k] && s_BPages[k] != nullptr) {
                pages[s_BSpare[k]] = nullptr;
                if (u8* d = DrawTable(mgr, s_BSpare[k])) *d = 0xFF;
                n++;
            }
        if (s_CopyId != 0 && PageById(mgr, s_CopyId) != nullptr && (PageById(mgr, s_CopyId) == s_Copy || PageById(mgr, s_CopyId) == s_Orig)) {
            pages[s_CopyId] = nullptr;
            if (u8* d = DrawTable(mgr, s_CopyId)) *d = 0xFF;
            n++;
        }
        if (n > 0)
            LOG("dual8: race loading: %d page ids of the select screen copies freed", n);
        s_BReady = false;
        s_Copy = nullptr;
        s_CopyId = 0;
        s_Shown = false;
        for (s32 k = 0; k < BCount; k++) { s_BPages[k] = nullptr; s_BSpare[k] = 0; }
    }

    void OnSceneClose(u8* scene) {
        if (scene == nullptr || scene != s_Scene)
            return;
        s_Kept = {};   /* they go with the scene's heap */
        u8* mgr = Manager();
        if (mgr == nullptr)
            return;
        auto close = Fn<void (*)(u8*, s32)>(game::UiClosePage);
        s32 n = 0;
        if (s_BReady)
            for (s32 k = 1; k < BCount; k++)
                if (s_BSpare[k] != 0 && PageById(mgr, s_BSpare[k]) == s_BPages[k]) {
                    close(mgr, static_cast<s32>(s_BSpare[k]));
                    n++;
                }
        u32 cid = s_CopyId;
        u8* cp = s_Orig != nullptr && PageById(mgr, PanelsPage) == s_Copy ? s_Orig : s_Copy;   /* after a swap the copy may sit in slot 22 */
        if (cid != 0 && PageById(mgr, cid) == cp) {
            close(mgr, static_cast<s32>(cid));
            n++;
        }
        LOG("dual8: menu scene closing: %d extra pages closed", n);
        s_BReady = false;
        s_Copy = nullptr;
        s_CopyId = 0;
        s_Shown = false;
    }
    s32 Phase() { return s_Phase; }

    /* B's players all decided: character flow slot state 7 (phase 0), parts flow slot state 3 (phase 1) */
    static bool BDone() {
        if (!s_BReady)
            return true;
        s32 need = config::g_RequestedPlayers - 4;
        for (s32 k = 0; k < need && k < 4; k++) {
            if (s_Phase == 0 && At<s32>(s_BPages[KChara], 0x904 + 8 * k) != 7)
                return false;
            if (s_Phase == 1 && At<s32>(s_BPages[KParts], 0x460 + 8 * k) != 3)
                return false;
        }
        return true;
    }

    /*
     * The select flows' "everyone decided" transition (character 4BA77C / parts 4C2820: Page::transition(flow, flow + 0x1D0)). B's are blocked; A's wait until B's players
     * decided too (they are retried every frame while A's slots stay decided).
     */
    void EnterB();
    void ExitB();

    /* Players 1-4 left the kart-parts screen with B (the game goes back to the character screen for everyone): players 5-8 go back too, un-confirmed. */
    static void BackToCharaB() {
        u8* bf = s_BPages[KChara];
        u8* grid = At<u8*>(bf, 0x1B0);
        for (s32 k = 0; k < 4; k++) {
            if (At<s32>(bf, 0x904 + 8 * k) == 7) {
                Fn<void (*)(u8*, u32)>(game::CellUndecide)(bf, k);
                At<s32>(bf, 0x904 + 8 * k) = 3;
                At<u32>(bf, 0x1A8) |= 1u << k;
            }
            if (grid != nullptr && (At<u32>(grid, 0x28 + 0x20 * k) | 1) == 7)
                At<u32>(grid, 0x28 + 0x20 * k) = 4;
        }
        u8* bp = s_BPages[KParts];
        At<u8>(bp, 0x158) = 0;
        Fn<void (*)(u8*, s32)>(game::PageHide)(bp, -4);
        Fn<void (*)(u8*, s32)>(game::PageHide)(s_BPages[KPCursor], -4);
        /* players 5-8 who were ready: their "Ready!" plates go (the game folds them only when their own player takes it back; seen: over the characters) */
        for (s32 i = s_NNewStrips; i < s_NNewShown; i++) {
            u8* p = s_NewShown[i].pane;
            p[game::PaneFlags] = static_cast<u8>((p[game::PaneFlags] & ~1) | s_NewShown[i].visible | game::PaneMtxDirty);
            p[game::PaneAlpha] = s_NewShown[i].alpha;
            std::memcpy(p + game::PaneTranslate, s_NewShown[i].place, sizeof(s_NewShown[i].place));
        }
        for (s32 k = 0; k < 4; k++)
            if (s_Strips[1][k].slot != nullptr)
                HideWhileClosed(s_Strips[1][k].slot, s_SlotHidden[k], false);
        s_Phase = 0;
        s_PartsStarted = false;
        s_BackPending = false;
        /* the character screen's setup again for B (panels back in character mode, cursors placed), in B's context, then running with everyone un-confirmed */
        EnterB();
        /* +0x8C5, set for the cursors' places in UpdateB, also means "ask before leaving" to the setup: the back button got the question's state as its target,
         * and B opened a dialog without a text (console, semsem, beta 7) */
        u8 cursorInit = bf[0x8C5];
        bf[0x8C5] = 0;
        Fn<void (*)(u8*)>(game::SelSetup)(bf);
        bf[0x8C5] = cursorInit;
        At<s32>(bf, 0x120) = 4;
        for (s32 k = 0; k < 4; k++) {
            At<s32>(bf, 0x904 + 8 * k) = 3;
            At<u32>(bf, 0x1A8) |= 1u << k;
        }
        if (u8* g = At<u8*>(bf, 0x1B0))
            Fn<void (*)(u8*)>(game::GridActivateAll)(g);
        ExitB();
        LOG("dual8: back to the character screen: players 5-8 un-confirmed");
    }

    /*
     * Back from the rules to the kart parts: the game folded players 1-4's "Ready!" plates on the way out (4C3360) and sets their slots up again. Players 5-8 get
     * the same, or they stay ready, B takes nothing back, and the next way to the characters and in again starts from the old state (console: crash).
     */
    static void BackToPartsB() {
        u8* bp = s_BPages[KParts];
        for (u32 k = 0; k < 4 && k < At<u32>(bp, 0x450); k++)
            if (u8* plate = At<u8**>(bp, 0x458)[k])
                Fn<void (*)(u8*)>(game::ReadyPlateFold)(plate);
        for (s32 k = 0; k < 4; k++)
            if (s_Strips[1][k].slot != nullptr)
                HideWhileClosed(s_Strips[1][k].slot, s_SlotHidden[k], true);   /* until players 1-4's windows open */
        At<u8>(bp, 0x158) = 0;
        s_Phase = 1;
        s_PartsStarted = false;
        s_BackPending = false;
        LOG("dual8: back to the kart parts: players 5-8 choose again");
    }

    bool HoldTransition(u8* self, u8* target, uintptr_t caller) {
        if (!s_BReady || !config::Get().dual8)
            return false;
        for (s32 k = 0; k < BCount; k++)
            if (self == s_BPages[k] && !s_InB && (k == KChara || k == KParts) && s_ASaved[k] != nullptr) {
                /* a part of B's panels page (in the scene's active list, so it gets players 1-4's input: the back button) moved B's flow: that was meant for A's */
                LOG("dual8: players 1-4's transition on B's page %u (target +%lx, from main+%lx) sent to A's", BIds[k], static_cast<unsigned long>(target - self),
                    static_cast<unsigned long>(caller));
                ptrdiff_t to = target - self;
                if (k == KChara && to == 0x398 && s_ASaved[k][0x8C4] == 0 && s_ASaved[k][0x8C5] == 0)
                    to = 0x220;   /* the question before leaving, which players 1-4's screen hasn't set up: straight back */
                Fn<u64 (*)(u8*, u8*)>(game::PageTransition)(s_ASaved[k], s_ASaved[k] + to);
                return true;
            }
        if (s_InB && IsBList(self))
            return false;   /* a colour list closes itself */
        /* The copies' back buttons look their flow up when the screen comes: the first time they find the copy's, the next time players 1-4's. Its "leave" then looks page 46
         * up, which is the copy's while players 5-8 are worked on: player 5's B with nothing picked left the copy in state 6 (on its way out) for good, no cursor moved any more. */
        if (s_InB && (self == s_ASaved[KChara] || self == s_ASaved[KParts])) {
            LOG("dual8: players 5-8's transition on players 1-4's page (target +%lx, from main+%lx) blocked", static_cast<unsigned long>(target - self), static_cast<unsigned long>(caller));
            return true;
        }
        if (s_InB && self == s_BPages[KChara])
            for (s32 k = 0; k < 4; k++)
                if (target - self == 0x660 + 0x28 * k && s_BPages[1 + k] != nullptr && At<s32>(s_BPages[1 + k], 0x2A0) != 1) {   /* 1 = the user's Miis: kept to one */
                    LOG("dual8: player %d's colour list opens (kind %d)", 5 + k, At<s32>(s_BPages[1 + k], 0x2A0));
                    s_ListOpen[k] = true;
                    return false;
                }
        if (s_InB && self == s_BPages[KChara] && target - self == 0x248)
            s_NotOwned = true;   /* a character of a DLC this console doesn't have: the game would open the shop */
        for (s32 k = 0; k < BCount; k++)
            if (self == s_BPages[k]) {   /* B's pages never move the menu (back, decide-all, dialogs): A's flow does */
                static u32 n = 0;
                if (config::Get().verbose && n++ % 300 == 0)
                    LOG("dual8: transition of B's page %u blocked (target +%lx, from main+%lx)", BIds[k], static_cast<unsigned long>(target - self), static_cast<unsigned long>(caller));
                return true;
            }
        if (self == s_ASaved[KParts] && s_Phase == 1 && target - self == 0x1F8) {
            /* the windows close first (0.6 s): players 5-8's stay for it, without input (UpdateB) */
            s_BackPending = true;
            At<u8>(s_BPages[KParts], 0x158) = 0;
        }
        if (target - self != 0x1D0)
            return false;
        bool chara = caller >= 0x4BA77C && caller < 0x4BAB14;
        bool aChara = chara && self == s_ASaved[KChara];
        bool aParts = self == s_ASaved[KParts] && s_Phase == 1;
        if (!aChara && !aParts)
            return false;
        if (!BDone()) {
            static u32 n = 0;
            if (n++ % 120 == 0) LOG("dual8: players 1-4 done (%s), waiting for players 5-%d", aParts ? "parts" : "character", config::g_RequestedPlayers);
            return true;
        }
        if (aChara) {
            LOG("dual8: all players decided: on to the kart parts");
            /* a Mii: the cell's own path stores it for players 1-4 only; players 5-8's Player fields still had the character hovered before */
            for (s32 k = 0; k < 4 && k < config::g_RequestedPlayers - 4; k++) {
                u32 chara = At<u32>(s_BPicks, 4 * k);
                if ((chara == 0x1D || chara == 0x34) && At<u32>(s_BPlayer[k], 0x10) != chara) {
                    LOG("dual8: player %d races as the user's Mii", 5 + k);
                    At<u32>(s_BPlayer[k], 0x10) = chara;
                }
            }
            s_Phase = 1;
            s_PartsStarted = false;
        s_BackPending = false;
        } else {
            LOG("dual8: all players' karts decided: on to the rules / course");
            s_Phase = 2;
            /* players 5-8's picks: B's copy of the local Player objects' pick fields (+0x20C: flag, body +4, tire +8, glider +0xC, character +0x10, colour +0x14) */
            for (s32 k = 0; k < 4 && k < config::g_RequestedPlayers - 4; k++)
                sel::SetExtraPick(k, At<u32>(s_BPlayer[k], 4), At<u32>(s_BPlayer[k], 8), At<u32>(s_BPlayer[k], 0xC), At<u32>(s_BPlayer[k], 0x10), s_BPlayer[k][0x14]);
        }
        return false;
    }

    bool IsB(u8* flow) { return s_BReady && flow == s_BPages[KChara]; }

    void EnterB() {
        u8* mgr = Manager();
        if (!s_BReady || mgr == nullptr)
            return;
        if (s_InB) {
            s_Depth++;
            return;
        }
        s_InB = true;
        s_Depth = 1;
        u8** pages = At<u8**>(mgr, 0x30);
        for (s32 k = 0; k < BCount; k++) {
            s_ASaved[k] = pages[BIds[k]];
            pages[BIds[k]] = s_BPages[k];
        }
        if (u8* st = sel::Settings()) {
            std::memcpy(s_APicks, st + PicksOff, sizeof(s_APicks));
            std::memcpy(st + PicksOff, s_BPicks, sizeof(s_BPicks));
            std::memcpy(s_AColours, st + ColoursOff, sizeof(s_AColours));
            if (!s_HaveColours)
                std::memcpy(s_BColours, s_AColours, sizeof(s_BColours));
            s_HaveColours = true;
            std::memcpy(st + ColoursOff, s_BColours, sizeof(s_BColours));
        }
        sel::SetBContext(true);
        for (s32 k = 0; k < 4; k++)
            if (u8* pl = PlayerObj(k)) {
                std::memcpy(s_APlayer[k], pl + PlPick, PlPickSize);
                std::memcpy(pl + PlPick, s_BPlayer[k], PlPickSize);
                pause::AssistsIn(k, pl);   /* (its first word is smart steering) */
            }
        for (s32 k = 0; k < 4; k++)
            if (u8* ls = Fn<u8* (*)(u32)>(game::LocalSlotGet)(k)) {
                s_ASlotIn[k][0] = At<u32>(ls, 0x10);
                s_ASlotIn[k][1] = At<u32>(ls, 0x14);
                At<u32>(ls, 0x10) = s_BEdge[k];
                At<u32>(ls, 0x14) = s_BRep[k];
            }
        {
            static u32 calls = 0;
            calls++;
            if (config::Get().verbose && calls % 300 == 0) {
                u8* a = s_ASaved[KChara];
                u8* b = s_BPages[KChara];
                LOG("dual8: flags +8C0..8D0 A: %08x %02x %02x %02x %02x %08x | B: %08x %02x %02x %02x %02x %08x", At<u32>(a, 0x8C0), a[0x8C4], a[0x8C5], a[0x8C6], a[0x8C7],
                    At<u32>(a, 0x8C8), At<u32>(b, 0x8C0), b[0x8C4], b[0x8C5], b[0x8C6], b[0x8C7], At<u32>(b, 0x8C8));
                LOG("dual8: slot states +904 A: %d %d %d %d | B: %d %d %d %d", At<s32>(a, 0x904), At<s32>(a, 0x90C), At<s32>(a, 0x914), At<s32>(a, 0x91C),
                    At<s32>(b, 0x904), At<s32>(b, 0x90C), At<s32>(b, 0x914), At<s32>(b, 0x91C));
                LOG("dual8: A: +1a8 %08x +120 %d +124 %d | B: +1a8 %08x +120 %d +124 %d", At<u32>(a, 0x1A8), At<s32>(a, 0x120), At<s32>(a, 0x124), At<u32>(b, 0x1A8),
                    At<s32>(b, 0x120), At<s32>(b, 0x124));
            }
            if (config::Get().verbose && calls % 60 == 0) {
                u8* bg = At<u8*>(s_BPages[KChara], 0x1B0);
                u8* ag = At<u8*>(s_ASaved[KChara], 0x1B0);
                static u32 last[8] = {};
                u32 cur[8] = { At<u32>(bg, 0x30), At<u32>(bg, 0x50), At<u32>(bg, 0x70), At<u32>(bg, 0x90), At<u32>(ag, 0x30), At<u32>(ag, 0x50), At<u32>(ag, 0x70), At<u32>(ag, 0x90) };
                if (std::memcmp(last, cur, sizeof(cur)) != 0) {
                    std::memcpy(last, cur, sizeof(cur));
                    LOG("dual8: cursor cells B: %u %u %u %u | A: %u %u %u %u (B slot states %u %u %u %u)", cur[0], cur[1], cur[2], cur[3], cur[4], cur[5], cur[6], cur[7],
                        At<u32>(bg, 0x28), At<u32>(bg, 0x48), At<u32>(bg, 0x68), At<u32>(bg, 0x88));
                }
            }
            if (config::Get().verbose && (calls <= 5 || calls % 300 == 0))
                LOG("dual8: B calc #%u: A flow state %d, B flow state %d", calls, At<s32>(s_ASaved[KChara], 0x120), At<s32>(s_BPages[KChara], 0x120));
        }
        /* B has no parent flow (the menu's flow object sends A's page 46 to state 4 through its links, Page::transition on B crashes: a link looks up a
         * page that B doesn't have): once A runs, put B's state to 4 itself. */
        if (!s_BStarted && s_ASaved[KChara] != nullptr && At<s32>(s_ASaved[KChara], 0x120) >= 4 && At<s32>(s_BPages[KChara], 0x120) == 1) {
            s_BStarted = true;
            u8* b = s_BPages[KChara];
            if (s_NNewShown == 0) {
                s_NewCut = s_StripPage[1] == RootPane(s_BPages[0]) ? s_StripCut[1] : 1.0f;
                for (const char* part : { "L_KartSlot", "L_KartPartsOKWin" }) {
                    s_NNewStrips = s_NNewShown;   /* the second time: the strips are in */
                    for (s32 k = 0; k < 4; k++) {
                        char name[24];
                        std::snprintf(name, sizeof(name), "%s_%02d", part, k);
                        s32 nth = 0;
                        SaveShown(FindDeep(RootPane(s_BPages[0]), name, nth), 0);
                    }
                }
                LOG("dual8: %d panes in players 5-8's kart windows%s", s_NNewShown, s_NNewShown == MaxWindowPanes ? " (more than fit)" : "");
            }
            Fn<void (*)(u8*)>(game::SelSetup)(b);   /* the screen setup A ran when it was shown: grid navigator, cursor placement, picks */
            LOG("dual8: B's setup ran (state %d)", At<s32>(b, 0x120));
            At<s32>(b, 0x120) = 4;
            At<s32>(s_BPages[KCursor], 0x120) = 4;   /* the cursor page: A's is in state 4 (running) */
            for (s32 k = 0; k < 4; k++)
                At<s32>(b, 0x904 + 8 * k) = 2;   /* joining: B's own calc finishes the join (SlotReady is answered true in B's context) */
            for (s32 k = 1; k < BCount; k++)
                At<u8>(s_BPages[k], 0x158) = 1;   /* the 'running' flag the scene's tick checks (A's pages get it from the link entering the state) */
            LOG("dual8: B's flow state set to 4, slot states to 2, pages ticking");
            LOG("dual8: direct SlotReady(0) in B's context -> %d", (int)Fn<bool (*)(u32)>(game::SlotReady)(0));
        }
    }



    /*
     * dual8: B's cursors are moved here from pads 5-8 (the game's own input devices only feed pads 1-4): one step per press, repeating while held,
     * through the grid's own cursor function with the game's direction bits (Up 0x20, Down 0x40, Left 0x80, Right 0x100; checked on A's calls).
     */
    static void DriveB() {
        u8* b = s_BPages[KChara];
        u8* grid = At<u8*>(b, 0x1B0);
        if (grid == nullptr || At<s32>(b, 0x120) != 4)
            return;
        static s32 held[4] = {};
        if (config::Get().selprobe) {   /* probe: pad 1's npad buttons next to local slot 0's UI input words */
            u8* ls = Fn<u8* (*)(u32)>(game::LocalSlotGet)(0);
            u32 style = 0;
            npad::StateRaw st;
            npad::Read(0, style, st);
            static u64 lastB = 0;
            static u32 last10 = 0, last14 = 0;
            if (ls != nullptr && (st.buttons != lastB || At<u32>(ls, 0x10) != last10 || At<u32>(ls, 0x14) != last14)) {
                lastB = st.buttons; last10 = At<u32>(ls, 0x10); last14 = At<u32>(ls, 0x14);
                LOG("slotin: npad %llx | ls+10 %08x +14 %08x +18 %08x +1c %08x", (unsigned long long)st.buttons, last10, last14, At<u32>(ls, 0x18), At<u32>(ls, 0x1C));
            }
        }
        {
            static u32 frames = 0;
            if (++frames == 240) {
                u8* bc = Fn<u8* (*)()>(game::CursorPage)();
                sel::SetBContext(false);
                u8* ac = nullptr;
                {
                    /* A's: the table entry 14 is A's while B is not entered */
                    u8** pages = At<u8**>(Manager(), 0x30);
                    u8* saved = pages[13];
                    pages[13] = s_ASaved[5];
                    ac = Fn<u8* (*)()>(game::CursorPage)();
                    pages[13] = saved;
                }
                sel::SetBContext(true);
                LOG("dual8: cursor page B %p A %p", bc, ac);
                if (ac) {
                    std::function<void(u8*, s32)> walk = [&](u8* p, s32 d) {
                        if (p == nullptr || d > 6) return;
                        LOG("cur %*s%s vt+%lx flags %02x e0: %08x %08x %08x %08x | f0: %08x %08x %08x %08x", d * 2, "", PaneName(p), *reinterpret_cast<uintptr_t*>(p) - Base(), p[game::PaneFlags],
                            At<u32>(p, 0xE0), At<u32>(p, 0xE4), At<u32>(p, 0xE8), At<u32>(p, 0xEC), At<u32>(p, 0xF0), At<u32>(p, 0xF4), At<u32>(p, 0xF8), At<u32>(p, 0xFC));
                        u8* head = p + 0x20; u8* node = At<u8*>(head, 0); s32 g = 0;
                        while (node != nullptr && node != head && g++ < 40) { walk(node - 0x08, d + 1); node = At<u8*>(node, 0); }
                    };
                    for (s32 k = 0; k < 2; k++) {
                        u8* o = At<u8*>(ac, 0x1D0 + 8 * k);
                        u8* lay = At<u8*>(o + 0x30, 0x10);
                        LOG("cur slot %d (A):", k);
                        walk(lay ? At<u8*>(lay, 0x18) : nullptr, 0);
                    }
                }
                for (const char* nm : { "W_NameBG_00", "W_NameBG_02", "W_NameBG_04" }) {
                    s32 nth = 0;
                    u8* p = FindDeep(RootPane(s_Orig), nm, nth);
                    if (p == nullptr) continue;
                    LOG("dual8: pane %s %p vtable main+%lx", nm, p, *reinterpret_cast<uintptr_t*>(p) - Base());
                    for (s32 w = 0; w < 0x110; w += 0x10)
                        LOG("dual8:  pane+%03x %08x %08x %08x %08x", w, At<u32>(p, w), At<u32>(p, w + 4), At<u32>(p, w + 8), At<u32>(p, w + 12));
                }
                {
                    u8* ag = At<u8*>(s_ASaved[KChara], 0x1B0);
                    for (u32 ci : { 0u, 10u }) {
                        u8* acell = At<u8**>(ag, 0x18)[ci];
                        u8* bcell = At<u8**>(grid, 0x18)[ci];
                        u8* ap = At<u8*>(acell, 0x70);
                        u8* bp = At<u8*>(bcell, 0x70);
                        auto f = [](u8* p, s32 o) { return p ? (s32)(At<f32>(p, o) * 100) : -99999; };
                        LOG("dual8: cell %u cursor pane A %p mtx x %d y %d s %d | B %p x %d y %d s %d", ci, ap, f(ap, 0x7C), f(ap, 0x8C), f(ap, 0x70), bp, f(bp, 0x7C), f(bp, 0x8C), f(bp, 0x70));
                    }
                }
                for (s32 k = 0; k < 4 && bc && ac; k++)
                    LOG("dual8: cursor obj %d: A %p B %p", k, At<u8*>(ac, 0x1D0 + 8 * k), At<u8*>(bc, 0x1D0 + 8 * k));
                if (bc && ac) {
                    u8* ao = At<u8*>(ac, 0x1D0);
                    u8* bo = At<u8*>(bc, 0x1D0);
                    for (s32 w = 0; w < 0xD0; w += 0x10)
                        LOG("dual8: cursorobj+%02x A %08x %08x %08x %08x | B %08x %08x %08x %08x", w, At<u32>(ao, w), At<u32>(ao, w + 4), At<u32>(ao, w + 8), At<u32>(ao, w + 12),
                            At<u32>(bo, w), At<u32>(bo, w + 4), At<u32>(bo, w + 8), At<u32>(bo, w + 12));
                    LOG("dual8: cursor pages: A +158 %02x +120 %d | B +158 %02x +120 %d", At<u8>(ac, 0x158), At<s32>(ac, 0x120), At<u8>(bc, 0x158), At<s32>(bc, 0x120));
                }
            }
        }
        {
            static bool once = false;
            if (!once) {
                once = true;
                u8* ag = At<u8*>(s_ASaved[KChara], 0x1B0);
                for (u32 ci : { 0u, 1u, 9u, 38u }) {
                    u8* ac = At<u8**>(ag, 0x18)[ci];
                    u8* bc = At<u8**>(grid, 0x18)[ci];
                    LOG("dual8: cell %u A %p: +78 %02x +58 %08x +20 %p | B %p: +78 %02x +58 %08x +20 %p", ci, ac, ac[0x78], At<u32>(ac, 0x58), At<u8*>(ac, 0x20), bc, bc[0x78],
                        At<u32>(bc, 0x58), At<u8*>(bc, 0x20));
                }
                LOG("dual8: grid nav A %p B %p (grid+0x20)", At<u8*>(ag, 0x20), At<u8*>(grid, 0x20));
                for (s32 w = 0; w < 0x60; w += 0x10) {
                    u8* an = At<u8*>(ag, 0x20);
                    u8* bn = At<u8*>(grid, 0x20);
                    LOG("dual8: nav+%02x A %08x %08x %08x %08x | B %08x %08x %08x %08x", w, At<u32>(an, w), At<u32>(an, w + 4), At<u32>(an, w + 8), At<u32>(an, w + 12),
                        At<u32>(bn, w), At<u32>(bn, w + 4), At<u32>(bn, w + 8), At<u32>(bn, w + 12));
                }
                for (u32 dir : { 0x100u, 0x40u }) {
                    for (u32 ci : { 0u, 1u, 8u }) {
                        auto navCall = [&](u8* g) {
                            u8* nav = At<u8*>(g, 0x20);
                            if (nav == nullptr) return 0xFFFFFFFEu;
                            auto fn = *reinterpret_cast<u32 (**)(u8*, u32, u32)>(*reinterpret_cast<uintptr_t*>(nav));
                            return fn(nav, ci, dir);
                        };
                        LOG("dual8: nav(cell %u, dir %x): A -> %d, B -> %d", ci, dir, (s32)navCall(ag), (s32)navCall(grid));
                    }
                }
            }
        }
        for (s32 k = 0; k < 4; k++)
            Fn<void (*)(u8*, u32)>(game::GridMoveDone)(grid, k);   /* a move's end: slot state 5 -> 4 (6 -> 7) */
        for (s32 k = 0; k < 4; k++) {
            u32 style = 0;
            npad::StateRaw st;
            if (!npad::Read(4 + k, style, st))
                continue;
            u64 now = st.buttons;
            u32 dir = 0;
            if (now & npad::Up) dir = 0x20;
            else if (now & npad::Down) dir = 0x40;
            else if (now & npad::Left) dir = 0x80;
            else if (now & npad::Right) dir = 0x100;
            if (st.ly > 0x4000 && dir == 0) dir = 0x20;
            else if (st.ly < -0x4000 && dir == 0) dir = 0x40;
            else if (st.lx < -0x4000 && dir == 0) dir = 0x80;
            else if (st.lx > 0x4000 && dir == 0) dir = 0x100;
            if (config::Get().selprobe && (k & 1) && (dir == 0x80 || dir == 0x100))
                dir ^= 0x180;   /* probe: pads 6 / 8 mirrored left-right so the shared emulator keys spread the cursors */
            held[k] = dir != 0 ? held[k] + 1 : 0;
            bool fire = dir != 0 && (held[k] == 1 || (held[k] > 18 && held[k] % 6 == 0));
            if (!fire)
                continue;
            u32 cell = At<u32>(grid, k * 0x20 + 0x30);
            /* the grid's own move: the navigator gives the neighbour in that direction, the cursor function then places the slot there */
            u8* nav = At<u8*>(grid, 0x20);
            u32 target = 0xFFFFFFFF;
            if (nav != nullptr) {
                auto fn = *reinterpret_cast<u32 (**)(u8*, u32, u32)>(*reinterpret_cast<uintptr_t*>(nav));
                target = fn(nav, cell, dir);
            }
            bool moved = false;
            if (target != 0xFFFFFFFF && target < At<u32>(grid, 0x10))
                moved = Fn<bool (*)(u8*, s32, u32, u32, u32, u32)>(game::GridCursorOn)(grid, k, target, dir, 1, 0);
            LOG("dual8: pad %d dir %x: cell %u -> %u (target %d, moved %d)", 5 + k, dir, cell, At<u32>(grid, k * 0x20 + 0x30), (s32)target, (int)moved);
        }
    }


    /* Pads 5-8 in the game's UI input bits (LocalSlot +0x10 / +0x14, measured with pad 1): A 0x1, B 0x4, Plus 0x8, Minus 0x10, Up 0x20, Down 0x40, Left 0x80, Right 0x100,
     * Y 0x400, L 0x800, R 0x1000. The left stick counts as the d-pad. Held buttons repeat after 20 frames, every 5. */
    static u32 s_BSerial[4] = {};
    u32 PressSerial(s32 k) { return s_BSerial[k & 3]; }

    static void ReadBInput() {
        static u32 prev[4] = {}, last[4] = {};
        static s32 held[4] = {};
        for (s32 k = 0; k < 4; k++) {
            u32 style = 0;
            npad::StateRaw st;
            u32 now = 0;
            if (k < config::g_RequestedPlayers - 4 && npad::Read(4 + k, style, st)) {   /* a controller too many doesn't work an empty place ("Ready!" on it) */
                u64 b = st.buttons;
                if (b & npad::A) now |= 0x1;
                if (b & npad::B) now |= 0x4;
                if (b & npad::Plus) now |= 0x8;
                if (b & npad::Minus) now |= 0x10;
                if ((b & npad::Up) || st.ly > 0x4000) now |= 0x20;
                if ((b & npad::Down) || st.ly < -0x4000) now |= 0x40;
                if ((b & npad::Left) || st.lx < -0x4000) now |= 0x80;
                if ((b & npad::Right) || st.lx > 0x4000) now |= 0x100;
                if (b & npad::Y) now |= 0x400;   /* motion steering, in the parts screen's window */
                if (b & npad::L) now |= 0x800;
                if (b & npad::R) now |= 0x1000;
            }
            /* let go only when it is up in two reads: one bad read of a held button would make a second press of it */
            u32 raw = now;
            now |= prev[k] & last[k];
            last[k] = raw;
            u32 edge = now & ~prev[k];
            if (edge != 0)
                s_BSerial[k]++;
            held[k] = (now != 0 && now == prev[k]) ? held[k] + 1 : 0;
            u32 rep = edge;
            if (held[k] > 20 && held[k] % 5 == 0)
                rep |= now & 0x1E0;   /* directions repeat */
            prev[k] = now;
            s_BEdge[k] = edge;
            s_BRep[k] = rep;
        }
    }


    /*
     * Players 6-8's A on the character grid: the cell's trigger only reaches the game's decide (435BA0) for slot 0 in instance B (cause not found),
     * so B's slots 1-3 get the same call the game makes for slot 0: Cell::decide(cell - 0x30, event{ trigger = cell + 0xA8, slot, input A }).
     * Runs in B's context after B's flow ticked.
     */
    /* A player 5-8 pressed A on a character whose DLC isn't there: the pick is taken back (players 1-4 get the shop from the game). */
    static void RefuseB(u8* flow) {
        if (!s_NotOwned)
            return;
        s_NotOwned = false;
        s32 k = At<s32>(flow, 0x9CC);
        At<u16>(flow, 0x9C9) = 0;
        if (k < 0 || k > 3)
            return;
        LOG("dual8: player %d picked a character of a DLC that isn't there: taken back", 5 + k);
        Fn<void (*)(u8*, u32)>(game::CellUndecide)(flow, k);
        At<s32>(flow, 0x904 + 8 * k) = 3;
        At<u32>(flow, 0x1A8) |= 1u << k;
        if (u8* grid = At<u8*>(flow, 0x1B0))
            At<u32>(grid, 0x28 + 0x20 * k) = 4;
    }

    static void DecideB(u8* flow) {
        u8* grid = At<u8*>(flow, 0x1B0);
        if (grid == nullptr)
            return;
        for (s32 k = 1; k < 4 && k < config::g_RequestedPlayers - 4; k++) {
            if (!(s_BEdge[k] & 0x1) || At<u32>(grid, 0x28 + 0x20 * k) != 4 || At<s32>(flow, 0x904 + 8 * k) != 3)
                continue;
            u32 cell = At<u32>(grid, 0x30 + 0x20 * k);
            if (cell >= At<u32>(grid, 0x10))
                continue;
            u8* cellObj = At<u8**>(grid, 0x18)[cell];
            if (cellObj == nullptr)
                continue;
            alignas(8) u8 ev[0x40] = {};
            At<u64>(ev, 0x08) = 0x00000010FFFFFFFFull;
            At<u8*>(ev, 0x10) = cellObj + 0xA8;
            At<u64>(ev, 0x18) = 0x00000010FFFFFFFFull;
            At<s32>(ev, 0x2C) = k;
            At<u32>(ev, 0x30) = 0x1;
            Fn<void (*)(u8*, u8*)>(game::CellDecide)(cellObj - 0x30, ev);
            LOG("dual8: player %d decided on cell %u", 5 + k, cell);
        }
    }


    /* A's parts flow state on B: number, handler, the words that go with it */
    static void CopyPartsState(u8* a, u8* b) {
        At<s32>(b, 0x120) = At<s32>(a, 0x120);
        u8* ao = At<u8*>(a, 0x140);
        ptrdiff_t rel = ao - a;
        LOG("dual8: A's parts state handler obj A%+ld fn main+%lx adj %lx", static_cast<long>(rel), At<uintptr_t>(a, 0x148) - Base(), At<uintptr_t>(a, 0x150));
        if (rel >= 0 && rel < 0x500) {
            At<u8*>(b, 0x140) = b + rel;
            At<uintptr_t>(b, 0x148) = At<uintptr_t>(a, 0x148);
            At<uintptr_t>(b, 0x150) = At<uintptr_t>(a, 0x150);
        }
        At<u32>(b, 0x128) = At<u32>(a, 0x128);
        At<u32>(b, 0x180) = At<u32>(a, 0x180);
        At<s32>(s_BPages[KPCursor], 0x120) = At<s32>(s_ASaved[KPCursor], 0x120);
    }

    /* The kart-parts screen for players 5-8: once A's parts flow runs, B's parts flow gets the same start (its setup, vtable +0x258, in B's context, A's state, running flag),
     * B's character cursors go away and B's parts cursor page is shown and activated. */
    static void StartPartsB() {
        u8* a = s_ASaved[KParts];
        u8* b = s_BPages[KParts];
        u8* mgr = Manager();
        if (a == nullptr || b == nullptr || mgr == nullptr)
            return;
        /* 3 = shown, sliding in; 4 = choosing (0.6 s later: players 5-8's windows came that much after the others); 8 the way out */
        if (At<s32>(a, 0x120) != 4 && !(At<s32>(a, 0x120) == 3 && At<u8>(a, 0x158) != 0))
            return;
        s_PartsStarted = true;
        auto setup = *reinterpret_cast<void (**)(u8*)>(*reinterpret_cast<uintptr_t*>(b) + 0x258);
        setup(b);
        At<s32>(b, 0x120) = At<s32>(a, 0x120);
        At<u8>(b, 0x158) = 1;
        At<u32>(b, 0x1A8) = At<u32>(a, 0x1A8);
        for (s32 k = 0; k < 4; k++) {
            At<s32>(b, 0x460 + 8 * k) = At<s32>(a, 0x460 + 8 * k);
            At<s32>(b, 0x464 + 8 * k) = 0;
        }
        Fn<void (*)(u8*, s32)>(game::PageShow)(b, 3);
        Fn<void (*)(u8*, s32)>(game::PageShow)(s_BPages[KPCursor], 3);
        /* the selected-part boxes (cm_L_KPSlotCursor x4 of the parts cursor page): players 1-4's are shown by the menu flow; players 5-8's here */
        for (s32 k = 0; k < 4 && k < config::g_RequestedPlayers - 4; k++)
            reinterpret_cast<void (*)(u8*, u32, u32)>(Base() + 0x49AE1C)(s_BPages[KPCursor], static_cast<u32>(k), 1);
        for (s32 k = 0; k < 4; k++) {   /* this picture is drawn before WideReels and PerFrame see it: whole windows in players 1-4's colours for 1/60 s */
            if (s_Strips[1][k].slot != nullptr)
                HideWhileClosed(s_Strips[1][k].slot, s_SlotHidden[k], true);
            u8* o = At<u8*>(s_BPages[KPCursor], 0x1D0 + 8 * k);
            u8* lay = o != nullptr ? At<u8*>(o + 0x30, 0x10) : nullptr;
            if (u8* box = lay != nullptr ? At<u8*>(lay, 0x18) : nullptr)
                HideWhileClosed(box, s_BoxHidden[k], true);
        }
        At<s32>(s_BPages[KPCursor], 0x120) = At<s32>(s_ASaved[KPCursor], 0x120);
        At<u8>(s_BPages[KPCursor], 0x158) = 1;
        s32 pk = static_cast<s32>(s_BSpare[KPCursor]);
        Fn<void (*)(u8*, s32*, u32)>(game::UiActivate)(mgr, &pk, 1);
        LOG("dual8: B's parts flow started (A state %d, B state %d, panels %p, chara flow %p)", At<s32>(a, 0x120), At<s32>(b, 0x120), At<u8*>(b, 0x3A8), At<u8*>(b, 0x3B8));
        /* the body / tire / glider reels: the setup fills them only when the screen is entered from the character screen; B's are filled here (in B's context, so the
         * Player objects hold players 5-8's characters) */
        /* the flow's current state handler (member function: object +0x140, function +0x148, adjust +0x150), installed for A by the transition into the screen: the same
         * handler on B (the object is a state record inside the flow: rebased), plus the per-state words that differ (+0x128, +0x180, per-slot +0x480) */
        CopyPartsState(a, b);
        Fn<void (*)(u8*, u32)>(game::PartsFillReels)(b, 0);
        /*
         * Each reel's item slots (reel +0x288 + i * 0x18: reel, picture pane, +0x10 the item shown, +0x14 "redraw") skip an item equal to the one they
         * show (473F50). B's reels are new, so every slot "shows" item 0 without a picture: item 0 (Standard Kart, Super Glider) was never drawn (blank
         * boxes in players 5-8's strips, emulator). Mark them all as showing nothing.
         */
        for (ptrdiff_t off : { 0x3D0, 0x3E0, 0x3F0 })
            for (u32 k = 0; k < At<u32>(b, off) && k < 4; k++)
                if (u8* r = At<u8**>(b, off + 8)[k])
                    for (s32 i = 0; i < At<s32>(r, 0x280) && i < 6; i++) {
                        At<u32>(r, 0x288 + i * 0x18 + 0x10) = ~0u;
                        r[0x288 + i * 0x18 + 0x14] = 1;
                    }
        /* the parts flow's own grid (body / tire / glider columns per slot): A's cursors are activated by the page activation (8BB4FC -> 8AFDD0) */
        if (u8* pg = At<u8*>(b, 0x1B0)) {
            u8* ag = At<u8*>(a, 0x1B0);
            for (s32 k = 0; k < 4 && ag != nullptr; k++)   /* back from the rules players 1-4 start on the glider, not on the body */
                if (At<u32>(ag, 0x30 + 0x20 * k) < At<u32>(pg, 0x10))
                    At<u32>(pg, 0x30 + 0x20 * k) = At<u32>(ag, 0x30 + 0x20 * k);
            Fn<void (*)(u8*)>(game::GridActivateAll)(pg);
            for (s32 k = 0; k < 4 && k < config::g_RequestedPlayers - 4; k++)   /* the name under the kart: of the column the cursor starts on */
                if (u32 cell = At<u32>(pg, 0x30 + 0x20 * k); cell % 3 != 0 && cell < At<u32>(pg, 0x10))
                    if (u8* part = At<u8**>(pg, 0x18)[cell])
                        Fn<void (*)(u8*, u32, u32)>(game::PartsNamePlate)(b, static_cast<u32>(k), At<u32>(part, 0x18));
            LOG("dual8: B's parts grid %p cells %u slot states %u %u %u %u cells %u %u %u %u | A's states %u %u %u %u cells %u %u %u %u", pg, At<u32>(pg, 0x10), At<u32>(pg, 0x28), At<u32>(pg, 0x48),
                At<u32>(pg, 0x68), At<u32>(pg, 0x88), At<u32>(pg, 0x30), At<u32>(pg, 0x50), At<u32>(pg, 0x70), At<u32>(pg, 0x90), ag ? At<u32>(ag, 0x28) : 99, ag ? At<u32>(ag, 0x48) : 99,
                ag ? At<u32>(ag, 0x68) : 99, ag ? At<u32>(ag, 0x88) : 99, ag ? At<u32>(ag, 0x30) : 99, ag ? At<u32>(ag, 0x50) : 99, ag ? At<u32>(ag, 0x70) : 99, ag ? At<u32>(ag, 0x90) : 99);
        }
        for (s32 k = 0; k < 4; k++)
            LOG("dual8: B reels slot %d: items %d %d %d (A %d %d %d), chara slot state %d, player char %u", k, At<s32>(At<u8**>(b, 0x3D8)[k], 0x318), At<s32>(At<u8**>(b, 0x3E8)[k], 0x318),
                At<s32>(At<u8**>(b, 0x3F8)[k], 0x318), At<s32>(At<u8**>(a, 0x3D8)[k], 0x318), At<s32>(At<u8**>(a, 0x3E8)[k], 0x318), At<s32>(At<u8**>(a, 0x3F8)[k], 0x318),
                At<s32>(At<u8*>(b, 0x3B8), 0x904 + 8 * k), PlayerObj(k) ? At<u32>(PlayerObj(k), 0x21C) : 99);
        for (s32 off : { 0x3D0, 0x3E0, 0x3F0 }) {
            u8* ar = At<u32>(a, off) ? At<u8**>(a, off + 8)[0] : nullptr;
            u8* br = At<u32>(b, off) ? At<u8**>(b, off + 8)[0] : nullptr;
            LOG("dual8: reels +%x: A n %u first %p vt+%lx +324 %d | B n %u first %p +324 %d", off, At<u32>(a, off), ar, ar ? *reinterpret_cast<uintptr_t*>(ar) - Base() : 0, ar ? At<s32>(ar, 0x324) : -9,
                At<u32>(b, off), br, br ? At<s32>(br, 0x324) : -9);
            if (ar && br)
                for (s32 w = 0x300; w < 0x340; w += 0x10)
                    LOG("dual8:   reel+%x A %08x %08x %08x %08x | B %08x %08x %08x %08x", w, At<u32>(ar, w), At<u32>(ar, w + 4), At<u32>(ar, w + 8), At<u32>(ar, w + 12), At<u32>(br, w), At<u32>(br, w + 4),
                        At<u32>(br, w + 8), At<u32>(br, w + 12));
        }
    }

    /*
     * The white glow behind a chosen character. The cells on the screen are players 1-4's; the game lights one when it is decided (cell vtable +0xF8) and puts it out
     * when none of the grid's four slots has it any more (+0x100). Players 5-8 choose on their own copy of the grid, which isn't drawn.
     */
    static void GlowB() {
        static u8* s_Grid = nullptr;
        static u64 s_Lit = 0, s_HadA = 0;
        u8* a = s_ASaved[KChara] != nullptr ? At<u8*>(s_ASaved[KChara], 0x1B0) : nullptr;
        u8* b = At<u8*>(s_BPages[KChara], 0x1B0);
        if (a == nullptr || b == nullptr)
            return;
        if (a != s_Grid) {
            s_Grid = a;
            s_Lit = s_HadA = 0;
        }
        /* a chosen cell takes no cursor (and makes no sound under one) for +0x162 ticks; nothing counts them down on the copy, so it stayed mute for good */
        for (u32 i = 0; i < At<u32>(b, 0x10); i++)
            if (u8* part = At<u8**>(b, 0x18)[i]; part != nullptr && At<u16>(part, 0x130) != 0 && At<u16>(part, 0x132) != 0)
                At<u16>(part, 0x130)--;
        auto chosen = [](u8* grid, s32 n) {
            u64 cells = 0;
            for (s32 k = 0; k < n && k < 4; k++)
                if (u32 cell = At<u32>(grid, 0x30 + 0x20 * k); (At<u32>(grid, 0x28 + 0x20 * k) | 1) == 7 && cell < 64)
                    cells |= 1ull << cell;
            return cells;
        };
        u64 byA = chosen(a, 4), byB = chosen(b, config::g_RequestedPlayers - 4);
        u64 light = byB & (~s_Lit | (s_HadA & ~byA));   /* new, or players 1-4 have just put it out */
        u64 out = s_Lit & ~byB & ~byA;
        for (u32 i = 0; i < At<u32>(a, 0x10) && i < 64 && (light | out) != 0; i++)
            if (u8* part = ((light | out) >> i & 1) != 0 ? At<u8**>(a, 0x18)[i] : nullptr) {
                u8* cell = part - 0x30;
                (*reinterpret_cast<void (**)(u8*)>(At<uintptr_t>(cell, 0) + ((light >> i & 1) != 0 ? 0xF8 : 0x100)))(cell);
            }
        static u32 tick = 0;
        if (config::Get().selprobe && (byA | byB) != 0 && ++tick % 60 == 0)
            for (u32 i = 0; i < At<u32>(a, 0x10) && i < 64; i++)
                if (((byA | byB) >> i & 1) != 0)
                    LOG("glow: cell %u chosen by A %d B %d; busy A %u of %u, B %u of %u", i, (s32)(byA >> i & 1), (s32)(byB >> i & 1), At<u16>(At<u8**>(a, 0x18)[i], 0x130),
                        At<u16>(At<u8**>(a, 0x18)[i], 0x132), At<u16>(At<u8**>(b, 0x18)[i], 0x130), At<u16>(At<u8**>(b, 0x18)[i], 0x132));
        s_Lit = byB;
        s_HadA = byA;
    }

    /* dual8: the scene updates the active pages from the top and stops after the first input-owning page, so B's pages (under A's flow) are not updated
     * after the first frames: do it here, once per scene update, in B's context. */
    void UpdateB(u8* scene) {
        if (!s_Shown)
            LeaveActiveList();
        if (!s_BReady || !s_Shown)
            return;
        AfterSceneUpdate();
        /* players 1-4's parts flow on its way back: 6, 7 the windows close, 8 closed */
        if (s_BackPending && (s_ASaved[KParts] == nullptr || (At<s32>(s_ASaved[KParts], 0x120) != 6 && At<s32>(s_ASaved[KParts], 0x120) != 7))) {
            if (s_Phase == 1)
                BackToCharaB();
            s_BackPending = false;
        }
        ReadBInput();
        EnterB();
        for (s32 k = 0; k < 4; k++)
            if (s_ListOpen[k] && !OnActiveList(s_BPages[1 + k])) {
                s_ListOpen[k] = false;
                LOG("dual8: player %d's colour list closed: character %u, colour %u, slot state %d", 5 + k, At<u32>(s_BPlayer[k], 0x10), s_BPlayer[k][0x14],
                    At<s32>(s_BPages[KChara], 0x904 + 8 * k));
            }
        /* the scene's per-slot focus page (scene+0xC68 + 8 * slot): the grid's cursor update (8B0238) only runs for its owner when it has the focus, so B's flow has it while B ticks */
        u8* focus[4] = {};
        if (scene != nullptr)
            for (s32 k = 0; k < 4; k++) {
                focus[k] = At<u8*>(scene, 0xC68 + 8 * k);
                At<u8*>(scene, 0xC68 + 8 * k) = s_BPages[KChara];
            }
        {
            /* once B's slots have all joined (state 3), ask its calc for the screen's cursor / picks initialisation (flag +0x8C5, like A's screen setup) */
            u8* b = s_BPages[KChara];
            static bool initDone = false;
            if (!s_BStarted)
                initDone = false, s_CursorsIn = 0;
            else if (initDone && s_CursorsIn < 1000)
                s_CursorsIn++;
            if (s_BStarted && !initDone && At<s32>(b, 0x904) == 3 && At<s32>(b, 0x90C) == 3 && At<s32>(b, 0x914) == 3 && At<s32>(b, 0x91C) == 3) {
                initDone = true;
                b[0x8C5] = 1;
                Fn<void (*)(u8*)>(game::GridActivateAll)(At<u8*>(b, 0x1B0));
                LOG("dual8: B's cursor init requested (+8C5), grid cursors activated");
            }
        }
        {
            static u32 n = 0;
            if (config::Get().verbose && ++n % 600 == 1) {
                for (s32 k = 0; k < BCount; k++) {
                    u8* p = s_BPages[k];
                    LOG("dual8: B page %u (%p): +158 %02x +18c %08x +190 %08x state %d", BIds[k], p, At<u8>(p, 0x158), At<u32>(p, 0x18C), At<u32>(p, 0x190), At<s32>(p, 0x120));
                }
                u8* a = s_ASaved[KChara];
                LOG("dual8: A flow: +158 %02x +18c %08x +190 %08x", At<u8>(a, 0x158), At<u32>(a, 0x18C), At<u32>(a, 0x190));
            }
        }
        if (config::Get().drivemanual)
            DriveB();
        if (s_Phase == 1 && !s_PartsStarted) {
            static s32 s_Seen = -1;   /* log: the states of players 1-4's parts flow on its way in */
            if (u8* flow = s_ASaved[KParts]; flow != nullptr && At<s32>(flow, 0x120) != s_Seen) {
                s_Seen = At<s32>(flow, 0x120);
                LOG("dual8: A's parts flow state %d (+158 %d, slots %d %d)", s_Seen, flow[0x158], At<s32>(flow, 0x460), At<s32>(flow, 0x468));
            }
            StartPartsB();
        } else if (s_Phase == 1 && s_ASaved[KParts] != nullptr && s_BPages[KParts] != nullptr && At<s32>(s_BPages[KParts], 0x120) == 3 && At<s32>(s_ASaved[KParts], 0x120) == 4) {
            LOG("dual8: players 5-8 can choose their parts, too");
            CopyPartsState(s_ASaved[KParts], s_BPages[KParts]);
        }
        for (s32 k = 0; k < BCount; k++) {   /* k = 0, B's panels page: below A's input-owning flow, the scene never ticks it (its cell parts' cooldowns) */
            u8* page = s_BPages[k];
            if (k == KCursor || k == KPCursor)
                continue;   /* the cursor pages are in the active list */
            if ((k == KChara && s_Phase != 0) || (k == KParts && (s_Phase != 1 || !s_PartsStarted)))
                continue;
            if (k == KParts && scene != nullptr)
                for (s32 s = 0; s < 4; s++)
                    At<u8*>(scene, 0xC68 + 8 * s) = page;
            if (k == KChara && scene != nullptr)   /* the CharaList copies took slots 1-3's focus: the flow (grid input) needs it */
                for (s32 s = 0; s < 4; s++)
                    At<u8*>(scene, 0xC68 + 8 * s) = s_ListOpen[s] ? s_BPages[1 + s] : page;
            if (k >= 1 && k <= 4) {
                if (!s_ListOpen[k - 1])
                    continue;
                if (scene != nullptr)
                    At<u8*>(scene, 0xC68 + 8 * (k - 1)) = page;
            }
            if (page != nullptr && At<u8>(page, 0x158) != 0)
                Fn<void (*)(u8*)>(game::PageTick)(page);
            if (k == KParts && page != nullptr)   /* the parts flow owns the reels: their per-frame update runs in the page calc, which the scene only gives active pages */
                Fn<void (*)(u8*, u32)>(game::PageCalc)(page, 0);
            if (k == KChara && page != nullptr)
            {
                DecideB(page);
                RefuseB(page);
            }
            if (k == KParts && page != nullptr && config::Get().selprobe) {
                static u32 cn = 0;
                cn++;
                if (cn == 380) {
                    u8* ac = s_ASaved[KCursor];
                    u8* bc = s_BPages[KCursor];
                    u8* ag = At<u8*>(s_ASaved[KParts], 0x1B0);
                    u8* bg = At<u8*>(page, 0x1B0);
                    for (s32 k = 0; k < 2; k++) {
                        u8* ao = At<u8*>(ac, 0x1D0 + 8 * k);
                        u8* bo = At<u8*>(bc, 0x1D0 + 8 * k);
                        LOG("pcur slot %d: A obj +c0 %d vis %d st %u cell %u | B obj +c0 %d vis %d st %u cell %u | A focus %p B flow %p", k, ao[0xC0], ao[0x30 + game::PaneFlags] , At<u32>(ag, 0x28 + 0x20 * k),
                            At<u32>(ag, 0x30 + 0x20 * k), bo[0xC0], bo[0x30 + game::PaneFlags], At<u32>(bg, 0x28 + 0x20 * k), At<u32>(bg, 0x30 + 0x20 * k), At<u8*>(Manager(), 0xC68 + 8 * k), page);
                    }
                    LOG("pcur pages: A state %d +158 %d draw %02x | B state %d +158 %d draw %02x", At<s32>(ac, 0x120), ac[0x158], *DrawTable(Manager(), 13), At<s32>(bc, 0x120), bc[0x158],
                        *DrawTable(Manager(), s_BSpare[KCursor]));
                }
                static u32 rn = 0;
                if (++rn % 120 == 60 && rn < 800) {
                    for (s32 which = 0; which < 2; which++) {
                        s32 nth = 0;
                        u8* slot = FindDeep(RootPane(which ? s_Copy : s_Orig), "L_KartSlot_00", nth);
                        s32 n2 = 0;
                        u8* body = slot ? FindDeep(slot, "L_Body_00", n2) : nullptr;
                        s32 n3 = 0;
                        u8* cur = body ? FindDeep(body, "N_Cursor_00", n3) : nullptr;
                        u8* pc = which ? s_BPages[KPCursor] : s_ASaved[KPCursor];
                        for (s32 k = 0; k < 2; k++) {
                            u8* o = At<u8*>(pc, 0x1D0 + 8 * k);
                            u8* pane = o ? At<u8*>(o, 0x40) : nullptr;
                            LOG("boxprobe %s pc obj %d %p +a8 %d +b8 %p pane %p flags %02x t(%d,%d)", which ? "B" : "A", k, o, o ? o[0xA8] : -1, o ? At<u8*>(o, 0xB8) : nullptr, pane,
                                pane ? pane[game::PaneFlags] : 0, pane ? (s32)At<f32>(pane, game::PaneTranslate) : 0, pane ? (s32)At<f32>(pane, game::PaneTranslate + 4) : 0);
                        }
                        LOG("boxprobe %s frame %u: N_Cursor_00 %p flags %02x alpha %u scale %d.%02d", which ? "B" : "A", rn, cur, cur ? cur[game::PaneFlags] : 0, cur ? cur[0x5A] : 0,
                            cur ? (s32)At<f32>(cur, 0x48) : 0, cur ? (s32)(At<f32>(cur, 0x48) * 100) % 100 : 0);
                    }
                }
                static u32 dn = 0;
                if (dn == 399) {
                    u8* ac = s_ASaved[KPCursor];
                    u8* bc = s_BPages[KPCursor];
                    LOG("dual8: parts cursor A %p st %d +158 %d tgt %p %p %p %p | B %p st %d +158 %d tgt %p %p %p %p", ac, At<s32>(ac, 0x120), ac[0x158], At<u8*>(ac, 0x238), At<u8*>(ac, 0x240),
                        At<u8*>(ac, 0x248), At<u8*>(ac, 0x250), bc, At<s32>(bc, 0x120), bc[0x158], At<u8*>(bc, 0x238), At<u8*>(bc, 0x240), At<u8*>(bc, 0x248), At<u8*>(bc, 0x250));
                    for (s32 w = 0x1C0; w < 0x280; w += 0x10)
                        LOG("dual8:  pc+%03x A %08x %08x %08x %08x | B %08x %08x %08x %08x", w, At<u32>(ac, w), At<u32>(ac, w + 4), At<u32>(ac, w + 8), At<u32>(ac, w + 12), At<u32>(bc, w),
                            At<u32>(bc, w + 4), At<u32>(bc, w + 8), At<u32>(bc, w + 12));
                }
                if (++dn == 400) {   /* a few seconds in: every word that differs between A's and B's parts flow (pointers into the heap skipped) */
                    u8* a = s_ASaved[KParts];
                    for (s32 w = 0x100; w < 0x4A0; w += 4) {
                        u32 x = At<u32>(a, w), y = At<u32>(page, w);
                        if (x != y && !((x & 0xFF000000) == 0x56000000 || (x & 0xFF000000) == 0x57000000 || x == 0x21))
                            LOG("dual8: partsdiff +%03x A %08x B %08x", w, x, y);
                    }
                }
                static u32 n = 0;
                u8* a = s_ASaved[KParts];
                if (config::Get().verbose && n % 300 == 0 && At<u32>(page, 0x3D0))
                    LOG("dual8: B reel0 state %d (A %d)", At<s32>(At<u8**>(page, 0x3D8)[0], 0x318), At<s32>(At<u8**>(a, 0x3D8)[0], 0x318));
                if (config::Get().verbose && n++ % 300 == 0)
                    LOG("dual8: parts A st %d slots %d %d %d %d | B st %d slots %d %d %d %d", At<s32>(a, 0x120), At<s32>(a, 0x460), At<s32>(a, 0x468), At<s32>(a, 0x470), At<s32>(a, 0x478),
                        At<s32>(page, 0x120), At<s32>(page, 0x460), At<s32>(page, 0x468), At<s32>(page, 0x470), At<s32>(page, 0x478));
            }
        }
        /* the scene's layout pass places the cursors of active grid pages only (8BD990 -> 8B01EC): B's grid is placed here */
        if (s_Phase == 1 && s_PartsStarted)
            if (u8* pg = At<u8*>(s_BPages[KParts], 0x1B0)) {
                if (scene != nullptr)
                    for (s32 s = 0; s < 4; s++)
                        At<u8*>(scene, 0xC68 + 8 * s) = s_BPages[KParts];
                Fn<void (*)(u8*)>(game::GridPlaceCursors)(pg);
                static u32 n = 0;
                if (config::Get().selprobe && ++n % 300 == 100) {
                    u8* cp = Fn<u8* (*)()>(game::CursorPage)();
                    u8* ag = At<u8*>(s_ASaved[KParts], 0x1B0);
                    for (s32 k = 0; k < 4; k++) {
                        u8* o = cp ? At<u8*>(cp, 0x1D0 + 8 * k) : nullptr;
                        LOG("dual8: parts slot %d: B grid st %u cell %u focus %p owner %p | cursor obj %p +c0 %d | A grid st %u cell %u", k, At<u32>(pg, 0x28 + 0x20 * k), At<u32>(pg, 0x30 + 0x20 * k),
                            scene ? At<u8*>(scene, 0xC68 + 8 * k) : nullptr, At<u8*>(pg, 8), o, o ? o[0xC0] : -1, ag ? At<u32>(ag, 0x28 + 0x20 * k) : 99, ag ? At<u32>(ag, 0x30 + 0x20 * k) : 99);
                    }
                }
            }
        if (u8* grid = s_Phase == 0 ? At<u8*>(s_BPages[KChara], 0x1B0) : nullptr) {
            if (scene != nullptr)   /* the CharaList copies take slots 1-3's focus while they tick: give it back to B's flow for the placement */
                for (s32 k = 0; k < 4; k++)
                    At<u8*>(scene, 0xC68 + 8 * k) = s_ListOpen[k] ? s_BPages[1 + k] : s_BPages[KChara];
            Fn<void (*)(u8*)>(game::GridPlaceCursors)(grid);
            for (s32 k = 0; k < 4; k++)
                if (u8* lg = s_ListOpen[k] ? At<u8*>(s_BPages[1 + k], 0x1B0) : nullptr)
                    Fn<void (*)(u8*)>(game::GridPlaceCursors)(lg);
            static u32 n = 0;
            GlowB();
            if (config::Get().selprobe && ++n % 600 == 300) {
                u8* um = Manager();
                u8* cp = Fn<u8* (*)()>(game::CursorPage)();
                for (s32 k = 0; k < 4; k++) {
                    u8* o = cp ? At<u8*>(cp, 0x1D0 + 8 * k) : nullptr;
                    LOG("dual8: slot %d focus(mgr) %p scene %p B %p | state %u cell %u | cursor obj %p +c0 %d", k, At<u8*>(um, 0xC68 + 8 * k), scene ? At<u8*>(scene, 0xC68 + 8 * k) : nullptr,
                        s_BPages[KChara], At<u32>(grid, 0x28 + 0x20 * k), At<u32>(grid, 0x30 + 0x20 * k), o, o ? o[0xC0] : -1);
                }
            }
        }
        if (scene != nullptr)
            for (s32 k = 0; k < 4; k++)
                At<u8*>(scene, 0xC68 + 8 * k) = focus[k];
        ExitB();
        FallbackIcons();
        PlaceLists();
    }

    void ExitB() {
        u8* mgr = Manager();
        if (!s_InB || mgr == nullptr)
            return;
        if (--s_Depth > 0)
            return;
        sel::SetBContext(false);
        for (s32 k = 0; k < 4; k++)
            if (u8* pl = PlayerObj(k)) {
                std::memcpy(s_BPlayer[k], pl + PlPick, PlPickSize);
                pause::AssistsOut(k, pl);
                std::memcpy(pl + PlPick, s_APlayer[k], PlPickSize);
            }
        for (s32 k = 0; k < 4; k++)
            if (u8* ls = Fn<u8* (*)(u32)>(game::LocalSlotGet)(k)) {
                At<u32>(ls, 0x10) = s_ASlotIn[k][0];
                At<u32>(ls, 0x14) = s_ASlotIn[k][1];
            }
        if (u8* st = sel::Settings()) {
            std::memcpy(s_BPicks, st + PicksOff, sizeof(s_BPicks));
            std::memcpy(st + PicksOff, s_APicks, sizeof(s_APicks));
            std::memcpy(s_BColours, st + ColoursOff, sizeof(s_BColours));
            std::memcpy(st + ColoursOff, s_AColours, sizeof(s_AColours));
        }
        u8** pages = At<u8**>(mgr, 0x30);
        for (s32 k = 0; k < BCount; k++)
            pages[BIds[k]] = s_ASaved[k];
        s_InB = false;
    }

    void BeforePanelsCreate(u8* page) {
        if (page != nullptr && s_PendingId != 0 && At<u32>(page, game::PageId) == s_PendingId) {
            LOG("sel8: copy's kind %d -> %u", At<s32>(page, game::PageKind), PanelsPage);
            At<s32>(page, game::PageKind) = static_cast<s32>(PanelsPage);
        }
    }

    void OnShow(u8* page, s32 arg) {
        if (page != nullptr && At<u32>(page, game::PageId) == PanelsPage)
            LOG("sel8: page 22 shown (on %d, players %d)", On(), config::g_RequestedPlayers);
        if (!On() && page != nullptr && At<u32>(page, game::PageId) == PanelsPage)
            PutPlacesBack(page);
        if (!On() || page == nullptr || At<u32>(page, game::PageId) != PanelsPage)
            return;
        if (s_Copy == nullptr || PageById(Manager(), s_CopyId) != s_Copy)
            OpenCopy();
        if (s_Copy == nullptr)
            return;
        s_Shown = true;
        s_ShowArg = arg;
        Fn<void (*)(u8*, s32)>(game::PageShow)(s_Copy, arg);
        if (s_BReady)
            for (s32 k = 1; k < BCount; k++)
                Fn<void (*)(u8*, s32)>(game::PageShow)(s_BPages[k], arg);
        if (s_BReady && s_Phase == 2)
            BackToPartsB();
    }

    void OnHide(u8* page, s32 arg) {
        if (!On() || page == nullptr || s_Copy == nullptr)
            return;
        if (At<u32>(page, game::PageId) != PanelsPage)
            return;
        s_Shown = false;
        Fn<void (*)(u8*, s32)>(game::PageHide)(s_Copy, arg);
        if (s_BReady)
            for (s32 k = 1; k < BCount; k++)
                Fn<void (*)(u8*, s32)>(game::PageHide)(s_BPages[k], arg);
    }

    /*
     * The four podiums are 3D views drawn by the render engine's slots 0-3 (menu layout 3: rects 8-11 = the quadrants). Each view gets
     * the transform its player's panel group got: screen = group's new position + scale * (point - group's old position), so the
     * podium stays on its banner. Screen coordinates here: x right, y up, 1280 x 720 (the rect table's).
     */
    static void PlacePodiums(u8* re, s32 firstRow) {
        static const f32 GroupX[4] = { -290.0f, 290.0f, -290.0f, 290.0f };
        static const f32 GroupY[4] = { 185.0f, 185.0f, -115.0f, -115.0f };
        f32 sc = At<f32>(re, game::ReScale);
        s32 n3 = At<s32>(re, game::ReLayers3D);
        u8** l3s = At<u8**>(re, game::ReLayers3D + 8);
        for (s32 v = 0; v < 4; v++) {
            u8* slot = re + game::ReSlots + v * game::ReSlotSize;
            s32 r = At<s32>(slot, 0x14);
            s32 li = At<s32>(slot, 4);
            if (r < 8 || r > 11 || li < 0 || li >= n3 || l3s == nullptr || l3s[li] == nullptr)
                continue;
            const f32* q = reinterpret_cast<const f32*>(re + game::ReRects + r * 0x10);
            f32 gox = GroupX[v] + 640.0f, goy = GroupY[v] + 360.0f;
            f32 gnx = ((v % 2 == 0) ? -Lay().colX : Lay().colX) + 640.0f, gny = RowY(v / 2 + firstRow) + 360.0f;
            f32* lr = reinterpret_cast<f32*>(l3s[li] + game::LayerRect);
            lr[0] = sc * (gnx + Lay().panel * (q[0] - gox));
            lr[1] = sc * (gny + Lay().panel * (q[1] - goy));
            lr[2] = sc * (gnx + Lay().panel * (q[2] - gox));
            lr[3] = sc * (gny + Lay().panel * (q[3] - goy));
            /*
             * The top row's views would end 7 px above the screen (white areas in them on the console, 2026-12-23): a little smaller around the
             * middle of their lower edge, where the kart stands, and on whole pixels. Players 5-8's views copy these.
             */
            f32 mid = (lr[0] + lr[2]) * 0.5f, half = (lr[2] - lr[0]) * 0.5f * ViewScale;
            lr[3] = lr[1] + (lr[3] - lr[1]) * ViewScale;
            lr[0] = mid - half;
            lr[2] = mid + half;
            for (s32 i = 0; i < 4; i++)
                lr[i] = static_cast<f32>(static_cast<s32>(lr[i]));
        }
    }

    /* CharaPanel::setPlayer (4BE55C) on a page's four banners: colour frame player + 1 (players 5-8: grey). */
    static void ColourPage(u8* page, s32 add) {
        if (page == nullptr)
            return;
        s32 count = At<s32>(page, 0x1E8);
        u8** parts = At<u8**>(page, 0x1F0);
        for (s32 k = 0; parts != nullptr && k < count && k < 4; k++)
            if (parts[k] != nullptr)
                Fn<void (*)(u8*, s32)>(game::CharaPanelPlayer)(parts[k], k + add);
    }

    /*
     * Round 2 starts / ends (sel58): the UI manager's page 22 and the copy trade places (pages table, page ids +0xA0, draw table), so
     * the page that holds players 1-4's finished picks stays on screen, frozen, and the game drives the other one for players 5-8.
     * s_Orig is always the live one (in the manager's slot 22).
     */
    void Swap() {
        u8* mgr = Manager();
        if (mgr == nullptr || s_Copy == nullptr || s_Orig == nullptr || s_CopyId == 0)
            return;
        u8** pages = At<u8**>(mgr, 0x30);
        if (pages[PanelsPage] != s_Orig || pages[s_CopyId] != s_Copy)
            return;
        pages[PanelsPage] = s_Copy;
        pages[s_CopyId] = s_Orig;
        At<u32>(s_Copy, game::PageId) = PanelsPage;
        At<u32>(s_Orig, game::PageId) = s_CopyId;
        u8* d1 = DrawTable(mgr, PanelsPage);
        u8* d2 = DrawTable(mgr, s_CopyId);
        if (d1 != nullptr && d2 != nullptr) {
            u8 t = *d1;
            *d1 = *d2;
            *d2 = t;
        }
        u8* t = s_Orig;
        s_Orig = s_Copy;
        s_Copy = t;
        s_ColourFrames = 0;
        LOG("sel8: pages swapped: live %p (slot 22), frozen %p (slot %u)", s_Orig, s_Copy, s_CopyId);
    }

    /*
     * The panels' own animations of the whole page (sliding and fading in and out) only run on players 1-4's page: the copy stayed up while that one
     * left. Same layout, so the same panes in the same order: the outer ones (above the player groups, which Arrange places) follow.
     */
    static void FollowPanes(u8* from, u8* to, s32 depth) {
        if (from == nullptr || to == nullptr || depth > 3 || std::strncmp(PaneName(from), PaneName(to), 24) != 0 || !std::strncmp(PaneName(from), "N_Player_", 9))
            return;
        f32* a = &At<f32>(from, game::PaneTranslate);
        f32* b = &At<f32>(to, game::PaneTranslate);
        if (a[0] != b[0] || a[1] != b[1] || from[game::PaneAlpha] != to[game::PaneAlpha]) {
            b[0] = a[0];
            b[1] = a[1];
            to[game::PaneAlpha] = from[game::PaneAlpha];
            to[game::PaneFlags] |= game::PaneMtxDirty;
        }
        u8* ha = from + 0x20;
        u8* hb = to + 0x20;
        u8* na = At<u8*>(ha, 0);
        u8* nb = At<u8*>(hb, 0);
        for (s32 guard = 0; na != nullptr && nb != nullptr && na != ha && nb != hb && guard < 60; guard++) {
            FollowPanes(na - 0x08, nb - 0x08, depth + 1);
            na = At<u8*>(na, 0);
            nb = At<u8*>(nb, 0);
        }
    }

    void PerFrame(u8* re) {
        if (!On() || s_Copy == nullptr || !s_Shown)
            return;
        PlaceLists();
        u8* mgr = Manager();
        if (PageById(mgr, s_CopyId) != s_Copy) {
            s_Copy = nullptr;
            return;
        }
        if (!s_Active) {
            s_Active = true;
            s_ColouredFor = 0;
            s32 key = static_cast<s32>(s_CopyId);
            if (!OnActiveList(s_Copy))   /* showing it can have put it there already, and the game adds a page a second time: drawn twice, and one left when it goes */
                Fn<void (*)(u8*, s32*, u32)>(game::UiActivate)(mgr, &key, 1);
            LOG("sel8: panel copy %d time(s) in the active pages; root panes %p / %p", ActiveCount(s_Copy), RootPane(s_Orig), RootPane(s_Copy));
            if (s_BReady) {
                /* B's cursor page draws only from the active list (like the panels copy); UpdateB skips it to avoid a double tick */
                s32 ck = static_cast<s32>(s_BSpare[KCursor]);
                Fn<void (*)(u8*, s32*, u32)>(game::UiActivate)(mgr, &ck, 1);
                if (s_PartsStarted) {   /* the screen was only hidden, in the parts phase */
                    s32 pk = static_cast<s32>(s_BSpare[KPCursor]);
                    Fn<void (*)(u8*, s32*, u32)>(game::UiActivate)(mgr, &pk, 1);
                }
                if (config::Get().showb) {   /* probe: two grid icons' P_Chara_00 picture panes and their materials */
                    for (s32 nth : { 0, 1 }) {
                        s32 n2 = nth;
                        u8* p = FindDeep(RootPane(s_Orig), "P_Chara_00", n2);
                        if (p == nullptr) continue;
                        LOG("picture %d %p vt main+%lx", nth, p, *reinterpret_cast<uintptr_t*>(p) - Base());
                        for (s32 w = 0xD0; w < 0x140; w += 0x10)
                            LOG("  pic+%03x %016lx %016lx", w, At<u64>(p, w), At<u64>(p, w + 8));
                        u8* mat = At<u8*>(p, 0xE0);
                        for (s32 w = 0; w < 0x100; w += 0x10)
                            LOG("  mat+%02x %016lx %016lx", w, At<u64>(mat, w), At<u64>(mat, w + 8));
                        for (s32 off = 0xF8; off <= 0x100 && false; off += 8) {
                            u8* m = At<u8*>(p, off);
                            if (m == nullptr || (reinterpret_cast<uintptr_t>(m) >> 32) != 0x21) continue;
                            LOG("  [+%x] -> %p", off, m);
                            for (s32 w = 0; w < 0x80; w += 0x10)
                                LOG("    +%02x %016lx %016lx", w, At<u64>(m, w), At<u64>(m, w + 8));
                        }
                        (void)mat;
                    }
                }
                LOG("dual8: B's cursor page %u activated", s_BSpare[KCursor]);
            }
        }
        /*
         * Round 1 (players 1-4 pick): the game's live panels (page 22) in rows 1-2, the copy's in rows 3-4 waiting, grey. Round 2 (sel58:
         * the same screens again for players 5-8): the live panels move to rows 3-4 as P5-P8 (grey banners, the Switch 1 layout has no
         * colours 5-8), the copy holds rows 1-2 in players 1-4's colours. The podiums are the live panels' (render slots 0-3).
         */
        if (config::Get().dual8 && config::Get().selprobe && s_BReady) {
            static s32 frames = 0;
            if (++frames == 600) {   /* a few seconds in: the panes are set up */
                DumpTree(RootPane(s_Copy));
                LOG("sel8: ---- A's tree for comparison:");
                DumpTree(RootPane(s_Orig));
                if (u8* icon = Find(s_Orig, "L_Chara_38")) {
                    LOG("sel8: ---- A's L_Chara_38 subtree:");
                    s32 n = 0;
                    DumpIcon(icon, 0, n);
                }
                if (u8* icon = Find(s_Copy, "L_Chara_00")) {
                    LOG("sel8: ---- B's L_Chara_00 subtree:");
                    s32 n = 0;
                    DumpIcon(icon, 0, n);
                }
            }
        }
        if (config::Get().dual8)
            FollowPanes(RootPane(s_Orig), RootPane(s_Copy), 0);
        bool round2 = sel::InRound2();
        Arrange(s_Orig, false, round2 ? 2 : 0);
        Arrange(s_Copy, true, round2 ? 0 : 2);
        if (config::Get().dual8) {
            ColourBanners58(s_Copy);
            TintGroups58(s_Copy);
            if (s_BReady && s_BPages[KChara] != nullptr)
                FacePodiums58(s_Copy, At<u8*>(s_BPages[KChara], 0x1B0), s_Phase <= 1 && !config::Get().podium8);   /* podium8: real 3D podiums instead */
            if (s_BReady && s_Phase == 1 && s_BPages[KPCursor] != nullptr)
                for (s32 k = 0; k < 4; k++) {
                    u8* o = At<u8*>(s_BPages[KPCursor], 0x1D0 + 8 * k);
                    u8* lay = o != nullptr ? At<u8*>(o + 0x30, 0x10) : nullptr;
                    u8* box = lay != nullptr ? At<u8*>(lay, 0x18) : nullptr;
                    if (box == nullptr)
                        continue;
                    TintTree(box, Hue58[k], 0);   /* players 5-8's selected-part boxes in their colours */
                    if (!s_PartsStarted || s_Strips[1][k].slot == nullptr)
                        continue;
                    /* as visible as the window (seen: two pictures in the corner before it opened) */
                    box[game::PaneAlpha] = s_Strips[1][k].slot[game::PaneAlpha];
                    HideWhileClosed(box, s_BoxHidden[k], box[game::PaneAlpha] == 0);
                }
            if (s_BReady)
                ColourCursors58(s_BPages[KCursor]);
        }
        if (s_ColouredFor != (round2 ? 2 : 1)) {
            s_ColouredFor = round2 ? 2 : 1;
            s_ColourFrames = 0;
        }
        /* The game re-applies the live panels' colours when it (re)shows them: set ours for a while after each change. */
        if (s_ColourFrames < 30) {
            s_ColourFrames++;
            ColourPage(s_Orig, round2 ? 4 : 0);
            ColourPage(s_Copy, round2 ? 0 : 4);
        }
        if (re != nullptr && At<s32>(re, game::ReLayout) == 3)
            PlacePodiums(re, round2 ? 2 : 0);
        if (config::Get().selprobe) {
            static u32 pp = 0;
            if (++pp == 400) {
                u8* sc = Fn<u8* (*)()>(game::Site{ "", 0x7E7434, 0 })();
                u8* a = sc ? At<u8*>(sc, 0x1B0) : nullptr;
                u8* pres = a ? At<u8*>(a, 0x238) : nullptr;
                LOG("presenter: scene %p +1b0 %p presenter %p count %d vt main+%lx", sc, a, pres, pres ? At<s32>(pres, 0xC0) : -1,
                    pres ? *reinterpret_cast<uintptr_t*>(pres) - Base() : 0);
                for (s32 i = 0; pres && i < At<s32>(pres, 0xC0) && i < 12; i++) {
                    u8* e = At<u8**>(pres, 0xC8)[i];
                    u8* m = e ? At<u8*>(e, 0x30) : nullptr;
                    LOG("presenter: slot %d entry %p vt main+%lx model %p vt main+%lx state %d", i, e, e ? *reinterpret_cast<uintptr_t*>(e) - Base() : 0, m,
                        m ? *reinterpret_cast<uintptr_t*>(m) - Base() : 0, m ? m[0x191] : -1);
                }
            }
        }
        if (re != nullptr && config::Get().selprobe) {
            static u32 pf = 0;
            if (++pf == 500) {
                u8* scn = Fn<u8* (*)()>(game::Site{ "", 0x398898, 0 })();
                u8* ux = scn ? At<u8*>(scn, 0x270) : nullptr;
                u8* pr = ux ? At<u8*>(ux, 0x70) : nullptr;
                LOG("presenter2: scene %p vt main+%lx ui %p vt main+%lx pres %p vt main+%lx", scn, scn ? At<uintptr_t>(scn, 0) - Base() : 0, ux,
                    ux ? At<uintptr_t>(ux, 0) - Base() : 0, pr, pr ? At<uintptr_t>(pr, 0) - Base() : 0);
                for (s32 k = 0; pr != nullptr && k < 4; k++) {
                    u8* e = pr + 0x568 + k * 0x138;
                    u8* mc = At<u8*>(e, 8);
                    LOG("presenter2: entry %d %p w0 %lx mc %p vt main+%lx idx %d %d", k, e, At<u64>(e, 0), mc, mc ? At<uintptr_t>(mc, 0) - Base() : 0,
                        At<s16>(e, 200), At<s16>(e, 202));
                    for (s32 w = 0; w < 0x138; w += 0x20)
                        LOG("presenter2:   +%03x %016lx %016lx %016lx %016lx", w, At<u64>(e, w), At<u64>(e, w + 8), At<u64>(e, w + 16), At<u64>(e, w + 24));
                }
                for (s32 v = 0; v < 4; v++) {
                    u8* slot = re + game::ReSlots + v * game::ReSlotSize;
                    LOG("podium slot %d: %08x %08x %08x %08x %08x %08x %08x %08x", v, At<u32>(slot, 0), At<u32>(slot, 4), At<u32>(slot, 8), At<u32>(slot, 12), At<u32>(slot, 16), At<u32>(slot, 20),
                        At<u32>(slot, 24), At<u32>(slot, 28));
                    s32 li = At<s32>(slot, 4);
                    u8* l3 = li >= 0 && li < At<s32>(re, game::ReLayers3D) ? At<u8**>(re, game::ReLayers3D + 8)[li] : nullptr;
                    if (l3 != nullptr)
                        LOG("podium slot %d: layer %p rect %.1f %.1f %.1f %.1f", v, l3, At<f32>(l3, 0x30), At<f32>(l3, 0x34), At<f32>(l3, 0x38), At<f32>(l3, 0x3C));
                    u8* vb = l3 && v == 0 ? At<u8*>(l3, game::LayerViewBlock) : nullptr;
                    for (s32 w = 0; vb != nullptr && w < 0xE0; w += 0x10)
                        LOG("podium vb +%02x %08x %08x %08x %08x  %.3f %.3f %.3f %.3f", w, At<u32>(vb, w), At<u32>(vb, w + 4), At<u32>(vb, w + 8), At<u32>(vb, w + 12),
                            At<f32>(vb, w), At<f32>(vb, w + 4), At<f32>(vb, w + 8), At<f32>(vb, w + 12));
                }
                for (s32 e = 0; e < 1; e++) {
                    u8* cam = At<u8*>(re, 0x958 + 8 * e);
                    if (cam == nullptr) { LOG("podium re+%x: null", 0x958 + 8 * e); continue; }
                    LOG("podium re+%x: %p vt main+%lx", 0x958 + 8 * e, cam, *reinterpret_cast<uintptr_t*>(cam) - Base());
                    for (s32 w = 0; w < 0x80; w += 0x10)
                        LOG("podium   +%02x %08x %08x %08x %08x  %.3f %.3f %.3f %.3f", w, At<u32>(cam, w), At<u32>(cam, w + 4), At<u32>(cam, w + 8), At<u32>(cam, w + 12),
                            At<f32>(cam, w), At<f32>(cam, w + 4), At<f32>(cam, w + 8), At<f32>(cam, w + 12));
                }
            }
        }
    }
}
