/*
 * hd_tv.c -- the TV Graphics in HD (SuperSWOS): what mod_tv.c draws when HD Sprites is on, at the window's own pixels: smooth
 * slants, light on the blocks, television's letters, real little shirts. Version B of the two Stuart was shown (30 Dec 2026).
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS. The letters: src/hd_tv_font.c, SIL Open Font License.
 *
 * mod_tv.c says what is where (a list of blocks and words) each frame; here it becomes triangles over one sheet, which holds the
 * letters at the sizes shown, the two shirts and a white spot for the plain colours: one draw, and a new sheet only when the
 * window's size or a kit changes. Drawing only.
 */
#ifdef SWOS_SDL_BUILD
#include "hd_tv.h"

#include "gfx.h"
#include "kit_patterns.h"
#include "kit_variants.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* stb_truetype checks that a line leans the way its rounded ends say: on the 32-bit PC's own sums, or with a multiply and an add
 * in one, it need not (eight sizes of two hundred), and the game stopped as its window was made larger (Stuart, 30 Dec 2026).
 * So: plain float sums here on every machine, and what is wrong by a hair is drawn. */
#if defined(__GNUC__) && !defined(__clang__)
#if defined(__i386__)
#pragma GCC target("sse2,fpmath=sse")
#endif
#pragma GCC optimize("fp-contract=off")
#else
#pragma STDC FP_CONTRACT OFF
#endif
#define STBTT_assert(x) ((void)(x))
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb_truetype/stb_truetype.h"

extern const uint8_t g_tvFont[];

enum { BLOCK, SHADOW, TEXT, KIT, LINE };
typedef struct HdTvCmd {
    uint8_t kind, a, how, type;
    int8_t  align, side;
    HdTvRgb c[3];
    float   x0, y0, x1, y1, lean, leanR;        /* (a word's size is in x1) */
    char    s[88];
} HdTvCmd;

static HdTvCmd *add(HdTvList *l, int32_t kind)
{
    if (l->n == l->cap) {
        const int32_t cap = l->cap ? l->cap * 2 : 64;
        HdTvCmd *cmd = realloc(l->cmd, (size_t)cap * sizeof *cmd);
        if (!cmd)
            return NULL;
        l->cmd = cmd;
        l->cap = cap;
    }
    HdTvCmd *c = &l->cmd[l->n++];
    memset(c, 0, sizeof *c);
    c->kind = (uint8_t)kind;
    return c;
}

void HdTv_Block(HdTvList *l, float x0, float y0, float x1, float y1, float lean, HdTvRgb left, HdTvRgb right, uint8_t a, int32_t how) { HdTv_BlockCut(l, x0, y0, x1, y1, lean, lean, left, right, a, how); }
void HdTv_BlockCut(HdTvList *l, float x0, float y0, float x1, float y1, float leanL, float leanR, HdTvRgb left, HdTvRgb right, uint8_t a, int32_t how)
{
    HdTvCmd *c = x1 > x0 && y1 > y0 ? add(l, BLOCK) : NULL;
    if (!c)
        return;
    c->x0 = x0, c->y0 = y0, c->x1 = x1, c->y1 = y1, c->lean = leanL, c->leanR = leanR;
    c->c[0] = left;
    c->c[1] = right;
    c->a = a;
    c->how = (uint8_t)how;
}

void HdTv_Shadow(HdTvList *l, float x0, float y0, float x1, float y1, float lean)
{
    HdTvCmd *c = add(l, SHADOW);
    if (c)
        c->x0 = x0, c->y0 = y0, c->x1 = x1, c->y1 = y1, c->lean = lean;
}

void HdTv_Text(HdTvList *l, float x, float y, float size, const char *s, HdTvRgb ink, int32_t align)
{
    HdTvCmd *c = *s ? add(l, TEXT) : NULL;
    if (!c)
        return;
    c->x0 = x, c->y0 = y, c->x1 = size;
    c->c[0] = ink;
    c->align = (int8_t)align;
    snprintf(c->s, sizeof c->s, "%s", s);
}

void HdTv_Kit(HdTvList *l, int32_t side, float x, float y, uint8_t type, HdTvRgb shirt, HdTvRgb second, HdTvRgb shorts)
{
    HdTvCmd *c = add(l, KIT);
    if (!c)
        return;
    c->x0 = x, c->y0 = y;
    c->side = (int8_t)(side != 0);
    c->type = type;
    c->c[0] = shirt;
    c->c[1] = second;
    c->c[2] = shorts;
}

void HdTv_Shirt(HdTvList *l, int32_t which, float x, float y, float size, uint8_t type, HdTvRgb shirt, HdTvRgb second)
{
    HdTv_Kit(l, 0, x, y, type, shirt, second, shirt);
    if (l->n && l->cmd[l->n - 1].kind == KIT) {
        l->cmd[l->n - 1].side = (int8_t)(2 + (which != 0));
        l->cmd[l->n - 1].x1 = size;
    }
}

void HdTv_Line(HdTvList *l, float x0, float y0, float x1, float y1, float thick, HdTvRgb ink)
{
    HdTvCmd *c = add(l, LINE);
    if (c)
        c->x0 = x0, c->y0 = y0, c->x1 = x1, c->y1 = y1, c->lean = thick, c->c[0] = ink;
}

/* ---- the letters ---- */

static stbtt_fontinfo s_font;
static int code(int32_t c) { return c == 0x80 ? 0x20AC : c; }       /* (Latin-1, and the euro as Windows has it) */
static int32_t font_ready(void)
{
    static int32_t ready;
    if (!ready)
        ready = stbtt_InitFont(&s_font, g_tvFont, stbtt_GetFontOffsetForIndex(g_tvFont, 0)) ? 1 : -1;
    return ready > 0;
}

int32_t HdTv_Has(uint8_t c) { return c == ' ' || (font_ready() && c >= 32 && stbtt_FindGlyphIndex(&s_font, code(c))); }

float HdTv_TextWidth(float size, const char *s)
{
    int32_t sum = 0;
    if (!font_ready())
        return 0;
    for (; *s; s++) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&s_font, code((uint8_t)*s), &adv, &lsb);
        sum += adv;
    }
    return (float)sum * stbtt_ScaleForMappingEmToPixels(&s_font, size);
}

/* ---- the sheet ---- */

enum { SIZES = 6, FIRST = 32, LAST = 255, SHEET = 2048, SHEET_H = 1024, KIT_W = 14, KIT_H = 16, KIT_MOST = 10 };
static const float kSize[SIZES] = { 7.6f, 9.2f, 10.2f, 11.2f, 14, 25 };
typedef struct { int16_t x, y, w, h, dx, dy; float next; } Glyph;
static Glyph     s_glyph[SIZES][LAST - FIRST + 1];
static float     s_px[SIZES], s_caps[SIZES];    /* each size as it is made, and its capitals' height, in the window's pixels */
static uint8_t (*s_sheet)[SHEET][4];
static GfxTexture *s_tex;
static float     s_scale;               /* the window's pixels to one of the game's that it was made for */
static int32_t   s_kitPx, s_kitY, s_fresh;
static HdTvCmd   s_kit[4];              /* the two sides', and the two of a line-up's pitch, shirts alone */

static int32_t letters_make(float scale)
{
    int32_t x = 4, y = 4, row = 0;
    memset(s_sheet, 0, sizeof(uint8_t[SHEET_H][SHEET][4]));
    memset(s_glyph, 0, sizeof s_glyph);
    for (int32_t j = 0; j < 3; j++)             /* (the plain colours') */
        memset(s_sheet[j], 255, 12);
    static uint8_t one[256 * 256];
    for (int32_t k = 0; k < SIZES; k++) {
        const float px = fminf(floorf(kSize[k] * scale + 0.5f), 200), em = stbtt_ScaleForMappingEmToPixels(&s_font, px);
        int x0, y0, x1, y1;
        stbtt_GetCodepointBox(&s_font, 'H', &x0, &y0, &x1, &y1);
        s_px[k] = px;
        s_caps[k] = floorf((float)y1 * em + 0.5f);
        for (int32_t c = FIRST; c <= LAST; c++) {
            Glyph *g = &s_glyph[k][c - FIRST];
            int adv, lsb;
            if (!stbtt_FindGlyphIndex(&s_font, code(c)) || (k == SIZES - 1 && (c < '0' || c > '9')))
                continue;
            stbtt_GetCodepointHMetrics(&s_font, code(c), &adv, &lsb);
            stbtt_GetCodepointBitmapBox(&s_font, code(c), em, em, &x0, &y0, &x1, &y1);
            g->next = (float)adv * em;
            const int32_t w = x1 - x0, h = y1 - y0;
            if (w <= 0 || h <= 0 || w > 256 || h > 256)
                continue;
            if (x + w + 2 > SHEET)
                x = 4, y += row + 2, row = 0;
            if (y + h + 2 > SHEET_H - KIT_H * KIT_MOST)
                return 0;
            stbtt_MakeCodepointBitmap(&s_font, one, w, h, w, em, em, code(c));
            for (int32_t j = 0; j < h; j++)
                for (int32_t i = 0; i < w; i++) {
                    uint8_t *p = s_sheet[y + j][x + i];
                    p[0] = p[1] = p[2] = 255;
                    p[3] = one[j * w + i];
                }
            *g = (Glyph){ (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (int16_t)x0, (int16_t)y0, g->next };
            x += w + 2;
            row = h > row ? h : row;
        }
    }
    s_kitY = SHEET_H - KIT_H * KIT_MOST;
    return 1;
}

/* A shirt over its shorts, from its corners; its design as the kits' pictures have it, stripes and hoops as fine as the players'. */
static int32_t inside(const float (*p)[2], int32_t n, float x, float y)
{
    int32_t in = 0;
    for (int32_t i = 0, j = n - 1; i < n; j = i++)
        if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0])
            in = !in;
    return in;
}
static void kit_make(const HdTvCmd *k)
{
    static const float kShirt[12][2] = { { 4.4f, 0 }, { 8.6f, 0 }, { 10.2f, 0.7f }, { 13, 4.2f }, { 11, 5.9f }, { 10, 4.9f }, { 10, 10.2f },
                                         { 3, 10.2f }, { 3, 4.9f }, { 2, 5.9f }, { 0, 4.2f }, { 2.8f, 0.7f } };
    static const float kShorts[7][2] = { { 3, 9.9f }, { 10, 9.9f }, { 10.6f, 14.5f }, { 7, 14.5f }, { 6.5f, 12.4f }, { 6, 14.5f }, { 2.4f, 14.5f } };
    static const float kNeck[3][2] = { { 4.9f, -0.1f }, { 8.1f, -0.1f }, { 6.5f, 1.9f } };
    enum { FINE = 4 };
    const int32_t alone = k->side >= 2, all = k->c[0].r + k->c[0].g + k->c[0].b + (k->type ? k->c[1].r + k->c[1].g + k->c[1].b : k->c[0].r + k->c[0].g + k->c[0].b);
    const int32_t green = !k->type && k->c[0].g > k->c[0].r + 40 && k->c[0].g > k->c[0].b + 30;
    const HdTvRgb edge = all < 560 || (green && all < 780) ? (HdTvRgb){ 226, 228, 232 } : (HdTvRgb){ 12, 20, 12 };
    const int32_t base = KitPattern_Base(k->type), ext = KitPattern_Ext(k->type);
    for (int32_t j = 0; j < KIT_H * s_kitPx; j++)
        for (int32_t i = 0; i < KIT_W * s_kitPx; i++) {
            float sum[4] = { 0 };
            for (int32_t n = 0; n < FINE * FINE; n++) {
                const float x = ((float)i + ((float)(n % FINE) + 0.5f) / FINE) / (float)s_kitPx - 0.5f, y = ((float)j + ((float)(n / FINE) + 0.5f) / FINE) / (float)s_kitPx - 0.5f;
                HdTvRgb c;
                float lit = x < 5 ? 1.10f : x < 8 ? 1.0f : 0.86f;
                if (inside(kNeck, 3, x, y))
                    c = (HdTvRgb){ 22, 22, 26 };
                else if (inside(kShirt, 12, x, y)) {
                    const int32_t sleeve = x < 3 || x > 10 ? (y > 4.4f ? KIT_CUFF : KIT_SLEEVE) : 0;
                    const int32_t two = !ext && base == 2 ? (int32_t)floorf(x - 3) & 1 : !ext && base == 3 ? (int32_t)(y / 1.5f) & 1
                                      : KitDesign_Second(k->type, (int32_t)((x - 3) / 7 * 20), (int32_t)(y / 10.2f * 28), 20, 28, sleeve);
                    c = k->c[two != 0];
                    lit *= y > 9.6f ? 0.8f : 1;
                } else if (alone) {
                    static const float kBy[8][2] = { { 0.5f, 0 }, { -0.5f, 0 }, { 0, 0.5f }, { 0, -0.5f }, { 0.35f, 0.35f }, { -0.35f, 0.35f }, { 0.35f, -0.35f }, { -0.35f, -0.35f } };
                    int32_t near = 0;
                    for (int32_t b = 0; b < 8 && !near; b++)
                        near = inside(kShirt, 12, x + kBy[b][0], y + kBy[b][1]);
                    if (!near)
                        continue;
                    c = edge;
                    lit = 1;
                } else if (inside(kShorts, 7, x, y)) {
                    c = k->c[2];
                    lit *= 0.94f;
                } else
                    continue;
                const float up = c.r + c.g + c.b < 120 && !alone ? 34 : 0;        /* (black: to be seen on the charcoal) */
                sum[0] += fminf(255, ((float)c.r + up) * lit);
                sum[1] += fminf(255, ((float)c.g + up) * lit);
                sum[2] += fminf(255, ((float)c.b + up + up / 6) * lit);
                sum[3]++;
            }
            uint8_t *p = s_sheet[s_kitY + j][k->side * (KIT_W * KIT_MOST) + i];
            for (int32_t c = 0; c < 3; c++)
                p[c] = (uint8_t)(sum[3] ? sum[c] / sum[3] : 0);
            p[3] = (uint8_t)(sum[3] * 255 / (FINE * FINE));
        }
}

static int32_t sheet_ready(const HdTvList *l, float scale, int32_t upload)
{
    if (!font_ready() || (!s_sheet && !(s_sheet = calloc(SHEET_H, sizeof *s_sheet))))
        return 0;
    if (fabsf(s_scale - scale) > 0.001f) {           /* (never !=: the 32-bit sums keep more places than they store) */
        float at = scale;
        while (at > 1 && !letters_make(at))     /* (a very large window: letters a little smaller than shown) */
            at *= 0.85f;
        s_kitPx = (int32_t)ceilf(scale);
        s_kitPx = s_kitPx < 1 ? 1 : s_kitPx > KIT_MOST ? KIT_MOST : s_kitPx;
        for (int32_t i = 0; i < 4; i++)
            s_kit[i].kind = 0;
        s_scale = scale;
        s_fresh = 1;
    }
    for (int32_t i = 0; i < l->n; i++) {
        const HdTvCmd *c = &l->cmd[i];
        if (c->kind == KIT && (s_kit[c->side].kind != KIT || s_kit[c->side].type != c->type || memcmp(s_kit[c->side].c, c->c, sizeof c->c))) {
            s_kit[c->side] = *c;
            kit_make(c);
            s_fresh = 1;
        }
    }
    if (!l->n || !upload)
        return 1;
    if (!s_tex) {
        if (!(s_tex = Gfx_CreateTexture(SHEET, SHEET_H, 1)))
            return 0;
        s_fresh = 1;
    }
    if (s_fresh)
        Gfx_UpdateTexture(s_tex, s_sheet, SHEET * 4);
    s_fresh = 0;
    return 1;
}

/* ---- the triangles ---- */

enum { VERTICES = 6 * 1024 };
static GfxVertex s_v[VERTICES];
static int32_t   s_nv;

static void flush(void)
{
    if (s_nv)
        Gfx_Geometry(s_tex, s_v, s_nv, NULL, 0);
    s_nv = 0;
}

static float     s_light = 1;
typedef struct { float r, g, b, a; } Ink;
static uint8_t byte(float v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
/* Corners: top left, top right, bottom left, bottom right. */
static void quad(const float at[4][2], const Ink c[4], float tx, float ty, float tw, float th)
{
    static const uint8_t kOf[6] = { 0, 1, 2, 1, 3, 2 };
    if (s_nv + 6 > VERTICES)
        flush();
    for (int32_t i = 0; i < 6; i++) {
        const int32_t k = kOf[i];
        GfxVertex *v = &s_v[s_nv++];
        v->position.x = at[k][0];
        v->position.y = at[k][1];
        v->color = (SDL_Color){ byte(c[k].r * s_light), byte(c[k].g * s_light), byte(c[k].b * s_light), byte(c[k].a) };
        v->tex_coord.x = (tx + (float)(k & 1) * tw) / SHEET;
        v->tex_coord.y = (ty + (float)(k >> 1) * th) / SHEET_H;
    }
}
static void plain(const float at[4][2], const Ink c[4]) { quad(at, c, 1.5f, 1.5f, 0, 0); }

/* A strip of a leaning block between two heights, its slanted sides smoothed over a pixel of the window's. */
static void strip(float x0, float x1, float y0, float y1, float o0, float o1, float r0, float r1, const Ink c[4], float px, int32_t smooth)
{
    const float in = smooth ? px / 2 : 0;
    const float at[4][2] = { { x0 + o0 + in, y0 }, { x1 + r0 - in, y0 }, { x0 + o1 + in, y1 }, { x1 + r1 - in, y1 } };
    plain(at, c);
    if (!smooth)
        return;
    Ink l[4] = { c[0], c[0], c[2], c[2] }, r[4] = { c[1], c[1], c[3], c[3] };
    l[0].a = l[2].a = r[1].a = r[3].a = 0;
    plain((const float[4][2]){ { at[0][0] - px, y0 }, { at[0][0], y0 }, { at[2][0] - px, y1 }, { at[2][0], y1 } }, l);
    plain((const float[4][2]){ { at[1][0], y0 }, { at[1][0] + px, y0 }, { at[3][0], y1 }, { at[3][0] + px, y1 } }, r);
}

static Ink ink(HdTvRgb c, float k, float more, float a) { return (Ink){ c.r * k + more, c.g * k + more, c.b * k + more, a }; }

static void block(const HdTvCmd *b, float px)
{
    const HdTvRgb l = b->c[0], r = b->c[1];
    const float a = b->a, h = b->y1 - b->y0, mid = (b->y0 + b->y1) / 2, half = b->lean / 2, halfR = b->leanR / 2;
    const int32_t smooth = b->lean != 0 || b->leanR != 0;
    if (b->how != HDTV_GLOSS) {
        const HdTvRgb down = b->how == HDTV_DOWN ? r : l;
        strip(b->x0, b->x1, b->y0, b->y1, b->lean, 0, b->leanR, 0,
              (const Ink[4]){ ink(l, 1, 0, a), ink(b->how == HDTV_DOWN ? l : r, 1, 0, a), ink(down, 1, 0, a), ink(r, 1, 0, a) }, px, smooth);
        return;
    }
    strip(b->x0, b->x1, b->y0, mid, b->lean, half, b->leanR, halfR, (const Ink[4]){ ink(l, 1.20f, 14, a), ink(r, 1.20f, 14, a), ink(l, 0.99f, 2, a), ink(r, 0.99f, 2, a) }, px, smooth);
    strip(b->x0, b->x1, mid, b->y1, half, 0, halfR, 0, (const Ink[4]){ ink(l, 0.92f, 0, a), ink(r, 0.92f, 0, a), ink(l, 0.76f, 0, a), ink(r, 0.76f, 0, a) }, px, smooth);
    const float t = fmaxf(px, 0.2f);
    const Ink shine = { 255, 255, 255, 70 };
    strip(b->x0, b->x1, b->y0, b->y0 + t, b->lean, b->lean * (1 - t / h), b->leanR, b->leanR * (1 - t / h), (const Ink[4]){ shine, shine, shine, shine }, px, 0);
}

static void shadow(const HdTvCmd *b)
{
    enum { WIDE = 3 };
    const float dx = 0.5f, dy = 1.0f, in = 1.0f;
    const float at[4][2] = { { b->x0 + b->lean + in + dx, b->y0 + in + dy }, { b->x1 + b->lean - in + dx, b->y0 + in + dy },
                             { b->x0 + in + dx, b->y1 - in + dy }, { b->x1 - in + dx, b->y1 - in + dy } };
    const float out[4][2] = { { at[0][0] - WIDE, at[0][1] - WIDE }, { at[1][0] + WIDE, at[1][1] - WIDE }, { at[2][0] - WIDE, at[2][1] + WIDE }, { at[3][0] + WIDE, at[3][1] + WIDE } };
    const Ink d = { 0, 0, 0, 110 }, no = { 0, 0, 0, 0 };
    plain(at, (const Ink[4]){ d, d, d, d });
#define SIDE(p, q, r, s, a, b_, c, e) plain((const float[4][2]){ { p[0], p[1] }, { q[0], q[1] }, { r[0], r[1] }, { s[0], s[1] } }, (const Ink[4]){ a, b_, c, e })
    SIDE(out[0], out[1], at[0], at[1], no, no, d, d);
    SIDE(at[2], at[3], out[2], out[3], d, d, no, no);
    SIDE(out[0], at[0], out[2], at[2], no, d, no, d);
    SIDE(at[1], out[1], at[3], out[3], d, no, d, no);
#undef SIDE
}

static void words(const HdTvCmd *t, float scale)
{
    int32_t k = 0;
    for (int32_t i = 1; i < SIZES - (t->s[0] < '0' || t->s[0] > '9' || t->s[1]); i++)       /* (the largest: one figure) */
        if (fabsf(kSize[i] - t->x1) < fabsf(kSize[k] - t->x1))
            k = i;
    const float as = fabsf(kSize[k] - t->x1) < 0.05f && fabsf(s_px[k] - floorf(kSize[k] * scale + 0.5f)) < 0.5f ? 1 : t->x1 * scale / s_px[k];
    float wide = 0;
    for (const uint8_t *s = (const uint8_t *)t->s; *s; s++)
        wide += *s >= FIRST ? s_glyph[k][*s - FIRST].next * as : 0;
    float x = t->x0 * scale - (t->align < 0 ? 0 : t->align ? wide : wide / 2);
    const float foot = floorf(t->y0 * scale + s_caps[k] * as / 2 + 0.5f);
    const int32_t light = t->c[0].r + t->c[0].g + t->c[0].b > 300;
    const float start = floorf(x + 0.5f), off = floorf(fmaxf(1, 0.42f * scale) + 0.5f);
    for (int32_t pass = !light; pass < 2; pass++) {
        const Ink c = pass ? ink(t->c[0], 1, 0, 255) : (Ink){ 10, 10, 14, 170 };
        x = start;
        for (const uint8_t *s = (const uint8_t *)t->s; *s; s++) {
            if (*s < FIRST)
                continue;
            const Glyph *g = &s_glyph[k][*s - FIRST];
            const float gx = (as == 1 ? floorf(x + 0.5f) : x) + (float)g->dx * as + (pass ? 0 : off), gy = foot + (float)g->dy * as + (pass ? 0 : off);
            if (g->w)
                quad((const float[4][2]){ { gx / scale, gy / scale }, { (gx + (float)g->w * as) / scale, gy / scale }, { gx / scale, (gy + (float)g->h * as) / scale },
                                          { (gx + (float)g->w * as) / scale, (gy + (float)g->h * as) / scale } },
                     (const Ink[4]){ c, c, c, c }, g->x, g->y, g->w, g->h);
            x += g->next * as;
        }
    }
}

void HdTv_Show(const HdTvList *l) { HdTv_ShowFaded(l, 1); }
void HdTv_ShowFaded(const HdTvList *l, float light)
{
    float px, py, pw, ph;
    int w, h;
    if (!l->n)
        return;
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SpaceSize(&w, &h);
    Gfx_PictureRect(&px, &py, &pw, &ph);
    const float scale = h > 0 ? ph / (float)h : 0;
    s_light = light;
    if (scale > 0.5f && sheet_ready(l, scale, 1)) {
        Gfx_SetBlend(GFX_BLEND_ALPHA);
        for (int32_t i = 0; i < l->n; i++) {
            const HdTvCmd *c = &l->cmd[i];
            if (c->kind == BLOCK)
                block(c, 1 / scale);
            else if (c->kind == SHADOW)
                shadow(c);
            else if (c->kind == TEXT)
                words(c, scale);
            else if (c->kind == LINE) {
                const float dx = c->x1 - c->x0, dy = c->y1 - c->y0, len = fmaxf(sqrtf(dx * dx + dy * dy), 0.01f), nx = -dy / len, ny = dx / len, half = c->lean / 2, soft = 0.7f / scale;
                const Ink p = ink(c->c[0], 1, 0, 255), no = ink(c->c[0], 1, 0, 0);
                const float at[4] = { -half - soft, -half + soft / 2, half - soft / 2, half + soft };
                for (int32_t j = 0; j < 3; j++)
                    plain((const float[4][2]){ { c->x0 + nx * at[j], c->y0 + ny * at[j] }, { c->x1 + nx * at[j], c->y1 + ny * at[j] },
                                               { c->x0 + nx * at[j + 1], c->y0 + ny * at[j + 1] }, { c->x1 + nx * at[j + 1], c->y1 + ny * at[j + 1] } },
                          (const Ink[4]){ j ? p : no, j ? p : no, j < 2 ? p : no, j < 2 ? p : no });
            } else {
                const Ink all = { 255, 255, 255, 255 };
                const float z = c->side >= 2 ? c->x1 : 1, x = floorf(c->x0 * scale + 0.5f) / scale - 0.5f * z, y = floorf(c->y0 * scale + 0.5f) / scale - 0.5f * z;
                quad((const float[4][2]){ { x, y }, { x + KIT_W * z, y }, { x, y + KIT_H * z }, { x + KIT_W * z, y + KIT_H * z } }, (const Ink[4]){ all, all, all, all },
                     (float)(c->side * KIT_W * KIT_MOST), (float)s_kitY, (float)(KIT_W * s_kitPx), (float)(KIT_H * s_kitPx));
            }
        }
        flush();
    }
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

static void blend(uint32_t *o, float r, float g, float b, float a)      /* a: 0..1 */
{
    uint8_t *p = (uint8_t *)o;
    const float c[3] = { r, g, b };
    for (int32_t k = 0; k < 3; k++) {
        const float v = (float)p[k] + (fminf(255, c[k]) - (float)p[k]) * a;
        p[k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
    }
}

void HdTv_Paint(const HdTvList *l, uint32_t *out, int32_t w, int32_t h, float scale)
{
    if (!l->n || !sheet_ready(l, scale, 0))
        return;
    for (int32_t i = 0; i < l->n; i++) {
        const HdTvCmd *b = &l->cmd[i];
        if (b->kind == BLOCK) {
            const float tall = b->y1 - b->y0;
            for (int32_t y = (int32_t)(b->y0 * scale); y < h && (float)y < b->y1 * scale; y++) {
                const float t = (((float)y + 0.5f) / scale - b->y0) / tall, l0 = (b->x0 + b->lean * (1 - t)) * scale, r0 = (b->x1 + b->leanR * (1 - t)) * scale;
                float k = 1, more = 0;
                if (y < 0 || t < 0 || t > 1)
                    continue;
                if (b->how == HDTV_GLOSS) {     /* (as block has it) */
                    k = t < 0.5f ? 1.20f - 0.42f * t : 1.08f - 0.32f * t;
                    more = t < 0.5f ? 14 - 24 * t : 0;
                    if (t * tall * scale < 1.5f)
                        more += 50;
                }
                for (int32_t x = (int32_t)(l0 - 1) < 0 ? 0 : (int32_t)(l0 - 1); x < w && (float)x < r0 + 1; x++) {
                    const float in = fminf(1, fminf((float)x + 1 - l0, r0 - (float)x)), u = b->how == HDTV_DOWN ? t : (((float)x + 0.5f) - l0) / (r0 - l0);
                    if (in > 0)
                        blend(&out[(size_t)y * (size_t)w + (size_t)x], (b->c[0].r + (float)(b->c[1].r - b->c[0].r) * u) * k + more, (b->c[0].g + (float)(b->c[1].g - b->c[0].g) * u) * k + more,
                              (b->c[0].b + (float)(b->c[1].b - b->c[0].b) * u) * k + more, in * b->a / 255);
                }
            }
        } else if (b->kind == TEXT) {
            int32_t k = 0;
            for (int32_t s = 1; s < SIZES - 1; s++)
                if (fabsf(kSize[s] - b->x1) < fabsf(kSize[k] - b->x1))
                    k = s;
            float wide = 0;
            for (const uint8_t *s = (const uint8_t *)b->s; *s; s++)
                wide += *s >= FIRST ? s_glyph[k][*s - FIRST].next : 0;
            const float start = floorf(b->x0 * scale - (b->align < 0 ? 0 : b->align ? wide : wide / 2) + 0.5f), foot = floorf(b->y0 * scale + s_caps[k] / 2 + 0.5f);
            const int32_t light = b->c[0].r + b->c[0].g + b->c[0].b > 300, off = (int32_t)floorf(fmaxf(1, 0.42f * scale) + 0.5f);
            for (int32_t pass = !light; pass < 2; pass++) {
                float x = start;
                for (const uint8_t *s = (const uint8_t *)b->s; *s; s++) {
                    if (*s < FIRST)
                        continue;
                    const Glyph *g = &s_glyph[k][*s - FIRST];
                    const int32_t gx = (int32_t)floorf(x + 0.5f) + g->dx + (pass ? 0 : off), gy = (int32_t)foot + g->dy + (pass ? 0 : off);
                    for (int32_t j = 0; j < g->h; j++)
                        for (int32_t q = 0; q < g->w; q++) {
                            const int32_t a = s_sheet[g->y + j][g->x + q][3], X = gx + q, Y = gy + j;
                            if (a && X >= 0 && Y >= 0 && X < w && Y < h) {
                                if (pass)
                                    blend(&out[(size_t)Y * (size_t)w + (size_t)X], b->c[0].r, b->c[0].g, b->c[0].b, (float)a / 255);
                                else
                                    blend(&out[(size_t)Y * (size_t)w + (size_t)X], 10, 10, 14, (float)a / 255 * 0.67f);
                            }
                        }
                    x += g->next;
                }
            }
        }
    }
}

#endif /* SWOS_SDL_BUILD */
