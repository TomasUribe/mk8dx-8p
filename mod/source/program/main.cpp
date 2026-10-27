#include "lib.hpp"

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"

#include <nn/fs.hpp>

#define MK8P_VERSION "0.2.0"

namespace nn::fs {
    Result MountRom(char const* name, void* cache, unsigned long cacheSize);
}

namespace nn::hid {
    struct NpadFullKeyState;
    struct NpadJoyDualState;
    struct NpadJoyLeftState;
    struct NpadJoyRightState;
    struct NpadHandheldState;
    struct NpadStyleSet { u32 bits; };
    NpadStyleSet GetNpadStyleSet(u32 const& id);
    void GetNpadState(NpadFullKeyState* out, u32 const& id);
    void GetNpadState(NpadJoyDualState* out, u32 const& id);
    void GetNpadState(NpadJoyLeftState* out, u32 const& id);
    void GetNpadState(NpadJoyRightState* out, u32 const& id);
    void SetSupportedNpadIdType(u32 const* ids, unsigned long count);
}

/* nn::diag::detail::AbortImpl variants (bound by mangled name: exlaunch's nn::Result is a plain u32). */
extern "C" void Mk8pAbortImplWithInfo() asm("_ZN2nn4diag6detail9AbortImplEPKcS3_S3_iPKNS_6ResultEPKNS_2os17UserExceptionInfoES3_z");
extern "C" void Mk8pAbortImpl() asm("_ZN2nn4diag6detail9AbortImplEPKcS3_S3_iPKNS_6ResultES3_z");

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

    HOOK_DEFINE_TRAMPOLINE(TitleSelectOnEvent) {
        static u64 Callback(u8* self, u8* ev) {
            s32 id = *reinterpret_cast<s32*>(ev + 0x8);
            s32 type = *reinterpret_cast<s32*>(ev + 0x28);
            if (*reinterpret_cast<void**>(ev) != nullptr && type == 2) {
                if (id >= 0x14 && id <= 0x1A)
                    LOG("title-select: decide button 0x%x (%d players)", id, id - 0x12);
                else
                    LOG("title-select: decide button 0x%x", id);
            }
            return Orig(self, ev);
        }
    };

    HOOK_DEFINE_INLINE(StorePlayerCount) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            u8* settings = reinterpret_cast<u8*>(ctx->X[8]);
            s32 count = ctx->W[21];
            s32 split = *reinterpret_cast<s32*>(settings + game::SettingsSplitMode);
            config::g_RequestedPlayers = count;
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

    HOOK_DEFINE_TRAMPOLINE(PlayerMgrSetup) {
        static u64 Callback(void* mgr, s32 count, bool a, bool b) {
            LOG("PlayerMgr::setup(%p, count=%d, %d, %d) from main+%lx", mgr, count, a, b, Off(__builtin_return_address(0)));
            return Orig(mgr, count, a, b);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(PageTransition) {
        static u64 Callback(u8* self, u8* target) {
            static int s_Count = 0;
            if (s_Count < 500) {
                s_Count++;
                LOG("page transition %p -> this+%lx from main+%lx", self, target - self, Off(__builtin_return_address(0)));
            }
            return Orig(self, target);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(ShowControllerSupport) {
        static Result Callback(nn::hid::ControllerSupportResultInfo* out, nn::hid::ControllerSupportArg const& arg) {
            auto a = reinterpret_cast<const u8*>(&arg);
            LOG("ShowControllerSupport(min=%d max=%d takeover=%d leftjust=%d dual=%d single=%d) from main+%lx",
                static_cast<s8>(a[0]), static_cast<s8>(a[1]), a[2], a[3], a[4], a[5], Off(__builtin_return_address(0)));
            Result rc = Orig(out, arg);
            auto o = reinterpret_cast<const u8*>(out);
            LOG("  -> rc=0x%x players=%d selected npad=0x%x", rc, static_cast<s8>(o[0]), *reinterpret_cast<const u32*>(o + 4));
            return rc;
        }
    };

    /* ---- controller assignment (run 1: player 5 got NULL here) ---- */

    template<typename T>
    T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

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

    /* Layout shared by every nn::hid::Npad*State in SDK 4.x. */
    struct NpadStateRaw {
        s64 sampling;
        u64 buttons;
        s32 lx, ly, rx, ry;
        u32 attributes;
        u32 pad;
    };

    bool ReadNpad(u32 id, u32& style, NpadStateRaw& st) {
        st = {};
        style = nn::hid::GetNpadStyleSet(id).bits;
        if (style & (1 << 0))      nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadFullKeyState*>(&st), id);
        else if (style & (1 << 2)) nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadJoyDualState*>(&st), id);
        else if (style & (1 << 3)) nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadJoyLeftState*>(&st), id);
        else if (style & (1 << 4)) nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadJoyRightState*>(&st), id);
        else return false;
        return (st.attributes & 1) != 0;
    }

    /* ---- race probe ---- */

    HOOK_DEFINE_TRAMPOLINE(KartCalcAI) {
        static void Callback(u8* director) {
            static u8* s_Director = nullptr;
            static s32 s_Count = -1;
            static u64 s_Buttons[8] = {};
            static u32 s_Style[8] = {};
            static u32 s_Frame = 0;

            s32 count = At<s32>(director, game::DirectorKartCount);
            if (director != s_Director || count != s_Count) {
                s_Director = director;
                s_Count = count;
                LOG("race: KartDirector %p, %d karts (menu asked for %d players)", director, count, config::g_RequestedPlayers);
                auto isHumanOrRemote = reinterpret_cast<bool (*)(u8*)>(Base() + game::KartIsHumanOrRemote.offset);
                u8** karts = At<u8**>(director, game::DirectorKarts);
                for (s32 i = 0; i < count && i < 16; i++) {
                    u8* k = karts[i];
                    u8* info = k ? At<u8*>(k, game::KartInfo) : nullptr;
                    LOG("  kart[%d] %p vtable=main+%lx info=%p isCpu=%d humanOrRemote=%d", i, k,
                        k ? Off(At<void*>(k, 0)) : 0, info, info ? info[game::KartInfoIsCpu] : -1,
                        k ? isHumanOrRemote(k) : -1);
                }
                for (u32 id = 0; id < 8; id++) {
                    NpadStateRaw st;
                    bool on = ReadNpad(id, s_Style[id], st);
                    s_Buttons[id] = st.buttons;
                    LOG("  controller No%u: style=%x %s", id + 1, s_Style[id], on ? "connected" : "-");
                }
            }

            /* Controllers No5-No8: log every change of buttons or style (stick moves are not logged). */
            if (++s_Frame % 2 == 0) {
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

    /* ---- startup ---- */

    void OnFsReady() {
        bool logOpen = sdlog::Open();
        bool hadConfig = config::Load();
        const auto& f = config::Get();
        LOG("sd log %s, config %s: unlock=%d split4=%d trace=%d ctrlfix=%d share=%d crashlog=%d cap4=%d npad8=%d probe=%d",
            logOpen ? "open" : "FAILED", hadConfig ? "read" : "missing (defaults written)",
            f.unlock, f.split4, f.trace, f.ctrlfix, f.share, f.crashlog, f.cap4, f.npad8, f.probe);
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

        if (f.unlock)
            WriteInst(game::Switch2GateBranch,
                      game::InstBranch(game::Switch2GateBranch.offset, game::Switch2GateNormalPath),
                      "5-8 players skip the Switch 2 dialog");
        if (f.split4)
            WriteInst(game::SplitSetupBranch, game::InstNop, "5-8 players get the 3-4 player split setup");

        if (f.ctrlfix)
            GetFreeController::InstallAtOffset(game::GetFreeController.offset);

        if (f.probe)
            KartCalcAI::InstallAtOffset(game::KartCalcAI.offset);

        StorePlayerCount::InstallAtOffset(game::StorePlayerCount.offset);
        if (f.trace) {
            TitleSelectOnEvent::InstallAtOffset(game::TitleSelectOnEvent.offset);
            PlayerMgrSetup::InstallAtOffset(game::PlayerMgrSetup.offset);
            PageTransition::InstallAtOffset(game::PageTransition.offset);
            ShowControllerSupport::InstallAtFuncPtr(nn::hid::ShowControllerSupport);
        }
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
