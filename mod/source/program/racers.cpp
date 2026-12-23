#include "racers.hpp"

#include <cstdio>

#include "config.hpp"
#include "hwtest.hpp"
#include "selscreen.hpp"
#include "game.hpp"
#include "picks.hpp"
#include "pause.hpp"
#include "select.hpp"
#include "share.hpp"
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
        bool s_HavePick[12] = {};
        /* English character names (the racer entries' +0x1A0, when no other entry has the picked character to copy from) */
        constexpr const char* Names[] = {
            "Mario", "Luigi", "Peach", "Daisy", "Yoshi",
            "Toad", "Toadette", "Koopa Troopa", "Bowser", "Donkey Kong",
            "Wario", "Waluigi", "Rosalina", "Metal Mario", "Pink Gold Peach",
            "Lakitu", "Shy Guy", "Baby Mario", "Baby Luigi", "Baby Peach",
            "Baby Daisy", "Baby Rosalina", "Larry", "Lemmy", "Wendy",
            "Ludwig", "Iggy", "Roy", "Morton", "Mii",
            "Tanooki Mario", "Link", "Villager", "Isabelle", "Cat Peach",
            "Dry Bowser", "Villager", "Gold Mario", "Dry Bones", "Bowser Jr.",
            "King Boo", "Inkling Girl", "Inkling Boy", "Link", "Birdo",
            "Kamek", "Petey Piranha", "Wiggler", "Diddy Kong", "Funky Kong",
            "Peachette", "Pauline", "Mii",
        };

    }

    void BeforeRaceCount(u8* setup) {
        sel::OnRaceSetup();
        hwtest::OnRaceSetup();
        const RacerConfig* r = reinterpret_cast<const RacerConfig*>(setup + game::RaceInfoRacers);
        s32 n = 0;
        while (n < 12 && r[n].type != 4)
            n++;
        LOG("race setup: mode %d, course %d, %s, %d racers, %d players picked", At<s32>(setup, game::RaceInfoKind), At<s32>(setup, 0x1A0),
            setup[0x27] != 0 ? "teams" : "no teams", n, config::g_RequestedPlayers);
    }

    void BeforePlayersCommit(u8* players) {
        s32 want = config::g_RequestedPlayers;
        if (!config::Get().drive58 || want <= 4 || want > 8 || players == nullptr || At<u32>(players, 0x50) < 8)
            return;
        uintptr_t base = exl::util::modules::GetTargetStart();
        u8** list = At<u8**>(players, 0x58);
        auto pick = [&](s32 i) -> RacerConfig& { return At<RacerConfig>(list[i], game::EntryPick); };
        auto racing = [&](s32 i) {   /* 869A14's own test */
            const RacerConfig& c = pick(i);
            return At<s32>(list[i], game::EntryState) != 2 && c.character != ~0u && c.body != ~0u && c.tire != ~0u && c.glider != ~0u && c.type != 4 &&
                   list[i][game::EntryDisabled] == 0;
        };
        s32 team[2] = {};
        for (s32 i = 0; i < 4; i++) {
            if (!racing(i))
                return;   /* players 1-4 haven't picked yet: not a race of theirs */
            if (pick(i).extra < 2)
                team[pick(i).extra]++;
        }
        for (s32 i = 4; i < want; i++) {
            if (!racing(i)) {
                s32 cpu = 1;
                reinterpret_cast<void (*)(u8*, const s32*)>(base + game::PlayerSetState)(list[i], &cpu);
                reinterpret_cast<void (*)(u8*)>(base + game::PlayerClearLocal)(list[i]);
                pick(i) = pick(i - 4);
                reinterpret_cast<void (*)(u8*, bool)>(base + game::PlayerDisable)(list[i], false);
                pick(i).type = 1;
                if (pick(i).extra < 2)   /* team race: the smaller team */
                    pick(i).extra = team[0] <= team[1] ? 0 : 1;
                LOG("no CPU racer for player %d (No COM): added, racer slot %d, team %u", i + 1, At<s32>(list[i], 0x230), pick(i).extra);
            }
            if (pick(i).extra < 2)
                team[pick(i).extra]++;
        }
    }

    /*
     * What podium kart 4 + s shows: player 5 + s's pick, or, for a kart without a player (never shown), a fixed one. That kart
     * needs a record of its own, too: built from racer s's it kept using files that racer s's second change of character gives back
     * (use after free in 69D5F4, emulator, seen with 6 and with 4 players changing characters)
     * The menu has its 8 karts with any player count, so this runs with 1-4 players, too.
     */
    bool PodiumPick(s32 s, u32& chara, u32& body, u32& tire, u32& glider) {
        if (s < config::g_RequestedPlayers - 4)
            return selscreen::BPick(s, chara, body, tire, glider);
        chara = body = tire = glider = 0;
        return true;
    }

    /*
     * Character screen with 5-8 players: give back the files of the sets no kart uses. Each racer has two records, the kart's current one and
     * the one before, which keeps its files until the racer's next load. The files live in a fixed number of slots (5 MB a character, 5.2 MB a
     * body and character), enough for the game's 4 karts x 2; 8 players with a character and body each need up to 16. When they ran out a kart was
     * built without its body (null model, crash in 68E9F4). An idle kart (state 3) has torn its old set down (16E8D4, states 7-10).
     */
    static void FreeSpareRecords(u8* mgr) {
        auto record = [&](s32 k, bool spare) {
            u8* r = mgr + k * 0x20;
            return At<u8*>(r, 0x160 + ((At<s32>(r, 0x170) == 1) != spare ? 8 : 0));
        };
        auto loaded = [](u8* rec) { return rec != nullptr && At<u8*>(rec, 0xD38) != nullptr && rec[0xD60] != 0; };
        for (s32 k = 0; k < 8; k++) {
            if (!share::MenuKartIdle(k) || !loaded(record(k, false)) || !loaded(record(k, true)))
                continue;
            if (k < 4 && !loaded(record(k + 4, false)))
                continue;   /* kart k + 4 is still built from racer k's files */
            reinterpret_cast<void (*)(u8*)>(exl::util::modules::GetTargetStart() + 0x892018)(record(k, true));
        }
    }

    void BeforeLoadPhase(u8* mgr, s32 phase) {
        s_Mgr = mgr;
        if (config::Get().stateprobe) {   /* for a GDB watch on player 1's controller (smart steering at +0x394) before a race loads */
            u8* c0 = reinterpret_cast<u8* (*)(s32)>(exl::util::modules::GetTargetStart() + 0x8ACF3C)(0);
            u8* pm = reinterpret_cast<u8* (*)()>(exl::util::modules::GetTargetStart() + game::RacerEntries)();
            u8* p0 = pm != nullptr && At<u8**>(pm, 0x58) != nullptr ? At<u8**>(pm, 0x58)[0] : nullptr;
            u8* pc = p0 != nullptr ? At<u8*>(p0, 0x200) : nullptr;
            LOG("stateprobe: load phase %d, controller 0 at %p, player 0 at %p (motion %d), its controller at %p", phase, c0, p0, p0 ? p0[0x208] : -1, pc);
        }
        /*
         * podium8chars: on the 8-player character screen racers 4-7 (their own records, see main.cpp's director init) get players 5-8's
         * current picks and an id, so the load step fills their records too; the menu director's own filter / swap / load callbacks then
         * reload karts 4-7 like players 1-4's (share.cpp asks for the step and sets the kart waiting).
         * Step 5 loads one kart (88259C's mask; the other racers' ids are -1), so only the racer whose kart waits joins it.
         */
        if (config::Get().podium8chars && AppliesConfigs(phase) && (sel::SelectUp() || sel::KartsUp())) {
            /* 88259C sends the step first and fills in its racers after it, then sets +0x5048, which the step itself waits for */
            for (s32 i = 0; i < 2000 && *reinterpret_cast<volatile u8*>(mgr + 0x5048) == 0; i++)
                svcSleepThread(100000);
            FreeSpareRecords(mgr);
            RacerConfig* cfg = Configs(mgr);
            for (s32 s = 0; s < 4; s++) {
                if (phase == 5 ? !share::MenuKartWaiting(4 + s) : s >= config::g_RequestedPlayers - 4)
                    continue;
                u32 chara, body, tire, glider;
                if (!PodiumPick(s, chara, body, tire, glider))
                    continue;
                RacerConfig& c = cfg[4 + s];
                c.character = chara;
                c.body = body < 0x100 ? body : cfg[0].body;
                c.tire = tire < 0x100 ? tire : cfg[0].tire;
                c.glider = glider < 0x100 ? glider : 0;
                c.variant = selscreen::BColour(s, chara);
                c.type = 0;
                c.extra = 0;
                At<s32>(mgr, game::RacerIdMap + (4 + s) * 4) = 4 + s;
            }
        }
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

    static bool IsMii(u32 character) { return character == 0x1D || character == 0x34; }

    static const u8* UserMii() {
        u8* user = reinterpret_cast<u8* (*)()>(exl::util::modules::GetTargetStart() + game::UserInfo)();
        u8* own = user != nullptr ? At<u8*>(user, 0x488) : nullptr;
        return own != nullptr && (At<u32>(own, 0x7C) & 0x10) != 0 ? own + 0x18 : nullptr;
    }

    static bool GiveMii(u8* entry) {
        const u8* mii = UserMii();
        if (mii == nullptr)
            return false;
        std::memcpy(entry + game::EntryMii, mii, game::MiiSize);
        At<s32>(entry, game::EntryMiiKind) = 1;
        return true;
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
        s_HavePick[slot] = true;
        out = cur;
        const char* from = "the CPU's";
        const RacerConfig& src = Configs(s_Mgr)[s];
        /* 0x1D and 0x34 are the Mii (412B5C names both "Mii"): only when there is one to give */
        bool mii = UserMii() != nullptr;
        if (f.copypicks && src.type == 0 && (mii || !IsMii(src.character))) {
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
            if (!IsMii(sp[3]))
                out.variant = static_cast<u16>(sp[4]);
            from = "the select screen's";
            if (IsMii(sp[3]) && !mii) {
                out.character = cur.character;
                out.variant = cur.variant;
                if (s_Logged < 24)
                    LOG("racer %d (player %d): picked a Mii, but the user has none; keeps character %d", slot, s + 5, cur.character);
            }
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
        /* The racer manager's own table too: the racer entries the results show are rebuilt from it after the race (run 7: rows 5-8
         * still had the CPUs' characters with only the setters' copy and the entries patched) */
        {
            RacerConfig& t = Configs(s_Mgr)[slot];
            t.body = out.body;
            t.tire = out.tire;
            t.glider = out.glider;
            t.character = out.character;
            t.variant = out.variant;
        }
        /* The UI (results, standings, map icons) reads the racers from the race infos (86F7BC / 86F7D4, +0x30: the same 0x1C
         * records), which still name the CPU's character: give them the picks too (type and extra stay the CPU's). */
        for (u32 site : { game::RaceInfoCur, game::RaceInfoUi }) {
            u8* info = reinterpret_cast<u8* (*)()>(exl::util::modules::GetTargetStart() + site)();
            if (info == nullptr)
                continue;
            RacerConfig& r = reinterpret_cast<RacerConfig*>(info + game::RaceInfoRacers)[slot];
            if (r.character != out.character && s_Logged < 24)
                LOG("racer %d: race info %x had char %d body %d (type %d), now %d", slot, site, r.character, r.body, r.type, out.character);
            r.body = out.body;
            r.tire = out.tire;
            r.glider = out.glider;
            r.character = out.character;
            r.variant = out.variant;
        }
        SyncEntries();   /* now, not only per race frame: the results rows take their icons at race load (run k: 0.1 s before the first race frame) */
        if (s_Logged++ < 24)
            LOG("racer %d (player %d, %s): %s picks: char %d variant %d body %d tire %d glider %d (was char %d)", slot,
                s + 5, setter, from, out.character, out.variant, out.body, out.tire, out.glider, cur.character);
        return reinterpret_cast<const u8*>(&out);
    }

    bool MiiMissing(u32 character) { return IsMii(character) && UserMii() == nullptr; }

    u8* DriverMii(s32 kart, u8* entry) {
        if (entry != nullptr && At<s32>(entry, game::EntryMiiKind) == 1)
            return entry;
        /* the character screen's karts 5-8 have no racer entry: the game would read its Mii from address 0 */
        alignas(8) static u8 s_Menu[game::EntryMii + game::MiiSize];
        u8* e = entry != nullptr ? entry : s_Menu;
        bool given = GiveMii(e);
        if (!given) {   /* a blank Mii rather than a read from address 0 */
            e = s_Menu;
            At<s32>(e, game::EntryMiiKind) = 1;
        }
        LOG("kart %d: a Mii driver without a Mii (%s): %s", kart, entry != nullptr ? "racer entry" : "no racer entry",
            given ? "gets the user's" : "the user has none");
        return e;
    }

    void SyncEntries() {
        const auto& f = config::Get();
        s32 extra = config::g_RequestedPlayers - 4;
        if (!f.drive58 || extra <= 0)
            return;
        u8* list = reinterpret_cast<u8* (*)()>(exl::util::modules::GetTargetStart() + game::RacerEntries)();
        if (list == nullptr)
            return;
        u32 n = At<u32>(list, 0x50);
        for (s32 s = 0; s < extra && s < 4; s++) {
            u32 slot = static_cast<u32>(4 + s);
            const RacerConfig& pick = s_Picked[slot];
            if (slot >= n || !s_HavePick[slot])
                continue;
            u8* e = At<u8**>(list, 0x58)[slot];
            if (e == nullptr || At<u32>(e, game::EntryKart) != slot)
                continue;
            /* players 5-8's assists (pause58 menu / L R, assist58) on their Player objects, where the game keeps players 1-4's (+0x20C smart
             * steering, +0x209 auto-accelerate: the driver unit setup 1728A0 reads both; +0x208 motion steering, see motion.cpp) */
            e[0x208] = pause::MotionSteering(s) ? 1 : 0;
            At<u32>(e, 0x20C) = pause::SmartSteering(s) ? 1 : 0;
            e[0x209] = pause::AutoAccelerate(s) ? 1 : 0;
            if (IsMii(pick.character) && At<s32>(e, game::EntryMiiKind) != 1)
                GiveMii(e);
            if (At<u32>(e, game::EntryCharacter) == pick.character && At<u16>(e, game::EntryVariant) == pick.variant)
                continue;
            static s32 s_Logged = 0;
            if (s_Logged++ < 8) {
                char hex[3 * 32 + 1];
                for (s32 k = 0; k < 32; k++)
                    std::snprintf(hex + k * 3, 4, "%02x ", e[game::EntryName + k]);
                LOG("racer entry %u (player %d): char %u -> %u; name bytes %s", slot, s + 5, At<u32>(e, game::EntryCharacter),
                    pick.character, hex);
            }
            At<u32>(e, game::EntryCharacter) = pick.character;
            At<u16>(e, game::EntryVariant) = pick.variant;
            /* the name the results show (UTF-16): another entry's with the same character, else the English one */
            u16* name = reinterpret_cast<u16*>(e + game::EntryName);
            const u16* from = nullptr;
            for (u32 o = 0; o < n && from == nullptr; o++) {
                u8* oe = At<u8**>(list, 0x58)[o];
                if (oe != nullptr && oe != e && At<s32>(oe, game::EntryKart) >= 0 && At<u32>(oe, game::EntryCharacter) == pick.character &&
                    At<u16>(oe, game::EntryName) != 0 && (o < 4 || o >= 8))
                    from = reinterpret_cast<const u16*>(oe + game::EntryName);
            }
            if (from != nullptr) {
                for (s32 c = 0; c < game::EntryNameLen; c++)
                    name[c] = from[c];
            } else if (pick.character < sizeof(Names) / sizeof(Names[0])) {
                s32 c = 0;
                for (const char* t = Names[pick.character]; *t != 0 && c < game::EntryNameLen - 1; t++)
                    name[c++] = static_cast<u16>(*t);
                for (; c < game::EntryNameLen; c++)
                    name[c] = 0;
            }
        }
    }
}
