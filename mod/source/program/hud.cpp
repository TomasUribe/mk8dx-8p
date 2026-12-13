#include "hud.hpp"
#include "selscreen.hpp"

#include <cstring>

#include "config.hpp"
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

    void ForgetUnsquish();

    void AfterViewList(u8* racePage) {
        ForgetUnsquish();
        for (s32 v = 0; v < MaxViews; v++) {
            s_ViewObj[v] = nullptr;
            s_ListIndex[v] = -1;
            s_RealShown[v] = false;
            s_Active[v] = false;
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
            At<s32>(entry, game::ViewEntryTarget) = drive::ExtraKart(v);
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
        if (config::Get().sel8)
            selscreen::ForgetPages();   /* the select screen copies' ids (and the menu's pages with them) are gone */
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
            LOG("hud58: player %d's HUD page %p (id %u, layer %d; player %d's page %p, layer %d, shown %d; %u ids skipped)",
                v + 5, extra, sid, layer, v + 1, real, real[game::PageLayer], s_RealShown[v], taken);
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
        if (!config::Get().hudtest)   /* hudtest: keep the RaceView kind, the page's draw check may read it */
            At<s32>(page, game::PageKind) = s_SavedKind;
        u8* obj = At<u8*>(page, game::PageViewObj);
        LOG("hud58: player %d's HUD built (view object %p, expected %p, kart %d, kind restored to %d)", v + 5, obj,
            s_ViewObj[v], obj != nullptr ? At<s32>(obj, game::ViewObjKart) : -1, s_SavedKind);
    }

    s32 SlotOverride() { return s_Creating >= 0 ? s_ListIndex[s_Creating] : -1; }

    s32 ColourOverride() {
        /* The game's own colours for players 1-4 are yellow, cyan, coral, green; the team frames are red (5) and blue (6): exactly Switch 2's
         * players 5 and 6. Players 7 and 8 (purple, orange) have no frame to borrow and keep their partner's. */
        if (s_Creating < 0 || !config::Get().hudcol58)
            return 0;
        static const s32 Frame[4] = { 5, 6, 0, 1 };   /* red, blue; player 7 keeps player 3's coral; player 8 starts from yellow (both tinted) */
        return s_Creating < 4 ? Frame[s_Creating] : 0;
    }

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

    namespace {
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
                /* Its init only shows the part and enters state 1 when the race scene doesn't exist yet (513B20's tail);
                 * do what that tail does (show the pane, play the in animation, state 1). */
                if (At<s32>(re, 0x1D8) == 0 && At<u8**>(re, 0x70) != nullptr && *At<u8**>(re, 0x70) != nullptr) {
                    Fn<void (*)(u8*, s32)>(game::PartSetVisible)(re + 0x30, 1);
                    re[0xA8] = 1;
                    Fn<void (*)(f32, u8*, s32)>(game::AnimSetFrame)(1.0f, *At<u8**>(re, 0x70), 0);
                    At<s32>(re, 0x1D8) = 1;
                    re[0x1E0] = 0;
                }
                LOG("hud58: player %d's rank part initialised (racer %p, rank %d)", v + 5, At<u8*>(re, 0x198), At<s16>(re, 0x1D4));
            }
        }
        /*
         * Place number colours: the rank part's colour animation picks per-player textures (frame mode - 1 + 8 / 12, 513B20; mode
         * +0x1DC = player 1-4), so player v+5's part starts from the closest of players 1-4's textures and its five pictures
         * (+0x1A8..+0x1C8) multiply it into the Switch 2 colour with their vertex colours (+0xE8, 4 corners RGBA).
         */
        {
            static const u8 Mode[4] = { 3, 2, 3, 1 };   /* coral -> red, cyan -> blue, coral -> purple, yellow -> orange */
            static const u32 Mul[4] = { 0xFF7378EEu, 0xFFFF8CFFu, 0xFFFF4D8Cu, 0xFFFF9FF5u };   /* RGBA bytes, little-endian */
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
            }
        }
        {
            static u32 s_Seen = 0;
            if (v == 0 && (s_Seen++ % 240) == 0 && s_Seen < 1500) {
                u8* rr = At<u8*>(real, 0x1F8);
                u8* re = At<u8*>(extra, 0x1F8);
                LOG("hud58: rank parts real %p extra %p: kart %d / %d, racer %p / %p, rank %d / %d, last %d / %d, +0x1D8 %d / %d, "
                    "+0x1E0 %02x / %02x +0x1E1 %02x / %02x", rr, re, At<s32>(rr, 0x1D0), At<s32>(re, 0x1D0),
                    At<u8*>(rr, 0x198), At<u8*>(re, 0x198), At<s16>(rr, 0x1D4), At<s16>(re, 0x1D4), At<s16>(rr, 0x1D6),
                    At<s16>(re, 0x1D6), At<s32>(rr, 0x1D8), At<s32>(re, 0x1D8), rr[0x1E0], re[0x1E0], rr[0x1E1], re[0x1E1]);
            }
        }
        /*
         * Battle score part (RaceView page +0x208, update 514804): it redraws its number only when the score differs from the last one
         * shown (+0xCC, 0 at creation), and its init (514694, vtable +0x50) that draws the first "0" isn't run for the extra page: players
         * 5-8 showed the layout's "99" until they scored (emulator, Balloon Battle). Run the init once.
         */
        {
            static u8* s_BtInit[MaxViews] = {};
            u8* eb = At<u8*>(extra, 0x208);
            if (eb != nullptr && s_BtInit[v] != eb && At<uintptr_t>(eb, 0) == Base() + game::BtScoreVtable && At<u8*>(eb, 0x70) != nullptr) {
                s_BtInit[v] = eb;
                Fn<void (*)(u8*)>(game::BtScoreInit)(eb);
                LOG("hud58: player %d's battle score part initialised", v + 5);
            }
        }
        /*
         * hudcol58, players 7 and 8: the item box and coin / lap parts have no purple / orange frame. Player 7 keeps player 3's coral
         * frame and player 8 gets player 1's yellow one (ColourOverride); their frame pictures (names with "Frame": P_Frame_00,
         * P_Slot2_Frame_00 / 01; picture panes, vertex colours +0xE8) are multiplied into purple / orange like the place numbers.
         */
        if (config::Get().hudcol58 && v >= 2) {
            static const u32 Mul[2] = { 0xFFFF4D8Cu, 0xFF3FA0FFu };   /* RGBA bytes, little-endian: purple, orange */
            for (ptrdiff_t po : { 0x1F0, 0x200 })
                if (u8* part = At<u8*>(extra, po)) {
                    u8* lay = At<u8*>(part + 0x30, 0x10);
                    TintFrames(lay != nullptr ? At<u8*>(lay, 0x18) : nullptr, Mul[v - 2], 0);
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
        if (s_RealShown[v] && active && (s_Calls[v]++ % 31) == 0 && s_Calls[v] / 31 < 24) {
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
        Kept s_Kept[160];
        s32 s_NKept = 0;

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
                for (s32 i = 0; i < s_NKept && k == nullptr; i++)
                    if (s_Kept[i].pane == p) k = &s_Kept[i];
                f32* sc = reinterpret_cast<f32*>(p + game::PaneScale);
                if (k == nullptr) {
                    if (s_NKept >= 160)
                        continue;
                    k = &s_Kept[s_NKept++];
                    *k = { p, sc[0], sc[1] };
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

    u32 RowHighlight(s32 racer, u32 frame) {
        s32 extra = config::g_RequestedPlayers - 4;
        if (racer >= 0 && racer < 32)
            s_Recolour &= ~(1u << racer);
        if (frame != 5 || racer < 0 || extra <= 0)   /* 1-4 players 1-4, 5 a CPU, 6 / 7 team colours (run k) */
            return frame;
        s32 kart = KartOfRacer(racer);
        if (kart < 4 || kart >= 4 + extra || kart >= 8)
            return frame;
        /* The row animation has team frames past the 4 player colours (emulator, run l): 6 red, 7 blue (Switch 2's players 5 and 6), 8 / 9
         * another blue / red, and nothing further (10 / 11 repeat them). Players 7 and 8 (purple, orange on Switch 2) take player 3's coral
         * and player 1's yellow, and RowsTick multiplies their bar (P_Base_00, vertex colours white otherwise) into purple / orange. */
        static const u32 Frame[4] = {6, 7, 3, 1};
        if (racer < 32)
            s_Recolour |= 1u << racer;   /* players 7 / 8: RowsTick paints the bar (not in team races: their frame isn't 5) */
        return Frame[kart - 4];
    }

    /* results board rows (RankingRow::set 5205CC): the racer of each row, for players 7 / 8's colours */
    namespace {
        struct Row { u8* row; uintptr_t vt; s32 racer; };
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
        s_Rows[free] = { row, At<uintptr_t>(row, 0), racer };
    }

    void RowsTick() {
        for (auto& r : s_Rows) {
            if (r.row == nullptr || At<uintptr_t>(r.row, 0) != r.vt)
                continue;
            /*
             * Players 7 / 8: the bar is the window pane W_BG_00, whose four vertex colours (+0xF0, RGBA bytes, top two lighter, alpha
             * 0xDC) the highlight animation writes each frame (player 3's coral ff6464 / ff1e1e, yellow ffff00 / ffaa00 ...): written over
             * with purple / orange after the scene's update.
             */
            s32 kart = KartOfRacer(r.racer);
            if ((kart != 6 && kart != 7) || kart - 4 >= config::g_RequestedPlayers - 4 || r.racer >= 32 || (s_Recolour & (1u << r.racer)) == 0)
                continue;
            if (u8* bar = RowPane(r.row, "W_BG_00")) {
                static const u32 Top[2] = { 0xDCFF50B4u, 0xDC32A0FFu }, Bottom[2] = { 0xDCC81E78u, 0xDC0064E6u };
                At<u32>(bar, 0xF0) = At<u32>(bar, 0xF4) = Top[kart - 6];
                At<u32>(bar, 0xF8) = At<u32>(bar, 0xFC) = Bottom[kart - 6];
            }
        }
    }

    void ForgetUnsquish() { s_NKept = 0; }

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
    }

    void GridSides(s32 cols, s32 players, bool spare) {
        /*
         * Switch 2's HUD sides (TARGET-LAYOUT.md, 8-player footage xyrQfoJ_hqw / 5-player 1YMfV90srJQ): coins and lap bottom left in every
         * cell; 3 columns: item box top left, place bottom right; 4 columns: item box and place on the screen's outer side (left in columns
         * 1-2, right in 3-4). The game's quadrant HUDs put all three on the quadrant's outer side (players 1 / 3 left, 2 / 4 right), so
         * players 2, 3, 6, 7 (4 columns) and the right column's coins had them the other way. Each RaceView page holds them in position
         * panes (N_ItemBoxPos_00 x -218 / 218, N_RankPos_00 -235 / 235, N_LapCoinPos_00 -201 / 223 in the left / right quadrant pages).
         */
        u8* mgr = Manager();
        if (mgr == nullptr || cols < 3)
            return;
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
            /* players 1-4 from the race page's list, 5-8 hud58's own objects (the list didn't hold player 8's: emulator, 8 players) */
            u8* obj = o < 4 ? (o < n && objs != nullptr ? objs[o] : nullptr) : s_ViewObj[o - 4];
            s32 p = obj != nullptr ? At<s32>(obj, game::ViewObjKart) : -1;
            if (o < 4 && p >= 4)
                continue;
            u8* root = RootPane(obj);
            if (p < 0 || p >= players || p >= 8 || root == nullptr)
                continue;
            s32 row = p / cols, i = p % cols;
            f32 centre = (row == 1 ? indent : 0.0f) + (static_cast<f32>(i) + 0.5f) * cw;
            bool right = centre > 0.5f;
            struct { const char* name; f32 x; } set[3] = {
                { "N_ItemBoxPos_00", (cols == 4 && right) ? 218.0f : -218.0f },
                { "N_RankPos_00", (cols == 3 || right) ? 235.0f : -235.0f },
                { "N_LapCoinPos_00", -201.0f },
            };
            static u32 s_Logs = 0;
            if (s_Logs++ < 8)
                LOG("grid58: player %d's HUD (view object %p) root %p (%s): item %p rank %p coins %p", p + 1, obj, root, right ? "right" : "left",
                    FindIn(root, set[0].name, 0), FindIn(root, set[1].name, 0), FindIn(root, set[2].name, 0));
            for (auto& e : set) {
                u8* pane = FindIn(root, e.name, 0);
                if (pane == nullptr)
                    continue;
                f32* t = reinterpret_cast<f32*>(pane + game::PaneTranslate);
                if (t[0] != e.x) {
                    t[0] = e.x;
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
