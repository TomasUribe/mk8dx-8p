#include "select.hpp"

#include <cstring>

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

namespace mk8p::sel {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }

        /* Page::transition callers seen in the 5-player flow (emulator run, selprobe + trace logs). */
        constexpr uintptr_t CharaFlowCaller = 0x435C24;    /* the flow switching to its character select state (target = this+0x1D0) */
        constexpr uintptr_t PartsDoneCaller = 0x4CE6FC;    /* the parts page's object finishing (target = this+0x320) */
        constexpr ptrdiff_t CharaFlowTarget = 0x1D0;
        constexpr ptrdiff_t PartsDoneTarget = 0x320;
        constexpr ptrdiff_t PadBlock = 0xC40;
        constexpr ptrdiff_t PadFirst = 0x58;
        constexpr ptrdiff_t PadStyles = 0x30;

        struct Config { u32 body, tire, glider, character; u16 variant, pad; u32 type, extra; };
        static_assert(sizeof(Config) == 0x1C);

        s32 s_Round = 0;               /* 0 before, 1 = the second round is running, 2 = done */
        u8* s_Parent = nullptr;        /* the flow object that last switched to its character select state */
        u8* s_ParentTarget = nullptr;
        bool s_Remap = false;
        Config s_Round1[4] = {};
        u32 s_Picks[4][5] = {};
        bool s_Have[4] = {};

        u8* RacerMgr() {
            u8** pp = *reinterpret_cast<u8***>(Base() + 0x12FA5E0);
            u8* sys = pp != nullptr ? *pp : nullptr;
            return sys != nullptr ? At<u8*>(sys, 0x808) : nullptr;
        }

        void LogConfigs(const char* what, Config* c, s32 n) {
            for (s32 i = 0; i < n; i++)
                LOG("sel58: %s [%d]: char %u body %u tire %u glider %u variant %u type %u", what, i, c[i].character, c[i].body,
                    c[i].tire, c[i].glider, c[i].variant, c[i].type);
        }
    }

    bool On() { return config::Get().sel58 && config::g_RequestedPlayers > 4; }

    void Reset() {
        s_Round = 0;
        s_Parent = s_ParentTarget = nullptr;
        s_Remap = false;
        std::memset(s_Have, 0, sizeof(s_Have));
    }

    bool OnTransition(u8* self, u8* target, uintptr_t caller, u8*& replaceSelf, u8*& replaceTarget) {
        if (!On())
            return false;
        if (caller == CharaFlowCaller && target - self == CharaFlowTarget && s_Round != 1) {
            s_Round = 0;   /* the character select starts afresh (a new pick, or back from a race): both rounds are due again */
            s_Parent = self;
            s_ParentTarget = target;
            LOG("sel58: character select flow object %p (state %p)", self, target);
            return false;
        }
        if (caller != PartsDoneCaller || target - self != PartsDoneTarget)
            return false;
        u8* mgr = RacerMgr();
        if (mgr == nullptr) {
            LOG("sel58: no racer manager at the end of a select round");
            return false;
        }
        Config* cfg = reinterpret_cast<Config*>(mgr + game::RacerConfigs);
        if (s_Round == 0 && s_Parent != nullptr) {
            LogConfigs("round 1 ended, racer configs", cfg, 4);
            std::memcpy(s_Round1, cfg, sizeof(s_Round1));
            s_Round = 1;
            s_Remap = true;
            LOG("sel58: round 2 for players 5-%d: back to the character select (flow %p state %p), pads 5-8 mapped onto slots 1-4",
                config::g_RequestedPlayers, s_Parent, s_ParentTarget);
            replaceSelf = s_Parent;
            replaceTarget = s_ParentTarget;
            return true;
        }
        if (s_Round == 1) {
            LogConfigs("round 2 ended, racer configs", cfg, 4);
            for (s32 s = 0; s < 4; s++) {
                s_Picks[s][0] = cfg[s].body;
                s_Picks[s][1] = cfg[s].tire;
                s_Picks[s][2] = cfg[s].glider;
                s_Picks[s][3] = cfg[s].character;
                s_Picks[s][4] = cfg[s].variant;
                s_Have[s] = s < config::g_RequestedPlayers - 4;
            }
            std::memcpy(cfg, s_Round1, sizeof(s_Round1));
            s_Round = 2;
            s_Remap = false;
            LOG("sel58: round 2 done; players 1-4's picks put back, players 5-%d: chars %u %u %u %u", config::g_RequestedPlayers,
                s_Picks[0][3], s_Picks[1][3], s_Picks[2][3], s_Picks[3][3]);
        }
        return false;
    }

    void AfterPadUpdate(u8* mgr) {
        if (!s_Remap || mgr == nullptr)
            return;
        for (s32 i = 0; i < 4; i++)
            std::memcpy(mgr + i * PadBlock + PadFirst, mgr + (i + 4) * PadBlock + PadFirst, PadBlock);
        u32* st = reinterpret_cast<u32*>(mgr + PadStyles);
        for (s32 i = 0; i < 4; i++)
            st[i] = st[i + 4];
    }

    const u32* ExtraPick(s32 s) { return (s >= 0 && s < 4 && s_Have[s]) ? s_Picks[s] : nullptr; }
}
