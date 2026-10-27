#include "picks.hpp"

#include "sd_log.hpp"
#include "lib.hpp"

#include <cstdio>
#include <cstring>

namespace mk8p::picks {
    namespace {
        /* Index = the game's id. '|' separates accepted names; the first is used in logs. Internal names
         * (from the game's tables) in the comments. */
        constexpr const char* Characters[] = {
            "mario", "luigi", "peach", "daisy", "yoshi",                                  /* 0-4 */
            "toad", "toadette", "koopatroopa|koopa", "bowser", "donkeykong|dk",            /* Kinopio Kinopico Nokonoko Koopa DK */
            "wario", "waluigi", "rosalina", "metalmario", "pinkgoldpeach",                 /* 10-14: Rosetta PGoldPeach */
            "lakitu", "shyguy", "babymario", "babyluigi", "babypeach",                     /* Jugemu Heyho Bb* */
            "babydaisy", "babyrosalina", "larry", "lemmy", "wendy",                        /* 20-24 */
            "ludwig", "iggy", "roy", "morton", "mii",                                      /* 25-29 (29: Mii, refused) */
            "tanookimario", "link", "villagerboy|villager", "isabelle", "catpeach",        /* 30-34: TanukiMario AnimalBoyA Shizue */
            "drybowser", "villagergirl", "goldmario", "drybones", "bowserjr",              /* HoneKoopa AnimalGirlA GoldMario Karon KoopaJr */
            "kingboo", "inklinggirl|inkling", "inklingboy", "linkbotw|championlink", "birdo", /* 40-44: KingTeresa Splatoon* LinkBotw Catherine */
            "kamek", "peteypiranha|petey", "wiggler", "diddykong|diddy", "funkykong|funky", /* Kameck BossPakkun Hanachan DiddyKong FK */
            "peachette", "pauline", "mii2",                                                /* 50-52: Kinopeach Pauline Mii (refused) */
        };
        constexpr const char* Bodies[] = {
            "standardkart", "pipeframe", "mach8", "steeldriver", "catcruiser",             /* K_Std K_Skl K_Ufo K_Sbm K_Cat */
            "circuitspecial", "trispeeder", "badwagon", "prancer", "biddybuggy",           /* K_Fml K_Tri K_Wld K_Pch K_Ten */
            "landship", "sneeker", "sportscoupe", "goldstandard|goldkart", "standardbike", /* K_Shp K_Snk K_Spo K_Gld B_Std */
            "comet", "sportbike", "theduke|duke", "flamerider", "varmint",                 /* B_Fro B_Mgp B_Big B_Amb B_Mix */
            "mrscooty", "jetbike", "yoshibike", "standardatv", "wildwiggler",              /* B_Kid B_Jet B_Ysi V_Atv V_Hnc */
            "teddybuggy", "gla", "w25silverarrow|silverarrow", "300slroadster|roadster", "bluefalcon", /* V_Bea K_Gla K_Slv K_Rst K_Bfl */
            "tanookikart", "bdasher", "mastercycle", "streetle", "pwing",                  /* K_Tnk K_Bds B_Zld K_Btl K_Pwc */
            "citytripper", "bonerattler", "koopaclown", "splatbuggy", "inkstriker",        /* B_Sct V_Drb K_Kpc V_Spl V_Tnd */
            "mastercyclezero",                                                             /* B_Bow */
        };
        constexpr const char* Tires[] = {
            "standard", "monster", "roller", "slim", "slick", "metal", "button", "offroad", /* T_Std T_Big T_Sml T_Rng T_Slk T_Mtl T_Btn T_Ofr */
            "sponge", "wood", "cushion", "bluestandard", "hotmonster", "azureroller",       /* T_Spg T_Wod T_Fun T_Zst T_Zbi T_Zsm */
            "crimsonslim", "cyberslick", "retrooffroad", "goldtires|gold", "glatires|gla",  /* T_Zrn T_Zsl T_Zof T_Gld T_Gla */
            "triforcetires|triforce", "leaftires|leaf", "ancienttires|ancient",            /* T_Tri T_Anm T_Bow */
        };
        constexpr const char* Gliders[] = {
            "superglider|standard", "cloudglider|cloud", "wariowing", "waddlewing", "peachparasol", /* G_Std G_Jgm G_Wlo G_Zng G_Umb */
            "parachute", "parafoil", "flowerglider|flower", "bowserkite", "planeglider|plane",     /* G_Prc G_Prf G_Flw G_Kpa G_Spl */
            "mktvparafoil|mktv", "goldglider|gold", "hyliankite", "paperglider|paper", "paraglider", /* G_Ptv G_Gld G_Hyr G_Pap G_Bow */
        };
        constexpr s32 MiiA = 29, MiiB = 52;

        Pick s_Picks[4];
        bool s_Has[4] = {};
        char s_Error[4][48] = {};

        /* string_view::substr throws std::out_of_range (pulls exception support into the module); this clamps. */
        std::string_view Sub(std::string_view sv, size_t pos, size_t len = std::string_view::npos) {
            if (pos > sv.size())
                pos = sv.size();
            size_t left = sv.size() - pos;
            return std::string_view(sv.data() + pos, len < left ? len : left);
        }

        template<size_t N>
        s32 Lookup(const char* const (&table)[N], std::string_view key) {
            for (size_t id = 0; id < N; id++) {
                std::string_view names(table[id]);
                while (!names.empty()) {
                    size_t bar = names.find('|');
                    if (Sub(names, 0, bar) == key)
                        return static_cast<s32>(id);
                    if (bar == std::string_view::npos)
                        break;
                    names.remove_prefix(bar + 1);
                }
            }
            return -1;
        }

        /* Number, or a name compared without case, spaces, dots, dashes or apostrophes. */
        template<size_t N>
        s32 Field(const char* const (&table)[N], std::string_view raw) {
            if (raw.empty())
                return -1;
            bool digits = true;
            s32 n = 0;
            for (char c : raw) {
                if (c < '0' || c > '9') {
                    digits = false;
                    break;
                }
                n = n * 10 + (c - '0');
            }
            if (digits)
                return n < static_cast<s32>(N) ? n : -2;
            char buf[32];
            size_t len = 0;
            for (char c : raw) {
                if (c >= 'A' && c <= 'Z')
                    c = static_cast<char>(c - 'A' + 'a');
                if (((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) && len < sizeof(buf))
                    buf[len++] = c;
            }
            s32 id = Lookup(table, std::string_view(buf, len));
            return id >= 0 ? id : -2;
        }

        void Fail(s32 s, const char* what, std::string_view raw) {
            s_Has[s] = false;
            size_t len = raw.size() < 24 ? raw.size() : 24;
            std::snprintf(s_Error[s], sizeof(s_Error[s]), "%s '%.*s'", what, static_cast<int>(len), raw.data());
        }
    }

    bool ParseToken(std::string_view tok) {
        if (tok.size() < 4 || tok[0] != 'p' || tok[1] < '5' || tok[1] > '8' || tok[2] != '=')
            return false;
        s32 s = tok[1] - '5';
        Pick p;
        s_Has[s] = true;
        s_Error[s][0] = '\0';
        std::string_view rest = Sub(tok, 3);
        for (s32 field = 0; field < 4 && !rest.empty(); field++) {
            size_t slash = rest.find('/');
            std::string_view part = Sub(rest, 0, slash);
            rest = slash == std::string_view::npos ? std::string_view() : Sub(rest, slash + 1);
            if (part.empty())
                continue;   /* "p5=/prancer": keep the character */
            s32 id;
            switch (field) {
                case 0: {
                    size_t at = part.find('@');
                    if (at != std::string_view::npos) {
                        s32 v = 0;
                        for (char c : Sub(part, at + 1))
                            v = (c >= '0' && c <= '9') ? v * 10 + (c - '0') : v;
                        p.variant = v;
                        part = Sub(part, 0, at);
                    }
                    id = Field(Characters, part);
                    if (id == MiiA || id == MiiB) {
                        Fail(s, "Miis can't be picked for players 5-8:", part);
                        return true;
                    }
                    if (id < 0) {
                        Fail(s, "unknown character", part);
                        return true;
                    }
                    p.character = id;
                    break;
                }
                case 1:
                    if ((id = Field(Bodies, part)) < 0) { Fail(s, "unknown kart", part); return true; }
                    p.body = id;
                    break;
                case 2:
                    if ((id = Field(Tires, part)) < 0) { Fail(s, "unknown tires", part); return true; }
                    p.tire = id;
                    break;
                default:
                    if ((id = Field(Gliders, part)) < 0) { Fail(s, "unknown glider", part); return true; }
                    p.glider = id;
                    break;
            }
        }
        s_Picks[s] = p;
        return true;
    }

    const Pick* For(s32 s) { return (s >= 0 && s < 4 && s_Has[s]) ? &s_Picks[s] : nullptr; }

    const char* CharacterName(s32 id) {
        if (id < 0 || id >= static_cast<s32>(sizeof(Characters) / sizeof(Characters[0])))
            return "?";
        return Characters[id];   /* "name|alias": callers print up to the '|' */
    }

    void LogAll() {
        for (s32 s = 0; s < 4; s++) {
            if (s_Error[s][0] != '\0') {
                LOG("picks: p%d ignored: %s", s + 5, s_Error[s]);
                continue;
            }
            if (!s_Has[s])
                continue;
            const Pick& p = s_Picks[s];
            std::string_view name(CharacterName(p.character));
            name = Sub(name, 0, name.find('|'));
            LOG("picks: player %d: character %d (%.*s) variant %d, kart %d, tires %d, glider %d (-1 = the CPU's)",
                s + 5, p.character, static_cast<int>(name.size()), name.data(), p.variant, p.body, p.tire, p.glider);
        }
    }
}
