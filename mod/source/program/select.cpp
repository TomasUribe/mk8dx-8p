#include "select.hpp"

#include <cstring>

#include "config.hpp"
#include "game.hpp"
#include "pause.hpp"
#include "sd_log.hpp"
#include "selscreen.hpp"
#include "lib.hpp"
#include "npad.hpp"

namespace mk8p::sel {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        /* Page::transition callers seen in the 5-player flow (emulator run, selprobe + trace logs). */
        constexpr uintptr_t CharaFlowCaller = 0x435C24;    /* the flow switching to its character select state (target = this+0x1D0) */
        constexpr uintptr_t PartsFlowCaller = 0x8BC4A8;    /* the parts flow object starting (target = this+0x1D0) */
        constexpr ptrdiff_t PartsBackTarget = 0x1F8;       /* the same object's state the B button takes back to the character screen (caller 8B4270) */
        constexpr ptrdiff_t CharaFlowTarget = 0x1D0;

        struct Config { u32 body, tire, glider, character; u16 variant, pad; u32 type, extra; };
        static_assert(sizeof(Config) == 0x1C);

        s32 s_Round = 0;               /* 0 before, 1 = the second round is running, 2 = done */
        u8* s_Parent = nullptr;        /* the flow object that last switched to its character select state */
        u8* s_ParentTarget = nullptr;
        bool s_Remap = false;
        bool s_CharaUp = false;
        bool s_SelectUp = false;
        bool s_KartsUp = false;
        u32 s_Wait = 0;
        u32 s_Picks[4][5] = {};   /* per extra player: body, tire, glider, character */
        /*
         * The select screens keep each slot's picks in the race settings, four u32 per kind, one per slot (emulator, round 1 diffs):
         * +0x1FB4 a copy of the characters, +0x1FC4 characters, +0x1FD4 bodies, +0x1FE4 tires, +0x1FF4 gliders. The four local
         * Player objects mirror them (+0x20C body, +0x214 tire, +0x218 glider, +0x21C character).
         */
        constexpr ptrdiff_t PickCopy = 0x1FB4;
        constexpr ptrdiff_t PickChara = 0x1FC4, PickBody = 0x1FD4, PickTire = 0x1FE4, PickGlider = 0x1FF4;
        constexpr size_t PickSpan = 0x1FF4 + 16 - 0x1FB4;
        bool s_Have[4] = {};
        u8* s_Settings = nullptr;
        constexpr size_t SnapSize = 0x2100;
        u8 s_Snap[3][SnapSize];
        constexpr size_t PlSize = 0x2B0;
        u8 s_PlSnap[3][4][PlSize];   /* sel58 probe: the 4 local Player objects (parts may live there) */


        /* sel58 probe: which words of the race settings object a select round changed. */
        u8* PlayerObj(s32 k) {
            u8* mgr = reinterpret_cast<u8* (*)()>(exl::util::modules::GetTargetStart() + game::GetPlayerMgr)();
            if (mgr == nullptr)
                return nullptr;
            u8** players = *reinterpret_cast<u8***>(mgr + game::PlayerMgrPlayers + 8);
            return players != nullptr ? players[k] : nullptr;
        }

        void Snapshot(s32 i) {
            if (s_Settings != nullptr)
                std::memcpy(s_Snap[i], s_Settings, SnapSize);
            for (s32 k = 0; k < 4; k++)
                if (u8* pl = PlayerObj(k))
                    std::memcpy(s_PlSnap[i][k], pl, PlSize);
        }

        void DiffPlayers(const char* what, s32 a, s32 b) {
            for (s32 k = 0; k < 4; k++) {
                const u32* x = reinterpret_cast<const u32*>(s_PlSnap[a][k]);
                const u32* y = reinterpret_cast<const u32*>(s_PlSnap[b][k]);
                s32 n = 0;
                for (size_t i = 0; i < PlSize / 4 && n < 40; i++)
                    if (x[i] != y[i]) {
                        LOG("sel58: %s: player %d +%03zx: %08x -> %08x", what, k, i * 4, x[i], y[i]);
                        n++;
                    }
            }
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

    void ColourPanels(s32 add);

    void SetSettings(u8* settings) { s_Settings = settings; }
    u8* Settings() { return s_Settings; }

    bool On() { return config::Get().sel58 && !config::Get().dual8 && config::g_RequestedPlayers > 4; }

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
            DiffPlayers("round 1 changed", 0, 1);
            s_Round = 1;
            s_CharaUp = false;
            s_Wait = 0;
            s_Remap = false;   /* OnPageShown starts it: the controller check before the character screen needs the real pads 1-4 */
            LOG("sel58: round 2 for players 5-%d: the game's own back transition (flow %p -> this+%lx) to the character select, "
                "pads 5-8 mapped onto slots 1-4", config::g_RequestedPlayers, self, static_cast<unsigned long>(PartsBackTarget));
            if (config::Get().sel8)
                selscreen::Swap();
            else
                ColourPanels(4);   /* here, on the menu thread: from the controller-read hook (PadId) it stalled the input thread */
            replaceSelf = self;
            replaceTarget = self + PartsBackTarget;
            return true;
        }
        if (s_Round == 1) {
            Snapshot(2);
            Diff("round 2 changed", 1, 2);
            if (config::Get().sel8)
                selscreen::Swap();
            else
                ColourPanels(0);
            DiffPlayers("round 2 changed", 1, 2);
            /* The select screens keep each slot's character in the race settings: settings+0x1FC4 + 4 * slot (a copy at +0x1FB4;
             * Baby Luigi 0x12 / Baby Daisy 0x14 in the emulator). Take round 2's for players 5-8, put round 1's back. */
            if (s_Settings != nullptr) {
                for (s32 s = 0; s < 4; s++) {
                    auto word = [&](ptrdiff_t base) { return *reinterpret_cast<u32*>(s_Snap[2] + base + 4 * s); };
                    s_Picks[s][0] = word(PickBody);
                    s_Picks[s][1] = word(PickTire);
                    s_Picks[s][2] = word(PickGlider);
                    s_Picks[s][3] = word(PickChara);
                    s_Have[s] = s < config::g_RequestedPlayers - 4 && s_Picks[s][3] < 100;
                    if (s_Have[s])
                        LOG("sel58: player %d picked character %u, body %u, tire %u, glider %u", 5 + s, s_Picks[s][3], s_Picks[s][0],
                            s_Picks[s][1], s_Picks[s][2]);
                }
                /* Round 1's values back (players 1-4 race with those). */
                std::memcpy(s_Settings + PickCopy, s_Snap[1] + PickCopy, PickSpan);
                LOG("sel58: players 1-4's choices put back (first character %u)", *reinterpret_cast<u32*>(s_Settings + PickChara));
            }
            s_Round = 2;
            s_Remap = false;
            LOG("sel58: round 2 ended");
        }
        return false;
    }

    /*
     * The character screen's four player panels (name banner + its five sub-parts) take their colour from CharaPanel::setPlayer
     * (4BE55C: layout animation frame player + 1 on the banner and each sub-part). They live in the Lyt_CharaPartsM2 page (id 22:
     * list at +0x1E8 count / +0x1F0 data). Round 2: recolour them as players 5-8 (player + 4); round 1's colours back after it.
     */
    void ColourPanels(s32 add) {
        auto base = exl::util::modules::GetTargetStart();
        u8* mgr = reinterpret_cast<u8* (*)()>(base + game::UiManager.offset)();
        if (mgr == nullptr)
            return;
        u32 n = *reinterpret_cast<u32*>(mgr + 0x28);
        u8** pages = *reinterpret_cast<u8***>(mgr + 0x30);
        for (u32 id : { 22u, 21u, 23u }) {
            u8* page = id < n ? pages[id] : nullptr;
            if (page == nullptr)
                continue;
            s32 count = *reinterpret_cast<s32*>(page + 0x1E8);
            u8** parts = *reinterpret_cast<u8***>(page + 0x1F0);
            if (parts == nullptr || count <= 0 || count > 4)
                continue;
            for (s32 k = 0; k < count; k++)
                if (parts[k] != nullptr)
                    reinterpret_cast<void (*)(u8*, s32)>(base + game::CharaPanelPlayer.offset)(parts[k], k + add);
            LOG("sel58: %d character panels of page %u coloured as players %d-%d", count, id, 1 + add, count + add);
        }
    }

    void OnRaceSetup() { s_SelectUp = s_KartsUp = false; }

    void OnPageShown(s32 id) {
        if (id >= 43 && id <= 50)   /* 44 / 47: single player's character and parts screens */
            s_KartsUp = true;
        else if ((id >= 52 && id <= 54) || id == 58)
            s_KartsUp = false;
        if (id >= 45 && id <= 50)
            s_SelectUp = true;
        else if (id == 52 || id == 54)
            s_SelectUp = false;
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

    bool InRound2() { return s_Round == 1; }
    s32 Round() { return s_Round; }
    bool SelectUp() { return s_SelectUp; }
    bool KartsUp() { return s_KartsUp; }

    static bool s_BContext = false;
    void SetBContext(bool on) { s_BContext = on; }

    u32 PadId(u32 id) {
        if (!config::Get().sel58)
            return id;   /* the controller hooks are installed for pause58 alone too: select remaps belong to sel58 */
        if (s_BContext) {
            static u32 reads = 0;
            if (config::Get().verbose && ++reads % 2000 == 1)
                LOG("dual8: pad read in B's context #%u: id %u -> %u (style of %u: %x)", reads, id, id + 4, id + 4, id < 4 ? nn::hid::GetNpadStyleSet(id + 4).bits : 0);
            return (id < 4 && nn::hid::GetNpadStyleSet(id + 4).bits != 0) ? id + 4 : id;
        }
        if (s_Round != 1)
            return id;
        /* Round 2's character screen usually comes up without another controller check (emulator): start the remap a while
         * after the round began (counted in controller reads), unless the prompt-closed event did it earlier. */
        if (!s_Remap && ++s_Wait == 2000) {
            u32 st[8];
            for (u32 i = 0; i < 8; i++)
                st[i] = nn::hid::GetNpadStyleSet(i).bits;   /* s_Remap is still off: the real answers */
            s_Remap = true;
            LOG("sel58: pads 5-8 now drive the menu panels (timer); style sets No1-No8: %x %x %x %x | %x %x %x %x", st[0], st[1],
                st[2], st[3], st[4], st[5], st[6], st[7]);
        }
        /* Only a slot whose pad 5-8 exists is remapped; the panels of players that aren't playing keep their real pads, so
         * the game's check (every one of the four panels needs a connected controller) still passes. */
        if (s_Remap && id < 4 && nn::hid::GetNpadStyleSet(id + 4).bits != 0)
            return id + 4;
        return id;
    }

    /* only these have colours (41FFD8: Yoshi, Shy Guy, the Inklings, Birdo; the others in the lists are characters of their own); the pick's field keeps an old value for the rest */
    bool HasColours(u32 chara) { return chara == 4 || chara == 0x10 || chara == 0x29 || chara == 0x2A || chara == 0x2C; }

    void SetExtraPick(s32 s, u32 body, u32 tire, u32 glider, u32 chara, u32 variant) {
        if (s < 0 || s >= 4)
            return;
        s_Picks[s][0] = body;
        s_Picks[s][1] = tire;
        s_Picks[s][2] = glider;
        s_Picks[s][3] = chara;
        s_Picks[s][4] = HasColours(chara) ? variant : 0;
        s_Have[s] = chara < 100;
        LOG("dual8: player %d picked character %u (colour %u), body %u, tire %u, glider %u", 5 + s, chara, s_Picks[s][4], body, tire, glider);
    }

    const u32* ExtraPick(s32 s) { return (s >= 0 && s < 4 && s_Have[s]) ? s_Picks[s] : nullptr; }
}
