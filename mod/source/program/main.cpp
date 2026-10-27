#include "lib.hpp"

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"

#include <nn/fs.hpp>

#define MK8P_VERSION "0.1.1-m1"

namespace nn::fs {
    Result MountRom(char const* name, void* cache, unsigned long cacheSize);
}

namespace nn::os::detail {
    void UserExceptionHandler();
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

    /* ---- crash logger ---- */

    HOOK_DEFINE_TRAMPOLINE(UserExceptionHandler) {
        static void Callback() {
            u64 ctx = 0;
            svcGetInfo(&ctx, InfoType_UserExceptionContextAddress, CUR_PROCESS_HANDLE, 0);
            const auto& mainInfo = exl::util::GetMainModuleInfo();
            uintptr_t lo = mainInfo.m_Total.m_Start, hi = lo + mainInfo.m_Total.m_Size;
            LOG("!!! user exception; context at %p, main at %p", reinterpret_cast<void*>(ctx), reinterpret_cast<void*>(lo));
            if (ctx != 0) {
                /* Raw dump: x0-x8, lr, sp, pc, then pstate/afsr0/afsr1/esr and far (mesosphere layout, unverified). */
                auto v = reinterpret_cast<const u64*>(ctx);
                for (int i = 0; i < 0x80 / 8; i++) {
                    u64 x = v[i];
                    if (x >= lo && x < hi)
                        LOG("  ctx+%02x: %016lx  (main+%lx)", i * 8, x, x - lo);
                    else
                        LOG("  ctx+%02x: %016lx", i * 8, x);
                }
            }
            Orig();
        }
    };

    /* ---- startup ---- */

    void OnFsReady() {
        bool logOpen = sdlog::Open();
        bool hadConfig = config::Load();
        const auto& f = config::Get();
        LOG("sd log %s, config %s: unlock=%d split4=%d trace=%d ctrlfix=%d share=%d crashlog=%d",
            logOpen ? "open" : "FAILED", hadConfig ? "read" : "missing (defaults written)",
            f.unlock, f.split4, f.trace, f.ctrlfix, f.share, f.crashlog);
        if (f.crashlog)
            UserExceptionHandler::InstallAtFuncPtr(nn::os::detail::UserExceptionHandler);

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
