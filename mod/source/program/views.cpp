#include "views.hpp"

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

namespace mk8p::views {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        s32 Milli(f32 v) { return static_cast<s32>(v * 1000.0f); }

        u8* Entry(u8* cfg, s32 i) { return cfg + game::ViewEntries + i * game::ViewEntrySize; }

        void LogConfig(u8* cfg, const char* when) {
            LOG("views %s: split=%d slots=[%d %d %d %d]", when, At<s32>(cfg, game::ViewSplit),
                At<s32>(cfg, game::ViewSlotMap), At<s32>(cfg, game::ViewSlotMap + 4),
                At<s32>(cfg, game::ViewSlotMap + 8), At<s32>(cfg, game::ViewSlotMap + 12));
            for (s32 i = 0; i < 5; i++) {
                u8* e = Entry(cfg, i);
                LOG("  entry %d: id=%d slot=%d kind=%d x=%d y=%d target kart=%d", i, At<s32>(e, 0),
                    At<s32>(e, game::ViewEntrySlot), At<s32>(e, game::ViewEntryKind), At<s32>(e, 0xC),
                    At<s32>(e, 0x10), At<s32>(e, game::ViewEntryTarget));
            }
        }

        f32* Rect(u8* re, s32 idx) { return reinterpret_cast<f32*>(re + game::ReRects + idx * 0x10); }
    }

    void AfterViewFill(u8* cfg) {
        const auto& f = config::Get();
        if (f.viewprobe)
            LogConfig(cfg, "filled");
        if (f.view5 && config::g_RequestedPlayers >= 5) {
            u8* e = Entry(cfg, 3);
            if (At<s32>(e, game::ViewEntryKind) == 1) {
                LOG("view5: entry 3 target kart %d -> 4 (player 4's screen follows kart 5)", At<s32>(e, game::ViewEntryTarget));
                At<s32>(e, game::ViewEntryTarget) = 4;
            } else {
                LOG("view5: entry 3 is not a racer view (kind %d); left alone", At<s32>(e, game::ViewEntryKind));
            }
        }
    }

    void BeforeApplyLayout(u8* re) {
        const auto& f = config::Get();
        if (f.halfviews && config::g_RequestedPlayers >= 5) {
            /* Full screen is rect 1 {x0,y0,x1,y1}; rebuild the 4 quadrants as their left halves. */
            f32* full = Rect(re, 1);
            f32 w = full[2] - full[0], h = full[3] - full[1];
            const f32 quads[4][4] = {
                { 0.0f,     h * 0.5f, w * 0.25f, h },         /* 4: {0,h/2,w/2,h} */
                { w * 0.5f, h * 0.5f, w * 0.75f, h },         /* 5: {w/2,h/2,w,h} */
                { 0.0f,     0.0f,     w * 0.25f, h * 0.5f },  /* 6: {0,0,w/2,h/2} */
                { w * 0.5f, 0.0f,     w * 0.75f, h * 0.5f },  /* 7: {w/2,0,w,h/2} */
            };
            for (s32 q = 0; q < 4; q++)
                for (s32 k = 0; k < 4; k++)
                    Rect(re, 4 + q)[k] = full[k & 1] + quads[q][k];
        }
        if (f.viewprobe) {
            static s32 s_Logged = 0;
            if (s_Logged++ < 8) {
                LOG("render layout %d (scale %d/1000):", At<s32>(re, game::ReLayout), Milli(At<f32>(re, 0xBDC)));
                for (s32 i = 0; i < 4; i++) {
                    u8* sl = re + game::ReSlots + i * game::ReSlotSize;
                    s32 r = At<s32>(sl, 0x14);
                    f32* rc = Rect(re, r >= 0 && r <= 12 ? r : 0);
                    LOG("  slot %d: entry=%d layer3d=%d layer2d=%d rect=%d {%d,%d,%d,%d} on3d=%d on2d=%d", i, At<s32>(sl, 0),
                        At<s32>(sl, 4), At<s32>(sl, 8), r, Milli(rc[0]), Milli(rc[1]), Milli(rc[2]), Milli(rc[3]),
                        sl[0x18], sl[0x19]);
                }
            }
        }
    }
}
