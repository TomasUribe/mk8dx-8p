#include "racers.hpp"

#include "config.hpp"
#include "game.hpp"
#include "sd_log.hpp"
#include "lib.hpp"

namespace mk8p::racers {
    namespace {
        template<typename T>
        T& At(u8* p, ptrdiff_t off) { return *reinterpret_cast<T*>(p + off); }

        /* RacerConfig, 0x1C bytes, as copied by the racer config setters (892080 / 8920EC). */
        struct RacerConfig {
            u32 body, tire, glider, character;
            u16 variant;
            u16 pad;
            u32 type;   /* 0 human, 1 CPU */
            u32 extra;
        };
        static_assert(sizeof(RacerConfig) == game::RacerConfigSize);

        RacerConfig* Configs(u8* mgr) { return reinterpret_cast<RacerConfig*>(mgr + game::RacerConfigs); }

        bool AppliesConfigs(s32 phase) {
            if (phase < 1 || phase > 12)
                return false;
            return (game::RacerLoadPhaseFlags[phase - 1] & 0x4) != 0;
        }

        /* The racer manager (a singleton, sys+0x808), seen by the load step before it calls the setters. */
        u8* s_Mgr = nullptr;
        /* Substituted configs handed to the setters, one per slot (same content on every call). */
        RacerConfig s_Picked[12];
    }

    void BeforeLoadPhase(u8* mgr, s32 phase) {
        s_Mgr = mgr;
        if (!AppliesConfigs(phase) || !config::Get().racerprobe)
            return;
        static s32 s_Logged = 0;
        if (s_Logged++ >= 16)
            return;
        RacerConfig* cfg = Configs(mgr);
        LOG("racer configs (load phase %d):", phase);
        for (s32 i = 0; i < 12; i++) {
            const RacerConfig& c = cfg[i];
            LOG("  racer %2d: id=%d char=%d body=%d tire=%d glider=%d variant=%x type=%d extra=%d", i,
                At<s32>(mgr, game::RacerIdMap + i * 4), c.character, c.body, c.tire, c.glider, c.variant, c.type, c.extra);
        }
    }

    /*
     * Run 7: copying players 1-4's picks into the table before the load step did not stick (racer 5 was
     * still the CPU's when logged ~60 ms later), so the copy now happens where the configs are consumed:
     * the load step calls the setters with cfg = &configs[slot].
     */
    const u8* ConfigForSetter(const u8* cfg, const char* setter) {
        const auto& f = config::Get();
        s32 extra = config::g_RequestedPlayers - 4;
        if (!f.copypicks || !f.drive58 || extra <= 0 || s_Mgr == nullptr || cfg == nullptr)
            return cfg;
        const u8* table = s_Mgr + game::RacerConfigs;
        ptrdiff_t d = cfg - table;
        if (d < 0 || d >= 12 * game::RacerConfigSize || d % game::RacerConfigSize != 0)
            return cfg;
        s32 slot = static_cast<s32>(d / game::RacerConfigSize);
        s32 s = slot - 4;
        if (s < 0 || s >= extra || s >= 4)
            return cfg;
        const RacerConfig& src = Configs(s_Mgr)[s];
        const RacerConfig& cur = *reinterpret_cast<const RacerConfig*>(cfg);
        if (src.type != 0 || cur.type != 1)
            return cfg;   /* only human -> CPU slots, as seen in the probe */
        static s32 s_Logged = 0;
        /* 0x1D and 0x34 are special-cased at kart creation (16DEF4); one is likely the Mii, whose appearance
         * data the CPU slot doesn't have. Leave those alone for now. */
        if (src.character == 0x1D || src.character == 0x34) {
            if (s_Logged++ < 24)
                LOG("copypicks (%s): player %d's character %d is special (Mii?); player %d keeps the CPU's", setter,
                    s + 1, src.character, s + 5);
            return cfg;
        }
        RacerConfig& out = s_Picked[slot];
        out = cur;
        out.body = src.body;
        out.tire = src.tire;
        out.glider = src.glider;
        out.character = src.character;
        out.variant = src.variant;
        if (s_Logged++ < 24)
            LOG("copypicks (%s): racer %d gets player %d's picks: char %d body %d tire %d glider %d (was char %d)", setter,
                slot, s + 1, out.character, out.body, out.tire, out.glider, cur.character);
        return reinterpret_cast<const u8*>(&out);
    }
}
