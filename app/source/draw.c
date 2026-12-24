#include "draw.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

void clip_off(Canvas* c) { c->x0 = c->y0 = 0; c->x1 = c->w; c->y1 = c->h; }
void clip(Canvas* c, float x, float y, float w, float h) {
    c->x0 = imax(0, lroundf(x * c->s)); c->y0 = imax(0, lroundf(y * c->s));
    c->x1 = imin(c->w, lroundf((x + w) * c->s)); c->y1 = imin(c->h, lroundf((y + h) * c->s));
}

static inline void put(Canvas* c, int x, int y, uint32_t p, float k) {
    uint32_t* d = c->px + (size_t)y * c->stride + x;
    *d = blend(*d, p, (uint32_t)(k * 256.f));
}

void box(Canvas* c, float x, float y, float w, float h, float radius, Color col) {
    float s = c->s; x *= s; y *= s; w *= s; h *= s; radius *= s;
    if (w <= 0 || h <= 0) return;
    radius = fminf(radius, fminf(w, h) / 2);
    float hx = w / 2, hy = h / 2, cx = x + hx, cy = y + hy;
    int ax = imax(c->x0, floorf(x)), bx = imin(c->x1, ceilf(x + w)), ay = imax(c->y0, floorf(y)), by = imin(c->y1, ceilf(y + h));
    uint32_t p = pack(col), solid = (uint32_t)(col.a * 256.f);
    int in0 = ceilf(x + radius) + 1, in1 = floorf(x + w - radius) - 1;
    for (int j = ay; j < by; j++) {
        float dy = fabsf(j + .5f - cy) - (hy - radius);
        uint32_t* row = c->px + (size_t)j * c->stride;
        for (int i = ax; i < bx; i++) {
            if (i >= in0 && i < in1) {   /* the middle of a row has one coverage */
                float k = clamp01(.5f - (dy - radius));
                int e = imin(in1, bx);
                uint32_t q = k >= 1 ? solid : (uint32_t)(col.a * k * 256.f);
                if (q >= 256) for (; i < e; i++) row[i] = p;
                else for (; i < e; i++) row[i] = blend(row[i], p, q);
                i--;
                continue;
            }
            float dx = fabsf(i + .5f - cx) - (hx - radius);
            float d = sqrtf(fmaxf(dx, 0) * fmaxf(dx, 0) + fmaxf(dy, 0) * fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0) - radius;
            float k = clamp01(.5f - d);
            if (k > 0) row[i] = blend(row[i], p, (uint32_t)(col.a * k * 256.f));
        }
    }
}

void circle(Canvas* c, float cx, float cy, float r, Color col) { box(c, cx - r, cy - r, 2 * r, 2 * r, r, col); }

void glow(Canvas* c, float cx, float cy, float rx, float ry, Color col) {
    float s = c->s; cx *= s; cy *= s; rx *= s; ry *= s;
    for (int j = imax(c->y0, cy - ry); j < imin(c->y1, cy + ry); j++)
        for (int i = imax(c->x0, cx - rx); i < imin(c->x1, cx + rx); i++) {
            float u = (i - cx) / rx, v = (j - cy) / ry, q = 1 - (u * u + v * v);
            if (q <= 0) continue;
            /* add light in floats with a little noise: in 8 bits a wide soft gradient shows rings */
            uint32_t* d = c->px + (size_t)j * c->stride + i, o = *d;
            float k = q * q * col.a, n = ((i * 1973u + j * 9277u + (unsigned)i * j * 26699u) >> 4 & 255) / 255.f;
            float R = (o & 255), G = (o >> 8 & 255), B = (o >> 16 & 255);
            R += (col.r * 255 - R) * k + n; G += (col.g * 255 - G) * k + n; B += (col.b * 255 - B) * k + n;
            *d = 0xFF000000u | (uint32_t)fminf(B, 255) << 16 | (uint32_t)fminf(G, 255) << 8 | (uint32_t)fminf(R, 255);
        }
}

void quad(Canvas* c, const float xy[8], Color col) {
    float p[8], lo = 1e9f, hi = -1e9f, le = 1e9f, ri = -1e9f, nx[4], ny[4], nd[4];
    for (int i = 0; i < 8; i++) p[i] = xy[i] * c->s;
    for (int i = 0; i < 4; i++) {
        lo = fminf(lo, p[2 * i + 1]); hi = fmaxf(hi, p[2 * i + 1]); le = fminf(le, p[2 * i]); ri = fmaxf(ri, p[2 * i]);
        int k = (i + 1) % 4;
        float dx = p[2 * k] - p[2 * i], dy = p[2 * k + 1] - p[2 * i + 1], l = hypotf(dx, dy) + 1e-6f;
        nx[i] = -dy / l; ny[i] = dx / l; nd[i] = nx[i] * p[2 * i] + ny[i] * p[2 * i + 1];
    }
    uint32_t q = pack(col);
    for (int j = imax(c->y0, floorf(lo)); j < imin(c->y1, ceilf(hi)); j++)
        for (int i = imax(c->x0, floorf(le)); i < imin(c->x1, ceilf(ri)); i++) {
            float d = 1e9f;
            for (int e = 0; e < 4; e++) d = fminf(d, nx[e] * (i + .5f) + ny[e] * (j + .5f) - nd[e]);
            float k = clamp01(d + .5f);
            if (k > 0) put(c, i, j, q, k * col.a);
        }
}

/* ---- text: each glyph is drawn by FreeType once per size and kept ---- */
typedef struct { uint32_t code; int px; int w, h, left, top; float advance; uint8_t* a; } Glyph;
#define GLYPHS 1024
static Glyph s_Glyphs[GLYPHS];
static FT_Face s_Face;
static int s_Px;

void font_set(FT_Face face) { s_Face = face; }

static const Glyph* glyph(uint32_t code, int px) {
    static const Glyph none;
    unsigned at = (code * 31 + px * 131) % GLYPHS;
    for (int i = 0; i < GLYPHS; i++, at = (at + 1) % GLYPHS) {
        Glyph* g = &s_Glyphs[at];
        if (g->px == px && g->code == code) return g;
        if (g->px) continue;
        if (s_Px != px) { FT_Set_Pixel_Sizes(s_Face, 0, px); s_Px = px; }
        if (FT_Load_Char(s_Face, code, FT_LOAD_RENDER | FT_LOAD_NO_HINTING)) return &none;
        FT_GlyphSlot sl = s_Face->glyph;
        *g = (Glyph){ code, px, sl->bitmap.width, sl->bitmap.rows, sl->bitmap_left, sl->bitmap_top, sl->linearHoriAdvance / 65536.f, NULL };
        g->a = malloc((size_t)g->w * g->h + 1);
        if (!g->a) { g->px = 0; return &none; }
        for (int y = 0; y < g->h; y++) memcpy(g->a + (size_t)y * g->w, sl->bitmap.buffer + (ptrdiff_t)y * sl->bitmap.pitch, g->w);
        return g;
    }
    return &none;
}

static uint32_t next(const char** s) {   /* UTF-8, our own strings only */
    const uint8_t* p = (const uint8_t*)*s;
    uint32_t v = *p++;
    int more = v >= 0xF0 ? 3 : v >= 0xE0 ? 2 : v >= 0xC0 ? 1 : 0;
    if (more) v &= 0x3F >> more;
    while (more-- && (*p & 0xC0) == 0x80) v = v << 6 | (*p++ & 63);
    *s = (const char*)p;
    return v;
}

static float run_width(Canvas* c, float size, const char* s, const char* end) {
    float w = 0; int px = lroundf(size * c->s);
    while (*s && s != end) w += glyph(next(&s), px)->advance;
    return w / c->s;
}
float text_width(Canvas* c, float size, const char* s) { return run_width(c, size, s, NULL); }

static void run(Canvas* c, float x, float y, float size, Color col, const char* s, const char* end) {
    int px = lroundf(size * c->s), by = lroundf(y * c->s);
    uint32_t p = pack(col), k = (uint32_t)(col.a * 256.f);
    float at = x * c->s;
    while (*s && s != end) {
        const Glyph* g = glyph(next(&s), px);
        int gx = lroundf(at) + g->left, gy = by - g->top;
        for (int j = imax(0, c->y0 - gy); j < g->h && gy + j < c->y1; j++) {
            uint32_t* row = c->px + (size_t)(gy + j) * c->stride;
            for (int i = imax(0, c->x0 - gx); i < g->w && gx + i < c->x1; i++) {
                uint32_t a = g->a[j * g->w + i];
                if (a) row[gx + i] = blend(row[gx + i], p, (a + (a >> 7)) * k >> 8);
            }
        }
        at += g->advance;
    }
}
void text(Canvas* c, float x, float y, float size, Color col, const char* s) { run(c, x, y, size, col, s, NULL); }
void text_center(Canvas* c, float cx, float y, float size, Color col, const char* s) { text(c, cx - text_width(c, size, s) / 2, y, size, col, s); }

float text_block(Canvas* c, float x, float y, float width, float size, float line, Color col, const char* s) {
    while (*s) {
        const char *end = s, *p = s;
        for (;;) {   /* as many words as fit; a word longer than the line stands alone */
            while (*p && *p != ' ') p++;
            if (end != s && run_width(c, size, s, p) > width) break;
            end = p;
            if (!*p) break;
            p++;
        }
        run(c, x, y, size, col, s, end);
        y += line;
        s = *end ? end + 1 : end;
    }
    return y;
}
