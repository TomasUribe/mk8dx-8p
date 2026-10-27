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
         * Page ids a one-console race never opens (Local_LobbySelect, Local_LobbyCameraWait, Local_LobbyWait,
         * TrialTitle): the extra RaceView pages. Right below RaceView0 (101), so the scene's opened-id range
         * (scene+0x20 / +0x24, widened by openPage) grows only by these.
         */
        constexpr u32 SpareId = 97;
        constexpr s32 MaxViews = 4;
        constexpr s32 ListCap = 5 + MaxViews;
        constexpr u8 NotDrawn = 0xFF;

        u8* s_ViewObj[MaxViews] = {};
        s32 s_ListIndex[MaxViews] = { -1, -1, -1, -1 };
        bool s_RealShown[MaxViews] = {};
        bool s_HidReal[MaxViews] = {};
        s32 s_ShowArg[MaxViews] = {};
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

        /* The view a RaceView page (real 0x65+v or extra SpareId+v) belongs to, else -1. */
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
        for (s32 v = 0; v < MaxViews; v++) {
            if (s_ViewObj[v] == nullptr)
                continue;
            u32 rid = game::RaceViewPageId + v, sid = SpareId + v;
            u8* real = PageById(mgr, rid);
            if (real == nullptr || sid >= At<u32>(mgr, 0x28) || PageById(mgr, sid) != nullptr) {
                LOG("hud58: can't add player %d's HUD (real page %p, spare page %p)", v + 5, real, PageById(mgr, sid));
                continue;
            }
            At<u64>(reg, 8 + sid * 8) = At<u64>(reg, 8 + rid * 8);
            At<u64>(reg, 0x448 + sid * 8) = At<u64>(reg, 0x448 + rid * 8);
            s32 id = static_cast<s32>(sid);
            open(scene, &id, real[game::PageLayer]);
            u8* extra = PageById(mgr, sid);
            u8* t = DrawTable(mgr, sid);
            if (extra != nullptr && t != nullptr)
                *t = NotDrawn;   /* drawn only when PerFrame says so */
            LOG("hud58: player %d's HUD page %p (id %u, layer %d; player %d's page %p, shown %d)", v + 5, extra, sid,
                real[game::PageLayer], v + 1, real, s_RealShown[v]);
            if (extra != nullptr && s_RealShown[v])
                Fn<void (*)(u8*, s32)>(game::PageShow)(extra, s_ShowArg[v]);
        }
    }

    s32 BeforeCreate(u8* page) {
        u32 id = At<u32>(page, game::PageId);
        if (id < SpareId || id >= SpareId + MaxViews || s_ViewObj[id - SpareId] == nullptr)
            return -1;
        s32 v = static_cast<s32>(id - SpareId);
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
        u8* extra = PageById(Manager(), SpareId + v);
        if (extra != nullptr)
            Fn<void (*)(u8*, s32)>(game::PageShow)(extra, arg);
        if (s_Logged++ < 16)
            LOG("hud58: player %d's HUD shown (%d); player %d's follows", v + 1, arg, v + 5);
    }

    void OnHide(u8* page, s32 arg) {
        s32 v = RealView(page);
        if (v < 0 || v >= MaxViews || s_ViewObj[v] == nullptr || !On())
            return;
        s_RealShown[v] = false;
        s_HidReal[v] = false;
        u8* extra = PageById(Manager(), SpareId + v);
        if (extra != nullptr)
            Fn<void (*)(u8*, s32)>(game::PageHide)(extra, arg);
        if (s_Logged++ < 16)
            LOG("hud58: player %d's HUD hidden (%d); player %d's follows", v + 1, arg, v + 5);
    }

    bool PerFrame(s32 v, u32 half, bool draw, bool active) {
        if (v < 0 || v >= MaxViews || s_ViewObj[v] == nullptr || !On())
            return false;
        u8* mgr = Manager();
        u32 rid = game::RaceViewPageId + v, sid = SpareId + v;
        u8* real = PageById(mgr, rid);
        u8* extra = PageById(mgr, sid);
        u8* tr = DrawTable(mgr, rid);
        u8* te = DrawTable(mgr, sid);
        if (real == nullptr || extra == nullptr || tr == nullptr || te == nullptr)
            return false;
        bool shown = s_RealShown[v];
        bool wantReal = shown, wantExtra = false;
        if (shown && active) {
            wantReal = draw && half == 0;
            wantExtra = draw && half == 1;
        }
        if (wantReal) {
            if (s_HidReal[v]) {
                *tr = real[game::PageLayer];
                s_HidReal[v] = false;
            }
        } else if (shown && *tr != NotDrawn) {
            *tr = NotDrawn;
            s_HidReal[v] = true;
        }
        *te = wantExtra ? extra[game::PageLayer] : NotDrawn;
        return true;
    }
}
