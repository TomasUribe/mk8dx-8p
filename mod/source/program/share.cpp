#include "share.hpp"

#include "config.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "ftrace.hpp"
#include "hud.hpp"
#include "layout.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

#include <cstring>

namespace mk8p::share {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }

        f32* Rect(u8* re, s32 idx) { return reinterpret_cast<f32*>(re + game::ReRects + idx * 0x10); }
        u8* Slot(u8* re, s32 v) { return re + game::ReSlots + v * game::ReSlotSize; }
        u8* CamEntry(u8* mgr, s32 k) { return mgr + game::CamMgrTable + k * game::CamMgrTableStride; }

        u8* CameraMgr() {
            u8* scene = reinterpret_cast<u8* (*)()>(Base() + game::GetCameraScene)();
            return scene != nullptr ? At<u8*>(scene, game::CameraSceneMgr) : nullptr;
        }

        /* Shown frames, counted on the draw side and read by the calc. */
        volatile u32 s_Draws = 0;
        /* The pairing clock: race logic frames, starting at the shown-frame count when a race starts (that
         * start lined up in runs 12b and 13). Run 13: counting shown frames, which go on during a pause while
         * the race logic stops, put the pairs out of step after an odd-length pause (P1/P5 flickered). */
        u32 s_Frames = 0;
        u32 s_PhaseToggle = 0;    /* flipped live with Minus on controllers 5-8 */
        u32 s_DrawsAtCam = 0;     /* pairing clock the last camera update used */
        u64 s_ClipThread = 0;     /* thread running ClipMgr::calc (noclip58), 0 = none */
        u32 s_CamHalf = 0;        /* half the last camera update applied (1 = right, player v+5) */
        u32 s_Mismatch = 0;       /* rect half != camera half within a frame (see BeforeSyncCameras) */
        u32 s_RectHalf = 0;       /* half view 0's 3D layer got at the last syncCameras (frametrace), bit 1 = hidden frame */
        bool s_Blank = false;     /* blank58, switched live with Minus on controllers 5-8 */
        u8* s_TraceLayer = nullptr;  /* slot 0's 3D layer (frametrace) */
        /* True from a race's first frame to the next race's layout: the HUD pages and the dividers are only
         * touched while the race runs, never while the scene is still loading (runs 20-20c hung loading). */
        bool s_RaceLive = false;
        bool s_OwnBind = false;
        u8* s_ViewCfg = nullptr;

        s32 Extra() {
            s32 e = config::g_RequestedPlayers - 4;
            return e < 0 ? 0 : (e > 4 ? 4 : e);
        }

        bool On() {
            const auto& f = config::Get();
            return f.views58 || f.bind58;
        }

        u32 Flip() { return config::Get().flip58 ? 1u : 0u; }

        /*
         * The half for a shown-frame count. Run 12 (0.6.0 share4, 2026-10-27): switching every shown frame
         * showed player 5 in both halves: the 4-way split draws every frame but takes the camera / scene
         * state for drawing only every other frame (run 11: content changes ~30/s), and those frames always
         * had the kart-5 binding. `slow58` switches every two shown frames (~15 pictures/s per half), the
         * pair starting on an odd count with `phase58` (where run 12's state was taken), else on an even one.
         */
        u32 Phase() { return (config::Get().phase58 ? 1u : 0u) ^ s_PhaseToggle; }

        /*
         * Frames per half: 2 (slow58), or 3 with steady58. Runs 18-19 (blank58, 2 frames): the frame the game
         * renders a shared view on falls on the shown frame of every pair or on none of them, by a GPU-side
         * parity the CPU can't see (run 19 trace: the layer is in the draw list exactly as asked either way);
         * the wrong one froze both halves until Plus. Holding each half 3 frames and hiding the first leaves two
         * consecutive shown frames per block, one of either parity, so every block is drawn with its own camera.
         */
        u32 Block() {
            const auto& f = config::Get();
            return f.block58 != 0 ? f.block58 : (f.steady58 ? 3u : 2u);
        }

        u32 HalfFor(u32 n) {
            if (!config::Get().slow58)
                return n & 1;
            return ((n + Phase()) / Block()) & 1;
        }

        /* blank58: layers this mod hid (shown again when the view stops being shared or leaves its kart camera). */
        u8* s_HiddenLayer[4] = {};

        void SetLayerVisible(u8* layer, bool on) {
            reinterpret_cast<void (*)(u8*, bool)>(Base() + game::LayerSetVisible.offset)(layer, on);
        }

        bool LayerVisible(u8* layer) { return (At<u16>(layer, game::LayerFlags) & 1) != 0; }

        void ShowAgain(s32 v) {
            u8* l = s_HiddenLayer[v];
            s_HiddenLayer[v] = nullptr;
            if (l != nullptr && !LayerVisible(l))
                SetLayerVisible(l, true);
        }

        u64 ThreadId() {
            u64 t;
            asm volatile("mrs %0, tpidrro_el0" : "=r"(t));
            return t;
        }

        /* Is view v currently showing its kart camera (C9568 points it at its output camera)? Not during the
         * course intro, whose cameras are other objects (run 12 log). Run 13: forcing kart v+4's camera then
         * made the halves flicker while the course loaded. */
        bool OnKartCamera(u8* mgr, s32 v) {
            u8** cams = At<u8**>(mgr, game::CamMgrViewCams);
            return cams != nullptr && cams[v] == mgr + game::CamMgrOutputCams + v * game::CamMgrOutputCamSize;
        }

        u32 s_CamCalcs = 0;

        /* Kart k's camera as bindViews would pick it (the alternate one when its flag is set). */
        u8* KartCamera(u8* mgr, s32 k, bool& active) {
            u8* e = CamEntry(mgr, k);
            u8* a = At<u8*>(e, 0x0);
            u8* flag = At<u8*>(e, 0x18);
            active = a != nullptr && (a - 8)[game::KartCamActive] != 0;
            return (flag != nullptr && *flag != 0) ? At<u8*>(e, 0x8) : a;
        }

        /* Quadrant q (rect 4..7) of the full-screen rect, whole or its left half (layout.hpp). */
        void Quadrant(u8* re, s32 r, bool half, f32 (&out)[4]) {
            const f32 (&full)[4] = *reinterpret_cast<const f32 (*)[4]>(Rect(re, 1));
            layout::Quadrant(full, r, half, out);
        }

        /*
         * grid58: the Switch 2 layouts (TARGET-LAYOUT.md, from 5-8 player footage): two rows of equal cells,
         * 3 columns for 5-6 players and 4 for 7-8, players in order left to right, top row first (5 and 7
         * players leave the bottom-right cell spare). Slot v draws player v+1's cell and, shared, player v+5's.
         */
        bool Grid() { return config::Get().grid58 && Extra() > 0; }

        void Cell(u8* re, s32 player, f32 (&out)[4]) {
            const f32 (&full)[4] = *reinterpret_cast<const f32 (*)[4]>(Rect(re, 1));
            layout::GridCell(full, 4 + Extra(), player, out);
        }

        /* Where slot v draws: its quadrant's left / right half, or with grid58 player v+1's / v+5's cell. */
        void ShareRect(u8* re, s32 v, s32 r, u32 half, f32 (&out)[4]) {
            if (Grid()) {
                Cell(re, v + (half ? 4 : 0), out);
                return;
            }
            Quadrant(re, r, true, out);
            if (half) {
                f32 w = out[2] - out[0];
                out[0] += w;
                out[2] += w;
            }
        }

        void SetLayerRect(u8* layer, const f32 (&r)[4], f32 sc) {
            At<f32>(layer, game::LayerRect + 0x0) = sc * r[0];
            At<f32>(layer, game::LayerRect + 0x4) = sc * r[1];
            At<f32>(layer, game::LayerRect + 0x8) = sc * r[2];
            At<f32>(layer, game::LayerRect + 0xC) = sc * r[3];
        }

        u8* Layer(u8* re, ptrdiff_t list, s32 index) {
            if (index < 0 || index >= At<s32>(re, list))
                return nullptr;
            return At<u8**>(re, list + 8)[index];
        }
    }

    void OnDrawTV() { s_Draws = s_Draws + 1; }

    void TogglePhase(s32 player) {
        s_PhaseToggle ^= 1;
        LOG("views58: player %d pressed Plus: frame pairs shifted by one (phase %u, blank58 %s)", player, Phase(),
            s_Blank ? "on" : "off");
        ftrace::Record(ftrace::Toggle, static_cast<u32>(player));
        ftrace::OnPairShift();
    }

    void ToggleBlank(s32 player) {
        s_Blank = !s_Blank;
        LOG("views58: player %d pressed Minus: blank58 %s (phase %u)", player, s_Blank ? "on" : "off", Phase());
        ftrace::Record(ftrace::Toggle, static_cast<u32>(100 + player));
    }

    void BeforeClipCalc() { s_ClipThread = ThreadId(); }
    void AfterClipCalc() { s_ClipThread = 0; }

    /*
     * noclip58: ClipMgr::calc (112440) gives each view the clip pattern of the area its target racer is in
     * (C9380, or C8F48's kart position) and hides that pattern's course objects in the view; a view without
     * a target gets -1, which shows them all. Run 12b/13: player v+5's half lost course pieces hidden for
     * player v+1's area. While the clip update runs on its own thread, shared views report no target.
     */
    bool NoClipFor(u32 v) {
        return config::Get().noclip58 && s_ClipThread != 0 && s_ClipThread == ThreadId() && Shared(static_cast<s32>(v));
    }
    u32 ShownFrames() { return s_Draws; }
    bool InOwnBind() { return s_OwnBind; }
    u32 LastCameraHalf() { return s_CamHalf; }
    u32 Mismatches() { return s_Mismatch; }
    u32 CameraCalcs() { return s_CamCalcs; }
    u32 PairClock() { return s_Frames; }
    u32 LastRectHalf() { return s_RectHalf; }
    u8* TraceLayer() { return s_TraceLayer; }
    void SetViewConfig(u8* cfg) { s_ViewCfg = cfg; }

    bool Shared(s32 v) { return On() && v >= 0 && v < Extra(); }

    void BeforeApplyLayout(u8* re) {
        if (!On() || re == nullptr)
            return;
        /* Idempotent: every quadrant rect is rebuilt from the full-screen rect, whole or halved. */
        f32 q[4];
        for (s32 r = 4; r <= 7; r++) {
            Quadrant(re, r, false, q);
            std::memcpy(Rect(re, r), q, sizeof(q));
        }
        for (s32 v = 0; v < 4; v++) {
            s32 r = At<s32>(Slot(re, v), 0x14);
            if (r >= 4 && r <= 7 && Extra() > 0) {
                s_RaceLive = false;
                config::GuardArm();
            }
            /* grid58 moves every slot to its player's cell, shared or not. */
            if (r < 4 || r > 7 || (!Shared(v) && !Grid()))
                continue;
            ShareRect(re, v, r, 0, q);
            std::memcpy(Rect(re, r), q, sizeof(q));
        }
    }

    /*
     * Run 10: writing a layer's rect here, with the half taken from the shown-frame count, makes both
     * halves of a quadrant live. The 3D layer takes the half of this frame; the HUD (2D layer) stays in
     * the left half (player v+1's), except with `hudalt`.
     */
    void BeforeSyncCameras(u8* re) {
        bool shared[4] = {};
        if (On() && re != nullptr && Extra() > 0) {
            u32 draws = s_Frames;
            u32 half = HalfFor(draws);
            u8* mgr = CameraMgr();
            const auto& f = config::Get();
            f32 sc = At<f32>(re, game::ReScale);
            bool any = false;
            for (s32 v = 0; v < Extra(); v++) {
                u8* slot = Slot(re, v);
                s32 r = At<s32>(slot, 0x14);
                if (r < 4 || r > 7)
                    continue;   /* not the 4-way race layout */
                /* Course intro, goal cameras etc.: the view is drawn in its left half only. */
                bool onKart = mgr != nullptr && OnKartCamera(mgr, v);
                u32 viewHalf = onKart ? half : 0;
                u8* l3 = Layer(re, game::ReLayers3D, At<s32>(slot, 4));
                if (l3 == nullptr)
                    continue;
                any = true;
                f32 rc[4];
                ShareRect(re, v, r, viewHalf, rc);
                SetLayerRect(l3, rc, sc);
                u8* vb = At<u8*>(l3, game::LayerViewBlock);
                if (vb != nullptr) {
                    At<f32>(vb, 0xB0) = (rc[2] - rc[0]) / (rc[3] - rc[1]);
                    vb[0x8] = 1;
                }
                bool blankFrame = s_Blank && f.slow58 && onKart && ((draws + Phase()) % Block()) < f.hide58;
                if (v == 0) {
                    s_RectHalf = viewHalf | (blankFrame ? 2u : 0u);
                    s_TraceLayer = l3;
                }
                /* hud58: player v+5's HUD page is drawn on the right-half frames; the HUD layer follows. */
                bool hudFollows = s_RaceLive && hud::PerFrame(v, viewHalf, !blankFrame, onKart);
                if (f.hudalt || hudFollows) {
                    u8* l2 = Layer(re, game::ReLayers2D, At<s32>(slot, 8));
                    if (l2 != nullptr)
                        SetLayerRect(l2, rc, sc);
                }
                /*
                 * blank58: the game takes the camera for drawing on every other frame, with no parity the mod can
                 * see (run 16: no frame timing follows it; it moves at race start and pauses). Each camera is
                 * held for a pair of frames, so on a pair's second frame both frames the game may have taken it
                 * on hold this pair's camera: draw the view then only, and hide its 3D layer on the first.
                 */
                if (s_Blank && f.slow58 && onKart) {
                    shared[v] = true;
                    if (!blankFrame) {
                        ShowAgain(v);
                    } else if (LayerVisible(l3)) {
                        if (s_HiddenLayer[v] != l3)
                            ShowAgain(v);
                        SetLayerVisible(l3, false);
                        s_HiddenLayer[v] = l3;
                    }
                }
            }
            /*
             * grid58: the slots that aren't shared (5 players: slots 1-3) draw one player's cell each, a cell of another shape
             * than the quadrant they were built for; their view's aspect is set to the cell's like the shared ones above, else
             * the picture is squashed and cropped (emulator, 5 players: slots 1-3 looked stretched next to the shared slot 0).
             */
            if (Grid() && s_RaceLive) {
                for (s32 v = Extra(); v < 4; v++) {
                    u8* slot = Slot(re, v);
                    s32 r = At<s32>(slot, 0x14);
                    if (r < 4 || r > 7)
                        continue;
                    u8* l3 = Layer(re, game::ReLayers3D, At<s32>(slot, 4));
                    if (l3 == nullptr)
                        continue;
                    f32 rc[4];
                    Cell(re, v, rc);
                    SetLayerRect(l3, rc, sc);
                    u8* vb = At<u8*>(l3, game::LayerViewBlock);
                    if (vb != nullptr) {
                        At<f32>(vb, 0xB0) = (rc[2] - rc[0]) / (rc[3] - rc[1]);
                        vb[0x8] = 1;
                    }
                }
            }
            /* With share the camera update latched its own count; count frames where they disagree. */
            if (any && f.views58 && draws != s_DrawsAtCam)
                s_Mismatch++;
            if (any && Grid() && s_RaceLive)
                hud::GridDividers(4 + Extra() <= 6 ? 3 : 4, 4 + Extra());
        }
        for (s32 v = 0; v < 4; v++)
            if (!shared[v] && s_HiddenLayer[v] != nullptr)
                ShowAgain(v);
    }

    /*
     * CameraMgr::calc (C8B60) has copied each view's bound kart camera into the view's output camera
     * (C8D1C -> C9568 for kart cameras: position, look-at, up, fovy; no blending) and updated its view
     * matrix. On right-half frames the same is done again for every shared view with kart v+4's camera.
     */
    void AfterCameraCalc(u8* mgr) {
        const auto& f = config::Get();
        s_CamCalcs++;
        if (!f.views58 || mgr == nullptr || Extra() == 0)
            return;
        s_DrawsAtCam = s_Frames;
        /* ahead58: the camera for the next frame pair is applied on the pair's second (not captured) frame, so
         * anything that lags a frame behind the camera (run 12b: a piece of track hidden in player 5's half)
         * already sees it when the pair's state is taken. */
        s_CamHalf = HalfFor(s_DrawsAtCam + (f.ahead58 ? 1u : 0u)) ^ Flip();
        if (s_CamHalf == 0)
            return;
        auto apply = reinterpret_cast<void (*)(u8*, u32, u8*)>(Base() + game::CamApplyView);
        u8** cams = At<u8**>(mgr, game::CamMgrViewCams);
        for (s32 v = 0; v < Extra(); v++) {
            if (!OnKartCamera(mgr, v))
                continue;
            bool active = false;
            u8* cam = KartCamera(mgr, drive::ExtraKart(v), active);
            if (cam == nullptr || !active) {
                static u32 s_Warned = 0;
                if ((s_Warned & (1u << v)) == 0) {
                    s_Warned |= 1u << v;
                    LOG("share: kart %d has no active camera (%p); view %d keeps player %d (needs human58 or cam58)",
                        drive::ExtraKart(v), cam, v, v + 1);
                }
                continue;
            }
            apply(mgr, static_cast<u32>(v), cam);
            u8* out = cams != nullptr ? cams[v] : nullptr;
            if (out != nullptr) {
                auto update = reinterpret_cast<void (*)(u8*, u8*)>(At<uintptr_t*>(out, 0)[0x20 / 8]);
                update(out, out + 8);
                At<u32>(mgr, game::CamMgrViewDirty + v * 4) &= ~1u;
            }
        }
    }

    void BeforeRaceFrame(bool newRace) {
        const auto& f = config::Get();
        s_Frames = newRace ? s_Draws : s_Frames + 1;
        s_RaceLive = true;
        config::GuardDisarm();
        if (newRace)
            s_Blank = f.blank58;
        if (!On() || Extra() == 0)
            return;
        u32 half = HalfFor(s_Frames) ^ Flip();

        /* Fallback (run 12's method): rebind every frame, kart v+4's camera entry standing in for v's. */
        if (f.bind58 && !f.views58) {
            u8* mgr = CameraMgr();
            if (mgr != nullptr) {
                u8 saved[4][game::CamMgrTableStride];
                s32 swapped = 0;
                if (half) {
                    for (s32 v = 0; v < Extra(); v++) {
                        bool active = false;
                        if (KartCamera(mgr, drive::ExtraKart(v), active) == nullptr || !active)
                            break;
                        std::memcpy(saved[v], CamEntry(mgr, v), game::CamMgrTableStride);
                        std::memcpy(CamEntry(mgr, v), CamEntry(mgr, drive::ExtraKart(v)), game::CamMgrTableStride);
                        swapped = v + 1;
                    }
                }
                s_OwnBind = true;
                reinterpret_cast<void (*)(u8*)>(Base() + game::CamBindViews.offset)(mgr);
                s_OwnBind = false;
                for (s32 v = 0; v < swapped; v++)
                    std::memcpy(CamEntry(mgr, v), saved[v], game::CamMgrTableStride);
            }
        }

        /* target58 / hudalt: the view entry targets kart v+4 on right-half frames, so whatever asks a view for its
         * kart (course visibility, HUD, sound) follows the half; hudalt also moves the HUD layer. */
        if ((f.target58 || f.hudalt) && s_ViewCfg != nullptr) {
            for (s32 v = 0; v < Extra(); v++) {
                u8* e = s_ViewCfg + game::ViewEntries + v * game::ViewEntrySize;
                if (At<s32>(e, game::ViewEntryKind) == 1)
                    At<s32>(e, game::ViewEntryTarget) = half ? drive::ExtraKart(v) : v;
            }
        }
    }
}
