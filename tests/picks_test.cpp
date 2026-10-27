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

    CHECK(picks::ParseToken("p5=mii"));
    CHECK(picks::For(0) == nullptr);
    CHECK(picks::ParseToken("p5=nobody"));
    CHECK(picks::For(0) == nullptr);
    CHECK(picks::ParseToken("p5=mario/notakart"));
    CHECK(picks::For(0) == nullptr);
    CHECK(picks::ParseToken("p5=53"));
    CHECK(picks::For(0) == nullptr);
    CHECK(picks::ParseToken("p5=52"));   /* the other Mii id */
    CHECK(picks::For(0) == nullptr);

    /* aliases and last entries */
    CHECK(picks::ParseToken("p5=dk/mastercyclezero/ancient/paraglider"));
    p = picks::For(0);
    CHECK(p && p->character == 9 && p->body == 40 && p->tire == 21 && p->glider == 14);
    CHECK(picks::ParseToken("p5=pauline/gla/gla/gold"));
    p = picks::For(0);
    CHECK(p && p->character == 51 && p->body == 26 && p->tire == 18 && p->glider == 11);

    picks::LogAll();
    std::printf("%s (%d failures)\n", s_Fail ? "FAILED" : "all picks tests passed", s_Fail);
    return s_Fail ? 1 : 0;
}
