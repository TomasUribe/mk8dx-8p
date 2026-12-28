/* Host test for mod/source/program/layout.hpp (run: tests/run_layout_test.sh). */
#include "layout.hpp"

#include <cmath>
#include <cstdio>
#include <initializer_list>

static int s_Fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); s_Fail++; } } while (0)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
    using namespace mk8p::layout;
    const float full[4] = { 0, 0, 1280, 720 };

    CHECK(GridColumns(5) == 3 && GridColumns(6) == 3 && GridColumns(7) == 4 && GridColumns(8) == 4);

    for (int players = 5; players <= 8; players++) {
        int cols = GridColumns(players);
        float area = 0;
        float cells[8][4];
        for (int p = 0; p < players; p++) {
            GridCell(full, players, p, cells[p]);
            float* c = cells[p];
            CHECK(c[0] >= 0 && c[1] >= 0 && c[2] <= 1280.01f && c[3] <= 720.01f);
            CHECK(Near(c[2] - c[0], 1280.0f / cols));
            CHECK(Near(c[3] - c[1], 360));
            area += (c[2] - c[0]) * (c[3] - c[1]);
        }
        /* no two cells overlap */
        for (int a = 0; a < players; a++)
            for (int b = a + 1; b < players; b++) {
                bool apart = cells[a][2] <= cells[b][0] + 0.01f || cells[b][2] <= cells[a][0] + 0.01f ||
                             cells[a][3] <= cells[b][1] + 0.01f || cells[b][3] <= cells[a][1] + 0.01f;
                CHECK(apart);
            }
        /* the cells fill the screen except the spare ones */
        float spare = static_cast<float>(2 * cols - players) * (1280.0f / cols) * 360.0f;
        CHECK(Near(area + spare, 1280.0f * 720.0f));
        /* player 1 top left, last player bottom row (y grows up: top row has the larger y) */
        CHECK(Near(cells[0][0], 0) && Near(cells[0][3], 720));
        CHECK(Near(cells[players - 1][3], players > cols ? 360.0f : 720.0f));
    }

    /* neighbours share a whole-pixel edge at every resolution scale */
    for (float sc : { 0.5f, 0.75f, 1.0f, 1.5f })
        for (int players = 5; players <= 8; players++)
            for (int p = 0; p + 1 < GridColumns(players); p++) {
                float l[4], r[4];
                GridCell(full, players, p, l);
                GridCell(full, players, p + 1, r);
                CHECK(Snap(sc * l[2]) == Snap(sc * r[0]) && Snap(sc * l[2]) == std::floor(Snap(sc * l[2])));
            }
    CHECK(Snap(853.333f) == 854.0f && Snap(426.667f) == 426.0f && Snap(213.333f) == 214.0f && Snap(1066.667f) == 1066.0f && Snap(0.0f) == 0.0f && Snap(1280.0f) == 1280.0f);

    /* 5 players: three on top (players 1-3), two below (4-5) centred: half a cell of black on each side */
    float c[4];
    GridCell(full, 5, 2, c);
    CHECK(Near(c[0], 853.33f) && Near(c[3], 720));
    GridCell(full, 5, 3, c);
    CHECK(Near(c[0], 213.33f) && Near(c[2], 640) && Near(c[3], 360));
    GridCell(full, 5, 4, c);
    CHECK(Near(c[0], 640) && Near(c[2], 1066.67f) && Near(c[3], 360));
    /* 7 players: players 5-7 below, centred (160 px of black each side), cell edges on the screen centre line */
    GridCell(full, 7, 4, c);
    CHECK(Near(c[0], 160) && Near(c[2], 480));
    GridCell(full, 7, 5, c);
    CHECK(Near(c[0], 480) && Near(c[2], 800));
    GridCell(full, 7, 6, c);
    CHECK(Near(c[0], 800) && Near(c[2], 1120) && Near(c[3], 360));
    /* spare58: the bottom row starts at the left as on Switch 2; cell `players` is the spare one in the bottom-right corner */
    GridCell(full, 5, 3, c, true);
    CHECK(Near(c[0], 0) && Near(c[3], 360));
    GridCell(full, 5, 5, c, true);
    CHECK(Near(c[0], 853.33f) && Near(c[2], 1280) && Near(c[3], 360));
    GridCell(full, 7, 7, c, true);
    CHECK(Near(c[0], 960) && Near(c[2], 1280) && Near(c[3], 360));
    /* 6 and 8 players fill both rows: no indent */
    GridCell(full, 6, 3, c);
    CHECK(Near(c[0], 0));
    GridCell(full, 8, 4, c);
    CHECK(Near(c[0], 0));

    /* the black margins of every odd layout are symmetric */
    for (int players = 5; players <= 7; players += 2) {
        float first[4], last[4];
        int cols = GridColumns(players);
        GridCell(full, players, cols, first);
        GridCell(full, players, players - 1, last);
        CHECK(Near(first[0] - full[0], full[2] - last[2]));
    }

    /* an offset full rect (the game's rect 1 starts at 0, but keep the maths honest) */
    const float off[4] = { 100, 50, 1380, 770 };
    GridCell(off, 8, 5, c);
    CHECK(Near(c[0], 420) && Near(c[1], 50) && Near(c[2], 740) && Near(c[3], 410));

    /* quadrants: rect 4 = bottom left, 7 = top right, halves are the left half */
    Quadrant(full, 4, false, c);
    CHECK(Near(c[0], 0) && Near(c[1], 360) && Near(c[2], 640) && Near(c[3], 720));
    Quadrant(full, 7, false, c);
    CHECK(Near(c[0], 640) && Near(c[1], 0) && Near(c[2], 1280) && Near(c[3], 360));
    Quadrant(full, 4, true, c);
    CHECK(Near(c[0], 0) && Near(c[2], 320));

    std::printf("%s (%d failures)\n", s_Fail ? "FAILED" : "all layout tests passed", s_Fail);
    return s_Fail ? 1 : 0;
}
