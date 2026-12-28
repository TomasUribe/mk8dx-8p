#pragma once

/*
 * Screen cell maths for the shared views, free of game types so tests/layout_test.cpp can check it on the PC.
 * Rects are {x0, y0, x1, y1} with y growing upwards (the game's rect table: rect 4, player 1's quarter, is
 * {0, h/2, w/2, h}).
 */
namespace mk8p::layout {
    /* Columns of the Switch 2 grid (two rows) for `players` local players: 3 for 5-6, 4 for 7-8. */
    constexpr int GridColumns(int players) { return players <= 6 ? 3 : 4; }

    /*
     * Player `player` (0-based) cell: row-major, top row first, inside `full`. A bottom row with fewer
     * players than columns (5 and 7 players) is centred, so the black space is split evenly left and right
     * (half a cell on each side) instead of sitting in one corner. With `spare` it starts at the left as on
     * Switch 2 and cell `players` is the spare bottom-right one (its leader camera).
     */
    inline void GridCell(const float (&full)[4], int players, int player, float (&out)[4], bool spare = false) {
        int cols = GridColumns(players);
        float w = full[2] - full[0], h = full[3] - full[1];
        float cw = w / static_cast<float>(cols);
        int row = player / cols;
        float indent = 0.0f;
        if (row == 1 && players < 2 * cols && !spare)
            indent = cw * 0.5f * static_cast<float>(2 * cols - players);
        out[0] = full[0] + indent + cw * static_cast<float>(player % cols);
        out[1] = full[1] + (row == 0 ? h * 0.5f : 0.0f);
        out[2] = out[0] + cw;
        out[3] = out[1] + h * 0.5f;
    }

    /*
     * A cell edge on a whole pixel of the 1280 x 720 (handheld) and the 1920 x 1080 picture (docked, 1.5 times): even numbers. Thirds of 1280 aren't
     * whole (853.33), and neither neighbour drew the pixel column between them; whole but odd (853 -> 1279.5) made the copy that the game shows of
     * players 1-4's views in every other frame lie half a pixel off: they shimmered 30 times a second with 5 and 6 players.
     */
    inline float Snap(float px) { return static_cast<float>(static_cast<int>(px * 0.5f + 0.5f) * 2); }

    /* Quadrant r (4 = bottom left, 5 = bottom right, 6 = top left, 7 = top right) of `full`, whole or its left half. */
    inline void Quadrant(const float (&full)[4], int r, bool half, float (&out)[4]) {
        float w = full[2] - full[0], h = full[3] - full[1];
        float x0 = full[0] + ((r == 5 || r == 7) ? w * 0.5f : 0.0f);
        float y0 = full[1] + ((r == 4 || r == 5) ? h * 0.5f : 0.0f);
        out[0] = x0;
        out[1] = y0;
        out[2] = x0 + (half ? w * 0.25f : w * 0.5f);
        out[3] = y0 + h * 0.5f;
    }
}
