#include "hud.hpp"
#include "pause.hpp"
#include "selscreen.hpp"

#include <cstring>

#include "config.hpp"
#include "hwtest.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "share.hpp"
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
        u8* s_First = nullptr;     /* the race page's first view object */
        u8** s_List = nullptr;     /* hud58's longer view list, once the race page uses it */
        u8* s_RacePage = nullptr;
        struct BtSide { u8* part; bool left; };
        BtSide s_BtSide[8] = {};   /* grid58, per player: the battle score part and the side of its message */
        u8* s_RealObj[MaxViews] = {};          /* player v+1's view object (its RaceView page's parts) */
        bool s_PaneLogged[MaxViews] = {};
        u8 s_LastReal[MaxViews] = { 0xFF, 0xFF, 0xFF, 0xFF };   /* the visible flag PerFrame last left on each root pane */
        u8 s_LastExtra[MaxViews] = { 0xFF, 0xFF, 0xFF, 0xFF };
        u32 s_Calls[MaxViews] = {};
        s32 s_ListIndex[MaxViews] = { -1, -1, -1, -1 };
        bool s_Active[MaxViews] = {};          /* the extra page is in the UI manager's active-page list (race is live) */
        bool s_RealShown[MaxViews] = {};
        bool s_HidReal[MaxViews] = {};
        s32 s_ShowArg[MaxViews] = {};
        u32 s_ExtraId[MaxViews] = {};          /* page id of view v's extra page, 0 = none */
        u8* s_ExtraPage[MaxViews] = {};
        bool s_PartsInit[MaxViews] = {};       /* this race's lap / battle score parts of the extra page have been initialised */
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

        /*
         * "FINISH!" (RaceViewFront pages): players 5-8 get a page of their own like the HUD's. All its parts are centred, so the root pane's
         * scale alone keeps the banner's shape in a narrow cell (its elements are animated: Unsquish would undo that).
         */
        u32 s_FrontId[MaxViews] = {};
        u8* s_FrontPage[MaxViews] = {};
        struct Front { u8* obj; u8* root; f32 sx, sy; };
        Front s_Front[4 + MaxViews] = {};

        u8* FrontPage(u8* mgr, s32 v) {
            if (s_FrontId[v] == 0 || s_FrontPage[v] == nullptr)
                return nullptr;
            return PageById(mgr, s_FrontId[v]) == s_FrontPage[v] ? s_FrontPage[v] : nullptr;
        }

        /* cx, cy on top of the banner's own scale; at: its place on the full-screen layer (players 5-8's) */
        void PlaceFront(u8* obj, f32 cx, f32 cy, const f32* at = nullptr) {
            for (const Front& f : s_Front) {
                if (obj == nullptr || f.obj != obj)
                    continue;
                f32* sc = reinterpret_cast<f32*>(f.root + game::PaneScale);
                sc[0] = f.sx * cx;
                sc[1] = f.sy * cy;
                if (at != nullptr) {
                    f32* t = reinterpret_cast<f32*>(f.root + game::PaneTranslate);
                    t[0] = at[0];
                    t[1] = at[1];
                }
                f.root[game::PaneFlags] |= game::PaneMtxDirty;
            }
        }

        void SetPaneVisible(u8* pane, bool on) {
            pane[game::PaneFlags] = static_cast<u8>((pane[game::PaneFlags] & ~1) | (on ? 1 : 0));
        }

        /* player v+1's FINISH page is shown / hidden: player v+5's too. true: page is one */
        bool FrontFollows(u8* page, s32 arg, bool show) {
            u32 id = At<u32>(page, game::PageId);
            if (id < game::FrontPageId || id >= game::FrontPageId + MaxViews || !On())
                return false;
            if (u8* extra = FrontPage(Manager(), static_cast<s32>(id - game::FrontPageId)))
                Fn<void (*)(u8*, s32)>(show ? game::PageShow : game::PageHide)(extra, arg);
            return true;
        }

        /* The view a real RaceView page (0x65+v) belongs to, else -1. */
        s32 RealView(u8* page) {
            u32 id = At<u32>(page, game::PageId);
            /* in the menus dual8's copies of the select pages have the same ids */
            return id >= game::RaceViewPageId && id < game::RaceViewPageId + MaxViews && At<uintptr_t>(page, 0) == Base() + game::RaceViewVtable
                       ? id - game::RaceViewPageId : -1;
        }
    }

    void ForgetUnsquish();

    void AfterShowHud(bool show) {
        u8* mgr = Manager();
        if (mgr == nullptr || !On())
            return;
        for (s32 v = 0; v < MaxViews; v++) {
            if (u8* page = s_ExtraId[v] != 0 ? ExtraPage(mgr, v) : nullptr)
                Fn<void (*)(u8*, u32)>(game::RaceViewPanes)(page, show);
            if (u8* page = FrontPage(mgr, v))
                Fn<void (*)(u8*, u32)>(game::FrontPanes)(page, show);
        }
    }

    void AfterViewList(u8* racePage) {
        ForgetUnsquish();
        pause::ForgetPanels();
        s_First = nullptr;
        s_List = nullptr;
        s_RacePage = nullptr;
        for (s32 v = 0; v < MaxViews; v++) {
            s_ViewObj[v] = nullptr;
            s_ListIndex[v] = -1;
            s_RealShown[v] = false;
            s_Active[v] = false;
            s_HidReal[v] = false;
            s_ExtraId[v] = 0;
            s_ExtraPage[v] = nullptr;
            s_PartsInit[v] = false;
            s_RealObj[v] = nullptr;
            s_FrontId[v] = 0;
            s_FrontPage[v] = nullptr;
            s_PaneLogged[v] = false;
        }
        for (auto& e : s_BtSide)
            e = {};
        for (auto& e : s_Front)
            e = {};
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
            At<s32>(entry, game::ViewEntryTarget) = drive::ExtraKart(v);
            u8* obj = alloc(game::ViewObjSize);
            if (obj == nullptr)
                break;
            ctor(obj, static_cast<u32>(v), entry, racePage);
            list[n] = obj;
            s_ListIndex[v] = n;
            s_ViewObj[v] = obj;
            At<s32>(obj, game::ViewObjTagTimer) = -1;   /* no name tags: their code projects through players 1-4's cameras */
            LOG("hud58: view object %p for player %d (kart %d) at list index %d", obj, v + 5, At<s32>(obj, game::ViewObjKart), n);
            n++;
        }
        /* The list's inline storage holds 5; point it at ours (the race page only walks count entries). */
        At<u8**>(racePage, game::RacePageViews + 8) = list;
        At<s32>(racePage, game::RacePageViews + 4) = ListCap;
        At<s32>(racePage, game::RacePageViews) = n;
        s_First = list[0];
        s_List = list;
        s_RacePage = racePage;
    }

    void WithExtras(u8* obj, void (*fn)(u8*)) {
        if (obj == nullptr || obj != s_First)
            return;
        for (u8* o : s_ViewObj)
            if (o != nullptr)
                fn(o);
    }

    void AfterViewObjUpdate(u8* obj, void (*update)(u8*)) {
        if (obj == nullptr || obj != s_First || s_RacePage == nullptr)
            return;
        WithExtras(obj, update);
        /* the race is over (time up after the last human): who hasn't finished gets the end of their HUD, as 53430C does for the first five */
        u8* info = At<u8*>(s_RacePage, game::RacePageInfo);
        if (At<s32>(s_RacePage, game::RacePageState) == 5 && info != nullptr && At<s32>(info, game::RaceInfoMode) == 7)
            WithExtras(obj, [](u8* o) {
                if (o[game::ViewObjActive] != 0 && o[game::ViewObjFinished] == 0)
                    Fn<void (*)(u8*)>(game::ViewObjFinish)(o);
            });
        static u32 s_Seen = 0;   /* log: who has finished */
        u32 seen = 0;
        for (s32 v = 0; v < MaxViews; v++)
            if (s_ViewObj[v] != nullptr && s_ViewObj[v][game::ViewObjFinished] != 0)
                seen |= 1u << v;
        if (seen != s_Seen) {
            s_Seen = seen;
            LOG("hud58: finished, players 5-8: %d %d %d %d", seen & 1, seen >> 1 & 1, seen >> 2 & 1, seen >> 3 & 1);
        }
    }

    void RacePageCalc(u8* page, void (*orig)(u8*)) {
        /*
         * While racing (state 5) the race page asks its first five view objects: anyone finished / in the last lap (music), everyone
         * finished for 3 s (then the results). The fifth is the spectator's and inactive in a split race: for this call one that
         * stands for players 5-8 takes its place.
         */
        static u8 s_Stand[game::ViewObjSize];
        static u8 s_Lap[0xD8];
        u8* fifth = nullptr;
        if (page != nullptr && page == s_RacePage && s_List != nullptr && At<u8**>(page, game::RacePageViews + 8) == s_List
            && At<s32>(page, game::RacePageState) == 5 && s_List[4] != nullptr && s_List[4][game::ViewObjActive] == 0
            && Fn<u8* (*)()>(game::RaceSceneGet)() != nullptr) {
            bool some = false, any = false, all = true, last = false;
            for (u8* o : s_ViewObj) {
                if (o == nullptr || o[game::ViewObjActive] == 0)
                    continue;
                some = true;
                bool fin = o[game::ViewObjFinished] != 0;
                any |= fin;
                all &= fin && At<u32>(o, game::ViewObjEndFrames) > 0xB3;
                u8* lap = At<u8*>(o, game::ViewObjLapPart);
                last |= lap != nullptr && lap[0xD1] == lap[0xD2];
            }
            if (some) {
                std::memset(s_Stand, 0, sizeof(s_Stand));
                s_Stand[game::ViewObjActive] = 1;
                s_Stand[game::ViewObjFinished] = any;
                At<u32>(s_Stand, game::ViewObjEndFrames) = all ? 0x1000 : 0;
                At<s32>(s_Stand, game::ViewObjKart) = -1;   /* nobody's: the finish call does nothing for it */
                At<u8*>(s_Stand, game::ViewObjLapPart) = s_Lap;
                s_Lap[0xD1] = 1;
                s_Lap[0xD2] = last ? 1 : 3;
                fifth = s_List[4];
                s_List[4] = s_Stand;
            }
        }
        orig(page);
        if (fifth != nullptr)
            s_List[4] = fifth;
    }

    void AfterRoundup(u8* page, bool show) {
        u8* setup = reinterpret_cast<u8* (*)()>(Base() + 0x86F7BC)();
        u8* vc = Fn<u8* (*)()>(game::GetViewConfig)();
        if (page == nullptr || page != s_RacePage || setup == nullptr || vc == nullptr || At<s32>(setup, 8) != 3 || At<s32>(setup, 0xC) != 2
            || (At<s32>(vc, game::ViewSplit) != 1 && At<s32>(vc, game::ViewSplit) != 2))
            return;
        for (u8* o : s_ViewObj)
            if (o != nullptr && o[game::ViewObjActive] != 0 && At<u8*>(o, game::ViewObjRootPart) != nullptr)
                Fn<void (*)(u8*)>(show ? game::ViewObjRoundupShow : game::ViewObjRoundupHide)(o);
    }

    void AfterUiSetup(u8* scene) {
        if (scene == nullptr)
            return;
        /* the select screen copies give their ids back for any race: after going back from a 5-8 player screen they would stand in for the unused
         * RaceView pages (103, 104) of a race with 2-4 players */
        if (config::Get().sel8)
            selscreen::ForgetPages();
        if (!On())
            return;
        u8* reg = Fn<u8* (*)()>(game::UiPageRegistry)();
        u8* mgr = Manager();
        if (reg == nullptr || mgr == nullptr)
            return;
        auto open = Fn<void (*)(u8*, s32*, s32)>(game::UiOpenPage);
        /*
         * Free page ids for up to nine more pages (4 HUDs, 4 FINISH, the pause panels): the online / wireless / trial pages' (63..100) that no
         * scene has open, then the ids after the race's own pages (120..134, the end of the manager's table).
         */
        u32 free[16], count = 0, used = 0;
        for (u32 i = 0; i < 15 + SpareLast - SpareFirst + 1 && count < 16; i++) {
            u32 id = i <= SpareLast - SpareFirst ? SpareLast - i : 134 - (i - (SpareLast - SpareFirst + 1));
            if (id < At<u32>(mgr, 0x28) && PageById(mgr, id) == nullptr && DrawTable(mgr, id) != nullptr)
                free[count++] = id;
        }
        auto take = [&]() -> u32 { return used < count ? free[used++] : 0; };
        LOG("hud58: %u free page ids", count);
        for (s32 v = 0; v < MaxViews; v++) {
            if (s_ViewObj[v] == nullptr)
                continue;
            u32 rid = game::RaceViewPageId + v;
            u8* real = PageById(mgr, rid);
            u32 sid = take();
            if (real == nullptr || sid == 0) {
                LOG("hud58: can't add player %d's HUD (real page %p, page id %u)", v + 5, real, sid);
                continue;
            }
            At<u64>(reg, 8 + sid * 8) = At<u64>(reg, 8 + rid * 8);
            At<u64>(reg, 0x448 + sid * 8) = At<u64>(reg, 0x448 + rid * 8);
            s_ExtraId[v] = sid;   /* BeforeCreate matches the new page by it */
            s32 id = static_cast<s32>(sid);
            /* layers58: drawn by the full-screen race HUD layer (Split places it in its cell), not player v+1's cell layer */
            s32 xl = share::LayersMode() ? ExtraLayerId(v) : -1;
            u8 layer = xl >= 0 ? static_cast<u8>(xl) : real[game::PageLayer];
            open(scene, &id, layer);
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
            LOG("hud58: player %d's HUD page %p (id %u, layer %d; player %d's page %p, layer %d, shown %d)",
                v + 5, extra, sid, layer, v + 1, real, real[game::PageLayer], s_RealShown[v]);
            if (s_RealShown[v])
                Fn<void (*)(u8*, s32)>(game::PageShow)(extra, s_ShowArg[v]);
            /* the "FINISH!" page, the same way */
            u32 rf = game::FrontPageId + v;
            u8* realFront = PageById(mgr, rf);
            u32 fid = realFront != nullptr ? take() : 0;
            if (realFront == nullptr || fid == 0) {
                LOG("hud58: no FINISH page for player %d (real page %p, free id %u)", v + 5, realFront, fid);
                continue;
            }
            At<u64>(reg, 8 + fid * 8) = At<u64>(reg, 8 + rf * 8);
            At<u64>(reg, 0x448 + fid * 8) = At<u64>(reg, 0x448 + rf * 8);
            s_FrontId[v] = fid;
            s32 key = static_cast<s32>(fid);
            open(scene, &key, layer);
            s_FrontPage[v] = PageById(mgr, fid);
            if (s_FrontPage[v] == nullptr)
                s_FrontId[v] = 0;
            else
                *DrawTable(mgr, fid) = 0xFF;
            LOG("hud58: player %d's FINISH page %p (id %u)", v + 5, s_FrontPage[v], fid);
        }
        /* pause58: players 5-8's assist panels, a second pause page */
        u8* realPause = config::Get().pause58 && Extra() > 0 ? PageById(mgr, game::PausePageId) : nullptr;
        u32 pid = 0;
        if (realPause != nullptr)
            pid = take();
        if (pid != 0) {
            At<u64>(reg, 8 + pid * 8) = At<u64>(reg, 8 + game::PausePageId * 8);
            At<u64>(reg, 0x448 + pid * 8) = At<u64>(reg, 0x448 + game::PausePageId * 8);
            pause::PanelsId(pid);
            s32 key = static_cast<s32>(pid);
            open(scene, &key, realPause[game::PageLayer]);
            u8* page = PageById(mgr, pid);
            pause::PanelsOpened(page);
            if (page != nullptr)
                *DrawTable(mgr, pid) = 0xFF;
            LOG("pause58: players 5-8's panels: page %p (id %u, layer %d)", page, pid, realPause[game::PageLayer]);
        }
    }

    void FrontCreate(u8* page, void (*orig)(u8*)) {
        u32 id = At<u32>(page, game::PageId);
        for (s32 v = 0; v < MaxViews; v++) {
            if (s_FrontId[v] == 0 || s_FrontId[v] != id || s_ViewObj[v] == nullptr)
                continue;
            s32 kind = At<s32>(page, game::PageKind);
            At<s32>(page, game::PageKind) = static_cast<s32>(game::FrontPageId) + v;
            s_Creating = v;   /* SlotOverride: its view object is player v + 5's */
            orig(page);
            s_Creating = -1;
            At<s32>(page, game::PageKind) = kind;
            return;
        }
        orig(page);
    }

    void FrontBuilt(u8* part, u8* obj) {
        u8* layout = part != nullptr ? At<u8*>(part + 0x30, 0x10) : nullptr;
        u8* root = layout != nullptr ? At<u8*>(layout, 0x18) : nullptr;
        if (root == nullptr || obj == nullptr)
            return;
        for (Front& f : s_Front)
            if (f.obj == nullptr || f.obj == obj) {
                f = { obj, root, At<f32>(root, game::PaneScale), At<f32>(root, game::PaneScale + 4) };
                return;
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
        if (!config::Get().hudtest)   /* hudtest: keep the RaceView kind, the page's draw check may read it */
            At<s32>(page, game::PageKind) = s_SavedKind;
        u8* obj = At<u8*>(page, game::PageViewObj);
        LOG("hud58: player %d's HUD built (view object %p, expected %p, kart %d, kind restored to %d)", v + 5, obj,
            s_ViewObj[v], obj != nullptr ? At<s32>(obj, game::ViewObjKart) : -1, s_SavedKind);
    }

    s32 SlotOverride() { return s_Creating >= 0 ? s_ListIndex[s_Creating] : -1; }

    s32 ColourOverride() {
        /*
         * The game has frames for its four player colours (1 yellow, 2 cyan, 3 coral, 4 green) and the teams' (5, 6: their coin counters are
         * red / blue too, Switch 2's are dark for everyone). Players 5-8 take the nearest player colour; PerFrame tints the frames into red,
         * blue, purple and orange.
         */
        if (s_Creating < 0 || !config::Get().hudcol58)
            return 0;
        static const s32 Frame[4] = { 3, 2, 3, 1 };
        return s_Creating < 4 ? Frame[s_Creating] : 0;
    }

    void OnShow(u8* page, s32 arg) {
        pause::OnShow(page, arg, true);
        if (FrontFollows(page, arg, true))
            return;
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

    PagesSettled::PagesSettled(u8* mgr) {
        if (mgr == nullptr || !On())
            return;
        for (s32 v = 0; v < MaxViews; v++) {
            u8* two[2] = { s_ExtraId[v] != 0 ? ExtraPage(mgr, v) : nullptr, FrontPage(mgr, v) };
            for (s32 i = 0; i < 2; i++)
                if (two[i] != nullptr && At<s32>(two[i], 0x120) == 2) {
                    pages[2 * v + i] = two[i];
                    At<s32>(two[i], 0x120) = 4;
                }
        }
    }
    PagesSettled::~PagesSettled() {
        for (u8* p : pages)
            if (p != nullptr)
                At<s32>(p, 0x120) = 2;
    }

    /*
     * A dialog ("Quit?") opens only when every page above the one with the input is closed; a menu asks once, and with a no nothing ever comes. A page of
     * the mod up there = stuck, so the log says which pages were in the way.
     */
    void OnInputFree(u8* mgr, s32 id, s32 to, bool free) {
        static u64 s_Last[256] = {};
        static u32 s_Lines = 0;
        if (free || static_cast<u32>(id) >= 256 || s_Lines >= 60)
            return;
        u64 now = svcGetSystemTick();
        if (now - s_Last[id] < 5 * 19200000ul)   /* some ask every frame */
            return;
        s_Last[id] = now;
        s_Lines++;
        u8** list = At<u8**>(mgr, 0xB58);
        s32 n = At<s32>(mgr, 0xB50);
        LOG("ui: page %d has open pages above it (up to %d), %d active", id, to, n);
        for (s32 i = 0; list != nullptr && i < n; i++)
            LOG("ui:   [%d] page %u %p state %d flags %x layer %d", i, At<u32>(list[i], game::PageId), list[i], At<s32>(list[i], 0x120), At<u32>(list[i], 0x18C) & 3, At<s32>(list[i], 0x118));
    }

    void OnHide(u8* page, s32 arg) {
        pause::OnShow(page, arg, false);
        if (FrontFollows(page, arg, false))
            return;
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

    namespace {
        bool TeamRace() {
            u8* setup = reinterpret_cast<u8* (*)()>(Base() + 0x86F7BC)();
            return setup != nullptr && setup[0x27] != 0;
        }

        /* picture panes (class vtable 12BF298, name at +0xB8) whose name contains "Frame": vertex colours (+0xE8, 4 corners) = mul */
        void TintFrames(u8* parent, u32 mul, s32 depth) {
            if (parent == nullptr || depth > 5)
                return;
            u8* head = parent + 0x20;
            u8* node = At<u8*>(head, 0);
            s32 guard = 0;
            while (node != nullptr && node != head && guard++ < 64) {
                u8* p = node - 0x08;
                node = At<u8*>(node, 0);
                if (At<uintptr_t>(p, 0) == Base() + game::PicturePaneVtable) {
                    char nm[25] = {};
                    std::memcpy(nm, p + game::PaneName, 24);
                    if (std::strstr(nm, "Frame") != nullptr)
                        for (s32 c = 0; c < 4; c++)
                            At<u32>(p, 0xE8 + c * 4) = mul;
                }
                TintFrames(p, mul, depth + 1);
            }
        }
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
        if (!s_Active[v]) {
            /*
             * The game's calc and draw loops walk the UI manager's active-page array (sorted by +0x118) and never see a page
             * that isn't in it; the scene code adds opened pages by key through 8BD18C(mgr, &key, 1). Done here, on the
             * first live frame, not at setup: run 20 hung while the race loaded with the extra page in the active set.
             */
            s_Active[v] = true;
            s32 key = static_cast<s32>(s_ExtraId[v]);
            Fn<void (*)(u8*, s32*, u32)>(game::UiActivate)(mgr, &key, 1);
            LOG("hud58: player %d's HUD page added to the active pages", v + 5);
            if (FrontPage(mgr, v) != nullptr) {
                key = static_cast<s32>(s_FrontId[v]);
                Fn<void (*)(u8*, s32*, u32)>(game::UiActivate)(mgr, &key, 1);
            }
        }
        /*
         * The rank part caches its racer and rank when the game runs its init (5139 14, a vtable method) once the race
         * is set up; the extra page isn't in the list that does it. Run it when player v+1's part has been initialised.
         */
        {
            u8* rr = At<u8*>(real, 0x1F8);
            u8* re = At<u8*>(extra, 0x1F8);
            if (rr != nullptr && re != nullptr && At<u8*>(rr, 0x198) != nullptr && At<u8*>(re, 0x198) == nullptr) {
                Fn<void (*)(u8*)>(game::RankPartInit)(re);
                LOG("hud58: player %d's rank part initialised (racer %p, rank %d)", v + 5, At<u8*>(re, 0x198), At<s16>(re, 0x1D4));
            }
            /* the number itself appears a moment after GO, like players 1-4's (the game's own update does it) */
        }
        /*
         * Place number colours: the rank part's colour animation has 16 textures (513B20: mode +0x1DC = player 1-4: mode - 1 + 8 for the
         * first three places, + 12 for the rest; 5 / 6, the teams' red / blue: mode - 1 / + 1; 0 gold, 1 silver). Switch 2's players 5 and 6
         * are exactly that red and blue. Players 7 and 8: silver and player 1's yellow, multiplied into violet and orange by the vertex
         * colours of its five pictures (+0x1A8..+0x1C8, 4 corners at +0xE8, linear RGBA bytes).
         */
        {
            static const u8 Mode[4] = { 5, 6, 3, 1 };
            static const u32 Mul[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFF82AFFu, 0xFFFF5DFFu };
            u8* rp = At<u8*>(extra, 0x1F8);
            if (rp != nullptr) {
                if (rp[0x1DC] != Mode[v] && rp[0x1DC] != 0) {
                    rp[0x1DC] = Mode[v];
                    At<s16>(rp, 0x1D6) = -1;   /* last shown rank: makes the part redraw its number with the new mode */
                }
                for (ptrdiff_t po = 0x1A8; po <= 0x1C8; po += 8)
                    if (u8* pic = At<u8*>(rp, po))
                        for (s32 c = 0; c < 4; c++)
                            At<u32>(pic, 0xE8 + c * 4) = Mul[v];
                if (v == 2 && rp[0x1DC] != 0 && At<u8**>(rp, 0x70) != nullptr && At<u32>(rp, 0x68) > 1 && At<u8**>(rp, 0x70)[1] != nullptr)
                    reinterpret_cast<void (*)(f32, u8*, s32)>(Base() + 0x8AD3C4)(1.0f, At<u8**>(rp, 0x70)[1], 0);   /* the silver texture */
            }
        }
        /*
         * Parts the game resets when the race is set up; the extra page isn't in the list that does it, so do it once here.
         * Lap / coin part (page +0x200): it redraws the lap only when it rises above the last one shown (+0xD1, 1 at creation), so lap 1
         * stayed the layout's "0", and the number of laps (+0xD2) stayed 3 on every course.
         * Battle score part (page +0x208, update 514804): it redraws only when the score differs from the last one shown (+0xCC, 0 at
         * creation), so players 5-8 showed the layout's "99" until they scored.
         */
        if (!s_PartsInit[v]) {
            s_PartsInit[v] = true;
            u8* lap = At<u8*>(extra, 0x200);
            if (lap != nullptr && At<uintptr_t>(lap, 0) == Base() + game::LapCoinVtable && At<u8*>(lap, 0xC0) != nullptr && At<u8*>(lap, 0xC8) != nullptr) {
                Fn<void (*)(u8*)>(game::LapCoinReset)(lap);
                LOG("hud58: player %d's lap counter initialised (%d laps)", v + 5, lap[0xD2]);
            }
            u8* bt = At<u8*>(extra, 0x208);
            if (bt != nullptr && At<uintptr_t>(bt, 0) == Base() + game::BtScoreVtable && At<u8*>(bt, 0x70) != nullptr) {
                Fn<void (*)(u8*)>(game::BtScoreInit)(bt);
                LOG("hud58: player %d's battle score part initialised", v + 5);
            }
        }
        /*
         * hudcol58: the frame pictures of the item box and coin / lap parts (names with "Frame": P_Frame_00, P_Slot2_Frame_00 / 01; picture
         * panes, vertex colours +0xE8) are multiplied into players 5-8's colours like the place numbers (ColourOverride: from coral, cyan,
         * coral, yellow). Not in team races: their frames are the teams'.
         */
        if (config::Get().hudcol58 && !TeamRace()) {
            static const u32 Mul[4] = { 0xFF2127FFu, 0xFFDE3011u, 0xFFEE0C77u, 0xFF032DE8u };   /* linear RGBA bytes, little-endian: Switch 2's (238,102,94), (68,112,223), (170,58,231), (229,109,28) over the white ring */
            for (ptrdiff_t po : { 0x1F0, 0x200 })
                if (u8* part = At<u8*>(extra, po)) {
                    u8* lay = At<u8*>(part + 0x30, 0x10);
                    TintFrames(lay != nullptr ? At<u8*>(lay, 0x18) : nullptr, Mul[v], 0);
                }
        }
        /* Run 23 (emulator): the extra page's show request (+0xDD) was never consumed, i.e. the game's per-frame
         * page update (724 5F4) doesn't reach it, so its layout never builds or draws. Run it from here. */
        if (config::Get().hudtest) {
            if (s_Calls[v] == 1 || s_Calls[v] == 200) {
                char a[200], b[200];
                for (s32 k = 0; k < 24; k++) {
                    snprintf(a + k * 2, 3, "%02x", real[0xD8 + k]);
                    snprintf(b + k * 2, 3, "%02x", extra[0xD8 + k]);
                }
                LOG("hud58: page bytes +0xD8..+0xEF real %s extra %s", a, b);
            }
        }
        /*
         * Probe (run 22+): does the game rewrite a root pane's visible flag between our writes (then the pane
         * approach needs a later hook), and what do the panes look like? A line every 30th call while the
         * view is on its kart camera, the first 24 times.
         */
        if ((config::Get().verbose || config::Get().hudtest) && s_RealShown[v] && active && (s_Calls[v]++ % 31) == 0 && s_Calls[v] / 31 < 24) {
            f32* tr = reinterpret_cast<f32*>(realRoot + game::PaneTranslate);
            f32* te = reinterpret_cast<f32*>(extraRoot + game::PaneTranslate);
            LOG("hud58: view %d probe %u: flags seen real %02x (left %02x) extra %02x (left %02x); translate real "
                "(%d,%d) extra (%d,%d); state real %02x %02x %02x extra %02x %02x %02x; draw table %02x / %02x; layout flags "
                "%02x %02x / %02x %02x", v, s_Calls[v] - 1,
                realRoot[game::PaneFlags], s_LastReal[v], extraRoot[game::PaneFlags], s_LastExtra[v],
                static_cast<s32>(tr[0]), static_cast<s32>(tr[1]), static_cast<s32>(te[0]), static_cast<s32>(te[1]),
                real[0xDD], real[0xDE], real[0xE7], extra[0xDD], extra[0xDE], extra[0xE7],
                *DrawTable(mgr, game::RaceViewPageId + v), *DrawTable(mgr, s_ExtraId[v]),
                At<u8*>(real, 0x60)[0xF1], At<u8*>(real, 0x60)[0xF0], At<u8*>(extra, 0x60)[0xF1], At<u8*>(extra, 0x60)[0xF0]);
        }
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
        if (config::Get().hudtest) {
            realOn = false;
            extraOn = true;
        }
        SetPaneVisible(realRoot, realOn);
        s_HidReal[v] = !realOn;
        SetPaneVisible(extraRoot, extraOn);
        s_LastReal[v] = realRoot[game::PaneFlags];
        s_LastExtra[v] = extraRoot[game::PaneFlags];
        return true;
    }

    namespace {
        bool s_Split[MaxViews] = {};
        f32 s_BaseScale[MaxViews][2] = {};   /* the root pane's own scale (2: a 640 x 360 page on the 1280 x 720 layout) */
        u8* s_BaseOf[MaxViews] = {};          /* the root pane s_BaseScale was read from */
    }

    s32 RaceLayerId() {
        u8* mgr = Manager();
        u8* race = PageById(mgr, game::RacePageId);
        if (race == nullptr)
            race = PageById(mgr, game::RacePageIdAlt);
        return race != nullptr ? race[game::PageLayer] : -1;
    }

    s32 ExtraLayerId(s32 v) { (void)v; return RaceLayerId(); }

    namespace {
        /*
         * A cell of the 4 x 2 grid is half as wide as a 4-player quadrant but as tall, so a page fitted into it squeezes every
         * element to half width. The root keeps the fit (positions spread over the cell); each child of the root gets the
         * inverse squeeze (cx, cy) on top of its own scale so elements keep their shape. Base scales are remembered per pane.
         */
        struct Kept { u8* pane; f32 sx, sy; };
        /* eight pages' elements (160 was too few: the item boxes of the last pages kept the squeeze) */
        Kept s_Kept[640];
        s32 s_NKept = 0, s_KeptNext = 0;   /* the walk visits the panes in the same order every frame: the next one is usually the one after the last */

        /* Switch 2's sizes of the item box, place and coins / lap against that rule (frames of xyrQfoJ_hqw 2:30 and 1YMfV90srJQ 0:40) */
        f32 HudSize(u8* pane) {
            const char* name = reinterpret_cast<const char*>(pane + game::PaneName);
            bool four = Extra() > 2;
            if (!config::Get().grid58 || Extra() <= 0)
                return 1.0f;
            if (std::strncmp(name, "N_ItemBoxPos_00", 24) == 0) return four ? 1.17f : 0.885f;
            if (std::strncmp(name, "N_RankPos_00", 24) == 0) return four ? 1.08f : 1.05f;
            if (std::strncmp(name, "N_LapCoinPos_00", 24) == 0) return four ? 1.05f : 1.0f;
            return 1.0f;
        }

        void Unsquish(u8* parent, f32 cx, f32 cy, s32 depth = 0) {
            if (parent == nullptr || depth > 5)
                return;
            u8* head = parent + 0x20;
            u8* node = At<u8*>(head, 0);
            s32 guard = 0;
            while (node != nullptr && node != head && guard++ < 64) {
                u8* p = node - 0x08;
                node = At<u8*>(node, 0);
                /* a container at the parent's origin (the page's full-size groups): go to the elements it places */
                const f32* t = reinterpret_cast<const f32*>(p + game::PaneTranslate);
                u8* first = At<u8*>(p + 0x20, 0);
                if (t[0] > -1.0f && t[0] < 1.0f && t[1] > -1.0f && t[1] < 1.0f && first != nullptr && first != p + 0x20) {
                    Unsquish(p, cx, cy, depth + 1);
                    continue;
                }
                Kept* k = nullptr;
                for (s32 i = 0; i < s_NKept && k == nullptr; i++) {
                    s32 j = (s_KeptNext + i) % s_NKept;
                    if (s_Kept[j].pane == p) {
                        k = &s_Kept[j];
                        s_KeptNext = j + 1;
                    }
                }
                f32* sc = reinterpret_cast<f32*>(p + game::PaneScale);
                if (k == nullptr) {
                    if (s_NKept >= static_cast<s32>(sizeof(s_Kept) / sizeof(s_Kept[0]))) {
                        static bool s_Told = false;
                        if (!s_Told)
                            LOG("hud58: more HUD elements than the shape correction holds");
                        s_Told = true;
                        continue;
                    }
                    k = &s_Kept[s_NKept++];
                    f32 size = HudSize(p);
                    *k = { p, sc[0] * size, sc[1] * size };
                }
                sc[0] = k->sx * cx;
                sc[1] = k->sy * cy;
                p[game::PaneFlags] |= game::PaneMtxDirty;
            }
        }
    }

    u32 s_Recolour = 0;   /* racers whose highlight frame RowHighlight replaced */

    /* racer = index into the racer entries (8ACE28), not a kart index: players 5-8 are the entries of karts 4..7 */
    static s32 KartOfRacer(s32 racer) {
        u8* list = reinterpret_cast<u8* (*)()>(Base() + game::RacerEntries)();
        if (list == nullptr || racer < 0 || static_cast<u32>(racer) >= At<u32>(list, 0x50))
            return -1;
        u8* e = At<u8**>(list, 0x58)[racer];
        return e != nullptr ? At<s32>(e, game::EntryKart) : -1;
    }

    u32 RowHighlight(s32 racer, u32 frame, bool mapIcon) {
        s32 extra = config::g_RequestedPlayers - 4;
        if (racer >= 0 && racer < 32)
            s_Recolour &= ~(1u << racer);
        if (frame != 5 || racer < 0 || extra <= 0)   /* 1-4 players 1-4, 5 a CPU, 6 / 7 team colours (run k) */
            return frame;
        s32 kart = KartOfRacer(racer);
        if (kart < 4 || kart >= 4 + extra || kart >= 8)
            return frame;
        /* The row animation has team frames past the 4 player colours (emulator, run l): 6 red, 7 blue, 8 / 9 another blue / red, and nothing
         * further (10 / 11 repeat them). On the map icons 6 and 7 are Switch 2's players 5 and 6, and the CPUs' white ring is painted by
         * MapIconsTick for 7 and 8. On the results board the team frames have white text, Switch 2's players 5-8 dark text like 1-4: they
         * take player 3's frame and RowsTick paints the bar. */
        if (mapIcon)
            return kart < 6 ? static_cast<u32>(kart + 2) : frame;
        if (racer < 32)
            s_Recolour |= 1u << racer;   /* RowsTick paints the bar (not in team races: their frame isn't 5) */
        return 3;
    }

    /* results board rows (RankingRow::set 5205CC): the racer of each row, for players 7 / 8's colours */
    namespace {
        /* a UI part's page (+0x50) and that page's scene (+0xF0) */
        u8* SceneOf(u8* part) {
            u8* page = At<u8*>(part + 0x30, 0x20);
            return page != nullptr ? At<u8*>(page, 0xF0) : nullptr;
        }
        struct Row { u8* row; uintptr_t vt; s32 racer; u8* scene; };
        Row s_Rows[16] = {};
        u8* FindIn(u8* parent, const char* name, s32 depth) {
            if (parent == nullptr || depth > 6)
                return nullptr;
            u8* head = parent + 0x20;
            u8* node = At<u8*>(head, 0);
            s32 guard = 0;
            while (node != nullptr && node != head && guard++ < 64) {
                u8* p = node - 0x08;
                node = At<u8*>(node, 0);
                if (std::strncmp(reinterpret_cast<const char*>(p + game::PaneName), name, 24) == 0)
                    return p;
                if (u8* f = FindIn(p, name, depth + 1))
                    return f;
            }
            return nullptr;
        }
        /*
         * GridSides' panes: 6 names looked up in 8 players' pages in every step, three of them only in battles (so a race went through each page's
         * whole tree for them). They are kept until the pages go; one player's are looked up again each step, should a page change under them.
         */
        struct Sides { u8* root; u8* pane[6]; };
        Sides s_Sides[8] = {};
        u32 s_SidesStep = 0;

        /* the row's layout root: row +0x30 -> +0x10 layout -> +0x18 root pane (ui::findPane on row +0x30 finds nothing here) */
        u8* RowPane(u8* row, const char* name) {
            u8* lay = At<u8*>(row + 0x30, 0x10);
            return FindIn(lay != nullptr ? At<u8*>(lay, 0x18) : nullptr, name, 0);
        }
    }

    void AfterRowSet(u8* row, s32 racer) {
        if (row == nullptr)
            return;
        s32 free = -1;
        for (s32 i = 0; i < 16; i++) {
            if (s_Rows[i].row == row) { free = i; break; }
            if (free < 0 && (s_Rows[i].row == nullptr || At<uintptr_t>(s_Rows[i].row, 0) != s_Rows[i].vt)) free = i;
        }
        if (free < 0)
            free = 0;
        s_Rows[free] = { row, At<uintptr_t>(row, 0), racer, SceneOf(row) };
    }

    namespace {
        struct MapIcon { u8* icon; uintptr_t vt; u8* scene; };
        MapIcon s_MapIcons[4] = {};
    }

    void AfterMapIconReset(u8* icon) {
        s32 k = At<s32>(icon, 0xB4) - 4;
        if (k < 0 || k >= 4 || k >= config::g_RequestedPlayers - 4 || At<u8*>(icon, 0xE0) == nullptr)
            return;
        s_MapIcons[k] = { icon, At<uintptr_t>(icon, 0), SceneOf(icon) };
        reinterpret_cast<void (*)(u8*, u32)>(Base() + 0x8ADE74)(At<u8*>(icon, 0xE0), 1);   /* Pane::setVisible, as 50A644 for a human */
    }

    /*
     * A UI scene closes its pages: what RowsTick repaints every frame goes with it. The memory is given to the next race's scenes and layouts, and the
     * old row's class pointer can still be there (a crash in the load of the next race, automatic test 8).
     */
    void OnSceneClose(u8* scene) {
        s32 rows = 0, icons = 0;
        std::memset(s_Sides, 0, sizeof(s_Sides));
        for (auto& r : s_Rows)
            if (r.row != nullptr && (r.scene == scene || r.scene == nullptr)) {
                r = {};
                rows++;
            }
        for (auto& m : s_MapIcons)
            if (m.icon != nullptr && (m.scene == scene || m.scene == nullptr)) {
                m = {};
                icons++;
            }
        bool race = s_RacePage != nullptr && At<u8*>(s_RacePage, 0xF0) == scene;
        if (race)
            s_RacePage = nullptr;
        if (rows + icons > 0 || race)
            LOG("hud58: UI scene %p closes: %d result rows, %d map icons%s forgotten", scene, rows, icons, race ? ", the race page" : "");
    }

    void AfterMapParams(u8* page) {
        if (Extra() <= 0 || !On() || !config::Get().grid58)
            return;
        for (ptrdiff_t o : { 0x338, 0x33C, 0x340, 0x344 })
            At<f32>(page, o) *= 2.0f / 3.0f;
    }

    void MapIconsTick() {
        if (!config::Get().hudcol58 || TeamRace())
            return;
        for (s32 k = 2; k < 4; k++) {
            const MapIcon& m = s_MapIcons[k];
            if (m.icon == nullptr || At<uintptr_t>(m.icon, 0) != m.vt || At<s32>(m.icon, 0xB4) != 4 + k)
                continue;
            u8* bg = At<u8*>(m.icon, 0xE0);
            if (bg != nullptr && At<uintptr_t>(bg, 0) == Base() + game::PicturePaneVtable)   /* vertex colours */
                for (s32 c = 0; c < 4; c++)
                    At<u32>(bg, 0xE8 + 4 * c) = k == 2 ? 0xFFBE0251u : 0xFF0845C2u;
        }
    }

    /* slotprobe: does every player's item box show what the player holds? Logs each change, and each disagreement that lasts half a second. */
    static u32 s_Disagreements = 0;
    u32 SlotDisagreements() { return s_Disagreements; }

    s32 ExtraPagesUp() {
        s32 n = 0;
        for (s32 v = 0; v < Extra() && v < 4; v++) {
            u8* page = ExtraPage(Manager(), v);
            u8* root = page != nullptr ? RootPane(s_ViewObj[v]) : nullptr;
            n += root != nullptr && (root[game::PaneFlags] & 1) != 0;
        }
        return n;
    }

    static void SlotProbe() {
        static s32 s_Was[8], s_Bad[8];
        u8* mgr = Manager();
        for (s32 p = 0; p < 4 + Extra() && p < 8; p++) {
            u8* page = p < 4 ? PageById(mgr, game::RaceViewPageId + p) : ExtraPage(mgr, p - 4);
            u8* part = page != nullptr ? At<u8*>(page, 0x1F0) : nullptr;
            u8* owner = part != nullptr ? At<u8*>(part, 0xB8) : nullptr;
            u8* lay = part != nullptr ? At<u8*>(part + 0x30, 0x10) : nullptr;
            u8* root = lay != nullptr ? At<u8*>(lay, 0x18) : nullptr;
            if (owner == nullptr || root == nullptr || At<u8*>(owner, 0x60) == nullptr || At<u8*>(owner, 0x68) == nullptr)
                continue;
            auto empty = reinterpret_cast<bool (*)(u8*, u32)>(Base() + 0x41088);
            s32 cur = At<s32>(part, 0x1F8) & 1;
            bool has = !empty(owner, 0) || !empty(owner, 1), shown = (root[game::PaneFlags] & 1) != 0;
            bool slot = At<s32>(part, 0x200) != 0 || At<s32>(part, 0x204) != 0;
            bool agree = has == (shown && slot) && (!has || ((At<s32>(part, 0x200) != 0) == !empty(owner, cur)));
            s32 now = 1 | has << 1 | shown << 2 | slot << 3 | (At<s32>(owner, game::ItemOwnerKart) & 15) << 4
                | (At<s32>(At<u8*>(owner, 0x60 + 8 * cur), 200) & 63) << 8 | !empty(owner, cur) << 14 | !empty(owner, cur ^ 1) << 15;
            s_Bad[p] = agree ? 0 : s_Bad[p] + 1;
            if (s_Bad[p] == 30 && !share::Finished(p))
                s_Disagreements++;
            if ((config::Get().slotprobe && now != s_Was[p]) || s_Bad[p] == 30)
                LOG("slotprobe: player %d (kart %d): holds %d (slots %d %d, item %d), box shown %d, states %d %d, root alpha %d%s", p + 1,
                    At<s32>(owner, game::ItemOwnerKart), has, !empty(owner, cur), !empty(owner, cur ^ 1), At<s32>(At<u8*>(owner, 0x60 + 8 * cur), 200),
                    shown, At<s32>(part, 0x200), At<s32>(part, 0x204), root[0x59], s_Bad[p] == 30 ? "  DISAGREE" : "");
            s_Was[p] = now;
        }
    }

    void RowsTick() {
        MapIconsTick();
        if ((config::Get().slotprobe || hwtest::Active()) && s_RacePage != nullptr && s_Active[0] && s_RealShown[0])   /* not while the race loads: the pages aren't built */
            SlotProbe();
        for (auto& r : s_Rows) {
            if (r.row == nullptr || At<uintptr_t>(r.row, 0) != r.vt)
                continue;
            /*
             * Players 5-8: the bar is the window pane W_BG_00, whose four vertex colours (+0xF0, RGBA bytes, top two lighter, alpha
             * 0xDC) the highlight animation writes each frame (player 3's coral ff6464 / ff1e1e, yellow ffff00 / ffaa00 ...): written over
             * with Switch 2's colours after the scene's update.
             */
            s32 kart = KartOfRacer(r.racer);
            if (kart < 4 || kart > 7 || kart - 4 >= config::g_RequestedPlayers - 4 || r.racer >= 32 || (s_Recolour & (1u << r.racer)) == 0)
                continue;
            if (u8* bar = RowPane(r.row, "W_BG_00")) {
                static const u32 Top[4] = { 0xDC1823D8u, 0xDCC63912u, 0xDCDE126Eu, 0xDC0430C7u };   /* linear light; from xyrQfoJ_hqw 4:22 */
                static const u32 Bottom[4] = { 0xDC0608CFu, 0xDCB71D18u, 0xDCC00343u, 0xDC0415B1u };
                At<u32>(bar, 0xF0) = At<u32>(bar, 0xF4) = Top[kart - 4];
                At<u32>(bar, 0xF8) = At<u32>(bar, 0xFC) = Bottom[kart - 4];
            }
        }
    }

    void ForgetUnsquish() {
        s_NKept = s_KeptNext = 0;
        std::memset(s_Sides, 0, sizeof(s_Sides));
    }

    u8 BtMessageSide(u8* part, u8 left) {
        for (const auto& e : s_BtSide)
            if (e.part == part && part != nullptr)
                return e.left;
        return left;
    }

    bool Split(s32 v, bool active, const f32 (&extra)[4]) {
        if (v < 0 || v >= MaxViews)
            return false;
        bool on = PerFrame(v, 0, true, active);
        u8* extraRoot = RootPane(s_ViewObj[v]);
        if (!on || extraRoot == nullptr) {
            s_Split[v] = false;
            return false;
        }
        f32* t = reinterpret_cast<f32*>(extraRoot + game::PaneTranslate);
        f32* sc = reinterpret_cast<f32*>(extraRoot + game::PaneScale);
        if (s_BaseOf[v] != extraRoot) {
            s_BaseOf[v] = extraRoot;
            s_BaseScale[v][0] = sc[0];
            s_BaseScale[v][1] = sc[1];
        }
        if (!s_Split[v]) {
            if (s_Logged++ < 24)
                LOG("hud58: view %d: player %d's HUD scale %.2f x %.2f at %.0f %.0f", v, v + 5, extra[0], extra[1], extra[2], extra[3]);
        }
        SetPaneVisible(extraRoot, true);
        sc[0] = s_BaseScale[v][0] * extra[0];
        sc[1] = s_BaseScale[v][1] * extra[1];
        t[0] = extra[2];
        t[1] = extra[3];
        extraRoot[game::PaneFlags] |= game::PaneMtxDirty;   /* the pane's setters set it; without it the global matrix keeps the old values */
        /* element size: the smaller of the two axis fits, 1.2x (the cells' HUD stays readable) */
        f32 nx = extra[0] * 2.0f, ny = extra[1] * 2.0f;
        f32 f = (nx < ny ? nx : ny) * 1.2f;
        if (nx > 0.0f && ny > 0.0f) {
            Unsquish(extraRoot, f / nx, f / ny);
            Unsquish(RootPane(s_RealObj[v]), f / nx, f / ny);
            f32 fit = nx < ny ? nx : ny;
            PlaceFront(s_ViewObj[v], fit * 0.5f, fit * 0.5f, &extra[2]);
            PlaceFront(s_RealObj[v], fit / nx, fit / ny);
        }
        s_Split[v] = true;
        return true;
    }

    void KeepShape(s32 v, f32 nx, f32 ny) {
        if (v < 0 || v >= MaxViews || nx <= 0.0f || ny <= 0.0f)
            return;
        /* the same element size rule as Split: the smaller axis fit, 1.2x */
        f32 f = (nx < ny ? nx : ny) * 1.2f;
        Unsquish(RootPane(s_ViewObj[v]), f / nx, f / ny);
        Unsquish(RootPane(s_RealObj[v]), f / nx, f / ny);
        f32 fit = nx < ny ? nx : ny;
        PlaceFront(s_ViewObj[v], fit / nx, fit / ny);
        PlaceFront(s_RealObj[v], fit / nx, fit / ny);
    }

    s32 ItemBoxOnRight(s32 kart) {
        s32 players = 4 + Extra(), cols = players <= 6 ? 3 : 4;
        if (!On() || !config::Get().grid58 || kart < 0 || kart >= players)
            return -1;
        f32 indent = kart >= cols && !share::SpareCell() ? 0.5f * static_cast<f32>(2 * cols - players) : 0.0f;
        return cols == 4 && static_cast<f32>(kart % cols) + 0.5f + indent > 2.0f ? 1 : 0;
    }

    void GridSides(s32 cols, s32 players, bool spare) {
        /*
         * Switch 2's HUD sides (TARGET-LAYOUT.md, 8-player footage xyrQfoJ_hqw / 5-player 1YMfV90srJQ): 4 columns: item box, place and coins / lap
         * on the cell's side towards the screen's edge (left in columns 1-2, right in 3-4: frame 2:45); 3 columns: item box top left, place
         * bottom right, coins / lap bottom left. The game's quadrant HUDs put all three on the quadrant's outer side (players 1 / 3 left, 2 / 4 right), so
         * players 2, 3, 6, 7 (4 columns) and the right column's coins had them the other way. Each RaceView page holds them in position
         * panes (N_ItemBoxPos_00 x -218 / 218, N_RankPos_00 -235 / 235, N_LapCoinPos_00 -201 / 223 in the left / right quadrant pages).
         */
        u8* mgr = Manager();
        if (mgr == nullptr || cols < 3)
            return;
        s_SidesStep++;
        f32 cw = 1.0f / static_cast<f32>(cols);
        f32 indent = (!spare && players < 2 * cols) ? cw * 0.5f * static_cast<f32>(2 * cols - players) : 0.0f;
        /* every player's view object (players 1-4's and hud58's for 5-8, kart = player - 1) has its page's layout root */
        u8* race = PageById(mgr, game::RacePageId);
        if (race == nullptr)
            race = PageById(mgr, game::RacePageIdAlt);
        if (race == nullptr)
            return;
        s32 n = At<s32>(race, game::RacePageViews);
        u8** objs = At<u8**>(race, game::RacePageViews + 8);
        for (s32 o = 0; o < 4 + MaxViews; o++) {
            /* players 1-4 from the race page's list, 5-8 hud58's own objects */
            u8* obj = o < 4 ? (o < n && objs != nullptr ? objs[o] : nullptr) : s_ViewObj[o - 4];
            s32 p = obj != nullptr ? At<s32>(obj, game::ViewObjKart) : -1;
            if (o < 4 && p >= 4)
                continue;
            u8* root = RootPane(obj);
            if (p < 0 || p >= players || p >= 8 || root == nullptr)
                continue;
            s32 row = p / cols, i = p % cols;
            f32 centre = (row == 1 ? indent : 0.0f) + (static_cast<f32>(i) + 0.5f) * cw;
            pause::SetCell(p, (centre - 0.5f) * 1280.0f);
            bool right = centre > 0.5f;
            bool outer = cols == 4 && right;
            /* the first three measured on Switch 2 frames (HudSize has their sizes); y 0 = as the game has it */
            bool four = cols == 4;
            struct { const char* name; f32 x, y; } set[] = {
                { "N_ItemBoxPos_00", four ? (outer ? 189.0f : -189.0f) : -205.0f, four ? 130.9f : 126.4f },
                { "N_RankPos_00", four ? (right ? 219.0f : -219.0f) : 218.0f, four ? -121.6f : -129.5f },
                { "N_LapCoinPos_00", four ? (outer ? 181.0f : -184.0f) : -182.6f, four ? -159.0f : -144.0f },
                /* battles (players 2 and 3's scores were behind the minimap); no Switch 2 battle footage to compare with */
                { "N_BtScore_MlTeamPos_00", outer ? 235.0f : -235.0f, 0.0f },
                { "L_BtCoinCount_00", outer ? 258.0f : -258.0f, 0.0f },
                { "L_BtKeidoroCoin_00", outer ? 294.0f : -201.0f, 0.0f },
            };
            /*
             * Split / KeepShape correct the pairs (player k and k + 4). With 5-7 players some of players 1-4 have no partner; their HUD kept the
             * squeeze of the narrow cell (7 players: player 4's, 6: 3-4's, 5: 2-4's). Same rule: the smaller axis fit, 1.2x.
             */
            if (p < 4 && p >= players - 4) {
                f32 nx = cw * 2.0f, ny = 1.0f, f = (nx < ny ? nx : ny) * 1.2f;   /* the cell against the quadrant the page is laid out for */
                Unsquish(root, f / nx, f / ny);
                PlaceFront(obj, (nx < ny ? nx : ny) / nx, (nx < ny ? nx : ny) / ny);
            }
            /* the battle score's message ("You hit ...") has a pane on each side of the number: the one towards the cell's middle */
            u8* page = p < 4 ? PageById(mgr, game::RaceViewPageId + static_cast<u32>(p)) : ExtraPage(mgr, p - 4);
            u8* bt = page != nullptr ? At<u8*>(page, 0x208) : nullptr;
            if (bt != nullptr && At<uintptr_t>(bt, 0) == Base() + game::BtScoreVtable)
                s_BtSide[p] = { bt, !outer };
            else
                s_BtSide[p] = {};
            static u32 s_Logs = 0;
            if (s_Logs++ < 8)
                LOG("grid58: player %d's HUD (view object %p) root %p (%s): item %p rank %p coins %p", p + 1, obj, root, right ? "right" : "left",
                    FindIn(root, set[0].name, 0), FindIn(root, set[1].name, 0), FindIn(root, set[2].name, 0));
            Sides& kept = s_Sides[p];
            if (kept.root != root || s_SidesStep % 8 == static_cast<u32>(p)) {
                kept.root = root;
                for (s32 i = 0; i < 6; i++)
                    kept.pane[i] = FindIn(root, set[i].name, 0);
            }
            for (auto& e : set) {
                u8* pane = kept.pane[&e - set];
                if (pane == nullptr)
                    continue;
                f32* t = reinterpret_cast<f32*>(pane + game::PaneTranslate);
                if (t[0] != e.x || (e.y != 0.0f && t[1] != e.y)) {
                    t[0] = e.x;
                    if (e.y != 0.0f)
                        t[1] = e.y;
                    pane[game::PaneFlags] |= game::PaneMtxDirty;
                }
            }
        }
    }

    void GridDividers(s32 cols, s32 players) {
        static u8* s_Page = nullptr;
        static u8* s_Pane[2] = {};
        if (players >= 8)
            return;   /* 4 x 2 full: the 4-way vertical divider is the border between columns 2 and 3 */
        u8* mgr = Manager();
        u8* page = PageById(mgr, game::RacePageId);
        if (page == nullptr)
            page = PageById(mgr, game::RacePageIdAlt);
        if (page == nullptr || At<u8*>(page, game::RacePageRoot) == nullptr)
            return;
        /* Looked up every frame: a later race's page may reuse this one's address. */
        auto find = [&](const char* name) -> u8* {
            struct SafeString { uintptr_t vtable; const char* str; } n {
                *reinterpret_cast<uintptr_t*>(Base() + game::SafeStringVtableGot) + 0x10, name };
            return Fn<u8* (*)(u8*, SafeString*)>(game::FindPane)(At<u8*>(page, game::RacePageRoot) + 0x30, &n);
        };
        u8* py = find("P_Partition_y");   /* the 2 x 720 vertical divider */
        u8* px = find("P_Partition_x");   /* the 1280 x 2 horizontal divider */
        if (py == nullptr || px == nullptr)
            return;
        if (page != s_Page || py != s_Pane[0] || px != s_Pane[1]) {
            s_Page = page;
            s_Pane[0] = py;
            s_Pane[1] = px;
            LOG("grid58: dividers P_Partition_y %p, P_Partition_x %p, %d players: %s", py, px, players,
                (players == 5 || players == 7) ? "both become black fillers beside the centred bottom row" : "vertical one hidden");
        }
        if ((players != 5 && players != 7) || share::SpareCell()) {
            py[game::PaneFlags] &= ~1;   /* 6 players: the vertical divider would cut through the middle column */
            return;   /* spare58: every cell is drawn (the spare one by the leader camera), nothing to black out */
        }
        /*
         * 5 / 7 players: the bottom row is centred, leaving half a cell empty on each side, where the screen keeps whatever
         * the loading screen left (the layers only draw their own cells). The two divider panes are plain black quads (layout
         * space 1280 x 720, origin in the centre, y up): stretched over those two rectangles they paint them black. The
         * horizontal divider between the rows goes with it.
         */
        f32 w = 1280.0f * 0.5f * (2 * cols - players) / static_cast<f32>(cols);
        f32 h = 360.0f;
        f32 cx = 640.0f - w * 0.5f;
        u8* panes[2] = { py, px };
        f32 xs[2] = { -cx, cx };
        for (s32 k = 0; k < 2; k++) {
            f32* t = reinterpret_cast<f32*>(panes[k] + game::PaneTranslate);
            f32* sz = reinterpret_cast<f32*>(panes[k] + game::PaneSize);
            t[0] = xs[k];
            t[1] = -180.0f;
            sz[0] = w;
            sz[1] = h;
            panes[k][game::PaneFlags] |= 1;
        }
    }
}
