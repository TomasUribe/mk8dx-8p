#include <atomic>
#include "lib.hpp"

#include "config.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "hwtest.hpp"
#include "npad.hpp"
#include "motion.hpp"
#include "pace.hpp"
#include "pause.hpp"
#include "sd_log.hpp"
#include "picks.hpp"
#include "racers.hpp"
#include "select.hpp"
#include "selscreen.hpp"
#include "ftrace.hpp"
#include "effects.hpp"
#include "gpupool.hpp"
#include "blooper.hpp"
#include "lakitu.hpp"
#include "hud.hpp"
#include "share.hpp"
#include "sounds.hpp"
#include "views.hpp"

#include <nn/fs.hpp>

#define MK8P_VERSION "0.13.0-beta.14"

namespace nn::fs {
    Result MountRom(char const* name, void* cache, unsigned long cacheSize);
}


/* nn::diag::detail::AbortImpl variants (bound by mangled name: exlaunch's nn::Result is a plain u32). */
extern "C" void Mk8pAbortImplWithInfo() asm("_ZN2nn4diag6detail9AbortImplEPKcS3_S3_iPKNS_6ResultEPKNS_2os17UserExceptionInfoES3_z");
extern "C" void Mk8pAbortImpl() asm("_ZN2nn4diag6detail9AbortImplEPKcS3_S3_iPKNS_6ResultES3_z");

extern "C" {
    void _ZN2nn2la21CommonArgumentsWriterC1Ej(void* writer, u32 version);                                           /* nn::la::CommonArgumentsWriter(version) */
    void _ZN2nn2la15PushToInChannelENS_6applet19LibraryAppletHandleEPKvm(void* handle, const void* data, size_t size);   /* nn::la::PushToInChannel */
}

namespace nn::hid {
    struct ControllerSupportResultInfo;
    struct ControllerSupportArg;
    Result ShowControllerSupport(ControllerSupportResultInfo* out, ControllerSupportArg const& arg);
}

namespace {
    using namespace mk8p;

    uintptr_t Base() { return exl::util::modules::GetTargetStart(); }
    uintptr_t Off(void* p) { return reinterpret_cast<uintptr_t>(p) - Base(); }
    u32 ReadInst(uintptr_t off) { return *reinterpret_cast<const u32*>(Base() + off); }

    template<typename T>
    T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

    void WriteInst(const game::Site& site, u32 inst, const char* why) {
        exl::patch::CodePatcher p(site.offset);
        p.Write<u32>(inst);
        LOG("patch %s @main+%lx: %08x -> %08x (%s)", site.name, site.offset, site.expected, inst, why);
    }

    bool VerifySites() {
        bool ok = true;
        for (const auto& s : game::AllSites) {
            u32 found = ReadInst(s.offset);
            if (found != s.expected) {
                LOG("site %s @main+%lx: found %08x, expected %08x", s.name, s.offset, found, s.expected);
                ok = false;
            }
        }
        return ok;
    }

    /* ---- trace hooks (observation only; they never change what the game does) ---- */

    HOOK_DEFINE_INLINE(StorePlayerCount) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            u8* settings = reinterpret_cast<u8*>(ctx->X[8]);
            s32 count = ctx->W[21];
            s32 split = *reinterpret_cast<s32*>(settings + game::SettingsSplitMode);
            config::g_RequestedPlayers = count;
            sel::Reset();
            sel::SetSettings(settings);
            if (count > 4 && config::Get().cap4) {
                /* The game stores w21 and passes it on to PlayerMgr::setup right after this. */
                ctx->W[21] = 4;
                LOG("race settings %p: %d players picked -> game runs 4 local players, %d extra (cap4), split mode = %d",
                    settings, count, count - 4, split);
                return;
            }
            LOG("race settings %p: local players = %d, split mode = %d", settings, count, split);
        }
    };

    /*
     * lan4: 1 to 4 players of this console in wireless / LAN play (the game: 1 or 2). The main menu's wireless row gets buttons 3 and 4; the game
     * only knows "2 players", so choosing one of them runs the game's own path for 2 with the constants of that path changed to the number chosen.
     */
    s32 s_LanPlayers = 2;

    void SetLanPlayers(s32 n) {
        if (n == s_LanPlayers)
            return;
        s_LanPlayers = n;
        auto write = [](ptrdiff_t at, u32 inst) { exl::patch::CodePatcher p(at); p.Write<u32>(inst); };
        const u32 mov = n == 4 ? 0x321E03E0 : n == 3 ? 0x320007E0 : 0x321F03E0;   /* mov w0, #n */
        write(game::LanStoreCount.offset, mov | 9);
        write(game::LanMgrCount.offset, mov | 1);
        write(game::LanLoginCount.offset, mov);
        for (const auto& s : game::LanOneOrTwo) {   /* bit ? 1 : n = n >> (bit << (n == 4)) */
            write(s.tst, n == 4 ? 0x531F0000 : 0x12000000);
            write(s.mov, mov | s.n);
        }
        LOG("lan4: %d players on this console", n);
    }

    HOOK_DEFINE_INLINE(TopRowButtons) {   /* the row's type picks its buttons: 5 = 4 of them, as 3 (wireless) has 2 */
        static void Callback(exl::hook::InlineCtx* ctx) {
            if (ctx->W[8] == game::TopRowWireless)
                ctx->W[8] = game::TopRowFour;
        }
    };
    HOOK_DEFINE_TRAMPOLINE(TopRowInit) {
        static void Callback(u8* row) {
            Orig(row);
            if (At<s32>(row, game::TopRowType) != game::TopRowWireless || At<s32>(row, game::TopRowCount) != 4)
                return;
            auto find = [](u8* part, const char* name) {
                struct SafeString { uintptr_t vtable; const char* str; } n {
                    *reinterpret_cast<uintptr_t*>(Base() + game::SafeStringVtableGot) + 0x10, name };
                return reinterpret_cast<u8* (*)(u8*, SafeString*)>(Base() + game::FindPane.offset)(part + 0x30, &n);
            };
            if (u8* cursor = find(row, "N_Cursor_00"); cursor != nullptr) {   /* the gold frame around the row: two buttons wider */
                At<f32>(cursor, game::PaneSize) += 2 * game::TopButtonPitch;
                At<f32>(cursor, game::PaneTranslate) += game::TopButtonPitch;
            }
            for (s32 k = 2; k < 4; k++) {
                u8* button = At<u8*>(row, game::TopRowList + 8 * k);
                At<s32>(button, game::TopButtonId) = game::ButtonWireless1P + k;
                u8* pane = find(button, "T_Num_00");
                void* text = reinterpret_cast<void* (*)(s32)>(Base() + game::MessageById)(game::MessagePlayers2 + k - 1);
                reinterpret_cast<void (*)(void*, void*)>(Base() + game::PaneSetText)(pane, text);
            }
            LOG("lan4: wireless play for 1 to 4 players in the main menu");
        }
    };

    HOOK_DEFINE_TRAMPOLINE(TitleSelectOnEvent) {
        static u64 Callback(u8* self, u8* ev) {
            s32& id = *reinterpret_cast<s32*>(ev + 0x8);
            const s32 type = *reinterpret_cast<s32*>(ev + 0x28), button = id;
            if (*reinterpret_cast<void**>(ev) == nullptr)
                return Orig(self, ev);
            const bool decide = type == 2 && button >= 0xA && button < 0x64;
            if (decide) {
                s32 row = button / 10, players = button % 10 + (row == 2 ? 2 : 1);   /* 0xA single, 0x14 2-8 players, 0x1E online, 0x28 wireless */
                LOG("title-select: decide button 0x%x (%d players)", button, players);
                if (config::Get().lan4)
                    SetLanPlayers(row == 4 && players > 2 ? players : 2);
                if (row != 2 && config::g_RequestedPlayers > 4) {   /* a game for 5-8 before: over (only that row stores a count) */
                    config::g_RequestedPlayers = players;
                    sel::Reset();
                }
            }
            if (button <= game::ButtonWireless1P + 1 || button > game::ButtonWireless1P + 3)
                return Orig(self, ev);
            id = game::ButtonWireless1P + 1;
            u64 r = Orig(self, ev);
            id = button;
            return r;
        }
    };

    /* lan4: what this console tells the session about itself (+0 = its players, then name and Mii) */
    HOOK_DEFINE_TRAMPOLINE(LanSessionInfo) {
        struct Info { u8 raw[0x80]; };   /* returned through x8 */
        static Info Callback(s32 players) {
            LOG("lan4: session info for %d players -> %d", players, players == 2 ? s_LanPlayers : players);
            return Orig(players == 2 ? s_LanPlayers : players);
        }
    };

    u8* s_LanSettings = nullptr;
    HOOK_DEFINE_INLINE(LanCountStored) {
        static void Callback(exl::hook::InlineCtx* ctx) { s_LanSettings = reinterpret_cast<u8*>(ctx->X[8]); }
    };
    bool LanFour() {   /* wireless or LAN play with 3 or 4 players on this console */
        return s_LanSettings != nullptr && *reinterpret_cast<s32*>(s_LanSettings + game::SettingsSplitMode) == game::ModeWireless2P
            && *reinterpret_cast<s32*>(s_LanSettings + game::SettingsPlayers) > 2;
    }
    s32 LanPage(s32 id) {
        return (id == 0x2D || id == 0x30) && LanFour() ? id + 1 : id;
    }
    /* lan4: the podiums of the 2-player character and kart screens (two half-screen views) -> those of local play with 3-4 players (four views) */
    HOOK_DEFINE_TRAMPOLINE(MenuViews) {
        static void Callback(u8* cfg, const s32* kind) {
            s32 k = *kind;
            if (k == game::MenuViews2P && LanFour())
                k = game::MenuViews4P;
            if (config::Get().selprobe)
                LOG("menu views: kind %d -> %d", *kind, k);
            Orig(cfg, &k);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(NetSetError) {
        static void Callback(void* mgr, const s32* code) {
            LOG("lan4: net error %d from main+%lx", *code, Off(__builtin_return_address(0)));
            Orig(mgr, code);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(NetReport) {
        static void Callback(const s32* kind, const char* why) {
            LOG("lan4: net report %d \"%s\" from main+%lx", *kind, why, Off(__builtin_return_address(0)));
            Orig(kind, why);
        }
    };
    /*
     * lan4: a console sends the records of its players (0x118 bytes + 0x10 each: kart, Mii, name) in one message. The network packet around it
     * has room for two players' next to the other modules' messages (more: net error 11, "communication error"). The message is repeated until
     * every console has it, and the receiver takes each record on its own: send two at a time.
     */
    HOOK_DEFINE_TRAMPOLINE(LanInfoPack) {
        static void Callback(u8* module) {
            s32& count = *reinterpret_cast<s32*>(module + 0x70);
            void**& list = *reinterpret_cast<void***>(module + 0x78);
            const s32 all = count;
            void** const first = list;
            if (all <= 2)
                return Orig(module);
            static u32 s_Turn = 0;
            s32 from = (s_Turn++ & 1) != 0 ? 2 : 0;
            if (s_Turn == 1)
                LOG("lan4: %d players' records: two messages", all);
            list = first + from;
            count = from == 0 ? 2 : all - 2;
            Orig(module);
            list = first;
            count = all;
        }
    };
    /*
     * lan4: the game lets one choose a Mii for player 2 only; players 3 and 4 had player 1's and no name. They get the console's next Miis that
     * nobody here uses, the way the game gives player 2 theirs (LanSecondMii). A console with fewer Miis than players keeps player 1's.
     */
    void LanGiveMii(u32 index) {
        u8* mgr = reinterpret_cast<u8* (*)()>(Base() + game::PlayerManager)();
        u8** players = At<u8**>(mgr, 0x58);
        s32 kind = 3;
        u8* data = reinterpret_cast<u8* (*)(s32*)>(Base() + game::UiData)(&kind);
        if (data == nullptr || index >= At<u32>(mgr, 0x50))
            return;
        u8* player = players[index];
        const s32 count = At<s32>(data, game::MiiListCount);
        for (s32 i = 0; i < count; i++) {
            u8* m = At<u8*>(At<u8**>(data, game::MiiListCount + 8)[i], 0);
            bool used = m == nullptr;
            for (u32 k = 0; k < index && !used; k++)   /* (a Mii's first 16 bytes are its id) */
                used = __builtin_memcmp(players[k] + game::PlayerMii, m, 16) == 0;
            if (used)
                continue;
            reinterpret_cast<void (*)(u8*, u32, u32)>(Base() + game::PlayerGuest)(player, 1, 1);
            reinterpret_cast<void (*)(u8*, const u8*)>(Base() + game::PlayerSetMii)(player, m);
            At<u8>(player, 0x236) = 1;
            reinterpret_cast<void (*)(u8*)>(Base() + game::RatingReset)(player + 0xDC);
            reinterpret_cast<void (*)(u8*)>(Base() + game::RatingReset)(player + 0xE0);
            LOG("lan4: player %d gets Mii %d of %d", index + 1, i + 1, count);
            return;
        }
        LOG("lan4: no Mii left for player %d (%d on this console)", index + 1, count);
    }
    HOOK_DEFINE_TRAMPOLINE(LanSecondMii) {   /* "Select a second Mii": decided */
        static void Callback(u8* page) {
            Orig(page);
            for (s32 i = 2; i < s_LanPlayers; i++)
                LanGiveMii(i);
        }
    };
    /*
     * lan4: the network module keeps the Miis of its two local players to see changes, and takes players 3 and 4 for the first one: player 1's
     * would be overwritten.
     */
    struct LanOwnMii {
        u8* mii;
        u8 saved[game::MiiSize];
        LanOwnMii(u8* self, u32 index) : mii(index >= 2 ? At<u8*>(self, game::LanOwnMiis) : nullptr) {
            if (mii != nullptr) __builtin_memcpy(saved, mii, sizeof(saved));
        }
        ~LanOwnMii() {
            if (mii != nullptr) __builtin_memcpy(mii, saved, sizeof(saved));
        }
    };
    HOOK_DEFINE_TRAMPOLINE(LanPlayerRecord) {
        static void Callback(u8* self, u8* player, void* key, u32 force, u32 index) {
            LanOwnMii keep(self, index);
            Orig(self, player, key, force, index);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(LanPlayerUpdate) {
        static void Callback(u8* self, u32 index) {
            LanOwnMii keep(self, index);
            Orig(self, index);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(PageLinkSet) {
        static void Callback(void* link, const s32* page, const s32* state, const s32* back, s32 a, s32 b) {
            s32 id = LanPage(*page), prev = LanPage(*back);
            Orig(link, &id, state, &prev, a, b);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(PageLinkNext) {
        static void Callback(void* link, const s32* page, const s32* state, s32 a) {
            s32 id = LanPage(*page);
            Orig(link, &id, state, a);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(PageById) {
        static void* Callback(const s32* page) {
            s32 id = LanPage(*page);
            return Orig(&id);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PlayerMgrSetup) {
        static u64 Callback(void* mgr, s32 count, bool a, bool b) {
            LOG("PlayerMgr::setup(%p, count=%d, %d, %d) from main+%lx", mgr, count, a, b, Off(__builtin_return_address(0)));
            return Orig(mgr, count, a, b);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PageTransition) {
        static u64 Callback(u8* self, u8* target) {
            static int s_Count = 0;
            uintptr_t caller = Off(__builtin_return_address(0));
            if (s_Count < 500 && config::Get().trace) {
                s_Count++;
                LOG("page transition %p -> this+%lx from main+%lx", self, target - self, caller);
            }
            if (selscreen::HoldTransition(self, target, caller))
                return 0;
            u8 *rs = nullptr, *rt = nullptr;
            if (sel::OnTransition(self, target, caller, rs, rt))
                return Orig(rs, rt);
            return Orig(self, target);
        }
    };

    /* padstack probe: the call chain (frame pointers) of each distinct controller state read, once. */
    [[gnu::noinline]] void LogPadChain(u32 id) {
        if (!config::Get().padstack)
            return;
        static u64 seen[64];
        static u32 n = 0;
        uintptr_t chain[8] = {};
        uintptr_t* fp = static_cast<uintptr_t*>(__builtin_frame_address(0));
        s32 d = 0;
        for (; d < 8 && fp != nullptr && reinterpret_cast<uintptr_t>(fp) > 0x1000; d++) {
            chain[d] = fp[1] - Base();
            fp = reinterpret_cast<uintptr_t*>(fp[0]);
        }
        u64 h = 1469598103934665603ull;
        for (s32 i = 1; i < d; i++)
            h = (h ^ chain[i]) * 1099511628211ull;
        for (u32 i = 0; i < n; i++)
            if (seen[i] == h)
                return;
        if (n >= 64)
            return;
        seen[n++] = h;
        LOG("padstack: pad %u read via main+%lx <- %lx <- %lx <- %lx <- %lx <- %lx <- %lx", id, chain[1], chain[2], chain[3], chain[4],
            chain[5], chain[6], chain[7]);
    }

    /* sel58: the game's controller reads answered with No5-No8's during round 2 (select.hpp). */
    HOOK_DEFINE_TRAMPOLINE(NpadStyleSetHook) {
        static nn::hid::NpadStyleSet Callback(u32 const& id) {
            u32 pad = sel::PadId(id);
            return hwtest::Virtual(pad) ? nn::hid::NpadStyleSet{ hwtest::Style(pad) } : Orig(pad);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(NpadStateFullHook) {
        static void Callback(nn::hid::NpadFullKeyState* st, u32 const& id) {
            LogPadChain(id);
            u32 pad = sel::PadId(id);
            if (hwtest::Virtual(pad))
                hwtest::State(pad, reinterpret_cast<npad::StateRaw*>(st));
            else
                Orig(st, pad);
            pause::AfterPadRead(id, npad::StyleFullKey, *reinterpret_cast<npad::StateRaw*>(st));
        }
    };
    HOOK_DEFINE_TRAMPOLINE(NpadStateDualHook) {
        static void Callback(nn::hid::NpadJoyDualState* st, u32 const& id) {
            Orig(st, sel::PadId(id));
            pause::AfterPadRead(id, npad::StyleJoyDual, *reinterpret_cast<npad::StateRaw*>(st));
        }
    };
    /* hwtest: the buttons of the real controllers, whatever the game is told */
    u64 RealButtons() {
        u64 b = 0;
        for (u32 id : { 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 0x20u }) {
            u32 style = NpadStyleSetHook::Orig(id).bits;
            npad::StateRaw st = {};
            if (style & npad::StyleFullKey)
                NpadStateFullHook::Orig(reinterpret_cast<nn::hid::NpadFullKeyState*>(&st), id);
            else if (style & npad::StyleJoyDual)
                NpadStateDualHook::Orig(reinterpret_cast<nn::hid::NpadJoyDualState*>(&st), id);
            else if (style & 2)
                nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadHandheldState*>(&st), id);
            b |= st.buttons;
        }
        return b;
    }

    HOOK_DEFINE_TRAMPOLINE(NpadStateLeftHook) {
        static void Callback(nn::hid::NpadJoyLeftState* st, u32 const& id) {
            Orig(st, sel::PadId(id));
            pause::AfterPadRead(id, npad::StyleJoyLeft, *reinterpret_cast<npad::StateRaw*>(st));
        }
    };
    HOOK_DEFINE_TRAMPOLINE(NpadStateRightHook) {
        static void Callback(nn::hid::NpadJoyRightState* st, u32 const& id) {
            Orig(st, sel::PadId(id));
            pause::AfterPadRead(id, npad::StyleJoyRight, *reinterpret_cast<npad::StateRaw*>(st));
        }
    };

    /*
     * The console's controller screen for 5-8 players. The game's SDK (4.4) sends the 4-player question (applet version 4, 0x21C bytes: a colour and
     * a text for four slots). Since firmware 8.0 the applet also takes version 7 with eight of each (0x430 bytes): the frame of every slot then has
     * its player's colour, as on Switch 2.
     */
    bool s_WideApplet = false;   /* for the length of our ShowControllerSupport call */
    constexpr size_t AppletPrivateSize = 0x14, AppletArg4 = 0x21C, AppletArg8 = 0x430;
    constexpr size_t AppletText = 0x81;
    /* the game's player colours (5-8: Switch 2's, docs/TARGET-LAYOUT.md) */
    constexpr u8 AppletColours[8][4] = { { 0xFB, 0xCC, 0x48, 0xFF }, { 0x0E, 0xEE, 0xF1, 0xFF }, { 0xF4, 0x79, 0x7D, 0xFF }, { 0x76, 0xE9, 0x55, 0xFF },
                                         { 0xE4, 0x39, 0x38, 0xFF }, { 0x12, 0x9C, 0xF9, 0xFF }, { 0xAB, 0x39, 0xF9, 0xFF }, { 0xF0, 0x7F, 0x56, 0xFF } };

    HOOK_DEFINE_TRAMPOLINE(AppletVersionHook) {
        static void Callback(void* writer, u32 version) { Orig(writer, s_WideApplet ? 7 : version); }
    };

    HOOK_DEFINE_TRAMPOLINE(AppletPushHook) {
        static void Callback(void* handle, const void* data, size_t size) {
            static u8 s_Wide[AppletArg8];
            auto in = static_cast<const u8*>(data);
            if (s_WideApplet && size == AppletPrivateSize) {
                u8 priv[AppletPrivateSize];
                std::memcpy(priv, in, sizeof(priv));
                *reinterpret_cast<u32*>(priv + 4) = AppletArg8;
                Orig(handle, priv, sizeof(priv));
                return;
            }
            if (s_WideApplet && size == AppletArg4) {
                std::memset(s_Wide, 0, sizeof(s_Wide));
                std::memcpy(s_Wide, in, 6);            /* min, max, take over, left-justify, pairs of Joy-Con, single */
                s_Wide[6] = 1;                         /* colours */
                std::memcpy(s_Wide + 7, AppletColours, sizeof(AppletColours));
                if (in[6] != 0)
                    std::memcpy(s_Wide + 7, in + 7, 16);
                s_Wide[0x27] = in[0x17];               /* the texts */
                std::memcpy(s_Wide + 0x28, in + 0x18, 4 * AppletText);
                Orig(handle, s_Wide, sizeof(s_Wide));
                LOG("  -> applet8: 8-player question sent (min %d max %d, own colours %d, texts %d)", s_Wide[0], s_Wide[1], in[6], in[0x17]);
                return;
            }
            Orig(handle, data, size);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(ShowControllerSupport) {
        static Result Callback(nn::hid::ControllerSupportResultInfo* out, nn::hid::ControllerSupportArg const& arg) {
            auto a = reinterpret_cast<const u8*>(&arg);
            LOG("ShowControllerSupport(min=%d max=%d takeover=%d leftjust=%d dual=%d single=%d) from main+%lx",
                static_cast<s8>(a[0]), static_cast<s8>(a[1]), a[2], a[3], a[4], a[5], Off(__builtin_return_address(0)));
            if (hwtest::Active()) {
                /* nobody is there to answer; the virtual controllers are all connected (hwtest::Tick does the rest) */
                auto o = reinterpret_cast<u8*>(out);
                o[0] = a[0];
                *reinterpret_cast<u32*>(o + 4) = 0;
                hwtest::ControllerScreenSkipped();
                LOG("  -> hwtest: answered with %d players, not shown", static_cast<s8>(a[0]));
                return 0;
            }
            if (config::Get().skipapplet && config::g_RequestedPlayers > 4) {
                /* The SDK 4.4 applet only knows 4 players and drops every other controller on close. */
                auto o = reinterpret_cast<u8*>(out);
                o[0] = 4;
                *reinterpret_cast<u32*>(o + 4) = 0;
                LOG("  -> skipped (skipapplet, %d players picked): reporting 4 players, controllers stay as paired",
                    config::g_RequestedPlayers);
                return 0;
            }
            /* applet8: ask the applet for up to 8 players (the game asks for 4: min 4, max 4). The applet then keeps controllers
             * 5-8 connected on close (the 4-player call drops them); the game still gets 4 players back. */
            auto am = const_cast<u8*>(a);
            u8 savedMax = a[1];
            bool wide = config::Get().applet8 && config::g_RequestedPlayers > 4 && savedMax == 4;
            u8 savedMin = a[0];
            if (wide) {
                am[1] = static_cast<u8>(config::g_RequestedPlayers > 8 ? 8 : config::g_RequestedPlayers);
                if (!config::Get().vpad58 && !config::Get().vmirror58)
                    am[0] = am[1];
            }
            s_WideApplet = wide;
            Result rc = Orig(out, arg);
            s_WideApplet = false;
            if (wide) {
                am[0] = savedMin;
                am[1] = savedMax;
                auto ow = reinterpret_cast<u8*>(out);
                LOG("  -> applet8: called for %d players, got %d back, handing the game 4", config::g_RequestedPlayers,
                    static_cast<s8>(ow[0]));
                if (static_cast<s8>(ow[0]) > 4)
                    ow[0] = 4;
            }
            auto o = reinterpret_cast<const u8*>(out);
            LOG("  -> rc=0x%x players=%d selected npad=0x%x", rc, static_cast<s8>(o[0]), *reinterpret_cast<const u32*>(o + 4));
            return rc;
        }
    };

    /* ---- controller assignment (run 1: player 5 got NULL here) ---- */

    u8* ControllerMgr() {
        return reinterpret_cast<u8* (*)()>(Base() + game::GetControllerMgr.offset)();
    }

    void DumpControllerMgr(u8* mgr) {
        s32 n = At<s32>(mgr, game::CtrlMgrControllers);
        s32 cap = At<s32>(mgr, game::CtrlMgrControllers + 4);
        u8** ctrls = At<u8**>(mgr, game::CtrlMgrControllers + 8);
        LOG("controller manager %p: %d controller objects (capacity %d)", mgr, n, cap);
        for (s32 i = 0; i < n && i < 32; i++) {
            u8* c = ctrls[i];
            LOG("  ctrl[%d] = %p id=%d vtable=main+%lx", i, c, c ? At<s32>(c, game::ControllerSlot) : -99,
                c ? Off(At<void*>(c, 0)) : 0);
        }
    }

    HOOK_DEFINE_REPLACE(GetFreeController) {
        static u8* Callback(u8* owner, s32 self) {
            u8* mgr = ControllerMgr();
            if (mgr == nullptr) {
                LOG("GetFreeController(player %d): no controller manager", self);
                return nullptr;
            }
            static bool s_Dumped = false;
            if (!s_Dumped) {
                s_Dumped = true;
                DumpControllerMgr(mgr);
            }
            s32 n = std::min(At<s32>(mgr, game::CtrlMgrControllers), 32);
            u8** ctrls = At<u8**>(mgr, game::CtrlMgrControllers + 8);
            u8** players = At<u8**>(owner, game::PlayerMgrPlayers + 8);

            for (s32 id = 0; id < n; id++) {
                bool taken = false;
                for (s32 i = 0; i < game::MaxPlayers && !taken; i++) {
                    if (i == self || players[i] == nullptr)
                        continue;
                    u8* held = At<u8*>(players[i], game::PlayerController);
                    taken = held != nullptr && At<s32>(held, game::ControllerSlot) == id;
                }
                if (!taken) {
                    LOG("GetFreeController(player %d) -> ctrl[%d] %p", self, id, ctrls[id]);
                    return ctrls[id];
                }
            }
            if (config::Get().share && n > 0) {
                s32 id = self % n;
                LOG("GetFreeController(player %d): all %d taken, SHARING ctrl[%d] %p", self, n, id, ctrls[id]);
                return ctrls[id];
            }
            LOG("GetFreeController(player %d): all %d taken, returning NULL (game will crash)", self, n);
            return nullptr;
        }
    };

    /* ---- crash logger ----
     * Run 2 lesson: hooking nn::os::detail::UserExceptionHandler runs our code before the SDK has
     * switched to its exception stack, and faults. AbortImpl is a normal call with a valid stack. */

    void LogWords(const char* what, const void* p, size_t bytes) {
        const auto& mainInfo = exl::util::GetMainModuleInfo();
        uintptr_t lo = mainInfo.m_Total.m_Start, hi = lo + mainInfo.m_Total.m_Size;
        auto v = reinterpret_cast<const u64*>(p);
        for (size_t i = 0; i < bytes / 8; i++) {
            if (v[i] >= lo && v[i] < hi)
                LOG("  %s+%03lx: %016lx  (main+%lx)", what, i * 8, v[i], v[i] - lo);
            else if (v[i] != 0)
                LOG("  %s+%03lx: %016lx", what, i * 8, v[i]);
        }
    }

    void LogAbort(exl::hook::InlineCtx* ctx, bool withInfo) {
        auto str = [](u64 p) { return p ? reinterpret_cast<const char*>(p) : "(null)"; };
        u32 rc = ctx->X[4] ? *reinterpret_cast<const u32*>(ctx->X[4]) : 0;
        LOG("!!! nn::diag abort: cond=%s func=%s file=%s line=%d result=0x%x caller=main+%lx",
            str(ctx->X[0]), str(ctx->X[1]), str(ctx->X[2]), ctx->W[3], rc,
            ctx->X[30] - exl::util::modules::GetTargetStart());
        if (withInfo && ctx->X[5] != 0) {
            LOG("  user exception info at %p (non-zero words; registers, then pc/far):", reinterpret_cast<void*>(ctx->X[5]));
            LogWords("info", reinterpret_cast<const void*>(ctx->X[5]), 0x140);
        }
        sdlog::Flush();
    }

    HOOK_DEFINE_INLINE(AbortImplWithInfo) {
        static void Callback(exl::hook::InlineCtx* ctx) { LogAbort(ctx, true); }
    };

    HOOK_DEFINE_INLINE(AbortImplPlain) {
        static void Callback(exl::hook::InlineCtx* ctx) { LogAbort(ctx, false); }
    };

    /* ---- controllers 5-8 ---- */

    HOOK_DEFINE_TRAMPOLINE(SetSupportedNpadIdType) {
        static void Callback(u32 const* ids, unsigned long count) {
            static constexpr u32 AllIds[] = { 0, 1, 2, 3, 4, 5, 6, 7, 0x20 };
            char list[64] = {};
            size_t n = 0;
            for (unsigned long i = 0; i < count && n + 6 < sizeof(list); i++)
                n += std::snprintf(list + n, sizeof(list) - n, "%x ", ids[i]);
            if (config::Get().npad8 && count < 9) {
                LOG("SetSupportedNpadIdType(%s) from main+%lx -> forcing No1-No8 + handheld (npad8)",
                    list, Off(__builtin_return_address(0)));
                Orig(AllIds, 9);
                return;
            }
            LOG("SetSupportedNpadIdType(%s) from main+%lx", list, Off(__builtin_return_address(0)));
            Orig(ids, count);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(DisconnectNpad) {
        static void Callback(u32 const& id) {
            if (config::Get().keep58 && config::g_RequestedPlayers > 4 && id >= 4 && id <= 7) {
                LOG("DisconnectNpad(No%u) from main+%lx: ignored (keep58)", id + 1, Off(__builtin_return_address(0)));
                return;
            }
            LOG("DisconnectNpad(%x) from main+%lx", id, Off(__builtin_return_address(0)));
            Orig(id);
        }
    };

    using NpadStateRaw = npad::StateRaw;
    inline bool ReadNpad(u32 id, u32& style, NpadStateRaw& st) { return npad::Read(id, style, st); }

    /* ---- race probe ---- */

    /* milli-units, so the log needs no %f */
    s32 Milli(f32 v) { return static_cast<s32>(v * 1000.0f); }

    /*
     * Players 1-4: controller No(k+1) raw buttons/sticks -> kart k input struct (unit+0x170: u32 bits,
     * u8 +7, f32 steer +0x0C/+0x10). Logged per player whenever buttons, bits or a stick direction change.
     */
    void TraceInput(u8* director) {
        static u64 s_Last[4][3] = {};
        u8** karts = At<u8**>(director, game::DirectorKarts);
        s32 count = At<s32>(director, game::DirectorKartCount);
        for (s32 k = 0; k < 4 && k < count; k++) {
            u8* unit = karts[k] ? At<u8*>(karts[k], game::KartInfo) : nullptr;
            if (unit == nullptr)
                continue;
            u32 style;
            NpadStateRaw st;
            ReadNpad(k, style, st);
            u8* in = unit + game::UnitInput;
            auto dir = [](s32 v) { return static_cast<u64>(v > 16000 ? 2 : (v < -16000 ? 1 : 0)); };
            u64 now[3] = {
                st.buttons,
                At<u32>(in, 0) | static_cast<u64>(in[7]) << 32,
                dir(st.lx) | dir(st.ly) << 2 | dir(st.rx) << 4 | dir(st.ry) << 6 | static_cast<u64>(style) << 8,
            };
            if (now[0] == s_Last[k][0] && now[1] == s_Last[k][1] && now[2] == s_Last[k][2])
                continue;
            for (int i = 0; i < 3; i++)
                s_Last[k][i] = now[i];
            LOG("in: P%d No%d style=%x btn=%07lx L=(%d,%d) R=(%d,%d) | input=%03x in7=%d steer=(%d,%d)", k + 1, k + 1,
                style, st.buttons, st.lx, st.ly, st.rx, st.ry, At<u32>(in, 0), in[7],
                Milli(At<f32>(in, 0xC)), Milli(At<f32>(in, 0x10)));
        }
    }

    volatile bool s_NewDirector = false;   /* a kart director was (re)built: set by DirectorInitHook, taken by the next kart frame */

    HOOK_DEFINE_TRAMPOLINE(KartCalcAI) {
        static void Callback(u8* director) {
            pace::OnRaceStep();
            static u8* s_Director = nullptr;
            static s32 s_Count = -1;
            static u64 s_Buttons[8] = {};
            static u32 s_Style[8] = {};
            static u32 s_Frame = 0;

            s32 count = At<s32>(director, game::DirectorKartCount);
            /* "Next Race" keeps the director's address and its kart count: its init tells (players 5-8's karts are taken over once per race) */
            bool newRace = director != s_Director || count != s_Count || s_NewDirector;
            s_NewDirector = false;
            share::AutoDriveAll(director, newRace);
            if (newRace) {
                s_Director = director;
                s_Count = count;
                drive::OnRaceStart(director);
                {
                    /* randpicks58: the next race's picks are rolled now (the setters run while it loads). */
                    u64 t;
                    asm volatile("mrs %0, cntpct_el0" : "=r"(t));
                    picks::Reroll(t);
                }
                if (count > 4)
                    config::BisectNote("race started (got past the loading screen)");
            }
            if (newRace && config::Get().probe) {
                LOG("race: KartDirector %p, %d karts (menu asked for %d players)", director, count, config::g_RequestedPlayers);
                auto isHumanOrRemote = reinterpret_cast<bool (*)(u8*)>(Base() + game::KartIsHumanOrRemote.offset);
                u8** karts = At<u8**>(director, game::DirectorKarts);
                for (s32 i = 0; i < count && i < 16; i++) {
                    u8* k = karts[i];
                    u8* info = k ? At<u8*>(k, game::KartInfo) : nullptr;
                    auto playerOfKart = reinterpret_cast<s32 (*)(u32)>(Base() + game::KartToPlayer);
                    s32 p = playerOfKart(i);
                    u8* pmgr = reinterpret_cast<u8* (*)()>(Base() + game::GetPlayerMgr)();
                    s32 racerId = -1;
                    if (pmgr && p >= 0 && p < At<s32>(pmgr, game::PlayerMgrPlayers))
                        racerId = At<s32>(At<u8**>(pmgr, game::PlayerMgrPlayers + 8)[p], game::PlayerRacerId);
                    LOG("  kart[%d] %p vtable=main+%lx info=%p isCpu=%d humanOrRemote=%d player=%d racer=%d", i, k,
                        k ? Off(At<void*>(k, 0)) : 0, info, info ? info[game::KartInfoIsCpu] : -1,
                        k ? isHumanOrRemote(k) : -1, p, racerId);
                }
                for (u32 id = 0; id < 8; id++) {
                    NpadStateRaw st;
                    bool on = ReadNpad(id, s_Style[id], st);
                    s_Buttons[id] = st.buttons;
                    LOG("  controller No%u: style=%x %s", id + 1, s_Style[id], on ? "connected" : "-");
                }
            }

            views::PerRaceFrame(newRace);
            hwtest::RaceFrame(director);

            /* Only after a menu choice: the title-screen demo race has no human input. */
            if (config::Get().inputtrace && count > 0 && config::g_RequestedPlayers > 0)
                TraceInput(director);

            /* Controllers No5-No8: log every change of buttons or style (stick moves are not logged). */
            ++s_Frame;
            if (config::Get().probe && s_Frame % 2 == 0) {
                for (u32 id = 4; id < 8; id++) {
                    u32 style;
                    NpadStateRaw st;
                    bool on = ReadNpad(id, style, st);
                    if (style != s_Style[id] || st.buttons != s_Buttons[id]) {
                        LOG("  No%u: style=%x conn=%d buttons=%lx stickL=(%d,%d)", id + 1, style, on, st.buttons, st.lx, st.ly);
                        s_Style[id] = style;
                        s_Buttons[id] = st.buttons;
                    }
                }
            }
            Orig(director);
        }
    };

    /* ---- controller screen decision ---- */

    HOOK_DEFINE_TRAMPOLINE(PlayerHasUsableController) {
        static bool Callback(u8* slotObj, bool singleMode) {
            bool ok = Orig(slotObj, singleMode);
            static s8 s_Last[4] = { -1, -1, -1, -1 };
            s32 player = At<s32>(slotObj, 8);
            if (Off(__builtin_return_address(0)) == game::ControllerScreenCheckReturn && player >= 0 && player < 4 &&
                s_Last[player] != static_cast<s8>(ok)) {
                s_Last[player] = static_cast<s8>(ok);
                u32 style;
                npad::StateRaw st;
                s32 slot = At<s32>(slotObj, 8);
                bool conn = slot >= 0 && slot < 8 && npad::Read(slot, style, st);
                LOG("controller screen check: player %d usable=%d (single=%d; No%d style=%x %s)", slot + 1, ok,
                    singleMode, slot + 1, conn ? style : 0, conn ? "connected" : "not connected");
            }
            /* The check stops at player 4: without a controller for one of players 5-8 the controller screen only came with Plus. */
            const auto& cfg = config::Get();
            if (ok && player == 3 && Off(__builtin_return_address(0)) == game::ControllerScreenCheckReturn && cfg.applet8 && !cfg.skipapplet && !cfg.vpad58 && !cfg.vmirror58 &&
                !hwtest::Active())
                for (u32 id = 4; id < static_cast<u32>(config::g_RequestedPlayers) && id < 8; id++) {
                    u32 style;
                    npad::StateRaw st;
                    if (!npad::Read(id, style, st)) {
                        LOG("controller screen check: player %u has no controller: the screen is shown", id + 1);
                        return false;
                    }
                }
            return ok;
        }
    };

    /* ---- players 5-8: route their karts to mod-owned controllers ---- */

    HOOK_DEFINE_TRAMPOLINE(RaceOverHook) {
        static bool Callback(u8* seq) { return share::RaceOver(Orig(seq)); }
    };

    HOOK_DEFINE_TRAMPOLINE(RowHighlight) {
        static u32 Callback(s32 racer) {
            bool map = reinterpret_cast<uintptr_t>(__builtin_return_address(0)) == exl::util::modules::GetTargetStart() + game::MapIconColourReturn;
            return hud::RowHighlight(racer, Orig(racer), map);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(IconHolderInitHook) {
        static void Callback(u8* holder, u32 pictures, u32 list, void* name, u32 bytes, s32 other) {
            if (reinterpret_cast<uintptr_t>(__builtin_return_address(0)) == exl::util::modules::GetTargetStart() + game::IconHolderCaller)
                selscreen::IconHeapSize(bytes, list);
            Orig(holder, pictures, list, name, bytes, other);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(IconCommitHook) {
        static void Callback(u8* holder) {
            selscreen::BeforeIconCommit(holder);
            Orig(holder);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PauseSwitchUpdateHook) {
        static void Callback(u8* sw, bool flag) { pause::SwitchUpdate(sw, flag, [](u8* s, bool f) { Orig(s, f); }); }
    };

    HOOK_DEFINE_TRAMPOLINE(PauseSwitchPressHook) {
        static void Callback(u8* sw, u8* event) {
            bool takes = pause::SwitchTakesPress(sw);
            if (config::Get().selprobe)
                LOG("switch press: switch %d of slot %d, trigger +%lx, kind %d, for slot %d, inB=%d takes=%d from main+%lx", At<s32>(sw, 0xCC), At<s32>(sw, 0xC8),
                    At<uintptr_t>(event, 0x10) - reinterpret_cast<uintptr_t>(sw), At<s32>(event, 0x28), At<s32>(event, 0x2C), (int)selscreen::InB(), (int)takes,
                    Off(__builtin_return_address(0)));
            if (takes)
                Orig(sw, event);
        }
    };

    /* pause58: a panel for each of the 8 players (pause.cpp) */
    HOOK_DEFINE_TRAMPOLINE(PauseCreateHook) {
        static void Callback(u8* page) { pause::PageCreate(page, [](u8* p) { Orig(p); }); }
    };
    HOOK_DEFINE_TRAMPOLINE(PauseSetupHook) {
        static void Callback(u8* page) { pause::PageSetup(page, [](u8* p) { Orig(p); }); }
    };
    /* layers58: players 5-8's views get effect groups too (effects.hpp) */
    HOOK_DEFINE_TRAMPOLINE(EffectKartGroupsHook) {
        static void Callback(u8* mgr) {
            Orig(mgr);
            effects::AfterKartGroups(mgr);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(EffectUserViewHook) {
        static void Callback(u8* part, u8* user) {
            Orig(part, user);
            effects::AfterUserView(part, user);
        }
    };
    HOOK_DEFINE_INLINE(EffectSetViewsHook) {
        static void Callback(exl::hook::InlineCtx* ctx) { ctx->W[22] = effects::SetViews(ctx->W[22]); }
    };
    HOOK_DEFINE_INLINE(EffectViewMaskHook) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            ctx->W[8] = effects::ViewMask(reinterpret_cast<const u8*>(ctx->X[22]), reinterpret_cast<u8*>(ctx->X[0]), ctx->W[8]);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(ObjectShownInHook) {
        static bool Callback(u8* object, s32 view) { return effects::SharedShown(object, view, Shown); }
        static bool Shown(u8* object, s32 view) { return Orig(object, view); }
    };
    HOOK_DEFINE_TRAMPOLINE(RoadArrowCalcHook) {
        static void Callback(u8* object) {
            effects::CourseObject(object, game::RoadArrowEmitters, ObjectShownInHook::Shown);
            Orig(object);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(RoadArrowAnimCalcHook) {
        static void Callback(u8* object) {
            effects::CourseObject(object, game::RoadArrowAnimEmitters, ObjectShownInHook::Shown);
            Orig(object);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(ItemBoxLightCalcHook) {
        static void Callback(u8* object) {
            if (*reinterpret_cast<s32*>(object + game::ObjectLapCount) != 0)   /* the others have one emitter for all views */
                effects::CourseObject(object, game::ItemBoxEmitters, ObjectShownInHook::Shown);
            Orig(object);
        }
    };
    HOOK_DEFINE_INLINE(RoadArrowNearHook) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            ctx->W[0] = effects::NearKart(reinterpret_cast<u8*>(ctx->X[19]), static_cast<s32>(ctx->X[20]), static_cast<s32>(ctx->W[0]));
        }
    };
    HOOK_DEFINE_INLINE(RainbowArrowAreaHook) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            ctx->W[0] = effects::RainbowArrow(reinterpret_cast<u8*>(ctx->X[19]), static_cast<s32>(ctx->W[20]), reinterpret_cast<u8*>(ctx->X[21]),
                                              reinterpret_cast<bool (*)(u8*, const f32*)>(ctx->X[23]), ctx->W[0] & 1);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(EffectScreenGroupsHook) {
        static void Callback(u8* mgr) {
            Orig(mgr);
            effects::AfterScreenGroups(mgr);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(EffectLayer2DDrawHook) {
        static void Callback(u8* layer, u8* ctx, u32 pass) {
            {
                effects::InkShape shape(ctx);
                Orig(layer, ctx, pass);
            }
            effects::AfterLayer2D(layer, ctx, pass, [](u8* l, u8* c, u32 p) { Orig(l, c, p); });
        }
    };
    HOOK_DEFINE_TRAMPOLINE(KartScreenFxCalcHook) {
        static void Callback(u8* fx) {
            s32& kart = *reinterpret_cast<s32*>(fx + 0x3A4);
            s32 own = kart;
            kart = effects::ViewKart(fx, own);
            Orig(fx);
            kart = own;
        }
    };
    HOOK_DEFINE_INLINE(DriverMiiEntryHook) {
        static void Callback(exl::hook::InlineCtx* ctx) { ctx->X[8] = reinterpret_cast<u64>(racers::DriverMii(static_cast<s32>(ctx->W[22]), reinterpret_cast<u8*>(ctx->X[8]))); }
    };

    u64 s_ItemBoxView = 0;
    HOOK_DEFINE_INLINE(ItemBoxSideHook) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            s_ItemBoxView = ctx->X[25];
            s32 right = hud::ItemBoxOnRight(*reinterpret_cast<s32*>(ctx->X[19] + 0xC0));
            if (right >= 0)
                ctx->X[25] = (ctx->X[25] & ~u64(1)) | static_cast<u64>(right);
        }
    };
    HOOK_DEFINE_INLINE(ItemBoxBooHook) {
        static void Callback(exl::hook::InlineCtx* ctx) { ctx->X[25] = s_ItemBoxView; }
    };
    HOOK_DEFINE_INLINE(BlooperInkCheckHook) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            if (!effects::HasExtraView(ctx->W[20]))
                return;
            ctx->W[0] = ctx->W[20];
            LOG("effects: a Blooper inks player %d", ctx->W[20] + 1);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(BlooperCreateHook) {
        static void Callback(u8* item) { Orig(item); blooper::AfterCreate(item); }
    };
    HOOK_DEFINE_TRAMPOLINE(BlooperAttackStartHook) {
        static void Callback(u8* item) { Orig(item); blooper::AfterAttackStart(item); }
    };
    HOOK_DEFINE_TRAMPOLINE(BlooperCalcHook) {
        static void Callback(u8* item) { Orig(item); blooper::AfterCalc(item); }
    };
    HOOK_DEFINE_TRAMPOLINE(LakituCreateHook) {
        static void Callback(u8* director) {
            Orig(director);
            lakitu::AfterCreate(director);
        }
    };
    /* KartScreenFxCalc reads what the course has at its kart (87419C, by kart index): the kart's own, not the borrowed index. */
    HOOK_DEFINE_INLINE(KartScreenFxAreaHook) {
        static void Callback(exl::hook::InlineCtx* ctx) { ctx->W[1] = effects::OwnKart(reinterpret_cast<const u8*>(ctx->X[19]), ctx->W[1]); }
    };
    HOOK_DEFINE_TRAMPOLINE(LakituSetViewHook) {
        static void Callback(u8* obj, u32 view) {
            u32 v;
            bool extra = lakitu::ViewToSet(view, v);
            Orig(obj, v);
            if (extra)
                lakitu::AfterSetView(obj, view);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(PauseSwitchNewHook) {
        static void* Callback(u8* sw, void* params) {
            pause::BeforeSwitchNew();
            return Orig(sw, params);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(ButtonIconHook) {
        static void Callback(u8* icon) { pause::ButtonIconUpdate(icon, [](u8* i) { Orig(i); }); }
    };
    HOOK_DEFINE_TRAMPOLINE(HudPanesHook) {
        static void Callback(u8* page, u32 show) { Orig(page, show); hud::AfterShowHud((show & 1) != 0); }
    };

    HOOK_DEFINE_TRAMPOLINE(RowSet) {
        static void Callback(u8* row, s32* chara, s32 racer, u8 flag, u64 e) { Orig(row, chara, racer, flag, e); hud::AfterRowSet(row, racer); }
    };

    HOOK_DEFINE_TRAMPOLINE(HumanFill) {
        static void Callback(u8* src, u8* input) {
            if (drive::FillInput(At<u8*>(src, game::HumanSourceUnit), input))
                return;
            Orig(src, input);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(UnitAssistSetupHook) {
        struct Result {   /* 4 bytes through x8, as the game returns it */
            u32 smart;
            Result(const Result& o) : smart(o.smart) {}
            ~Result() {}
        };
        static Result Callback(u8* unit, bool local) {
            Result r = Orig(unit, local);
            drive::AfterAssistSetup(unit);
            return r;
        }
    };

    /* ---- views (8-screen milestone experiments) ---- */

    HOOK_DEFINE_TRAMPOLINE(ViewFill) {
        static void Callback(u8* cfg) {
            Orig(cfg);
            views::AfterViewFill(cfg);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(ApplyLayout) {
        static void Callback(u8* re, u64 flag) {
            views::BeforeApplyLayout(re);
            share::BeforeApplyLayout(re);
            Orig(re, flag);
        }
    };

    /* Once per race logic frame (run 8: 60/s, like KartCalcAI). */
    HOOK_DEFINE_TRAMPOLINE(RenderSyncCameras) {
        static void Callback(u8* re) {
            /* sel58 probe: how the select screens use the render engine (podium models: which slots / layers / rects). */
            if (config::Get().selprobe && sel::SelectUp()) {
                static u32 s_N = 0;
                if ((s_N++ % 180) == 0 && s_N < 180 * 8) {
                    auto rect = [&](s32 i) { return reinterpret_cast<f32*>(re + game::ReRects + i * 0x10); };
                    LOG("menu3d: re %p layout %d, slots:", re, *reinterpret_cast<s32*>(re + game::ReLayout));
                    for (s32 v = 0; v < 4; v++) {
                        u8* sl = re + game::ReSlots + v * game::ReSlotSize;
                        s32 r = *reinterpret_cast<s32*>(sl + 0x14);
                        f32* q = (r >= 0 && r < 13) ? rect(r) : rect(0);
                        LOG("  slot %d: entry %d l3 %d l2 %d rect %d (%d,%d)-(%d,%d)", v, *reinterpret_cast<s32*>(sl), *reinterpret_cast<s32*>(sl + 4),
                            *reinterpret_cast<s32*>(sl + 8), r, (s32)q[0], (s32)q[1], (s32)q[2], (s32)q[3]);
                    }
                    s32 n3 = *reinterpret_cast<s32*>(re + game::ReLayers3D);
                    u8** l3 = *reinterpret_cast<u8***>(re + game::ReLayers3D + 8);
                    for (s32 i = 0; i < n3 && i < 8 && l3 != nullptr; i++) {
                        u8* l = l3[i];
                        if (l == nullptr) continue;
                        f32* lr = reinterpret_cast<f32*>(l + game::LayerRect);
                        LOG("  3D layer %d %p: flags %04x rect (%d,%d)-(%d,%d)", i, l, *reinterpret_cast<u16*>(l + game::LayerFlags),
                            (s32)lr[0], (s32)lr[1], (s32)lr[2], (s32)lr[3]);
                    }
                }
            }
            { pace::Part t(1); selscreen::PerFrame(re); }
            views::BeforeSyncCameras(re);
            { pace::Part t(2); share::BeforeSyncCameras(re); }
            ftrace::Record(ftrace::SyncCams, share::LastRectHalf());
            ftrace::OnSync();
            Orig(re);
        }
    };

    /*
     * spread58: the extra layers' ids (14-17) come after the HUD's 2D layers (6-10), so their command lists would paint over the HUD of the
     * bottom row. Their keys move behind the last of the game's split-screen views ("3D Sub3", id 5; a layer uses about 12 of its 0x102 keys):
     * all eight views can then be recorded by any core, in any order, as the game does with its own four.
     */
    HOOK_DEFINE_TRAMPOLINE(RecordBeginHook) {
        static u32 Callback(void* pool, void* ctx, void* name, s32 key) {
            constexpr s32 Keys = 0x102, First = 0xFFFF;
            s32 id = key >= First ? (key - First) / Keys : 0;
            if (id >= 14 && id < 18 && share::ExtraLayersReady()) {
                s32 step = (key - First) % Keys;
                key = First + 5 * Keys + (id - 14 + 1) * 0x30 + (step < 0x2F ? step : 0x2F);
            }
            return Orig(pool, ctx, name, key);
        }
    };

    /* Once per shown frame (60/s like the race logic; run 11: views redraw every shown frame). */
    HOOK_DEFINE_TRAMPOLINE(Layer3DPassHook) {
        static void Callback(u8* layer, u32* info) {
            u32 pass = info != nullptr ? *info : 99;
            s8 view = layer != nullptr ? static_cast<s8>(layer[0x1088]) : -9;
            /*
             * The extra layers' 3D draw passes run right after the game's 3D layer (view 0) on its worker and command buffer: each
             * job-list worker records into its own command buffer and the HUD's 2D layers follow the game's 3D layer on its worker,
             * so extra layers drawn on another worker painted over the bottom row's HUD. Their own jobs only note the render target
             * (pass 0) and that they are shown. Pass 1 (CPU view calc) keeps its own job.
             */
            static u32 s_XLive[4] = {}, s_Tick = 0;
            static u64 s_XTarget[4] = {};
            bool extra = view >= 4 && view < 8 && share::IsExtraLayer(layer);
            pace::Pass prof(view, pass);
            if (extra && pass != 1 && !config::Get().spread58) {
                if (pass == 0)
                    s_XTarget[view - 4] = info != nullptr ? At<u64>(reinterpret_cast<u8*>(info), 0x10) : 0;
                s_XLive[view - 4] = s_Tick;
            } else {
                Orig(layer, info);
                if (!config::Get().spread58 && view == 0 && pass != 1 && info != nullptr && !share::IsExtraLayer(layer)) {
                    if (pass == 0)
                        s_Tick++;
                    /*
                     * After the game layer's last pass (10), each extra view runs all its passes as one block: views take transient GPU memory
                     * in their early passes and give it back in pass 9, and the pool waits when full (with every view's early passes run
                     * first, pass 7 of view 4 waited forever).
                     */
                    if (pass == 10)
                        for (s32 k = 0; k < 4; k++) {
                            u8* xl = share::ExtraLayer(k);
                            if (xl == nullptr || s_Tick - s_XLive[k] > 2)
                                continue;
                            alignas(16) u8 copy[0x80];
                            __builtin_memcpy(copy, info, sizeof(copy));
                            for (u32 q = 0; q <= 10; q++) {
                                if (q == 1)
                                    continue;
                                *reinterpret_cast<u32*>(copy) = q;
                                At<u64>(copy, 0x10) = q == 0 && s_XTarget[k] != 0 ? s_XTarget[k] : At<u64>(reinterpret_cast<u8*>(info), 0x10);
                                Orig(xl, reinterpret_cast<u32*>(copy));
                            }
                        }
                }
            }
        }
    };

    HOOK_DEFINE_TRAMPOLINE(InvokeDrawTV) {
        static u64 Callback(u8* task, u8* ctx) {
            share::OnDrawTV();
            ftrace::Record(ftrace::DrawBegin, share::LastCameraHalf() | share::LastRectHalf() << 1);
            u64 r = Orig(task, ctx);
            ftrace::Record(ftrace::DrawEnd, r != 0 ? 1 : 0);
            return r;
        }
    };

    /* frametrace: the frame steps around invokeDrawTV (see game.hpp). */
    HOOK_DEFINE_TRAMPOLINE(CalcFrame) {
        static void Callback(u8* task) {
            ftrace::OnCalcFrame(true);
            pace::BeforePicture(task);
            Orig(task);
            pace::AfterPicture(task);
            ftrace::OnCalcFrame(false);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(FrameCalc) {
        static void Callback(u8* sys, u32 flag) {
            Orig(sys, flag);
            ftrace::OnFrameCalc(sys);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(CalcCommand) {
        static void Callback(u8* sys, u32 a, u32 b) {
            ftrace::OnCalcCommand();
            Orig(sys, a, b);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(DrawGate) {
        static u64 Callback(u8* sys, u8* ctx, u32 index) {
            u64 r = Orig(sys, ctx, index);
            ftrace::OnDrawGate((r & 1) != 0);
            return r;
        }
    };

    /* hud58: the race HUD pages (see hud.hpp). */
    HOOK_DEFINE_TRAMPOLINE(RaceViewList) {
        static u8* Callback(u8* racePage, u64 a, u32* b) {
            u8* r = Orig(racePage, a, b);
            hud::AfterViewList(racePage);
            return r;
        }
    };

    HOOK_DEFINE_TRAMPOLINE(RaceUiSetup) {
        static void Callback(u8* scene) {
            Orig(scene);
            hud::AfterUiSetup(scene);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(RaceViewCreate) {
        static void Callback(u8* page) {
            s32 v = hud::BeforeCreate(page);
            Orig(page);
            hud::AfterCreate(page, v);
        }
    };

    /* hudcol58: the colour index the RaceView builder (547F78) takes for a page's player; an extra page for player 5 / 6 takes a team colour. */
    HOOK_DEFINE_TRAMPOLINE(HudColourIndex) {
        static s32 Callback(u32 player) {
            s32 c = Orig(player);
            s32 o = hud::ColourOverride();
            return (o > 0 && c >= 1 && c <= 4) ? o : c;   /* c > 4: a team race already uses the team frames */
        }
    };

    HOOK_DEFINE_TRAMPOLINE(FrontCreateHook) {
        static void Callback(u8* page) { hud::FrontCreate(page, [](u8* p) { Orig(p); }); }
    };

    HOOK_DEFINE_TRAMPOLINE(FrontBuildHook) {
        static void Callback(u8* page, u8* part, u8* obj) { Orig(page, part, obj); hud::FrontBuilt(part, obj); }
    };

    HOOK_DEFINE_TRAMPOLINE(ViewObjUpdateHook) {
        static void Callback(u8* obj) { Orig(obj); hud::AfterViewObjUpdate(obj, [](u8* o) { Orig(o); }); }
    };

    HOOK_DEFINE_TRAMPOLINE(ViewObjHudOutHook) {
        static void Callback(u8* obj) { Orig(obj); hud::WithExtras(obj, [](u8* o) { Orig(o); }); }
    };

    HOOK_DEFINE_TRAMPOLINE(RacePageStateHook) {
        static void Callback(u8* page) { hud::RacePageCalc(page, [](u8* p) { Orig(p); }); }
    };

    HOOK_DEFINE_TRAMPOLINE(RoundupShowHook) {
        static void Callback(u8* page) { Orig(page); hud::AfterRoundup(page, true); }
    };

    HOOK_DEFINE_TRAMPOLINE(RoundupHideHook) {
        static void Callback(u8* page) { Orig(page); hud::AfterRoundup(page, false); }
    };

    HOOK_DEFINE_TRAMPOLINE(BtScoreMessageHook) {
        static void Callback(u8* part, s32* event, u8 left) { Orig(part, event, hud::BtMessageSide(part, left)); }
    };

    HOOK_DEFINE_TRAMPOLINE(MapParamsHook) {
        static void Callback(u8* page) { Orig(page); hud::AfterMapParams(page); }
    };

    HOOK_DEFINE_TRAMPOLINE(MapIconResetHook) {
        static void Callback(u8* icon) {
            Orig(icon);
            hud::AfterMapIconReset(icon);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(ViewSlot) {
        static u32 Callback(u32 view) {
            s32 o = hud::SlotOverride();
            return o >= 0 ? static_cast<u32>(o) : Orig(view);
        }
    };

    /* selprobe: the UI page id -> name table is the game's own comma separated list (main+EE5434). */
    const char* UiPageName(s32 id, char (&out)[40]) {
        const char* p = reinterpret_cast<const char*>(Base() + 0xEE5434);
        for (s32 i = 0; i < 160 && *p != '\0'; i++) {
            const char* q = p;
            while (*q != '\0' && *q != ',')
                q++;
            if (i == id) {
                size_t n = static_cast<size_t>(q - p);
                n = n < sizeof(out) - 1 ? n : sizeof(out) - 1;
                std::memcpy(out, p, n);
                out[n] = '\0';
                return out;
            }
            if (*q == '\0')
                break;
            p = q + 1;
            while (*p == ' ')
                p++;
        }
        std::snprintf(out, sizeof(out), "?");
        return out;
    }

    HOOK_DEFINE_TRAMPOLINE(UiOpenPageHook) {
        static void Callback(u8* scene, s32* id, s32 layer) {
            if (config::Get().selprobe && id != nullptr) {
                char nm[40];
                LOG("ui: open page %d (%s) layer %d from main+%lx", *id, UiPageName(*id, nm), layer,
                    reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - Base());
            }
            Orig(scene, id, layer);
            if (id != nullptr)
                selscreen::AfterOpen(scene, *id, layer);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(UiCreatePageProbe) {
        static u8* Callback(u8* mgr, u8* scene, u32 id, s32 layer, u32 flag, u8* parent) {
            LOG("ui: createPage %u layer %d flag %u parent %p from main+%lx", id, layer, flag, parent, Off(__builtin_return_address(0)));
            u8* p = Orig(mgr, scene, id, layer, flag, parent);
            LOG("ui: createPage %u -> %p", id, p);
            return p;
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PanelsCreateHook) {
        static void Callback(u8* page) {
            selscreen::BeforePanelsCreate(page);
            Orig(page);
        }
    };

    /* The select flow's per-frame logic (4B99C8): which object runs it, with what state (selprobe). */
    HOOK_DEFINE_TRAMPOLINE(SelCalcProbe) {
        static void Callback(u8* self) {
            static u8* seen[8] = {};
            static u32 n = 0;
            bool fresh = true;
            for (u32 i = 0; i < n; i++)
                if (seen[i] == self) fresh = false;
            if (config::Get().selprobe && fresh && n < 8) {
                seen[n++] = self;
                LOG("selcalc: object %p vtable main+%lx pageId %d kind %d state(+120) %d count(+8c0) %d panels(+728) %p grid(+1b0) %p", self,
                    *reinterpret_cast<uintptr_t*>(self) - Base(), *reinterpret_cast<s32*>(self + game::PageId),
                    *reinterpret_cast<s32*>(self + game::PageKind), *reinterpret_cast<s32*>(self + 0x120),
                    *reinterpret_cast<s32*>(self + 0x8C0), *reinterpret_cast<u8**>(self + 0x728), *reinterpret_cast<u8**>(self + 0x1B0));
            }
            if (config::Get().selprobe) {   /* state changes of each object that runs this */
                static u8* objs[6] = {};
                static s32 last[6] = {};
                s32 st = *reinterpret_cast<s32*>(self + 0x120);
                for (u32 i = 0; i < 6; i++) {
                    if (objs[i] == nullptr) { objs[i] = self; last[i] = -99; }
                    if (objs[i] == self) {
                        if (last[i] != st) {
                            LOG("selcalc: %p (page %d) state %d -> %d", self, *reinterpret_cast<s32*>(self + game::PageId), last[i], st);
                            last[i] = st;
                        }
                        break;
                    }
                }
            }
            if (selscreen::IsB(self)) {
                selscreen::EnterB();
                static u32 nb = 0;
                bool dbg = config::Get().selprobe && *reinterpret_cast<s32*>(self + 0x120) == 4 && nb < 6;
                if (dbg) {
                    nb++;
                    LOG("Bcalc before: st %d 8c0 %d 8c4 %d 8c5 %d slot0 %d slot1 %d", *reinterpret_cast<s32*>(self + 0x120), *reinterpret_cast<s32*>(self + 0x8C0),
                        self[0x8C4], self[0x8C5], *reinterpret_cast<s32*>(self + 0x904), *reinterpret_cast<s32*>(self + 0x90C));
                }
                Orig(self);
                if (dbg)
                    LOG("Bcalc after:  st %d slot0 %d slot1 %d", *reinterpret_cast<s32*>(self + 0x120), *reinterpret_cast<s32*>(self + 0x904), *reinterpret_cast<s32*>(self + 0x90C));
                selscreen::ExitB();
                return;
            }
            Orig(self);
        }
    };

    /* dual8: after the scene updated its active pages, tick instance B's pages. */
    bool s_Podium8 = false;  /* the menu's kart director holds 8 karts (podium58) */

    /* lansolo: the state of the network lobby whenever it changes (2 players against 4) */
    void LanProbe() {
        if (s_LanSettings == nullptr || *reinterpret_cast<s32*>(s_LanSettings + game::SettingsSplitMode) != game::ModeWireless2P)
            return;
        u8* scene = reinterpret_cast<u8* (*)()>(Base() + 0x7E73D8)();
        u8* net = scene ? *reinterpret_cast<u8**>(scene + 0x1C8) : nullptr;
        if (net == nullptr)
            return;
        s32 v[10] = {};
        s32 id = 0x4F;   /* the lobby page: its state */
        u8* page = reinterpret_cast<u8* (*)(s32*)>(Base() + game::PageById.offset)(&id);
        if (page) { v[0] = *reinterpret_cast<s32*>(page + 0x120); v[1] = *reinterpret_cast<s32*>(page + 0x124); }
        u8* flow = reinterpret_cast<u8* (*)()>(Base() + 0x4222C8)();
        if (flow) { v[2] = *reinterpret_cast<s32*>(flow + 0x1D8); v[3] = *reinterpret_cast<u16*>(flow + 0x1DC); }
        v[4] = *reinterpret_cast<s32*>(net + 0x348); v[5] = *reinterpret_cast<s32*>(net + 0x388);
        v[6] = *reinterpret_cast<s32*>(net + 0x38C); v[7] = *reinterpret_cast<s32*>(net + 0x3A0);
        v[8] = *reinterpret_cast<s32*>(net + 0x2E8); v[9] = *reinterpret_cast<u16*>(net + 0x588);
        static s32 s_Old[10];
        if (__builtin_memcmp(s_Old, v, sizeof(v)) == 0)
            return;
        __builtin_memcpy(s_Old, v, sizeof(v));
        LOG("lanprobe: page %x/%x flow %x flags %x | role %d session %d +38c %x +3a0 %x err %x spect %x", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9]);
    }

    HOOK_DEFINE_TRAMPOLINE(SceneUpdateHook) {
        static void Callback(u8* scene) {
            if (config::Get().lansolo)
                LanProbe();
            if (config::Get().dual8)
                selscreen::BeforeSceneUpdate();
            Orig(scene);
            config::BootGuardTick();
            static u32 s_Frames = 0;
            if (++s_Frames == 300)   /* what goes wrong while the game starts is on the card line by line */
                sdlog::GoAsync();
            sdlog::Watch();
            hwtest::Tick();
            if (config::Get().rumble58)
                drive::RumbleWatchdog();
            pace::LatePause(pause::CurrentRacePage());
            if (config::Get().pause58)
                pause::Tick();
            if (config::Get().hud58)
                hud::RowsTick();
            if (config::Get().dual8)
                selscreen::UpdateB(scene);
        }
    };

    /* dual8: the slot-ready check reads shared per-slot records that A's join already advanced; in B's context it holds. */
    HOOK_DEFINE_TRAMPOLINE(SlotReadyHook) {
        static bool Callback(u32 slot) {
            static u32 n = 0;
            bool inb = selscreen::InB();
            if (n < 12) { n++; LOG("slotReady(%u) inB=%d orig=%d", slot, inb, (int)Orig(slot)); }
            if (inb)
                return true;
            return Orig(slot);
        }
    };

    /* probe: every call of the grid's cursor function (grid, slot, cell, args), who called it, what it returned. */
    HOOK_DEFINE_TRAMPOLINE(GridCursorProbe) {
        static bool Callback(u8* grid, u32 slot, u32 cell, u32 a4, u32 a5, u32 a6) {
            u32 st0 = *reinterpret_cast<u32*>(grid + 0x28 + (slot & 3) * 0x20);
            bool r = Orig(grid, slot, cell, a4, a5, a6);
            static u32 n = 0;
            if (n < 60) {
                n++;
                LOG("gridCursor #%u grid %p slot %u cell %u args %u %u %u state %u->%u ret %d from main+%lx inB=%d", n, grid, slot, cell, a4, a5, a6, st0,
                    *reinterpret_cast<u32*>(grid + 0x28 + (slot & 3) * 0x20), (int)r, Off(__builtin_return_address(0)), (int)selscreen::InB());
            }
            return r;
        }
    };

    /* probe: who decides on a grid (A on a character), with the call chain */
    HOOK_DEFINE_TRAMPOLINE(GridDecideProbe) {
        static void Callback(u8* grid, u32 slot) {
            uintptr_t chain[6] = {};
            uintptr_t* fp = static_cast<uintptr_t*>(__builtin_frame_address(0));
            for (s32 d = 0; d < 6 && fp != nullptr && reinterpret_cast<uintptr_t>(fp) > 0x1000; d++) {
                chain[d] = fp[1] - Base();
                fp = reinterpret_cast<uintptr_t*>(fp[0]);
            }
            LOG("gridDecide grid %p slot %u owner %p state %u chain %lx %lx %lx %lx %lx", grid, slot, *reinterpret_cast<u8**>(grid + 8), *reinterpret_cast<u32*>(grid + 0x28 + (slot & 3) * 0x20),
                chain[0], chain[1], chain[2], chain[3], chain[4]);
            Orig(grid, slot);
        }
    };

    /* probe: per-slot UI trigger checks while instance B is switched in */
    HOOK_DEFINE_TRAMPOLINE(TriggerSlotProbe) {
        static void Callback(u8* trig, u32 slot) {
            if (selscreen::InB()) {
                u8* ls = reinterpret_cast<u8* (*)(u32)>(Base() + game::LocalSlotGet.offset)(slot);
                u32 in = ls ? *reinterpret_cast<u32*>(ls + 0x10) : 0;
                static u32 n = 0;
                static u32 np = 0;
                if (in != 0 && selscreen::Phase() == 1 && np < 40) {
                    np++;
                    u8* part = *reinterpret_cast<u8**>(trig + 0x18);
                    u8* pg = *reinterpret_cast<u8**>(trig + 0x10);
                    LOG("BPtrig %p slot %u in %x masks %x %x %x page %p (id %d) part %p vt+%lx", trig, slot, in, *reinterpret_cast<u32*>(trig + 0x20), *reinterpret_cast<u32*>(trig + 0x24),
                        *reinterpret_cast<u32*>(trig + 0x28), pg, pg ? *reinterpret_cast<s32*>(pg + game::PageId) : -1, part, part ? *reinterpret_cast<uintptr_t*>(part) - Base() : 0);
                }
                if (in != 0 && n < 80) {
                    n++;
                    u8* part = *reinterpret_cast<u8**>(trig + 0x18);
                    u8* g = part ? *reinterpret_cast<u8**>(part + 0x60) : nullptr;
                    if (g && *reinterpret_cast<s32*>(g + 0x30 + (slot & 3) * 0x20) == *reinterpret_cast<s32*>(part + 0x68))
                        LOG("Btrig slot %u in %x part %p vt main+%lx h58 main+%lx +160 %d +90 %p idx %d grid %p slotstate %d cell %d", slot, in, part, *reinterpret_cast<uintptr_t*>(part) - Base(),
                            *reinterpret_cast<uintptr_t*>(*reinterpret_cast<uintptr_t*>(part) + 0x58) - Base(), *reinterpret_cast<s16*>(part + 0x160), *reinterpret_cast<u8**>(part + 0x90),
                            *reinterpret_cast<s32*>(part + 0x68), g,
                            *reinterpret_cast<s32*>(g + 0x28 + (slot & 3) * 0x20), *reinterpret_cast<s32*>(g + 0x30 + (slot & 3) * 0x20));
                    else
                        n--;
                }
            }
            Orig(trig, slot);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(CellDecideProbe) {
        static void Callback(u8* part, u8* ev) {
            if (selscreen::InB())
            {
                u8* g = *reinterpret_cast<u8**>(part + 0x90);
                LOG("Bdecide part %p ev slot %d in %x grid %p cell0 %p cell1 %p ev: %016lx %016lx %016lx %016lx %016lx %016lx %016lx", part, *reinterpret_cast<s32*>(ev + 0x2C),
                    *reinterpret_cast<u32*>(ev + 0x30), g, g ? (*reinterpret_cast<u8***>(g + 0x18))[0] : nullptr, g ? (*reinterpret_cast<u8***>(g + 0x18))[1] : nullptr,
                    *reinterpret_cast<u64*>(ev), *reinterpret_cast<u64*>(ev + 8), *reinterpret_cast<u64*>(ev + 0x10), *reinterpret_cast<u64*>(ev + 0x18), *reinterpret_cast<u64*>(ev + 0x20),
                    *reinterpret_cast<u64*>(ev + 0x28), *reinterpret_cast<u64*>(ev + 0x30));
            }
            Orig(part, ev);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(SceneCloseHook) {
        static void Callback(u8* scene, u64 flag) {
            hud::OnSceneClose(scene);
            gpupool::SetRace(false);
            if (config::Get().sel8)
                selscreen::OnSceneClose(scene);
            Orig(scene, flag);
        }
    };

    /* layers58: the render layer manager makes the gsys layers once at boot; four more 3D layers right after. */
    HOOK_DEFINE_TRAMPOLINE(RenderMakeLayers) {
        static void Callback(u8* re) {
            Orig(re);
            share::CreateExtraLayers(re);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(RenderBindScene) {
        static void Callback(u8* re, u8* scene) {
            Orig(re, scene);
            share::BindExtraLayers(scene);
        }
    };

    /*
     * layers58: Layer3D::updatePriority (68D474, vtable) sets the layer's draw order (+0x88): scene +0x55B0 + 100 (592 in a race) for the
     * game's 3D layer, but 5 when its scene view's render setup entry (scene +0x4230, 0x410 each) has +0x408 == 1, as views 4-7 do.
     * calcCommand (667358) sorts the layers' draw nodes into job lists by priority (> 10, 1..10, <= 0; higher first), so at 5 the
     * extra 3D layers drew after the HUD's 2D layers (10) and painted over the bottom row's HUD. They draw with the game's 3D layer.
     */
    HOOK_DEFINE_TRAMPOLINE(Layer3DPriority) {
        static void Callback(u8* layer) {
            Orig(layer);
            u8* scene = At<u8*>(layer, 0x1020);
            if (share::IsExtraLayer(layer) && scene != nullptr)
                At<s32>(layer, game::LayerPriority) = At<s32>(scene, 0x55B0) + 100;
        }
    };

    /* layers58: a model scene made for 4 views (one per split-screen player) gets 8, so the extra layers can bind to views 4-7. */
    HOOK_DEFINE_TRAMPOLINE(SceneInitHook) {
        static void Callback(u8* scene, s32* args, void* heap, void* a4) {
            s32 saved = args != nullptr ? *args : 0;
            if (args != nullptr && saved == 4)
                *args = 8;
            Orig(scene, args, heap, a4);
            if (args != nullptr) {
                LOG("layers58: model scene %p made with %d views (asked %d) from main+%lx", scene, *args, saved, Off(__builtin_return_address(0)));
                *args = saved;
            }
        }
    };

    HOOK_DEFINE_TRAMPOLINE(ModelViewAllocProbe) {
        static u64 Callback(u8* model, void* heap, void* a3) {
            uintptr_t vt = *reinterpret_cast<uintptr_t*>(model);
            auto views = reinterpret_cast<s32 (*)(u8*)>(*reinterpret_cast<uintptr_t*>(vt + 0x1F8));
            static u32 n = 0;
            if (config::Get().selprobe && n < 40) {
                n++;
                LOG("modelviews: model %p vt main+%lx vf1f8 main+%lx -> %d", model, vt - Base(), *reinterpret_cast<uintptr_t*>(vt + 0x1F8) - Base(), views(model));
            }
            return Orig(model, heap, a3);
        }
    };

    /* wide58: models made for the 4 split-screen views get 8 real view slots (views 4-7 are the extra layers'); logs what a model's two counts are (args +8 / +0xC -> g3d model +0xE0 / gsys +0x15A). */
    HOOK_DEFINE_TRAMPOLINE(ModelCreateProbe) {
        static u64 Callback(u8* model, u8* args, void* heap) {
            s32 a8 = args != nullptr ? *reinterpret_cast<s32*>(args + 8) : -9;
            s32 ac = args != nullptr ? *reinterpret_cast<s32*>(args + 0xC) : -9;
            /* args +8 is the view count (-> g3d model +0xE0, per-shape uniform blocks, per-view draw entries); +0xC is the GPU
             * buffering count (+0x15A, the +0x159 nibbles are per buffer): only the view count is widened */
            if (a8 == 4)
                *reinterpret_cast<s32*>(args + 8) = 8;
            u64 r = Orig(model, args, heap);
            if (a8 == 4)
                *reinterpret_cast<s32*>(args + 8) = a8;
            static u32 n = 0;
            if (n < 80) {
                n++;
                uintptr_t vt = *reinterpret_cast<uintptr_t*>(model);
                auto views = reinterpret_cast<s32 (*)(u8*)>(*reinterpret_cast<uintptr_t*>(vt + 0x1F8));
                LOG("wide58: model %p args8 %d argsC %d -> e0 %d 15a %d c0 %x 159 %x vf1f8 %d from main+%lx", model, a8, ac, model[0xE0], model[0x15A],
                    model[0xC0], model[0x159], views(model), Off(__builtin_return_address(0)));
            }
            return r;
        }
    };

    /* layers58: a model made for the 4 split-screen views (args +0xC, or the resource's default when -1) is made for 8: views 4-7 are the extra layers'. */
    HOOK_DEFINE_TRAMPOLINE(ModelCreateHook) {
        static u64 Callback(u8* model, u8* args, void* heap) {
            s32 saved = args != nullptr ? *reinterpret_cast<s32*>(args + 0xC) : 0;
            s32 eff = saved;
            if (args != nullptr && saved == -1) {
                u8* res = *reinterpret_cast<u8**>(args);
                u8* r60 = res != nullptr ? *reinterpret_cast<u8**>(res + 0x60) : nullptr;
                eff = r60 != nullptr ? r60[0x3E0] : -1;
            }
            if (args != nullptr && eff == 4)
                *reinterpret_cast<s32*>(args + 0xC) = 8;
            u64 r = Orig(model, args, heap);
            if (args != nullptr)
                *reinterpret_cast<s32*>(args + 0xC) = saved;
            return r;
        }
    };

    /* layers58: the per-view block of a model unit is sized (6DB638) and filled (6DB72C) from its view count (+0xE0 for this class): 4 -> 8 before both. */
    HOOK_DEFINE_TRAMPOLINE(ModelViewBlockHook) {
        static u64 Callback(u8* unit, void* heap) {
            uintptr_t vt = *reinterpret_cast<uintptr_t*>(unit);
            if (*reinterpret_cast<uintptr_t*>(vt + 0x1F8) - Base() == 0x6A02D4 && unit[0xE0] == 4)
                unit[0xE0] = 8;
            return Orig(unit, heap);
        }
    };

    /* layers58: shapes keep 4 per-view uniform blocks (index sub + stride * view); scene views 4-7 use views 0-3's (62D8CC map / 62D91C flush). */
    HOOK_DEFINE_TRAMPOLINE(ShapeViewMap) {
        static u64 Callback(u8* shape, s32 view, s32 sub) { return Orig(shape, view >= 4 && view < 8 ? view - 4 : view, sub); }
    };
    HOOK_DEFINE_TRAMPOLINE(ShapeViewFlush) {
        static void Callback(u8* shape, s32 view, s32 sub) { Orig(shape, view >= 4 && view < 8 ? view - 4 : view, sub); }
    };

    /* layers58: a draw context (6A09F4) keeps a copy of its scene view's index at +0x20, which the model draws use for their per-view
     * slots (4): views 4-7 draw with slots 0-3. */
    HOOK_DEFINE_INLINE(DrawCtxHook) {
        /* at 6A0A40 (strb w8, [x19, #0x20]): w8 = the view's index, about to be stored into the context */
        static void Callback(exl::hook::InlineCtx* ctx) {
            u32 v = ctx->W[8] & 0xFF;
            if (v >= 4 && v < 8)
                ctx->W[8] = v - 4;
        }
    };

    /* layers58: scene views 4-7 (the extra layers) draw with models' view slots 0-3, so models keep the game's 4 slots (game::ModelDrawLists). */
    HOOK_DEFINE_TRAMPOLINE(ModelDrawListsHook) {
        static void Callback(u8* model, u8* entries) {
            u16* moved[16];
            u32* masks[16];
            u32 saved[16];
            s32 n = 0, nm = 0;
            for (u8* e = entries; e != nullptr && nm < 16; e += 0x30) {
                u16* q = *reinterpret_cast<u16**>(e + 0x20);
                if (q == nullptr)
                    break;
                if (*q >= 4 && *q < 8 && n < 16) {
                    *q -= 4;
                    moved[n++] = q;
                }
                /* the entry's view mask (+8; bit v+1 = scene view v): partners v / v+4 write the same items (slot v), and an item
                 * keeps the mask of whichever view wrote it last; with both bits it draws in both views (else one loses the course) */
                u32* m = reinterpret_cast<u32*>(e + 8);
                masks[nm] = m;
                saved[nm++] = *m;
                *m |= ((*m >> 1) & 0xF) << 5 | ((*m >> 5) & 0xF) << 1;
            }
            /* kept remapped: the caller's culling reads the queue slots again after this returns (a restored 4-7 hung it) */
            Orig(model, entries);
            (void)moved;
            for (s32 i = 0; i < nm; i++)
                *masks[i] = saved[i];
            static bool s_Logged = false;
            if (n > 0 && !s_Logged) {
                s_Logged = true;
                LOG("layers58: model %p: %d draw queues of views 4-7 filled from view slots 0-3", model, n);
            }
        }
    };

    /* rateprobe: how often the scene's job calc and the per-model view calc run, per type argument, logged every ~5 s */
    u32 s_JobCalls[4] = {}, s_ViewCalls = 0;
    u64 s_RateT0 = 0;
    void RateTick() {
        u64 t;
        asm volatile("mrs %0, cntpct_el0" : "=r"(t));
        if (s_RateT0 == 0) s_RateT0 = t;
        if (t - s_RateT0 > 19200000ull * 5) {
            static u32 lastShown = 0;
            u32 shown = share::ShownFrames();
            LOG("rateprobe: per s: shown frames %u, job calc type0 %u type1 %u, model view calc %u (players %d)", (shown - lastShown) / 5, s_JobCalls[0] / 5,
                s_JobCalls[1] / 5, s_ViewCalls / 5, config::g_RequestedPlayers);
            lastShown = shown;
            for (auto& c : s_JobCalls) c = 0;
            s_ViewCalls = 0;
            s_RateT0 = t;
        }
    }
    HOOK_DEFINE_TRAMPOLINE(SceneJobProbe) {
        static void Callback(u8* scene, s32 type, s32 a3, u32 a4, u32 a5) {
            s_JobCalls[type >= 0 && type < 3 ? type : 3]++;
            RateTick();
            Orig(scene, type, a3, a4, a5);
        }
    };
    /*
     * Model::viewCalc(model, scene+0x140, scene+0x128 views, (u16) scene+0x148, scene, ...) (6E2430, the scene's job calc per model):
     * culls the model for the scene's views (mask arg: bit v+1 = view v) into its per-view slots. layers58: views 4-7 are masked out,
     * so culling stays in the model's 4 slots (views 4-7 reuse slots 0-3's results through ModelDrawListsHook).
     */
    HOOK_DEFINE_TRAMPOLINE(ModelViewCalcProbe) {
        static void Callback(u8* a, u64 b, u64 c, u64 d, u64 e, u64 f, u64 g, u64 h) {
            __atomic_add_fetch(&s_ViewCalls, 1, __ATOMIC_RELAXED);
            if (config::Get().layers58) {
                static u64 s_Seen[4] = {};
                static s32 s_NSeen = 0;
                bool seen = false;
                for (s32 i = 0; i < s_NSeen; i++)
                    seen |= s_Seen[i] == b;
                if (!seen && s_NSeen < 4) {
                    s_Seen[s_NSeen++] = b;
                    LOG("layers58: model view calc: view mask %lx (views %p, %lu, scene %p)", b, reinterpret_cast<void*>(c), d & 0xFFFF, reinterpret_cast<void*>(e));
                }
                /*
                 * podium8: the menu's gold coin (its placeholder for a kart that isn't there) stands at a platform's place with every view in its
                 * mask (unit +0xC, bit v = view v); the menu keeps it out of its own five views (0-4) another way, so it showed in views 5-7.
                 */
                if (config::Get().podium8 && s_Podium8 && sel::SelectUp()) {
                    u16& mask = *reinterpret_cast<u16*>(a + 0xC);
                    if ((mask & 0xE0) == 0xE0) {   /* a menu model on in all of them: the scenery, and the coin (+0xC8 = its ResModel, +0x10 = name) */
                        const u8* res = *reinterpret_cast<const u8* const*>(a + 0xC8);
                        if (res != nullptr && *reinterpret_cast<const u32*>(res) == 0x4C444D46) {   /* "FMDL" */
                            const char* name = *reinterpret_cast<const char* const*>(res + 0x10);   /* u16 length, then the text */
                            if (name != nullptr && !std::strcmp(name + 2, "Coin"))
                                mask &= ~0xE0;
                        }
                    }
                }
                if (config::Get().wide58 && share::LayersMode()) {
                    if ((d & 0xFFFF) == 8 && (b & 0x1E) == 0x1E)
                        b |= 0x1E0;   /* wide58: models have 8 slots; the scene's mask only names views 0-3, cull for 4-7 too */
                } else
                b &= config::Get().occl58 ? 0x1Eu : 0x1Fu;   /* bit v+1 = scene view v: views 4-7 are not culled into the models' 4 slots;
                                                         occl58 clears bit 0 (race only; tried: all extra views lost the course) */
                if (config::Get().cap58 && (d & 0xFFFF) > 4)
                    d = (d & ~0xFFFFull) | 4;   /* cap58: nor counted (needed before the draw list / context remaps; left views 6-7 empty) */
            }
            Orig(a, b, c, d, e, f, g, h);
        }
    };

    /* dual8: the scene updates B's active pages (its cursor pages) outside B's context; their lookups by page id must find B's pages */
    HOOK_DEFINE_TRAMPOLINE(UiInputFreeHook) {
        static bool Callback(u8* mgr, s32* id, s32* to) {
            hud::PagesSettled settled(mgr);
            bool free = Orig(mgr, id, to);
            hud::OnInputFree(mgr, *id, *to, free);
            return free;
        }
    };
    HOOK_DEFINE_TRAMPOLINE(PageActivateHook) {
        static void Callback(u8* mgr, s32* key, u32 flag) {
            if (!selscreen::ActiveInB(mgr, *key))
                Orig(mgr, key, flag);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(BPageCalc) {
        static void Callback(u8* page, u32 flag) {
            if (pause::IsPanelsPage(page))
                flag = 0;   /* "a page with the input lies above": its animations would stand still. From the second pause on the game's own page does. */
            if (selscreen::IsBPage(page) && !selscreen::InB()) {
                selscreen::EnterB();
                Orig(page, flag);
                selscreen::ExitB();
                return;
            }
            Orig(page, flag);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(GridPlaceCursorsHook) {
        static void Callback(u8* grid) {
            Orig(grid);
            selscreen::AfterPlaceCursors(grid);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(BPageTick) {
        static void Callback(u8* page) {
            if ((selscreen::IsBList(page) || selscreen::IsPanelsB(page)) && !selscreen::InB())
                return;   /* UpdateB's: the panels are only sometimes above the page the scene stops at, and then one press switched twice */
            if (selscreen::IsBPage(page) && !selscreen::InB()) {
                selscreen::EnterB();
                Orig(page);
                selscreen::ExitB();
                return;
            }
            Orig(page);
            pause::PageTicked(page);
        }
    };

    s32 s_KartHeapDiv = 0;   /* podium58: while the menu director builds more karts than its scene heap was sized for */

    /* the director's karts each get a parent heap of n*3 MB + 32 KB and n heaps of 3 MB (16E3DC); on the menu scene only 4 fit */
    HOOK_DEFINE_TRAMPOLINE(HeapCreateHook) {
        static void* Callback(u64 size, void* name, void* parent, s32 align, s32 dir, s32 lock) {
            if (s_KartHeapDiv > 1) {
                u64 caller = Off(__builtin_return_address(0));
                if (caller == 0x16E564 && (size & 0xFFFFF) == 0x8000)
                    size = (size - 0x8000) / s_KartHeapDiv + 0x8000;
                else if (caller == 0x16E5D0 && size == 0x300000)
                    size = 0x300000 / s_KartHeapDiv;
            }
            void* h = Orig(size, name, parent, align, dir, lock);
            if (s_KartHeapDiv > 1 && h == nullptr)
                LOG("podium58: kart heap of %lx bytes failed (from main+%lx)", size, Off(__builtin_return_address(0)));
            return h;
        }
    };

    /* kart k asks for local player k's info while it is built; the menu has 4 players, so podium karts 5-8 borrow players 1-4's */
    HOOK_DEFINE_TRAMPOLINE(KartPlayerInfoHook) {
        static u64 Callback(s32 kart) {
            uintptr_t from = reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - exl::util::modules::GetTargetStart();
            (void)from;
            /* podium8chars: Kart::playerInfo = the current record of the kart's racer (884B50); racer k's own record for every caller once it
             * is loaded (given to the character load 16EDDC only, the new model was built from it but its bones were looked up by player
             * k-4's character elsewhere: index -1, crash at E0284) */
            if (s_Podium8 && s_KartHeapDiv <= 1 && config::Get().podium8 && config::Get().podium8chars && kart >= 4 && kart < 8)
                if (u8* own = share::PodiumPlayerInfo(kart))   /* first: single player has no player k-4 to ask (null + 0x230) */
                    return reinterpret_cast<u64>(own);
            if ((s_KartHeapDiv > 1 || (s_Podium8 && config::Get().podium8)) && kart >= 4 && kart < 8)
            {
                kart -= 4;
                /* what the game's own lookup (89FC4C) does, without its null: single player has only player 1 */
                u8* pm = reinterpret_cast<u8* (*)()>(Base() + game::GetPlayerMgr)();
                if (reinterpret_cast<u32 (*)(s32)>(Base() + 0x86E8E4)(kart) >= *reinterpret_cast<u32*>(pm + 0x50))
                    kart = 0;
            }
            return Orig(kart);
        }
    };

    /* the director tells the menu UI about each kart's player (148600); the UI has 4 player entries (0x138 apart), karts 5-8 have player -1 */
    HOOK_DEFINE_TRAMPOLINE(KartUiNotifyHook) {
        static void Callback(u8* ui, s32 kart, bool on, s32 arg) {
            if (s_Podium8 && (kart < 0 || kart >= 4))
                return;
            Orig(ui, kart, on, arg);
        }
    };

    /*
     * The character screen's "player has picked": the character waves and speaks. Players 5-8's copy of the screen means karts 4-7 (it made
     * players 1-4's characters react). Taking a pick back changes nothing that shows: players 1-4's must not hear of players 5-8's.
     */
    static bool OfPlayers58(u8* ctl) { return s_Podium8 && selscreen::InB() && At<s32>(ctl, 0xC0) >= 0; }
    HOOK_DEFINE_TRAMPOLINE(MenuKartPickedHook) {
        static void Callback(u8* ctl) {
            if (OfPlayers58(ctl))
                share::PodiumReact(At<s32>(ctl, 0xC0));
            else
                Orig(ctl);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(MenuKartUnpickedHook) {
        static void Callback(u8* ctl) {
            if (!OfPlayers58(ctl))
                Orig(ctl);
            else
                share::PodiumReact(At<s32>(ctl, 0xC0), false);
        }
    };

    /* The parts screen's glider column. Players 5-8's copy of the screen folded players 1-4's gliders out and in again, also after their "Ready!" (console report on 0.13.0-beta.10);
     * players 5-8's own go by share::GliderView. */
    HOOK_DEFINE_TRAMPOLINE(MenuKartGliderHook) {
        static void Callback(u8* ctl, u32 out, u32 atOnce) {
            if (!OfPlayers58(ctl))
                Orig(ctl, out, atOnce);
        }
    };

    /* Players 5-8's copy of the parts screen asks this for its four slots, too: with 5-7 players an empty one took player k+1's kart away. */
    HOOK_DEFINE_TRAMPOLINE(MenuKartShowHook) {
        static void Callback(s32 player, u32 on) {
            if (!selscreen::InB())
                Orig(player, on);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(MenuKartCtlHook) {
        static void Callback(u8* ctl, u8* unit, u64 b) {
            /*
             * The 8-kart menu director's karts 5-8: their controllers belong to player -1 and must never run. Nearly every state of theirs
             * looks up the player's kart and UI object by number (148444, the first one, read [null + 0x362]: seen when a player count was
             * picked before that state had been entered). share::PlatformKart does the part that shows: model reset, pose, size.
             */
            if (s_Podium8 && *reinterpret_cast<s32*>(ctl + 0xC0) < 0) {
                u8* sc = reinterpret_cast<u8* (*)(s32)>(Base() + game::SceneState)(4);
                u8* a = sc != nullptr ? *reinterpret_cast<u8**>(sc + 0x1B0) : nullptr;
                u8* dir = a != nullptr ? *reinterpret_cast<u8**>(a + 0x238) : nullptr;
                s32 n = dir != nullptr ? *reinterpret_cast<s32*>(dir + game::DirectorKartCount) : 0;
                for (s32 k = 4; unit != nullptr && k < n && k < 8; k++) {
                    u8** karts = *reinterpret_cast<u8***>(dir + game::DirectorKarts);
                    if (karts[k] == nullptr || *reinterpret_cast<u8**>(karts[k] + 8) != unit)
                        continue;
                    if (k < config::g_RequestedPlayers)
                        share::PlatformKart(k - 4, karts[k - 4], unit, b);
                    else
                        share::ParkKart(k - 4, unit);
                }
                return;
            }
            Orig(ctl, unit, b);
        }
    };

    /* Kart::setViewMask (16F060: kart, mask): the menu UI (148540 / 148B20 / 149918) asks the director for its player's kart; a menu
     * controller of player -1 (podium58's karts 5-8) gets none and the call wrote to address 0x362 (emulator log: Unmapped Write8 @0x362;
     * a console would crash) */
    HOOK_DEFINE_TRAMPOLINE(KartViewMaskHook) {
        static void Callback(u8* kart, u8 mask) {
            if (kart == nullptr)
                return;
            Orig(kart, mask);
        }
    };

    /*
     * podium58: the menu's 3D scene for 8 racers. Its parts are built one after the other from the racer count (86F7BC()->+0x180, 4 in the
     * menu) and every kart reads its own entry of several of them each frame. With only the karts raised to 8, karts 5-8 read past the
     * 4-entry racer states (junk that was a readable pointer in most boots: the "intermittent boot null reads" at 0x48C / 0x108) and got no
     * entry of the +0x240 list (150C80 reads it without a check: 0x41 / 0x58). So the count is 8 while each of these parts is built.
     */
    /*
     * Is the scene being built the menu's? The racer states' class doesn't tell: a race of 4 racers (LAN with only one console's 4 players,
     * No COM) uses it as well, got 8 racer states and crashed while loading (77EB30, 2026-12-25). The kind of game does: 5 in the menu, 1 in a race.
     */
    static bool MenuScene() {
        u8* rc = reinterpret_cast<u8* (*)()>(Base() + game::RaceInfoCur)();
        u8* sc = reinterpret_cast<u8* (*)(s32)>(Base() + game::SceneState)(4);
        u8* parts = sc != nullptr ? *reinterpret_cast<u8**>(sc + 0x1B0) : nullptr;
        u8* racers = parts != nullptr ? *reinterpret_cast<u8**>(parts + 0x218) : nullptr;
        return rc != nullptr && At<s32>(rc, game::RaceInfoKind) == game::KindMenu && racers != nullptr &&
               *reinterpret_cast<uintptr_t*>(racers) == Base() + game::MenuRacersVtable;
    }

    struct EightRacers {   /* the racer count, 8 for as long as this lives (menu scene only) */
        s32* count = nullptr;
        EightRacers() {
            if (!config::Get().podium58)
                return;
            u8* rc = reinterpret_cast<u8* (*)()>(Base() + game::RaceInfoCur)();
            s32* c = rc != nullptr ? reinterpret_cast<s32*>(rc + 0x180) : nullptr;
            if (c != nullptr && *c == 4 && MenuScene()) {
                count = c;
                *c = 8;
            }
        }
        ~EightRacers() {
            if (count != nullptr)
                *count = 4;
        }
    };

    /* vt: the part's class where the init is shared with other parts (4DD78 also builds the kart director), 0 = its own init */
#define EIGHT_RACERS_HOOK(name, what, vt, list) \
    HOOK_DEFINE_TRAMPOLINE(name) { \
        static u64 Callback(u8* part, u8* arg) { \
            if (vt != 0 && *reinterpret_cast<uintptr_t*>(part) != Base() + vt) \
                return Orig(part, arg); \
            EightRacers eight; \
            u64 r = Orig(part, arg); \
            if (eight.count != nullptr) \
                LOG("podium58: the menu's %s: %d", what, *reinterpret_cast<s32*>(part + list)); \
            return r; \
        } \
    };
    EIGHT_RACERS_HOOK(CalcGroupInitHook, "racer states", game::MenuRacersVtable, 0x60)
    EIGHT_RACERS_HOOK(KartAIInitHook, "+0x240 list", 0, 0xE0)
    EIGHT_RACERS_HOOK(RacerSlotsInitHook, "+0x228 list", 0, 0x88)
#undef EIGHT_RACERS_HOOK

    /* podium58: the menu's kart director (podium karts) is built from the racer count (86F7BC()->+0x180) */
    HOOK_DEFINE_TRAMPOLINE(DirectorInitHook) {
        static void Callback(u8* dir) {
            u8* rc = reinterpret_cast<u8* (*)()>(Base() + 0x86F7BC)();
            LOG("podium58: kart director %p init, racer count %d (players %d, select up %d) from main+%lx", dir, rc ? *reinterpret_cast<s32*>(rc + 0x180) : -1,
                config::g_RequestedPlayers, (int)sel::SelectUp(), Off(__builtin_return_address(0)));
            s32* cnt = rc ? reinterpret_cast<s32*>(rc + 0x180) : nullptr;
            s32 saved = cnt ? *cnt : 0;
            if (cnt != nullptr && saved == 4 && config::Get().podium58 && MenuScene())
            {
                *cnt = 8;   /* the menu's podium scene: 8 karts (players 5-8's podiums) */
                s_KartHeapDiv = 2;
            }
            /* before the init: a race's director (12 karts) was built while s_Podium8 still said "the menu's 8-kart podium", so
             * KartPlayerInfoHook gave karts 4-7 players 1-4's info (wide mode: players 5-8 raced as players 1-4's characters, their cells
             * showing players 1-4's pictures) */
            s_Podium8 = s_KartHeapDiv > 1;
            /*
             * podium8chars: racers 4-7 typed as humans during the init, so the record setup (884BD8, called with the director's kart count)
             * gives them resource records of their own, as in a race (players 5-8's podium karts then load their own characters). Typing
             * them only around 884BD8 left null reads on the character screen (emulator, ~375k in a podium test).
             */
            u32 savedType[4] = {};
            bool own = config::Get().podium8chars && rc != nullptr && s_KartHeapDiv > 1;
            if (own)
                for (s32 k = 0; k < 4; k++) {
                    u32* t = reinterpret_cast<u32*>(rc + game::RaceInfoRacers + (4 + k) * game::RacerConfigSize + 0x14);
                    savedType[k] = *t;
                    *t = 0;
                }
            Orig(dir);
            if (own)
                for (s32 k = 0; k < 4; k++)
                    *reinterpret_cast<u32*>(rc + game::RaceInfoRacers + (4 + k) * game::RacerConfigSize + 0x14) = savedType[k];
            s_Podium8 = s_KartHeapDiv > 1;
            share::NewKartDirector(s_Podium8);
            s_KartHeapDiv = 0;
            if (cnt != nullptr)
                *cnt = saved;
            s_NewDirector = true;
            LOG("podium58: kart director %p has %d karts", dir, *reinterpret_cast<s32*>(dir + 0xC0));
        }
    };

    /*
     * dual8 with 5-8 players: no "new parts" present on the parts screen. The parts flow opens it (4C2700..) when a reel's +0x324 (index of
     * a newly unlocked part, -1 = none) is set; players 5-8's flow then never accepts a choice (emulator, save with fresh coin unlocks).
     * The present stays pending in the save and shows in the next session with up to 4 players.
     */
    HOOK_DEFINE_TRAMPOLINE(PartsFillReelsHook) {
        static void Callback(u8* flow, u32 arg) {
            Orig(flow, arg);
            if (!config::Get().dual8 || config::g_RequestedPlayers <= 4 || flow == nullptr)
                return;
            for (ptrdiff_t list : { 0x3D0, 0x3E0, 0x3F0 }) {   /* body, tire, glider reels: u32 count, reel* array at +8 */
                u32 n = *reinterpret_cast<u32*>(flow + list);
                u8** reels = *reinterpret_cast<u8***>(flow + list + 8);
                for (u32 k = 0; k < n && k < 8 && reels != nullptr; k++)
                    if (reels[k] != nullptr && *reinterpret_cast<s32*>(reels[k] + 0x324) != -1) {
                        LOG("dual8: no new-parts present: reel +%lx[%u] new part %d dropped", static_cast<long>(list), k, *reinterpret_cast<s32*>(reels[k] + 0x324));
                        *reinterpret_cast<s32*>(reels[k] + 0x324) = -1;
                    }
            }
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PageShow) {
        static void Callback(u8* page, s32 arg) {
            Orig(page, arg);
            if (config::Get().selprobe) {
                char nm[40];
                s32 id = *reinterpret_cast<s32*>(page + game::PageId);
                uintptr_t vt = *reinterpret_cast<uintptr_t*>(page);
                const char* lay = "?";
                if (vt != 0) {
                    auto fn = *reinterpret_cast<const char* (**)(u8*)>(vt + 13 * 8);   /* the page's layout name (slot 13) */
                    if (fn != nullptr)
                        lay = fn(page);
                }
                LOG("ui: show page %d (%s) arg %d vtable main+%lx size? layout %s", id, UiPageName(id, nm), arg, vt - Base(), lay);
            }
            hwtest::OnPage(*reinterpret_cast<s32*>(page + game::PageId), true);
            hud::OnShow(page, arg);
            sel::OnPageShown(*reinterpret_cast<s32*>(page + game::PageId));
            selscreen::OnShow(page, arg);
        }
    };

    /* hudtest: who runs a RaceView page's per-frame update (the extra page's never ran). One line per (page, caller). */
    HOOK_DEFINE_TRAMPOLINE(PageUpdateProbe) {
        static void Callback(u8* page, u32 flag) {
            s32 id = *reinterpret_cast<s32*>(page + game::PageId);
            if (id >= 100 && id <= 105) {
                static u32 seen[8][2] = {};
                u32 lr = static_cast<u32>(reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - Base());
                for (auto& e : seen) {
                    if (e[0] == 0) { e[0] = (static_cast<u32>(id) << 24) | 1u; e[1] = lr; LOG("ui: update page %d from main+%x (first call)", id, lr); break; }
                    if ((e[0] >> 24) == static_cast<u32>(id) && e[1] == lr) break;
                }
            }
            Orig(page, flag);
        }
    };

    /* selprobe + sel58: every distinct (caller, part) animation-frame call while a select screen is up (which one carries the
     * player colour?). Frames >= 20 (the character grid's 60 icons) are skipped. */
    HOOK_DEFINE_TRAMPOLINE(AnimSetFrameProbe) {
        static void Callback(f32 frame, u8* holder, s32 idx) {
            if (config::Get().selprobe && sel::SelectUp() && frame < 20.0f) {
                static uintptr_t s_Seen[400][2] = {};
                static u32 s_N = 0;
                uintptr_t lr = Off(__builtin_return_address(0));
                bool seen = false;
                for (u32 i = 0; i < s_N && !seen; i++)
                    seen = s_Seen[i][0] == lr && s_Seen[i][1] == reinterpret_cast<uintptr_t>(holder);
                if (!seen && s_N < 400) {
                    s_Seen[s_N][0] = lr;
                    s_Seen[s_N][1] = reinterpret_cast<uintptr_t>(holder);
                    s_N++;
                    LOG("anim: frame %d idx %d holder %p from main+%lx (round %d)", static_cast<s32>(frame), idx, holder, lr, sel::Round());
                }
            }
            Orig(frame, holder, idx);
        }
    };

    /* sel58: a select-screen panel is told its player (0..3): its colour animation frame is player + 1 (43CE4C). In round 2 the
     * panels stand for players 5-8: colour frames 5..8 (pink, blue, purple, orange on the Switch 2 screens) if the animation has them. */
    HOOK_DEFINE_TRAMPOLINE(PanelColorHook) {
        static void Callback(u8* part, s32 player) {
            if (sel::InRound2() && player >= 0 && player < 4) {
                static s32 s_Logged = 0;
                if (s_Logged++ < 12)
                    LOG("sel58: panel %p player %d shown as player %d (colour frame %d)", part, player, player + 4, player + 5);
                player += 4;
            }
            Orig(part, player);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PageHide) {
        static void Callback(u8* page, s32 arg) {
            Orig(page, arg);
            if (config::Get().selprobe) {
                char nm[40];
                s32 id = *reinterpret_cast<s32*>(page + game::PageId);
                LOG("ui: hide page %d (%s) arg %d", id, UiPageName(id, nm), arg);
            }
            hwtest::OnPage(*reinterpret_cast<s32*>(page + game::PageId), false);
            hud::OnHide(page, arg);
            sel::OnPageHidden(*reinterpret_cast<s32*>(page + game::PageId));
            selscreen::OnHide(page, arg);
        }
    };

    /* noclip58: ClipMgr::calc and the two view target accessors it uses. */
    HOOK_DEFINE_TRAMPOLINE(ClipCalc) {
        static void Callback(u8* clip) {
            ftrace::Record(ftrace::Clip, 0);
            share::BeforeClipCalc();
            Orig(clip);
            share::AfterClipCalc();
        }
    };

    HOOK_DEFINE_TRAMPOLINE(CamViewRacer) {
        static u32 Callback(u8* camMgr, u32 view) {
            if (share::NoClipFor(view))
                return game::InvalidRacerHandle;
            return Orig(camMgr, view);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(KartVisibleHook) {
        static void Callback(u8* kart, u32 on, u32 shadow, u32 ownToo) {
            Orig(kart, on, shadow, ownToo);
            share::KartVisible(kart, (on & 1) != 0, (shadow & 1) != 0, (ownToo & 1) != 0);
        }
    };
    /* layers58: views 4-7 pick an opacity too, entry v - 4 (their pick is all zeros in the game: see-through models vanished for players 5-8). */
    HOOK_DEFINE_TRAMPOLINE(ViewPickHook) {
        static void Callback(u8* ctx, u32 view, u32 buffer) {
            Orig(ctx, view, buffer);
            u32 v = view & 0xFF;
            if (v < 4 || v >= 8)
                return;
            f32 pick[4] = {v == 4 ? 1.0f : 0.0f, v == 5 ? 1.0f : 0.0f, v == 6 ? 1.0f : 0.0f, v == 7 ? 1.0f : 0.0f};
            u8* blocks = At<u8*>(ctx, 0xB8);
            for (u32 i = 0, n = At<u32>(ctx, 0xB0); i < n; i++) {
                u8* b = blocks + i * 0x80;
                reinterpret_cast<void (*)(u8*, u8*, u32, const void*, u32, u32)>(Base() + game::UniformWrite)(b + 8, At<u8*>(b, 0x18), 0x18, pick, 0, 1);
            }
        }
    };
    HOOK_DEFINE_TRAMPOLINE(KartOpacityHook) {
        static void Callback(u8* unit, f32 mine, f32 others) {
            Orig(unit, mine, others);
            share::KartOpacity(unit, mine, others);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(LapObjectsHook) {
        static void Callback(u8* mgr) {
            const s32* shown = reinterpret_cast<const s32*>(mgr + 0x18);
            bool fresh = shown[0] < 0 && shown[1] < 0 && shown[2] < 0 && shown[3] < 0;
            Orig(mgr);
            share::LapObjects(mgr, fresh);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(CamViewTargetHook) {
        static s32 Callback(u8* camMgr, u32 view) {
            if (share::NoClipFor(view))
                return -1;
            return Orig(camMgr, view);
        }
    };

    /* The camera manager's per-frame update (views58: right-half frames get kart v+4's camera). */
    HOOK_DEFINE_TRAMPOLINE(CamMgrCalc) {
        static void Callback(u8* camMgr) {
            Orig(camMgr);
            share::AfterCameraCalc(camMgr);
            ftrace::Record(ftrace::CamCalc, share::LastCameraHalf());
        }
    };

    HOOK_DEFINE_TRAMPOLINE(DriverUnitCtor) {
        static void Callback(u8* unit, u32 kartIndex, u8* kart, u8* racerInfo, f32 scale) {
            s32 saved = drive::BeforeUnitCtor(static_cast<s32>(kartIndex), racerInfo);
            Orig(unit, kartIndex, kart, racerInfo, scale);
            if (kartIndex == 0)
                drive::SetUnit0(unit);
            drive::AfterUnitCtor(static_cast<s32>(kartIndex), racerInfo, saved);
        }
    };

    /*
     * Race audio keeps human karts in a 4-slot array (game::AudioHumanReg). Once 4 are in, the store sequence is pointed
     * at a stand-in manager (same +0x28, which the game's next call reads), so humans 5-8 leave the real one alone.
     */
    HOOK_DEFINE_INLINE(AudioHumanReg) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            alignas(16) static u8 s_Spare[0x110];
            u8* mgr = reinterpret_cast<u8*>(ctx->X[20]);
            if (mgr == s_Spare || *reinterpret_cast<s32*>(mgr + 0x104) < 4)
                return;
            *reinterpret_cast<u64*>(s_Spare + 0x28) = *reinterpret_cast<u64*>(mgr + 0x28);
            *reinterpret_cast<s32*>(s_Spare + 0x104) = 4;
            ctx->X[20] = reinterpret_cast<u64>(s_Spare);
            static s32 s_Logged = 0;
            if (s_Logged++ < 8)
                LOG("human58: race audio already has 4 human karts; kart audio %p kept out of its list", reinterpret_cast<void*>(ctx->X[19]));
        }
    };

    /*
     * wind58: the wind of a slipstream is a loop of noise that players 1-4 each hold at full volume. Eight players drive in a pack and often have
     * it two to four at a time, a loud hiss for 2-3 s (console, 2026-12-24: 6-14 kHz up 8 dB; the same with 4 copies in the emulator, 1.7 dB with
     * one). n copies at 1/sqrt(n) are as loud as one. Karts without a sound of their own (5-8, CPU) are refused one: their event is over at once.
     */
    struct WindSounds {
        const char* name;
        struct { std::atomic<u8*> event; u32 id; } live[8];
        s32 most = 1;   /* at once, so far */
    };
    WindSounds s_Winds[2] = { { "SE_KT_SLIP_STREAM_DASH", {} }, { "SE_KT_SLASH_WIND", {} } };

    /* windtest */
    void* s_WindUsers[12] = {};
    alignas(8) u8 s_WindAssetCopy[0x40] = {};
    u8* s_WindAsset = nullptr;

    /* wind58, and sndlog: which sound effects start, and when (to match a noise in a recording) */
    HOOK_DEFINE_TRAMPOLINE(SoundEmit) {
        static void Callback(void* user, u8* asset, u64* handle) {
            u32* off = asset != nullptr ? At<u32*>(asset, 8) : nullptr;
            u8* main = reinterpret_cast<u8*>(exl::util::modules::GetTargetStart());
            const char* name = off == nullptr ? "" : reinterpret_cast<const char*>((*At<u64*>(main, game::SoundNameMask) | *off) + (*off < *At<u64*>(main, game::SoundNameWrap) ? 0x100000000ull : 0));
            /* testing: nobgm = no music and no course sounds, sndsolo = of the karts' sounds only one kart's. Whoever asked gets an empty handle */
            auto is = [&](const char* start) { return std::strncmp(name, start, std::strlen(start)) == 0; };
            bool skip = config::Get().nobgm && (is("BGM_") || is("pBGM") || is("pSE_"));
            if (config::Get().sndsolo >= 0 && user != sounds::g_SoloUser && (std::strstr(name, "_K_") != nullptr || is("SE_KT") || is("GND_") || is("SE_OBJ") || is("SE_ITM") || is("VOICE")))
                skip = true;
            if (skip) {
                if (handle != nullptr)
                    handle[0] = handle[1] = 0;
                return;
            }
            Orig(user, asset, handle);
            if (off == nullptr)
                return;
            sounds::Started(user, handle == nullptr || handle[0] != 0);
            if (config::Get().sndlog)
                LOG("snd: %p %s%s", user, name, handle != nullptr && handle[0] == 0 ? " (not started)" : "");
            if (!config::Get().wind58 || config::g_RequestedPlayers <= 4 || handle == nullptr || handle[0] == 0)
                return;
            for (WindSounds& w : s_Winds) {
                if (std::strcmp(name, w.name) != 0)
                    continue;
                if (config::Get().windtest) {
                    if (&w == &s_Winds[0] && s_WindAsset == nullptr) {
                        std::memcpy(s_WindAssetCopy, asset, sizeof(s_WindAssetCopy));
                        s_WindAsset = s_WindAssetCopy;
                    }
                    for (void*& u : s_WindUsers) {
                        if (u == nullptr || u == user) {
                            u = user;
                            break;
                        }
                    }
                }
                for (auto& l : w.live) {
                    u8* none = nullptr;
                    if (l.event.compare_exchange_strong(none, reinterpret_cast<u8*>(1))) {
                        l.id = static_cast<u32>(handle[1]);
                        l.event.store(reinterpret_cast<u8*>(handle[0]), std::memory_order_release);
                        break;
                    }
                }
            }
        }
    };
    /*
     * sndprobe: every 4 s how the race's sound treats each kart: racer +0x1624, view that listens to it +0x1628 (-1 none), human +0x1641,
     * +0x16F4 (1 = in the quiet list, fewer sounds), distance to the nearest listener +0x10C and its limit +0x110.
     */
    static void ProbeSounds(u8* mgr) {
            static u32 s_N = 0;
            if (++s_N % 240 != 0)
                return;
            char buf[400];
            s32 p = std::snprintf(buf, sizeof(buf), "full %d quiet %d, budget %d, listeners %d, humans %d:", At<s32>(mgr, 0x80), At<s32>(mgr, 0x98), At<s32>(mgr, 0x110),
                At<s32>(mgr, 0x10C), At<s32>(mgr, 0x104));
            for (ptrdiff_t list : { 0x50, 0x70, 0x88 })
                for (u8* n = At<u8*>(mgr, list + 8); n != nullptr && n != mgr + list && p < 340; n = At<u8*>(n, 8)) {
                    u8* k = At<u8*>(n, 0x10);
                    p += std::snprintf(buf + p, sizeof(buf) - p, " [%d v%d h%d q%d d%d/%d]", At<s32>(k, 0x1624), At<s32>(k, 0x1628), k[0x1641], k[0x16F4],
                        static_cast<s32>(At<f32>(k, 0x10C)), static_cast<s32>(At<f32>(k, 0x110)));
                }
            LOG("sndprobe: %s", buf);
    }
    HOOK_DEFINE_TRAMPOLINE(KartSoundsProbe) {
        static void Callback(u8* mgr) {
            Orig(mgr);
            ProbeSounds(mgr);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(WindVolumes) {
        static void Callback(void* mgr) {
            static u32 s_Test = 0;
            if (config::Get().windtest && s_WindAsset != nullptr) {
                if (s_Test % 150 == 0)
                    LOG("windtest: wind58 %s", s_Test % 300 < 150 ? "off" : "on");
                if (s_Test++ == 900)   /* the first 15 s: the race as it is */
                    for (void* u : s_WindUsers) {
                        u64 handle[2] = {};
                        if (u != nullptr)
                            SoundEmit::Callback(u, s_WindAsset, handle);
                    }
            }
            for (WindSounds& w : s_Winds) {
                s32 n = 0;
                for (auto& l : w.live) {
                    u8* event = l.event.load(std::memory_order_acquire);
                    if (reinterpret_cast<uintptr_t>(event) <= 1)
                        continue;
                    if (At<u32>(event, game::SoundEventId) == l.id)
                        n++;
                    else
                        l.event.store(nullptr);
                }
                if (n == 0)
                    continue;
                f32 volume = 1.0f / __builtin_sqrtf(static_cast<f32>(n));
                if (config::Get().windtest && s_Test % 300 < 150)
                    volume = 1.0f;
                for (auto& l : w.live) {
                    u8* event = l.event.load(std::memory_order_acquire);
                    if (reinterpret_cast<uintptr_t>(event) <= 1 || At<u32>(event, game::SoundEventId) != l.id)
                        continue;
                    /* as the game sets it (A28B8) */
                    At<u16>(event, game::SoundEventSet) |= 1;
                    At<f32>(event, game::SoundEventVolume) = volume;
                    At<u16>(event, game::SoundEventChanged) |= 1;
                }
                if (n > w.most) {
                    w.most = n;
                    LOG("wind58: %d x %s at once, each at %.2f", n, w.name, volume);
                }
            }
            Orig(mgr);
            sounds::Report(static_cast<u8*>(mgr));
            if (config::Get().sndprobe)
                ProbeSounds(static_cast<u8*>(mgr));
        }
    };
    HOOK_DEFINE_TRAMPOLINE(VoicesUpdateHook) {
        static void Callback(u8* voices, u32 arg) { sounds::VoicesUpdated(voices, [](u8* v, u32 a) { Orig(v, a); }, arg); }
    };
    HOOK_DEFINE_TRAMPOLINE(VoiceAllocHook) {
        static u8* Callback(u8* voices) {
            u8* v = Orig(voices);
            if (v == nullptr)
                sounds::VoiceRefused();
            return v;
        }
    };

    /* ---- items for players 5-8 ---- */

    HOOK_DEFINE_TRAMPOLINE(PadsCreateHook) {
        static void Callback(u8* owner, void* ids) {
            Orig(owner, ids);
            motion::AfterPadsCreate(owner);
        }
    };

    /* rumble58 (motion.hpp) */
    HOOK_DEFINE_INLINE(RumbleKartCtrlHook) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            if (config::Get().stateprobe) {   /* which patterns each kart got: the first, the 10th and the 100th time */
                static u16 s_Count[12][32] = {};
                u32 k = ctx->W[25], id = At<u32>(reinterpret_cast<u8*>(ctx->X[21]), 0);
                if (k < 12 && id < 32)
                    if (u32 n = ++s_Count[k][id]; n == 1 || n == 10 || n == 100)
                        LOG("rumble58: kart %u pattern %u (x %u), controller %d", k, id, n, static_cast<s32>(ctx->W[0]));
            }
            if (static_cast<s32>(ctx->W[0]) == -1)
                ctx->W[0] = static_cast<u32>(drive::RumbleIndex(static_cast<s32>(ctx->W[25])));
        }
    };
    HOOK_DEFINE_TRAMPOLINE(ControllerByIdxHook) {
        static u8* Callback(u32 index) { u8* c = motion::RumbleController(index); return c != nullptr ? c : Orig(index); }
    };
    HOOK_DEFINE_TRAMPOLINE(ControllerByIdx2Hook) {
        static u8* Callback(u32 index) { u8* c = motion::RumbleController(index); return c != nullptr ? c : Orig(index); }
    };

    HOOK_DEFINE_TRAMPOLINE(RumblePlayerCalcHook) {   /* log only */
        static void Callback(u8* player) { Orig(player); motion::RumbleProbe(player); }
    };

    /* sound58 (sounds.hpp) */
    HOOK_DEFINE_TRAMPOLINE(KartSoundPosHook) {
        static void Callback(u8* sound) { Orig(sound); sounds::AfterPosition(sound); }
    };
    HOOK_DEFINE_TRAMPOLINE(KartSoundViewsHook) {
        static void Callback(u8* mgr) { Orig(mgr); sounds::AfterViews(mgr); }
    };
    HOOK_DEFINE_TRAMPOLINE(SoundInRangeHook) {
        static bool Callback(u8* source) { return sounds::InRange(source, [](u8* s) -> bool { return Orig(s); }); }
    };
    HOOK_DEFINE_TRAMPOLINE(SoundHeardByHook) {
        static u32 Callback(u8* sound, u8* result, u8* listener, u32 index, u32 arg, u32* why) {
            return sounds::HearFrom(sound, result, listener, index, arg, why, [](u8* s, u8* r, u8* l, u32 i, u32 a, u32* w) -> u32 { return Orig(s, r, l, i, a, w); });
        }
    };
    HOOK_DEFINE_TRAMPOLINE(KartSoundStarHook) {
        static void Callback(u8* sound) { sounds::Star(sound, [](u8* s) { Orig(s); }); }
    };
    HOOK_DEFINE_TRAMPOLINE(ListenerMuteHook) {
        static void Callback(u8* listeners, s32 kart, u32 frames) { sounds::MuteListener(listeners, kart, frames, [](u8* l, s32 k, u32 n) { Orig(l, k, n); }); }
    };

    /* testitem=N: the item boxes always give players 1 and 5-8 item N (5 = Blooper) */
    HOOK_DEFINE_TRAMPOLINE(ItemBoxGiveHook) {
        static void Callback(u8* owner, u32 slot, s32* item, u32 flag) {
            s32 mine = config::Get().testitem;
            s32 kart = At<s32>(owner, game::ItemOwnerKart);
            Orig(owner, slot, kart == 0 || (kart >= 4 && kart < config::g_RequestedPlayers) ? &mine : item, flag);
        }
    };


    HOOK_DEFINE_TRAMPOLINE(ItemOwnerInput) {
        static void Callback(u8* owner) {
            /* testitem=N: player 1 uses its item soon. Its kart takes the button from its unit's input object (+0x200: +0x14C bit 2). */
            if (config::Get().testitem >= 0 && owner != nullptr && At<s32>(owner, game::ItemOwnerKart) == 0) {
                static u32 s_Clock = 0;
                bool use = s_Clock++ % 90 < 3;
                owner[game::ItemOwnerUse] = use;
                u8* unit = At<u8*>(owner, 0x50);
                if (u8* in = unit != nullptr ? At<u8*>(unit, 0x200) : nullptr)
                    in[0x14C] = use ? in[0x14C] | 4 : in[0x14C] & ~4;
            }
            u8* unit = drive::BeforeItemInput(owner);
            Orig(owner);
            drive::AfterItemInput(unit);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(KartCamCtor) {
        static void Callback(u8* cam, u8* kart) {
            u8* unit = views::BeforeKartCamera(kart);
            Orig(cam, kart);
            views::AfterKartCamera(cam, kart, unit);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(CamBindViews) {
        static void Callback(u8* camMgr) {
            uintptr_t caller = Off(__builtin_return_address(0));
            Orig(camMgr);
            views::AfterBindViews(camMgr, caller);
        }
    };

    /* ---- racers (character / kart parts for players 5-8) ---- */

    /*
     * podium8chars: menu racers 4-7's race sound loads (the record's Driver SE +0x2C0 / Body SE +0x360 holders: voice, engine) are
     * skipped whenever the 8-kart menu director is up (from the boot on, not only on the character screen): their sound heaps don't fit
     * in the racer manager's heap, and loaded they wrote megabytes to address 0 and then the sound update read through null pointers
     * every frame until the race (emulator: Unmapped Write32 from 0 to 0x2C2000, then ~2500 reads a second; a console would crash).
     * Only the small voice file of the character screen loads, so players 5-8's characters speak when picked.
     */
    static bool SkipSe(u8* rec) {
        if (!config::Get().podium8chars)
            return false;
        /* the racer: the record's slot in the racer manager (rm + k * 0x20 + 0x160 / 0x168), else its id (+0xD5C, which a load can come before) */
        s32 id = -1;
        if (u8* rm = reinterpret_cast<u8* (*)()>(Base() + 0x8ACE44)())
            for (s32 k = 0; k < 12 && id < 0; k++)
                if (*reinterpret_cast<u8**>(rm + k * 0x20 + 0x160) == rec || *reinterpret_cast<u8**>(rm + k * 0x20 + 0x168) == rec)
                    id = k;
        if (id < 0)
            id = *reinterpret_cast<s32*>(rec + 0xD5C);
        return id >= 4 && id < 8 && (s_Podium8 || s_KartHeapDiv > 1);   /* the 8-kart menu director, never a race */
    }
    HOOK_DEFINE_TRAMPOLINE(DriverSeLoad) {
        static u64 Callback(u8* holder, u8* picks, s32 n) {
            bool menuFile = picks[8] != 0;   /* the character screen's voices, 30-60 KB: they fit */
            return !menuFile && SkipSe(holder - 0x2C0) ? 0 : Orig(holder, picks, n);
        }
    };
    HOOK_DEFINE_TRAMPOLINE(BodySeLoad) {
        static u64 Callback(u8* holder, u8* picks, s32 n) { return SkipSe(holder - 0x360) ? 0 : Orig(holder, picks, n); }
    };

    HOOK_DEFINE_TRAMPOLINE(RacerLoadPhase) {
        static void Callback(u8* mgr, s64 phase) {
            racers::BeforeLoadPhase(mgr, static_cast<s32>(phase));
            Orig(mgr, phase);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PlayersCommitHook) {
        static void Callback(u8* players) {
            racers::BeforePlayersCommit(players);
            Orig(players);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(RaceSetupFinishHook) {
        static void Callback(u8* setup) {
            racers::BeforeRaceCount(setup);
            Orig(setup);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(RacerSetInfo) {
        static void Callback(u8* info, const u8* cfg) { Orig(info, racers::ConfigForSetter(cfg, "set")); }
    };

    HOOK_DEFINE_TRAMPOLINE(RacerSetInfoLoad) {
        static void Callback(u8* info, const u8* cfg) { Orig(info, racers::ConfigForSetter(cfg, "setAndLoad")); }
    };

    HOOK_DEFINE_TRAMPOLINE(RacerSetInfoSwap) {
        static void Callback(u8* info, const u8* cfg) { Orig(info, racers::ConfigForSetter(cfg, "setBuffered")); }
    };

    /* ---- startup ---- */

    void OnFsReady() {
        bool logOpen = sdlog::Open();
        bool hadConfig = config::Load();
        const auto& f = config::Get();
        LOG("sd log %s", logOpen ? "open" : "FAILED");
        config::LogFlags(hadConfig);
        hwtest::Init(MK8P_VERSION, RealButtons);
        if (f.crashlog) {
            AbortImplWithInfo::InstallAtPtr(reinterpret_cast<uintptr_t>(&Mk8pAbortImplWithInfo));
            AbortImplPlain::InstallAtPtr(reinterpret_cast<uintptr_t>(&Mk8pAbortImpl));
        }
        /* Not version-specific (SDK function): installed before the site check. */
        SetSupportedNpadIdType::InstallAtFuncPtr(nn::hid::SetSupportedNpadIdType);

        if (!VerifySites()) {
            LOG("this is not MK8DX update v23 (main build id 158C0C73...): mod stays inactive");
            return;
        }
        LOG("all %zu code sites match v23", sizeof(game::AllSites) / sizeof(game::AllSites[0]));
        LOG("main loaded at %p", reinterpret_cast<void*>(Base()));
        picks::LogAll();
        {
            u64 t;
            asm volatile("mrs %0, cntpct_el0" : "=r"(t));
            picks::Reroll(t);
        }

        if (f.unlock)
            WriteInst(game::Switch2GateBranch,
                      game::InstBranch(game::Switch2GateBranch.offset, game::Switch2GateNormalPath),
                      "5-8 players skip the Switch 2 dialog");
        WriteInst(game::UiSoundRefused, game::InstBranch(game::UiSoundRefused.offset, game::UiSoundNone), "a refused menu sound no longer crashes the game");
        if (f.split4)
            WriteInst(game::SplitSetupBranch, game::InstNop, "5-8 players get the 3-4 player split setup");

        if (f.redraw60)
            WriteInst(game::ViewKeepBranch, game::InstBranch(game::ViewKeepBranch.offset, game::ViewKeepReturn), "every view is drawn in every frame");

        if (f.ctrlfix)
            GetFreeController::InstallAtOffset(game::GetFreeController.offset);

        if (f.trace || f.applet8)
            PlayerHasUsableController::InstallAtOffset(game::PlayerHasUsableController.offset);
        if (f.probe || f.inputtrace || f.drive58 || f.camprobe || f.views58 || f.bind58 || f.frametrace || f.realspeed || f.calcprof || f.fpscap != 0)
            KartCalcAI::InstallAtOffset(game::KartCalcAI.offset);
        if (f.realspeed || f.calcprof || f.fpscap != 0)
            pace::Install();
        if (f.drive58) {
            HumanFill::InstallAtOffset(game::HumanFill.offset);
            UnitAssistSetupHook::InstallAtOffset(game::UnitAssistSetup.offset);
        }
        if (f.drive58 && f.hud58) {
            RowHighlight::InstallAtOffset(game::RowHighlight.offset);
            RowSet::InstallAtOffset(game::RowSet.offset);
        }
        if (f.drive58 && f.pause58) {
            PauseSwitchUpdateHook::InstallAtOffset(game::PauseSwitchUpdate.offset);
            PauseSwitchPressHook::InstallAtOffset(game::PauseSwitchPress.offset);
        }
        if (f.hud58 && f.views58 && f.pause58) {
            PauseCreateHook::InstallAtOffset(game::PauseCreate.offset);
            PauseSetupHook::InstallAtOffset(game::PauseSetup.offset);
            PauseSwitchNewHook::InstallAtOffset(game::PauseSwitchNew.offset);
            ButtonIconHook::InstallAtOffset(game::ButtonIconCalc.offset);
        }
        if (f.dual8) {
            IconCommitHook::InstallAtOffset(game::IconCommit.offset);
            IconHolderInitHook::InstallAtOffset(game::IconHolderInit.offset);
        }
        if (f.drive58 && f.wait58)
            RaceOverHook::InstallAtOffset(game::RaceOver.offset);
        if (f.view5 || f.viewprobe || f.hudalt || f.target58)
            ViewFill::InstallAtOffset(game::ViewFill.offset);
        bool views58 = f.views58 || f.bind58;
        if (f.halfviews || f.viewprobe || views58)
            ApplyLayout::InstallAtOffset(game::ApplyLayout.offset);
        if (f.camprobe || views58 || f.frametrace) {
            RenderSyncCameras::InstallAtOffset(game::RenderSyncCameras.offset);
            InvokeDrawTV::InstallAtOffset(game::InvokeDrawTV.offset);
        }
        if (f.views58 || f.frametrace)
            CamMgrCalc::InstallAtOffset(game::CamMgrCalc.offset);
        if (f.layers58 && f.views58) {
            LapObjectsHook::InstallAtOffset(game::LapObjectsCalc.offset);
            KartVisibleHook::InstallAtOffset(game::KartVisible.offset);
            ViewPickHook::InstallAtOffset(game::ViewPick.offset);
            KartOpacityHook::InstallAtOffset(game::KartOpacity.offset);
        }
        if (f.hud58 && f.views58) {
            RaceViewList::InstallAtOffset(game::RaceViewList.offset);
            RaceUiSetup::InstallAtOffset(game::RaceUiSetup.offset);
            RaceViewCreate::InstallAtOffset(game::RaceViewCreate.offset);
            ViewSlot::InstallAtOffset(game::ViewSlot.offset);
            if (f.hudcol58)
                HudColourIndex::InstallAtOffset(game::HudColourIndex.offset);
            MapIconResetHook::InstallAtOffset(game::MapIconReset.offset);
            MapParamsHook::InstallAtOffset(game::MapParams.offset);
            FrontCreateHook::InstallAtOffset(game::FrontCreate.offset);
            FrontBuildHook::InstallAtOffset(game::FrontBuild.offset);
            HudPanesHook::InstallAtOffset(game::HudPanes.offset);
            ViewObjUpdateHook::InstallAtOffset(game::ViewObjUpdate.offset);
            ViewObjHudOutHook::InstallAtOffset(game::ViewObjHudOut.offset);
            RacePageStateHook::InstallAtOffset(game::RacePageStateCalc.offset);
            RoundupShowHook::InstallAtOffset(game::RoundupShow.offset);
            RoundupHideHook::InstallAtOffset(game::RoundupHide.offset);
            if (f.grid58)
                BtScoreMessageHook::InstallAtOffset(game::BtScoreMessage.offset);
        }
        if ((f.hud58 && f.views58) || f.selprobe || f.sel58 || f.sel8) {
            PageShow::InstallAtOffset(game::PageShow.offset);
            PageHide::InstallAtOffset(game::PageHide.offset);
        }
        if (f.selprobe || f.dual8)
            SelCalcProbe::InstallAtOffset(game::SelCalc.offset);
        if (f.selprobe) {
            GridCursorProbe::InstallAtOffset(game::GridCursorOn.offset);
            GridDecideProbe::InstallAtOffset(game::GridDecide.offset);
            TriggerSlotProbe::InstallAtOffset(game::TriggerSlot.offset);
            CellDecideProbe::InstallAtOffset(game::CellDecide.offset);
        }
        if (f.rateprobe)
            SceneJobProbe::InstallAtOffset(game::SceneJobCalc.offset);
        if (f.rateprobe || f.layers58) {
            ModelViewCalcProbe::InstallAtOffset(game::ModelViewCalc.offset);
        }
        if (f.wide58)
            ModelCreateProbe::InstallAtOffset(game::ModelCreate.offset);
        if (f.layers58)
            RenderMakeLayers::InstallAtOffset(game::RenderMakeLayers.offset);
        if (f.layers58) {
            RenderBindScene::InstallAtOffset(game::RenderBindScene.offset);
            SceneInitHook::InstallAtOffset(game::SceneInit.offset);
            Layer3DPriority::InstallAtOffset(game::Layer3DPriority.offset);
            if (f.podium8)
                share::InstallPodiumHooks();
            /* models keep 4 view slots (widening them hits 4-bit per-view masks, STATUS 2026-12-09); views 4-7 borrow slots 0-3 */
            if (!f.wide58) {
                ModelDrawListsHook::InstallAtOffset(game::ModelDrawLists.offset);
                ShapeViewMap::InstallAtOffset(0x62D8CC);
                ShapeViewFlush::InstallAtOffset(0x62D91C);
                DrawCtxHook::InstallAtOffset(0x6A0A40);
            }

            if (f.selprobe)
                ModelViewAllocProbe::InstallAtOffset(game::ModelViewAlloc.offset);
        }
        if (f.sel8 || f.hud58)
            SceneCloseHook::InstallAtOffset(game::SceneClose.offset);
        if (f.dual8) {
            CalcGroupInitHook::InstallAtOffset(game::CalcGroupInit.offset);
            KartAIInitHook::InstallAtOffset(game::KartAIInit.offset);
            RacerSlotsInitHook::InstallAtOffset(game::RacerSlotsInit.offset);
            DirectorInitHook::InstallAtOffset(game::DirectorInit.offset);
            HeapCreateHook::InstallAtOffset(game::HeapCreate.offset);
            KartPlayerInfoHook::InstallAtOffset(game::KartPlayerInfo.offset);
            KartUiNotifyHook::InstallAtOffset(game::KartUiNotify.offset);
            KartViewMaskHook::InstallAtOffset(game::KartViewMask.offset);
            MenuKartPickedHook::InstallAtOffset(game::MenuKartPicked.offset);
            MenuKartUnpickedHook::InstallAtOffset(game::MenuKartUnpicked.offset);
            MenuKartGliderHook::InstallAtOffset(game::MenuKartGlider.offset);
            MenuKartShowHook::InstallAtOffset(game::MenuKartShow.offset);
            MenuKartCtlHook::InstallAtOffset(game::MenuKartCtlUpdate.offset);
            BPageCalc::InstallAtOffset(game::PageCalc.offset);
            PageActivateHook::InstallAtOffset(game::UiActivate.offset);
            UiInputFreeHook::InstallAtOffset(game::UiInputFree.offset);
            GridPlaceCursorsHook::InstallAtOffset(game::GridPlaceCursors.offset);
            BPageTick::InstallAtOffset(game::PageTick.offset);
            SlotReadyHook::InstallAtOffset(game::SlotReady.offset);
        }
        if (f.hudtest)
            PageUpdateProbe::InstallAtOffset(game::PageCalc.offset);
        if (f.selprobe || f.sel8)
            UiOpenPageHook::InstallAtOffset(game::UiOpenPage.offset);
        if (f.sel8) {
            PanelsCreateHook::InstallAtOffset(game::PanelsCreate.offset);
            UiCreatePageProbe::InstallAtOffset(game::UiCreatePage.offset);
        }
        if (f.layers58) {
            EffectKartGroupsHook::InstallAtOffset(game::EffectKartGroups.offset);
            EffectUserViewHook::InstallAtOffset(game::EffectUserView.offset);
            EffectSetViewsHook::InstallAtOffset(game::EffectSetViews.offset);
            EffectViewMaskHook::InstallAtOffset(game::EffectViewMask.offset);
            EffectScreenGroupsHook::InstallAtOffset(game::EffectScreenGroups.offset);
            ObjectShownInHook::InstallAtOffset(game::ObjectShownIn.offset);
            RoadArrowCalcHook::InstallAtOffset(game::RoadArrowCalc.offset);
            RoadArrowAnimCalcHook::InstallAtOffset(game::RoadArrowAnimCalc.offset);
            RoadArrowNearHook::InstallAtOffset(game::RoadArrowNear.offset);
            ItemBoxLightCalcHook::InstallAtOffset(game::ItemBoxLightCalc.offset);
            RainbowArrowAreaHook::InstallAtOffset(game::RainbowArrowArea.offset);
            EffectLayer2DDrawHook::InstallAtOffset(game::EffectLayer2DDraw.offset);
            KartScreenFxCalcHook::InstallAtOffset(game::KartScreenFxCalc.offset);
            KartScreenFxAreaHook::InstallAtOffset(game::KartScreenFxArea.offset);
            DriverMiiEntryHook::InstallAtOffset(game::DriverMiiEntry.offset);
            BlooperInkCheckHook::InstallAtOffset(game::BlooperInkCheck.offset);
            BlooperCreateHook::InstallAtOffset(game::BlooperCreate.offset);
            BlooperAttackStartHook::InstallAtOffset(game::BlooperAttackStart.offset);
            BlooperCalcHook::InstallAtOffset(game::BlooperCalc.offset);
            LakituCreateHook::InstallAtOffset(game::LakituCreate.offset);
            LakituSetViewHook::InstallAtOffset(game::LakituSetView.offset);
        }
        if (f.hud58 && f.grid58) {
            ItemBoxSideHook::InstallAtOffset(game::ItemBoxSide.offset);
            ItemBoxBooHook::InstallAtOffset(game::ItemBoxBoo.offset);
        }
        if (f.layers58) {
            Layer3DPassHook::InstallAtOffset(game::Layer3DPass.offset);
            if (f.spread58)
                RecordBeginHook::InstallAtOffset(game::RecordBegin.offset);
            gpupool::Install();
        }
        if (f.frametrace || f.realspeed)
            CalcFrame::InstallAtOffset(game::CalcFrame.offset);
        if (f.frametrace) {
            FrameCalc::InstallAtOffset(game::FrameCalc.offset);
            CalcCommand::InstallAtOffset(game::CalcCommand.offset);
            DrawGate::InstallAtOffset(game::DrawGate.offset);
        }
        if (f.noclip58) {
            ClipCalc::InstallAtOffset(game::ClipCalc.offset);
            CamViewRacer::InstallAtOffset(game::CamViewRacer.offset);
            CamViewTargetHook::InstallAtOffset(game::CamViewTargetSite.offset);
        }
        if (f.cam58)
            KartCamCtor::InstallAtOffset(game::KartCamCtor.offset);
        /* Also with items58 alone: kart 0's unit ctor is where a new race drops the last race's units. */
        if (f.human58 || f.items58)
            DriverUnitCtor::InstallAtOffset(game::DriverUnitCtor.offset);
        if (f.human58)
            AudioHumanReg::InstallAtOffset(game::AudioHumanReg.offset);
        if (f.sndlog || f.wind58 || f.nobgm || f.sndsolo >= 0)
            SoundEmit::InstallAtOffset(game::SoundEmit.offset);
        if (f.wind58)
            WindVolumes::InstallAtOffset(game::KartSoundsCalc.offset);
        if (f.wind58 && f.sound58) {
            VoicesUpdateHook::InstallAtOffset(game::VoicesUpdate.offset);
            VoiceAllocHook::InstallAtOffset(game::VoiceAlloc.offset);
        }
        if (f.sndprobe && !f.wind58)
            KartSoundsProbe::InstallAtOffset(game::KartSoundsCalc.offset);
        if (f.items58)
            ItemOwnerInput::InstallAtOffset(game::ItemOwnerInput.offset);
        if (f.drive58 && f.npad8)
            PadsCreateHook::InstallAtOffset(game::PadsCreate.offset);   /* motion steering for players 5-8 */
        if (f.rumble58 && f.drive58 && f.npad8) {
            RumbleKartCtrlHook::InstallAtOffset(game::RumbleKartCtrl.offset);
            RumblePlayerCalcHook::InstallAtOffset(game::RumblePlayerCalc.offset);
            ControllerByIdxHook::InstallAtOffset(game::ControllerByIdx.offset);
            ControllerByIdx2Hook::InstallAtOffset(game::ControllerByIdx2.offset);
        }
        if ((f.sound58 && f.layers58) || f.sndsolo >= 0) {
            KartSoundPosHook::InstallAtOffset(game::KartSoundPos.offset);
            KartSoundStarHook::InstallAtOffset(game::KartSoundStar.offset);
            KartSoundViewsHook::InstallAtOffset(game::KartSoundViews.offset);
            ListenerMuteHook::InstallAtOffset(game::ListenerMute.offset);
            SoundHeardByHook::InstallAtOffset(game::SoundHeardBy.offset);
            SoundInRangeHook::InstallAtOffset(game::SoundInRange.offset);
        }
        if (f.testitem >= 0)
            ItemBoxGiveHook::InstallAtOffset(game::ItemBoxGive.offset);
        if (f.camprobe)
            CamBindViews::InstallAtOffset(game::CamBindViews.offset);   /* bind58 calls it either way */
        /* Config picks (p5=..p8=) go through the same setter hooks as copypicks. */
        if (f.drive58) {
            RaceSetupFinishHook::InstallAtOffset(game::RaceSetupFinish.offset);
            PlayersCommitHook::InstallAtOffset(game::PlayersCommit.offset);
        }
        bool picks58 = f.copypicks || f.randpicks58 || picks::For(0) || picks::For(1) || picks::For(2) || picks::For(3);
        if (f.racerprobe || picks58 || f.podium8chars)
            RacerLoadPhase::InstallAtOffset(game::RacerLoadPhase.offset);
        if (f.podium8chars) {
            DriverSeLoad::InstallAtOffset(game::RecordDriverSeLoad.offset);
            BodySeLoad::InstallAtOffset(game::RecordBodySeLoad.offset);
        }
        if (picks58) {
            RacerSetInfo::InstallAtOffset(game::RacerSetInfo.offset);
            RacerSetInfoLoad::InstallAtOffset(game::RacerSetInfoLoad.offset);
            RacerSetInfoSwap::InstallAtOffset(game::RacerSetInfoSwap.offset);
        }
        if (f.keep58)
            DisconnectNpad::InstallAtFuncPtr(nn::hid::DisconnectNpad);
        if (f.trace || f.skipapplet || f.applet8)
            ShowControllerSupport::InstallAtFuncPtr(nn::hid::ShowControllerSupport);
        if (f.applet8) {
            AppletVersionHook::InstallAtFuncPtr(&_ZN2nn2la21CommonArgumentsWriterC1Ej);
            AppletPushHook::InstallAtFuncPtr(&_ZN2nn2la15PushToInChannelENS_6applet19LibraryAppletHandleEPKvm);
        }

        StorePlayerCount::InstallAtOffset(game::StorePlayerCount.offset);
        TitleSelectOnEvent::InstallAtOffset(game::TitleSelectOnEvent.offset);
        if (f.lansolo) {
            WriteInst(game::LanAlone, 0x7100001F, "lansolo: never alone");
            WriteInst(game::LanAloneRace, 0x7100001F, "lansolo: never alone");
            WriteInst(game::LanEnough, 0x2A1F03F4, "lansolo: any number of players may start");
        }
        if (f.lan4 || f.lansolo) {
            LanCountStored::InstallAtOffset(game::LanCountStored.offset);
            NetSetError::InstallAtOffset(game::NetSetError.offset);
            NetReport::InstallAtOffset(game::NetReport.offset);
        }
        if (f.lan4) {
            for (const auto& s : game::LanOneOrTwo) {
                
                u32 tst = 0x7200001F, mov = 0x320003E0 | s.n, cinc = 0x1A801400 | s.n << 16 | s.n << 5 | s.d;
                if (ReadInst(s.tst) != tst || ReadInst(s.mov) != mov || ReadInst(s.cinc) != cinc) {
                    LOG("lan4: no \"1 or 2 players\" at main+%lx", s.tst);
                    continue;
                }
                WriteInst({ "lan: 1 or 2", static_cast<uintptr_t>(s.tst), tst }, 0x12000000, "lan4: 1 or n");
                WriteInst({ "lan: 1 or 2", static_cast<uintptr_t>(s.mov), mov }, 0x321F03E0 | s.n, "lan4: 1 or n");
                WriteInst({ "lan: 1 or 2", static_cast<uintptr_t>(s.cinc), cinc }, 0x1AC02400 | s.n << 5 | s.d, "lan4: 1 or n");
            }
            TopRowButtons::InstallAtOffset(game::TopRowButtons.offset);
            TopRowButtons::InstallAtOffset(game::TopRowAnim.offset);
            TopRowInit::InstallAtOffset(game::TopRowInit.offset);
            WriteInst(game::LanIsPair, 0x1A9F37E0, "lan4: 2 or more players");   /* cset w0, hs */
            WriteInst(game::LanPlayerPool, 0x321E03E2, "lan4: 4 player records");
            PageLinkSet::InstallAtOffset(game::PageLinkSet.offset);
            PageLinkNext::InstallAtOffset(game::PageLinkNext.offset);
            PageById::InstallAtOffset(game::PageById.offset);
            LanSessionInfo::InstallAtOffset(game::LanSessionInfo.offset);
            LanInfoPack::InstallAtOffset(game::LanInfoPack.offset);
            LanPlayerRecord::InstallAtOffset(game::LanPlayerRecord.offset);
            LanPlayerUpdate::InstallAtOffset(game::LanPlayerUpdate.offset);
            LanSecondMii::InstallAtOffset(game::LanSecondMii.offset);
            MenuViews::InstallAtOffset(game::MenuViewFill.offset);
        }
        if (f.dual8 || f.pause58 || f.rumble58 || f.hud58)
            SceneUpdateHook::InstallAtOffset(game::SceneUpdate.offset);
        if (f.dual8)
            PartsFillReelsHook::InstallAtOffset(game::PartsFillReels.offset);
        if (f.sel58 || f.pause58) {   /* pause58: sel::PadId hands controller No1 to the pausing player */
            if (f.selprobe && f.sel58)
                AnimSetFrameProbe::InstallAtOffset(game::AnimSetFrameAt.offset);
            NpadStyleSetHook::InstallAtFuncPtr(nn::hid::GetNpadStyleSet);
            NpadStateFullHook::InstallAtFuncPtr(static_cast<void (*)(nn::hid::NpadFullKeyState*, u32 const&)>(nn::hid::GetNpadState));
            NpadStateDualHook::InstallAtFuncPtr(static_cast<void (*)(nn::hid::NpadJoyDualState*, u32 const&)>(nn::hid::GetNpadState));
            NpadStateLeftHook::InstallAtFuncPtr(static_cast<void (*)(nn::hid::NpadJoyLeftState*, u32 const&)>(nn::hid::GetNpadState));
            NpadStateRightHook::InstallAtFuncPtr(static_cast<void (*)(nn::hid::NpadJoyRightState*, u32 const&)>(nn::hid::GetNpadState));
        }
        if (f.trace) {
            PlayerMgrSetup::InstallAtOffset(game::PlayerMgrSetup.offset);
        }
        if (f.sel58 || f.trace || f.dual8)
            PageTransition::InstallAtOffset(game::PageTransition.offset);
        LOG("ready");
    }

    HOOK_DEFINE_TRAMPOLINE(MountRomHook) {
        static Result Callback(char const* name, void* cache, unsigned long cacheSize) {
            Result rc = Orig(name, cache, cacheSize);
            static bool s_Done = false;
            if (!s_Done) {
                s_Done = true;
                LOG("nn::fs::MountRom(\"%s\") = 0x%x", name, rc);
                OnFsReady();
            }
            return rc;
        }
    };
}

extern "C" void exl_main(void* x0, void* x1) {
    exl::hook::Initialize();
    LOG("mk8dx-8p " MK8P_VERSION " loaded; main at %p", reinterpret_cast<void*>(Base()));
    MountRomHook::InstallAtFuncPtr(nn::fs::MountRom);
}

extern "C" NORETURN void exl_exception_entry() {
    EXL_ABORT("Default exception handler called!");
}
