#include "share.hpp"

#include "config.hpp"
#include "game.hpp"
#include "ftrace.hpp"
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
        u32 s_RectHalf = 0;       /* half view 0's 3D layer got at the last syncCameras (frametrace) */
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

        u32 HalfFor(u32 n) {
            if (!config::Get().slow58)
                return n & 1;
            return ((n + Phase()) >> 1) & 1;
        }

        u64 Ticks() {
            u64 t;
            asm volatile("mrs %0, cntpct_el0" : "=r"(t));
            return t;
        }

        /*
         * Pair statistics and auto58 (0.8.0). Run 15's frame trace (5 players, flickering): invokeDrawTV took
         * ~88 us on the first frame of every pair and ~118 us on the second, every pair (and the race logic
         * ~2.2 / ~2.45 ms). Either the game's own every-other-frame work, whose frames the pairs should start
         * on, or a side effect of the camera switch at each pair start; the per-second counts tell them apart
         * against the video. auto58 shifts the pairs whenever the second frames are the long ones.
         */
        constexpr u64 Margin = 154;           /* 8 us at 19.2 MHz */
        constexpr s32 ScoreMax = 20, ScoreShift = 12;
        struct PairStats { u32 pairs, drawLater, drawEarlier, logicLater, logicEarlier; };
        PairStats s_Stats = {};
        u64 s_DrawStart = 0, s_RaceTick = 0, s_LogicDur = 0;
        u64 s_FirstDraw = 0, s_FirstLogic = 0;
        bool s_FirstValid = false;
        u32 s_LastDrawFrame = ~0u;
        s32 s_Score = 0;
        bool s_Auto = false;
        u32 s_AutoShifts = 0;
        u32 s_RaceFrame = 0;
        u32 s_StatLines = 0;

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

        /* Quadrant q (rect 4..7) of the full-screen rect, whole or its left half. Same coordinates as
         * the game's rect table (3C9E30): 4 {0,h/2,w/2,h}, 5 {w/2,h/2,w,h}, 6 {0,0,w/2,h/2}, 7 {w/2,0,w,h/2}. */
        void Quadrant(u8* re, s32 r, bool half, f32 (&out)[4]) {
            f32* full = Rect(re, 1);
            f32 w = full[2] - full[0], h = full[3] - full[1];
            f32 x0 = full[0] + ((r == 5 || r == 7) ? w * 0.5f : 0.0f);
            f32 y0 = full[1] + ((r == 4 || r == 5) ? h * 0.5f : 0.0f);
            out[0] = x0;
            out[1] = y0;
            out[2] = x0 + (half ? w * 0.25f : w * 0.5f);
            out[3] = y0 + h * 0.5f;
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

    void OnDrawTV() {
        s_Draws = s_Draws + 1;
        s_DrawStart = Ticks();
    }

    void AfterDrawTV() {
        const auto& f = config::Get();
        if (!f.views58 || !f.slow58 || Extra() == 0)
            return;
        u64 dur = Ticks() - s_DrawStart;
        u32 n = s_Frames;
        if (n == s_LastDrawFrame)
            return;   /* paused: the same race frame drawn again */
        bool consecutive = n == s_LastDrawFrame + 1;
        s_LastDrawFrame = n;
        if (((n + Phase()) & 1) == 0) {
            s_FirstDraw = dur;
            s_FirstLogic = s_LogicDur;
            s_FirstValid = true;
            return;
        }
        if (!consecutive || !s_FirstValid)
            return;
        s_FirstValid = false;
        s_Stats.pairs++;
        s32 vote = 0;
        if (dur > s_FirstDraw + Margin) {
            s_Stats.drawLater++;
            vote = 1;
        } else if (s_FirstDraw > dur + Margin) {
            s_Stats.drawEarlier++;
            vote = -1;
        }
        if (s_LogicDur > s_FirstLogic + Margin * 4)
            s_Stats.logicLater++;
        else if (s_FirstLogic > s_LogicDur + Margin * 4)
            s_Stats.logicEarlier++;
        if (!s_Auto)
            return;
        s_Score += vote;
        s_Score = s_Score > ScoreMax ? ScoreMax : (s_Score < -ScoreMax ? -ScoreMax : s_Score);
        if (s_Score >= ScoreShift) {
            /* The second frames keep drawing longer: start the pairs one frame later. */
            s_PhaseToggle ^= 1;
            s_Score = 0;
            s_AutoShifts++;
            s_FirstValid = false;
        }
    }

    void TogglePhase(s32 player) {
        s_PhaseToggle ^= 1;
        s_Score = 0;
        LOG("views58: player %d pressed Plus: frame pairs shifted by one (phase %u, auto lock %s)", player, Phase(),
            s_Auto ? "on" : "off");
        ftrace::Record(ftrace::Toggle, static_cast<u32>(player));
    }

    void ToggleAuto(s32 player) {
        s_Auto = !s_Auto;
        s_Score = 0;
        LOG("views58: player %d pressed Minus: auto lock %s (phase %u)", player, s_Auto ? "on" : "off", Phase());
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
            if (r < 4 || r > 7 || !Shared(v))
                continue;
            Quadrant(re, r, true, q);
            std::memcpy(Rect(re, r), q, sizeof(q));
        }
    }

    /*
     * Run 10: writing a layer's rect here, with the half taken from the shown-frame count, makes both
     * halves of a quadrant live. The 3D layer takes the half of this frame; the HUD (2D layer) stays in
     * the left half (player v+1's), except with `hudalt`.
     */
    void BeforeSyncCameras(u8* re) {
        if (!On() || re == nullptr || Extra() == 0)
            return;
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
            u32 viewHalf = (mgr != nullptr && OnKartCamera(mgr, v)) ? half : 0;
            if (v == 0)
                s_RectHalf = viewHalf;
            u8* l3 = Layer(re, game::ReLayers3D, At<s32>(slot, 4));
            if (l3 == nullptr)
                continue;
            any = true;
            f32 rc[4];
            Quadrant(re, r, true, rc);
            if (viewHalf) {
                f32 w = rc[2] - rc[0];
                rc[0] += w;
                rc[2] += w;
            }
            SetLayerRect(l3, rc, sc);
            u8* vb = At<u8*>(l3, game::LayerViewBlock);
            if (vb != nullptr) {
                At<f32>(vb, 0xB0) = (rc[2] - rc[0]) / (rc[3] - rc[1]);
                vb[0x8] = 1;
            }
            if (f.hudalt) {
                u8* l2 = Layer(re, game::ReLayers2D, At<s32>(slot, 8));
                if (l2 != nullptr)
                    SetLayerRect(l2, rc, sc);
            }
        }
        /* With share the camera update latched its own count; count frames where they disagree. */
        if (any && f.views58 && draws != s_DrawsAtCam)
            s_Mismatch++;
    }

    /*
     * CameraMgr::calc (C8B60) has copied each view's bound kart camera into the view's output camera
     * (C8D1C -> C9568 for kart cameras: position, look-at, up, fovy; no blending) and updated its view
     * matrix. On right-half frames the same is done again for every shared view with kart v+4's camera.
     */
    void AfterCameraCalc(u8* mgr) {
        const auto& f = config::Get();
        s_CamCalcs++;
        s_LogicDur = Ticks() - s_RaceTick;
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
            u8* cam = KartCamera(mgr, v + 4, active);
            if (cam == nullptr || !active) {
                static u32 s_Warned = 0;
                if ((s_Warned & (1u << v)) == 0) {
                    s_Warned |= 1u << v;
                    LOG("share: kart %d has no active camera (%p); view %d keeps player %d (needs human58 or cam58)",
                        v + 4, cam, v, v + 1);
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
        s_RaceTick = Ticks();
        if (newRace) {
            s_Auto = f.auto58;
            s_Score = 0;
            s_AutoShifts = 0;
            s_RaceFrame = 0;
            s_StatLines = 0;
            s_FirstValid = false;
            s_LastDrawFrame = ~0u;
            s_Stats = {};
        } else if (++s_RaceFrame % 60 == 0 && f.views58 && f.slow58 && Extra() > 0 && s_StatLines < 600) {
            /* Once a second of race: which frame of the pairs drew (and ran the race logic) longer. */
            s_StatLines++;
            LOG("pairs58 %u: %u pairs, draw longer on 2nd %u / 1st %u, logic longer on 2nd %u / 1st %u; phase %u, "
                "auto %s (score %d, shifts %u)", s_RaceFrame / 60, s_Stats.pairs, s_Stats.drawLater, s_Stats.drawEarlier,
                s_Stats.logicLater, s_Stats.logicEarlier, Phase(), s_Auto ? "on" : "off", s_Score, s_AutoShifts);
            s_Stats = {};
        }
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
                        if (KartCamera(mgr, v + 4, active) == nullptr || !active)
                            break;
                        std::memcpy(saved[v], CamEntry(mgr, v), game::CamMgrTableStride);
                        std::memcpy(CamEntry(mgr, v), CamEntry(mgr, v + 4), game::CamMgrTableStride);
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
                    At<s32>(e, game::ViewEntryTarget) = half ? v + 4 : v;
            }
        }
    }
}
