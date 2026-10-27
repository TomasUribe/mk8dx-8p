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
        static_assert(sizeof(RacerConfig) == 0x1C);

        RacerConfig* Configs(u8* mgr) { return reinterpret_cast<RacerConfig*>(mgr + game::RacerConfigs); }

        bool AppliesConfigs(s32 phase) {
            if (phase < 1 || phase > 12)
                return false;
            return (game::RacerLoadPhaseFlags[phase - 1] & 0x4) != 0;
        }
    }

    void BeforeLoadPhase(u8* mgr, s32 phase) {
        if (!AppliesConfigs(phase))
            return;
        const auto& f = config::Get();
        RacerConfig* cfg = Configs(mgr);
        s32 extra = config::g_RequestedPlayers - 4;

        if (f.copypicks && f.drive58 && extra > 0) {
            for (s32 s = 0; s < extra && s < 4; s++) {
                RacerConfig& src = cfg[s];
                RacerConfig& dst = cfg[4 + s];
                if (src.type != 0 || dst.type != 1)
                    continue;   /* only human -> CPU slots, as seen in the probe */
                /* 0x1D and 0x34 are special-cased at kart creation (16DEF4); one is likely the Mii,
                 * whose appearance data the CPU slot doesn't have. Leave those alone for now. */
                if (src.character == 0x1D || src.character == 0x34) {
                    static bool s_Warned = false;
                    if (!s_Warned) {
                        s_Warned = true;
                        LOG("copypicks: player %d's character %d is special (Mii?); player %d keeps the CPU's", s + 1,
                            src.character, s + 5);
                    }
                    continue;
                }
                dst.body = src.body;
                dst.tire = src.tire;
                dst.glider = src.glider;
                dst.character = src.character;
                dst.variant = src.variant;
            }
        }

        if (f.racerprobe) {
            static s32 s_Logged = 0;
            if (s_Logged++ < 16) {
                LOG("racer configs (load phase %d):", phase);
                for (s32 i = 0; i < 12; i++) {
                    const RacerConfig& c = cfg[i];
                    LOG("  racer %2d: id=%d char=%d body=%d tire=%d glider=%d variant=%x type=%d extra=%d", i,
                        At<s32>(mgr, game::RacerIdMap + i * 4), c.character, c.body, c.tire, c.glider, c.variant, c.type,
                        c.extra);
                }
            }
        }
    }
}
