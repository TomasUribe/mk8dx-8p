#pragma once

/* Plain integers only (also compiled on the PC: tests/npad_test.cpp). */
namespace mk8p::npad {

    /* nn::hid::NpadButton bits (SDK 4.x). */
    enum Button : unsigned long {
        A = 1ul << 0, B = 1ul << 1, X = 1ul << 2, Y = 1ul << 3,
        StickL = 1ul << 4, StickR = 1ul << 5, L = 1ul << 6, R = 1ul << 7,
        ZL = 1ul << 8, ZR = 1ul << 9, Plus = 1ul << 10, Minus = 1ul << 11,
        Left = 1ul << 12, Up = 1ul << 13, Right = 1ul << 14, Down = 1ul << 15,
        LeftSL = 1ul << 24, LeftSR = 1ul << 25, RightSL = 1ul << 26, RightSR = 1ul << 27,
    };

    /* nn::hid::NpadStyleSet bits. */
    constexpr unsigned StyleFullKey = 1u << 0, StyleJoyDual = 1u << 2, StyleJoyLeft = 1u << 3, StyleJoyRight = 1u << 4;

    /*
     * A single Joy-Con held sideways, as the full controller it stands for: the system reports its buttons and stick as if it were held
     * upright, and the game turns them itself for players 1-4 (A7F20C, hold type 1): left Joy-Con stick (-y, x), right one (y, -x); the
     * buttons by position; SL / SR are L / R. Everything that reads controllers 5-8 gets the turned state.
     */
    template<typename State>
    constexpr void TurnSideways(unsigned style, State& st) {
        bool left = (style & StyleJoyLeft) != 0;
        if ((style & (StyleFullKey | StyleJoyDual)) != 0 || (!left && (style & StyleJoyRight) == 0))
            return;
        struct Pair { unsigned long from, to; };
        constexpr Pair LeftMap[] = { { Down, A }, { Left, B }, { Right, X }, { Up, Y }, { LeftSL, L }, { LeftSR, R }, { Minus, Minus }, { StickL, StickL } };
        constexpr Pair RightMap[] = { { X, A }, { A, B }, { Y, X }, { B, Y }, { RightSL, L }, { RightSR, R }, { Plus, Plus }, { StickR, StickL } };
        unsigned long out = 0;
        for (const Pair& p : left ? LeftMap : RightMap)
            if (st.buttons & p.from)
                out |= p.to;
        st.buttons = out;
        auto x = left ? -st.ly : st.ry;
        auto y = left ? st.lx : -st.rx;
        st.lx = x;
        st.ly = y;
        st.rx = st.ry = 0;
    }

    /*
     * The pause menu of player 5-8 (pause58): the game goes on reading controller No1, with what that player's controller does put in. No1's
     * own kind and connection stay as they are: a different kind there makes the game ask for the controllers again (page 11, over and over).
     * `own` is No1's state as the system gives it in `style`, `menu` the other controller's as TurnSideways leaves it. The assist buttons
     * L, R, X, Y stay player 1's.
     */
    template<typename State>
    constexpr void HandOver(unsigned style, State& own, const State& menu) {
        constexpr unsigned long Assists = L | R | X | Y;
        constexpr decltype(own.lx) Max = 0x7FFF;
        if ((style & (StyleFullKey | StyleJoyDual)) != 0) {
            own.buttons = (own.buttons & Assists) | (menu.buttons & ~Assists);
            own.lx = menu.lx;
            own.ly = menu.ly;
            own.rx = own.ry = 0;
            return;
        }
        bool left = (style & StyleJoyLeft) != 0;
        if (!left && (style & StyleJoyRight) == 0)
            return;
        /* a sideways Joy-Con has no directions besides its stick, and one of Plus / Minus */
        struct Pair { unsigned long raw, button; };
        constexpr Pair LeftMap[] = { { Down, A }, { Left, B }, { Minus, Plus | Minus }, { StickL, StickL } };
        constexpr Pair RightMap[] = { { X, A }, { A, B }, { Plus, Plus | Minus }, { StickR, StickL } };
        own.buttons &= left ? (LeftSL | LeftSR | Right | Up) : (RightSL | RightSR | Y | B);
        for (const Pair& p : left ? LeftMap : RightMap)
            if (menu.buttons & p.button)
                own.buttons |= p.raw;
        auto x = menu.buttons & Left ? -Max : menu.buttons & Right ? Max : menu.lx;
        auto y = menu.buttons & Down ? -Max : menu.buttons & Up ? Max : menu.ly;
        own.lx = left ? y : 0;
        own.ly = left ? -x : 0;
        own.rx = left ? 0 : -y;
        own.ry = left ? 0 : x;
    }
}
