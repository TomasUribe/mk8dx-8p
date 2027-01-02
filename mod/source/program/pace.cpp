#include "pace.hpp"

#include <cstdio>
#include <cstring>

#include "lib.hpp"
#include "config.hpp"
#include "game.hpp"
#include "pause.hpp"
#include "sd_log.hpp"

/*
 * The calc tree (sead::MethodTreeNode, walked by 6020DC: a node, then its children) has four parts, in this order:
 *   1. before the scene: 7E5050 (scene switches), 3C4858 (render engine), 7034F8 (gsys preCalc_)
 *   2. the managers: controllers (6192A4), sound ...
 *   3. the scene: race logic, karts, items, cameras
 *   4. 3DF4C4, 3FEBA8 (menus) and the picture: 3C4918 (RenderEngine::syncCameras), 703A90 (gsys calcFrame: models, particles, culling, draw queues)
 * calcFrame also starts the game's own jobs, in stages (3DE50C: calcUI, GameEffectDirector, "Sound and Recorder" ...): menus, HUD, effects'
 * places and the highlight reel's recording. They are logic: left out, a button first seen in a catch-up step never reached the menus.
 * A catch-up step walks the tree without the scene switch and the nodes of the picture (Skip) and then runs those jobs by themselves. What is left out costs
 * more than half of a step, fills buffers that only a draw empties, and nobody would see it. The controllers are read in part 2, so every step
 * has its own button presses. Model animations and particles get their time from time steps the engine has for that: the picture after a
 * catch-up gets all of it.
 */
namespace mk8p::pace {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }
        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }

        u64 Now() {
            u64 t;
            asm volatile("isb\nmrs %0, cntpct_el0" : "=r"(t));
            return t;
        }

        u8* Tls() {
            u8* t;
            asm volatile("mrs %0, tpidrro_el0" : "=r"(t));
            return t;
        }

        constexpr s64 Hz = 19200000;
        constexpr s64 Step = Hz * 1001 / 60000;      /* one picture of the screen: 59.94 a second */
        constexpr s64 Jitter = Step / 8;             /* a debt this small is timing noise */
        constexpr s32 MaxExtra = 2;                  /* full speed down to 20 pictures a second */

        constexpr ptrdiff_t NodeChild = 0x28, NodeNext = 0x30, NodeDelegate = 0x58, NodeObject = 0x60, NodeFunc = 0x68, NodeAdjust = 0x70,
                            NodePause = 0x84;   /* bit 0: not this node, bit 1: not its children */

        /* the picture's nodes (offsets in main) */
        constexpr uintptr_t Skip[] = { 0x7E4BA4, 0x3C4858, 0x7034F8, 0x3C4918, 0x703A90 };

        s64 s_Debt = 0;             /* time that has passed and no step has covered yet */
        u64 s_Last = 0;
        bool s_RaceStep = false;    /* the last frame's step ran the race */
        u8* s_Task = nullptr;       /* gsys::SystemTask */
        s32 s_Steps = 1;            /* logic steps the next picture shows */
        f32 s_Model = 1.0f, s_Rates[game::ParticleGroups] = {};
        u64 s_ExtraTime = 0, s_MainTime = 0;
        u32 s_RacePictures = 0, s_RaceExtra = 0, s_Dropped = 0;

        u8* ParticleMgr() { return **reinterpret_cast<u8***>(Base() + game::ParticleMgrPtr); }

        /* From the flight over the course (left out until 0.13.0-beta.5: it ran slow and away from its music) to the end of the results. Not in the menus (a race runs behind them, too): a scene switch goes step by step with
         * the pictures drawn, and with catch-up steps the race after the course screen never loaded. */
        bool RealRace() {
            u8* st = pause::RaceState();
            if (st == nullptr)
                return false;
            s32 state = *reinterpret_cast<s32*>(st);
            return state >= 2 && state <= 7;   /* 0, 1: loading; 2: the flight over the course; 6: the race; 7: finished */
        }

        bool IsPicture(u8* node) {
            u8* obj = At<u8*>(node, NodeObject);
            uintptr_t fn = At<uintptr_t>(node, NodeFunc);
            u64 adj = At<u64>(node, NodeAdjust);
            if (obj == nullptr)
                return false;
            if ((adj & 1) != 0)     /* virtual: fn is the offset in the vtable */
                fn = *reinterpret_cast<uintptr_t*>(At<uintptr_t>(obj + (static_cast<s64>(adj) >> 1), 0) + fn);
            for (uintptr_t s : Skip)
                if (fn == Base() + s) {
                    if (s == game::CalcFrame.offset)
                        s_Task = obj;
                    return true;
                }
            return false;
        }

        /* 6020DC without the picture's nodes */
        void Walk(u8* node) {
            if ((At<u8>(node, NodePause) & 1) == 0 && !IsPicture(node)) {
                u8* d = node + NodeDelegate;
                (**reinterpret_cast<void (***)(u8*)>(d))(d);
            }
            u8* link = At<u8*>(node, NodeChild);
            if (link == nullptr || (At<u8>(node, NodePause) & 2) != 0)
                return;
            do {
                u8* child = At<u8*>(link, 0x20);
                Walk(child);
                link = At<u8*>(child, NodeNext);
            } while (link != nullptr);
        }

        /* calcFrame's stages with only the game's callback in them */
        void GameJobs() {
            u8* task = s_Task;
            if (task == nullptr)
                return;
            u8* game = At<u8*>(task, game::TaskGameCallback);
            if (game == nullptr || (At<u8>(task, 0x549) & 1) == 0 || (At<u8>(task, 0x552) & 1) != 0)
                return;
            u8* queue = (At<u32>(task, 0x548) & 4) != 0 ? At<u8*>(task, game::TaskJobQueue) : nullptr;
            static bool s_Said = false;
            if (!s_Said) {
                s_Said = true;
                LOG("realspeed: the game's jobs run in stages: menus %d, race %d, sound %d %d %d", At<s32>(game, 0x410), At<s32>(game, 0x420), At<s32>(game, 0x414),
                    At<s32>(game, 0x418), At<s32>(game, 0x41C));
            }
            for (s32 stage = 0; stage < (config::Get().nosndsteps ? 7 : game::TaskStages); stage++) {
                At<u8*>(task, game::TaskStageQueue) = queue;
                (**reinterpret_cast<void (***)(u8*, s32, u8*)>(game))(game, stage, task + game::TaskStageQueue);
                if (queue != nullptr) {
                    reinterpret_cast<void (*)(u8*)>(Base() + game::JobQueueRun)(queue);
                    reinterpret_cast<void (*)(u8*)>(Base() + game::JobQueueWait)(queue);
                }
            }
        }

        bool s_InExtra = false;     /* in a catch-up step */
        u8* s_LateRace = nullptr;   /* a pause that waits for the picture's own step */
        u32 s_LateOwner = 0;

        /*
         * The picture behind the pause menu is the last one drawn: the game pauses, draws once more, switches the models off a step later and then stops drawing. With a
         * catch-up step in between, the models were gone from that last picture: lights and particles on grey. So a pause starts in a picture's own step only, and
         * nothing is caught up while it lasts.
         */
        HOOK_DEFINE_TRAMPOLINE(RacePauseHook) {
            static void Callback(u8* race, u32 owner) {
                if (s_InExtra) {
                    if (s_LateRace == nullptr) {
                        s_LateRace = race;
                        s_LateOwner = owner;
                    }
                    return;
                }
                Orig(race, owner);
            }
        };

        /*
         * The HUD's drawing data (constants of every pane) is in two buffers; each update of the HUD empties the one that is next, fills it and switches over
         * (8BD990: 73A2BC, 8BDBC0). One update a picture, and the graphics chip has done with the other one in time. A catch-up step is a second update: it came
         * back to the buffer that the last picture was still being drawn with, and places and item circles broke up for one frame (console report on
         * 0.13.0-beta.13, 8 players with redraw60, 30-50 pictures a second). So every step of a picture fills the same buffer.
         */
        u8* HudBuffer() {
            u8* ui = reinterpret_cast<u8* (*)()>(Base() + game::UiManager.offset)();
            u8* data = ui != nullptr ? At<u8*>(ui, game::UiDrawData) : nullptr;
            return data != nullptr ? data + game::UiDrawBuffer : nullptr;
        }

        void ExtraStep(u8* framework) {
            u8* hud = HudBuffer();
            u8 buffer = hud != nullptr ? *hud : 0;
            u8* root = At<u8*>(framework, game::FrameworkTreeMgr) + game::TreeMgrCalcRoot;
            u8* lock = At<u8*>(root, 0x78);
            if (lock != nullptr)
                reinterpret_cast<void (*)(u8*)>(Base() + game::CsLock)(lock);
            s_Task = nullptr;
            s_InExtra = true;
            Walk(root);
            GameJobs();
            s_InExtra = false;
            if (hud != nullptr && *hud != buffer) {
                static bool s_Said = false;
                if (!s_Said)
                    LOG("realspeed: a catch-up step leaves the HUD's buffer %d to the picture's own step", buffer);
                s_Said = true;
                *hud = buffer;
            }
            if (lock != nullptr)
                reinterpret_cast<void (*)(u8*)>(Base() + game::CsUnlock)(lock);
        }

        /* calcprof: time per node of the calc tree and per named stage of calcFrame, waiting for other threads apart */
        struct Timer { uintptr_t key; u64 self, wait; u32 n; };
        Timer s_Timers[96] = {};
        struct Open { s32 t; u64 from, inner, waits; };
        Open s_Open[24];
        s32 s_Depth = 0;
        struct Stage { u64 all, wait; char names[120]; } s_Stages[48] = {};
        s32 s_Stage = 0;
        u64 s_StageFrom = 0;
        u8* s_MainTls = nullptr;
        bool s_Profile = false;

        bool Profiling() { return s_Profile && s_MainTls == Tls(); }

        void Begin(uintptr_t key) {
            s32 t = 0;
            while (t < 95 && s_Timers[t].key != 0 && s_Timers[t].key != key)
                t++;
            s_Timers[t].key = key;
            if (s_Depth < 24)
                s_Open[s_Depth] = { t, Now(), 0, 0 };
            s_Depth++;
        }

        void End() {
            if (s_Depth == 0 || --s_Depth >= 24)
                return;
            Open& o = s_Open[s_Depth];
            u64 all = Now() - o.from;
            s_Timers[o.t].self += all - o.inner;
            s_Timers[o.t].wait += o.waits;
            s_Timers[o.t].n++;
            if (s_Depth > 0)
                s_Open[s_Depth - 1].inner += all;
        }

        HOOK_DEFINE_TRAMPOLINE(ProfNode) {
            static void Callback(u8* node) {
                if (!Profiling() || At<u8*>(node, NodeObject) == nullptr)
                    return Orig(node);
                uintptr_t fn = At<uintptr_t>(node, NodeFunc);
                u64 adj = At<u64>(node, NodeAdjust);
                if ((adj & 1) != 0)
                    fn = *reinterpret_cast<uintptr_t*>(At<uintptr_t>(At<u8*>(node, NodeObject) + (static_cast<s64>(adj) >> 1), 0) + fn);
                Begin(fn);
                Orig(node);
                End();
            }
        };
        /* calcFrame waits for the jobs of each of its stages (CalcFrame, CalcModel, CalcModelQueue, SortQueue, ...): the waits split it */
        HOOK_DEFINE_TRAMPOLINE(ProfWait) {
            static void Callback(void* q) {
                u64 from = Now();
                Orig(q);
                if (!Profiling() || s_Depth <= 0 || s_Depth > 24)
                    return;
                u64 now = Now();
                Open& o = s_Open[s_Depth - 1];
                if (s_Stage < 48) {
                    s_Stages[s_Stage].all += now - (s_StageFrom > o.from ? s_StageFrom : o.from);
                    s_Stages[s_Stage].wait += now - from;
                }
                o.waits += now - from;
                s_Stage++;
                s_StageFrom = now;
            }
        };

        HOOK_DEFINE_TRAMPOLINE(ProfSubmit) {
            static u64 Callback(void* q, const char* name, u8* list, s32 threads, void* a, void* b) {
                if (Profiling() && s_Stage < 48 && name != nullptr) {
                    char* names = s_Stages[s_Stage].names;
                    size_t n = std::strlen(names);
                    if (n < 90 && std::strstr(names, name) == nullptr)
                        std::snprintf(names + n, sizeof(s_Stages[0].names) - n, "%.24s x%d; ", name, threads);
                }
                return Orig(q, name, list, threads, a, b);
            }
        };

        u64 s_ViewTime[8] = {}, s_CoreTime[4] = {}, s_PassTime[11] = {};

        void ClearProfile() {
            for (Stage& t : s_Stages)
                t = {};
            for (Timer& t : s_Timers)
                t = {};
            for (u64& t : s_ViewTime)
                t = 0;
            for (u64& t : s_CoreTime)
                t = 0;
            for (u64& t : s_PassTime)
                t = 0;
        }

        void LogViews() {
            char buf[200];
            s32 p = 0;
            for (u64& t : s_ViewTime)
                p += std::snprintf(buf + p, sizeof(buf) - p, " %lu", t * 10 / 192 / s_RacePictures), t = 0;
            p += std::snprintf(buf + p, sizeof(buf) - p, " | cores");
            for (u64& t : s_CoreTime)
                p += std::snprintf(buf + p, sizeof(buf) - p, " %lu", t * 10 / 192 / s_RacePictures), t = 0;
            p += std::snprintf(buf + p, sizeof(buf) - p, " | passes");
            for (u64& t : s_PassTime)
                p += std::snprintf(buf + p, sizeof(buf) - p, " %lu", t * 10 / 192 / s_RacePictures), t = 0;
            LOG("calcprof: recording the views (us):%s", buf);
        }

        void LogProfile() {
            if (s_RacePictures > 300)
                LogViews();
            if (s_RacePictures > 300)
                for (Timer& t : s_Timers)
                    if (t.n != 0 && t.self / s_RacePictures > 192)      /* 10 us a picture */
                        LOG("calcprof: %5lu us (%5lu waiting) %lu calls/100 pictures  %lx", t.self * 10 / 192 / s_RacePictures, t.wait * 10 / 192 / s_RacePictures,
                            t.n * 100ul / s_RacePictures, t.key - Base());
            for (s32 i = 0; i < 48 && s_RacePictures > 300; i++)
                if (s_Stages[i].all != 0)
                    LOG("calcprof: stage %d: %5lu us, of them %5lu waiting  %s", i, s_Stages[i].all * 10 / 192 / s_RacePictures, s_Stages[i].wait * 10 / 192 / s_RacePictures, s_Stages[i].names);
            ClearProfile();
        }

        u32 PerStep(u64 ticks, u32 n) { return n != 0 ? static_cast<u32>(ticks * 10 / 192 / n) : 0; }

        void EndOfRace() {
            if (config::Get().calcprof && s_RacePictures != 0)
                LogProfile();
            if (s_RacePictures > 300)
                LOG("realspeed: %u pictures (calc %u us) and %u catch-up steps (%u us); %u steps given up (too slow for %d a picture)", s_RacePictures,
                    PerStep(s_MainTime, s_RacePictures), s_RaceExtra, PerStep(s_ExtraTime, s_RaceExtra), s_Dropped, MaxExtra);
            s_ExtraTime = s_MainTime = 0;
            s_RacePictures = s_RaceExtra = s_Dropped = 0;
        }

        /* testing: fpscap=N makes every picture take at least 1/N s */
        void Cap() {
            static u64 s_Next = 0;
            u32 fps = config::Get().fpscap;
            if (fps == 0 || !s_RaceStep)
                return;
            u64 now = Now(), len = Hz / fps;
            if (now < s_Next)
                svcSleepThread((s_Next - now) * 10000 / 192);
            s_Next = (now > s_Next + len ? now : s_Next) + len;
        }

        HOOK_DEFINE_TRAMPOLINE(ProcCalc) {
            static void Callback(u8* framework) {
                Cap();
                u64 now = Now();
                s64 passed = s_Last != 0 ? static_cast<s64>(now - s_Last) : Step;
                s_Last = now;
                bool race = s_RaceStep;
                s_RaceStep = false;
                static bool s_Raced = false;   /* (no page manager to ask while the game starts) */
                s_Raced |= race;
                if (config::Get().stateprobe && s_Raced) {   /* which race state catches up, and how fast it runs */
                    static s32 s_State = -1, s_Pics = 0, s_Extra0 = 0, s_Races = 0;
                    static u64 s_From = 0;
                    u8* st = pause::RaceState();
                    s32 state = st != nullptr ? *reinterpret_cast<s32*>(st) : -1;
                    s_Pics++;
                    s_Races += race;
                    if (state != s_State || now - s_From > 2 * Hz) {
                        LOG("pace: race state %d: %d pictures, %d with a race step, %d extra steps in %d ms", s_State, s_Pics, s_Races,
                            static_cast<s32>(s_RaceExtra) - s_Extra0, static_cast<s32>((now - s_From) / 19200));
                        s_State = state; s_From = now; s_Pics = 0; s_Races = 0; s_Extra0 = static_cast<s32>(s_RaceExtra);
                    }
                }
                s_Steps = 1;
                if (race && config::Get().calcprof && !config::Get().realspeed && RealRace())
                    s_RacePictures++;
                else if (race && config::Get().realspeed && pause::RacePaused())
                    s_Debt = 0;
                else if (race && config::Get().realspeed && RealRace()) {
                    if (s_RacePictures++ == 0)
                        ClearProfile();                            /* the menus and the flight over the course */
                    s_Debt += passed - Step;                       /* this frame's own step covers one */
                    if (s_Debt < Jitter && s_Debt > -Jitter)
                        s_Debt -= s_Debt / 64;                     /* the screen isn't exactly 59.94: a small rest must not grow into a step */
                    if (s_Debt < -Step)
                        s_Debt = -Step;
                    s32 most = MaxExtra;
                    if (config::Get().turbo && *reinterpret_cast<s32*>(pause::RaceState()) == 6)   /* testing: to the results quickly */
                        most = 8, s_Debt = most * Step;
                    for (s32 i = 0; i < most && s_Debt >= Step - Jitter; i++) {
                        s_RaceStep = false;
                        u64 from = Now();
                        ExtraStep(framework);
                        s_ExtraTime += Now() - from;
                        s_Debt -= Step;
                        s_RaceExtra++;
                        s_Steps++;
                        if (!s_RaceStep)                           /* the race stopped (pause, results): nothing to catch up any more */
                            break;
                    }
                    if (s_Debt >= Step) {                          /* a loading hitch, not a slow picture: don't race after it */
                        s_Dropped += static_cast<u32>(s_Debt / Step);
                        s_Debt %= Step;
                    }
                } else {
                    s_Debt = 0;
                    EndOfRace();
                }
                u64 from = Now();
                s_MainTls = Tls();
                s_Profile = race && config::Get().calcprof;
                s_Depth = s_Stage = 0;
                Orig(framework);
                s_Profile = false;
                if (s_RaceStep)
                    s_MainTime += Now() - from;
            }
        };
    }

    void BeforePicture(u8* task) {
        if (s_Steps == 1)
            return;
        f32 n = static_cast<f32>(s_Steps);
        s_Model = At<f32>(task, game::TaskModelStep);
        At<f32>(task, game::TaskModelStep) = s_Model * n;
        u8* effects = ParticleMgr();
        for (s32 i = 0; effects != nullptr && i < game::ParticleGroups; i++) {
            f32& rate = At<f32>(effects, game::ParticleRates + 4 * i);
            s_Rates[i] = rate;
            rate *= n;
        }
    }

    void AfterPicture(u8* task) {
        if (s_Steps == 1)
            return;
        At<f32>(task, game::TaskModelStep) = s_Model;
        u8* effects = ParticleMgr();
        for (s32 i = 0; effects != nullptr && i < game::ParticleGroups; i++)
            At<f32>(effects, game::ParticleRates + 4 * i) = s_Rates[i];
        s_Steps = 1;
    }

    void OnRaceStep() { s_RaceStep = true; }

    bool CatchingUp() { return s_InExtra; }

    void LatePause(u8* race) {
        if (s_LateRace == nullptr || s_InExtra)
            return;
        bool same = s_LateRace == race;
        s_LateRace = nullptr;
        if (same && pause::RaceState() != nullptr && *reinterpret_cast<s32*>(pause::RaceState()) == 6)
            reinterpret_cast<void (*)(u8*, u32)>(Base() + game::RacePause.offset)(race, s_LateOwner);
    }

    Part::Part(u32 id) : on(Profiling()) { if (on) Begin(Base() + id); }
    Part::~Part() { if (on) End(); }

    Pass::Pass(s32 v, u32 p) : view(v), pass(p), from(s_Profile ? Now() : 0) {}
    Pass::~Pass() {
        if (from == 0 || view < 0 || view > 7 || pass > 10)
            return;
        u64 t = Now() - from;
        __atomic_add_fetch(&s_ViewTime[view], t, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_CoreTime[svcGetCurrentProcessorNumber() & 3], t, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_PassTime[pass], t, __ATOMIC_RELAXED);
    }

    void Install() {
        ProcCalc::InstallAtOffset(game::ProcCalc.offset);
        RacePauseHook::InstallAtOffset(game::RacePause.offset);
        if (config::Get().calcprof) {
            ProfNode::InstallAtOffset(game::TreeWalk.offset);
            ProfWait::InstallAtOffset(game::JobWait.offset);
            ProfSubmit::InstallAtOffset(game::JobSubmit.offset);
        }
    }
}
