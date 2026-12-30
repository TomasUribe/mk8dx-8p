#include "sounds.hpp"

#include <atomic>
#include <cstdio>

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

    constexpr s32 Karts = 8;
    static void* s_User[Karts] = {};
    static std::atomic<u32> s_Asked[Karts], s_Got[Karts];
    static std::atomic<u32> s_Drops, s_Refused, s_Updates;
    static std::atomic<s32> s_MostVoices, s_DropLow{ 999 }, s_DropHigh{ -1 };

    void Started(void* user, bool sounding) {
        for (s32 k = 0; k < Karts; k++)
            if (user != nullptr && user == s_User[k]) {
                s_Asked[k]++;
                if (sounding)
                    s_Got[k]++;
                return;
            }
    }

    void VoiceRefused() { s_Refused++; }

    void VoicesUpdated(u8* voices, void (*orig)(u8*, u32), u32 arg) {   /* on the sound thread */
        s32 n = At<s32>(voices, 0x10);
        static bool s_Was[96];
        bool all = n <= 96;
        for (s32 i = 0; all && i < n; i++)
            s_Was[i] = At<u8**>(voices, 8)[i][0x28] != 0;
        orig(voices, arg);
        s_Updates++;
        if (n > s_MostVoices)
            s_MostVoices = n;
        s32 drops = At<s32>(voices, 0x24);
        if (drops <= 0)
            return;
        s_Drops += static_cast<u32>(drops);
        for (s32 i = 0; all && i < n; i++) {
            u8* v = At<u8**>(voices, 8)[i];
            if (!s_Was[i] || v[0x28] != 0)
                continue;
            s32 prio = At<s32>(v, 0xA4);
            if (prio < s_DropLow)
                s_DropLow = prio;
            if (prio > s_DropHigh)
                s_DropHigh = prio;
        }
    }

    void Report(u8* mgr) {
        static u32 s_Calc = 0, s_Told = 0;
        static u8* s_Mgr = nullptr;
        if (mgr != s_Mgr) {
            s_Mgr = mgr;
            s_Calc = s_Told = 0;
        }
        bool probe = config::Get().sndprobe;   /* any number of players, more often, no end */
        if ((config::g_RequestedPlayers <= 4 && !probe) || ++s_Calc % (probe ? 240 : 900) != 0 || (s_Told >= 12 && !probe))
            return;
        s_Told++;
        static char buf[900];
        s32 p = std::snprintf(buf, sizeof(buf), "voices at most %d, refused %u, dropped %u (priority %d to %d) in %u updates; budget %d, listeners %d;", s_MostVoices.load(), s_Refused.load(),
            s_Drops.load(), s_DropLow.load(), s_DropHigh.load(), s_Updates.load(), At<s32>(mgr, 0x110), At<s32>(mgr, MgrViews));
        for (ptrdiff_t list : { 0x50, 0x70, 0x88 })
            for (u8* n = At<u8*>(mgr, list + 8); n != nullptr && n != mgr + list && p < 700; n = At<u8*>(n, 8)) {
                u8* k = At<u8*>(n, 0x10);
                s32 kart = At<s32>(k, Kart);
                if (kart != 0 && !(probe && kart > 0 && kart < FirstKart) && (kart < FirstKart || kart >= FirstKart + static_cast<s32>(config::g_RequestedPlayers) - 4))
                    continue;
                p += std::snprintf(buf + p, sizeof(buf) - p, " [kart %d listener %d watched %d quiet %d away %d started %u of %u]", kart, At<s32>(k, View), k[Watched], k[0x16F4],
                    static_cast<s32>(__builtin_sqrtf(At<f32>(k, 0x10C))), s_Got[kart].exchange(0), s_Asked[kart].exchange(0));
            }
        LOG("sounds: %s", buf);
        /* the listeners themselves: what mutes a kart's sounds (BC09C, BB574) */
        u8* first = At<u8*>(mgr, MgrKarts + 8);
        if (first == nullptr || first == mgr + MgrKarts)
            first = At<u8*>(mgr, 0x70 + 8) != mgr + 0x70 ? At<u8*>(mgr, 0x70 + 8) : nullptr;
        u8* l = first != nullptr ? At<u8*>(At<u8*>(first, 0x10), Listeners) : nullptr;
        if (l == nullptr)
            return;
        p = std::snprintf(buf, sizeof(buf), "%d, flags %d %d %d %d;", At<s32>(l, ListenerCount), l[0x608], l[0x609], l[0x60A], l[0x60B]);
        for (s32 i = 0; i < 4; i++) {
            u8* e = l + i * ListenerSize;
            p += std::snprintf(buf + p, sizeof(buf) - p, " [kart %d volume %.2f x %.2f, flags %d %d %d %d]", At<s32>(e, 0x170), At<f32>(e, 0x180), At<f32>(e, 0x1C0), e[0x1C8], e[0x1C9],
                e[0x1CB], e[0x1CC]);
        }
        LOG("sounds: listeners %s", buf);
        s_MostVoices = 0;
        s_Refused = s_Drops = s_Updates = 0;
        s_DropLow = 999;
        s_DropHigh = -1;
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

    constexpr ptrdiff_t ListenerKart = 0x170, ListenerMuted = 0x1CB;
    static s32 s_KeptOn = -1;   /* the kart whose listener should have faded out */
    static u32 s_KeptFrames = 0;
    static void (*s_Mute)(u8*, s32, u32) = nullptr;

    static bool Racing58(s32 slot) {
        const f32* eye;
        return share::ExtraTarget(slot, eye) == FirstKart + slot && !share::Finished(FirstKart + slot);
    }

    /* the listener player 5 + slot is heard through: slot's own, or the next one whose player is not through; -1: none is on */
    static s32 ListenerFor(u8* list, s32 slot, s32 count) {
        for (s32 i = 0; i < count; i++) {
            s32 at = (slot + i) % count;
            if (list[at * ListenerSize + ListenerMuted] == 0)
                return at;
        }
        return -1;
    }

    void MuteListener(u8* list, s32 kart, u32 frames, void (*orig)(u8*, s32, u32)) {
        s32 count = list != nullptr ? At<s32>(list, ListenerCount) : 0, on = 0, mine = -1;
        for (s32 i = 0; i < count && i < 4; i++) {
            on += list[i * ListenerSize + ListenerMuted] == 0;
            if (At<s32>(list + i * ListenerSize, ListenerKart) == kart)
                mine = i;
        }
        if (mine < 0) {   /* players 5-8 have none of their own */
            LOG("sound58: player %d is through", kart + 1);
            orig(list, kart, frames);
            return;
        }
        bool racing = false;
        for (s32 k = 0; k < Extra; k++)
            racing |= Racing58(k);
        bool keep = racing && on <= 1 && list[mine * ListenerSize + ListenerMuted] == 0;
        LOG("sound58: player %d is through: listener %d %s", kart + 1, mine + 1, keep ? "stays on for players 5-8" : "fades out");
        if (keep) {
            s_KeptOn = kart;
            s_KeptFrames = frames;
            s_Mute = orig;
        } else {
            orig(list, kart, frames);
        }
    }

    void AfterPosition(u8* sound) {
        s32 kart = At<s32>(sound, Kart), slot = kart - FirstKart;
        if (config::Get().sndprobe)
            ProbeListener(sound, kart);
        if (config::Get().sndsolo == kart && At<u8*>(sound, 0x50) != nullptr)
            g_SoloUser = At<u8*>(sound, 0x50) + 0x148;   /* what the sounds start with (sndlog) */
        if (kart >= 0 && kart < Karts && At<u8*>(sound, 0x50) != nullptr) {
            void* user = At<u8*>(sound, 0x50) + 0x148;
            if (config::Get().sndlog && user != s_User[kart])
                LOG("snd: %p is kart %d's", user, kart);
            s_User[kart] = user;
        }
        if (kart >= 0 && kart == s_KeptOn && At<u8*>(sound, Listeners) != nullptr) {
            bool racing = false;
            for (s32 k = 0; k < Extra; k++)
                racing |= Racing58(k);
            if (!racing) {
                if (share::Finished(kart)) {   /* (not a race that was left early) */
                    LOG("sound58: players 5-8 are through: player %d's listener fades out", kart + 1);
                    s_Mute(At<u8*>(sound, Listeners), kart, s_KeptFrames);
                }
                s_KeptOn = -1;
            }
        }
        const f32* eye;   /* position, look-at point, up */
        if (slot < 0 || slot >= Extra || share::ExtraTarget(slot, eye) != kart)
            return;
        u8* list = At<u8*>(sound, Listeners);
        s32 count = list != nullptr ? At<s32>(list, ListenerCount) : 0;
        if (count < 1 || count > 4)
            return;
        s32 heard = Racing58(slot) ? ListenerFor(list, slot, count) : -1;
        if (heard < 0) {   /* through: where it really is, as the game does with players 1-4's */
            sound[Watched] = 0;
            return;
        }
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
        u8* l = list + heard * ListenerSize;
        const f32* m = &At<f32>(l, ListenerMatrix);
        const f32* at = &At<f32>(l, ListenerPos);
        for (s32 i = 0; i < 3; i++)
            p[i] = at[i] + seen[0] * m[i] + seen[1] * m[4 + i] + seen[2] * m[8 + i];
        sound[Watched] = 1;
        static s32 s_Told[Extra] = { -1, -1, -1, -1 };
        if (s_Told[slot] != heard) {
            s_Told[slot] = heard;
            LOG("sound58: player %d hears kart[%d] through listener %d of %d, %d away", 5 + slot, kart, heard + 1, count,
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
                At<s32>(sound, View) = Racing58(slot) ? ListenerFor(list, slot, count) : -1;
        }
    }
}
