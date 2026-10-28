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

        /* Page::transition callers seen in the 5-player flow (emulator run, selprobe + trace logs). */
        constexpr uintptr_t CharaFlowCaller = 0x435C24;    /* the flow switching to its character select state (target = this+0x1D0) */
        constexpr uintptr_t PartsFlowCaller = 0x8BC4A8;    /* the parts flow object starting (target = this+0x1D0) */
        constexpr ptrdiff_t PartsBackTarget = 0x1F8;       /* the same object's state the B button takes back to the character screen (caller 8B4270) */
        constexpr ptrdiff_t CharaFlowTarget = 0x1D0;
        constexpr ptrdiff_t PadBlock = 0xC40;
        constexpr ptrdiff_t PadFirst = 0x58;
        constexpr ptrdiff_t PadStyles = 0x30;

        struct Config { u32 body, tire, glider, character; u16 variant, pad; u32 type, extra; };
        static_assert(sizeof(Config) == 0x1C);

        s32 s_Round = 0;               /* 0 before, 1 = the second round is running, 2 = done */
        u8* s_Parent = nullptr;        /* the flow object that last switched to its character select state */
        u8* s_ParentTarget = nullptr;
        bool s_Remap = false;
        bool s_CharaUp = false;
        u32 s_Wait = 0;
        u32 s_Picks[4][5] = {};
        bool s_Have[4] = {};
        u8* s_Settings = nullptr;
        constexpr size_t SnapSize = 0x2000;
        u8 s_Snap[3][SnapSize];

        /* sel58 probe: which words of the race settings object a select round changed. */
        void Snapshot(s32 i) {
            if (s_Settings != nullptr)
                std::memcpy(s_Snap[i], s_Settings, SnapSize);
        }

        void Diff(const char* what, s32 a, s32 b) {
            if (s_Settings == nullptr)
                return;
            const u32* x = reinterpret_cast<const u32*>(s_Snap[a]);
            const u32* y = reinterpret_cast<const u32*>(s_Snap[b]);
            s32 n = 0;
            for (size_t i = 0; i < SnapSize / 4 && n < 120; i++) {
                if (x[i] != y[i]) {
                    LOG("sel58: %s: settings+%03zx: %08x -> %08x", what, i * 4, x[i], y[i]);
                    n++;
                }
            }
            LOG("sel58: %s: %d words differ (settings %p)", what, n, s_Settings);
        }

    }

    void SetSettings(u8* settings) { s_Settings = settings; }

    bool On() { return config::Get().sel58 && config::g_RequestedPlayers > 4; }

    void Reset() {
        s_Round = 0;
        s_Parent = s_ParentTarget = nullptr;
        s_Remap = false;
        s_CharaUp = false;
        std::memset(s_Have, 0, sizeof(s_Have));
    }

    bool OnTransition(u8* self, u8* target, uintptr_t caller, u8*& replaceSelf, u8*& replaceTarget) {
        if (!On())
            return false;
        if (caller == CharaFlowCaller && target - self == CharaFlowTarget && s_Round != 1) {
            s_Round = 0;   /* the character select starts afresh (a new pick, or back from a race): both rounds are due again */
            s_Parent = self;
            s_ParentTarget = target;
            Snapshot(0);
            LOG("sel58: character select flow object %p (state %p)", self, target);
            return false;
        }
        /* The parts screen was confirmed: the flow object moves on to the rules page. Round 1: take the game's back path to the
         * character screen instead; round 2: let it go on, with round 1's picks put back. */
        if (caller != PartsFlowCaller || target - self != CharaFlowTarget)
            return false;
        if (s_Round == 0) {
            Snapshot(1);
            Diff("round 1 changed", 0, 1);
            s_Round = 1;
            s_CharaUp = false;
            s_Wait = 0;
            s_Remap = false;   /* OnPageShown starts it: the controller check before the character screen needs the real pads 1-4 */
            LOG("sel58: round 2 for players 5-%d: the game's own back transition (flow %p -> this+%lx) to the character select, "
                "pads 5-8 mapped onto slots 1-4", config::g_RequestedPlayers, self, static_cast<unsigned long>(PartsBackTarget));
            replaceSelf = self;
            replaceTarget = self + PartsBackTarget;
            return true;
        }
        if (s_Round == 1) {
            Snapshot(2);
            Diff("round 2 changed", 1, 2);
            s_Round = 2;
            s_Remap = false;
            LOG("sel58: round 2 ended");
        }
        return false;
    }

    void OnPageShown(s32 id) {
        if (s_Round == 1 && !s_Remap && (id == 45 || id == 46)) {
            s_CharaUp = true;
        }
    }

    /* The game's controller check runs just after the character screen is shown and opens the "Unlock" page (11) while
     * the pads are assigned; with the pads remapped it failed for player 1 and looped. Remap once that page is hidden. */
    void OnPageHidden(s32 id) {
        if (s_Round == 1 && s_CharaUp && !s_Remap && id == 11) {
            s_Remap = true;
            LOG("sel58: controller prompt closed: pads 5-8 now drive the menu panels");
        }
    }

    void AfterPadUpdate(u8* mgr) {
        if (mgr == nullptr)
            return;
        /* Round 2's character screen usually comes up without another controller check (emulator): start the remap a while
         * after the round began, unless the prompt-closed event did it earlier. */
        if (s_Round == 1 && !s_Remap && ++s_Wait == 240) {
            s_Remap = true;
            LOG("sel58: pads 5-8 now drive the menu panels (timer)");
        }
        if (!s_Remap)
            return;
        for (s32 i = 0; i < 4; i++)
            std::memcpy(mgr + i * PadBlock + PadFirst, mgr + (i + 4) * PadBlock + PadFirst, PadBlock - PadFirst);   /* the data starts at +0x58: a full-stride copy overran into the next block's header */
        u32* st = reinterpret_cast<u32*>(mgr + PadStyles);
        for (s32 i = 0; i < 4; i++)
            st[i] = st[i + 4];
    }

    const u32* ExtraPick(s32 s) { return (s >= 0 && s < 4 && s_Have[s]) ? s_Picks[s] : nullptr; }
}
