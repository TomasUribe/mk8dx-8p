#include "effects.hpp"

#include <cstring>

#include "config.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include "lib.hpp"
#include "share.hpp"

namespace mk8p::effects {
    namespace {
        template<typename T>
        T& At(void* base, ptrdiff_t offset) { return *reinterpret_cast<T*>(static_cast<u8*>(base) + offset); }
        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }
        template<typename F>
        F Fn(uintptr_t offset) { return reinterpret_cast<F>(Base() + offset); }

        constexpr s32 Views = 4;
        constexpr s32 Karts = 12;
        constexpr f32 Far = 1000.0f;   /* the game's own limit for another kart's effects */
        constexpr s32 Others = 1;      /* and its number of other karts per view with 3-4 players (108A2C) */

        u8* Scene() {
            u8* engine = Fn<u8* (*)()>(0x3C46D4)();
            u8* scene = engine != nullptr ? At<u8*>(engine, 0x298) : nullptr;
            return scene != nullptr && At<u32>(scene, 0xF0) >= 8 ? scene : nullptr;   /* made for 8 views */
        }

        u8* Kart(s32 k) {
            u8* state = Fn<u8* (*)(s32)>(game::SceneState)(4);
            u8* parts = state != nullptr ? At<u8*>(state, 0x1B0) : nullptr;
            u8* director = parts != nullptr ? At<u8*>(parts, 0x238) : nullptr;
            return director != nullptr ? At<u8*>(director, 0x50 + 8 * k) : nullptr;
        }

        const f32* Position(u8* kart) { return Fn<const f32* (*)(u8*)>(At<uintptr_t*>(kart, 0)[1] - Base())(kart); }

        void Show(u8* scene, s32 group, s32 view) { Fn<void (*)(u8*, s32, s32)>(game::EffectGroupShow)(scene, group, view); }

        /* The calc-skip flag of an effect user (set by the game on karts no view shows). */
        void Run(u8* holder) {
            u8* user = holder != nullptr ? At<u8*>(holder, 0x18) : nullptr;
            if (user != nullptr)
                At<u8*>(user, 0x120)[0xD0] &= 0xBF;
        }

        void RunKart(u8* mgr, s32 k, u8* kart) {
            u8* own = Fn<u8* (*)(u8*)>(0x1426A0)(kart);
            if (own != nullptr)
                Fn<void (*)(u8*, bool)>(0x125FFC)(own, false);
            for (u32 i = 0, n = At<u32>(mgr, 0x88 + 0x10 * k); i < n && i < 256; i++)
                Run(At<u8**>(mgr, 0x90 + 0x10 * k)[i]);
        }
    }

    void AfterKartGroups(u8* mgr) {
        u8* scene = Scene();
        if (scene == nullptr)
            return;
        s32 karts = At<s32>(mgr, 0x1A8);
        for (s32 v = 0; v < Views; v++) {
            Fn<void (*)(u8*, s32)>(game::EffectGroupsClear)(scene, 4 + v);   /* always: a list has 32 places and nothing else empties it */
            const f32* eye;
            s32 own = share::ExtraTarget(v, eye);
            if (own < 0 || own >= karts || karts > Karts)
                continue;
            Show(scene, 0, 4 + v);
            Show(scene, 5, 4 + v);
            Show(scene, game::EffectGroupPlayer + own, 4 + v);
            if (config::Get().stateprobe) {
                static u32 s_N[Views] = {};
                if (s_N[v]++ % 600 == 0) {
                    for (u32 n : { 0u, 3u, 4u + v }) {
                        u8* view = At<u8*>(At<u8*>(scene, 0xF8) + n * 0x3E0, 0x398);
                        LOG("effects: scene view %u: number %d, id %x, %d groups, +620 %d", n, At<s32>(view, 0x154), At<s32>(view, 0x3B0), At<s32>(view, 0x5E4), At<s32>(view, 0x620));
                    }
                    LOG("effects: view %d kart %d: visible %d", 4 + v, own, Fn<u8* (*)(u8*)>(0x1426A0)(Kart(own))[0x40]);
                }
            }
            f32 dist[Karts];
            for (s32 k = 0; k < karts; k++) {
                dist[k] = -1.0f;
                u8* kart = Kart(k);
                u8* fx = kart != nullptr ? Fn<u8* (*)(u8*)>(0x1426A0)(kart) : nullptr;
                if (fx == nullptr || fx[0x40] == 0)
                    continue;
                const f32* p = Position(kart);
                f32 d[3], ahead = 0.0f, sq = 0.0f;
                for (s32 i = 0; i < 3; i++) {
                    d[i] = p[i] - eye[i];
                    ahead += d[i] * (eye[3 + i] - eye[i]);
                    sq += d[i] * d[i];
                }
                if (k == own)
                    dist[k] = 0.0f;
                else if (ahead > 0.0f && sq < Far * Far)
                    dist[k] = sq;
            }
            for (s32 n = 0; n <= Others; n++) {
                s32 best = -1;
                for (s32 k = 0; k < karts; k++)
                    if (dist[k] >= 0.0f && (best < 0 || dist[k] < dist[best]))
                        best = k;
                if (best < 0)
                    break;
                dist[best] = -1.0f;
                Show(scene, 0xA + best, 4 + v);
                RunKart(mgr, best, Kart(best));
            }
        }
    }

    void AfterUserView(u8* part, u8* user) {
        s32 kart = At<s32>(At<u8*>(part, 8), 0xA8);
        s32& view = At<s32>(user, game::EffectUserViewIdx);
        if (view < 0 && kart >= Views && kart < 2 * Views)
            view = kart;
        if (config::Get().stateprobe && kart < 2 * Views)
            LOG("effects: part %p (vt+%lx) of kart %d: view %d, player %d", part, At<uintptr_t>(part, 0) - Base(), kart, view, At<u8*>(part, 8)[0xD0]);
    }

    u32 SetViews(u32 mask) {
        const f32* eye;
        constexpr u32 Own = (1u << Views) - 1;
        return (mask & Own) == Own && share::ExtraTarget(0, eye) >= 0 ? mask | Own << Views : mask;
    }

    u32 ViewMask(const u8* user, u8* set, u32 mask) {
        s32 view = At<s32>(const_cast<u8*>(user), game::EffectUserViewIdx);
        if (view < Views || view >= 2 * Views)
            return mask;
        u8* res = At<u8*>(set, 0x1E0);
        u32* flags = res != nullptr ? At<u32*>(res, 0x318) : nullptr;
        if (flags == nullptr)
            return mask;
        if (config::Get().stateprobe) {
            static u32 s_N = 0;
            if (s_N++ < 60)
                LOG("effects: emitter of view %d, flags %x, mask %x", view, *flags, mask);
        }
        return (*flags & 1) ? 1u << view : (*flags & 2) ? ~(1u << view) : mask;   /* the driver's view only, or all but that one */
    }

    namespace {
        u16* EmitterViews(u8* object, ptrdiff_t emitters, s32 view) {
            u8* emitter = At<u8*>(object, emitters + 8 * view);
            u8* user = emitter != nullptr ? At<u8*>(emitter, 0x120) : nullptr;
            return user != nullptr ? &At<u16>(user, 0xF8) : nullptr;
        }

        s32 PartnerKart(s32 view) {
            const f32* eye;
            return view >= 0 && view < Views ? share::ExtraTarget(view, eye) : -1;
        }

        /* In neither view: the mask stays, so what is still fading out does so where it was. */
        void ShareEmitter(u8* object, ptrdiff_t emitters, s32 view, bool own, bool partner) {
            u16* views = EmitterViews(object, emitters, view);
            u16 mask = (own ? 1u << view : 0) | (partner ? 1u << (Views + view) : 0);
            if (views == nullptr || mask == 0 || *views == mask)
                return;
            if (config::Get().verbose || config::Get().selprobe) {
                static u32 s_N = 0;
                if (s_N++ < 200)
                    LOG("effects: course object %p (vt+%lx): emitter %d in views %x -> %x", object, At<uintptr_t>(object, 0) - Base(), view, *views, mask);
            }
            *views = mask;
        }
    }

    bool SharedShown(u8* object, s32 view, ShownIn shown) {
        return shown(object, view) || (PartnerKart(view) >= 0 && shown(object, Views + view));
    }

    void CourseObject(u8* object, ptrdiff_t emitters, ShownIn shown) {
        for (s32 v = 0; v < Views; v++)
            if (PartnerKart(v) >= 0)
                ShareEmitter(object, emitters, v, shown(object, v), shown(object, Views + v));
    }

    s32 NearKart(u8* arrow, s32 view, s32 kart) {
        s32 partner = PartnerKart(view);
        const u16* views = partner >= 0 && kart >= 0 ? EmitterViews(arrow, game::RoadArrowEmitters, view) : nullptr;
        if (views == nullptr || (*views & 1u << (Views + view)) == 0)
            return kart;
        if ((*views & 1u << view) == 0)
            return partner;
        u8* a = Kart(kart);
        u8* b = Kart(partner);
        const f32* at = At<f32*>(arrow, 0xC8);
        if (a == nullptr || b == nullptr || at == nullptr)
            return kart;
        auto dist = [at](const f32* p) { f32 x = p[0] - at[0], z = p[2] - at[2]; return x * x + z * z; };
        return dist(Position(b)) < dist(Position(a)) ? partner : kart;
    }

    bool RainbowArrow(u8* arrow, s32 view, u8* area, bool (*inside)(u8*, const f32*), bool in) {
        s32 partner = PartnerKart(view);
        u8* kart = partner >= 0 ? Kart(partner) : nullptr;
        if (kart == nullptr)
            return in;
        bool also = inside(area, Position(kart));
        ShareEmitter(arrow, game::RainbowArrowEmitters, view, in, also);
        return in || also;
    }

    void AfterScreenGroups(u8* mgr) {
        u8* scene = Scene();
        if (scene == nullptr)
            return;
        for (s32 v = 0; v < Views; v++) {
            const f32* eye;
            s32 own = share::ExtraTarget(v, eye);
            u8* kart = own >= 0 && own < At<s32>(mgr, 0x1A8) && own < Karts ? Kart(own) : nullptr;
            if (kart != nullptr && !Fn<bool (*)(u8*)>(0x142378)(kart))
                Show(scene, game::EffectGroupScreen + own, 4 + v);
        }
    }

    InkShape::InkShape(u8* ctx) {
        u8* viewport = At<u8*>(ctx, 0x38);
        u8* projection = At<u8*>(ctx, 0x30);
        const f32* eye;
        if (viewport == nullptr || projection == nullptr || share::ExtraTarget(0, eye) < 0)
            return;   /* players 5-8's cells in a live race only: the game's own split screens are 16:9 */
        const f32* r = reinterpret_cast<const f32*>(viewport + 8);
        f32 w = r[2] - r[0], h = r[3] - r[1];
        f32* p = Fn<f32* (*)(u8*)>(game::ProjectionDevice)(projection);   /* 4 x 4, row by row: x scale [0], y scale [5] */
        if (w < 1.0f || h < 1.0f || p[0] == 0.0f)
            return;
        f32 y = p[5] < 0.0f ? -p[5] : p[5], x = p[0] < 0.0f ? -p[0] : p[0];
        f32 wider = y * h / w / x;
        static bool s_Logged = false;
        if (!s_Logged) {
            s_Logged = true;
            LOG("effects: 2D layer camera x %d y %d (/ 1e6), cell %d x %d: ink %d %% wider", (s32)(p[0] * 1e6f), (s32)(p[5] * 1e6f), (s32)w, (s32)h,
                (s32)(wider * 100.0f) - 100);
        }
        if (wider < 1.01f || wider > 4.0f)
            return;
        m = p;
        for (s32 i = 0; i < 4; i++) {
            kept[i] = p[i];
            p[i] *= wider;
        }
    }

    InkShape::~InkShape() {
        for (s32 i = 0; m != nullptr && i < 4; i++)
            m[i] = kept[i];
    }

    void AfterLayer2D(u8* layer, u8* ctx, u32 pass, LayerDraw draw) {
        if (!share::IsFirstLayer2D(layer))
            return;
        constexpr ptrdiff_t Groups = 0x1080;   /* s32[8], -1 = none */
        u8* fb = At<u8*>(ctx, 0x10);
        u8* viewport = At<u8*>(ctx, 0x38);
        void* cmd = At<void*>(ctx, 0x48);
        if (fb == nullptr || viewport == nullptr || cmd == nullptr)
            return;
        s32 groups[8];
        f32 rect[4];
        std::memcpy(groups, layer + Groups, sizeof(groups));
        std::memcpy(rect, viewport + 8, sizeof(rect));
        auto apply = Fn<void (*)(u8*, void*, u8*)>(game::ViewportApply);
        bool any = false;
        for (s32 v = 0; v < Views; v++) {
            const f32* eye;
            s32 own = share::ExtraTarget(v, eye);
            const f32* cell = share::ExtraRect(v);
            if (own < 0 || own >= Karts || cell == nullptr)
                continue;
            static bool s_Logged = false;
            if (!s_Logged) {
                s_Logged = true;
                LOG("effects: view 0's 2D layer at %d %d %d %d, extra cell %d %d %d %d", (s32)rect[0], (s32)rect[1], (s32)rect[2], (s32)rect[3],
                    (s32)cell[0], (s32)cell[1], (s32)cell[2], (s32)cell[3]);
            }
            for (s32 i = 1; i < 8; i++)
                At<s32>(layer, Groups + 4 * i) = -1;
            At<s32>(layer, Groups) = game::EffectGroupScreen + own;
            std::memcpy(viewport + 8, cell, sizeof(rect));
            apply(viewport, cmd, fb);
            {
                InkShape shape(ctx);
                draw(layer, ctx, pass);
            }
            any = true;
        }
        std::memcpy(layer + Groups, groups, sizeof(groups));
        std::memcpy(viewport + 8, rect, sizeof(rect));
        if (any)
            apply(viewport, cmd, fb);
    }

    static const u8* s_ScreenFx[Views] = {};   /* by kart - 4; each entry is only used by that kart's own calc */

    s32 ViewKart(const u8* fx, s32 kart) {
        for (s32 v = 0; v < Views && kart >= Views && kart < 2 * Views; v++) {
            const f32* eye;
            if (share::ExtraTarget(v, eye) == kart) {
                s_ScreenFx[kart - Views] = fx;
                return 0;
            }
        }
        for (const u8*& old : s_ScreenFx)   /* a new race may put this object where an earlier race had one of karts 5-8's */
            if (old == fx)
                old = nullptr;
        return kart;
    }

    s32 OwnKart(const u8* fx, s32 kart) {
        for (s32 v = 0; v < Views && kart == 0; v++)
            if (s_ScreenFx[v] == fx)
                return Views + v;
        return kart;
    }

    bool HasExtraView(s32 kart) {
        const f32* eye;
        return kart >= Views && kart < 2 * Views && share::ExtraTarget(kart - Views, eye) == kart;
    }
}
