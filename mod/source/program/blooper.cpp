#include "blooper.hpp"

#include <cstring>

#include "config.hpp"
#include "drive58.hpp"
#include "game.hpp"
#include "lib.hpp"
#include "sd_log.hpp"
#include "share.hpp"

namespace mk8p::blooper {
    namespace {
        template<typename T>
        T& At(void* base, ptrdiff_t offset) { return *reinterpret_cast<T*>(static_cast<u8*>(base) + offset); }
        uintptr_t Base() { return exl::util::modules::GetTargetStart(); }
        template<typename F>
        F Fn(uintptr_t offset) { return reinterpret_cast<F>(Base() + offset); }

        struct SafeString { uintptr_t vtable; const char* str; };

        constexpr s32 Extra = 4;
        constexpr ptrdiff_t State = 0x449, Clock = 0x44C;
        constexpr ptrdiff_t Hit = 0x480, Target = 0x48C;   /* u8 per kart: lost its Blooper (277D4) / attacked */
        constexpr u8 Attack = 2;
        constexpr s32 AttackEnd = 0xAF;                    /* 28190 hides its models at this frame of the attack */

        u8* s_Model[Extra] = {};
        u8* s_Anim[Extra] = {};
        s32 s_AttackAnim = -1;
        bool s_On[Extra] = {};
        f32 s_Lift[Extra] = {};
        u8* s_Owner = nullptr;
        u32 s_Idle = 0;
        u64 s_Made = 0;

        void Show(s32 k, bool on) {
            Fn<void (*)(u8*, u32)>(game::ModelViewMask)(s_Model[k], on ? 1u << (4 + k) : 0);
        }

        void Drop() {
            for (s32 k = 0; k < Extra; k++) {
                if (s_On[k] && s_Model[k] != nullptr)
                    Show(k, false);
                s_On[k] = false;
            }
            s_Owner = nullptr;
        }

        /* the animation frame controller: +0x10 rate, +0x20 -> { f32 frame, start, end, pad, f32 (*wrap)(f32, f32, f32, u64), u64 } */
        void SetFrame(u8* anim, f32 rate, f32 add, bool reset) {
            u8* ctl = At<u8*>(anim, 0x40);
            f32* f = At<f32*>(ctl, 0x20);
            if (reset)
                At<f32>(ctl, 0x10) = rate;
            f[0] = At<f32 (*)(f32, f32, f32, u64)>(f, 0x10)(reset ? 0.0f : f[0] + add, f[1], f[2], At<u64>(f, 0x18));
        }

        /* 28D30 for player 5 + k's camera: the model stands where the camera looks, a little lifted while the kart is in the air */
        bool Place(s32 k, u8* kart) {
            u8* layer = share::ExtraLayer(k);
            u8* cam = layer != nullptr ? At<u8*>(layer, 0x68) : nullptr;
            if (cam == nullptr)
                return false;
            f32 m[12];   /* right, up, forward, position */
            Fn<void (*)(u8*, f32*, const void*)>(game::CameraPoint)(cam, m + 9, reinterpret_cast<const void*>(Base() + game::BlooperCameraOffset));
            Fn<void (*)(u8*, f32*)>(game::CameraRight)(cam, m);
            Fn<void (*)(u8*, f32*)>(game::CameraUp)(cam, m + 3);
            Fn<void (*)(f32*, u32, u32, u32, u32)>(game::MakeAxes)(m, 0, 1, 1, 1);
            f32 step = *reinterpret_cast<const f32*>(Base() + ((Fn<u64 (*)(u8*)>(game::KartInAirFx)(kart) & 1) ? game::BlooperLiftUp : game::BlooperLiftDown));
            f32 t = s_Lift[k] + step;
            s_Lift[k] = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            t = s_Lift[k] * 10.0f;
            u8* model = s_Model[k];
            f32* out = &At<f32>(model, 0x50);
            for (s32 r = 0; r < 3; r++) {
                out[r * 4 + 0] = m[r];
                out[r * 4 + 1] = m[3 + r];
                out[r * 4 + 2] = m[6 + r];
                out[r * 4 + 3] = m[9 + r] + m[3 + r] * t - m[6 + r] * t;
            }
            model[0x98] |= 1;
            return true;
        }
    }

    void AfterCreate(u8* item) {
        s32 n = config::g_RequestedPlayers - 4;
        if (n <= 0 || !share::LayersMode())
            return;
        /* the first one of this race's: its models live in the race's heap, like the Blooper's own */
        u64 now;
        asm volatile("mrs %0, cntpct_el0" : "=r"(now));   /* 19.2 MHz */
        bool first = s_Made == 0 || now - s_Made > 3 * 19200000ull;
        s_Made = now;
        if (!first)
            return;
        s_Owner = nullptr;
        std::memset(s_On, 0, sizeof(s_On));
        std::memset(s_Model, 0, sizeof(s_Model));
        for (s32 k = 0; k < n && k < Extra; k++) {
            Fn<void (*)(u8*, const char*, const char*, u8**, u8**, u8*, u32)>(game::ItemLoadModel)(item, "/Item/ItemGesso/ItemGesso.bfres",
                reinterpret_cast<const char*>(Base() + game::BlooperModelName), &s_Model[k], &s_Anim[k], nullptr, 0);
            if (s_Model[k] == nullptr || s_Anim[k] == nullptr) {
                s_Model[k] = nullptr;
                break;
            }
            SafeString name { *reinterpret_cast<uintptr_t*>(Base() + game::SafeStringVtableGot) + 0x10, "Attack" };
            s_AttackAnim = Fn<s32 (*)(u8*, SafeString*)>(game::AnimFind)(s_Anim[k], &name);
            Show(k, false);
        }
        LOG("blooper: models for players 5-%d made (%d %d)", 4 + n, s_Model[0] != nullptr, s_AttackAnim);
    }

    void AfterAttackStart(u8* item) {
        if (s_Model[0] == nullptr || config::g_RequestedPlayers <= 4)
            return;
        Drop();
        for (s32 k = 0; k < config::g_RequestedPlayers - 4 && k < Extra; k++) {
            s32 kart = drive::ExtraKart(k);
            if (s_Model[k] == nullptr || kart < 0 || kart >= 12 || item[Target + kart] == 0)
                continue;
            u8* model = s_Model[k];
            model[0x98] |= 1;
            for (s32 i = 0; i < 3; i++)
                At<f32>(model, 0x80 + 4 * i) = 1.0f;
            Fn<void (*)(u8*, u32, s32, u32, u32)>(game::AnimPlay)(s_Anim[k], 0, s_AttackAnim, 0, 0);
            SetFrame(s_Anim[k], 1.0f, 0.0f, true);
            s_Lift[k] = 0.0f;
            s_On[k] = true;
            s_Owner = item;
            LOG("blooper: goes for player %d", 5 + k);
        }
    }

    void AfterCalc(u8* item) {
        if (item != s_Owner)
            return;
        s_Idle = 0;
        if (item[State] != Attack || At<s32>(item, Clock) >= AttackEnd - 1) {
            Drop();
            return;
        }
        for (s32 k = 0; k < Extra; k++) {
            if (!s_On[k])
                continue;
            s32 kart = drive::ExtraKart(k);
            u8* obj = Fn<u8* (*)(u8*, s32)>(game::ItemKart)(item, kart);
            bool gone = obj == nullptr || (Fn<u64 (*)(u8*)>(game::KartHidden)(obj) & 1) != 0 || item[Hit + kart] != 0;
            bool shown = !gone && Place(k, obj);
            Show(k, shown);
            SetFrame(s_Anim[k], 1.0f, 1.0f, false);
            Fn<void (*)(u8*, u32)>(game::ModelCalcAnim)(s_Model[k], 3);
            Fn<void (*)(u8*)>(game::ModelCalcMatrix)(s_Model[k]);
        }
    }

    void RaceFrame(bool newRace) {
        if (newRace) {   /* the last race was left with ink on the screens: its models are gone, nothing to hide (this race's start hidden) */
            s_Owner = nullptr;
            std::memset(s_On, 0, sizeof(s_On));
        }
        if (s_Owner != nullptr && ++s_Idle > 10)
            Drop();
    }
}
