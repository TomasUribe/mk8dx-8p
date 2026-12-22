/* PC test of npad_layout.hpp: a sideways Joy-Con against the game's own conversion (A7F20C). */
#include "npad_layout.hpp"
#include <cstdio>
#include <initializer_list>

using namespace mk8p::npad;
struct St { unsigned long buttons; int lx, ly, rx, ry; };
static int s_Fail = 0;
static void Check(const char* what, unsigned style, St in, St want) {
    TurnSideways(style, in);
    bool ok = in.buttons == want.buttons && in.lx == want.lx && in.ly == want.ly && in.rx == want.rx && in.ry == want.ry;
    if (!ok) {
        s_Fail++;
        std::printf("FAIL %s: buttons %lx lx %d ly %d rx %d ry %d\n", what, in.buttons, in.lx, in.ly, in.rx, in.ry);
    }
}

int main() {
    /* left Joy-Con, rail up: its raw left (upright) is the player's down, raw up the player's left */
    Check("L confirm", StyleJoyLeft, { Down, 0, 0, 0, 0 }, { A, 0, 0, 0, 0 });
    Check("L back", StyleJoyLeft, { Left, 0, 0, 0, 0 }, { B, 0, 0, 0, 0 });
    Check("L look back", StyleJoyLeft, { Right, 0, 0, 0, 0 }, { X, 0, 0, 0, 0 });
    Check("L item + drift", StyleJoyLeft, { LeftSL | LeftSR, 0, 0, 0, 0 }, { L | R, 0, 0, 0, 0 });
    Check("L steers right", StyleJoyLeft, { 0, 0, -30000, 0, 0 }, { 0, 30000, 0, 0, 0 });
    Check("L stick up", StyleJoyLeft, { 0, 20000, 0, 0, 0 }, { 0, 0, 20000, 0, 0 });
    /* its d-pad / shoulder bits never leak through as directions or ZL */
    Check("L no leaks", StyleJoyLeft, { L | ZL, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 });
    Check("R confirm", StyleJoyRight, { X, 0, 0, 0, 0 }, { A, 0, 0, 0, 0 });
    Check("R back", StyleJoyRight, { A, 0, 0, 0, 0 }, { B, 0, 0, 0, 0 });
    Check("R look back", StyleJoyRight, { Y, 0, 0, 0, 0 }, { X, 0, 0, 0, 0 });
    Check("R pause", StyleJoyRight, { Plus, 0, 0, 0, 0 }, { Plus, 0, 0, 0, 0 });
    Check("R steers right", StyleJoyRight, { 0, 0, 0, 0, 30000 }, { 0, 30000, 0, 0, 0 });
    Check("R stick up", StyleJoyRight, { 0, 0, 0, -20000, 0 }, { 0, 0, 20000, 0, 0 });
    Check("full controller untouched", StyleFullKey, { A | Up | ZR, 1, 2, 3, 4 }, { A | Up | ZR, 1, 2, 3, 4 });
    Check("Joy-Con pair untouched", StyleJoyDual, { Down | LeftSL, 1, 2, 3, 4 }, { Down | LeftSL, 1, 2, 3, 4 });
    /* the pause menu on another player's controller, read through No1 of each kind: as the game turns it, it reads as that player's buttons
     * and stick, with L / R / X / Y still player 1's */
    constexpr unsigned long Assists = L | R | X | Y;
    for (unsigned style : { StyleFullKey, StyleJoyDual, StyleJoyLeft, StyleJoyRight })
        for (unsigned long menu : std::initializer_list<unsigned long>{ 0, A, B, A | Assists, Plus, Up, Down, Left, Right })
            for (unsigned long own : std::initializer_list<unsigned long>{ 0, L, R, X, Y, Assists }) {
                bool full = (style & (StyleFullKey | StyleJoyDual)) != 0;
                St st { 0, 11, 12, 13, 14 };
                for (int bit = 0; bit < 32; bit++) {   /* player 1 holds everything that reads as `own`, or as A / B / Plus */
                    St one { 1ul << bit, 0, 0, 0, 0 };
                    TurnSideways(style, one);
                    if (one.buttons & (own | A | B | Plus | Minus))
                        st.buttons |= 1ul << bit;
                }
                HandOver(style, st, St { menu, 0, 20000, 0, 0 });
                TurnSideways(style, st);
                unsigned long want = (menu & ~Assists) | own;
                bool dir = (menu & (Up | Down | Left | Right)) != 0, ok = (st.buttons & Assists) == own;
                if (full)
                    ok = ok && st.buttons == want && st.lx == 0 && st.ly == 20000;
                else
                    ok = ok && (st.buttons & A) == (want & A) && (st.buttons & B) == (want & B) &&
                         ((st.buttons & (Plus | Minus)) != 0) == ((menu & Plus) != 0) &&
                         (dir ? (menu & Up ? st.ly > 30000 : menu & Down ? st.ly < -30000 : menu & Left ? st.lx < -30000 : st.lx > 30000)
                              : st.lx == 0 && st.ly == 20000);
                if (!ok) {
                    s_Fail++;
                    std::printf("FAIL hand-over style %x menu %lx own %lx: reads %lx, stick %d %d\n", style, menu, own, st.buttons, st.lx, st.ly);
                }
            }
    std::printf("npad tests: %s\n", s_Fail == 0 ? "all passed" : "FAILED");
    return s_Fail != 0;
}
