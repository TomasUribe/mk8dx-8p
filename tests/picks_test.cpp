/* Host test for mod/source/program/picks.cpp (run: tests/run_picks_test.sh). */
#include "picks.hpp"

#include <cstdio>
#include <cstring>

using namespace mk8p;

static int s_Fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); s_Fail++; } } while (0)

int main() {
    CHECK(!picks::ParseToken("unlock"));
    CHECK(!picks::ParseToken("p4=mario"));
    CHECK(!picks::ParseToken("p9=mario"));

    CHECK(picks::ParseToken("p5=yoshi"));
    const picks::Pick* p = picks::For(0);
    CHECK(p && p->character == 4 && p->body == -1 && p->tire == -1 && p->glider == -1 && p->variant == -1);

    CHECK(picks::ParseToken("p6=FunkyKong/prancer/roller/mktvparafoil"));
    p = picks::For(1);
    CHECK(p && p->character == 49 && p->body == 8 && p->tire == 2 && p->glider == 10);

    CHECK(picks::ParseToken("p7=shyguy@3/7/0/1"));
    p = picks::For(2);
    CHECK(p && p->character == 16 && p->variant == 3 && p->body == 7 && p->tire == 0 && p->glider == 1);

    CHECK(picks::ParseToken("p8=/teddybuggy//paraglider"));
    p = picks::For(3);
    CHECK(p && p->character == -1 && p->body == 25 && p->tire == -1 && p->glider == 14);

    CHECK(picks::ParseToken("p5=nobody"));
    CHECK(picks::For(0) == nullptr);
    CHECK(picks::ParseToken("p5=mario/notakart"));
    CHECK(picks::For(0) == nullptr);
    CHECK(picks::ParseToken("p5=53"));
    CHECK(picks::For(0) == nullptr);
    CHECK(picks::ParseToken("p5=mii"));
    p = picks::For(0);
    CHECK(p && p->character == 29);
    CHECK(picks::ParseToken("p5=52"));   /* the other Mii id */
    p = picks::For(0);
    CHECK(p && p->character == 52);

    /* aliases and last entries */
    CHECK(picks::ParseToken("p5=dk/mastercyclezero/ancient/paraglider"));
    p = picks::For(0);
    CHECK(p && p->character == 9 && p->body == 40 && p->tire == 21 && p->glider == 14);
    CHECK(picks::ParseToken("p5=pauline/gla/gla/gold"));
    p = picks::For(0);
    CHECK(p && p->character == 51 && p->body == 26 && p->tire == 18 && p->glider == 11);

    /* randpicks58: distinct, valid characters; parts in range; config fields win; rerolls differ */
    picks::SetRandom(true);
    CHECK(picks::ParseToken("p6=wario"));
    CHECK(picks::ParseToken("p7=/prancer"));
    int same = 0;
    s32 first[4] = {};
    for (int round = 0; round < 200; round++) {
        picks::Reroll(1000 + static_cast<unsigned long>(round));
        s32 chars[4];
        for (int s = 0; s < 4; s++) {
            const picks::Pick* r = picks::For(s);
            CHECK(r != nullptr);
            CHECK(r->character >= 0 && r->character <= 51 && r->character != 29 && r->character != 52);
            CHECK(r->body >= 0 && r->body <= 40 && r->tire >= 0 && r->tire <= 21 && r->glider >= 0 && r->glider <= 14);
            chars[s] = r->character;
            if (round == 0) first[s] = r->character;
        }
        CHECK(picks::For(1)->character == 10);          /* wario */
        CHECK(picks::For(2)->body == 8);                /* prancer */
        CHECK(picks::For(0)->character == 51);          /* the config's p5 pick wins (may duplicate a roll) */
        CHECK(picks::For(2)->character != picks::For(3)->character);
        bool eq = true;
        for (int s = 0; s < 4; s++) eq = eq && chars[s] == first[s];
        if (eq) same++;
    }
    CHECK(same < 20);   /* rerolls give different players */
    picks::SetRandom(false);

    picks::LogAll();
    std::printf("%s (%d failures)\n", s_Fail ? "FAILED" : "all picks tests passed", s_Fail);
    return s_Fail ? 1 : 0;
}
