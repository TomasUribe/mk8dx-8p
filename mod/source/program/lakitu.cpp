#include "lakitu.hpp"

#include <cstring>

#include "config.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "lib.hpp"
#include "sd_log.hpp"
#include "share.hpp"

namespace mk8p::lakitu {
    namespace {
        template<typename T>
        T& At(void* base, ptrdiff_t offset) { return *reinterpret_cast<T*>(static_cast<u8*>(base) + offset); }
        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }
        template<typename F>
        F Fn(uintptr_t offset) { return reinterpret_cast<F>(Base() + offset); }

        constexpr s32 Views = 4;            /* the game's */
        constexpr ptrdiff_t Count = 0x38;   /* director: number, list, number made */
        constexpr ptrdiff_t List = 0x40;
        constexpr ptrdiff_t Made = 0x4C;
        constexpr ptrdiff_t Actor = 0xF0;   /* Lakitu's part the director runs: +0x28 = director, +0x30 = director +0x30 */
    }

    void AfterCreate(u8* director) {
        s32 extra = config::g_RequestedPlayers - Views;
        if (extra > Views)
            extra = Views;
        if (extra <= 0 || !share::LayersMode() || At<s32>(director, Count) != Views || At<s32>(director, Made) != Views)
            return;
        u8** list = Fn<u8** (*)(size_t)>(game::GameNew.offset)((Views + extra) * sizeof(u8*));
        if (list == nullptr)
            return;
        std::memcpy(list, At<u8**>(director, List), Views * sizeof(u8*));
        s32 n = Views;
        for (s32 v = 0; v < extra; v++) {
            const u8 who[2] = { static_cast<u8>(drive::ExtraKart(v)), static_cast<u8>(Views + v) };
            u8* made = reinterpret_cast<u8* (*)(u8*, const u8*)>(At<uintptr_t*>(director, 0)[0xC0 / 8])(director, who);
            if (made == nullptr)
                break;
            At<u8*>(made, Actor + 0x28) = director;
            At<u8*>(made, Actor + 0x30) = At<u8*>(director, 0x30);
            list[n++] = made;
        }
        /* the four-entry list stays in the race's heap, which goes as a whole */
        At<u8**>(director, List) = list;
        At<s32>(director, Count) = n;
        At<s32>(director, Made) = n;
        LOG("lakitu: %d made", n);
    }

    bool ViewToSet(u32 view, u32& gameView) {
        view &= 0xFF;
        gameView = view;
        if (view < static_cast<u32>(Views) || view >= static_cast<u32>(2 * Views) || !share::LayersMode())
            return false;
        gameView = view - Views;
        return true;
    }

    void AfterSetView(u8* lakitu, u32 view) {
        view &= 0xFF;
        lakitu[0x168] = static_cast<u8>(view);
        Fn<void (*)(u8*, u32)>(game::ModelViewMask)(At<u8*>(lakitu, 8), 1u << view);
        u8* user = At<u8*>(At<u8*>(lakitu, 0xB0), 0x120);
        user[0xFA] = static_cast<u8>(game::EffectGroupView + view);
        At<u16>(user, 0xF8) = static_cast<u16>(1u << view);
    }
}
