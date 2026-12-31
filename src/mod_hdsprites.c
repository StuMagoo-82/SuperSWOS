/*
 * mod_hdsprites.c -- HD Sprites (SuperSWOS, bin/mods/hdsprites): the players, the keepers and the ball four times finer.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * Nothing here is a new drawing of a player: each of the game's own frames is made finer by rule, block by block, as it is
 * first wanted -- so every pose, kit, skin and hair the game has, it has in HD. A frame's pixels say what they are before a
 * team's colours are put in (raw: 4-6 skin, 9 12 13 16 hair, 10 11 the shirt, 14 shorts, 15 socks, 1-3 white, grey, black,
 * 8 his shadow), and HdSprites_Raw keeps that (sprites.c, player_looks.c). From it: the outline rounded (Scale2x, twice),
 * softer colours, light from the left, a shine on the hair, eyes; a shaved head cut down to the skull.
 *
 * Shown: a man in HD is left out of the 8-bit frame and drawn over the shown picture. What was in the frame where he
 * stands is kept as he would have been drawn: whatever is drawn there after him (a net, a number, the pause menu) is then
 * a pixel that has changed, and he is cut away there. So the game's own order of drawing holds without being known here.
 *
 * Drawing only: the sprites, the match, its recordings and the career are never touched.
 */
#include "hd_sprites.h"

#ifdef SWOS_SDL_BUILD

#include "display.h"
#include "game_types.h"
#include "gfx.h"
#include "hd_crowd.h"
#include "hd_lineup.h"
#include "kit_parts.h"
#include "kit_patterns.h"
#include "team_colors.h"
#include "kit_variants.h"
#include "jag_graphics.h"
#include "mod_api.h"
#include "mods.h"
#include "platform_sdl.h"
#include "player_hair.h"
#include "player_looks.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "hdsprites"

extern uint8_t *_spriteGraphicsPtr;
extern int      _menu_draw_x_offset;
extern uint16_t _normalReplayRunning;
extern Sprite   _ballSprite;
extern int32_t  ClashKits_KeeperShirt(int32_t image, int32_t x, int32_t y);
extern int32_t  Night_Paints(const uint8_t *frame);
extern int32_t  SuperPitches_OrangeBall(void);
extern int      Render_ScrollSubpixel(uint16_t *fx, uint16_t *fy);

/* (ROOM_X, ROOM_Y: blocks of room beside and over a player's frame, for the hair that is bigger than the game's) */
enum { N = 4, MAXW = 16, MAXH = 24, ROOM_X = 3, ROOM_Y = 3, CELLW = (MAXW + ROOM_X * 2) * N + 2, CELLH = (MAXH + ROOM_Y) * N + 2,
       UNDERW = MAXW + ROOM_X * 2, UNDERH = MAXH + ROOM_Y, ACROSS = 8, DOWN = 5, SHEET = ACROSS * DOWN, SHEETS = 6, GOAL = -2, MEN = SHEET * SHEETS,
       SNAPS = 4, BALL_FIRST = 1065, BALLS = 4, BALL_LAST = 1069 };        /* (1069 its shadow) */

static int32_t on(void) { return Mods_IsOn(SLUG) && !Mods_IsRig() && !JagGfx_Enabled(); }

/* ---- the frames as they were before their colours ---- */

typedef struct { uint8_t *rgba; uint32_t colours; uint8_t w, h; } Fine;     /* rgba: (w * N + 2) x (h * N + 2), a clear edge round it; w, h the room too */
static uint8_t (*s_raw)[MAXW * MAXH];
static uint8_t  *s_have;                /* its lines, 0 none */
static Fine     *s_fine;
static uint8_t (*s_own)[HAIR_RAW_SHINE + 1];    /* each raw colour's palette entry, where the frame alone cannot say (0) */

static uint8_t  s_shirt[2];             /* the sides' shirt types */
static KitParts s_parts[2], s_nextParts;        /* their shorts' and socks' designs; HdSprites_NextParts' */

void HdSprites_Parts(int32_t side, const KitParts *p) { s_parts[side] = *p; }
void HdSprites_NextParts(const KitParts *p) { s_nextParts = *p; }

void HdSprites_Shirts(uint8_t one, uint8_t two)
{
    s_shirt[0] = one;
    s_shirt[1] = two;
}

static int32_t lines_of(uint8_t shirt) { return !KitPattern_Ext(shirt) && KitPattern_Base(shirt) >= 2 ? KitPattern_Base(shirt) : 0; }

/* Whose frame it is: 0, 1; -1 a keeper's, or nobody's. */
static int32_t side_of(int32_t image)
{
    const int32_t v = HairImage_Variant(image, NULL);
    if (image >= HAIR_POOL_FIRST && image < LOOKS_SPRITES_END)
        return image >= HAIR_POOL_FIRST + HAIR_POOL * 101;
    if (v >= 0)
        return image >= HAIR_IMAGE(1, v) && image < HAIR_IMAGE(1, v) + 101;
    if (image >= 227 && image < 833)
        return image >= 530;
    if (image >= FACE3_SPRITE_FIRST && image < FACE3_SPRITES_END)
        return image >= FACE3_SPRITE_FIRST + 101;
    if (image >= LOOKS_SPRITE_FIRST && image < LOOKS_MENU_ICON_FIRST)
        return image >= LOOKS_SPRITE_FIRST + LOOKS_VARIANTS * 101;
    return -1;
}

/* A player's frame: the outfield sets, the keepers', face 3's, the looks' and the hair's. */
static int32_t player_image(int32_t i)
{
    return (i >= 227 && i < BALL_FIRST) || (i >= FACE3_SPRITE_FIRST && i < LOOKS_MENU_ICON_FIRST) || (i >= HAIR_POOL_FIRST && i < LOOKS_SPRITES_END) || HairImage_Variant(i, NULL) >= 0;
}

void HdSprites_Raw(int32_t image, const uint8_t *px, int32_t wquads, int32_t lines)
{
    if (!on() || image >= SPRITE_TABLE_SLOTS || !player_image(image))
        return;
    if (!s_raw) {
        s_raw = calloc(SPRITE_TABLE_SLOTS, sizeof *s_raw);
        s_have = calloc(SPRITE_TABLE_SLOTS, 1);
        s_fine = calloc(SPRITE_TABLE_SLOTS, sizeof *s_fine);
        s_own = calloc(SPRITE_TABLE_SLOTS, sizeof *s_own);
        if (!s_raw || !s_have || !s_fine || !s_own) {
            free(s_raw); free(s_have); free(s_fine); free(s_own);
            s_raw = NULL; s_have = NULL; s_fine = NULL; s_own = NULL;
            return;
        }
    }
    free(s_fine[image].rgba);
    s_fine[image].rgba = NULL;
    s_have[image] = 0;
    if (wquads != 1 || lines <= 0 || lines > MAXH)
        return;
    memcpy(s_raw[image], px, (size_t)lines * MAXW);
    if (image >= 833 && image < BALL_FIRST)     /* (a keeper's shirt is the shadows' colour: clash_kits.c) */
        for (int32_t i = 0; i < lines * MAXW; i++)
            if (px[i] == 8 && ClashKits_KeeperShirt(image, i % MAXW, i / MAXW))
                s_raw[image][i] = 10;
    s_have[image] = (uint8_t)lines;
}

void HdSprites_Own(int32_t image, const uint16_t *table)
{
    for (int32_t i = 0; s_own && image >= 0 && image < SPRITE_TABLE_SLOTS && i <= HAIR_RAW_SHINE; i++)
        s_own[image][i] = (uint8_t)table[i];
}

/* ---- the colours ---- */

typedef struct { float r, g, b; } Rgb;

static Rgb rgb(float r, float g, float b) { const Rgb c = { r, g, b }; return c; }
static Rgb rgb_(const uint8_t c[3]) { return rgb(c[0], c[1], c[2]); }

/* The game's bright colours, softer. */
static Rgb soft(Rgb c)
{
    static const float kKit[][6] = {
        { 255, 255, 0,   250, 212, 36 },  { 0, 0, 255,     40, 76, 206 },   { 255, 0, 0,     214, 38, 44 },   { 255, 255, 255, 246, 247, 252 },
        { 153, 153, 153, 178, 180, 190 }, { 153, 153, 255, 118, 180, 236 }, { 136, 136, 255, 118, 180, 236 }, { 0, 0, 0,       34, 30, 36 },
        { 0, 221, 0,     38, 176, 70 },   { 102, 0, 34,    116, 24, 50 },   { 255, 102, 0,   244, 132, 40 },  { 187, 68, 0,    196, 96, 40 },
        { 102, 34, 0,    104, 58, 34 },
    };
    float best = 900;
    int32_t at = -1;
    for (int32_t i = 0; i < (int32_t)(sizeof kKit / sizeof kKit[0]); i++) {
        const float dr = c.r - kKit[i][0], dg = c.g - kKit[i][1], db = c.b - kKit[i][2], d = dr * dr + dg * dg + db * db;
        if (d < best) {
            best = d;
            at = i;
        }
    }
    if (at >= 0)
        return rgb(kKit[at][3], kKit[at][4], kKit[at][5]);
    const float m = (c.r + c.g + c.b) / 3 * 0.14f;
    return rgb(c.r * 0.86f + m, c.g * 0.86f + m, c.b * 0.86f + m);
}

void HdSprites_Cloth(uint8_t c[3])
{
    const Rgb v = soft(rgb(c[0], c[1], c[2]));
    c[0] = (uint8_t)v.r;
    c[1] = (uint8_t)v.g;
    c[2] = (uint8_t)v.b;
}

/* The palette fades in at a kick-off and out at the end: a man is made of the whole colours, and faded as he is drawn. */
static float faded(void)
{
    uint8_t r, g, b;
    ModApi_PaletteColour(2, &r, &g, &b);
    const float m = (float)(g > r ? g : r) / 255.0f;
    return m > 0.93f ? 1.0f : m;
}

static Rgb whole(uint8_t index, float fade)
{
    uint8_t r, g, b;
    ModApi_PaletteColour(index, &r, &g, &b);
    const float k = fade > 0.05f ? 1.0f / fade : 1.0f;
    return rgb(fminf(255, (float)r * k), fminf(255, (float)g * k), fminf(255, (float)b * k));
}

/* ---- a frame made finer ---- */

enum { SKIN, HAIR, SHIRT, SHIRT2, SHORTS, SOCKS, BLACK, GROUPS, NOTHING = 255 };
enum { PADX = ROOM_X + 1, PADY = ROOM_Y + 1, GH = MAXH + PADY + 1, GW = MAXW + PADX * 2, FH = GH * N, FW = GW * N };   /* (a clear block round it all, to round against) */

/* Scale2x: the corners rounded, no colour that was not there. */
static void up2(const uint8_t *g, int32_t h, int32_t w, uint8_t *o)
{
#define AT(y, x) ((y) < 0 || (x) < 0 || (y) >= h || (x) >= w ? NOTHING : g[(y) * w + (x)])
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            const uint8_t e = AT(y, x), b = AT(y - 1, x), d = AT(y, x - 1), f = AT(y, x + 1), k = AT(y + 1, x);
            uint8_t *p = o + y * 2 * w * 2 + x * 2, *q = p + w * 2;
            const int32_t can = b != k && d != f;
            p[0] = can && d == b ? d : e;
            p[1] = can && b == f ? f : e;
            q[0] = can && d == k ? d : e;
            q[1] = can && k == f ? f : e;
        }
#undef AT
}

static void up4(const uint8_t *g, uint8_t *o)
{
    static uint8_t half[GH * 2 * GW * 2];
    up2(g, GH, GW, half);
    up2(half, GH * 2, GW * 2, o);
}

static int32_t is_skin(uint8_t r) { return r >= 4 && r <= 6; }
static int32_t is_hair(uint8_t r) { return r == 9 || r == 12 || r == 13 || r == HAIR_RAW_SHINE; }

/* An image's hair, and how it shows his head (PlayerHair_View). PLAIN: as the game has it. */
enum { CROP, TAIL, LONGER, AFRO, SHAVED, PLAIN, DREADS, CURLS, CURLY, MULLET, CURTAINS };
static int32_t hair_of(int32_t image, int32_t *view, int32_t *ballOver)
{
    int32_t f = -1, style = CROP;
    const int32_t v = HairImage_Variant(image, &f);
    if (v >= 0) {
        static const uint8_t kOf[HAIR_STYLES] = { CROP, TAIL, LONGER, AFRO, SHAVED, CROP, DREADS, CURLS, CURLY, MULLET, CURTAINS };       /* (HAIR_SHORT ..) */
        style = kOf[PlayerHair_Style(v / HAIR_SKINS)];
    } else if (image >= 833 && image < BALL_FIRST)
        f = (image - 833) % 58 < 24 ? (image - 833) % 58 : -1;          /* (a keeper: the eight ways, then his dives) */
    else if (image >= 227 && image < 833)
        f = (image - 227) % 101;
    else if (image >= FACE3_SPRITE_FIRST && image < FACE3_SPRITES_END)
        f = (image - FACE3_SPRITE_FIRST) % 101;
    else if (image >= LOOKS_SPRITE_FIRST && image < LOOKS_MENU_ICON_FIRST) {
        f = (image - LOOKS_SPRITE_FIRST) % 101;
        style = (image - LOOKS_SPRITE_FIRST) / 101 % LOOKS_VARIANTS / 2 + 1 == LOOK_SHAVED ? PLAIN : CROP;   /* (Marco's heads) */
    }
    *view = f < 0 ? 'x' : PlayerHair_View(f);
    *ballOver = f >= 30 && f <= 53 && f % 3 != 2;
    return style;
}

/* What of the hair a disc 9 across can reach, staying inside the head: a tuft, or a point, is not. */
static void rounded(uint8_t *g)
{
    static uint8_t head[FH][FW], less[FH][FW], open[FH][FW];
    static const int8_t kWide[9] = { 0, 3, 3, 4, 4, 4, 3, 3, 0 };
    for (int32_t i = 0; i < FH * FW; i++)
        head[i / FW][i % FW] = g[i] == HAIR || g[i] == SKIN || g[i] == BLACK;
    memset(less, 0, sizeof less);
    memset(open, 0, sizeof open);
    for (int32_t y = 4; y < FH - 4; y++)
        for (int32_t x = 4; x < FW - 4; x++) {
            int32_t all = head[y][x];
            for (int32_t j = -4; j <= 4 && all; j++)
                for (int32_t i = -kWide[j + 4]; i <= kWide[j + 4] && all; i++)
                    all = head[y + j][x + i];
            less[y][x] = (uint8_t)all;
        }
    for (int32_t y = 4; y < FH - 4; y++)
        for (int32_t x = 4; x < FW - 4; x++)
            for (int32_t j = -4; j <= 4 && less[y][x]; j++)
                for (int32_t i = -kWide[j + 4]; i <= kWide[j + 4]; i++)
                    open[y + j][x + i] = 1;
    for (int32_t i = 0; i < FH * FW; i++)
        if (g[i] == HAIR && !open[i / FW][i % FW])
            g[i] = NOTHING;
}

/* One off each side of the hair, and off the top as many times. */
static void trimmed(uint8_t *g, int32_t sides, int32_t top)
{
    static uint8_t was[FH * FW];
    for (int32_t k = 0; k < sides * 2 + top; k++) {
        const int32_t from = k >= sides * 2 ? -FW : k & 1 ? 1 : -1;
        memcpy(was, g, sizeof was);
        for (int32_t y = 1; y < FH - 1; y++)
            for (int32_t x = 1; x < FW - 1; x++)
                if (was[y * FW + x] == HAIR && was[y * FW + x + from] == NOTHING)
                    g[y * FW + x] = NOTHING;
    }
}

/* The skull: the head without the hair's tufts, and a little smaller. */
static void skull(uint8_t *g)
{
    rounded(g);
    trimmed(g, 1, 1);
    rounded(g);
}

static float s_tex[FH * FW], s_mix[FH * FW];            /* a hair's pixel: how bright, and how much skin shows through it */

static float noise(int32_t x, int32_t y, int32_t k)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)k * 2246822519u;
    h = (h ^ h >> 13) * 1274126177u;
    return (float)((h ^ h >> 16) & 1023u) / 1023.0f;
}

/* Curls: rings side by side, each lit from the top left; `size` across. */
static float ringlet(int32_t x, int32_t y, float size, float shine)
{
    const float v = (float)y / size, row = floorf(v), u = (float)x / size + ((int32_t)row & 1 ? 0.5f : 0) + 0.18f * sinf(row * 2.3f);
    const float one = noise((int32_t)floorf(u), (int32_t)row, 6);           /* (no two alike) */
    const float dx = (u - floorf(u) - 0.5f + (one - 0.5f) * 0.3f) * size, dy = (v - row - 0.5f + (noise((int32_t)row, (int32_t)floorf(u), 3) - 0.5f) * 0.3f) * size, r = sqrtf(dx * dx + dy * dy) / size;
    if (r > 0.52f)
        return 0.66f;
    if (r < 0.17f)
        return 0.80f + one * 0.14f;
    return dx + dy < -0.16f * size ? 1.05f + (shine - 1.05f) * (0.45f + 0.55f * one) : dx + dy > 0.34f * size ? 0.84f : 1.02f;
}

/* The styles of the players everybody knows: dreadlocks, tight curls long on top, big loose curls, a mullet, curtains. The head
 * as in cut(): cx its middle, top its first row, d the way he faces. */
static void famous(uint8_t *g, int32_t style, float cx, int32_t top, int32_t lo, int32_t hi, int32_t d, int32_t front, int32_t back)
{
    static uint8_t was[FH * FW];
    memcpy(was, g, sizeof was);
    rounded(g);
    if (style != DREADS && style != CURLY)
        trimmed(g, 1, 0);
    const float half = (float)(hi - lo) / 2;
    for (int32_t y = 0; y < FH; y++)
        for (int32_t x = 0; x < FW; x++) {
            const int32_t i = y * FW + x, t = y - top, w = was[i];
            const float sx = (float)x - cx, off = fabsf(sx), ahead = sx * (float)d, behind = -ahead;
            const int32_t skin = w == SKIN, room = w == NOTHING || w == HAIR, body = w != NOTHING && w != HAIR && w != SKIN;
            int32_t in = g[i] == HAIR;
            float tex = 1, mix = 0;
            if (w == BLACK || t < -5 || t > 26)
                continue;
            if (style == DREADS) {
                /* ropes three wide from the crown, spreading as they fall; each to its own length */
                const float fall = t > 4 ? 1 + (float)(t - 4) * 0.007f : 1;
                const int32_t c = (int32_t)floorf(sx / fall + 201.5f), rope = c / 4, at = c % 4;
                const int32_t end = 18 + (int32_t)(noise(rope, d + 3, 5) * 4.4f), fringe = 5 + (int32_t)(noise(rope, 7, 8) * 4.9f);
                const float round_ = t < 6 ? (float)((6 - t) * (6 - t)) * 0.135f : 0, bulge = half + 1.4f - round_ + (t > 8 ? 0.6f : 0);
                if (front)
                    in = t >= -2 && off <= bulge && (t <= fringe || (off >= 6.0f && t <= end));
                else if (back)
                    in = t >= -2 && off <= bulge && t <= end;
                else
                    in = t >= -2 && behind <= bulge + 0.8f && ahead <= half + 0.4f - round_ && (t <= fringe || (behind >= -2.0f && t <= end));
                if (at == 3 && t >= (front && off < 6.0f ? fringe - 2 : 15))
                    in = 0;                     /* (the ends hang apart) */
                tex = at == 3 ? 0.50f : (at == 0 ? 1.26f : at == 1 ? 1.06f : 0.86f) * (noise(rope, (y + rope) / 2, 2) < 0.30f ? 0.84f : 1.0f);
                if (t < 1)
                    tex = at == 3 ? 0.70f : tex;
            } else if (style == CURLS) {
                const float bump = 1.3f * sinf(sx * 1.25f + 0.6f), up = -2.2f - bump * 0.9f + off * off * 0.030f;
                const int32_t brow = 7 + (int32_t)(2.2f * sinf(sx * 1.15f + 2.2f) + 1.0f);
                const int32_t crown = (float)t >= up && t <= (front ? brow : 7) && off <= half + 0.6f + (t > 0 && t < 6 ? 0.8f : 0);
                const int32_t side = front ? t > 6 && t <= 10 && off >= half - 2.4f && off <= half : back ? t > 6 && t <= 14 && off <= half - (t > 11 ? 2 : 0) : t > 6 && t <= 13 && ahead < 3.0f && behind <= half - (t > 10 ? 1 : 0);
                in = crown && !(d && ahead > half - 0.5f && t > 6) ? 1 : side ? 2 : 0;
                if (in == 1)
                    tex = ringlet(x + 1, y - top + 40, 4.2f, 1.60f);
                else if (in == 2) {             /* (cut short round the sides) */
                    tex = (x + y * 2) % 3 == 0 ? 0.80f : 1.0f;
                    mix = t < 9 ? 0.12f : 0.12f + (float)(t - 8) * 0.10f;
                }
            } else if (style == CURLY) {
                const float x0 = -(float)d * 2.0f, dx = sx - x0, dy = (float)t - 6.6f, a = atan2f(dy, dx);
                const float edge = 12.8f + 1.15f * sinf(a * 9 + 0.8f);
                in = sqrtf(dx * dx + dy * dy * 1.12f) <= edge && t <= 17;
                if (front && t >= 7 + (int32_t)(1.4f * sinf(sx * 1.1f)) && off < 7.4f)
                    in = 0;
                if (front && skin && t > 7 && off < 8.6f)
                    in = 0;
                if (d && ((ahead > 3.4f && t >= 7) || ahead > half + 1.4f))
                    in = 0;
                tex = ringlet(x, y - top + 60, 5.6f, 1.42f) * (1.08f - 0.014f * (dx + dy));
            } else if (style == MULLET) {
                const float spike = 1.1f * sinf(sx * 2.1f);
                const int32_t crown = (float)t >= -1.2f - spike + off * off * 0.034f && t <= 6 && off <= half + 0.2f;
                if (front)
                    in = crown || (t > 6 && t <= 9 && off >= half - 1.6f && off <= half) || (t >= 11 && t <= 21 && off >= 5.4f && off <= half + 0.4f - (t > 17 ? (float)(t - 17) * 0.4f : 0) && (room || body || (skin && t > 14 && off > 6.4f)));
                else if (back)
                    in = crown || (t > 6 && t <= 12 && off <= half - (t > 9 ? 1.6f : 0)) || (t > 12 && t <= 20 + (x % 3) && off <= 6.6f + (t < 17 ? (float)(t - 12) * 0.35f : 1.4f - (float)(t - 17) * 0.45f));
                else
                    in = crown || (t > 6 && t <= 9 && ahead < 3.0f && behind <= half) || (t > 9 && t <= 22 + (x % 3) && t <= 20 + (x % 3) && behind >= 4.4f - (t > 14 ? 1.0f : 0) && behind <= half - 0.6f + (t > 13 ? (float)(t - 13) * 0.34f : 0));
                if (crown && !back && t >= (front ? 6 + (x % 3 == 0) : 6) && (front ? off < 7 : ahead > 3))
                    in = 0;
                tex = t < (back ? 12 : 7) ? ((x * 2 + y) % 5 == 0 ? 0.74f : (x * 2 + y) % 5 == 2 ? 1.24f : 1.0f) : x % 3 == 0 ? 0.74f : x % 3 == 1 ? 1.16f : 0.98f;
                if (t > 18)
                    tex *= 0.88f;
            } else {                            /* curtains */
                const float up = -1.0f + off * off * 0.034f;
                if (front) {
                    const float open = t < 4 ? 0 : 0.8f + ((float)t - 4) * 1.25f;      /* (his forehead between them) */
                    in = (float)t >= up && t <= 13 - (off > half - 1 ? 1 : 0) && off <= half + 1.0f && off >= (open < 7.6f ? open : 7.6f);
                } else if (back)
                    in = (float)t >= up && t <= 14 + (off < half - 2) && off <= half + 0.8f - (t > 12 ? 1.0f : 0);
                else
                    in = (float)t >= up && behind <= half + 0.4f && ((t <= 13 && ahead <= 2.4f) || (ahead <= half + 0.6f && t <= 4 + (int32_t)((ahead - 1.0f) * 0.75f)));
                const float strand = sinf(off * 2.05f - (float)t * 0.42f);
                tex = strand > 0.55f ? 1.18f : strand < -0.6f ? 0.80f : 1.0f;
                if (!d && off < 0.8f && t < (back ? 5 : 3))
                    tex = 0.55f;
                if (t >= 2 && t <= 4 && off > 2.2f && off < half - 1)
                    tex *= 1.20f;
            }
            if (in && body && !(back && style != CURLS) && !(front && style == MULLET))
                in = 0;                         /* (on his shoulders, not over them) */
            if (in && !back && front && skin && style != CURLS && style != CURTAINS && t > 10 && off < 6.2f)
                in = 0;
            if (in)
                g[i] = HAIR;
            else if (g[i] == HAIR || (w == HAIR && g[i] == NOTHING))
                g[i] = t >= 5 && off < half - 0.5f && !(back && t > 15) ? SKIN : NOTHING;
            s_tex[i] = tex;
            s_mix[i] = mix;
        }
}

/* The hair cut into its style. An upright head is five blocks wide and three and a half high below its top row, whatever he
 * does, so everything is placed from there; a falling one's keeps the game's shape. */
static void cut(uint8_t *g, int32_t style, int32_t view, int32_t ballOver)
{
    static uint8_t was[FH * FW];
    int32_t top = -1, lo = FW, hi = -1, n = 0;
    float mx = 0, my = 0;
#define EACH_PIXEL for (int32_t y = 0; y < FH; y++) for (int32_t x = 0; x < FW; x++)
#define P(y, x) ((y) * FW + (x))
    EACH_PIXEL {
        s_tex[P(y, x)] = 1;
        s_mix[P(y, x)] = 0;
        if (g[P(y, x)] != HAIR)
            continue;
        if (top < 0)
            top = y;
        mx += (float)x, my += (float)y, n++;
        if (y < top + 10) {
            lo = x < lo ? x : lo;
            hi = x > hi ? x : hi;
        }
    }
    if (!n)
        return;
    if (ballOver && view != 'f')
        top -= N;                               /* (the ball in his hands hides the first row) */
    mx /= (float)n, my /= (float)n;
    const float cx = (float)(lo + hi) / 2;
    const int32_t d = view == 'l' || view == 'd' ? -1 : view == 'r' || view == 'e' ? 1 : 0;       /* the way he faces */
    const int32_t front = view == 'f', back = view == 'b' || view == 'u' || view == 'v';
    if (view == 'x') {                          /* falling */
        if (style == CROP || style == LONGER || style > PLAIN)
            rounded(g), trimmed(g, 1, 1);
        EACH_PIXEL {
            const int32_t i = P(y, x);
            const float dx = (float)x - mx, dy = (float)y - my;
            if (style == AFRO && dx * dx + dy * dy < 13.5f * 13.5f && (g[i] == NOTHING || g[i] == HAIR))
                g[i] = HAIR;
            const float reach = style == CURLY ? 11.0f : style == DREADS ? 10.0f : style == MULLET ? 8.8f : style == CURLS ? 8.0f : 0;
            if (reach > 0 && dx * dx + dy * dy < reach * reach && (g[i] == NOTHING || (g[i] == HAIR)) && (style != DREADS || x % 4 != 3 || dx * dx + dy * dy < 64))
                g[i] = HAIR;
            if (g[i] == HAIR && style > PLAIN)
                s_tex[i] = style == CURLS ? ringlet(x, y, 4.2f, 1.60f) : style == CURLY ? ringlet(x, y, 5.6f, 1.42f) : style == DREADS ? (x % 4 == 3 ? 0.50f : x % 4 == 0 ? 1.26f : 1.0f)
                         : (x + y / 3) % 3 == 0 ? 0.78f : (x + y / 3) % 3 == 1 ? 1.16f : 1.0f;
            else if (g[i] == HAIR)
                s_tex[i] = style == AFRO ? (1.1f - 0.022f * (dx + dy)) * (noise(x / 2, y / 2, 4) < 0.33f ? 0.72f : noise(x / 2, y / 2, 4) > 0.72f ? 1.22f : 1.0f)
                         : style == LONGER ? (sinf(dx * 1.45f + sinf((float)y * 0.62f) * 1.7f) > 0.6f ? 1.18f : sinf(dx * 1.45f + sinf((float)y * 0.62f) * 1.7f) < -0.6f ? 0.76f : 1.0f)
                         : style == CROP ? ((x * 5 + y * 3) % 7 == 0 ? 0.82f : 1.0f) : (x + y) % 4 == 0 ? 0.86f : (x + y) % 4 == 2 ? 1.05f : 1.0f;
        }
        return;
    }
    if (style > PLAIN) {
        famous(g, style, cx, top, lo, hi, d, front, back);
        return;
    }
    if (style == CROP || style == TAIL) {
        if (!(ballOver && back)) {              /* (his arms up behind the ball hide half of it: what shows stays) */
            rounded(g);
            trimmed(g, 1, 1);
        }
        const int32_t low = top + (front ? 13 : back ? 15 : 13);
        EACH_PIXEL {
            const int32_t i = P(y, x), t = y - top;
            const float ahead = ((float)x - cx) * (float)d;
            if (g[i] != HAIR)
                continue;
            if (y >= low || (front && t >= 7 && x > lo + 3 && x < hi - 3) || (d && t >= 7 && ahead > 3)) {
                g[i] = SKIN;                    /* (his forehead, his neck, by his ears) */
                continue;
            }
            if (front)
                s_mix[i] = t >= 9 ? 0.45f : 0;
            else if (y >= low - 4) {            /* (shorter and shorter down to the skin) */
                const float m = (float)(y - (low - 5)) * 0.16f;
                s_mix[i] = m > 0.72f ? 0.72f : m;
            }
            s_tex[i] = t >= 2 && t <= 3 && x >= lo + 4 && (float)x <= cx + 1 ? 1.25f : (x * 5 + y * 3) % 7 == 0 ? 0.82f : 1.0f;
        }
    }
    if (style == TAIL) {
        memcpy(was, g, sizeof was);
        const float mid = cx + (view == 'u' ? 3 : view == 'v' ? -3 : 0);
        float from = d < 0 ? 0 : (float)FW;
        for (int32_t y = top + 6; y <= top + 9 && d; y++)
            for (int32_t x = 1; x < FW - 1; x++)
                if (y >= 0 && y < FH && (was[P(y, x)] == HAIR || (was[P(y, x)] == SKIN && x >= lo && x <= hi)))
                    from = d < 0 ? fmaxf(from, (float)x) : fminf(from, (float)x);
        from += (float)d;
        EACH_PIXEL {
            const int32_t i = P(y, x), t = y - top;
            int32_t tail = 0, band = 0;
            if (back) {
                const int32_t k = t - 8;
                if (k >= 0 && k < 17)
                    tail = fabsf((float)x - (mid + sinf((float)k * 0.45f))) <= 2.6f - (k > 12 ? (float)(k - 12) * 0.45f : 0);
                band = (t == 7 || t == 8) && fabsf((float)x - mid) <= 2;
            } else if (d) {
                for (int32_t k = 0; k < 15 && !tail; k++) {
                    const float px = from - (float)d * (0.8f + (float)(k < 5 ? k : 5) * 0.55f + sinf((float)k * 0.45f) * 0.5f), py = (float)(top + 6 + k);
                    const float r = 2.3f - (k > 9 ? (float)(k - 9) * 0.3f : 0), dx = (float)x - px, dy = (float)y - py;
                    tail = dx * dx + dy * dy <= r * r;
                }
                const float dx = (float)x - (from - (float)d * 1.6f), dy = (float)(t - 7);
                band = dx * dx + dy * dy <= 1.3f * 1.3f;
            }
            if (tail && g[i] != BLACK) {
                g[i] = HAIR;
                s_mix[i] = 0;
                if (was[i] != HAIR)
                    s_tex[i] = (x + y / 3) % 3 == 0 ? 0.74f : 1.05f;
            }
            if (band && g[i] == HAIR)
                s_tex[i] = 1.9f, s_mix[i] = 0;
        }
    }
    if (style == LONGER) {                      /* (wavy, to his shoulders) */
        static const uint8_t kEnds[12] = { 0, 1, 0, 2, 1, 0, 1, 2, 0, 1, 0, 2 };
        float left = 0, right = 0;              /* how far his hair goes each side of the middle */
        rounded(g);
        for (int32_t y = top + 4; y <= top + 9; y++)
            for (int32_t x = 0; x < FW; x++)
                if (y >= 0 && y < FH && g[P(y, x)] == HAIR) {
                    left = fmaxf(left, cx - (float)x);
                    right = fmaxf(right, (float)x - cx);
                }
        const float wide = left > right ? left : right, rear = d < 0 ? right : left;
        EACH_PIXEL {
            const int32_t i = P(y, x), t = y - top, end = kEnds[x % 12], was_ = g[i];
            const float off = fabsf((float)x - cx), behind = ((float)x - cx) * (float)-d;
            const float wave = 1 + floorf(sinf((float)y * 0.85f) * 0.9f + 0.5f);        /* (its outline goes in and out) */
            int32_t in;
            if (back)
                in = t >= 6 && t <= 19 + end - (off > wide - 3 ? 2 : 0) && off <= wide + wave - (t > 11 ? (float)(t - 11) * 0.12f : 0);
            else if (front) {
                if (was_ == HAIR && t >= 6 && off < 7.2f)
                    g[i] = SKIN;                /* (his forehead) */
                else if (was_ == HAIR && t >= 9)
                    g[i] = NOTHING;
                in = t >= 5 && t <= 18 + end && off <= wide + wave + 0.8f - (t > 13 ? (float)(t - 13) * 0.072f : 0) &&
                     (off >= 6.6f + (t < 9 ? 0.8f : 0) || ((was_ == NOTHING || was_ == HAIR) && off >= 5)) &&
                     !(was_ == SKIN && off < 7.4f);
            } else
                in = t >= 6 && t <= 19 + end - (behind < 3.6f ? 2 : 0) && behind <= rear + wave - (t > 12 ? (float)(t - 12) * 0.096f : 0) &&
                     (behind >= 1.6f || (was_ == NOTHING && behind >= 0));
            if (in && was_ != BLACK)
                g[i] = HAIR;
            if (g[i] != HAIR)
                continue;
            const float lock = sinf(((float)x - cx) * 1.45f + sinf((float)y * 0.62f) * 1.7f);
            s_tex[i] = lock > 0.6f ? 1.18f : lock < -0.6f ? 0.76f : 1.0f;
            if (!d && t < 6 && off < 0.8f)
                s_tex[i] = 0.66f;               /* (the parting) */
            if (t >= 2 && t <= 3 && off > 1.5f && off < 7)
                s_tex[i] = 1.30f;
            if (t > 17)
                s_tex[i] *= 0.88f;
        }
    }
    if (style == AFRO) {
        const float cy = (float)top + 9, x0 = cx - (float)d * 2.8f;
        EACH_PIXEL {
            const int32_t i = P(y, x), t = y - top;
            const float dx = (float)x - x0, dy = (float)y - cy, ahead = ((float)x - cx) * (float)d, a = atan2f(dy, dx);
            const float edge = 15.6f + 0.75f * sinf(a * 12 + 0.6f) + 0.35f * sinf(a * 19 + 2);
            const int32_t face = g[i] == SKIN && ((t >= (front ? 7 : 6) && t < 22 && !back) || fabsf((float)x - cx) > 12);
            int32_t in = sqrtf(dx * dx + dy * dy * 1.08f) <= edge && t <= 21 && !face && g[i] != BLACK;
            if (d && ((ahead > 7 && t >= 6) || ahead > 10))
                in = 0;                         /* (nothing before his nose) */
            if (g[i] != NOTHING && g[i] != HAIR && g[i] != SKIN && t > 18 && !back)
                in = 0;                         /* (on his shoulders, not over them) */
            if (in)
                g[i] = HAIR;
            else if (g[i] == HAIR)
                g[i] = NOTHING;
            if (g[i] != HAIR)
                continue;
            const float one = noise(x / 2, y / 2, 4), light = 1.10f - 0.0222f * (dx + dy);
            s_tex[i] = (light < 0.68f ? 0.68f : light > 1.42f ? 1.42f : light) * (one < 0.33f ? 0.72f : one > 0.72f ? 1.22f : 1.0f) *
                       (noise(x, y, 9) < 0.12f ? 0.85f : 1.0f);
        }
    }
#undef P
#undef EACH_PIXEL
}

static uint8_t byte(float v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* The clear pixels round a shape take its colour: scaled down, its edge is not darkened by what they would have been. */
static void edge_colour(uint8_t *px, int32_t w, int32_t h);
void HdSprites_Edge(uint8_t *px, int32_t w, int32_t h) { edge_colour(px, w, h); }
static void edge_colour(uint8_t *px, int32_t w, int32_t h)
{
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            uint8_t *p = px + (y * w + x) * 4;
            if (p[3])
                continue;
            static const int8_t kTo[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };
            for (int32_t k = 0; k < 4; k++) {
                const int32_t yy = y + kTo[k][0], xx = x + kTo[k][1];
                if (yy >= 0 && xx >= 0 && yy < h && xx < w && px[(yy * w + xx) * 4 + 3] == 255) {
                    memcpy(p, px + (yy * w + xx) * 4, 3);
                    break;
                }
            }
        }
}

/* A frame to be made finer: its raw pixels (MAXW across), how it shows his head, his hair, each raw colour's own. */
typedef struct { const uint8_t *raw; int32_t w, h, view, ballOver, style, noBall, lines; Rgb now[HAIR_RAW_SHINE + 1]; KitParts parts; Rgb second[2]; } Cast;     /* second: the shorts' and the socks' second colours */

/* A kit colour as the match has it (the menus' green, and more, are others). */
static Rgb in_match(uint8_t colour, float fade)
{
    const uint16_t v = KitVariants_Rgb12(colour);
    if (KitColour_Var(colour) && v)
        return rgb((float)((v >> 8 & 15) * 17), (float)((v >> 4 & 15) * 17), (float)((v & 15) * 17));
    return whole((uint8_t)ConvertTeamColor(colour), fade);
}      /* (lines: 2 striped, 3 hooped, 0 as it is) */

/* Hoops and stripes, thinner than the game's pixels: 2 of ours a hoop, 3 a stripe. Hoops are counted from his waist up, the
 * lowest never his shorts' colour; stripes from the middle of him. A man not upright: along him and across him. */
static void lined(uint8_t *fg, uint8_t *ft, const Cast *cast, Rgb tone[32], uint8_t toneOf[32], int32_t *tones)
{
    float sx = 0, sy = 0, bx = 0, by = 0;
    int32_t shorts = 0, shirt = 0, waist = FH, lo = FW, hi = 0, t[2] = { -1, -1 };
    for (int32_t i = 0; i < FH * FW; i++) {
        if (fg[i] == SHORTS) {
            shorts++, sx += (float)(i % FW), sy += (float)(i / FW);
            waist = i / FW < waist ? i / FW : waist;
        } else if (fg[i] == SHIRT || fg[i] == SHIRT2)
            shirt++, bx += (float)(i % FW), by += (float)(i / FW);
    }
    if (!shorts || !shirt)
        return;
    for (int32_t y = waist; y < waist + N && y < FH; y++)
        for (int32_t x = 0; x < FW; x++)
            if (fg[y * FW + x] == SHORTS)
                lo = x < lo ? x : lo, hi = x + 1 > hi ? x + 1 : hi;
    for (int32_t k = 0; k < 2; k++) {
        for (int32_t i = 0; i < *tones && t[k] < 0; i++)
            t[k] = toneOf[i] == (k ? SHIRT2 : SHIRT) ? i : -1;
        if (t[k] < 0) {                         /* (none of it to be seen in this frame) */
            if (*tones == 32)
                return;
            toneOf[*tones] = k ? SHIRT2 : SHIRT;
            tone[*tones] = soft(cast->now[10 + k]);
            t[k] = (*tones)++;
        }
    }
    const Rgb a = cast->now[11], b = cast->now[14];
    const int32_t last = fabsf(a.r - b.r) + fabsf(a.g - b.g) + fabsf(a.b - b.b) < 60 ? 0 : 1;
    /* the way up him, and across */
    float ux = 0, uy = -1, ox = (float)(lo + hi) / 2, oy = (float)waist;
    if (cast->view == 'x') {
        const float dx = bx / (float)shirt - sx / (float)shorts, dy = by / (float)shirt - sy / (float)shorts, ax = fabsf(dx), ay = fabsf(dy);
        if (ax > 3 * ay)      ux = dx > 0 ? 1 : -1, uy = 0;
        else if (ay > 3 * ax) ux = 0, uy = dy > 0 ? 1 : -1;
        else                  ux = dx > 0 ? 0.7071f : -0.7071f, uy = dy > 0 ? 0.7071f : -0.7071f;
        ox = (bx / (float)shirt + sx / (float)shorts) / 2;
        oy = (by / (float)shirt + sy / (float)shorts) / 2;
    }
    for (int32_t i = 0; i < FH * FW; i++) {
        if (fg[i] != SHIRT && fg[i] != SHIRT2)
            continue;
        const float x = (float)(i % FW) + 0.5f - ox, y = (float)(i / FW) + 0.5f - oy;
        const int32_t n = cast->lines == 3 ? (int32_t)floorf((x * ux + y * uy) / 2) + 1 - last : (int32_t)floorf((x * -uy + y * ux + 1.5f) / 3);
        const int32_t k = !(n & 1);
        fg[i] = k ? SHIRT2 : SHIRT;
        ft[i] = (uint8_t)t[k];
    }
}

/* The shorts and the socks in their design (kit_parts.h). Socks with one are pulled up a little, over the skin next to them: the
 * game's are a line and no more, and would have no room for it. `form` is what the light goes by. */
enum { UP = 3 };
static void trims(uint8_t *fg, uint8_t *ft, uint8_t *form, const Cast *cast, Rgb tone[32], uint8_t toneOf[32], int32_t *tones)
{
    static const int8_t kTo[4] = { -1, 1, -FW, FW };
    const KitParts *p = &cast->parts;
    static uint8_t deep[FH * FW];
    int32_t own = -1, of[2] = { -1, -1 };
    if (!(p->shorts || p->socks) || *tones > 30)
        return;
    for (int32_t k = 0; k < *tones && own < 0; k++)
        own = toneOf[k] == SOCKS ? k : -1;
    for (int32_t k = 0; k < 2; k++) {
        if (!(k ? p->socks : p->shorts))
            continue;
        of[k] = *tones;
        toneOf[*tones] = k ? SOCKS : SHORTS;
        tone[(*tones)++] = soft(cast->second[k]);
    }
#define INNER(i) ((i) >= FW && (i) < FH * FW - FW && (i) % FW > 0 && (i) % FW < FW - 1)
    if (p->socks && own >= 0) {
        for (int32_t step = 0; step < UP; step++) {
            memcpy(deep, fg, sizeof deep);
            for (int32_t i = 0; i < FH * FW; i++) {
                if (!INNER(i) || deep[i] != SKIN)
                    continue;
                int32_t sock = 0, shorts = 0;
                for (int32_t k = 0; k < 4; k++) {
                    sock |= deep[i + kTo[k]] == SOCKS && (cast->view == 'x' || kTo[k] == FW);
                    shorts |= deep[i + kTo[k]] == SHORTS;
                }
                if (sock && !shorts)
                    fg[i] = form[i] = SOCKS, ft[i] = (uint8_t)own;
            }
        }
        /* how far from his leg each of them is */
        memset(deep, 255, sizeof deep);
        for (int32_t d = 0; d < 8; d++)
            for (int32_t i = 0; i < FH * FW; i++) {
                if (!INNER(i) || fg[i] != SOCKS || deep[i] != 255)
                    continue;
                for (int32_t k = 0; k < 4; k++) {
                    const int32_t q = i + kTo[k];
                    if (cast->view != 'x' && kTo[k] != -FW)
                        continue;
                    if (d ? fg[q] == SOCKS && deep[q] == d - 1 : fg[q] != SOCKS && fg[q] != BLACK && (fg[q] != NOTHING || cast->view != 'x'))
                        deep[i] = (uint8_t)d;
                }
            }
        for (int32_t i = 0; i < FH * FW; i++)
            if (fg[i] == SOCKS && deep[i] != 255 && (p->socks == SOCKS_TOPS ? deep[i] < 3 : !(deep[i] & 2)))
                ft[i] = (uint8_t)of[1];
    }
    if (!p->shorts || cast->view == 'x')        /* (on the ground, or in the air: too little of them to say) */
        return;
    for (int32_t y = 0; y < FH; y++) {
        int32_t lo = FW, hi = -1;
        for (int32_t x = 0; x < FW; x++)
            if (fg[y * FW + x] == SHORTS)
                lo = x < lo ? x : lo, hi = x;
        for (int32_t x = lo; x <= hi; x++) {
            const int32_t i = y * FW + x;
            int32_t down = 0;
            if (fg[i] != SHORTS)
                continue;
            while (y + down + 1 < FH && fg[i + (down + 1) * FW] == SHORTS)
                down++;
            const int32_t side = cast->view == 'l' || cast->view == 'r' ? abs(2 * x - lo - hi) <= 2 : x < lo + 2 || x > hi - 2;    /* (side on: down the middle) */
            if (p->shorts == SHORTS_TRIM ? down < 2 : side)
                ft[i] = (uint8_t)of[0];
        }
    }
#undef INNER
}

static void make_it(Fine *out, const Cast *cast)
{
    const uint8_t *raw = cast->raw;
    const int32_t h = cast->h, w = cast->w, view = cast->view, ballOver = cast->ballOver;
    const Rgb *now = cast->now;
    const int32_t style = cast->style, shaved = style == SHAVED, styled = style < SHAVED || style > PLAIN;
    static const float kSkin[3][3][3] = { { { 244, 176, 124 }, { 214, 136, 92 }, { 170, 100, 66 } },
                                          { { 196, 126, 84 },  { 164, 98, 62 },  { 126, 72, 46 } },
                                          { { 128, 78, 50 },   { 104, 60, 38 },  { 78, 44, 28 } } };
    static const float kSkull[3][2][3] = { { { 222, 160, 116 }, { 204, 142, 102 } }, { { 172, 110, 74 }, { 154, 96, 64 } }, { { 106, 66, 44 }, { 92, 57, 38 } } };
    static uint8_t g[GH * GW], t[GH * GW], sh[GH * GW], fg[FH * FW], ft[FH * FW], fs[FH * FW], form[FH * FW];
    static float lit[FH * FW], img[FH * FW][3];
    Rgb tone[32];
    uint8_t toneOf[32];
    int32_t tones = 0, kind = -1, top = -1;
#define RAW(y, x) ((y) < 0 || (x) < 0 || (y) >= h || (x) >= w || (cast->noBall && (y) < 4 && raw[(y) * MAXW + (x)] <= 3) ? 0 : raw[(y) * MAXW + (x)])
    memset(g, NOTHING, sizeof g);
    memset(t, NOTHING, sizeof t);
    memset(sh, NOTHING, sizeof sh);
    for (int32_t i = 0; i < h * MAXW; i++) {
        if (raw[i] && raw[i] != 8 && top < 0)
            top = i / MAXW;
        if (kind < 0 && raw[i] == 6) {          /* (his skin: the lightest of its three says which) */
            const Rgb c = now[6];
            kind = c.r > 220 ? 0 : c.r > 150 ? 1 : 2;
        }
    }
    if (kind < 0)
        kind = 0;
    struct { uint8_t mouth, y, x; } face[24];
    int32_t faces = 0;
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            uint8_t r = RAW(y, x);
            const int32_t at = (y + PADY) * GW + x + PADX;
            if (!r)
                continue;
            if (r == 8 || RAW(y + 1, x) == 8)
                sh[at] = 1;
            if (r == 8)
                continue;
            const int32_t four = is_skin(RAW(y - 1, x)) + is_skin(RAW(y + 1, x)) + is_skin(RAW(y, x - 1)) + is_skin(RAW(y, x + 1));
            const int32_t six = four + is_skin(RAW(y - 1, x - 1)) + is_skin(RAW(y - 1, x + 1));
            int32_t is = -1;
            const int32_t held = ballOver && y < top + 5;       /* (the ball over his head, and his hands: no face there) */
            if ((r == 1 || r == 2) && six && !held) {
                is = 0;
                r = r == 2 ? 6 : 5;
            } else if (r == 3 && six >= 2 && y <= top + (ballOver ? 9 : 6) && !held) {
                is = 1;
                r = 5;
            }
            if (is >= 0 && faces < 24) {
                face[faces].mouth = (uint8_t)is;
                face[faces].y = (uint8_t)y;
                face[faces++].x = (uint8_t)x;
            }
            Rgb c;
            uint8_t part;
            if (is_skin(r)) {
                const float *k = kSkin[kind][6 - r];
                part = SKIN;
                c = rgb(k[0], k[1], k[2]);
            } else if (is_hair(r) && shaved) {
                const float *k = kSkull[kind][r == 12];
                part = HAIR;
                c = rgb(k[0], k[1], k[2]);
            } else {
                part = is_hair(r) ? HAIR : r == 10 ? SHIRT : r == 11 ? SHIRT2 : r == 14 ? SHORTS : r == 15 ? SOCKS : BLACK;
                c = soft(now[r]);
            }
            int32_t k = 0;          /* (near enough, not equal: 32-bit Windows keeps more of a sum than it stores) */
            while (k < tones && !(toneOf[k] == part && fabsf(tone[k].r - c.r) + fabsf(tone[k].g - c.g) + fabsf(tone[k].b - c.b) < 0.05f))
                k++;
            if (k == tones) {
                if (tones == 32)
                    k = 0;
                else {
                    toneOf[tones] = part;
                    tone[tones++] = c;
                }
            }
            g[at] = part;
            t[at] = (uint8_t)k;
        }
    up4(g, fg);
    up4(t, ft);
    up4(sh, fs);
    if (shaved)
        skull(fg);
    Rgb hair = rgb(34, 30, 36);
    if (styled) {
        const Rgb c = now[9];      /* (one colour: the middle one of the game's three) */
        hair = c.r + c.g + c.b < 60 ? hair : c.r > 150 && c.g < c.r * 0.5f && c.b < 60 ? rgb(200, 104, 46) : c;     /* (the game's fair is an orange: softer) */
        cut(fg, style, view, ballOver);
    }
    for (int32_t y = 0; y < FH; y++)            /* (a rounded corner's colour is its own part's, the nearest) */
        for (int32_t x = 0; x < FW; x++) {
            const int32_t i = y * FW + x;
            form[i] = fg[i] == SHIRT2 ? SHIRT : shaved && fg[i] == HAIR ? SKIN : fg[i];
            if (fg[i] == NOTHING || (styled && fg[i] == HAIR) || (ft[i] != NOTHING && toneOf[ft[i]] == fg[i]))
                continue;
            int32_t found = -1;
            for (int32_t d = 1; d < 7 && found < 0; d++)
                for (int32_t j = -d; j <= d && found < 0; j++)
                    for (int32_t k = -d; k <= d && found < 0; k++) {
                        const int32_t yy = y + j, xx = x + k;
                        if (yy < 0 || xx < 0 || yy >= FH || xx >= FW)
                            continue;
                        const uint8_t v = t[yy / N * GW + xx / N];
                        if (v != NOTHING && toneOf[v] == fg[i])
                            found = v;
                    }
            if (found >= 0)
                ft[i] = (uint8_t)found;
            else if (ft[i] == NOTHING)
                ft[i] = 0;
        }
    if (cast->lines)
        lined(fg, ft, cast, tone, toneOf, &tones);
    trims(fg, ft, form, cast, tone, toneOf, &tones);
    /* round: along each run of one part, light at the left and dark at the right; its top edge lit, its foot dark */
    for (int32_t y = 0; y < FH; y++)
        for (int32_t x = 0; x < FW;) {
            int32_t e = x;
            const uint8_t v = form[y * FW + x];
            while (e < FW && form[y * FW + e] == v)
                e++;
            for (int32_t i = x; i < e; i++) {
                const float u = ((float)(i - x) + 0.5f) / (float)(e - x);
                float f = v == NOTHING || e - x < 4 ? 1.0f : u < 0.14f ? 1.04f : u < 0.42f ? 1.08f : u < 0.68f ? 1.0f : u < 0.86f ? 0.92f : 0.80f;
                if (v != NOTHING) {
                    if (y == 0 || form[(y - 1) * FW + i] != v)
                        f *= 1.06f;
                    if (y == FH - 1 || form[(y + 1) * FW + i] != v)
                        f *= 0.82f;
                }
                lit[y * FW + i] = f;
            }
            x = e;
        }
    int32_t hairTop = -1, hairL = FW, hairR = 0;
    for (int32_t i = 0; i < FH * FW; i++) {
        if (fg[i] == NOTHING)
            continue;
        const Rgb c = styled && fg[i] == HAIR ? hair : tone[ft[i]];
        img[i][0] = byte(c.r * lit[i]);
        img[i][1] = byte(c.g * lit[i]);
        img[i][2] = byte(c.b * lit[i]);
        if (fg[i] == HAIR) {
            if (hairTop < 0)
                hairTop = i / FW;
            if (i / FW < hairTop + 8) {
                hairL = i % FW < hairL ? i % FW : hairL;
                hairR = i % FW > hairR ? i % FW : hairR;
            }
        }
    }
    for (int32_t y = 0; y < FH; y++)
        for (int32_t x = 0; x < FW; x++) {
            const int32_t i = y * FW + x;
            float mul = 1, add = 0;
            if (fg[i] == NOTHING)
                continue;
            if (fg[i] == HAIR && shaved) {
                if (y >= hairTop + 2 && y <= hairTop + 4 && x >= hairL + 3 && (float)x <= (float)hairL + (float)(hairR - hairL) * 0.42f)
                    mul = 1.18f, add = 24;
                else if (y > hairTop + 4 && (x + y * 2) % 4 == 0)
                    mul = 0.95f;
            } else if (fg[i] == HAIR && styled) {
                const float *skin = kSkin[kind][1], f = lit[i] < 0.86f ? 0.86f : lit[i] > 1.08f ? 1.08f : lit[i], more = s_tex[i] > 1 ? (s_tex[i] - 1) * 60 * (1 - hair.r / 255) : 0;
                const float one[3] = { hair.r, hair.g, hair.b };
                for (int32_t k = 0; k < 3; k++)
                    img[i][k] = byte(one[k] * s_tex[i] * f + more) * (1 - s_mix[i]) + skin[k] * lit[i] * s_mix[i];
            } else if (fg[i] == HAIR) {
                if ((y == hairTop + 2 || y == hairTop + 3) && x >= hairL + 2 && (float)x <= (float)hairL + (float)(hairR - hairL) * 0.5f)
                    mul = 1.22f, add = 26;
                else if ((x * 3 + y) % 7 == 0)
                    mul = 0.86f;
            } else if (fg[i] == BLACK && (y == 0 || form[i - FW] != BLACK) && img[i][0] < 90) {     /* (his boots: a line of light) */
                img[i][0] = 86, img[i][1] = 84, img[i][2] = 92;
            }
            if (x == FW - 1 || fg[i + 1] == NOTHING || y == FH - 1 || fg[i + FW] == NOTHING)
                mul *= 0.74f, add *= 0.74f;
            for (int32_t k = 0; k < 3; k++)
                img[i][k] = img[i][k] * mul + add;
        }
    for (int32_t i = 0; i < faces; i++) {
        const int32_t y = face[i].y, x = face[i].x, Y = (y + PADY) * N, X = (x + PADX) * N;
        if (face[i].mouth) {
            int32_t eye = 0;                    /* (no eye by it: a boot or a knee of a man on the ground) */
            for (int32_t k = 0; k < faces; k++)
                eye |= !face[k].mouth && abs(face[k].y - y) <= 2 && abs(face[k].x - x) <= 3;
            if (!eye)
                continue;
            for (int32_t k = 0; k < 4; k++)
                img[(Y + 1) * FW + X + k][0] = 112, img[(Y + 1) * FW + X + k][1] = 44, img[(Y + 1) * FW + X + k][2] = 38;
            continue;
        }
        int32_t pair = 0;                       /* (both eyes seen: he looks at us; one: to his own side) */
        for (int32_t k = 0; k < faces; k++)
            pair |= k != i && !face[k].mouth && face[k].y == y;
        const int32_t left = RAW(y, x - 1) == 0 || RAW(y, x - 1) == 8, a = pair ? 1 : left ? 0 : 2;
        for (int32_t j = 0; j < 3; j++)
            for (int32_t k = 0; k < 4; k++) {
                const int32_t q = (Y + j) * FW + X + k, pupil = k == a || k == a + 1;
                img[q][0] = pupil ? 30 : 248, img[q][1] = pupil ? 24 : 248, img[q][2] = pupil ? 26 : 248;
                if (fg[q] == NOTHING)
                    fg[q] = SKIN;
            }
    }
#undef RAW
    const int32_t W = (w + ROOM_X * 2) * N + 2, H = (h + ROOM_Y) * N + 2;
    free(out->rgba);
    out->rgba = calloc((size_t)W * (size_t)H, 4);
    out->w = (uint8_t)(w + ROOM_X * 2);
    out->h = (uint8_t)(h + ROOM_Y);
    if (!out->rgba)
        return;
    for (int32_t y = 0; y < H - 2; y++)
        for (int32_t x = 0; x < W - 2; x++) {
            const int32_t i = (y + N) * FW + x + N;
            uint8_t *o = out->rgba + ((y + 1) * W + x + 1) * 4;
            if (fg[i] != NOTHING) {
                o[0] = byte(img[i][0]);
                o[1] = byte(img[i][1]);
                o[2] = byte(img[i][2]);
                o[3] = 255;
            } else if (fs[i] == 1) {
                o[0] = 8, o[1] = 20, o[2] = 6, o[3] = 150;
            }
        }
    edge_colour(out->rgba, W, H);
}

static void make(Fine *out, int32_t image, const SpriteGraphics *gfx, float fade, int32_t noBall)
{
    const uint8_t *raw = s_raw[image];
    Cast c = { .raw = raw, .w = gfx->pixWidth < MAXW ? gfx->pixWidth : MAXW, .h = s_have[image], .noBall = noBall };
    const int32_t h = c.h;
    c.style = hair_of(image, &c.view, &c.ballOver);
    if (side_of(image) >= 0) {
        c.lines = lines_of(s_shirt[side_of(image)]);
        c.parts = s_parts[side_of(image)];
        c.second[0] = in_match(c.parts.shorts2, fade);
        c.second[1] = in_match(c.parts.socks2, fade);
    }
    /* each raw colour's own now: the one most of its pixels have (the game's bigger hair hangs over some) */
    uint8_t now[HAIR_RAW_SHINE + 1] = { 0 };
    for (int32_t k = 1; k <= HAIR_RAW_SHINE; k++) {
        uint8_t count[256] = { 0 };
        for (int32_t i = 0; i < h * MAXW; i++)
            if (raw[i] == k && ++count[gfx->sprData[i]] > count[now[k]])
                now[k] = gfx->sprData[i];
    }
    for (int32_t k = 1; k <= HAIR_RAW_SHINE; k++)
        if (s_own[image][k])
            now[k] = s_own[image][k];
    for (int32_t k = 1; k <= HAIR_RAW_SHINE; k++)
        c.now[k] = whole(k == 9 && !now[9] ? now[13] ? now[13] : now[12] : now[k], fade);
    make_it(out, &c);
}

/* ---- for the screens and the mods that show men of their own (hd_sprites.h) ---- */

int32_t HdSprites_On(void) { return on(); }

static int32_t style_of(int32_t look)
{
    static const uint8_t kOf[HAIR_STYLES] = { CROP, TAIL, LONGER, AFRO, SHAVED, CROP, DREADS, CURLS, CURLY, MULLET, CURTAINS };       /* (HAIR_SHORT ..) */
    return look == LOOK_NONE ? CROP : kOf[PlayerHair_Style(look)];
}

static int32_t give(Fine *f, HdPicture *out)
{
    out->rgba = f->rgba;
    out->w = f->w;
    out->h = f->h;
    return f->rgba != NULL;
}

int32_t HdSprites_MakeRaw(HdPicture *out, const uint8_t *raw, int32_t w, int32_t h, int32_t frame, int32_t look, uint8_t shirt, const uint8_t rgb[HAIR_RAW_SHINE + 1][3])
{
    uint8_t px[MAXW * MAXH] = { 0 };
    Cast c = { .raw = px, .w = w < MAXW ? w : MAXW, .h = h < MAXH ? h : MAXH };
    Fine f = { 0 };
    for (int32_t y = 0; y < c.h; y++)
        memcpy(px + y * MAXW, raw + y * w, (size_t)c.w);
    c.style = style_of(look);
    c.lines = lines_of(shirt);
    c.parts = s_nextParts;
    uint8_t two[2][3];
    KitArt_Rgb(c.parts.shorts2, two[0]);
    KitArt_Rgb(c.parts.socks2, two[1]);
    c.second[0] = rgb_(two[0]);
    c.second[1] = rgb_(two[1]);
    memset(&s_nextParts, 0, sizeof s_nextParts);
    c.view = PlayerHair_View(frame);
    for (int32_t k = 1; k <= HAIR_RAW_SHINE; k++)
        c.now[k] = rgb_(rgb[k]);
    make_it(&f, &c);
    return give(&f, out);
}

int32_t HdSprites_MakeImage(HdPicture *out, int32_t image, int32_t noBall)
{
    SpriteGraphics **table = (SpriteGraphics **)_spriteGraphicsPtr;
    Fine f = { 0 };
    out->rgba = NULL;
    if (!on() || !s_raw || image < 0 || image >= SPRITE_TABLE_SLOTS || !player_image(image) || !s_have[image] || !table[image] || !table[image]->sprData)
        return 0;
    make(&f, image, table[image], faded(), noBall);
    return give(&f, out);
}

/* The colours a frame has now, as one number: a new kit, or a palette still fading in, and it is made again. */
static uint32_t colours_of(int32_t image, const SpriteGraphics *gfx, float fade)
{
    uint8_t seen[256] = { 0 };
    uint32_t sum = 2166136261u;
    (void)fade;
    for (int32_t i = 0; i < s_have[image] * MAXW; i++) {
        const uint8_t c = gfx->sprData[i];
        if (!c || seen[c])
            continue;
        seen[c] = 1;
        uint8_t r, g, b;
        ModApi_PaletteColour(c, &r, &g, &b);
        sum = (sum ^ (uint32_t)(r << 16 | g << 8 | b)) * 16777619u;
        sum = (sum ^ c) * 16777619u;
    }
    if (side_of(image) >= 0) {
        const KitParts *p = &s_parts[side_of(image)];
        sum = (sum ^ (uint32_t)(p->shorts << 24 | p->shorts2 << 16 | p->socks << 8 | p->socks2)) * 16777619u;
    }
    return sum;
}

/* The ball: round, its spots turned a little in each of the game's four. */
static uint8_t s_ball[2][BALLS + 1][18 * 18 * 4];
static void balls_make(void)
{
    static const float kTurn[BALLS][2] = { { 0, 0 }, { 2.6f, 1.2f }, { -1.4f, 2.8f }, { 1.0f, -2.6f } };
    static const float kSpot[7][2] = { { 0, 0 }, { 7, 0 }, { -7, 0 }, { 3.5f, 6.2f }, { -3.5f, 6.2f }, { 3.5f, -6.2f }, { -3.5f, -6.2f } };
    for (int32_t c = 0; c < 2; c++)
        for (int32_t n = 0; n < BALLS; n++) {
            memset(s_ball[c][n], 0, sizeof s_ball[c][n]);
            for (int32_t y = 0; y < 16; y++)
                for (int32_t x = 0; x < 16; x++) {
                    const float u = (float)x - 7.5f, v = (float)y - 7.5f;
                    if (u * u + v * v >= 58)
                        continue;
                    int32_t spot = 0;
                    for (int32_t k = 0; k < 7; k++) {
                        const float du = u - kTurn[n][0] - kSpot[k][0], dv = v - kTurn[n][1] - kSpot[k][1];
                        spot |= du * du + dv * dv < 5.2f;
                    }
                    const int32_t light = u + v < 4;
                    uint8_t *o = s_ball[c][n] + ((y + 1) * 18 + x + 1) * 4;
                    o[0] = c ? (uint8_t)(spot ? 120 : light ? 255 : 224) : (uint8_t)(spot ? 34 : light ? 246 : 204);
                    o[1] = c ? (uint8_t)(spot ? 44 : light ? 146 : 104) : (uint8_t)(spot ? 30 : light ? 246 : 206);
                    o[2] = c ? (uint8_t)(spot ? 8 : light ? 36 : 20) : (uint8_t)(spot ? 32 : light ? 250 : 216);
                    o[3] = 255;
                }
            edge_colour(s_ball[c][n], 18, 18);
        }
    for (int32_t i = 0; i < 18 * 18; i++) {     /* and its shadow */
        const float u = (float)(i % 18) - 8.5f, v = (float)(i / 18) - 8.5f;
        const uint8_t dark[4] = { 8, 20, 6, u * u + v * v < 50 ? 150 : 0 };
        memcpy(s_ball[0][BALLS] + i * 4, dark, 4);
        memcpy(s_ball[1][BALLS] + i * 4, dark, 4);
    }
}

/* ---- the men of each frame ---- */

typedef struct {
    int16_t image, x, y;
    uint8_t w, h;
    uint8_t ball;                       /* (x, y, w, h: with a player's room) */
    const uint8_t *own;                 /* a mod's own picture (HdSprites_Put) */
    uint8_t under[UNDERW * UNDERH];         /* the frame where he stands, as he would have been drawn */
} Man;
typedef struct { const uint8_t *frame; int32_t n; Man man[MEN]; } Snap;
static Snap    s_snap[SNAPS];
static int32_t s_next;
static Snap   *s_now;

static Snap *snap_of(const uint8_t *frame)
{
    for (int32_t i = 0; i < SNAPS; i++)
        if (frame && s_snap[i].frame == frame)
            return &s_snap[i];
    return NULL;
}

void HdSprites_Begin(void)
{
    int32_t stride;
    const uint8_t *f = ModApi_Frame(&stride);
    s_now = snap_of(f);
    if (!on() || !f) {
        if (s_now)
            s_now->n = 0;
        s_now = NULL;
        return;
    }
    if (!s_now) {
        s_now = &s_snap[s_next];
        s_next = (s_next + 1) % SNAPS;
        s_now->frame = f;
    }
    s_now->n = 0;
}

void HdSprites_End(void) { s_now = NULL; }

static int32_t keep_under(Man *m);

int32_t HdSprites_Draw(const SpriteGraphics *gfx, int32_t x, int32_t y)
{
    if (!s_now || !gfx || !gfx->sprData || s_now->n == MEN)
        return 0;
    const int32_t image = gfx->ordinal, ball = image >= BALL_FIRST && image <= BALL_LAST;
    if (HdGround_On()) {                        /* (the referee, a corner flag; a goal, in its turn) */
        int32_t dx, dy;
        const HdPicture *p = HdGround_Sprite(image, &dx, &dy);
        if (p)
            return HdSprites_Put(p, x + dx, y + dy);
        if (image == 1091 || image == 1092) {
            Man *g = &s_now->man[s_now->n++];
            memset(g, 0, offsetof(Man, under));
            g->image = GOAL;
            HdGround_GoalKeep(image, x, y);
            return 1;
        }
    }
    if (!ball && (!s_raw || image < 0 || image >= SPRITE_TABLE_SLOTS || !player_image(image) || !s_have[image] ||
                  s_have[image] != gfx->nlines || gfx->wquads != 1))
        return 0;
    if (ball && (gfx->pixWidth > 5 || gfx->nlines > 5))
        return 0;
    Man *m = &s_now->man[s_now->n];
    m->image = (int16_t)image;
    m->ball = (uint8_t)ball;
    m->own = NULL;
    m->w = (uint8_t)(ball ? 4 : (gfx->pixWidth < MAXW ? gfx->pixWidth : MAXW) + ROOM_X * 2);
    m->h = (uint8_t)(ball ? 4 : gfx->nlines + ROOM_Y);
    if (!ball) {
        x -= ROOM_X;
        y -= ROOM_Y;
    }
    m->x = (int16_t)x;
    m->y = (int16_t)y;
    if (gfx->pixWidth > 0)
        keep_under(m);
    return 1;
}

/* What the frame has where he stands; and he is one of them, unless he is off the picture. */
static int32_t keep_under(Man *m)
{
    int32_t stride, w, h;
    const uint8_t *f = ModApi_Frame(&stride);
    const int32_t x = m->x, y = m->y;
    ModApi_ScreenSize(&w, &h);
    if (x >= w || y >= h || x + m->w <= 0 || y + m->h <= 0)
        return 0;
    for (int32_t j = 0; j < m->h; j++)
        for (int32_t i = 0; i < m->w; i++)
            m->under[j * UNDERW + i] = x + i < 0 || y + j < 0 || x + i >= w || y + j >= h ? 0 : f[(y + j) * stride + x + i];
    s_now->n++;
    return 1;
}

int32_t HdSprites_Put(const HdPicture *p, int32_t x, int32_t y)
{
    if (!s_now || !p->rgba || p->w > UNDERW || p->h > UNDERH || s_now->n == MEN)
        return 0;
    Man *m = &s_now->man[s_now->n];
    m->image = -1;
    m->ball = 0;
    m->own = p->rgba;
    m->w = p->w;
    m->h = p->h;
    m->x = (int16_t)x;
    m->y = (int16_t)y;
    keep_under(m);
    return 1;
}

void HdSprites_Free(HdPicture *p)
{
    for (int32_t i = 0; i < SNAPS && p->rgba; i++)          /* (nothing shown points at it any more) */
        for (int32_t n = 0; n < s_snap[i].n; n++)
            if (s_snap[i].man[n].own == p->rgba)
                s_snap[i].n = 0;
    free(p->rgba);
    p->rgba = NULL;
}

/* A goal is drawn on a clean sheet, to see which pixels are its own -- the game's net, or a bulging one (mod_nets.c): the men
 * drawn before it are cut away there. The rest of the frame is then put back. */
enum { GOAL_ROOM = 12, GOAL_W = 73 + GOAL_ROOM * 2, GOAL_H = 28 + GOAL_ROOM * 2 };
static uint8_t s_goal[GOAL_H][GOAL_W];
static int32_t s_goalOn, s_goalX, s_goalY;

static uint8_t *goal_pixel(uint8_t *f, int32_t stride, int32_t w, int32_t h, int32_t x, int32_t y)
{
    const int32_t sx = s_goalX + x, sy = s_goalY + y;
    return sx < 0 || sy < 0 || sx >= w || sy >= h ? NULL : f + sy * stride + sx;
}

void HdSprites_GoalBegin(int32_t image, int32_t x, int32_t y)
{
    int32_t stride, w, h;
    uint8_t *f;
    if (!s_now || !s_now->n || HdGround_On() || (image != 1091 && image != 1092) || !(f = ModApi_Frame(&stride)))
        return;
    ModApi_ScreenSize(&w, &h);
    s_goalX = x - GOAL_ROOM;
    s_goalY = y - GOAL_ROOM;
    s_goalOn = 1;
    for (int32_t j = 0; j < GOAL_H; j++)
        for (int32_t i = 0; i < GOAL_W; i++) {
            uint8_t *p = goal_pixel(f, stride, w, h, i, j);
            if (p) {
                s_goal[j][i] = *p;
                *p = 0;
            }
        }
}

void HdSprites_GoalEnd(void)
{
    int32_t stride, w, h;
    uint8_t *f = s_goalOn ? ModApi_Frame(&stride) : NULL;
    s_goalOn = 0;
    if (!f || !s_now)
        return;
    ModApi_ScreenSize(&w, &h);
    for (int32_t j = 0; j < GOAL_H; j++)
        for (int32_t i = 0; i < GOAL_W; i++) {
            uint8_t *p = goal_pixel(f, stride, w, h, i, j);
            if (!p)
                continue;
            if (!*p) {
                *p = s_goal[j][i];
                continue;
            }
            for (int32_t n = 0; n < s_now->n; n++) {
                Man *m = &s_now->man[n];
                const int32_t mx = s_goalX + i - m->x, my = s_goalY + j - m->y;
                if (mx >= 0 && my >= 0 && mx < m->w && my < m->h)
                    m->under[my * UNDERW + mx] = (uint8_t)~*p;          /* (never what is shown: he is not seen here) */
            }
        }
}

/* ---- shown ---- */

static uint8_t s_sheet[DOWN * CELLH][ACROSS * CELLW][4];

static const uint8_t *shown_men(const Snap **s)
{
    const uint8_t *shown = Platform_FrameShown();
    *s = on() && (ModApi_InMatch() || ModApi_InReplay()) && !ModApi_InMenus() ? snap_of(shown) : NULL;
    return *s ? shown : NULL;
}

/* A sheet on the screen: a texture for each number of rows in use, and sent again only when something in them is new (the whole
 * sheet every frame was 80 MB a second for the driver to copy, most of it empty). */
typedef struct { GfxTexture *tex[DOWN]; uint8_t *sent[DOWN]; } Sheet;

static void sheet_show(Sheet *sh, int32_t linear, GfxVertex *v, int32_t nv, int32_t used)
{
    if (!nv)
        return;
    const int32_t rows = (used + ACROSS - 1) / ACROSS;
    const size_t size = (size_t)rows * CELLH * sizeof s_sheet[0];
    GfxTexture **tex = &sh->tex[rows - 1];
    uint8_t **sent = &sh->sent[rows - 1];
    if (!*tex && !(*tex = Gfx_CreateTexture(ACROSS * CELLW, rows * CELLH, linear)))
        return;
    if (!*sent || memcmp(*sent, s_sheet, size)) {
        Gfx_UpdateTexture(*tex, s_sheet, ACROSS * CELLW * 4);
        if (*sent || (*sent = malloc(size)))
            memcpy(*sent, s_sheet, size);
    }
    for (int32_t i = 0; i < nv; i++)
        v[i].tex_coord.y = (v[i].tex_coord.y + 0.02f) / (float)(rows * CELLH);      /* (between two rows of a picture: always the same one) */
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    Gfx_Geometry(*tex, v, nv, NULL, 0);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

extern int32_t HdMenus_On(void);              /* (hd_menus.h: its names are this file's too) */
static void frame_under(void)
{
    static Sheet tex[2][SHEETS + 2];            /* (a goal among them ends a sheet) */
    const Snap *s;
    const uint8_t *shown = shown_men(&s);
    if (!HdMenus_On())
        HdLineUp_Draw();                        /* (else over them: mod_menus.c) */
    if (!shown)
        return;
    int32_t w, h;
    ModApi_ScreenSize(&w, &h);
    float px, py, pw, ph;
    Gfx_PictureRect(&px, &py, &pw, &ph);
    const float scale = pw / (float)w, fade = faded();
    const float times = scale / (float)N;
    const int32_t whole_ = times > 0.98f && fabsf(times - floorf(times + 0.5f)) < 0.02f, big = times > 1.4f;
    /* (the pitch is drawn part of a pixel along as the camera scrolls: so are they -- not under the lights, whose picture is not) */
    float qx = 0, qy = 0;
    uint16_t fx, fy;
    const uint8_t *hud = Platform_HudShown();
    if (Platform_HudLayerBuffer() && !Night_Paints(shown) && Render_ScrollSubpixel(&fx, &fy)) {
        const float q = scale < 1.5f ? 0 : fabsf(scale - floorf(scale + 0.5f)) < 0.001f ? scale : floorf(scale + 0.5f);
        if (q >= 2) {
            qx = floorf((float)fx / 65536.0f * q + 0.5f) / q;
            qy = floorf((float)fy / 65536.0f * q + 0.5f) / q;
        }
    }
    if (ModApi_InReplay() && _normalReplayRunning == 0)
        hud = NULL;                             /* (an instant replay shows none, and leaves the last ones in their layer) */
    HdCrowd_Draw(shown, hud, qx, qy, fade, !(whole_ || big));
    if (!s->n)
        return;
    static int32_t made;
    if (!made++)
        balls_make();
    const int32_t orange = SuperPitches_OrangeBall(), stride = FRONTBUFFER_ROW_STRIDE_BYTES;
    static GfxVertex v[SHEET * 6];
    int32_t nv = 0, used = 0, sheet = 0;
    const HdView view = HdCrowd_View(shown, hud, qx, qy, fade, !(whole_ || big));
    SpriteGraphics **table = (SpriteGraphics **)_spriteGraphicsPtr;
    for (int32_t n = 0; n < s->n; n++) {
        const Man *m = &s->man[n];
        if (used == SHEET || (m->image == GOAL && used)) {     /* (a sheet full, or a goal over them) */
            sheet_show(&tex[whole_ || big][sheet++], !(whole_ || big), v, nv, used);
            nv = used = 0;
        }
        if (m->image == GOAL) {
            HdGround_DrawGoal(&view);
            continue;
        }
        if (sheet == SHEETS + 2)
            break;
        const int32_t ball = m->ball, cell = used++, cx = cell % ACROSS * CELLW, cy = cell / ACROSS * CELLH;
        const int32_t W = m->w * N + 2, H = m->h * N + 2;
        const uint8_t *from;
        if (m->own)
            from = m->own;
        else if (ball)
            from = s_ball[orange != 0][m->image - BALL_FIRST];
        else {
            const SpriteGraphics *gfx = table[m->image];
            Fine *f = &s_fine[m->image];
            if (!gfx || !gfx->sprData || !s_have[m->image])
                continue;
            const uint32_t now = colours_of(m->image, gfx, fade);
            if (!f->rgba || (f->colours != now && fade >= 1.0f)) {     /* (not again at each step of a fade) */
                make(f, m->image, gfx, fade, 0);
                f->colours = now;
            }
            if (!f->rgba || f->w != m->w || f->h != m->h)
                continue;
            from = f->rgba;
        }
        for (int32_t y = 0; y < H; y++)
            memcpy(s_sheet[cy + y][cx], from + y * W * 4, (size_t)W * 4);
        for (int32_t y = 0; y < m->h; y++)      /* what was drawn over him */
            for (int32_t x = 0; x < m->w; x++) {
                const int32_t sx = m->x + x, sy = m->y + y;
                if (sx >= 0 && sy >= 0 && sx < w && sy < h && shown[sy * stride + sx] == m->under[y * UNDERW + x])
                    continue;
                for (int32_t j = 0; j < N; j++)
                    for (int32_t i = 0; i < N; i++)
                        s_sheet[cy + 1 + y * N + j][cx + 1 + x * N + i][3] = 0;
            }
        if (hud)                                /* and the names and the score, which do not scroll */
            for (int32_t y = 0; y < m->h * N; y++) {
                const int32_t sy = (int32_t)floorf((float)m->y + ((float)y + 0.5f) / N - qy);
                if (sy < 0 || sy >= h)
                    continue;
                for (int32_t x = 0; x < m->w * N; x++) {
                    const int32_t sx = (int32_t)floorf((float)m->x + ((float)x + 0.5f) / N - qx);
                    if (sx >= 0 && sx < w && hud[sy * w + sx])
                        s_sheet[cy + 1 + y][cx + 1 + x][3] = 0;
                }
            }
        static const uint8_t kCorner[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        for (int32_t k = 0; k < 6; k++) {
            GfxVertex *o = &v[nv++];
            o->position.x = (float)m->x - qx - 1.0f / N + (float)(kCorner[k][0] * W) / N;
            o->position.y = (float)m->y - qy - 1.0f / N + (float)(kCorner[k][1] * H) / N;
            o->color.r = o->color.g = o->color.b = (uint8_t)(fade * 255.0f);
            o->color.a = 255;
            o->tex_coord.x = (float)(cx + kCorner[k][0] * W) / (float)(ACROSS * CELLW);
            o->tex_coord.y = (float)(cy + kCorner[k][1] * H);    /* (of its rows: sheet_show) */
        }
    }
    if (sheet < SHEETS + 2)
        sheet_show(&tex[whole_ || big][sheet], !(whole_ || big), v, nv, used);
}

/* F12's picture is the 8-bit frame's: the men put back in it, the game's own size. */
int32_t HdSprites_Paste(uint32_t *argb, int32_t pitch)
{
    const Snap *s;
    const uint8_t *shown = shown_men(&s);
    int32_t w, h;
    if (!shown || !argb)
        return shown != NULL;
    ModApi_ScreenSize(&w, &h);
    SpriteGraphics **table = (SpriteGraphics **)_spriteGraphicsPtr;
    const HdView view = HdCrowd_View(shown, NULL, 0, 0, 1, 0);
    HdCrowd_Paste(argb, pitch, shown);
    HdGround_Paste(argb, pitch, &view, 0);
    for (int32_t n = 0; n < s->n; n++) {
        const Man *m = &s->man[n];
        if (m->image == GOAL) {
            HdGround_Paste(argb, pitch, &view, 1);
            continue;
        }
        if (m->own) {                           /* (a mod's own: the middle of each block) */
            for (int32_t y = 0; y < m->h; y++)
                for (int32_t x = 0; x < m->w; x++) {
                    const uint8_t *p = m->own + ((y * N + 3) * (m->w * N + 2) + x * N + 3) * 4;
                    const int32_t sx = m->x + x, sy = m->y + y;
                    if (p[3] == 255 && sx >= 0 && sy >= 0 && sx < w && sy < h && shown[sy * FRONTBUFFER_ROW_STRIDE_BYTES + sx] == m->under[y * UNDERW + x])
                        argb[sy * pitch + sx] = 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
                }
            continue;
        }
        const SpriteGraphics *gfx = table[m->image];
        const int32_t left = m->ball ? 0 : ROOM_X, over = m->ball ? 0 : ROOM_Y;
        for (int32_t y = 0; gfx && gfx->sprData && y < m->h - over && y < gfx->nlines; y++)
            for (int32_t x = 0; x < m->w - left * 2; x++) {
                const int32_t sx = m->x + left + x, sy = m->y + over + y;
                const uint8_t c = gfx->sprData[y * gfx->wquads * 16 + x];
                if (!c || sx < 0 || sy < 0 || sx >= w || sy >= h || shown[sy * FRONTBUFFER_ROW_STRIDE_BYTES + sx] != m->under[(y + over) * UNDERW + left + x])
                    continue;
                uint8_t r, g, b;
                ModApi_PaletteColour(c, &r, &g, &b);
                argb[sy * pitch + sx] = 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | b;
            }
    }
    return 1;
}

static void replay_begin(int32_t first, int32_t fresh)
{
    (void)fresh;
    if (first)
        HdCrowd_Match();
    HdCrowd_Keep();                             /* (a replay's pitch is drawn) */
}

static void match_event(const ModMatchEvent *e)
{
    ModBall b;
    if ((e->kind == MODEVENT_GOAL || e->kind == MODEVENT_OWN_GOAL || e->kind == MODEVENT_PENALTY_GOAL) && ModApi_Ball(&b))
        HdGround_Flash(b.y > 449, 4);
}

const ModDef ModDef_hdsprites = {
    .slug = SLUG,
    .matchFrame = HdGround_Shot,
    .matchEvent = match_event,
    .playerSetsRaw = HdCrowd_Raw,
    .pitchTiles = HdCrowd_Tiles,
    .pitchDrawn = HdCrowd_Keep,
    .matchStart = HdCrowd_Match,
    .replayFrameBegin = replay_begin,
    .frameUnder = frame_under,
};

#endif /* SWOS_SDL_BUILD */
