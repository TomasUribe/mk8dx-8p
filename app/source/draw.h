/* A small software canvas with smooth edges: rounded boxes, circles, text. All measures are in 1280x720 units; the canvas scales them. */
#pragma once
#include <stdint.h>
#include <ft2build.h>
#include FT_FREETYPE_H

typedef struct { uint32_t* px; int w, h, stride; float s; int x0, y0, x1, y1; /* clip, in pixels */ } Canvas;
typedef struct { float r, g, b, a; } Color;   /* 0..1 */

static inline Color hex(uint32_t rgb, float a) { return (Color){ (rgb >> 16 & 255) / 255.f, (rgb >> 8 & 255) / 255.f, (rgb & 255) / 255.f, a }; }
static inline Color mix(Color a, Color b, float t) {
    return (Color){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t };
}
static inline uint32_t pack(Color c) {
    return 0xFF000000u | (uint32_t)(c.b * 255.f + .5f) << 16 | (uint32_t)(c.g * 255.f + .5f) << 8 | (uint32_t)(c.r * 255.f + .5f);
}
/* a pixel over another, coverage 0..256 */
static inline uint32_t blend(uint32_t under, uint32_t over, uint32_t k) {
    uint32_t rb = ((under & 0xFF00FF) * (256 - k) + (over & 0xFF00FF) * k) >> 8 & 0xFF00FF;
    uint32_t g = ((under & 0x00FF00) * (256 - k) + (over & 0x00FF00) * k) >> 8 & 0x00FF00;
    return 0xFF000000u | rb | g;
}

void clip(Canvas* c, float x, float y, float w, float h);
void clip_off(Canvas* c);
void box(Canvas* c, float x, float y, float w, float h, float radius, Color col);
void circle(Canvas* c, float cx, float cy, float r, Color col);
void glow(Canvas* c, float cx, float cy, float rx, float ry, Color col);   /* soft light, fading to nothing at rx, ry */
void quad(Canvas* c, const float xy[8], Color col);                        /* convex, clockwise */

void font_set(FT_Face face);
float text_width(Canvas* c, float size, const char* s);
void text(Canvas* c, float x, float baseline, float size, Color col, const char* s);
void text_center(Canvas* c, float cx, float baseline, float size, Color col, const char* s);
float text_block(Canvas* c, float x, float baseline, float width, float size, float line, Color col, const char* s);   /* wraps; returns the next baseline */
