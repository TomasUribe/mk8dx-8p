#include "sounds.hpp"

#include "config.hpp"
#include "game.hpp"
#include "lib.hpp"
#include "sd_log.hpp"
#include "share.hpp"

namespace mk8p::sounds {
    void* g_SoloUser = nullptr;
    namespace {
        template<typename T>
        T& At(void* base, ptrdiff_t offset) { return *reinterpret_cast<T*>(static_cast<u8*>(base) + offset); }

        constexpr s32 FirstKart = 4, Extra = 4;
        constexpr ptrdiff_t Kart = 0x1624, Position = 0x38, Listeners = 0x68;
        constexpr ptrdiff_t ListenerCount = 0x6C, ListenerSize = 0x140, ListenerMatrix = 0x90, ListenerPos = 0xC0;
        constexpr ptrdiff_t MgrViews = 0x10C, MgrKarts = 0x50;   /* its list of karts: node +8 the next, +0x10 the kart's sound */
        constexpr ptrdiff_t View = 0x1628;   /* the listener that is this kart's own, -1 none */
        /* set by the sound listener that follows the kart (76DFC): always all of its sounds, and those only its own player hears (tricks, the rescue ...) */
        constexpr ptrdiff_t Watched = 0x1641;

        f32 Dot(const f32* a, const f32* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
        void Cross(const f32* a, const f32* b, f32* o) {
            o[0] = a[1] * b[2] - a[2] * b[1];
            o[1] = a[2] * b[0] - a[0] * b[2];
            o[2] = a[0] * b[1] - a[1] * b[0];
        }
        bool Unit(f32* v) {
            f32 n = Dot(v, v);
            if (!(n > 1e-6f))
                return false;
            f32 inv = 1.0f / __builtin_sqrtf(n);
            for (s32 i = 0; i < 3; i++)
                v[i] *= inv;
            return true;
        }
    }

    /* sndprobe: where the game's listener is, seen by its player's camera, and how both see the kart */
    static void ProbeListener(u8* sound, s32 kart) {
        static u32 s_N = 0;
        const f32* c = kart >= 0 && kart < 4 ? share::ViewCamera(kart) : nullptr;
        u8* list = At<u8*>(sound, Listeners);
        if (c == nullptr || list == nullptr || s_N++ % 401 != 0)
            return;
        u8* l = list + kart * ListenerSize;
        const f32* m = &At<f32>(l, ListenerMatrix);
        const f32* at = &At<f32>(l, ListenerPos);
        const f32* p = &At<f32>(sound, Position);
        auto d = [](f32 v) { return static_cast<s32>(v * 100.0f); };
        LOG("sndprobe: kart %d %d %d %d | eye %d %d %d at %d %d %d | listener %d %d %d matrix %d %d %d %d, %d %d %d %d, %d %d %d %d", kart, d(p[0]), d(p[1]), d(p[2]), d(c[0]), d(c[1]), d(c[2]),
            d(c[3]), d(c[4]), d(c[5]), d(at[0]), d(at[1]), d(at[2]), d(m[0]), d(m[1]), d(m[2]), d(m[3]), d(m[4]), d(m[5]), d(m[6]), d(m[7]), d(m[8]), d(m[9]), d(m[10]), d(m[11]));
    }

    void AfterPosition(u8* sound) {
        s32 kart = At<s32>(sound, Kart), slot = kart - FirstKart;
        if (config::Get().sndprobe)
            ProbeListener(sound, kart);
        if (config::Get().sndsolo == kart && At<u8*>(sound, 0x50) != nullptr)
            g_SoloUser = At<u8*>(sound, 0x50) + 0x148;   /* what the sounds start with (sndlog) */
        const f32* eye;   /* position, look-at point, up */
        if (slot < 0 || slot >= Extra || share::ExtraTarget(slot, eye) != kart)
            return;
        u8* list = At<u8*>(sound, Listeners);
        s32 count = list != nullptr ? At<s32>(list, ListenerCount) : 0;
        if (count < 1 || count > 4)
            return;
        /* the kart as its own camera sees it: x to the right, y up, z towards the viewer */
        f32 back[3] = { eye[0] - eye[3], eye[1] - eye[4], eye[2] - eye[5] }, right[3], up[3];
        if (!Unit(back))
            return;
        Cross(eye + 6, back, right);
        if (!Unit(right))
            return;
        Cross(back, right, up);
        f32* p = &At<f32>(sound, Position);
        f32 d[3] = { p[0] - eye[3], p[1] - eye[4], p[2] - eye[5] };   /* the game's listeners are where the cameras look at, turned like them */
        f32 seen[3] = { Dot(d, right), Dot(d, up), Dot(d, back) };
        /* and the place the listener has there */
        u8* l = list + (slot % count) * ListenerSize;
        const f32* m = &At<f32>(l, ListenerMatrix);
        const f32* at = &At<f32>(l, ListenerPos);
        for (s32 i = 0; i < 3; i++)
            p[i] = at[i] + seen[0] * m[i] + seen[1] * m[4 + i] + seen[2] * m[8 + i];
        sound[Watched] = 1;
        static bool s_Told[Extra] = {};
        if (!s_Told[slot]) {
            s_Told[slot] = true;
            LOG("sound58: player %d hears kart[%d] through listener %d of %d, %d away", 5 + slot, kart, slot % count + 1, count,
                static_cast<s32>(__builtin_sqrtf(Dot(seen, seen))));
        }
    }

    /* as many karts with all their sounds as there are players (the game: at least the listeners') */
    void AfterViews(u8* mgr) {
        const f32* eye;
        for (s32 k = 0; k < Extra; k++)
            if (share::ExtraTarget(k, eye) == FirstKart + k)
                At<s32>(mgr, MgrViews)++;
        /* their listener: the one AfterPosition puts them in front of */
        for (u8* n = At<u8*>(mgr, MgrKarts + 8); n != nullptr && n != mgr + MgrKarts; n = At<u8*>(n, 8)) {
            u8* sound = At<u8*>(n, 0x10);
            s32 kart = At<s32>(sound, Kart), slot = kart - FirstKart;
            u8* list = At<u8*>(sound, Listeners);
            s32 count = list != nullptr ? At<s32>(list, ListenerCount) : 0;
            if (slot >= 0 && slot < Extra && count >= 1 && count <= 4 && share::ExtraTarget(slot, eye) == kart)
                At<s32>(sound, View) = slot % count;
        }
    }
}
