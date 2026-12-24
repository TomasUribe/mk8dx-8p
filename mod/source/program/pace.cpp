#include "pace.hpp"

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

        /* From the countdown to the end of the results. Not in the menus (a race runs behind them, too): a scene switch goes step by step with
         * the pictures drawn, and with catch-up steps the race after the course screen never loaded. */
        bool RealRace() {
            u8* st = pause::RaceState();
            if (st == nullptr)
                return false;
            s32 state = *reinterpret_cast<s32*>(st);
            return state == 6 || state == 7;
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
            for (s32 stage = 0; stage < game::TaskStages; stage++) {
                At<u8*>(task, game::TaskStageQueue) = queue;
                (**reinterpret_cast<void (***)(u8*, s32, u8*)>(game))(game, stage, task + game::TaskStageQueue);
                if (queue != nullptr) {
                    reinterpret_cast<void (*)(u8*)>(Base() + game::JobQueueRun)(queue);
                    reinterpret_cast<void (*)(u8*)>(Base() + game::JobQueueWait)(queue);
                }
            }
        }

        void ExtraStep(u8* framework) {
            u8* root = At<u8*>(framework, game::FrameworkTreeMgr) + game::TreeMgrCalcRoot;
            u8* lock = At<u8*>(root, 0x78);
            if (lock != nullptr)
                reinterpret_cast<void (*)(u8*)>(Base() + game::CsLock)(lock);
            s_Task = nullptr;
            Walk(root);
            GameJobs();
            if (lock != nullptr)
                reinterpret_cast<void (*)(u8*)>(Base() + game::CsUnlock)(lock);
        }

        u32 PerStep(u64 ticks, u32 n) { return n != 0 ? static_cast<u32>(ticks * 10 / 192 / n) : 0; }

        void EndOfRace() {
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
                s_Steps = 1;
                if (race && config::Get().realspeed && RealRace()) {
                    s_RacePictures++;
                    s_Debt += passed - Step;                       /* this frame's own step covers one */
                    if (s_Debt < Jitter && s_Debt > -Jitter)
                        s_Debt -= s_Debt / 64;                     /* the screen isn't exactly 59.94: a small rest must not grow into a step */
                    if (s_Debt < -Step)
                        s_Debt = -Step;
                    for (s32 i = 0; i < MaxExtra && s_Debt >= Step - Jitter; i++) {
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
                Orig(framework);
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

    void Install() {
        ProcCalc::InstallAtOffset(game::ProcCalc.offset);
    }
}
