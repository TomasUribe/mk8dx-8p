#include "views.hpp"

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

#include <cstdio>

namespace mk8p::views {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }

        s32 Milli(f32 v) { return static_cast<s32>(v * 1000.0f); }

        u8* Entry(u8* cfg, s32 i) { return cfg + game::ViewEntries + i * game::ViewEntrySize; }

        void LogConfig(u8* cfg, const char* when) {
            LOG("views %s: split=%d slots=[%d %d %d %d]", when, At<s32>(cfg, game::ViewSplit),
                At<s32>(cfg, game::ViewSlotMap), At<s32>(cfg, game::ViewSlotMap + 4),
                At<s32>(cfg, game::ViewSlotMap + 8), At<s32>(cfg, game::ViewSlotMap + 12));
            for (s32 i = 0; i < 5; i++) {
                u8* e = Entry(cfg, i);
                LOG("  entry %d: id=%d slot=%d kind=%d x=%d y=%d target kart=%d", i, At<s32>(e, 0),
                    At<s32>(e, game::ViewEntrySlot), At<s32>(e, game::ViewEntryKind), At<s32>(e, 0xC),
                    At<s32>(e, 0x10), At<s32>(e, game::ViewEntryTarget));
            }
        }

        f32* Rect(u8* re, s32 idx) { return reinterpret_cast<f32*>(re + game::ReRects + idx * 0x10); }

        /* syncCameras calls (race logic frames) and draw_ calls, for comparing rates. */
        u32 s_SyncFrames = 0;
        u32 s_Draws = 0;
        /* alt4 pacing: true when draw_ runs on every logic frame (then only every other one reaches
         * the screen, so the half switches every second draw_); measured over windows of 64 draws. */
        bool s_DrawEveryFrame = false;
        u8 s_SavedCpuFlag = 0;

        /* The camera manager's entry for kart k (camera, alternate camera, ?, use-alternate flag). */
        u8* CamEntry(u8* mgr, s32 k) { return mgr + game::CamMgrTable + k * game::CamMgrTableStride; }

        /* Which kart's camera table entry holds `cam` (A = camera, B = alternate), or -1. */
        s32 OwnerOf(u8* mgr, u8* cam, char& which) {
            for (s32 k = 0; k < 12; k++) {
                u8* e = CamEntry(mgr, k);
                if (cam != nullptr && At<u8*>(e, 0x0) == cam) { which = 'A'; return k; }
                if (cam != nullptr && At<u8*>(e, 0x8) == cam) { which = 'B'; return k; }
            }
            which = '-';
            return -1;
        }

        u8* CameraMgr() {
            u8* scene = reinterpret_cast<u8* (*)()>(Base() + game::GetCameraScene)();
            return scene != nullptr ? At<u8*>(scene, game::CameraSceneMgr) : nullptr;
        }
    }

    void BeforeSyncCameras(u8*) {
        s_SyncFrames++;
    }

    /*
     * Run 7 toggled per race logic frame and run 8 per syncCameras call: both run 60 times a second
     * while the 4-way split shows ~30 frames, so every shown frame saw the same half.
     */
    void BeforeDraw(u8* re) {
        static u32 s_WinSync = 0, s_WinDraw = 0;
        u32 draw = s_Draws++;
        if (s_Draws - s_WinDraw >= 64) {
            bool every = (s_SyncFrames - s_WinSync) * 2 <= (s_Draws - s_WinDraw) * 3;
            if (every != s_DrawEveryFrame && config::Get().camprobe)
                LOG("alt4 pacing: %u draws per %u logic frames -> switch every %s draw", s_Draws - s_WinDraw,
                    s_SyncFrames - s_WinSync, every ? "second" : "");
            s_DrawEveryFrame = every;
            s_WinSync = s_SyncFrames;
            s_WinDraw = s_Draws;
        }
        if (re == nullptr || !config::Get().alt4 || config::g_RequestedPlayers < 5)
            return;
        u32 frame = s_DrawEveryFrame ? draw >> 1 : draw;
        /* Slot 3's quadrant from the full-screen rect, independent of halfviews' table edits. */
        u8* slot = re + game::ReSlots + 3 * game::ReSlotSize;
        s32 r = At<s32>(slot, 0x14);
        if (r < 4 || r > 7)
            return;
        s32 layer = At<s32>(slot, 4);
        if (layer < 0 || layer >= At<s32>(re, game::ReLayers3D))
            return;
        u8* l = At<u8**>(re, game::ReLayers3D + 8)[layer];
        f32* full = Rect(re, 1);
        f32 w = full[2] - full[0], h = full[3] - full[1], sc = At<f32>(re, game::ReScale);
        f32 qx0 = (r == 5 || r == 7) ? w * 0.5f : 0.0f, qy0 = (r == 4 || r == 5) ? h * 0.5f : 0.0f;
        f32 x0 = full[0] + qx0 + ((frame & 1) ? w * 0.25f : 0.0f);
        f32 y0 = full[1] + qy0;
        f32 x1 = x0 + w * 0.25f, y1 = y0 + h * 0.5f;
        At<f32>(l, game::LayerRect + 0x0) = sc * x0;
        At<f32>(l, game::LayerRect + 0x4) = sc * y0;
        At<f32>(l, game::LayerRect + 0x8) = sc * x1;
        At<f32>(l, game::LayerRect + 0xC) = sc * y1;
        u8* vb = At<u8*>(l, game::LayerViewBlock);
        if (vb != nullptr) {
            At<f32>(vb, 0xB0) = (x1 - x0) / (y1 - y0);
            vb[0x8] = 1;
        }
    }

    u8* BeforeKartCamera(u8* kart) {
        const auto& f = config::Get();
        s32 extra = config::g_RequestedPlayers - 4;
        if (!f.cam58 || !f.drive58 || kart == nullptr || extra <= 0)
            return nullptr;
        s32 k = At<s32>(kart, game::KartIndex);
        if (k < 4 || k >= 4 + extra || k >= 8)
            return nullptr;
        u8* unit = At<u8*>(kart, game::KartInfo);
        if (unit == nullptr)
            return nullptr;
        s_SavedCpuFlag = unit[game::UnitCpuFlag];
        unit[game::UnitCpuFlag] = 0;
        return unit;
    }

    void AfterKartCamera(u8* cam, u8* kart, u8* unit) {
        if (unit == nullptr)
            return;
        unit[game::UnitCpuFlag] = s_SavedCpuFlag;
        LOG("cam58: kart %d's camera built as a player camera (unit CPU flag %d, ghost flag %d) -> active %d",
            At<s32>(kart, game::KartIndex), s_SavedCpuFlag, unit[game::UnitGhostFlag], cam[game::KartCamActive]);
    }

    void AfterBindViews(u8* mgr, uintptr_t caller) {
        /* Only after a 5-8 player pick (run 8: the menus used up a fixed budget before the race). */
        static s32 s_Logged = 0;
        if (!config::Get().camprobe || mgr == nullptr || config::g_RequestedPlayers < 5 || s_Logged++ >= 16)
            return;
        auto viewTarget = reinterpret_cast<s32 (*)(u8*, u32)>(Base() + game::CamViewTarget);
        LOG("cameras bound to views (from main+%lx), camera manager %p:", caller, mgr);
        for (u32 v = 0; v < 4; v++) {
            u8* node = At<u8*>(mgr, game::CamMgrViewNodes + v * 8);
            u8* cam = node != nullptr ? At<u8*>(node, 0) : nullptr;
            char which;
            s32 owner = OwnerOf(mgr, cam, which);
            LOG("  view %u: target kart %d -> camera %p (kart %d's %c)", v, viewTarget(mgr, v), cam, owner, which);
        }
        for (s32 k = 0; k < 8; k++) {
            u8* e = CamEntry(mgr, k);
            u8* a = At<u8*>(e, 0x0);
            u8* flag = At<u8*>(e, 0x18);
            u8* kart = a != nullptr ? At<u8*>(a - 8, game::KartCamKart) : nullptr;
            LOG("  kart %d: camera %p alternate %p use-alternate %d, active %d, camera's kart index %d", k, a,
                At<u8*>(e, 0x8), flag != nullptr ? *flag : -1, a != nullptr ? (a - 8)[game::KartCamActive] : -1,
                kart != nullptr ? At<s32>(kart, game::KartIndex) : -1);
        }
    }

    void PerRaceFrame(bool newRace) {
        static u32 s_Frames = 0, s_Ticks = 0, s_SyncAtStart = 0, s_DrawsAtStart = 0;
        if (!config::Get().camprobe)
            return;
        if (newRace) {
            s_Frames = 0;
            s_Ticks = 0;
            s_SyncAtStart = s_SyncFrames;
            s_DrawsAtStart = s_Draws;
        }
        /* About once a second for the first ~40 ticks of a race (two lines per tick). */
        if (s_Frames++ % 60 != 0 || s_Ticks >= 40 || config::g_RequestedPlayers < 5)
            return;
        s_Ticks++;
        u8* mgr = CameraMgr();
        if (mgr == nullptr)
            return;
        char eye[512], pos[512];
        s32 ne = 0, np = 0;
        for (s32 k = 0; k < 8; k++) {
            u8* a = At<u8*>(CamEntry(mgr, k), 0x0);
            u8* kc = a != nullptr ? a - 8 : nullptr;
            u8* kart = kc != nullptr ? At<u8*>(kc, game::KartCamKart) : nullptr;
            u8* unit = kart != nullptr ? At<u8*>(kart, game::KartInfo) : nullptr;
            if (kc != nullptr) {
                f32* p = reinterpret_cast<f32*>(kc + game::KartCamPoseB);
                ne += snprintf(eye + ne, sizeof(eye) - ne, " %d:(%d,%d,%d)%s", k + 1, (s32)p[0], (s32)p[1], (s32)p[2],
                               kc[game::KartCamActive] ? "" : "off");
            } else {
                ne += snprintf(eye + ne, sizeof(eye) - ne, " %d:none", k + 1);
            }
            if (unit != nullptr) {
                f32* p = reinterpret_cast<f32*>(unit + game::UnitPosition);
                np += snprintf(pos + np, sizeof(pos) - np, " %d:(%d,%d,%d)", k + 1, (s32)p[0], (s32)p[1], (s32)p[2]);
            } else {
                np += snprintf(pos + np, sizeof(pos) - np, " %d:none", k + 1);
            }
        }
        LOG("camprobe %u (race frames %u, camera syncs %u, draws %u): kart pos%s", s_Ticks, s_Frames - 1,
            s_SyncFrames - s_SyncAtStart, s_Draws - s_DrawsAtStart, pos);
        LOG("  camera pos%s", eye);
    }

    void AfterViewFill(u8* cfg) {
        const auto& f = config::Get();
        if (f.viewprobe)
            LogConfig(cfg, "filled");
        if (f.view5 && config::g_RequestedPlayers >= 5) {
            u8* e = Entry(cfg, 3);
            if (At<s32>(e, game::ViewEntryKind) == 1) {
                LOG("view5: entry 3 target kart %d -> 4 (player 4's screen follows kart 5)", At<s32>(e, game::ViewEntryTarget));
                At<s32>(e, game::ViewEntryTarget) = 4;
            } else {
                LOG("view5: entry 3 is not a racer view (kind %d); left alone", At<s32>(e, game::ViewEntryKind));
            }
        }
    }

    void BeforeApplyLayout(u8* re) {
        const auto& f = config::Get();
        if (f.halfviews && config::g_RequestedPlayers >= 5) {
            /* Full screen is rect 1 {x0,y0,x1,y1}; rebuild the 4 quadrants as their left halves. */
            f32* full = Rect(re, 1);
            f32 w = full[2] - full[0], h = full[3] - full[1];
            const f32 quads[4][4] = {
                { 0.0f,     h * 0.5f, w * 0.25f, h },         /* 4: {0,h/2,w/2,h} */
                { w * 0.5f, h * 0.5f, w * 0.75f, h },         /* 5: {w/2,h/2,w,h} */
                { 0.0f,     0.0f,     w * 0.25f, h * 0.5f },  /* 6: {0,0,w/2,h/2} */
                { w * 0.5f, 0.0f,     w * 0.75f, h * 0.5f },  /* 7: {w/2,0,w,h/2} */
            };
            for (s32 q = 0; q < 4; q++)
                for (s32 k = 0; k < 4; k++)
                    Rect(re, 4 + q)[k] = full[k & 1] + quads[q][k];
        }
        if (f.viewprobe) {
            /* Only when the layout or a slot's entry/rect changed (run 7: menus used up a fixed budget). */
            static s32 s_Logged = 0;
            static s32 s_Last[9] = { -2 };
            s32 sig[9] = { At<s32>(re, game::ReLayout) };
            for (s32 i = 0; i < 4; i++) {
                u8* sl = re + game::ReSlots + i * game::ReSlotSize;
                sig[1 + i * 2] = At<s32>(sl, 0);
                sig[2 + i * 2] = At<s32>(sl, 0x14);
            }
            bool changed = false;
            for (s32 i = 0; i < 9; i++)
                changed |= sig[i] != s_Last[i];
            if (changed && s_Logged++ < 16) {
                for (s32 i = 0; i < 9; i++)
                    s_Last[i] = sig[i];
                LOG("render layout %d (scale %d/1000):", At<s32>(re, game::ReLayout), Milli(At<f32>(re, game::ReScale)));
                for (s32 i = 0; i < 4; i++) {
                    u8* sl = re + game::ReSlots + i * game::ReSlotSize;
                    s32 r = At<s32>(sl, 0x14);
                    f32* rc = Rect(re, r >= 0 && r <= 12 ? r : 0);
                    LOG("  slot %d: entry=%d layer3d=%d layer2d=%d rect=%d {%d,%d,%d,%d} on3d=%d on2d=%d", i, At<s32>(sl, 0),
                        At<s32>(sl, 4), At<s32>(sl, 8), r, Milli(rc[0]), Milli(rc[1]), Milli(rc[2]), Milli(rc[3]),
                        sl[0x18], sl[0x19]);
                }
            }
        }
    }
}
