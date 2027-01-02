#include "share.hpp"
#include "racers.hpp"
#include "pause.hpp"

#include "config.hpp"
#include "hwtest.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "ftrace.hpp"
#include "gpupool.hpp"
#include "hud.hpp"
#include "layout.hpp"
#include "select.hpp"
#include "selscreen.hpp"
#include "racers.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

#include <cstdio>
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

        /*
         * layers58: four extra gsys 3D layers (ids 14-17 of the 32 the layer table holds; the game uses 0-13), created at boot right after the
         * game's own (3CA44C) and drawn by the same renderer. In a 5-8 player race layer v+4 draws player v+5's cell with kart v+4's camera,
         * so every player gets a picture every frame (no time sharing). Each has its own camera object (a copy of output camera v with kart
         * v+4's eye / target / up) and its own view block (a copy of slot v's).
         */
        u8* s_XLayer[4] = {};
        alignas(16) u8 s_XCam[4][0x60];
        alignas(16) u8 s_XVb[4][0xC0];
        bool s_XReady = false;
        bool s_XShown[4] = {};

        u8* GsysSystem() { return *reinterpret_cast<u8**>(*reinterpret_cast<uintptr_t*>(Base() + 0x12FA5E0)); }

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
            layout::GridCell(full, 4 + Extra(), player, out, SpareCell());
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
            for (s32 i = 0; i < 4; i++)
                At<f32>(layer, game::LayerRect + 4 * i) = layout::Snap(sc * r[i]);
        }

        u8* Layer(u8* re, ptrdiff_t list, s32 index) {
            if (index < 0 || index >= At<s32>(re, list))
                return nullptr;
            return At<u8**>(re, list + 8)[index];
        }
    }


    static u8* s_Scene58 = nullptr;   /* the scene the extra layers were bound to */

    u8* ExtraLayer(s32 k) {
        return k >= 0 && k < 4 && s_XLayer[k] != nullptr && LayerVisible(s_XLayer[k]) ? s_XLayer[k] : nullptr;
    }

    bool ExtraLayersReady() { return s_XReady; }

    bool IsExtraLayer(u8* layer) {
        for (s32 v = 0; v < 4; v++)
            if (layer != nullptr && layer == s_XLayer[v])
                return true;
        return false;
    }

    void CreateExtraLayers(u8* re) {
        if (!config::Get().layers58 || s_XReady || re == nullptr)
            return;
        u8* sys = GsysSystem();
        if (sys == nullptr || At<u32>(sys, 0x40) < 18)
            return;
        u8** ids = At<u8**>(sys, 0x48);
        auto alloc = reinterpret_cast<u8* (*)(size_t)>(Base() + game::GameNew.offset);
        auto ctor = reinterpret_cast<void (*)(u8*)>(Base() + 0x68D0E4);
        auto reg = reinterpret_cast<void (*)(u8*, u8*, u32, void*, u32, void*)>(Base() + 0x667A94);
        static const char* const Names[4] = { "3D Sub58_0", "3D Sub58_1", "3D Sub58_2", "3D Sub58_3" };
        for (s32 v = 0; v < 4; v++) {
            if (ids[14 + v] != nullptr) {
                LOG("layers58: layer id %d is taken (%p): no extra layers", 14 + v, ids[14 + v]);
                return;
            }
        }
        for (s32 v = 0; v < 4; v++) {
            u8* l = alloc(0x1090);
            if (l == nullptr)
                return;
            std::memset(l, 0, 0x1090);
            ctor(l);
            struct SafeString { uintptr_t vtable; const char* str; } name {
                *reinterpret_cast<uintptr_t*>(Base() + game::SafeStringVtableGot) + 0x10, Names[v] };
            reg(sys, l, 14 + v, &name, 0, nullptr);
            std::memcpy(s_XVb[v], re + 0x238 + 0xC0, 0xC0);   /* a valid projection to start from: slot 1's view block */
            At<u8*>(l, 0x68) = re + 0x1D8;
            At<u8*>(l, game::LayerViewBlock) = s_XVb[v];
            SetLayerVisible(l, false);
            s_XLayer[v] = l;
        }
        s_XReady = true;
        LOG("layers58: extra 3D layers %p %p %p %p at ids 14-17", s_XLayer[0], s_XLayer[1], s_XLayer[2], s_XLayer[3]);
    }

    /* The render engine binds its four slot layers to a model scene (3CCE58): the extra layers join it, each taking a free view of the
     * scene (6AB220 via 68D4F4), so the scene culls and draws for their cameras too. */
    void BindExtraLayers(u8* scene) {
        if (!s_XReady)
            return;
        s_Scene58 = scene;
        auto bind = reinterpret_cast<s32 (*)(u8*, u8*)>(Base() + 0x68D4F4);
        s32 got[4];
        for (s32 v = 0; v < 4; v++)
            got[v] = s_XLayer[v] != nullptr ? bind(s_XLayer[v], scene) : -9;
        LOG("layers58: scene %p (%u views): extra layers bound to views %d %d %d %d", scene, scene ? At<u32>(scene, 0xF0) : 0, got[0], got[1], got[2], got[3]);
        u32 n = scene != nullptr ? At<u32>(scene, 0xF0) : 0;
        if (scene != nullptr && At<u8*>(scene, 0x4218) != nullptr)
            LOG("layers58: scene per-view G-buffer objects: %u (0x3D68 each at %p)", At<u32>(At<u8*>(scene, 0x4218), 8), At<u8*>(At<u8*>(scene, 0x4218), 0x10));
        if (scene != nullptr)
            LOG("layers58: scene+0x3FD0 per-view array (0x410 each): count %u at %p", At<u32>(scene, 0x3FD0 + 0x258), At<u8*>(scene, 0x3FD0 + 0x260));
        if (scene != nullptr && At<u8*>(scene, 0x4218) != nullptr) {
            u8* g = At<u8*>(At<u8*>(scene, 0x4218), 0x10);
            for (u32 v = 0; v < 8 && v < At<u32>(At<u8*>(scene, 0x4218), 8); v++) {
                u8* e = g + v * 0x3D68;
                LOG("layers58:   G-buffer %u: flags %02x target %p +5b8 %016lx +14b0 %016lx +d78 %016lx +2664 %08x %08x", v, e[0], At<void*>(e, 0x3CE0),
                    At<u64>(e, 0x5B8), At<u64>(e, 0x14B0), At<u64>(e, 0xD78), At<u32>(e, 0x2664), At<u32>(e, 0x2668));
            }
        }
        /* Each scene view's index byte (+8) also picks per-view model / shape data (4 slots): views 4-7 use slots 0-3's, like their draw
         * queues. (Keeping 4-7 here and mapping only the shape accessors 62D8CC / 62D91C hung at frame 1: other model-side reads.) */
        (void)n;   /* views 4-7 keep +8 = 4-7 (own G-buffer state); model-side reads are mapped to slots 0-3 (DrawCtxHook, ShapeView*) */
    }

    /* Hides the extra layers (outside 5-8 player races). */
    static void HideExtraLayers() {
        for (s32 v = 0; v < 4; v++)
            if (s_XLayer[v] != nullptr && s_XShown[v]) {
                SetLayerVisible(s_XLayer[v], false);
                s_XShown[v] = false;
            }
    }

    /* The race info's mode (+0x8): 3 in a battle, 1 in a VS race (emulator, 2026-12-12). */
    static bool IsBattle() {
        u8* ri = reinterpret_cast<u8* (*)()>(Base() + game::RaceInfoCur)();
        return ri != nullptr && At<u32>(ri, game::RaceInfoKind) == 3;
    }

    /*
     * widebattle58: the extra layers are set up at boot as in wide mode, but drawn only in battles (and on the character screen's podiums);
     * races keep the time-shared views. Battle draws the same picture into both cells of a time-shared view whatever frames blank58
     * hides (emulator: every hide pattern tried), while wide mode is right there.
     */
    bool LayersMode() {
        const auto& f = config::Get();
        return f.layers58 && s_XReady && (!f.widebattle58 || sel::SelectUp() || IsBattle());
    }

    /*
     * spare58: Switch 2 fills the bottom-right cell of the 5 / 7 player grids with a chase camera on the race leader (TARGET-LAYOUT.md;
     * Nathan DeBoer's 5-player footage) and starts the bottom row at the left. Wide mode has a free extra layer for it: extra layer
     * Extra() (players 5-8 use 0 .. Extra() - 1), with the leader's kart camera (views.cpp builds every kart's camera active for this).
     */
    bool SpareCell() {
        s32 e = Extra();
        return config::Get().spare58 && config::Get().grid58 && (e == 1 || e == 3) && LayersMode();
    }

    /* The kart in first place (racer list +0x40 = rank, 0-based; the list is indexed by kart), or -1. */
    static s32 LeaderKart() {
        u8* sc = reinterpret_cast<u8* (*)(s32)>(Base() + game::SceneState)(4);
        u8* a = sc != nullptr ? At<u8*>(sc, 0x1B0) : nullptr;
        u8* list = a != nullptr ? At<u8*>(a, 0x218) : nullptr;
        if (list == nullptr)
            return -1;
        u32 n = At<u32>(list, 0x60);
        for (u32 k = 0; k < n && k < 12; k++) {
            u8* r = At<u8**>(list, 0x68)[k];
            if (r != nullptr && At<s16>(r, 0x40) == 0)
                return static_cast<s32>(k);
        }
        return -1;
    }

    static bool s_StartCam[4] = {};   /* the race hasn't moved yet: player 5 + v's view does the start's camera sweep */
    static f32 s_StartBlend[4] = {};
    static f32 s_StartPose[4][2][12];   /* karts v and v+4 on the grid */
    static f32 s_StartLive[4][2];       /* 0: use that pose, 1: the kart has left, use its live one */
    static bool s_StartHave[4] = {};
    static s32 s_StartThere[4] = {};    /* frames the sweep has been at its end: view v shows its kart's own camera */
    static bool s_StartSwept[4] = {}, s_StartLeave[4] = {};   /* it has been away from there: not the first moments, before the sweep */

    static void NewRaceCameras() {
        for (s32 v = 0; v < 4; v++) {
            s_StartCam[v] = true;
            s_StartBlend[v] = 1.0f;
            s_StartHave[v] = s_StartSwept[v] = s_StartLeave[v] = false;
            s_StartThere[v] = 0;
            s_StartLive[v][0] = s_StartLive[v][1] = 0.0f;
        }
    }

    /*
     * Before the start the game sweeps players 1-4's cameras around their karts; players 5-8's stood still behind theirs (the sweep belongs to
     * the view). Until kart v or v+4 moves off the grid, view 4+v shows kart v+4 the way view v shows kart v: its camera carried over from one kart's
     * pose to the other's (kart +0x80: 3 x 4, axes in columns, translation +0xA4). Then it blends into the kart's own camera.
     * The poses are the ones at the countdown's first frame: a kart trembles while its engine revs, and with the live ones the camera trembled too
     * (view v's own camera doesn't), also player v+5's when only player v+1 held the accelerator.
     */
    static void StartSweep(u8* mgr, s32 v, u8* x) {
        if (v >= 4 || !s_StartCam[v])
            return;
        u8** cams = At<u8**>(mgr, game::CamMgrViewCams);
        u8* src = cams != nullptr ? cams[v] : nullptr;
        u8* kc[2] = { At<u8*>(CamEntry(mgr, v), 0), At<u8*>(CamEntry(mgr, drive::ExtraKart(v)), 0) };
        u8* kart[2];
        for (s32 i = 0; i < 2; i++) {
            kart[i] = kc[i] != nullptr ? At<u8*>(kc[i] - 8, game::KartCamKart) : nullptr;
            if (kart[i] == nullptr)
                return;
        }
        if (src == nullptr)
            return;
        f32 from[9];   /* eye, target, up */
        uintptr_t kind = At<uintptr_t>(src, 0) - Base();
        if (kind == 0x12AFD40) {   /* sead::LookAtCamera */
            std::memcpy(from, src + 0x38, sizeof(from));
        } else if (kind == 0x12AFDE8) {   /* sead::DirectCamera: a view matrix (rows right, up, back; the sweep's) */
            const f32* m = &At<f32>(src, 0x38);
            for (s32 i = 0; i < 3; i++) {
                from[i] = -(m[i] * m[3] + m[4 + i] * m[7] + m[8 + i] * m[11]);
                from[3 + i] = from[i] - 50.0f * m[8 + i];
                from[6 + i] = m[4 + i];
            }
        } else {
            return;
        }
        const f32* m0 = &At<f32>(kart[0], 0x80);
        const f32* mp = &At<f32>(kart[1], 0x80);
        f32 (&still)[2][12] = s_StartPose[v];
        if (s_RaceLive && !s_StartHave[v]) {   /* the race's frames begin with the countdown */
            s_StartHave[v] = true;
            std::memcpy(still[0], m0, sizeof(still[0]));
            std::memcpy(still[1], mp, sizeof(still[1]));
        }
        auto far = [](const f32* a, const f32* b, f32 r) {
            f32 dx = a[0] - b[0], dz = a[2] - b[2];
            return dx * dx + dz * dz > r * r;
        };
        if (s_StartHave[v] && (s_StartLeave[v] || far(m0 + 9, still[0] + 9, 3.0f) || far(mp + 9, still[1] + 9, 3.0f))) {
            s_StartBlend[v] -= 1.0f / 30.0f;
            if (s_StartBlend[v] <= 0.0f) {
                s_StartCam[v] = false;
                return;
            }
        }
        if (far(from, m0 + 9, 300.0f))
            return;   /* the course's fly-over */
        f32 pose[2][12];
        if (s_StartHave[v]) {
            const f32* now[2] = { m0, mp };
            for (s32 k = 0; k < 2; k++) {   /* a kart that leaves gets its live pose back, in 5 frames; one that burns out jumps and trembles on the grid */
                f32& live = s_StartLive[v][k];
                if (far(now[k] + 9, still[k] + 9, 20.0f))
                    live = live < 0.8f ? live + 0.2f : 1.0f;
                for (s32 i = 0; i < 12; i++)
                    pose[k][i] = still[k][i] + (now[k][i] - still[k][i]) * live;
            }
            m0 = pose[0];
            mp = pose[1];
        }
        auto move = [&](const f32* w, f32* out, bool dir) {
            f32 d[3], l[3];
            for (s32 i = 0; i < 3; i++)
                d[i] = w[i] - (dir ? 0.0f : m0[9 + i]);
            for (s32 c = 0; c < 3; c++)
                l[c] = m0[3 * c] * d[0] + m0[3 * c + 1] * d[1] + m0[3 * c + 2] * d[2];
            for (s32 i = 0; i < 3; i++)
                out[i] = mp[i] * l[0] + mp[3 + i] * l[1] + mp[6 + i] * l[2] + (dir ? 0.0f : mp[9 + i]);
        };
        f32 to[9];
        move(from, to, false);
        move(from + 3, to + 3, false);
        move(from + 6, to + 6, true);
        /*
         * The sweep has arrived behind the kart (about a second before "3"): on to the kart's own camera, before anybody moves. Held until GO, player 5 + v's view was pulled along by
         * kart v's rocket start and jumped back (semsem, 0.13.0-beta.9).
         */
        if (s_StartHave[v] && !s_StartLeave[v]) {
            const f32* own = &At<f32>(x, 0x38);
            auto apart = [](const f32* a, const f32* b) { return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]); };
            s_StartSwept[v] |= apart(to, own) > 400.0f;
            s_StartThere[v] = s_StartSwept[v] && apart(to, own) < 9.0f && apart(to + 3, own + 3) < 25.0f ? s_StartThere[v] + 1 : 0;
            if (s_StartThere[v] >= 10) {
                s_StartLeave[v] = true;
                LOG("startcam: player %d's own camera from here (%d mm away)", 5 + v, static_cast<s32>(100.0f * __builtin_sqrtf(apart(to, own))));
            }
        }
        if (config::Get().verbose || config::Get().selprobe) {
            static u32 s_N = 0;
            if (s_N++ % 60 == 0 && s_N < 3000)
                LOG("startcam %d: kart %d at %d %d %d, eye %d %d %d -> kart %d at %d %d %d, eye %d %d %d (own %d %d %d)", v, v, (s32)m0[9], (s32)m0[10], (s32)m0[11],
                    (s32)from[0], (s32)from[1], (s32)from[2], drive::ExtraKart(v), (s32)mp[9], (s32)mp[10], (s32)mp[11],
                    (s32)to[0], (s32)to[1], (s32)to[2], (s32)At<f32>(x, 0x38), (s32)At<f32>(x, 0x3C), (s32)At<f32>(x, 0x40));
        }
        for (s32 i = 0; i < 9; i++) {
            f32& o = At<f32>(x, 0x38 + 4 * i);
            o += (to[i] - o) * s_StartBlend[v];
        }
    }

    /* Per frame, after the camera manager's update: extra layer v's camera follows kart v+4 (what C9568 does for a view, into our copy). */
    static void UpdateExtraCameras(u8* mgr) {
        for (s32 v = 0; v < Extra(); v++) {
            bool active = false;
            u8* cam = KartCamera(mgr, drive::ExtraKart(v), active);
            u8* out = mgr + game::CamMgrOutputCams + v * game::CamMgrOutputCamSize;
            u8* x = s_XCam[v];
            std::memcpy(x, out, 0x60);   /* vtable and layout of an output camera */
            if (cam != nullptr && active && At<s32>(cam, 8) == 1) {
                for (s32 i = 0; i < 9; i++)
                    At<f32>(x, 0x38 + 4 * i) = At<f32>(cam, 0xC + 4 * i);
                f32* up = &At<f32>(x, 0x50);
                f32 n = up[0] * up[0] + up[1] * up[1] + up[2] * up[2];
                if (n > 0.0f) {
                    f32 inv = 1.0f / __builtin_sqrtf(n);
                    up[0] *= inv; up[1] *= inv; up[2] *= inv;
                }
            }
            StartSweep(mgr, v, x);
            auto update = reinterpret_cast<void (*)(u8*, u8*)>(At<uintptr_t*>(x, 0)[0x20 / 8]);
            update(x, x + 8);
            static u32 s_N[4] = {};
            if (config::Get().verbose && ++s_N[v & 3] % 300 == 1)
                LOG("layers58: extra camera %d (kart %d, %s): eye %d %d %d at %d %d %d", v, drive::ExtraKart(v), cam != nullptr && active ? "kart cam" : "view cam",
                    static_cast<s32>(At<f32>(x, 0x38)), static_cast<s32>(At<f32>(x, 0x3C)), static_cast<s32>(At<f32>(x, 0x40)),
                    static_cast<s32>(At<f32>(x, 0x44)), static_cast<s32>(At<f32>(x, 0x48)), static_cast<s32>(At<f32>(x, 0x4C)));
        }
    }

    /* spare58: the spare layer's camera follows the leader's kart camera (the last leader's while the leader has no active camera). */
    static s32 s_SpareKart = -1;

    static u8* volatile s_FirstLayer2D = nullptr;

    bool IsFirstLayer2D(const u8* layer) { return layer != nullptr && layer == s_FirstLayer2D; }

    const f32* ExtraRect(s32 k) {
        u8* xl = s_RaceLive && LayersMode() ? ExtraLayer(k) : nullptr;
        return xl != nullptr ? &At<f32>(xl, game::LayerRect) : nullptr;
    }

    s32 ExtraTarget(s32 k, const f32*& eye) {
        if (!s_RaceLive || !LayersMode() || ExtraLayer(k) == nullptr)
            return -1;
        eye = &At<f32>(s_XCam[k], 0x38);
        return k < Extra() ? drive::ExtraKart(k) : SpareCell() && k == Extra() ? s_SpareKart : -1;
    }

    const f32* ViewCamera(s32 v) {
        u8* mgr = s_RaceLive ? CameraMgr() : nullptr;
        return mgr != nullptr && v >= 0 && v < 4 ? &At<f32>(mgr + game::CamMgrOutputCams + v * game::CamMgrOutputCamSize, 0x38) : nullptr;
    }

    static void UpdateSpareCamera(u8* mgr) {
        if (!s_RaceLive || !SpareCell())
            return;   /* races only: on the character screen the extra layers draw players 5-8's podiums */
        s32 v = Extra();
        s32 lead = LeaderKart();
        bool active = false;
        u8* cam = lead >= 0 ? KartCamera(mgr, lead, active) : nullptr;
        if (cam == nullptr || !active || At<s32>(cam, 8) != 1) {
            if (s_SpareKart >= 0)
                cam = KartCamera(mgr, s_SpareKart, active);
            if (cam == nullptr || !active || At<s32>(cam, 8) != 1)
                cam = nullptr;
        } else if (lead != s_SpareKart) {
            LOG("spare58: the spare cell follows kart %d (first place)", lead);
            s_SpareKart = lead;
        }
        u8* x = s_XCam[v];
        std::memcpy(x, mgr + game::CamMgrOutputCams + v * game::CamMgrOutputCamSize, 0x60);
        if (cam != nullptr) {
            for (s32 i = 0; i < 9; i++)
                At<f32>(x, 0x38 + 4 * i) = At<f32>(cam, 0xC + 4 * i);
            f32* up = &At<f32>(x, 0x50);
            f32 n = up[0] * up[0] + up[1] * up[1] + up[2] * up[2];
            if (n > 0.0f) {
                f32 inv = 1.0f / __builtin_sqrtf(n);
                up[0] *= inv; up[1] *= inv; up[2] *= inv;
            }
        }
        reinterpret_cast<void (*)(u8*, u8*)>(At<uintptr_t*>(x, 0)[0x20 / 8])(x, x + 8);
    }

    /* Per frame, before syncCameras: base layer v = player v+1's cell, extra layer v = player v+5's cell. */
    static bool s_Placed = false;   /* PlaceLayers placed a race-layout slot this frame */

    /*
     * With 3 and more views the game draws players 1-4's in turns, two a frame, and shows a copy of the others (game.hpp ViewKeepBranch). 3CD5C8
     * gives only views 0-3 their turn; 4-7 kept -1 = drawn in every frame, so 8 players cost six views a frame instead of four. They take turns
     * like the game's own whenever those do. full58: drawn in every frame, as before 0.13.0-beta.13.
     */
    static void AlternateExtraViews() {
        u8* s = s_Scene58;
        if (s == nullptr || config::Get().full58 || At<u32>(s, game::SceneKeepCount) < 8 || At<u8*>(s, game::SceneKeepViews) == nullptr)
            return;
        bool turns = At<u8>(s, game::SceneKeepPeriod) == 2;
        for (s32 k = 0; k < 4; k++)
            At<s8>(At<u8*>(s, game::SceneKeepViews) + (4 + k) * game::KeepViewSize, game::KeepViewTurn) = turns ? static_cast<s8>(k & 1) : -1;
        static bool s_Was = false;
        if (turns != s_Was)
            LOG("layers58: players 5-8's views are drawn %s", turns ? "in turns, like players 1-4's" : "in every frame");
        s_Was = turns;
    }

    static void PlaceLayers(u8* re) {
        s_Placed = false;
        static u32 probe = 0;
        if (config::Get().selprobe && probe == 1499) {
            u8* sys = GsysSystem();
            for (u32 r = 0; sys != nullptr && r < At<u32>(sys, 0x30) && r < 2; r++) {
                u8* rd = At<u8**>(sys, 0x38)[r];
                u32 n = At<u32>(rd, 0xFC8);
                for (s32 k = 0; k < 4; k++) {
                    u8* bl = Layer(re, game::ReLayers3D, At<s32>(Slot(re, k), 4));
                    u8* xl = s_XLayer[k];
                    LOG("layers58: slot %d base %s +78 %04x +80 %02x/%02x vis %d | extra +78 %04x vis %d", k, bl ? At<const char*>(bl, 0xD8) : "-", bl ? At<u16>(bl, 0x78) : 0,
                        bl ? bl[0x80] : 0, bl ? bl[0x81] : 0, bl ? (int)LayerVisible(bl) : -1, xl ? At<u16>(xl, 0x78) : 0, xl ? (int)LayerVisible(xl) : -1);
                }
                for (s32 i = 0; i < At<s32>(rd, 0xCB8) && i < 32; i++) {
                    u8* l = At<u8**>(rd, 0xCC0)[i];
                    LOG("layers58:   frame layer [%d] %s", i, l ? At<const char*>(l, 0xD8) : "-");
                }
                LOG("layers58: renderer %u: %u layers in its list, %u drawn last frame; layer array %d / cap %d; record list cap %d; rec pool %d / %d; +78 extra %04x Sub1 %04x +80/81 %02x %02x",
                    r, n, At<u32>(rd, 0xFE8), At<s32>(rd, 0xCB8), At<s32>(rd, 0xCBC), At<s32>(rd, 0xFCC), At<s32>(rd, 0xFD8), At<s32>(rd, 0xFDC),
                    s_XLayer[1] ? At<u16>(s_XLayer[1], 0x78) : 0, At<u16>(Layer(re, game::ReLayers3D, 1), 0x78), s_XLayer[1] ? s_XLayer[1][0x80] : 0, s_XLayer[1] ? s_XLayer[1][0x81] : 0);
                for (u32 i = 0; i < n && i < 24; i++) {
                    u8* l = At<u8**>(rd, 0xFD0)[i];
                    LOG("layers58:   [%u] %p %s +24 %02x visible %d", i, l, l ? At<const char*>(l, 0xD8) : "-", l ? l[0x24] : 0, l ? (int)LayerVisible(l) : -1);
                }
            }
        }
        if (config::Get().selprobe && probe == 1498) {
            u8* sys = GsysSystem();
            for (s32 id : { 3, 15 })
                for (ptrdiff_t list : { 0x58, 0x68, 0x78 }) {
                    u8* t = At<u8*>(sys, list) + id * 0x38;
                    LOG("layers58: task id %d list +%lx: %016lx %016lx %016lx %016lx %016lx %016lx %016lx", id, static_cast<long>(list), At<u64>(t, 0), At<u64>(t, 8), At<u64>(t, 0x10),
                        At<u64>(t, 0x18), At<u64>(t, 0x20), At<u64>(t, 0x28), At<u64>(t, 0x30));
                }
        }
        if (config::Get().selprobe && ++probe == 1500) {   /* every word where slot 1's layer and extra layer 1 differ */
            u8* a = Layer(re, game::ReLayers3D, At<s32>(Slot(re, 1), 4));
            u8* b = s_XLayer[1];
            if (a != nullptr && b != nullptr)
                for (s32 w = 0; w < 0x1090; w += 4) {
                    u32 x = At<u32>(a, w), y = At<u32>(b, w);
                    if (x != y && !(((x >> 24) == 0x21 || (x >> 24) == 0x38 || (x >> 24) == 0x39 || x == 0x21) && ((y >> 24) == 0x21 || (y >> 24) == 0x39 || (y >> 24) == 0x38 || y == 0x21)))
                        LOG("layerdiff +%03x Sub1 %08x extra %08x", w, x, y);
                }
        }
        u8* mgr = CameraMgr();
        f32 sc = At<f32>(re, game::ReScale);
        bool shown[4] = {};
        if (config::Get().stateprobe && mgr != nullptr && !OnKartCamera(mgr, 0)) {   /* intro / goal: what the views' layers do */
            static u32 s_N = 0;
            if (s_N++ % 60 == 0)
                for (s32 v = 0; v < 4; v++) {
                    u8* slot = Slot(re, v);
                    u8* l3 = Layer(re, game::ReLayers3D, At<s32>(slot, 4));
                    u8* xl = s_XLayer[v];
                    LOG("layers58 intro: v %d r %d base vis %d rect %d %d %d %d | extra vis %d rect %d %d %d %d", v, At<s32>(slot, 0x14),
                        l3 ? (int)LayerVisible(l3) : -1, l3 ? (s32)At<f32>(l3, game::LayerRect) : 0, l3 ? (s32)At<f32>(l3, game::LayerRect + 4) : 0,
                        l3 ? (s32)At<f32>(l3, game::LayerRect + 8) : 0, l3 ? (s32)At<f32>(l3, game::LayerRect + 12) : 0, xl ? (int)LayerVisible(xl) : -1,
                        xl ? (s32)At<f32>(xl, game::LayerRect) : 0, xl ? (s32)At<f32>(xl, game::LayerRect + 4) : 0, xl ? (s32)At<f32>(xl, game::LayerRect + 8) : 0,
                        xl ? (s32)At<f32>(xl, game::LayerRect + 12) : 0);
                }
        }
        for (s32 v = 0; v < Extra(); v++) {
            u8* slot = Slot(re, v);
            s32 r = At<s32>(slot, 0x14);
            if (r < 4 || r > 7)
                continue;
            u8* l3 = Layer(re, game::ReLayers3D, At<s32>(slot, 4));
            u8* xl = s_XLayer[v];
            if (l3 == nullptr || xl == nullptr)
                continue;
            {
                static u32 n = 0;
                if (config::Get().verbose && ++n % 600 == 1) {
                    LOG("layers58: place v %d re %p r %d base %p extra %p vis %d->", v, re, r, l3, xl, (int)LayerVisible(xl));
                    u8* sys = GsysSystem();
                    u8* rd = At<u8**>(sys, 0x38)[0];
                    char buf[200];
                    s32 p = 0;
                    for (s32 i = 0; i < At<s32>(rd, 0xCB8) && i < 24 && p < 180; i++) {
                        u8* l = At<u8**>(rd, 0xCC0)[i];
                        p += std::snprintf(buf + p, sizeof(buf) - p, "%d,", l ? At<s32>(l, 0x84) : -1);
                    }
                    buf[p] = 0;
                    LOG("layers58: renderer 0 frame layers (ids): %s  extra active-check flags +78 %04x vfn80 %d", buf, At<u16>(xl, 0x78),
                        (int)(reinterpret_cast<bool (*)(u8*)>(At<uintptr_t*>(xl, 0)[0x80 / 8]))(xl));
                }
            }
            ShowAgain(v);
            bool onKart = mgr != nullptr && OnKartCamera(mgr, v);
            f32 rc[4], rx[4];
            ShareRect(re, v, r, 0, rc);
            ShareRect(re, v, r, 1, rx);
            if (v == 0)
                s_FirstLayer2D = Layer(re, game::ReLayers2D, At<s32>(slot, 8));
            SetLayerRect(l3, rc, sc);
            SetLayerRect(xl, rx, sc);
            u8* vb = At<u8*>(l3, game::LayerViewBlock);
            if (vb != nullptr) {
                At<f32>(vb, 0xB0) = (rc[2] - rc[0]) / (rc[3] - rc[1]);
                vb[0x8] = 1;
                std::memcpy(s_XVb[v], vb, 0xC0);
                At<f32>(s_XVb[v], 0xB0) = (rx[2] - rx[0]) / (rx[3] - rx[1]);
                s_XVb[v][0x8] = 1;
            }
            At<u8*>(xl, game::LayerViewBlock) = s_XVb[v];
            At<u32>(xl, game::Layer3DFlags) = At<u32>(l3, game::Layer3DFlags);
            /* kart v+4's camera (UpdateExtraCameras falls back to view v's own camera while that kart camera isn't active): player v+5
             * keeps their kart camera when player v+1 finishes and view v turns to the goal camera */
            At<u8*>(xl, 0x68) = s_XCam[v];
            if (!LayerVisible(xl) && !config::Get().xhide58) {
                SetLayerVisible(xl, true);
                static u32 m = 0;
                if (config::Get().verbose && ++m % 600 == 1)
                    LOG("layers58: set visible -> %d (+78 %04x)", (int)LayerVisible(xl), At<u16>(xl, 0x78));
            }
            s_XShown[v] = true;
            shown[v] = true;
            s_Placed = true;
            {
                static u32 s_N = 0;
                if (config::Get().verbose && v == 0 && s_Scene58 != nullptr && ++s_N % 400 == 2)
                    for (u32 k = 0; k < 8 && k < At<u32>(s_Scene58, 0xF0); k++) {
                        u8* sv = At<u8*>(s_Scene58, 0xF8) + k * 0x3E0;
                        u8* ol = At<u8*>(sv, 0x390);
                        LOG("layers58: scene view %u idx %u owner %p rect %d %d %d %d  owner rect %d %d %d %d", k, sv[8], ol,
                            (int)At<f32>(sv, 0x3C8), (int)At<f32>(sv, 0x3CC), (int)At<f32>(sv, 0x3D0), (int)At<f32>(sv, 0x3D4),
                            ol ? (int)At<f32>(ol, 0x50) : 0, ol ? (int)At<f32>(ol, 0x54) : 0, ol ? (int)At<f32>(ol, 0x58) : 0, ol ? (int)At<f32>(ol, 0x5C) : 0);
                    }
            }
            /* HUDs: player v+1's stays on view v's 2D layer (its cell); player v+5's is drawn by the full-screen race HUD layer,
             * scaled into its cell (layout space 1280 x 720, origin in the centre, y up like the rects) */
            {
                const f32 (&full)[4] = *reinterpret_cast<const f32 (*)[4]>(Rect(re, 1));
                f32 fw = full[2] - full[0], fh = full[3] - full[1];
                f32 xe[4] = { (rx[2] - rx[0]) / fw, (rx[3] - rx[1]) / fh,
                              ((rx[0] + rx[2]) - (full[0] + full[2])) * 0.5f / fw * 1280.0f,
                              ((rx[1] + rx[3]) - (full[1] + full[3])) * 0.5f / fh * 720.0f };
                hud::Split(v, onKart, xe);
            }
        }
        if (s_Placed && SpareCell()) {
            s32 v = Extra();
            u8* slot = Slot(re, v);
            u8* l3 = Layer(re, game::ReLayers3D, At<s32>(slot, 4));
            u8* xl = s_XLayer[v];
            u8* vb = l3 != nullptr ? At<u8*>(l3, game::LayerViewBlock) : nullptr;
            if (xl != nullptr && vb != nullptr) {
                f32 rx[4];
                Cell(re, 4 + v, rx);
                SetLayerRect(xl, rx, sc);
                std::memcpy(s_XVb[v], vb, 0xC0);
                At<f32>(s_XVb[v], 0xB0) = (rx[2] - rx[0]) / (rx[3] - rx[1]);
                s_XVb[v][0x8] = 1;
                At<u8*>(xl, game::LayerViewBlock) = s_XVb[v];
                At<u32>(xl, game::Layer3DFlags) = At<u32>(l3, game::Layer3DFlags);
                At<u8*>(xl, 0x68) = s_XCam[v];
                if (!LayerVisible(xl) && !config::Get().xhide58)
                    SetLayerVisible(xl, true);
                s_XShown[v] = true;
                shown[v] = true;
            }
        }
        if (s_Placed)
            AlternateExtraViews();
        if (!s_Placed && !s_RaceLive)
            return;   /* another render engine (no race layout): leave the extra layers as the race engine set them */
        /* (in a race with nothing placed, e.g. the course intro: view 0 full screen, views 1-3 hidden, the extra layers are hidden too) */
        for (s32 v = 0; v < 4; v++)
            if (!shown[v] && s_XShown[v] && s_XLayer[v] != nullptr) {
                SetLayerVisible(s_XLayer[v], false);
                s_XShown[v] = false;
            }
    }

    void OnDrawTV() { s_Draws = s_Draws + 1; }

    bool ExtraShown() {
        for (bool b : s_XShown)
            if (b) return true;
        return false;
    }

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
        if (config::Get().selprobe) {   /* probe: the gsys layer id table (ids the extra 3D layers could use) */
            static bool once = false;
            u8* sys = *reinterpret_cast<u8**>(*reinterpret_cast<uintptr_t*>(Base() + 0x12FA5E0));
            if (!once && sys != nullptr) {
                once = true;
                u32 n = At<u32>(sys, 0x40);
                u8** ids = At<u8**>(sys, 0x48);
                LOG("layers: gsys %p, %u layer ids, renderers %u", sys, n, At<u32>(sys, 0x30));
                for (u32 i = 0; i < n && i < 64 && ids != nullptr; i++) {
                    u8* l = ids[i];
                    const char* nm = l ? At<const char*>(l, 0xD8) : nullptr;
                    LOG("layers: id %u %p %s vt+%lx renderer %u", i, l, nm ? nm : "-", l ? *reinterpret_cast<uintptr_t*>(l) - Base() : 0, l ? At<u32>(l, 0x84) : 0);
                }
                for (u32 r = 0; r < At<u32>(sys, 0x30) && r < 4; r++) {
                    u8* rd = At<u8**>(sys, 0x38)[r];
                    LOG("layers: renderer %u %p list %u", r, rd, rd ? At<u32>(rd, 0xFC8) : 0);
                }
            }
        }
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
                gpupool::SetRace(false);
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
    /*
     * Character screen (menu layout 3, 5-8 players): extra layer v is player v+5's podium view, two banner rows below player v+1's
     * (selscreen::RowStep2), with the same camera and projection (the four podium shots are one static shot).
     */
    /*
     * The menu karts' per-view visibility (16D07C's menu branch, per kart per frame: 173448 mode 1 / E0CA0 / 173588, a fade per view,
     * on where the view's camera targets the kart) only covers views 0-3; views 4-7 keep whatever they had. The same calls for views
     * 4-7: kart k is shown in view k only (karts 4-7 exist with podium58).
     */
    /*
     * The menu presenter's per-player calls (4 player entries 0x138 apart; reached through 8-byte thunks at 427654.., too short to
     * hook side by side): the director's karts call them with their player index, so karts 4-7 asked for entries 4-7 (past the
     * presenter's data; 13D424 for kart 4 froze the game). Players outside 0-3 are dropped, so karts 4-7 can go through the game's own
     * request / character path. (430D7C, 4 instructions, is left alone.)
     */
#define PODIUM_UI_GUARD(addr) \
    HOOK_DEFINE_TRAMPOLINE(UiGuard_##addr) { \
        static void Callback(u8* ui, s32 idx, u64 a, u64 b) { \
            if (idx < 0 || idx >= 4) \
                return; \
            Orig(ui, idx, a, b); \
        } \
    };
    PODIUM_UI_GUARD(430E58)   /* 13D424 -> 148108 -> 427698: the platform's "ticket" animation for the requesting player */
    PODIUM_UI_GUARD(430D5C)   /* 148444 -> 427654: the platform's settings for the kart's player */
#undef PODIUM_UI_GUARD

    static u8* MenuKartEntry(s32 k);

    /* podium8chars: what karts 4-7 were last asked to load, and which of players 5-8 were seen idle since (podium guard) */
    static u64 s_Asked[4] = { ~0ull, ~0ull, ~0ull, ~0ull };
    static s32 s_Seen = 0;
    static u64 s_Pick[4] = {};   /* players 5-8's picks as they are now (s_Asked: the ones their karts were loaded for) */

    static u8* s_PlacedUnit[4] = {};   /* podium karts 5-8 whose model has been reset for the platform (PlatformKart) */
    static bool s_MenuKarts = false;   /* the last kart director built is the menu's 8-kart one */

    /* The menu's new karts 4-7 hold nothing yet, whatever the last ones were asked for. */
    void NewKartDirector(bool menu8) {
        s_MenuKarts = menu8;
        if (!menu8) {
            NewRaceCameras();
            return;
        }
        for (bool& c : s_StartCam)
            c = false;
        for (u64& a : s_Asked)
            a = ~0ull;
        for (u8*& u : s_PlacedUnit)
            u = nullptr;   /* a new kart may reuse an old one's address */
        s_Seen = 0;
    }

    void InstallPodiumHooks() {
        UiGuard_430E58::InstallAtOffset(0x430E58);
        UiGuard_430D5C::InstallAtOffset(0x430D5C);
    }

    /*
     * podium8chars: players 5-8's podium karts (karts 4-7 of podium58's 8-kart menu director) show their own characters. As in a race,
     * racers 4-7 have resource records of their own (the record setup gives them records when they are typed as humans while the director
     * initialises, main.cpp) and the racer manager's load step fills them from players 5-8's picks (racers.cpp). A kart reads its character
     * through Kart::playerInfo = the current record of its racer (884B50): karts 4-7 get racer k's own record once it is loaded, player
     * k-4's before (the screen's first build: an empty record gives the menu's gold-coin placeholder, whose bone indices then broke the next
     * load's animation code).
     */
    static u8* RacerRecord(s32 k) {
        u8* rm = reinterpret_cast<u8* (*)()>(Base() + 0x8ACE44)();
        if (rm == nullptr || k < 0 || k >= 12)
            return nullptr;
        u8* r = rm + k * 0x20;
        return At<u8*>(r, 0x160 + (At<s32>(r, 0x170) == 1 ? 8 : 0));
    }

    u8* PodiumPlayerInfo(s32 kart) {
        if (!config::Get().podium8chars || kart < 4 || kart >= 8)
            return nullptr;
        u8* rec = RacerRecord(kart);
        return rec != nullptr && At<u8*>(rec, 0xD38) != nullptr && rec[0xD60] != 0 && At<s32>(rec, 0xD4C) >= 0 ? rec : nullptr;
    }

    constexpr f32 PodiumZoom = 0.75f;   /* camera distance of players 5-8's podium shots, relative to the game's */

    static u8* MenuKartEntry(s32 k) {
        u8* sc = reinterpret_cast<u8* (*)(s32)>(Base() + game::SceneState)(4);
        u8* a = sc != nullptr ? At<u8*>(sc, 0x1B0) : nullptr;
        u8* dir = a != nullptr ? At<u8*>(a, 0x238) : nullptr;
        return dir != nullptr && k < At<s32>(dir, game::DirectorKartCount) ? At<u8**>(dir, game::DirectorKarts)[k] : nullptr;
    }

    static bool MenuKartState(s32 kart, s32 state) {
        u8* k = MenuKartEntry(kart);
        return k != nullptr && At<s32>(k, 0x358) == state;
    }

    bool MenuKartWaiting(s32 kart) { return MenuKartState(kart, 4); }
    bool MenuKartIdle(s32 kart) { return MenuKartState(kart, 3); }

    static void MenuKartViews() {
        u8* sc = reinterpret_cast<u8* (*)(s32)>(Base() + game::SceneState)(4);
        u8* a = sc != nullptr ? At<u8*>(sc, 0x1B0) : nullptr;
        u8* dir = a != nullptr ? At<u8*>(a, 0x238) : nullptr;
        if (dir == nullptr)
            return;
        s32 n = At<s32>(dir, game::DirectorKartCount);
        if (config::Get().selprobe) {
            static u32 s_N = 0;
            if (s_N++ % 300 == 0) {
                s32 st[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
                for (s32 k = 0; k < n && k < 8; k++)
                    if (u8* kk = At<u8**>(dir, game::DirectorKarts)[k])
                        st[k] = At<s32>(kk, 0x358);
                LOG("podium58: menu karts %d, states %d %d %d %d | %d %d %d %d", n, st[0], st[1], st[2], st[3], st[4], st[5], st[6], st[7]);
            }
        }
        bool allIdle = true;
        for (s32 k = 0; k < n; k++)
            if (u8* kart = At<u8**>(dir, game::DirectorKarts)[k])
                allIdle = allIdle && At<s32>(kart, 0x358) == 3;
        for (s32 k = 0; k < n && k < 8; k++) {
            u8* kart = At<u8**>(dir, game::DirectorKarts)[k];
            if (kart == nullptr || At<u8*>(kart, 8) == nullptr)
                continue;
            if (k >= 4) {
                /*
                 * Player k+1's pick changed: the kart waits for its record (state 4, what the menu's 3DEF38 does for players 1-4) and the
                 * racer manager's load step 5 loads racer k's record from the configs; the director's own filter / swap / load callbacks
                 * then reload the kart, once. By the game's own rules (3DECB4): every kart idle (state 3), players 1-4's too, and through
                 * 88259C(manager, mask), which refuses while a step runs (+0x5050) and marks its own. A step asked for past those (618DD0
                 * directly, only karts 4-7 idle) while players 1-4's pick was loading lost one of the two (a kart waiting forever) or
                 * replaced the files a kart was being built from (null model, crash in 68E9F4); an earlier version that didn't wait for
                 * karts 4-7 either overflowed the kart's set heap (the podium "freeze" of rounds 1-7).
                 */
                u32 chara, body, tire, glider;
                if (config::Get().podium8chars && racers::PodiumPick(k - 4, chara, body, tire, glider)
                    && !racers::MiiMissing(chara) && body < 0x100 && tire < 0x100) {   /* (-1: not chosen yet; a kart asked for with that never loads) */
                    static s32 s_State[4] = { 3, 3, 3, 3 };
                    /* the whole pick, as one number; asked for once it has stood still a moment (3DECB4 waits 20 updates, too) */
                    u64 pick = static_cast<u64>(selscreen::BColour(k - 4, chara)) << 32 | (chara & 0xFF) | (body & 0xFF) << 8 | (tire & 0xFF) << 16 | (glider & 0xFF) << 24;
                    static u32 s_Still[4] = {};
                    s_Still[k - 4] = pick == s_Pick[k - 4] ? s_Still[k - 4] + 1 : 0;
                    s_Pick[k - 4] = pick;
                    s_State[k - 4] = At<s32>(kart, 0x358);
                    u8* rm = reinterpret_cast<u8* (*)()>(Base() + 0x8ACE44)();
                    bool idle = s_State[0] == 3 && s_State[1] == 3 && s_State[2] == 3 && s_State[3] == 3;
                    /* the podium guard (config.cpp): armed from the request until karts 4-7 are idle again, checked once all
                     * four were seen */
                    s_Seen |= 1 << (k - 4);
                    if (idle && s_Seen == 0xF && pick == s_Asked[k - 4])
                        config::PodiumGuardDisarm();
                    if (pick != s_Asked[k - 4] && s_Still[k - 4] > 20 && rm != nullptr && allIdle && At<u64>(rm, 0x5050) == 0) {
                        u8 views = kart[0x362];
                        kart[0x362] = static_cast<u8>(1u << k);   /* the views its models are shown in (16E184 at the end of the load) */
                        At<s32>(kart, 0x35C) = 0;
                        At<s32>(kart, 0x358) = 4;
                        if ((reinterpret_cast<u32 (*)(u8*, u32)>(Base() + 0x88259C)(rm, 1u << k) & 1) == 0) {   /* busy after all: next update */
                            At<s32>(kart, 0x358) = 3;
                            kart[0x362] = views;
                        } else {
                            allIdle = false;
                            config::PodiumGuardArm();
                            s_Asked[k - 4] = pick;
                            LOG("podium8chars: player %d's kart: character %d, body %d, tires %d, glider %d", k + 1, static_cast<s32>(chara),
                                static_cast<s32>(body), static_cast<s32>(tire), static_cast<s32>(glider));
                        }
                    }
                }
            }
            /*
             * Karts 4-7 are nobody's in views 0-3 either: a new kart is on in every view until its first load is done, and kart 4 (a Mario until
             * then) stands where each of players 1-4 sees their own kart: "Mario and the character I am on, overlapping" (a console, 5 players).
             */
            const s32 first = k < 4 ? 4 : 0;
            {   /* the kart's character models (its current set of two, entry +0x248 + set * 0x78, models at node +0x10): 113C88(model, on, view) */
                u32 set = At<u32>(kart, 0x348);
                u8* head = kart + 0x248 + (set > 1 ? 0 : set) * 0x78;
                s32 guard = 0;
                for (u8* node = At<u8*>(head, 8); node != nullptr && node != head && guard++ < 32; node = At<u8*>(node, 8))
                    for (s32 v = first; v < 8; v++)
                        reinterpret_cast<void (*)(u8*, u32, u32)>(Base() + 0x113C88)(At<u8*>(node, 0x10), k == v, v);
            }
            for (s32 v = first; v < 8; v++) {
                bool on = k == v;
                /* what 16D07C's menu branch does per view: mode 1 keeps the models in the view and sets their per-view fade */
                /* 16D07C's per-view switches (173020: body unit+0x50, drivers unit+0x60, effects unit+0x70; E0C14: kart model +
                 * shadow; mask +0x48). Without them views 4-7 show karts 0-3 overlapping (their view bits 4-7 stay at the default). */
                reinterpret_cast<void (*)(u8*, u32, u32)>(Base() + 0x173020)(At<u8*>(kart, 8), on, v);
                reinterpret_cast<void (*)(u8*, u32, u32, u32)>(Base() + 0xE0C14)(At<u8*>(kart, 0x10), on, on, v);
                At<u32>(kart, 0x48) = on ? At<u32>(kart, 0x48) | (1u << v) : At<u32>(kart, 0x48) & ~(1u << v);
            }
        }
    }

    static bool s_OnPlatform[4] = {};

    /*
     * While a player is on the glider column their kart holds its glider out and the camera rises to show it: the menu controller of karts 1-4
     * does both in 148B50 (controller, on, at once, move the camera, end pose) and blends the camera in 147AB4 (eye +0x8C, look-at +0x98,
     * up +0xA4). Player 5 + v's kart has no running controller (PlatformKart), so these two run on a copy of player v + 1's.
     */
    constexpr u32 MenuCtlSize = 0x1C0;
    alignas(16) static u8 s_Ctl[4][MenuCtlSize];
    static bool s_CtlOn[4] = {};

    static void GliderView(s32 v, u8* ctlV) {
        s32 col = selscreen::BColumn(v);
        u8* kart = MenuKartEntry(4 + v);
        if (col < 0 || kart == nullptr || At<s32>(ctlV, 0xC4) == 3) {
            /* back on the character screen from the glider column: put it away at once (seen: player 5's stayed out) */
            if (col < 0 && s_CtlOn[v] && s_Ctl[v][0xD7] != 0 && kart != nullptr && At<s32>(kart, 0x358) == 3)
                reinterpret_cast<void (*)(u8*, u32, u32, u32, u8*)>(Base() + 0x148B50)(s_Ctl[v], 0, 1, 1, nullptr);
            s_CtlOn[v] = false;
            return;
        }
        u8* c = s_Ctl[v];
        auto glider = [&](bool on) { reinterpret_cast<void (*)(u8*, u32, u32, u32, u8*)>(Base() + 0x148B50)(c, on, 0, 1, nullptr); };
        if (!s_CtlOn[v]) {
            s_CtlOn[v] = true;
            std::memcpy(c, ctlV, MenuCtlSize);
            for (s32 off : { 0x130, 0x140, 0x150, 0x160 })   /* the pose it moves to: in itself */
                At<u8*>(c, off) = c + (At<u8*>(c, off) - ctlV);
            At<s32>(c, 0xC0) = 4 + v;   /* whose kart (director +0x50 list) */
            c[0xD7] = 1;
            glider(false);
        }
        bool out = col == 2 && !selscreen::BPartsReady(v);   /* "Ready!" puts it away, as for players 1-4 */
        if ((c[0xD7] != 0) != out && At<s32>(kart, 0x358) == 3)   /* (3: its models are loaded) */
            glider(out);
        reinterpret_cast<void (*)(u8*)>(Base() + 0x147AB4)(c);
    }

    /*
     * Which way player 5 + v's kart faces. Players 1-4's controllers keep an angle of their own (+0xDC): it stands still on the character screen, turns
     * slowly on the parts screen (1495F4, state 10), and "Ready!" spins it round to the front once (149630, state 11: faster up to 0.3, slower over the
     * last quarter). Copied from kart v, player 5's kart spun when player 1 pressed (console report on 0.13.0-beta.13).
     */
    struct Turn {
        f32 angle, speed, left;
        bool ready, turning, parts;
    };
    static Turn s_Turn[4] = {};
    static f32 TurnStep(s32 v, f32 front) {
        constexpr f32 Round = 6.2831855f;
        Turn& t = s_Turn[v];
        bool ready = selscreen::BPartsReady(v);
        bool parts = ready || selscreen::BColumn(v) >= 0;
        if (ready && !t.ready) {
            t.left = Round - (t.angle - front);
            if (t.left < 0.1745329f)
                t.left += Round;
            t.turning = true;
        } else if (parts && !ready && (t.ready || !t.parts)) {
            t.angle = front;
            t.speed = 0.009f;
            t.turning = false;
        }
        t.ready = ready;
        t.parts = parts;
        if (t.turning) {
            t.speed = t.left > 1.5707964f ? std::min(t.speed + 0.05f, 0.3f) : std::max(t.speed - 0.025f, 0.001f);
            t.left -= t.speed;
            t.angle += t.speed;
            if (t.left <= 0.0f) {
                t.turning = false;
                t.angle = front;
            }
        } else {
            t.angle = parts && !ready ? t.angle + t.speed : front;
        }
        if (t.angle > Round)
            t.angle -= Round;
        return t.angle;
    }

    /* the pose turned about the vertical so that the kart faces "angle" (14824C: front = sin, 0, cos) */
    static void FaceTo(f32* pose, f32 angle) {
        auto sine = reinterpret_cast<f32 (*)(f32)>(Base() + 0xB52B40);
        auto cosine = reinterpret_cast<f32 (*)(f32)>(Base() + 0xB52B50);
        f32 x = pose[6], z = pose[8], len2 = x * x + z * z;
        if (len2 < 0.01f)
            return;
        f32 len = __builtin_sqrtf(len2), s0 = x / len, c0 = z / len, s1 = sine(angle), c1 = cosine(angle);
        f32 c = c1 * c0 + s1 * s0, s = s1 * c0 - c1 * s0;
        for (s32 col = 0; col < 9; col += 3) {
            f32 px = pose[col], pz = pose[col + 2];
            pose[col] = px * c + pz * s;
            pose[col + 2] = pz * c - px * s;
        }
    }

    static bool s_React[4] = {};
    static s32 s_ReactAge[4] = {};
    void PodiumReact(s32 v, bool on) {
        if (v < 0 || v >= 4 || v >= config::g_RequestedPlayers - 4)
            return;
        s_React[v] = on;
        s_ReactAge[v] = 0;
    }

    /* The character on the podium is the one that was picked (not the one before, which was cut off in the middle of its wave: semsem, 0.13.0-beta.9). */
    static bool PickLoaded(s32 v) {
        return !config::Get().podium8chars || s_Pick[v] == 0 || (s_Pick[v] == s_Asked[v] && MenuKartIdle(4 + v));
    }

    void PlatformKart(s32 v, u8* kartV, u8* unit, u64 model) {
        s_OnPlatform[v] = false;
        u8* ctlV = kartV != nullptr ? At<u8*>(kartV, 0x30) : nullptr;
        u8* unitV = kartV != nullptr ? At<u8*>(kartV, 8) : nullptr;
        if (ctlV == nullptr || unitV == nullptr || unit == nullptr || model == 0)   /* (kart v parked itself: its pose is the parking place) */
            return;
        u8* bodyV = At<u8*>(unitV, 0x28);
        if (bodyV == nullptr)
            return;
        f32 pose[12];   /* 3 x 4, column-major: the body's (181ED4 writes it at +8) */
        std::memcpy(pose, bodyV + 8, sizeof(pose));
        FaceTo(pose, TurnStep(v, At<f32>(ctlV, 0x68) * (6.2831855f / 360.0f)));
        if (s_PlacedUnit[v] != unit) {   /* the first time: what 1481C8 does when a controller leaves the parked state (model reset, physics bones) */
            s_PlacedUnit[v] = unit;
            reinterpret_cast<void (*)(u64)>(Base() + 0xE1A9C)(model);
            reinterpret_cast<void (*)(u8*, u32)>(Base() + 0x691538)(At<u8*>(reinterpret_cast<u8*>(model), 0x30), 3);
        }
        reinterpret_cast<void (*)(u8*, const f32*)>(Base() + 0x172C58)(unit, pose);
        GliderView(v, ctlV);
        if (s_React[v] && ++s_ReactAge[v] > 2 && (PickLoaded(v) || s_ReactAge[v] > 600)) {
            s_React[v] = false;
            if (s_ReactAge[v] > 3)
                LOG("podium8chars: player %d's character was picked %d frames before it was there", 5 + v, s_ReactAge[v]);
            reinterpret_cast<void (*)(u64)>(Base() + 0xE1B34)(model);   /* the driver's gesture and voice */
        }
        At<f32>(unit, 0x11C) = 1.0f;   /* its size (14824C: 0.7 -> 1 while it pops up) */
        /* kart v itself still parked (the screen's first moments; the place in ParkKart): then this one is, too */
        s_OnPlatform[v] = !(pose[9] > -121.0f && pose[9] < -119.0f && pose[11] > -121.0f && pose[11] < -119.0f);
    }

    void ParkKart(s32 v, u8* unit) {
        s_OnPlatform[v] = false;
        /* column-major 3 x 4: no rotation, where the menu keeps karts 1-4 while no player has them (unit +0x2A8 in the podium58 probe) */
        static const f32 Pose[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, -120.0f, 5.9f, -120.0f };
        reinterpret_cast<void (*)(u8*, const f32*)>(Base() + 0x172C58)(unit, Pose);
    }

    static void PlaceMenuPodiums(u8* re) {
        if (!config::Get().podium8chars)
            MenuKartViews();
        f32 sc = At<f32>(re, game::ReScale);
        s32 need = config::g_RequestedPlayers - 4;
        for (s32 v = 0; v < 4; v++) {
            u8* slot = Slot(re, v);
            s32 r = At<s32>(slot, 0x14);
            u8* l3 = Layer(re, game::ReLayers3D, At<s32>(slot, 4));
            u8* xl = s_XLayer[v];
            if (xl == nullptr)
                continue;
            /* own karts (podium8chars): nothing until the kart is on its platform. Its parked place showed for the screen's first moments: a small kart from behind. */
            bool waiting = config::Get().podium8chars && s_MenuKarts && !s_OnPlatform[v];
            if (v >= need || r < 8 || r > 11 || l3 == nullptr || !LayerVisible(l3) || waiting) {
                if (s_XShown[v]) {
                    SetLayerVisible(xl, false);
                    s_XShown[v] = false;
                }
                continue;
            }
            for (s32 i = 0; i < 4; i++)
                At<f32>(xl, game::LayerRect + 4 * i) = At<f32>(l3, game::LayerRect + 4 * i) - (i % 2 == 1 ? selscreen::RowStep2() * sc : 0.0f);
            if (u8* vb = At<u8*>(l3, game::LayerViewBlock)) {
                std::memcpy(s_XVb[v], vb, 0xC0);
                s_XVb[v][0x8] = 1;
            }
            At<u8*>(xl, game::LayerViewBlock) = s_XVb[v];
            /*
             * Like the race's extra views: the camera follows its own kart. Karts 4-7 stay where the menu parked them (their drawn models
             * don't follow a new pose), so view 4+v gets the podium camera moved with kart v's pose onto kart 4+v's: the shot keeps
             * the podium's angle and turns with kart v's turntable. Poses: director entry +0x80, 3 x 4 column-major (translation +0xA4).
             */
            if (u8* src = At<u8*>(l3, 0x68)) {
                u8* x = s_XCam[v];
                std::memcpy(x, src, 0x60);
                u8* e0 = MenuKartEntry(v);
                u8* ep = MenuKartEntry(4 + v);
                if (!s_OnPlatform[v] && e0 != nullptr && ep != nullptr) {   /* on the platform: the podium's own camera */
                    const f32* m0 = &At<f32>(e0, 0x80);
                    const f32* mp = &At<f32>(ep, 0x80);
                    /* world point w around kart v -> the same point around kart 4+v: mp.R * m0.R^T * (w - m0.t) + mp.t */
                    auto move = [&](const f32* w, f32* out, bool dir) {
                        f32 d[3], l[3];
                        for (s32 i = 0; i < 3; i++)
                            d[i] = w[i] - (dir ? 0.0f : m0[9 + i]);
                        for (s32 c = 0; c < 3; c++)
                            l[c] = m0[3 * c] * d[0] + m0[3 * c + 1] * d[1] + m0[3 * c + 2] * d[2];
                        for (s32 i = 0; i < 3; i++)
                            out[i] = mp[i] * l[0] + mp[3 + i] * l[1] + mp[6 + i] * l[2] + (dir ? 0.0f : mp[9 + i]);
                    };
                    f32 eye[3], at[3], up[3];
                    move(&At<f32>(src, 0x38), eye, false);
                    move(&At<f32>(src, 0x44), at, false);
                    move(&At<f32>(src, 0x50), up, true);
                    /* the platform karts are drawn larger than parked ones: move in toward the kart (not the look-at point, 70 beyond it) */
                    const f32 mid0[3] = { m0[9], m0[10] + 4.0f, m0[11] };
                    f32 mid[3];
                    move(mid0, mid, false);
                    for (s32 i = 0; i < 3; i++)
                        eye[i] = mid[i] + (eye[i] - mid[i]) * PodiumZoom;
                    std::memcpy(&At<f32>(x, 0x38), eye, sizeof(eye));
                    std::memcpy(&At<f32>(x, 0x44), at, sizeof(at));
                    std::memcpy(&At<f32>(x, 0x50), up, sizeof(up));
                } else if (s_OnPlatform[v] && s_CtlOn[v]) {   /* choosing parts: the camera follows this player's own column */
                    std::memcpy(&At<f32>(x, 0x38), s_Ctl[v] + 0x8C, 0x24);
                }
                reinterpret_cast<void (*)(u8*, u8*)>(At<uintptr_t*>(x, 0)[0x20 / 8])(x, x + 8);
                At<u8*>(xl, 0x68) = x;
            }
            At<u32>(xl, game::Layer3DFlags) = At<u32>(l3, game::Layer3DFlags);   /* the podium layers' bit 2: drawn over the 2D background */
            if (!LayerVisible(xl))
                SetLayerVisible(xl, true);
            s_XShown[v] = true;
            /* the platform: the menu presenter's entry v (398898()+0x270 -> +0x70, entries 0x138 apart at +0x568, model +8) in view 4+v too */
            u8* scn = reinterpret_cast<u8* (*)()>(Base() + 0x398898)();
            u8* ux = scn != nullptr ? At<u8*>(scn, 0x270) : nullptr;
            u8* pr = ux != nullptr ? At<u8*>(ux, 0x70) : nullptr;
            /* and only that one: the other three stand at the same place until the screen closes, where players 2 and 4's slide off to the other side */
            u8* model = nullptr;
            for (s32 e = 0; e < 4 && pr != nullptr; e++)
                if (u8* m = At<u8*>(pr, 0x568 + e * 0x138 + 8)) {
                    reinterpret_cast<void (*)(u8*, u32, u32)>(Base() + 0x68FA38)(m, e == v ? 1 : 0, 4 + v);
                    if (e == v)
                        model = m;
                }
            static u32 s_N = 0;
            if (config::Get().verbose && ++s_N % 600 == 1)
                LOG("podium8: view %d rect %.0f %.0f %.0f %.0f cam %p platform %p", 4 + v, At<f32>(xl, game::LayerRect), At<f32>(xl, game::LayerRect + 4),
                    At<f32>(xl, game::LayerRect + 8), At<f32>(xl, game::LayerRect + 12), At<u8*>(xl, 0x68), model);
        }
    }

    void BeforeSyncCameras(u8* re) {
        if (config::Get().widebattle58 && s_XReady && !LayersMode())
            HideExtraLayers();
        /* with any player count: the hidden karts 4-7 need files of their own, too (racers::PodiumPick) */
        if (config::Get().podium8chars && s_MenuKarts && re != nullptr && sel::KartsUp())
            MenuKartViews();
        if (LayersMode()) {
            s_Placed = false;
            if (config::Get().podium8 && re != nullptr && sel::SelectUp() && At<s32>(re, game::ReLayout) == 3 && config::g_RequestedPlayers > 4) {
                PlaceMenuPodiums(re);
                return;
            }
            if (On() && re != nullptr && Extra() > 0 && s_RaceLive)
                PlaceLayers(re);
            else
                HideExtraLayers();
            if (!(Grid() && s_RaceLive))
                return;
        }
        bool shared[4] = {};
        if (config::Get().stateprobe && re != nullptr && (s_Frames % 900) == 450) {   /* which layers are there (battle vs race)? */
            for (s32 v = 0; v < 4; v++) {
                u8* sl = Slot(re, v);
                LOG("layers: slot %d words %d %d %d %d %d %d %d %d", v, At<s32>(sl, 0), At<s32>(sl, 4), At<s32>(sl, 8), At<s32>(sl, 0xC),
                    At<s32>(sl, 0x10), At<s32>(sl, 0x14), At<s32>(sl, 0x18), At<s32>(sl, 0x1C));
            }
            for (ptrdiff_t off = 0x40; off < 0x300; off += 8) {
                s32 n = At<s32>(re, off);
                u8** arr = At<u8**>(re, off + 8);
                if (n <= 0 || n > 24 || reinterpret_cast<uintptr_t>(arr) < 0x1000000 || (reinterpret_cast<uintptr_t>(arr) & 7) != 0)
                    continue;
                for (s32 i = 0; i < n; i++) {
                    u8* l = arr[i];
                    if (reinterpret_cast<uintptr_t>(l) < 0x1000000 || (reinterpret_cast<uintptr_t>(l) & 7) != 0)
                        break;
                    LOG("layers: re+%lx [%d] %p vt main+%lx rect %d %d %d %d vis %d", off, i, l, At<uintptr_t>(l, 0) - Base(),
                        (s32)At<f32>(l, game::LayerRect), (s32)At<f32>(l, game::LayerRect + 4), (s32)At<f32>(l, game::LayerRect + 8),
                        (s32)At<f32>(l, game::LayerRect + 12), LayerVisible(l));
                }
            }
        }
        if (On() && re != nullptr && Extra() > 0) {
            u32 draws = s_Frames;
            u32 half = HalfFor(draws);
            u8* mgr = CameraMgr();
            const auto& f = config::Get();
            f32 sc = At<f32>(re, game::ReScale);
            bool any = LayersMode() && s_Placed;   /* layers58: the cells are placed by PlaceLayers; dividers and unshared cells below */
            for (s32 v = 0; v < (LayersMode() ? 0 : Extra()); v++) {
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
                if (f.stateprobe && v == 0 && mgr != nullptr && (draws % 600) < 8) {
                    u8* oc = At<u8**>(mgr, game::CamMgrViewCams)[0];
                    u8* lc = At<u8*>(l3, 0x68);
                    LOG("views58: draw %u half %u blank %d: view 0 cam %p pos (%d,%d,%d); its 3D layer's camera %p pos (%d,%d,%d)", draws, viewHalf,
                        blankFrame, oc, oc ? (s32)At<f32>(oc, 0x38) : 0, oc ? (s32)At<f32>(oc, 0x3C) : 0, oc ? (s32)At<f32>(oc, 0x40) : 0, lc,
                        lc ? (s32)At<f32>(lc, 0x38) : 0, lc ? (s32)At<f32>(lc, 0x3C) : 0, lc ? (s32)At<f32>(lc, 0x40) : 0);
                }
                if (v == 0) {
                    s_RectHalf = viewHalf | (blankFrame ? 2u : 0u);
                    s_TraceLayer = l3;
                }
                /* hud58: player v+5's HUD page is drawn on the right-half frames; the HUD layer follows. */
                bool hudFollows = s_RaceLive && hud::PerFrame(v, viewHalf, !blankFrame, onKart && !pause::Paused());   /* pause58: the game hides players 1-4's HUD while paused, not these */
                if (f.hudalt || hudFollows) {
                    u8* l2 = Layer(re, game::ReLayers2D, At<s32>(slot, 8));
                    if (l2 != nullptr)
                        SetLayerRect(l2, rc, sc);
                    /* the cell is narrower than the quadrant the HUD pages were laid out for: keep the elements' shape */
                    /* the pages are laid out for a quadrant: half the full screen (Rect 1) each way (slot v's own rect is the cell by now) */
                    const f32* q = Rect(re, 1);
                    if (hudFollows && q[2] > q[0] && q[3] > q[1])
                        hud::KeepShape(v, (rc[2] - rc[0]) * 2.0f / (q[2] - q[0]), (rc[3] - rc[1]) * 2.0f / (q[3] - q[1]));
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
            if (any && Grid() && s_RaceLive) {
                hud::GridDividers(4 + Extra() <= 6 ? 3 : 4, 4 + Extra());
                hud::GridSides(4 + Extra() <= 6 ? 3 : 4, 4 + Extra(), SpareCell());
            }
        }
        for (s32 v = 0; v < 4; v++)
            if (!shared[v] && s_HiddenLayer[v] != nullptr)
                ShowAgain(v);
    }

    /* The kart that extra view v follows. */
    static s32 ExtraViewKart(s32 v) { return v < Extra() ? drive::ExtraKart(v) : s_SpareKart; }
    static s32 ExtraViews() { return !s_RaceLive || !LayersMode() ? 0 : Extra() + (SpareCell() ? 1 : 0); }

    /*
     * A Boo's kart is gone in the other players' views and see-through in its own; the game does that for views 0-3, so players 5-8 lost sight of their own kart.
     * A model's opacity has 4 entries (69D738: a view past them lands on the first) and view 4 + v draws with entry v, so views v and 4 + v share one: it takes the value of
     * the view that is the kart's own, and the other view of the two gets the kart switched off once the Boo has hidden it.
     */
    static s32 OwnView(s32 k) {
        if (k >= 0 && k < 4)
            return k;
        for (s32 v = 0; v < ExtraViews() && v < 4; v++)
            if (ExtraViewKart(v) == k)
                return 4 + v;
        return -1;
    }
    static bool s_BooHidden[12] = {};

    static void ShowKartIn(u8* unit, u8* model, s32 view, bool show, bool shadow) {
        /* the drivers' part only touches the models its bits v, 4 + v and 8 + v name for view v; 4-7 there are views 0-3's second set: all on for the call, then back */
        u8* drivers = view >= 4 ? At<u8*>(unit, 0x60) : nullptr;
        u32 bits = drivers != nullptr ? At<u32>(drivers, 0xC) : 0;
        if (drivers != nullptr)
            At<u32>(drivers, 0xC) = bits | 0x111u << view;
        reinterpret_cast<void (*)(u8*, u32, u32)>(Base() + game::UnitViewShow)(unit, show, view);
        if (drivers != nullptr)
            At<u32>(drivers, 0xC) = bits;
        reinterpret_cast<void (*)(u8*, u32, u32, u32)>(Base() + game::KartModelViewShow)(model, show, shadow, view);
    }

    void KartVisible(u8* kart, bool on, bool shadow, bool ownToo) {
        u8* unit = kart != nullptr ? At<u8*>(kart, 8) : nullptr;
        u8* model = kart != nullptr ? At<u8*>(kart, 0x10) : nullptr;
        if (unit == nullptr || model == nullptr || ExtraViews() == 0)
            return;
        s32 k = At<s32>(kart, game::KartIndex), own = OwnView(k);
        for (s32 v = 4; v < 4 + ExtraViews() && v < 8; v++) {
            bool mine = v == own && !ownToo;
            ShowKartIn(unit, model, v, on || mine, mine || shadow);
        }
        s32 twin = own < 0 ? -1 : own ^ 4;
        if (on && k >= 0 && k < 12 && s_BooHidden[k] && twin >= 0 && twin < 4 + ExtraViews())
            ShowKartIn(unit, model, twin, false, shadow);
    }

    void KartOpacity(u8* unit, f32 mine, f32 others) {
        u8* kart = unit != nullptr ? At<u8*>(unit, 8) : nullptr;
        s32 k = kart != nullptr ? At<s32>(kart, game::KartIndex) : -1;
        if (k < 0 || k >= 12)
            return;
        bool split = ExtraViews() != 0 && mine != others && unit[0xE9] == 0;
        s_BooHidden[k] = split && others < 0.25f;
        s32 own = OwnView(k);
        if (!split || own < 4)
            return;   /* the game set the entry */
        reinterpret_cast<void (*)(u8*, f32, s32)>(Base() + game::BodyOpacity)(At<u8*>(unit, 0x50), mine, own - 4);
        reinterpret_cast<void (*)(u8*, f32, s32)>(Base() + game::KartModelOpacity)(At<u8*>(kart, 0x10), mine, own - 4);
        reinterpret_cast<void (*)(u8*, f32, s32)>(Base() + game::UnitFxOpacity)(At<u8*>(unit, 0x70), mine, own - 4);
    }

    /* Kart k's lap as the lap objects count it, -1 if there is none. */
    static s32 LapOf(s32 k) {
        u8* p = reinterpret_cast<u8* (*)()>(Base() + game::SceneRoot)();
        for (ptrdiff_t off : { 0x1B0, 0x218, 0x58 }) {
            if (p == nullptr)
                return -1;
            p = At<u8*>(p, off);
        }
        if (p == nullptr || k < 0 || static_cast<u32>(k) >= At<u32>(p, 0x40) || At<u8*>(p, 0x48) == nullptr)
            return -1;
        u32 handle = At<u32>(At<u8*>(p, 0x48) + 0x78 * k, 0x18);
        if (handle == game::InvalidRacerHandle)
            return -1;
        u8* info = reinterpret_cast<u8* (*)(u32)>(Base() + game::RacerInfoOf)(handle);
        return info != nullptr ? At<s16>(info, 0x7A) : -1;
    }

    /*
     * The course's objects of one lap (tour courses: ramps, boost panels, item boxes, plants) are switched for views 0-3 only and an object starts out visible in the others,
     * so players 5-8 saw those of every lap at once. The same for views 4-7, with their own players' laps.
     */
    void LapObjects(u8* mgr, bool fresh) {
        static s32 s_Lap[4] = { -1, -1, -1, -1 };
        u32 laps = At<u32>(mgr, 8);
        u8* lists = At<u8*>(mgr, 0x10);
        if (lists == nullptr || laps == 0 || laps > 16)
            return;
        auto show = [&](s32 lap, bool on, s32 view) {
            if (lap < 0 || static_cast<u32>(lap) >= laps)
                return;
            u32 n = At<u32>(lists + 0x10 * lap, 0);
            u8** objects = At<u8**>(lists + 0x10 * lap, 8);
            for (u32 i = 0; i < n && objects != nullptr; i++)
                if (u8* o = objects[i])
                    reinterpret_cast<void (*)(u8*, bool, s32)>(At<uintptr_t*>(o, 0)[game::ObjectLapVisible / 8])(o, on, view);
        };
        for (s32 v = 0; v < 4 && v < ExtraViews(); v++) {
            if (fresh) {
                s_Lap[v] = -1;
                for (u32 lap = 0; lap < laps; lap++)
                    show(lap, false, 4 + v);
            }
            s32 lap = LapOf(ExtraViewKart(v));
            if (lap < 0 || lap == s_Lap[v])
                continue;
            show(s_Lap[v], false, 4 + v);
            show(lap, true, 4 + v);
            if (config::Get().verbose || config::Get().selprobe)
                LOG("lap objects: view %d lap %d -> %d (%u / %u / %u objects on laps 1-3 of %u)", 4 + v, s_Lap[v], lap, At<u32>(lists, 0), laps > 1 ? At<u32>(lists, 0x10) : 0,
                    laps > 2 ? At<u32>(lists, 0x20) : 0, laps);
            s_Lap[v] = lap;
        }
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
        if (LayersMode()) {
            UpdateExtraCameras(mgr);
            UpdateSpareCamera(mgr);
            return;
        }
        s_DrawsAtCam = s_Frames;
        /* ahead58: the camera for the next frame pair is applied on the pair's second (not captured) frame, so
         * anything that lags a frame behind the camera (run 12b: a piece of track hidden in player 5's half)
         * already sees it when the pair's state is taken. */
        s_CamHalf = HalfFor(s_DrawsAtCam + (f.ahead58 ? 1u : 0u)) ^ Flip();
        if (f.stateprobe && s_CamCalcs % 600 == 1) {
            u8* ri = reinterpret_cast<u8* (*)()>(Base() + game::RaceInfoCur)();
            if (ri != nullptr) {
                char b[700]; s32 n = 0;
                for (s32 w = 0; w < 0x40; w++) n += snprintf(b + n, sizeof(b) - n, " %x", At<u32>(ri, w * 4));
                LOG("raceinfo: +0x1A0 %x, words:%s", At<u32>(ri, 0x1A0), b);
            }
        }
        if (f.stateprobe && s_CamCalcs % 600 == 1)
            for (s32 v = 0; v < Extra(); v++) {
                bool active = false;
                u8* cam = KartCamera(mgr, drive::ExtraKart(v), active);
                u8* own = KartCamera(mgr, v, active);
                u8* kc = At<u8*>(CamEntry(mgr, drive::ExtraKart(v)), 0);
                u8* kk = kc != nullptr ? At<u8*>(kc - 8, game::KartCamKart) : nullptr;
                LOG("views58: kart %d's camera entry %p (use alternate %d) follows kart %d", drive::ExtraKart(v), kc,
                    At<u8*>(CamEntry(mgr, drive::ExtraKart(v)), 0x18) ? *At<u8*>(CamEntry(mgr, drive::ExtraKart(v)), 0x18) : -1, kk ? At<s32>(kk, 0x40) : -1);
                LOG("views58: calc %u half %u view %d on kart camera %d, view cam %p, kart %d's camera %p active %d (kart %d's %p)", s_CamCalcs,
                    s_CamHalf, v, OnKartCamera(mgr, v), At<u8**>(mgr, game::CamMgrViewCams)[v], drive::ExtraKart(v), cam, active, v, own);
            }
        if (f.camhalf1)
            s_CamHalf = 1;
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

    /*
     * autodrive58 (testing): every player's kart drives itself, so a race reaches its end, results and award without input. 25 s into
     * the race (KartDirector::calcAI frames, past the countdown) each player's kart becomes a CPU through the game's own Kart::setCpu
     * (16D9AC: +0xD2 / +0xD3, CPU driver reset). Emulator runs 1-11 (2026-12-12): races finish and the results come up.
     */
    void AutoDriveAll(u8* dir, bool newRace) {
        (void)newRace;
        bool test = hwtest::Active();
        if ((!config::Get().autodrive58 && !test) || dir == nullptr)
            return;
        /* frames per director: the menu's and the race's directors both run */
        static u8* s_Dir[4] = {};
        static u32 s_Frames[4] = {};
        static s32 s_Count[4] = {};
        static u8* s_Unit0[4] = {};
        static bool s_Switched[4] = {};
        s32 i = 0;
        while (i < 4 && s_Dir[i] != dir) i++;
        if (i == 4) {
            static s32 s_Next = 0;
            i = s_Next++ & 3;
            s_Dir[i] = dir;
            s_Frames[i] = 0;
        }
        /* the menu's director is reused for the race (kart count changes), and a Grand Prix's next race keeps director and count
         * but builds new karts (kart 0's unit changes): count from the start of each race */
        u8* k0now = At<s32>(dir, game::DirectorKartCount) > 0 ? At<u8**>(dir, game::DirectorKarts)[0] : nullptr;
        u8* unit0 = k0now != nullptr ? At<u8*>(k0now, 8) : nullptr;
        /* (or the same unit objects rebuilt: kart 0 was switched and is a player's again) */
        bool rebuilt = s_Switched[i] && unit0 != nullptr && unit0[game::KartInfoIsCpu] == 0;
        if (s_Count[i] != At<s32>(dir, game::DirectorKartCount) || s_Unit0[i] != unit0 || rebuilt) {
            s_Switched[i] = false;
            s_Count[i] = At<s32>(dir, game::DirectorKartCount);
            s_Unit0[i] = unit0;
            s_Frames[i] = 0;
        }
        u32 s_N = ++s_Frames[i];
        if (s_N < 1500 || s_N % 60 != 0 || config::g_RequestedPlayers <= 0)   /* after the countdown (run 4: switched during the intro, no player kart ever moved) */
            return;
        s32 n = At<s32>(dir, game::DirectorKartCount);
        u8* k0 = n > 0 ? At<u8**>(dir, game::DirectorKarts)[0] : nullptr;
        bool human0 = k0 != nullptr && reinterpret_cast<bool (*)(u8*)>(Base() + game::KartIsHumanOrRemote.offset)(k0);
        static bool s_Players[4] = {};
        if (s_N == 1500)
            s_Players[i] = human0 && n > 4 && !s_MenuKarts;   /* decided once: after the switch kart 0 no longer counts as human */
        if (!s_Players[i] || (test && !hwtest::AutoDrive()))
            return;   /* not a race with players: the title / menu demo (no humans) or the menu's podium karts (4 or 8) */
        s32 last = config::Get().autodrive14 ? 4 : 8;
        for (s32 k = 0; k < n && k < config::g_RequestedPlayers && k < last; k++) {   /* the players' karts come first */
            u8* kart = At<u8**>(dir, game::DirectorKarts)[k];
            u8* un = kart != nullptr ? At<u8*>(kart, 8) : nullptr;
            if (un == nullptr)
                continue;
            if (un[game::KartInfoIsCpu] != 0)
                continue;
            /* the game's own switch to a CPU (resets the kart's CPU driver, which then drives it) */
            reinterpret_cast<void (*)(u8*, bool)>(Base() + game::KartSetCpu.offset)(kart, false);
            /* +0xD2 stays set (a full CPU): run 5, with it cleared, kart 1 drove its laps but they never counted (stuck on 1/3) */
            LOG("autodrive58: kart %d driven by the AI", k);
            s_Switched[i] = true;
        }
    }

    bool Finished(s32 k) {
        u8* sc = reinterpret_cast<u8* (*)(s32)>(Base() + game::SceneState)(4);
        u8* a = sc != nullptr ? At<u8*>(sc, 0x1B0) : nullptr;
        u8* race = a != nullptr ? At<u8*>(a, 0x218) : nullptr;
        u8** racers = race != nullptr ? At<u8**>(race, 0x68) : nullptr;
        return racers != nullptr && racers[k] != nullptr && (racers[k][0x3C] & 4) != 0;
    }

    bool RaceOver(bool over) {
        s32 extra = config::g_RequestedPlayers - 4;
        if (!over || !config::Get().wait58 || !config::Get().drive58 || extra <= 0)
            return over;
        u8* sc = reinterpret_cast<u8* (*)(s32)>(Base() + game::SceneState)(4);
        u8* a = sc != nullptr ? At<u8*>(sc, 0x1B0) : nullptr;
        u8* race = a != nullptr ? At<u8*>(a, 0x218) : nullptr;
        if (race == nullptr)
            return over;
        /* the game's own time limit (9:59.999) still ends it */
        u8* clock = At<u8*>(race, 0xE0);
        if (clock == nullptr || clock[0x44] * 60000u + clock[0x45] * 1000u + At<u16>(clock, 0x46) >= 599999u)
            return over;
        u8** racers = At<u8**>(race, 0x68);
        for (s32 k = 4; k < 4 + extra && k < 8 && racers != nullptr; k++)
            if (racers[k] != nullptr && (racers[k][0x3C] & 4) == 0)
                return false;   /* player k+1 is still racing */
        return over;
    }

    void BeforeRaceFrame(bool newRace) {
        racers::SyncEntries();
        if (config::Get().padcpu58 && !config::Get().vpad58 && !config::Get().vmirror58)
            drive::PadWatch();
        if (config::Get().stateprobe) {   /* probe: where the race state lives (for a GDB write watchpoint) */
            static u8* s_Last = nullptr;
            u8* st = pause::RaceState();
            if (st != nullptr && st != s_Last && *reinterpret_cast<s32*>(st) == 6) {
                s_Last = st;
                u8* obj = st - 0x38;
                uintptr_t vt = *reinterpret_cast<uintptr_t*>(obj);
                LOG("stateprobe: race state at %p = %d; object vtable main+%lx, +0x88 main+%lx, +0xC8 main+%lx, +0xF8 main+%lx", st,
                    *reinterpret_cast<s32*>(st), vt - Base(), reinterpret_cast<uintptr_t*>(vt)[0x88 / 8] - Base(),
                    reinterpret_cast<uintptr_t*>(vt)[0xC8 / 8] - Base(), reinterpret_cast<uintptr_t*>(vt)[0xF8 / 8] - Base());
            }
        }
        const auto& f = config::Get();
        s_Frames = newRace ? s_Draws : s_Frames + 1;
        s_RaceLive = true;
        u8* state = pause::RaceState();   /* none in the main menu's own race; 6 from the countdown on, not in the course intro */
        gpupool::SetRace(LayersMode() && Extra() > 0 && state != nullptr && *reinterpret_cast<s32*>(state) == 6);
        config::GuardDisarm();
        config::PodiumGuardDisarm();   /* the race runs: whatever the character screen was still loading is over */
        if (newRace) {
            s_Blank = f.blank58;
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
