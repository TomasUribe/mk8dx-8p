#include "hud.hpp"

#include <cstring>

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

namespace mk8p::hud {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }

        template<typename F>
        F Fn(const game::Site& s) { return reinterpret_cast<F>(Base() + s.offset); }

        /*
         * Page ids for the extra RaceView pages: online, local-wireless and trial pages (WiFi_Select2P 63 ..
         * TrialTitle 100), taken from the top down where the UI manager has no page. Run 18: id 97 already
         * had one in a race (pages can outlive their scene), so the id is picked per race. The scene closes
         * by id range only pages it owns (8B3B3C), so a lower id is safe.
         */
        constexpr u32 SpareFirst = 63, SpareLast = 100;
        constexpr s32 MaxViews = 4;
        constexpr s32 ListCap = 5 + MaxViews;

        u8* s_ViewObj[MaxViews] = {};
        u8* s_RealObj[MaxViews] = {};          /* player v+1's view object (its RaceView page's parts) */
        bool s_PaneLogged[MaxViews] = {};
        s32 s_ListIndex[MaxViews] = { -1, -1, -1, -1 };
        bool s_RealShown[MaxViews] = {};
        bool s_HidReal[MaxViews] = {};
        s32 s_ShowArg[MaxViews] = {};
        u32 s_ExtraId[MaxViews] = {};          /* page id of view v's extra page, 0 = none */
        u8* s_ExtraPage[MaxViews] = {};
        s32 s_Creating = -1;
        s32 s_SavedKind = 0;
        u32 s_Logged = 0;

        s32 Extra() {
            s32 e = config::g_RequestedPlayers - 4;
            return e < 0 ? 0 : (e > MaxViews ? MaxViews : e);
        }

        bool On() {
            const auto& f = config::Get();
            return f.hud58 && f.views58 && Extra() > 0;
        }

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

        /* View v's extra page if it is still the one this race opened (else nullptr). */
        u8* ExtraPage(u8* mgr, s32 v) {
            if (s_ExtraId[v] == 0 || s_ExtraPage[v] == nullptr)
                return nullptr;
            return PageById(mgr, s_ExtraId[v]) == s_ExtraPage[v] ? s_ExtraPage[v] : nullptr;
        }

        /*
         * The root pane of a RaceView page's layout, from its view object: +0xE0 root part (547F78), part+0x30
         * layout part, +0x10 layout, +0x18 root pane (the path findPane 8AD8E8 takes). Pane+0x58 bit 0 is
         * visible (8ADE74); an invisible root pane draws nothing, while the page and its parts keep updating.
         */
        u8* RootPane(u8* viewObj) {
            u8* part = viewObj != nullptr ? At<u8*>(viewObj, game::ViewObjRootPart) : nullptr;
            u8* layout = part != nullptr ? At<u8*>(part + 0x30, 0x10) : nullptr;
            return layout != nullptr ? At<u8*>(layout, 0x18) : nullptr;
        }

        void SetPaneVisible(u8* pane, bool on) {
            pane[game::PaneFlags] = static_cast<u8>((pane[game::PaneFlags] & ~1) | (on ? 1 : 0));
        }

        /* The view a real RaceView page (0x65+v) belongs to, else -1. */
        s32 RealView(u8* page) {
            u32 id = At<u32>(page, game::PageId);
            return id >= game::RaceViewPageId && id < game::RaceViewPageId + MaxViews ? id - game::RaceViewPageId : -1;
        }
    }

    void AfterViewList(u8* racePage) {
        for (s32 v = 0; v < MaxViews; v++) {
            s_ViewObj[v] = nullptr;
            s_ListIndex[v] = -1;
            s_RealShown[v] = false;
            s_HidReal[v] = false;
            s_ExtraId[v] = 0;
            s_ExtraPage[v] = nullptr;
            s_RealObj[v] = nullptr;
            s_PaneLogged[v] = false;
        }
        s_Logged = 0;
        if (!On() || racePage == nullptr)
            return;
        u8* vc = Fn<u8* (*)()>(game::GetViewConfig)();
        if (vc == nullptr || At<s32>(vc, game::ViewSplit) != 2) {
            LOG("hud58: not the 4-way split; no extra HUDs");
            return;
        }
        s32 n = At<s32>(racePage, game::RacePageViews);
        u8** data = At<u8**>(racePage, game::RacePageViews + 8);
        if (n != 5 || data == nullptr) {
            LOG("hud58: race page has %d view objects (expected 5); no extra HUDs", n);
            return;
        }
        /*
         * The new list storage and the view entry copies (the objects keep a pointer to their entry) come from
         * the game's heap, one set per race page: a static set would be shared with the last race's page if
         * the game builds the next one before destroying it. Never freed (~170 bytes a race): the page frees
         * its view objects, not its list storage.
         */
        auto alloc = Fn<u8* (*)(size_t)>(game::GameNew);
        u8** list = reinterpret_cast<u8**>(alloc(ListCap * sizeof(u8*)));
        u8* entries = alloc(MaxViews * game::ViewEntrySize);
        if (list == nullptr || entries == nullptr)
            return;
        for (s32 i = 0; i < n; i++)
            list[i] = data[i];
        auto ctor = Fn<void (*)(u8*, u32, u8*, u8*)>(game::RaceViewObjCtor);
        for (s32 v = 0; v < Extra() && n < ListCap; v++) {
            u8* src = vc + game::ViewEntries + v * game::ViewEntrySize;
            if (At<s32>(src, game::ViewEntryKind) != 1 || At<s32>(src, game::ViewEntryTarget) != v) {
                LOG("hud58: view entry %d isn't player %d's racer view (kind %d, target %d); skipped", v, v + 1,
                    At<s32>(src, game::ViewEntryKind), At<s32>(src, game::ViewEntryTarget));
                continue;
            }
            u8* entry = entries + v * game::ViewEntrySize;
            u32 slot = At<u32>(vc, game::ViewSlotMap + v * 4);
            s_RealObj[v] = slot < 5 ? data[slot] : nullptr;
            std::memcpy(entry, src, game::ViewEntrySize);
            At<s32>(entry, game::ViewEntryTarget) = 4 + v;
            u8* obj = alloc(game::ViewObjSize);
            if (obj == nullptr)
                break;
            ctor(obj, static_cast<u32>(v), entry, racePage);
            list[n] = obj;
            s_ListIndex[v] = n;
            s_ViewObj[v] = obj;
            LOG("hud58: view object %p for player %d (kart %d) at list index %d", obj, v + 5, At<s32>(obj, game::ViewObjKart), n);
            n++;
        }
        /* The list's inline storage holds 5; point it at ours (the race page only walks count entries). */
        At<u8**>(racePage, game::RacePageViews + 8) = list;
        At<s32>(racePage, game::RacePageViews + 4) = ListCap;
        At<s32>(racePage, game::RacePageViews) = n;
    }

    void AfterUiSetup(u8* scene) {
        if (!On() || scene == nullptr)
            return;
        u8* reg = Fn<u8* (*)()>(game::UiPageRegistry)();
        u8* mgr = Manager();
        if (reg == nullptr || mgr == nullptr)
            return;
        auto open = Fn<void (*)(u8*, s32*, s32)>(game::UiOpenPage);
        u32 next = SpareLast, taken = 0;
        for (s32 v = 0; v < MaxViews; v++) {
            if (s_ViewObj[v] == nullptr)
                continue;
            u32 rid = game::RaceViewPageId + v;
            u8* real = PageById(mgr, rid);
            u32 sid = 0;
            while (next >= SpareFirst) {
                u32 id = next--;
                if (id < At<u32>(mgr, 0x28) && PageById(mgr, id) == nullptr && DrawTable(mgr, id) != nullptr) {
                    sid = id;
                    break;
                }
                taken++;
            }
            if (real == nullptr || sid == 0) {
                LOG("hud58: can't add player %d's HUD (real page %p, no free page id in %u..%u)", v + 5, real,
                    SpareFirst, SpareLast);
                continue;
            }
            At<u64>(reg, 8 + sid * 8) = At<u64>(reg, 8 + rid * 8);
            At<u64>(reg, 0x448 + sid * 8) = At<u64>(reg, 0x448 + rid * 8);
            s_ExtraId[v] = sid;   /* BeforeCreate matches the new page by it */
            s32 id = static_cast<s32>(sid);
            open(scene, &id, real[game::PageLayer]);
            u8* extra = PageById(mgr, sid);
            s_ExtraPage[v] = extra;
            if (extra == nullptr) {
                s_ExtraId[v] = 0;
                LOG("hud58: opening page %u for player %d's HUD gave nothing", sid, v + 5);
                continue;
            }
            /* Out of the UI's active-page set until the game shows player v+1's page (OnShow mirrors it). Run 20
             * left it in: the race never finished loading (the load waits for active pages to be ready). */
            *DrawTable(mgr, sid) = 0xFF;
            LOG("hud58: player %d's HUD page %p (id %u, layer %d; player %d's page %p, shown %d; %u ids skipped)",
                v + 5, extra, sid, real[game::PageLayer], v + 1, real, s_RealShown[v], taken);
            if (s_RealShown[v])
                Fn<void (*)(u8*, s32)>(game::PageShow)(extra, s_ShowArg[v]);
        }
    }

    s32 BeforeCreate(u8* page) {
        u32 id = At<u32>(page, game::PageId);
        s32 v = -1;
        for (s32 i = 0; i < MaxViews; i++)
            if (s_ExtraId[i] != 0 && s_ExtraId[i] == id && s_ViewObj[i] != nullptr)
                v = i;
        if (v < 0)
            return -1;
        s_SavedKind = At<s32>(page, game::PageKind);
        At<s32>(page, game::PageKind) = static_cast<s32>(game::RaceViewPageId) + v;
        s_Creating = v;
        return v;
    }

    void AfterCreate(u8* page, s32 v) {
        if (v < 0)
            return;
        s_Creating = -1;
        At<s32>(page, game::PageKind) = s_SavedKind;
        u8* obj = At<u8*>(page, game::PageViewObj);
        LOG("hud58: player %d's HUD built (view object %p, expected %p, kart %d, kind restored to %d)", v + 5, obj,
            s_ViewObj[v], obj != nullptr ? At<s32>(obj, game::ViewObjKart) : -1, s_SavedKind);
    }

    s32 SlotOverride() { return s_Creating >= 0 ? s_ListIndex[s_Creating] : -1; }

    void OnShow(u8* page, s32 arg) {
        s32 v = RealView(page);
        if (v < 0 || v >= MaxViews || s_ViewObj[v] == nullptr || !On())
            return;
        s_RealShown[v] = true;
        s_ShowArg[v] = arg;
        u8* extra = ExtraPage(Manager(), v);
        if (extra != nullptr)
            Fn<void (*)(u8*, s32)>(game::PageShow)(extra, arg);
        if (s_Logged++ < 16)
            LOG("hud58: player %d's HUD shown (%d); player %d's follows", v + 1, arg, v + 5);
    }

    void OnHide(u8* page, s32 arg) {
        s32 v = RealView(page);
        if (v < 0 || v >= MaxViews || s_ViewObj[v] == nullptr || !On())
            return;
        s_RealShown[v] = false;   /* s_HidReal stays: PerFrame gives the root pane back when it next runs */
        u8* extra = ExtraPage(Manager(), v);
        if (extra != nullptr)
            Fn<void (*)(u8*, s32)>(game::PageHide)(extra, arg);
        if (s_Logged++ < 16)
            LOG("hud58: player %d's HUD hidden (%d); player %d's follows", v + 1, arg, v + 5);
    }

    bool PerFrame(s32 v, u32 half, bool draw, bool active) {
        if (v < 0 || v >= MaxViews || s_ViewObj[v] == nullptr || !On())
            return false;
        u8* mgr = Manager();
        u8* real = PageById(mgr, game::RaceViewPageId + v);
        u8* extra = ExtraPage(mgr, v);
        if (real == nullptr || extra == nullptr)
            return false;   /* both pages live with the race scene, and so do the view objects */
        u8* realRoot = RootPane(s_RealObj[v]);
        u8* extraRoot = RootPane(s_ViewObj[v]);
        if (!s_PaneLogged[v]) {
            s_PaneLogged[v] = true;
            u8* td = DrawTable(mgr, s_ExtraId[v]);
            u8* tr = DrawTable(mgr, game::RaceViewPageId + v);
            LOG("hud58: view %d root panes: player %d %p (flags %02x), player %d %p (flags %02x); pages %p / %p, "
                "state %02x %02x %02x / %02x %02x %02x, draw table %02x / %02x", v, v + 1, realRoot,
                realRoot != nullptr ? realRoot[game::PaneFlags] : 0, v + 5, extraRoot,
                extraRoot != nullptr ? extraRoot[game::PaneFlags] : 0, real, extra, real[0xDD], real[0xDE], real[0xE7],
                extra[0xDD], extra[0xDE], extra[0xE7], tr != nullptr ? *tr : 0, td != nullptr ? *td : 0);
        }
        if (realRoot == nullptr || extraRoot == nullptr)
            return false;
        if (!s_RealShown[v] || !active) {
            /* Not racing on the kart camera (intro, goal) or hidden by the game: player v+1's HUD as the game has
             * it, player v+5's off. */
            if (s_HidReal[v]) {
                SetPaneVisible(realRoot, true);
                s_HidReal[v] = false;
            }
            SetPaneVisible(extraRoot, false);
            return false;
        }
        bool realOn = draw && half == 0, extraOn = draw && half == 1;
        SetPaneVisible(realRoot, realOn);
        s_HidReal[v] = !realOn;
        SetPaneVisible(extraRoot, extraOn);
        return true;
    }

    void GridDividers(s32 cols, s32 players) {
        static u8* s_Pane = nullptr;
        static u8* s_PanePage = nullptr;
        static bool s_Movable = false;
        static f32 s_FullH = 0.0f;   /* the line's original height = the screen height in layout units */
        if (cols != 3)
            return;
        u8* mgr = Manager();
        u8* page = PageById(mgr, game::RacePageId);
        if (page == nullptr)
            page = PageById(mgr, game::RacePageIdAlt);
        if (page == nullptr || At<u8*>(page, game::RacePageRoot) == nullptr)
            return;
        /* Looked up every frame: a later race's page may reuse this one's address. */
        struct SafeString { uintptr_t vtable; const char* str; } name {
            *reinterpret_cast<uintptr_t*>(Base() + game::SafeStringVtableGot) + 0x10, "P_Partition_y" };
        u8* pane = Fn<u8* (*)(u8*, SafeString*)>(game::FindPane)(At<u8*>(page, game::RacePageRoot) + 0x30, &name);
        if (pane == nullptr)
            return;
        if (page != s_PanePage || pane != s_Pane) {
            s_PanePage = page;
            s_Pane = pane;
            f32* t = reinterpret_cast<f32*>(pane + game::PaneTranslate);
            f32* sz = reinterpret_cast<f32*>(pane + game::PaneSize);
            /* Only resize what looks like a vertical line through the screen centre (checks the offsets). */
            s_Movable = t[0] > -2.0f && t[0] < 2.0f && t[1] > -2.0f && t[1] < 2.0f && sz[0] > 0.0f && sz[0] < 40.0f &&
                        sz[1] > 300.0f && sz[1] < 2200.0f;
            s_FullH = sz[1];
            LOG("grid58: divider P_Partition_y %p: translate (%d,%d) size (%d,%d) x1000, flags %02x -> %s", pane,
                static_cast<s32>(t[0] * 1000.0f), static_cast<s32>(t[1] * 1000.0f), static_cast<s32>(sz[0] * 1000.0f),
                static_cast<s32>(sz[1] * 1000.0f), pane[game::PaneFlags],
                "hidden");
        }
        if (s_Pane == nullptr)
            return;
        /* Run 20 / 20b: with the pane moved over the spare cell every frame, the race never finished loading
         * (main thread stopped right after the UI setup); run 19 only hid a pane and loaded. Hidden for now. */
        if (false && players == 5 && s_Movable) {
            /* Layout units, from the screen centre, y up. */
            f32* t = reinterpret_cast<f32*>(s_Pane + game::PaneTranslate);
            f32* sz = reinterpret_cast<f32*>(s_Pane + game::PaneSize);
            f32 fullW = s_FullH * 16.0f / 9.0f;
            t[0] = fullW / 3.0f;            /* centre of the right column */
            t[1] = -s_FullH / 4.0f;         /* centre of the bottom row */
            sz[0] = fullW / 3.0f;
            sz[1] = s_FullH / 2.0f;
            s_Pane[game::PaneFlags] |= 1;
        } else {
            s_Pane[game::PaneFlags] &= ~1;
        }
    }
}
