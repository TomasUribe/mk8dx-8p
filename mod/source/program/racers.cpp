#include "racers.hpp"

#include "config.hpp"
#include "game.hpp"
#include "picks.hpp"
#include "select.hpp"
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
        if (!f.drive58 || extra <= 0 || s_Mgr == nullptr || cfg == nullptr)
            return cfg;
        const u8* table = s_Mgr + game::RacerConfigs;
        ptrdiff_t d = cfg - table;
        if (d < 0 || d >= 12 * game::RacerConfigSize || d % game::RacerConfigSize != 0)
            return cfg;
        s32 slot = static_cast<s32>(d / game::RacerConfigSize);
        s32 s = slot - 4;
        if (s < 0 || s >= extra || s >= 4)
            return cfg;
        const picks::Pick* pick = picks::For(s);
        if (!f.copypicks && pick == nullptr)
            return cfg;
        const RacerConfig& cur = *reinterpret_cast<const RacerConfig*>(cfg);
        if (cur.type != 1)
            return cfg;   /* only the CPU slots players 5-8 drive */
        static s32 s_Logged = 0;
        RacerConfig& out = s_Picked[slot];
        out = cur;
        const char* from = "the CPU's";
        const RacerConfig& src = Configs(s_Mgr)[s];
        /* 0x1D and 0x34 are the Mii (412B5C names both "Mii"), whose appearance data the CPU slot doesn't
         * have: copypicks leaves those alone. */
        if (f.copypicks && src.type == 0 && src.character != 0x1D && src.character != 0x34) {
            out.body = src.body;
            out.tire = src.tire;
            out.glider = src.glider;
            out.character = src.character;
            out.variant = src.variant;
            from = "player 1-4's";
        } else if (f.copypicks && src.type == 0 && s_Logged++ < 24) {
            LOG("copypicks (%s): player %d's character %d is a Mii; player %d keeps the CPU's", setter, s + 1,
                src.character, s + 5);
        }
        /* sel58: what players 5-8 picked in the second round of the select screens. */
        const u32* sp = sel::ExtraPick(s);
        if (sp != nullptr) {
            out.body = sp[0];
            out.tire = sp[1];
            out.glider = sp[2];
            out.character = sp[3];
            from = "the select screen's";
        }
        /* The config's p5=..p8= picks win over copypicks; fields they leave out keep the value above. */
        if (pick != nullptr) {
            if (sp == nullptr && pick->character >= 0) out.character = static_cast<u32>(pick->character);   /* the select screen's picks win */
            if (pick->variant >= 0) out.variant = static_cast<u16>(pick->variant);
            if (sp == nullptr && pick->body >= 0) out.body = static_cast<u32>(pick->body);
            if (sp == nullptr && pick->tire >= 0) out.tire = static_cast<u32>(pick->tire);
            if (sp == nullptr && pick->glider >= 0) out.glider = static_cast<u32>(pick->glider);
            if (sp == nullptr) from = "the config's";
        }
        if (s_Logged++ < 24)
            LOG("racer %d (player %d, %s): %s picks: char %d variant %d body %d tire %d glider %d (was char %d)", slot,
                s + 5, setter, from, out.character, out.variant, out.body, out.tire, out.glider, cur.character);
        return reinterpret_cast<const u8*>(&out);
    }
}
