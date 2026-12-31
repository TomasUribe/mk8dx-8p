#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

const Area UiSwitch = { 72, 212, 488, 128 }, UiFps = { 72, 354, 488, 84 }, UiAction = { 60, 632, 190, 64 }, UiFpsAction = { 262, 632, 200, 64 }, UiUpdate = { 472, 632, 420, 64 }, UiExit = { 1080, 632, 140, 64 };

/* the players' colours in the mod */
static const uint32_t Player[8] = { 0xFFD21E, 0x2FD6E6, 0xFF7A8C, 0x7EE04E, 0xF0383C, 0x2C8CF0, 0xA24BEA, 0xFF8E3C };

static const uint32_t Sky[8] = { 0xF59A3C, 0x2F9FEA, 0xB874D6, 0x25A99A, 0x93408F, 0x2B68DC, 0x5A45D6, 0xDE6A50 };

#define INK   0xF6F4FF
#define SOFT  0xB9B4DA
#define GOLD  0xFFD21E
#define PANEL 0x2A2357

/* the TV: its picture area */
#define TX 636.f
#define TY 158.f
#define TW 560.f
#define TH 316.f

bool ui_can_switch(const Ui* u) { return u->state == MOD_ON || u->state == MOD_OFF; }
bool ui_can_fps(const Ui* u) { return ui_can_switch(u) && u->fps >= 0; }
bool ui_can_update(const Ui* u) { return u->state != MOD_FOREIGN && u->up != UP_CHECKING && u->up != UP_LOADING; }

static void key(Canvas* c, float x, float cy, const char* k, const char* label, Color col) {
    circle(c, x + 18, cy, 18, col);
    if (*k == '+') {
        box(c, x + 10, cy - 2, 16, 4, 1, hex(0x17123A, 1)); box(c, x + 16, cy - 8, 4, 16, 1, hex(0x17123A, 1));
    } else text_center(c, x + 18, cy + 8.5f, 23, hex(0x17123A, 1), k);
    text(c, x + 48, cy + 8, 23, col, label);
}

void ui_still(Canvas* c, const Ui* u) {
    clip_off(c);
    /* backdrop: dusk, with light behind the TV and a chequered band running off the corner */
    for (int y = 0; y < c->h; y++) {
        uint32_t p = pack(mix(hex(0x171238, 1), hex(0x2B1B5C, 1), (float)y / c->h));
        for (int x = 0; x < c->w; x++) c->px[(size_t)y * c->stride + x] = p;
    }
    for (int row = 0; row < 3; row++)
        for (int i = 0; i < 20; i++) {
            if ((i + row) & 1) continue;
            float x = 820 + i * 34.f - row * 10.f, y = -36 + i * 13.f + row * 34.f, fade = .035f + .05f * i / 20;
            quad(c, (float[8]){ x, y, x + 34, y + 13, x + 24, y + 47, x - 10, y + 34 }, hex(0xFFFFFF, fade));
        }
    bool ok = ui_can_switch(u);
    glow(c, TX + TW / 2, TY + TH / 2 + 10, 520, 380, ok ? hex(u->state == MOD_ON ? 0xB04CF0 : 0x4A58C8, .55f) : hex(0x50507A, .4f));

    text(c, 70, 102, 60, hex(INK, 1), "8-player");
    text(c, 70, 168, 60, hex(INK, 1), "split screen");

    Area a = UiSwitch;
    box(c, a.x, a.y, a.w, a.h, 28, hex(PANEL, 1));
    const char *head, *sub, *body;
    char buf[160];
    switch (u->state) {
    case MOD_ON:
        head = "On"; sub = "Up to 8 players";
        body = "Stay offline while the mod is on. Playing online with a modified game can get your console banned."; break;
    case MOD_OFF:
        head = "Off"; sub = "Up to 4 players";
        body = "Mario Kart 8 Deluxe starts without the mod. Your settings are kept."; break;
    case MOD_MISSING:
        head = "Not installed"; sub = "No mod on this SD card";
        body = "Unzip the mk8dx-8p release onto the SD card, then open this app again."; break;
    case MOD_FOREIGN:
        head = "Another mod"; sub = "It uses the same files";
        body = "A different Mario Kart 8 Deluxe mod is installed. This app leaves it alone. Remove it first to use the 8-player mod."; break;
    default:
        head = "Incomplete"; sub = "One of two files is gone";
        body = "Unzip the mk8dx-8p release onto the SD card again, then open this app again."; break;
    }
    text(c, a.x + 32, a.y + 62, ok ? 46 : 38, hex(INK, 1), head);
    text(c, a.x + 33, a.y + 100, 24, hex(SOFT, 1), sub);
    float y = 390;
    if (ui_can_fps(u)) {
        a = UiFps;
        box(c, a.x, a.y, a.w, a.h, 24, hex(PANEL, 1));
        text(c, a.x + 32, a.y + 37, 27, hex(INK, 1), "60 fps for 3+ players");
        text(c, a.x + 33, a.y + 65, 20, hex(SOFT, 1), "May need overclocking");
        y = 484;
    }
    if (u->error) {
        snprintf(buf, sizeof buf, "The SD card refused the change (%s). Nothing was changed.", strerror(u->error));
        y = text_block(c, 73, y, 480, 24, 34, hex(0xFF9AA5, 1), buf) + 12;
    } else if (u->game_open && ok) {
        y = text_block(c, 73, y, 480, 24, 34, hex(GOLD, 1), "Restart the game to see a change.") + 12;
    }
    text_block(c, 73, y, 480, 24, 34, hex(SOFT, 1), body);

    /* the TV without its picture */
    box(c, TX + TW / 2 - 110, TY + TH + 58, 220, 12, 6, hex(0x0D0A22, 1));
    quad(c, (float[8]){ TX + TW / 2 - 34, TY + TH + 10, TX + TW / 2 + 34, TY + TH + 10, TX + TW / 2 + 48, TY + TH + 62, TX + TW / 2 - 48, TY + TH + 62 }, hex(0x120E2C, 1));
    box(c, TX - 14, TY - 14, TW + 28, TH + 28, 18, hex(0x0D0A22, 1));
    box(c, TX + 6, TY - 13, TW - 12, 2, 1, hex(0xFFFFFF, .12f));

    if (ok) key(c, 72, 664, "A", u->state == MOD_ON ? "Turn off" : "Turn on", hex(INK, 1));
    if (ui_can_fps(u)) key(c, 274, 664, "Y", u->fps ? "60 fps off" : "60 fps on", hex(INK, 1));
    key(c, 1092, 664, "+", "Exit", hex(INK, 1));
    if (u->state != MOD_FOREIGN) {
        if (u->up == UP_FOUND) snprintf(buf, sizeof buf, "Update to %s", u->next);
        else snprintf(buf, sizeof buf, "%s", u->up == UP_DONE ? "Restart app" : "Check for updates");
        key(c, 484, 664, "X", buf, ui_can_update(u) ? hex(u->up == UP_FOUND || u->up == UP_DONE ? GOLD : INK, 1) : hex(0x6D659C, 1));
    }
    float mid = TX + TW / 2;
    if (u->version[0]) {
        snprintf(buf, sizeof buf, "Mod version %s", u->version);
        text_center(c, mid, 586, 20, hex(SOFT, 1), buf);
    }
    const char* say = NULL;
    Color tone = hex(INK, 1);
    switch (u->up) {
    case UP_IDLE: break;
    case UP_CHECKING: say = "Looking for a newer version..."; break;
    case UP_NEWEST: say = "You have the newest version."; break;
    case UP_FOUND: say = "A newer version is out. Your settings are kept."; tone = hex(GOLD, 1); break;
    case UP_LOADING: snprintf(buf, sizeof buf, "Downloading %s: %d%%", u->next, u->percent); say = buf; break;
    case UP_DONE: snprintf(buf, sizeof buf, "Updated to %s.%s", u->next, u->game_open ? " Restart the game too." : ""); say = buf; tone = hex(0x7EE8A0, 1); break;
    case UP_OFFLINE: say = "Can't reach GitHub. Check the internet connection."; tone = hex(0xFF9AA5, 1); break;
    case UP_FAILED:
        tone = hex(0xFF9AA5, 1);
        say = u->why == UPD_DAMAGED ? "The download was damaged. Nothing was changed." : u->why == UPD_MANUAL ? "This update has to be unzipped by hand, from GitHub." :
              u->why == UPD_FOREIGN ? "Another mod uses the same files. Nothing was changed." : "The SD card refused the update. Is it full?";
        break;
    }
    if (say) text_center(c, mid, 616, 21, tone, say);
}

static inline void span(Canvas* c, int y, float x0, float x1, uint32_t p) {
    if (x0 < c->x0) x0 = c->x0;
    if (x1 > c->x1) x1 = c->x1;
    if (x1 <= x0) return;
    uint32_t* row = c->px + (size_t)y * c->stride;
    int a = (int)x0, b = (int)x1;
    if (a == b) { row[a] = blend(row[a], p, (uint32_t)((x1 - x0) * 256)); return; }
    row[a] = blend(row[a], p, (uint32_t)((a + 1 - x0) * 256));   /* smooth ends */
    for (int i = a + 1; i < b; i++) row[i] = p;
    if (b < c->x1) row[b] = blend(row[b], p, (uint32_t)((x1 - b) * 256));
}

/* one player's view: a road that bends, and their kart from behind */
static void view(Canvas* c, float x, float y, float w, float h, int player, Color col, Color sky, double time, float life) {
    if (w < 3) return;
    clip(c, x, y, w, h);
    Color grey = hex(0x6A6888, 1);
    #define TONE(v) pack(mix(grey, hex(v, 1), life))
    float s = c->s, hz = h * .40f, phase = player * 1.7f, t = (float)fmod(time * .35 + phase, 2 * M_PI);
    float bend = sinf(t) * .9f + sinf(2 * t + 1) * .35f, cx = (x + w / 2) * s;
    Color top = mix(grey, sky, life), low = mix(grey, mix(hex(0xFFF1D6, 1), col, .25f), life);
    uint32_t grass[2] = { TONE(0x3FA650), TONE(0x4DBA5C) }, road[2] = { TONE(0x565468), TONE(0x605E74) };
    uint32_t kerb[2] = { TONE(0xF4F2FA), TONE(0xE5484D) }, line = TONE(0xF4F2FA), hill = pack(mix(grey, mix(hex(0x2B8A5A, 1), col, .2f), life));
    float run = (float)fmod(time * 9.0 + player * 3.0, 1000.0);
    static float hills[1920];   /* the hills' height above the horizon, by column */
    for (int i = c->x0; i < c->x1; i++) {
        float u = ((i - cx) / s) / h + bend * .5f + phase * 3;
        hills[i] = .035f + .03f * sinf(u * 5) + .02f * sinf(u * 11 + 1);
    }
    for (int j = c->y0; j < c->y1; j++) {
        float v = (j + .5f) / s - y;
        if (v < hz) {
            uint32_t p = pack(mix(top, low, v / hz));
            uint32_t* row = c->px + (size_t)j * c->stride;
            float from = (hz - v) / h;
            for (int i = c->x0; i < c->x1; i++) row[i] = from < hills[i] ? hill : p;
            continue;
        }
        float d = (v - hz) / (h - hz), far = 1 - d, mid = cx + bend * far * far * far * h * .55f * s, half = (.02f + d * .60f) * h * s;
        int band = (int)(1.6f / (d + .06f) + run) & 1;
        span(c, j, c->x0, c->x1, grass[band]);
        span(c, j, mid - half * 1.13f, mid + half * 1.13f, kerb[band]);
        span(c, j, mid - half, mid + half, road[band]);
        if (band) span(c, j, mid - half * .03f, mid + half * .03f, line);
    }
    /* the kart leans into the bend */
    float k = h / 180, lean = bend * 7 * k + sinf((float)fmod(time * 7 + phase, 2 * M_PI)) * .5f * k, kx = x + w / 2 + lean, ky = y + h * .86f;
    Color body = mix(grey, col, life), dark = hex(0x1A1730, 1), shade = mix(body, hex(0x000000, 1), .28f), skin = mix(grey, hex(0xFFDDBB, 1), life);
    box(c, kx - 34 * k, ky + 6 * k, 68 * k, 9 * k, 5 * k, hex(0x000000, .28f));
    box(c, kx - 32 * k, ky - 13 * k, 15 * k, 25 * k, 5 * k, dark); box(c, kx + 17 * k, ky - 13 * k, 15 * k, 25 * k, 5 * k, dark);
    box(c, kx - 13 * k, ky - 34 * k, 26 * k, 24 * k, 9 * k, shade);            /* shoulders */
    circle(c, kx, ky - 42 * k, 13.5f * k, skin);
    box(c, kx - 14.5f * k, ky - 57 * k, 29 * k, 19 * k, 9.5f * k, body);       /* cap */
    box(c, kx - 21 * k, ky - 18 * k, 42 * k, 24 * k, 8 * k, body);
    box(c, kx - 21 * k, ky - 4 * k, 42 * k, 10 * k, 5 * k, shade);
    circle(c, kx - 10 * k, ky + 1 * k, 3.4f * k, dark); circle(c, kx + 10 * k, ky + 1 * k, 3.4f * k, dark);
    #undef TONE
}

static float ease(float t) { return t * t * (3 - 2 * t); }

/* a switch at the right end of its panel */
static void toggle(Canvas* c, const Area* a, float sw, float sh, float on, float press, bool ok) {
    float x = a->x + a->w - sw - 32, y = a->y + (a->h - sh) / 2;
    box(c, x - 6, y - 6, sw + 12, sh + 12, 0, hex(PANEL, 1));
    box(c, x, y, sw, sh, sh / 2, ok ? mix(hex(0x5A528C, 1), hex(0x3CCB6C, 1), on) : hex(0x3D3569, 1));
    float r = sh / 2 - 6 - 2 * press, kx = x + sh / 2 + (sw - sh) * on;
    if (ok) circle(c, kx, y + sh / 2 + 2, r, hex(0x000000, .22f));
    circle(c, kx, y + sh / 2, r, ok ? hex(0xFFFFFF, 1) : hex(0x6D659C, 1));
}

void ui_moving(Canvas* c, const Ui* u) {
    bool ok = ui_can_switch(u);
    float on = ease(u->on);

    clip_off(c);
    toggle(c, &UiSwitch, 124, 64, on, u->press, ok);
    if (ui_can_fps(u)) toggle(c, &UiFps, 84, 44, ease(u->fps_on), 0, true);

    /* the picture: two rows, whose third and fourth views slide in as the mod goes on */
    float gap = 3, rh = (TH - gap) / 2, w4 = (TW - 3 * gap) / 4, w2 = (TW - gap) / 2, life = ok ? 1.f : .12f;
    clip(c, TX, TY, TW, TH);
    box(c, TX, TY, TW, TH, 0, hex(0x0D0A22, 1));
    float wide = w2 + (w4 - w2) * on, more = TW - 2 * wide - 2 * gap - gap * on;
    for (int row = 0; row < 2; row++) {
        float vx = TX, vy = TY + row * (rh + gap);
        for (int i = 0; i < 4; i++) {
            float w = i < 2 ? wide : more / 2;
            if (w < 1) break;
            /* the lower left views are players 3 and 4 with the mod off, 5 and 6 with it on */
            Color col = hex(Player[row * 4 + i], 1);
            Color sky = hex(Sky[row * 4 + i], 1);
            int n = row * 4 + i + 1;
            if (row && i < 2) { sky = mix(hex(Sky[2 + i], 1), sky, on); col = mix(hex(Player[2 + i], 1), col, on); if (on < .5f) n -= 2; }
            view(c, vx, vy, w, rh, n - 1, col, sky, u->time, life);
            char num[2] = { (char)('0' + n), 0 };
            if (ok) { circle(c, vx + 21, vy + 21, 13, col); text_center(c, vx + 21, vy + 28, 19, hex(0x17123A, 1), num); }
            vx += w + (i == 2 ? gap * on : gap);
        }
    }
    clip_off(c);
}
