/*
 * hd_ground.c -- the ground in HD (HD Sprites, mod_hdsprites.c): the photographers and the police round the pitch, the dugouts
 * with the manager and the substitutes in them, both goals with their nets, the referee and the corner flags.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later.
 *
 * The game has most of these in the pitch's tiles. With this on, the cells they are in are given the plain ground instead
 * (HdGround_Tile: copied from a clear part of the same pitch), and ours are drawn over the shown picture, behind the men. The
 * goals' two sprites (images 1091, 1092) take their turn among the men, so who is in the net is seen through it. A net bulges
 * as Bulging Nets says (mod_nets.c). Goals and benches are where they were: nothing the match knows of is touched.
 *
 * Only what is seen. Its clock is real time and its chances its own: never Rand().
 */
#include "hd_ground.h"

#ifdef SWOS_SDL_BUILD

#include "display.h"
#include "game_types.h"
#include "gfx.h"
#include "hd_crowd.h"
#include "hd_ground_art.h"
#include "kit_patterns.h"
#include "kit_variants.h"
#include "mod_api.h"
#include "player_hair.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { COLS = 42, CELLS = 2310, F = HD_FINER, REF_FIRST = 1159, REF_LAST = 1169, FLAG_FIRST = 1070, FLAG_LAST = 1073,
       MAN_FIRST = 1182, SUB_FIRST = 1196, SUB_LAST = 1219, GOAL_TOP = 1091, GOAL_BOTTOM = 1092 };

extern uint8_t *_s_pitchFullPtrs[];
extern uint8_t *_spriteGraphicsPtr;
extern int      _menu_draw_x_offset;
extern void     Night_Light(int32_t x, int32_t y, uint8_t rgb[3]);
extern void     HdSprites_Edge(uint8_t *px, int32_t w, int32_t h);

/* ---- the ground without them ---- */

/* A part of the pitch and how far off the same ground is, with nothing on it. (Everything on a pitch repeats every 64 across, a
 * wall every 4.) */
typedef struct { int16_t x0, y0, x1, y1, dx, dy; } Clear;
static const Clear kClear[] = {
    { 300, 104, 396, 130, -128, 0 }, { 300, 130, 396, 137, 0, 160 },            /* the top goal and its shadow */
    { 300, 750, 374, 769, 0, -192 }, { 300, 769, 396, 788, -128, 0 },           /* the bottom goal */
    { 9, 366, 34, 438, 0, -96 }, { 9, 462, 34, 534, 0, 96 },                    /* the dugouts */
    { 58, 64, 80, 89, 192, 0 }, { 186, 64, 208, 89, 64, 0 }, { 378, 64, 400, 89, -128, 0 }, { 634, 64, 656, 89, -384, 0 },     /* police */
    { 112, 64, 130, 89, 128, 0 }, { 306, 64, 338, 89, -64, 0 }, { 432, 64, 452, 89, -192, 0 }, { 604, 64, 628, 89, -384, 0 },  /* photographers */
    { 66, 798, 90, 810, 20, 0 }, { 66, 810, 90, 818, 128, 0 }, { 252, 798, 264, 810, -12, 0 }, { 252, 810, 268, 818, -128, 0 },
    { 416, 798, 430, 810, -16, 0 }, { 412, 810, 430, 818, -64, 0 }, { 574, 798, 594, 810, 20, 0 }, { 574, 810, 596, 818, -64, 0 },
    { 632, 797, 656, 818, 0, -96 },
    { 77, 121, 82, 129, 64, 0 }, { 81, 129, 82, 130, 0, 1 }, { 82, 130, 87, 133, 4, 0 }, { 586, 121, 591, 129, -64, 0 }, { 590, 129, 591, 130, 0, 1 },    /* the corner flags */
    { 591, 130, 596, 133, 8, 0 }, { 77, 761, 81, 769, -8, 0 }, { 81, 761, 82, 770, 0, -32 }, { 82, 770, 87, 774, 8, 0 }, { 586, 763, 590, 766, 0, 3 },
    { 590, 761, 591, 770, 0, -32 }, { 591, 761, 592, 770, 8, 0 }, { 591, 770, 596, 774, 8, 0 },
};
enum { CLEARS = sizeof kClear / sizeof *kClear };

static uint8_t at(int32_t x, int32_t y)
{
    const uint8_t *t = _s_pitchFullPtrs[y / 16 * COLS + x / 16];
    return t ? t[y % 16 * 16 + x % 16] : 0;
}

/* The game's goals and dugouts are where they were drawn for: white bars there, the end of each roof. */
static int32_t s_looks;
int32_t HdGround_Looks(void)
{
    if (!s_looks) {
        int32_t white = 0, grass = 0;
        for (int32_t x = 304; x < 370; x++)
            white += (at(x, 111) == 2) + (at(x, 751) == 2) + (at(x, 129) == 2 || at(x, 129) == 1);
        for (int32_t y = 380; y < 420; y++)
            grass += at(18, y) == at(18, y - 96) || at(18, y + 96) == at(18, y + 192);
        s_looks = white > 150 && grass < 8 ? 1 : -1;
    }
    return s_looks > 0;
}

const uint8_t *HdGround_Tile(int32_t cell, const uint8_t *tile)
{
    static uint8_t made[64][256];
    static int32_t next;
    if (!tile || cell < 0 || cell >= CELLS)
        return tile;
    const int32_t cx = cell % COLS * 16, cy = cell / COLS * 16;
    uint8_t *to = NULL;
    for (int32_t i = 0; i < CLEARS; i++) {
        const Clear *c = &kClear[i];
        if (c->x1 <= cx || c->x0 >= cx + 16 || c->y1 <= cy || c->y0 >= cy + 16)
            continue;
        if (!to) {
            to = made[next = (next + 1) % 64];
            memcpy(to, tile, 256);
        }
        for (int32_t y = c->y0 > cy ? c->y0 : cy; y < c->y1 && y < cy + 16; y++)
            for (int32_t x = c->x0 > cx ? c->x0 : cx; x < c->x1 && x < cx + 16; x++)
                to[(y - cy) * 16 + x - cx] = at(x + c->dx, y + c->dy);
    }
    return to ? to : tile;
}

/* ---- the figures' pictures ---- */

static uint8_t byte(float v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
static const HdRgb kSkin[HAIR_SKINS] = { { 238, 170, 118 }, { 238, 170, 118 }, { 128, 78, 50 }, { 186, 124, 80 } };

/* One of ours, with the game's colours in its slots: its shirt, the second colour, his hair, his skin. */
static int32_t second_there(int32_t which, int32_t x, int32_t y, int32_t shirt)
{
    /* (as they are drawn: a seated one's body and arm, a standing one's) */
    const int32_t up = which == HDART_SUB_UP0;
    const float s = up ? 0.74f : 0.86f, u = ((float)x - 0.5f) / s, v = ((float)y - (up ? 1.5f : 2.5f)) / s;
    const float x0 = up ? 24 : 20, y0 = up ? 33 : 30, dx = up ? 4 : 10, dy = up ? 13 : 8, top = up ? 27 : 24, left = up ? 17 : 10, wide = up ? 26 : 20, high = up ? 26 : 20;
    float t = ((u - x0) * dx + (v - y0) * dy) / (dx * dx + dy * dy);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const float ox = u - x0 - t * dx, oy = v - y0 - t * dy, r = up ? 4.0f : 3.5f;
    if (!KitPattern_Ext((uint8_t)shirt) && KitPattern_Base((uint8_t)shirt) >= 2) {      /* (stripes and hoops as fine as the players') */
        const int32_t bw = (int32_t)floorf((KitPattern_Base((uint8_t)shirt) == 2 ? (u - left) / wide * 7 : (v - top) / high * 8));
        return bw & 1;
    }
    if (ox * ox + oy * oy < r * r)
        return KitDesign_Second((uint8_t)shirt, (int32_t)((ox / r + 1) * 6), (int32_t)(t * 23), 12, 24, t > 0.75f ? KIT_CUFF : KIT_SLEEVE);
    const int32_t px = (int32_t)((u - left) / wide * 24), py = (int32_t)((v - top) / high * 24);
    return KitDesign_Second((uint8_t)shirt, px < 0 ? 0 : px > 23 ? 23 : px, py < 0 ? 0 : py > 23 ? 23 : py, 24, 24, 0);
}

static int32_t art_dressed(HdPicture *p, int32_t which, const HdRgb slot[4], int32_t shirt)
{
    const HdArt *a = &kHdArt[which];
    const int32_t W = a->w * F + 2, H = a->h * F + 2, n = a->w * F * a->h * F;
    if (!p->rgba && !(p->rgba = malloc((size_t)(W * H * 4))))
        return 0;
    p->w = a->w;
    p->h = a->h;
    memset(p->rgba, 0, (size_t)(W * H * 4));
    const uint8_t *r = a->runs;
    for (int32_t i = 0; i < n; r += 2)
        for (int32_t k = 0; k < r[0]; k++, i++) {
            uint8_t *o = p->rgba + ((i / (a->w * F) + 1) * W + i % (a->w * F) + 1) * 4;
            const int32_t c = r[1];
            if (!c)
                continue;
            if (c < 3) {
                static const uint8_t kShade[4] = { 8, 20, 6, 105 };
                memcpy(o, kShade, 4);
            } else if (c < HDART_SLOTS) {
                memcpy(o, kHdPalette[c - 3], 3);
                o[3] = 255;
            } else {
                int32_t part = (c - HDART_SLOTS) >> 4 & 3;
                if (!part && shirt >= 0 && second_there(which, i % (a->w * F), i / (a->w * F), shirt))
                    part = 1;
                const HdRgb s = slot[part];
                const float light = 0.55f + 0.05f * (float)((c - HDART_SLOTS) & 15);
                o[0] = byte(s.r * light);
                o[1] = byte(s.g * light);
                o[2] = byte(s.b * light);
                o[3] = 255;
            }
        }
    HdSprites_Edge(p->rgba, W, H);
    return 1;
}

static int32_t art_make(HdPicture *p, int32_t which, const HdRgb slot[4]) { return art_dressed(p, which, slot, -1); }

static const SpriteGraphics *sprite_of(int32_t image) { return ((SpriteGraphics **)(void *)_spriteGraphicsPtr)[image]; }
static uint8_t sprite_at(int32_t image, int32_t x, int32_t y)
{
    const SpriteGraphics *g = sprite_of(image);
    return g && g->sprData && y < g->nlines ? g->sprData[y * g->wquads * 16 + x] : 0;
}

const HdPicture *HdGround_Sprite(int32_t image, int32_t *dx, int32_t *dy)
{
    static HdPicture ref[REF_LAST - REF_FIRST + 1], flag[4];
    static int32_t shirtNow = -1;
    static const uint8_t kRef[REF_LAST - REF_FIRST + 1] = { HDART_REF_BACK, HDART_REF_BACK1, HDART_REF_BACK2, HDART_REF_FRONT, HDART_REF_FRONT1,
        HDART_REF_FRONT2, HDART_REF_STAND, HDART_REF_YELLOW, HDART_REF_RED, HDART_REF_BOOK1, HDART_REF_BOOK2 };
    const HdRgb none[4] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
    HdPicture *p;
    int32_t which;
    if (image >= REF_FIRST && image <= REF_LAST) {
        const int32_t shirt = sprite_at(1162, 4, 6);            /* (black, or what clash_kits.c gave him against dark shirts) */
        if (shirt != shirtNow) {
            for (int32_t i = 0; i <= REF_LAST - REF_FIRST; i++)
                HdSprites_Free(&ref[i]);
            shirtNow = shirt;
        }
        p = &ref[image - REF_FIRST];
        which = kRef[image - REF_FIRST];
        if (!p->rgba) {
            HdRgb s[4] = { { 44, 44, 52 } };
            if (shirt != 3)
                s[0] = HdCrowd_Colour((uint8_t)shirt);
            if (!art_make(p, which, s))
                return NULL;
        }
    } else if (image >= FLAG_FIRST && image <= FLAG_LAST) {
        p = &flag[image - FLAG_FIRST];
        which = HDART_FLAG0 + image - FLAG_FIRST;
        if (!p->rgba && !art_make(p, which, none))
            return NULL;
    } else
        return NULL;
    *dx = kHdArt[which].dx;
    *dy = kHdArt[which].dy;
    return p;
}

const HdPicture *HdGround_Press(int32_t which)
{
    static HdPicture p[2];
    const HdRgb none[4] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
    return p[which & 1].rgba || art_make(&p[which & 1], HDART_PRESS_NEAR + (which & 1), none) ? &p[which & 1] : NULL;
}

/* ---- one sheet of all that is behind the men ---- */

enum { SHEET_W = 1024, SHEET_H = 512, SUBS = 34, SUB_W = 54, SUB_H = 62, GLOW = 64 };
typedef struct { int16_t u, v, w, h; } Place;
static uint8_t    *s_px;
static GfxTexture *s_tex[2];
static uint8_t     s_stale[2];
static Place       s_place[HDART_COUNT], s_glow;
typedef struct { int32_t art, shirt; HdRgb c[4]; uint32_t used; } Sub;
static Sub         s_sub[SUBS];
static uint32_t    s_turn;

static void sheet_put(const HdPicture *p, int32_t u, int32_t v)
{
    const int32_t W = p->w * F + 2, H = p->h * F + 2;
    for (int32_t y = 0; y < H; y++)
        memcpy(s_px + ((v + y) * SHEET_W + u) * 4, p->rgba + y * W * 4, (size_t)W * 4);
    s_stale[0] = s_stale[1] = 1;
}

static int32_t sheet_ready(void)
{
    static const uint8_t kRow[3][12] = { { HDART_DUG_FLOOR, HDART_DUG_ROOF, HDART_PRESS_FAR, HDART_PRESS_FAR_T, HDART_PRESS_NEAR, HDART_PRESS_NEAR_T, HDART_POLICE_FAR, HDART_POLICE_NEAR },
        { HDART_MAN0_SIT_POINT, HDART_MAN0_SIT_A, HDART_MAN0_SIT_B, HDART_MAN0_UP_POINT, HDART_MAN0_UP_FOLD, HDART_MAN0_UP_POINT2,
          HDART_MAN1_SIT_POINT, HDART_MAN1_SIT_A, HDART_MAN1_SIT_B, HDART_MAN1_UP_POINT, HDART_MAN1_UP_FOLD, HDART_MAN1_UP_POINT2 } };
    const HdRgb none[4] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
    if (s_px)
        return 1;
    if (!(s_px = calloc(SHEET_W * SHEET_H, 4)))
        return 0;
    for (int32_t r = 0; r < 2; r++) {
        int32_t u = r ? 206 : 0;
        for (int32_t i = 0; i < 12 && (r || i < 8); i++) {
            HdPicture p = { 0 };
            const int32_t k = kRow[r][i];
            if (art_make(&p, k, none)) {
                sheet_put(&p, u, r * 70);
                s_place[k] = (Place){ (int16_t)u, (int16_t)(r * 70), (int16_t)(p.w * F + 2), (int16_t)(p.h * F + 2) };
                u += p.w * F + 4;
            }
            free(p.rgba);
        }
    }
    s_glow = (Place){ SHEET_W - GLOW - 2, 0, GLOW, GLOW };
    for (int32_t y = 0; y < GLOW; y++)
        for (int32_t x = 0; x < GLOW; x++) {
            const float dx = (float)x - 31.5f, dy = (float)y - 31.5f, d = sqrtf(dx * dx + dy * dy) / 31.0f;
            const float ray = fmaxf(1 - fabsf(dx) / 2.6f - fabsf(dy) / 31, 1 - fabsf(dy) / 2.6f - fabsf(dx) / 31);
            float a = d < 1 ? (1 - d) * (1 - d) * 0.9f + (d < 0.32f ? (0.32f - d) * 3.4f : 0) : 0;
            a = fminf(1, fmaxf(a, ray * 0.8f));
            uint8_t *o = s_px + ((s_glow.v + y) * SHEET_W + s_glow.u + x) * 4;
            o[0] = 255;
            o[1] = 253;
            o[2] = 238;
            o[3] = byte(a * 255);
        }
    for (int32_t i = 0; i < SUBS; i++)
        s_sub[i].art = -1;
    return 1;
}

static Place sub_place(int32_t i) { return (Place){ (int16_t)(206 + i % 15 * SUB_W), (int16_t)(140 + i / 15 * SUB_H), 0, 0 }; }

/* A substitute as he is dressed, made once. */
static Place sub_of(int32_t art, int32_t shirt, const HdRgb c[4])
{
    int32_t old = 0;
    for (int32_t i = 0; i < SUBS; i++) {
        if (s_sub[i].art == art && s_sub[i].shirt == shirt && !memcmp(s_sub[i].c, c, sizeof s_sub[i].c)) {
            old = i;
            break;
        }
        if (s_sub[i].used < s_sub[old].used)
            old = i;
    }
    Place p = sub_place(old);
    Sub *s = &s_sub[old];
    s->used = ++s_turn;
    if (s->art != art || s->shirt != shirt || memcmp(s->c, c, sizeof s->c)) {
        HdPicture q = { 0 };
        s->art = art;
        s->shirt = shirt;
        memcpy(s->c, c, sizeof s->c);
        for (int32_t y = 0; y < SUB_H; y++)
            memset(s_px + ((p.v + y) * SHEET_W + p.u) * 4, 0, SUB_W * 4);
        if (art_dressed(&q, art, c, shirt))
            sheet_put(&q, p.u, p.v);
        free(q.rgba);
    }
    p.w = (int16_t)(kHdArt[art].w * F + 2);
    p.h = (int16_t)(kHdArt[art].h * F + 2);
    return p;
}

/* ---- the goals ----
 *
 * Four pictures, made once: the top goal's back net (hanging from its bar to the ground behind, bare grass before it) and what
 * holds it; its roof; the bottom goal's net, over us; its frame. The nets are square. All in quarters of a pixel from the
 * goal's sprite's corner, ROOM_ round it. */
enum { GOAL_AT = 300, TOP_Y = 106, BOTTOM_Y = 751, ROOM_L = 6, ROOM_T = 40, GW = 384, GH = 184 };
enum { TOP_NET, TOP_FRAME, TOP_ROOF, TOP_BARS, LOW_NET, LOW_FRAME, LOW_SHADE, GOAL_PARTS };
static uint8_t (*s_part)[GH][GW][4];

static void dot(int32_t part, int32_t u, int32_t v, float r, float g, float b, float a)
{
    const int32_t x = u + ROOM_L, y = v + ROOM_T;
    if (x < 0 || y < 0 || x >= GW || y >= GH || a <= 0)
        return;
    uint8_t *o = s_part[part][y][x];
    const float was = (float)o[3] / 255, sum = a + was * (1 - a);
    o[0] = byte((r * a + (float)o[0] * was * (1 - a)) / sum);
    o[1] = byte((g * a + (float)o[1] * was * (1 - a)) / sum);
    o[2] = byte((b * a + (float)o[2] * was * (1 - a)) / sum);
    o[3] = byte(sum * 255);
}
static void cord(int32_t part, int32_t u, int32_t v, float a) { dot(part, u, v, 246, 248, 252, a); }
static void rod(int32_t part, int32_t u0, int32_t v0, int32_t u1, int32_t v1)
{
    const int32_t up = u1 - u0 < v1 - v0, n = up ? u1 - u0 : v1 - v0;
    for (int32_t v = v0; v < v1; v++)
        for (int32_t u = u0; u < u1; u++) {
            const float t = ((float)(up ? u - u0 : v - v0) + 0.5f) / (float)n, c = t < 0.45f ? 1 : t < 0.7f ? 0.9f : 0.68f;
            dot(part, u, v, 250 * c, 251 * c, 255 * c, 1);
        }
}

enum { BACK_L = 21, BACK_R = 273, BACK_TOP = 3, BACK_FOOT = 73, BAR = 28, LINE = 97, POST_L = 9, POST_R = 285 };
static void shadow(int32_t part, const float (*c)[2], int32_t n, float dark);
static int32_t goals_ready(void)
{
    if (s_part)
        return 1;
    if (!(s_part = calloc(GOAL_PARTS, sizeof *s_part)))
        return 0;
    static const float kTopShade[4][2] = { { 1, 24.3f }, { 72.5f, 24.3f }, { 92, 30.5f }, { 16, 30.5f } }, kTopSide[4][2] = { { 72.5f, 13 }, { 92, 24 }, { 92, 30.5f }, { 66, 30.5f } };
    static const float kLowShade[6][2] = { { 73, 18 }, { 91, 24 }, { 90, 30 }, { 83, 34 }, { 14, 34 }, { 1, 28 } };
    shadow(TOP_FRAME, kTopShade, 4, 0.34f);
    shadow(TOP_FRAME, kTopSide, 4, 0.34f);
    shadow(LOW_SHADE, kLowShade, 6, 0.32f);
    /* the top goal: its shade on the grass, the net at the back, its two sides seen nearly edge on */
    for (int32_t v = 24; v < LINE; v++)
        for (int32_t u = POST_L; u < POST_R; u++) {
            if (v >= BACK_FOOT && (float)u >= POST_L + (float)(LINE - v) * 0.5f && (float)u < POST_R - (float)(LINE - v) * 0.5f)
                dot(TOP_FRAME, u, v, 0, 0, 0, v < BACK_FOOT + 5 && u >= BACK_L && u < BACK_R ? 0.52f : 0.34f);
            if (v >= 32 && v < BACK_FOOT && u >= BACK_L && u < BACK_R) {
                const float along = (float)(u - BACK_L) / (BACK_R - BACK_L), sag = sinf(along * 3.14159f * 7);
                dot(TOP_FRAME, u, v, 0, 0, 0, 0.30f - 0.12f * (float)(v - 32) / (BACK_FOOT - 32));
                dot(TOP_NET, u, v, 236, 240, 248, 0.10f + 0.05f * sinf(along * 3.14159f * 14));
                if ((u - BACK_L) % 8 == 0 || (v - (int32_t)(2.2f * sag * sag) - BACK_TOP) % 7 == 0)
                    cord(TOP_NET, u, v, 0.62f);
            }
            const float t = u < BACK_L ? (float)(u - POST_L) / (BACK_L - POST_L) : u >= BACK_R ? 1 - (float)(u - BACK_R) / (POST_R - BACK_R) : -1;
            const float foot = LINE - (LINE - BACK_FOOT) * t;
            if (t >= 0 && v >= 31 && (float)v < foot) {
                dot(TOP_FRAME, u, v, 0, 0, 0, 0.2f);
                if ((int32_t)(foot - (float)v) % 7 == 0 || (u < BACK_L ? u - POST_L : u - BACK_R) % 4 == 0)
                    cord(TOP_FRAME, u, v, 0.6f);
            }
        }
    rod(TOP_FRAME, BACK_L - 2, 31, BACK_L + 1, BACK_FOOT);
    rod(TOP_FRAME, BACK_R - 1, 31, BACK_R + 2, BACK_FOOT);
    rod(TOP_FRAME, BACK_L - 2, BACK_FOOT - 1, BACK_R + 2, BACK_FOOT + 2);
    rod(TOP_FRAME, 2, 28, 9, 99);
    rod(TOP_FRAME, 285, 28, 292, 99);
    /* its roof and the bar */
    for (int32_t v = 6; v < 25; v++) {
        const float t = (float)(25 - v) / 19;
        const int32_t l = (int32_t)(9 + t * 8), r = (int32_t)(284 - t * 8);
        for (int32_t u = l; u < r; u++) {
            dot(TOP_ROOF, u, v, 236, 240, 248, 0.10f);
            if ((v - 6) % 7 == 3 || (int32_t)(((float)(u - 147) / (1 - t * 0.057f)) + 1470) % 8 == 0)
                cord(TOP_ROOF, u, v, 0.66f);
        }
        dot(TOP_ROOF, l - 1, v, 232, 235, 242, 1);
        dot(TOP_ROOF, l, v, 232, 235, 242, 1);
        dot(TOP_ROOF, r, v, 200, 204, 212, 1);
        dot(TOP_ROOF, r + 1, v, 200, 204, 212, 1);
    }
    rod(TOP_ROOF, BACK_L - 5, 3, BACK_R + 5, 7);
    rod(TOP_BARS, 2, 24, 292, 31);
    /* the bottom goal from behind: the net over its top towards us, then down */
    for (int32_t v = 7; v < 112; v++)
        for (int32_t u = 5; u < 287; u++) {
            const float s = sinf((float)(u - 6) / 280 * 3.14159f * 7);
            const int32_t row = v - (int32_t)(1.6f * s * s) - 8, over = v < 62, step = over ? 8 : 6;
            if (v >= 66 && v < 76)
                dot(LOW_SHADE, u, v, 0, 0, 0, 0.16f);
            dot(LOW_NET, u, v, 236, 240, 248, over ? 0.05f : 0.09f);
            if ((u - 6) % step == 0 || (row + 70) % (step - 1) == 0)
                cord(LOW_NET, u, v, over ? 0.55f : 0.72f);
        }
    rod(LOW_FRAME, 2, 60, 290, 63);
    rod(LOW_FRAME, 2, 110, 290, 114);
    rod(LOW_FRAME, 2, 60, 5, 114);
    rod(LOW_FRAME, 287, 60, 290, 114);
    rod(LOW_FRAME, 0, 0, 292, 7);
    rod(LOW_FRAME, 0, 4, 7, 76);
    rod(LOW_FRAME, 285, 4, 292, 76);
    return 1;
}

/* A shadow on the grass, its edge soft: a shape of corners in the game's pixels from the goal's own. */
static void shadow(int32_t part, const float (*c)[2], int32_t n, float dark)
{
    for (int32_t v = 0; v < GH - ROOM_T; v++)
        for (int32_t u = -ROOM_L; u < GW - ROOM_L; u++) {
            const float x = ((float)u + 0.5f) / F, y = ((float)v + 0.5f) / F;
            float in = 9;
            for (int32_t i = 0; i < n; i++) {
                const float *a = c[i], *b = c[(i + 1) % n], ex = b[0] - a[0], ey = b[1] - a[1];
                in = fminf(in, (ex * (y - a[1]) - ey * (x - a[0])) / sqrtf(ex * ex + ey * ey));
            }
            uint8_t *o = s_part[part][v + ROOM_T][u + ROOM_L];
            const uint8_t a = in > 0 ? byte(dark * fminf(1, in / 0.5f) * 255) : 0;
            if (a > o[3])                       /* (two of them do not add up) */
                memcpy(o, (const uint8_t[4]){ 8, 20, 6, a }, 4);
        }
}

/* A net with a ball in it: how far out each of its pixels is, 0 .. 1 -- a pocket round the ball, the net drawn in to it from
 * wide. Tied to the bar and, the top goal's, to the ground; the bottom one's gives at its foot and hangs over. */
enum { NET_W = 292, NET_H = 116 };
static float s_deep[NET_H][NET_W];
static void pocket(int32_t part, float hitX, float high, int32_t v0, int32_t v1)
{
    float near_[NET_W], wide[NET_W], ends[NET_W];
    for (int32_t u = 0; u < NET_W; u++) {
        const float x = (float)u / F - 0.5f, dx = x - hitX, e = fminf(fmaxf((x < 36.5f ? x - 2 : 71 - x) / 8.0f, 0), 1);
        near_[u] = 0.62f * expf(-dx * dx / 52);
        wide[u] = 0.38f * expf(-dx * dx / 330);
        ends[u] = e * e * (3 - 2 * e);
    }
    for (int32_t v = v0; v <= v1; v++) {
        const float at = part == TOP_NET ? 58 - 18 * high : part == LOW_NET ? 88 - 44 * high : 3, dy = ((float)v - at) / F;
        float held = part == TOP_NET ? (float)(BACK_FOOT - v) / 14 : part == LOW_NET ? (float)(v - 7) / 26 : (float)(25 - v) / 22;
        held = fminf(fmaxf(held, 0), 1);
        held *= 2 - held;
        const float a = held * expf(-dy * dy / 40), b = held * expf(-dy * dy / 330);
        for (int32_t u = 0; u < NET_W; u++)
            s_deep[v][u] = ends[u] * (near_[u] * a + wide[u] * b);
    }
}

/* The most a net's pixels move, in quarters: up for the top goal's, down for the bottom one's. */
static float moved(int32_t part, float out, float high)
{
    return out * F * (part == TOP_NET ? -0.80f : part == LOW_NET ? 1.0f : -(0.62f + 0.38f * high));
}

static void put(uint8_t *o, float r, float g, float b, float a)
{
    const float was = (float)o[3] / 255, sum = a + was * (1 - a);
    if (a <= 0)
        return;
    o[0] = byte((r * a + (float)o[0] * was * (1 - a)) / sum);
    o[1] = byte((g * a + (float)o[1] * was * (1 - a)) / sum);
    o[2] = byte((b * a + (float)o[2] * was * (1 - a)) / sum);
    o[3] = byte(sum * 255);
}

static void lay(uint8_t (*to)[GW][4], int32_t part, float out, float hitX, float high)
{
    if (fabsf(out) < 0.12f || part == TOP_FRAME || part == TOP_BARS || part == LOW_FRAME || part == LOW_SHADE) {
        for (int32_t y = 0; y < GH; y++)
            for (int32_t x = 0; x < GW; x++) {
                const uint8_t *p = s_part[part][y][x];
                put(to[y][x], p[0], p[1], p[2], (float)p[3] / 255);
            }
        return;
    }
    /* Down each column, bit by bit: a bit covers all between where it is and where the next one is, so the net has no holes. Over
     * itself, what is nearer to us is last: the top goal's foot, the bottom goal's top. */
    const int32_t v0 = part == TOP_NET ? 31 : part == LOW_NET ? 7 : 3, v1 = part == TOP_NET ? BACK_FOOT : part == LOW_NET ? 113 : 25;
    const float most = moved(part, out, high), slope = out * 0.85f * (part == LOW_NET ? 1 : -1), hit = (hitX + 0.5f) * F, wider = fminf(fabsf(out) / 9, 1) * 0.30f;
    pocket(part, hitX, high, v0, v1);
    for (int32_t u = 0; u < NET_W; u++) {
        int16_t from[GH];
        for (int32_t y = 0; y < GH; y++)
            from[y] = -1;
        for (int32_t i = v0; i < v1; i++) {
            const int32_t v = part == LOW_NET ? v0 + v1 - 1 - i : i;
            const float a = (float)v + most * s_deep[v][u], b = (float)(v + 1) + most * s_deep[v + 1][u];
            const int32_t y0 = (int32_t)lroundf(fminf(a, b)) + ROOM_T, y1 = (int32_t)lroundf(fmaxf(a, b)) + ROOM_T;
            for (int32_t y = y0 < 0 ? 0 : y0; y < y1 && y < GH; y++)
                from[y] = (int16_t)v;
        }
        for (int32_t y = 0; y < GH; y++) {
            const int32_t v = from[y];
            if (v < 0)
                continue;
            const float deep = s_deep[v][u];
            const int32_t su = (int32_t)lroundf((float)u - ((float)u - hit) * deep * wider);
            const uint8_t *p = s_part[part][v + ROOM_T][su + ROOM_L];
            uint8_t *o = to[y][u + ROOM_L];
            if (!p[3])
                continue;
            /* the light from up and left on its slopes */
            const int32_t l = u > 1 ? u - 2 : 0, r = u < NET_W - 2 ? u + 2 : NET_W - 1, t = v > v0 + 1 ? v - 2 : v0, d = v < v1 - 1 ? v + 2 : v1;
            float light = ((s_deep[v][r] - s_deep[v][l]) * 0.8f + s_deep[d][u] - s_deep[t][u]) * slope;
            light = light > 0.8f ? 0.8f : light < -0.8f ? -0.8f : light;
            const float dim = light < 0 ? 1 + light * 0.45f : 1, a = (float)p[3] / 255;
            put(o, 10, 18, 12, light < 0 ? -light * 0.55f : 0);
            put(o, 250, 252, 255, light > 0 ? light * 0.26f : 0);
            put(o, (float)p[0] * dim, (float)p[1] * dim, (float)p[2] * dim, a < 0.4f ? a : a + (1 - a) * fminf(deep * fabsf(out) / 6, 1) * 0.8f);
        }
    }
}

/* What the bottom goal's net shades of the grass, hanging out over its foot. (Its pocket is made: s_deep's last row.) */
static void lay_hung(uint8_t (*to)[GW][4], float out, float hitX, float high)
{
    if (out < 0.12f)
        return;
    pocket(LOW_NET, hitX, high, 112, 112);
    for (int32_t u = 0; u < NET_W; u++) {
        const int32_t low = 114 + (int32_t)(moved(LOW_NET, out, high) * s_deep[112][u]);
        for (int32_t v = 112; v < low + 7 && v + ROOM_T < GH && low > 116; v++)
            put(to[v + ROOM_T][u + ROOM_L + 6], 8, 20, 6, 0.34f * fminf(1, (float)(low + 7 - v) / 3));
    }
}

/* ---- each frame's ---- */

enum { SNAPS = 4, BENCHES = 40, UW = 76, UH = 44 };     /* (UW x UH: a goal's place in the game's pixels, from ROOM_L, ROOM_T) */
typedef struct { int16_t x, y, art, shirt; uint8_t up, sub; HdRgb c[4]; } Seated;
typedef struct { int32_t men, goal, gx, gy; Seated man[BENCHES]; uint8_t under[UH][UW]; } Scene;
static Scene  s_scene[SNAPS];
static Scene *s_now;
static int32_t s_look = -1, s_skin = -1, s_type;

void HdGround_Match(void)
{
    s_looks = 0;
    s_now = NULL;
}

int32_t HdGround_On(void) { return HdCrowd_Ready() && HdGround_Looks(); }

void HdGround_Keep(int32_t snap)
{
    s_now = snap >= 0 && HdGround_On() ? &s_scene[snap] : NULL;
    if (s_now)
        s_now->men = s_now->goal = 0;
}

void HdGround_GoalKeep(int32_t image, int32_t x, int32_t y)
{
    int32_t stride, w, h;
    const uint8_t *f = ModApi_Frame(&stride);
    if (!s_now || !f)
        return;
    s_now->goal = image;
    s_now->gx = x;
    s_now->gy = y;
    ModApi_ScreenSize(&w, &h);
    for (int32_t j = 0; j < UH; j++)
        for (int32_t i = 0; i < UW; i++) {
            const int32_t sx = x - 1 + i, sy = y - ROOM_T / F + j;
            s_now->under[j][i] = sx < 0 || sy < 0 || sx >= w || sy >= h ? 0 : f[sy * stride + sx];
        }
}

void HdGround_BenchMan(int32_t look, int32_t skin, int32_t shirtType)
{
    s_type = shirtType;
    s_look = look;
    s_skin = skin;
}

int32_t HdGround_Bench(int32_t image, int32_t x, int32_t y)
{
    static const uint8_t kMan[2][6] = { { HDART_MAN0_SIT_POINT, HDART_MAN0_SIT_A, HDART_MAN0_SIT_B, HDART_MAN0_UP_POINT, HDART_MAN0_UP_FOLD, HDART_MAN0_UP_POINT2 },
        { HDART_MAN1_SIT_POINT, HDART_MAN1_SIT_A, HDART_MAN1_SIT_B, HDART_MAN1_UP_POINT, HDART_MAN1_UP_FOLD, HDART_MAN1_UP_POINT2 } };
    const int32_t look = s_look, skinIs = s_skin, k = image - MAN_FIRST, man = k >= 0 && k < 13 && k != 6;
    if (!man && (image < SUB_FIRST || image > SUB_LAST))
        return 0;
    s_look = s_skin = -1;
    if (!s_now || s_now->men == BENCHES || !HdGround_On())
        return 0;
    Seated *o = &s_now->man[s_now->men++];
    memset(o, 0, sizeof *o);
    if (man) {
        o->art = kMan[k > 6][k % 7];
        o->up = k % 7 > 2;
    } else {
        /* (keepers, then the rest, sitting; the same standing; a face each; then the other team) */
        const int32_t i = (image - SUB_FIRST) % 12, face = i % 3, skin = skinIs >= 0 && skinIs < HAIR_SKINS ? skinIs : face;
        static const HdRgb kHair[HAIR_COLOURS] = { { 40, 32, 32 }, { 104, 60, 30 }, { 176, 108, 50 }, { 228, 184, 70 }, { 226, 226, 230 } };
        o->up = i > 5;
        o->sub = 1;
        const uint8_t one = sprite_at(image, 0, 5), two = o->up ? sprite_at(image, 1, 5) : i % 6 > 2 ? sprite_at(image, 0, 6) : one;
        const int32_t keeper = i % 6 < 3;
        o->c[0] = HdCrowd_Colour(one);
        o->c[1] = keeper ? o->c[0] : HdCrowd_Colour(two);
        o->art = o->up ? HDART_SUB_UP0 : HDART_SUB_SIT0;
        o->shirt = (int16_t)(keeper ? 0 : s_type);
        o->c[2] = look >= 0 ? kHair[PlayerHair_Colour(look, face) % HAIR_COLOURS] : face == 1 ? (HdRgb){ 196, 96, 38 } : kHair[0];
        o->c[3] = kSkin[skin];
        if (look >= 0 && PlayerHair_Style(look) == HAIR_SHAVED)
            o->c[2] = (HdRgb){ o->c[3].r * 0.78f, o->c[3].g * 0.76f, o->c[3].b * 0.76f };
    }
    o->x = (int16_t)(x + kHdArt[o->art].dx - (o->up ? 0 : 5));      /* (back on the bench, his feet on the floor) */
    o->y = (int16_t)(y + kHdArt[o->art].dy);
    return 1;
}

/* ---- the flashes ---- */

/* Round the pitch, in the world's pixels. The photographers: where, and where his flash is on him. */
typedef struct { int16_t art, x, y, flashX; } Stander;
static const Stander kTop[] = { { HDART_POLICE_FAR, 58, 65, 0 }, { HDART_POLICE_FAR, 186, 65, 0 }, { HDART_POLICE_FAR, 378, 65, 0 }, { HDART_POLICE_FAR, 634, 65, 0 },
    { HDART_PRESS_FAR, 111, 75, 11 }, { HDART_PRESS_FAR, 307, 75, 11 }, { HDART_PRESS_FAR_T, 431, 75, 6 }, { HDART_PRESS_FAR_T, 607, 75, 6 } };
static const Stander kBottom[] = { { HDART_POLICE_NEAR, 64, 798, 0 }, { HDART_POLICE_NEAR, 572, 798, 0 }, { HDART_POLICE_NEAR, 631, 798, 0 },
    { HDART_PRESS_NEAR, 246, 800, 11 }, { HDART_PRESS_NEAR_T, 413, 800, 6 } };
enum { TOPS = sizeof kTop / sizeof *kTop, BOTTOMS = sizeof kBottom / sizeof *kBottom, FLASHES = 16, FLASH_MS = 260 };
static struct { uint32_t at; float x, y; } s_flash[FLASHES];
static uint32_t s_dice = 12345;

static float dice(void)
{
    s_dice = s_dice * 1103515245u + 12345u;
    return (float)(s_dice >> 16 & 0x7FFF) / 32768.0f;
}

void HdGround_Flash(int32_t end, int32_t flashes)
{
    if (!HdGround_On() || ModApi_InReplay())
        return;
    const uint32_t now = ModApi_Ticks();
    const Stander *s = end ? kBottom : kTop;
    for (int32_t i = 0; i < (end ? BOTTOMS : TOPS); i++)
        for (int32_t n = 0; s[i].flashX && n < flashes; n++) {
            if (dice() < 0.3f)
                continue;
            int32_t k = 0;
            for (int32_t j = 1; j < FLASHES; j++)
                if (s_flash[j].at < s_flash[k].at)
                    k = j;
            s_flash[k].at = now + (uint32_t)(dice() * 420) + (uint32_t)n * 520;
            s_flash[k].x = (float)(s[i].x + s[i].flashX);
            s_flash[k].y = (float)s[i].y + 2.5f;
        }
}

/* A shot on its way to a goal. */
void HdGround_Shot(void)
{
    static uint32_t last;
    ModBall b;
    if (!ModApi_Ball(&b) || !b.free || b.speed < 1300 || (last && ModApi_Ticks() - last < 2600) || !b.deltaY)
        return;
    const int32_t end = b.deltaY > 0, left = end ? 769 - b.y : b.y - 129;
    if (left < 0 || left > 130 || abs(b.deltaY) * 40 < left)
        return;
    const int32_t across = b.x + b.deltaX * left / abs(b.deltaY);
    if (across < 292 || across > 378)
        return;
    last = ModApi_Ticks() | 1;
    HdGround_Flash(end, 1);
}

/* ---- shown ---- */

static void light_at(const HdView *v, int32_t x, int32_t y, uint8_t out[3])
{
    uint8_t g[3] = { 128, 128, 128 };
    if (v->night)
        Night_Light(x, y, g);
    for (int32_t c = 0; c < 3; c++)
        out[c] = (uint8_t)((g[c] > 127 ? 255.0f : (float)g[c] * 1.5f + 64) * v->fade);
}

static int32_t place_put(const HdView *v, Place p, float x, float y, const uint8_t rgb[3], uint8_t alpha)
{
    const float w = (float)p.w / F, h = (float)p.h / F;
    x -= v->qx + 1.0f / F;
    y -= v->qy + 1.0f / F;
    if (x >= (float)v->w || y >= (float)v->h || x + w <= 0 || y + h <= 0)
        return 0;
    HdDraw_Quad(x, y, x + w, y + h, p.u, p.v, (float)(p.u + p.w), (float)(p.v + p.h), SHEET_W, SHEET_H, rgb, alpha);
    return 1;
}

static void sheet_show(int32_t linear)
{
    if (!s_tex[linear]) {
        if (!(s_tex[linear] = Gfx_CreateTexture(SHEET_W, SHEET_H, linear)))
            return;
        s_stale[linear] = 1;
    }
    if (s_stale[linear])
        Gfx_UpdateTexture(s_tex[linear], s_px, SHEET_W * 4);
    s_stale[linear] = 0;
    HdDraw_Show(s_tex[linear]);
}

static void standers(const HdView *v, const Stander *s, int32_t n)
{
    for (int32_t i = 0; i < n; i++) {
        const Place p = s_place[s[i].art];
        const float x = (float)(s[i].x - v->cx), y = (float)(s[i].y - v->cy);
        uint8_t l[3];
        light_at(v, s[i].x + 8, s[i].y + 8, l);
        if (place_put(v, p, x, y, l, 255))
            HdDraw_Cover(x, y, x + (float)p.w / F, y + (float)p.h / F);
    }
}

static void flashes(const HdView *v, int32_t bottom)
{
    const uint32_t now = ModApi_Ticks();
    const uint8_t white[3] = { 255, 255, 255 };
    for (int32_t i = 0; i < FLASHES; i++) {
        const int32_t t = (int32_t)(now - s_flash[i].at);
        if (!s_flash[i].at || t < 0 || t >= FLASH_MS || (s_flash[i].y > 449) != bottom)
            continue;
        const float a = t < 40 ? (float)t / 40 : 1 - (float)(t - 40) / (FLASH_MS - 40);
        place_put(v, s_glow, s_flash[i].x - (float)v->cx - GLOW / 2 / F, s_flash[i].y - (float)v->cy - GLOW / 2 / F, white, (uint8_t)(a * 235 * v->fade));
    }
}

static void goal_show(const HdView *v, GfxTexture **tex, const uint8_t (*px)[GW][4], int32_t fresh, float x, float y)
{
    const uint8_t lit = (uint8_t)((v->night ? 235 : 255) * v->fade), l[3] = { lit, lit, lit };      /* (white stays white under the lights) */
    if (!*tex) {
        if (!(*tex = Gfx_CreateTexture(GW, GH, v->linear)))
            return;
        fresh = 1;
    }
    if (fresh)
        Gfx_UpdateTexture(*tex, px, GW * 4);
    x -= v->qx + (float)ROOM_L / F;
    y -= v->qy + (float)ROOM_T / F;
    HdDraw_Quad(x, y, x + (float)GW / F, y + (float)GH / F, 0, 0, GW, GH, GW, GH, l, 255);
    HdDraw_Show(*tex);
}

/* What of a goal is on the ground, under the men: the top one's back net; the bottom one's shade. */
static uint8_t s_back[2][GH][GW][4];
static int32_t goal_ground(int32_t bottom)       /* (1: made anew) */
{
    static float was[2] = { -99, -99 };
    float x, high;
    const float out = Nets_Out(bottom, &x, &high);
    if (was[bottom] == out)
        return 0;
    was[bottom] = out;
    memset(s_back[bottom], 0, sizeof s_back[bottom]);
    if (!bottom)
        lay(s_back[0], TOP_FRAME, 0, 0, 0);
    lay(s_back[bottom], bottom ? LOW_SHADE : TOP_NET, out, x, high);
    if (bottom)
        lay_hung(s_back[1], out, x, high);
    return 1;
}

void HdGround_Draw(const HdView *v, int32_t behind)
{
    static GfxTexture *back[2][2];
    if (v->snap < 0 || !HdGround_On() || !sheet_ready() || !goals_ready())
        return;
    const Scene *s = &s_scene[v->snap];
    if (behind) {
        standers(v, kBottom, BOTTOMS);
        flashes(v, 1);
        sheet_show(v->linear);
        return;
    }
    standers(v, kTop, TOPS);
    flashes(v, 0);
    /* the dugouts: the floor and the bench; who sits; the roof over their backs and the wall; who stands */
    for (int32_t i = 0; i < 2; i++) {
        const float x = (float)(11 - v->cx), y = (float)(368 + 96 * i - v->cy);
        uint8_t l[3];
        light_at(v, 22, 400 + 96 * i, l);
        if (!place_put(v, s_place[HDART_DUG_FLOOR], x, y, l, 255))
            continue;
        HdDraw_Cover(x, y - 8, x + 34, y + 66);
        for (int32_t up = 0; up < 2; up++) {
            for (int32_t n = 0; n < s->men; n++) {
                const Seated *m = &s->man[n];
                if (m->up != up || (m->y + v->cy > 448) != i)
                    continue;
                place_put(v, m->sub ? sub_of(m->art, m->shirt, m->c) : s_place[m->art], m->x, m->y, l, 255);
            }
            if (!up)
                place_put(v, s_place[HDART_DUG_ROOF], x, y, l, 255);
        }
    }
    sheet_show(v->linear);
    for (int32_t bottom = 0; bottom < 2; bottom++) {
        const int32_t top = bottom ? BOTTOM_Y : TOP_Y;
        if (top + 30 < v->cy || top - 10 > v->cy + v->h || GOAL_AT + 94 < v->cx || GOAL_AT > v->cx + v->w)
            continue;
        static uint8_t old[2][2];
        if (goal_ground(bottom))
            old[bottom][0] = old[bottom][1] = 1;
        goal_show(v, &back[bottom][v->linear], (const uint8_t (*)[GW][4])s_back[bottom], old[bottom][v->linear], (float)(GOAL_AT - v->cx), (float)(top - v->cy));
        old[bottom][v->linear] = 0;
        if (!bottom)
            HdDraw_Cover((float)(GOAL_AT - v->cx), (float)(top - 2 - v->cy), (float)(GOAL_AT + 74 - v->cx), (float)(top + 26 - v->cy));
    }
}

/* The goal as it is over the men, with what was drawn over it since cut away. */
static uint8_t s_front[GH][GW][4];
static uint32_t s_frontMade;                    /* (goes up each time it is not as it was) */
static const Scene *goal_front(const HdView *v)
{
    if (v->snap < 0 || !goals_ready() || !s_scene[v->snap].goal)
        return NULL;
    const Scene *s = &s_scene[v->snap];
    const int32_t bottom = s->goal == GOAL_BOTTOM;
    float x, high;
    const float out = Nets_Out(bottom, &x, &high);
    static uint8_t cut[UH][UW];
    static uint32_t was;
    static float wasOut = -99;
    uint32_t sum = 2166136261u + (uint32_t)bottom;
    for (int32_t j = 0; j < UH; j++)
        for (int32_t i = 0; i < UW; i++) {
            const int32_t sx = s->gx - 1 + i, sy = s->gy - ROOM_T / F + j;
            cut[j][i] = sx >= 0 && sy >= 0 && sx < v->w && sy < v->h &&
                        (v->shown[sy * FRONTBUFFER_ROW_STRIDE_BYTES + sx] != s->under[j][i] || (v->hud && v->hud[sy * v->w + sx]));
            sum = cut[j][i] ? (sum ^ (uint32_t)(j * UW + i + 1)) * 16777619u : sum;
        }
    if (s_frontMade && sum == was && out == wasOut)
        return s;
    was = sum;
    wasOut = out;
    s_frontMade++;
    memset(s_front, 0, sizeof s_front);
    if (bottom)                                 /* (its frame behind the net: it comes towards us) */
        lay(s_front, LOW_FRAME, 0, 0, 0);
    lay(s_front, bottom ? LOW_NET : TOP_ROOF, out, x, high);
    if (!bottom)
        lay(s_front, TOP_BARS, 0, 0, 0);
    for (int32_t j = 0; j < UH; j++)
        for (int32_t i = 0; i < UW; i++) {
            if (!cut[j][i])
                continue;
            for (int32_t b = 0; b < F; b++)
                for (int32_t a = 0; a < F; a++) {
                    const int32_t px = i * F - F + ROOM_L + a, py = j * F + b;
                    if (px >= 0 && px < GW && py < GH)
                        s_front[py][px][3] = 0;
                }
        }
    return s;
}

void HdGround_DrawGoal(const HdView *v)
{
    static GfxTexture *tex[2];
    static uint32_t have[2];
    const Scene *s = goal_front(v);
    if (!s)
        return;
    goal_show(v, &tex[v->linear], (const uint8_t (*)[GW][4])s_front, have[v->linear] != s_frontMade, (float)s->gx, (float)s->gy);
    have[v->linear] = s_frontMade;
}

/* ---- F12's picture: the middle of each block ---- */

static void paste(uint32_t *argb, int32_t pitch, const HdView *v, const uint8_t *px, int32_t W, int32_t w, int32_t h, int32_t x, int32_t y)
{
    for (int32_t j = 0; j < h; j++)
        for (int32_t i = 0; i < w; i++) {
            const int32_t sx = x + i, sy = y + j;
            uint32_t r = 0, g = 0, b = 0, a = 0;
            if (sx < 0 || sy < 0 || sx >= v->w || sy >= v->h)
                continue;
            for (int32_t k = 0; k < F * F; k++) {
                const uint8_t *p = px + ((j * F + k / F) * W + i * F + k % F) * 4;
                r += (uint32_t)p[0] * p[3];
                g += (uint32_t)p[1] * p[3];
                b += (uint32_t)p[2] * p[3];
                a += p[3];
            }
            if (!a)
                continue;
            uint32_t *o = &argb[sy * pitch + sx];
            const uint32_t all = 255u * F * F, left = all - a;
            r = (r + (*o >> 16 & 255) * left) / all;
            g = (g + (*o >> 8 & 255) * left) / all;
            b = (b + (*o & 255) * left) / all;
            *o = 0xFF000000u | r << 16 | g << 8 | b;
        }
}
static void paste_place(uint32_t *argb, int32_t pitch, const HdView *v, Place p, int32_t x, int32_t y)
{
    paste(argb, pitch, v, s_px + ((p.v + 1) * SHEET_W + p.u + 1) * 4, SHEET_W, (p.w - 2) / F, (p.h - 2) / F, x, y);
}

void HdGround_Paste(uint32_t *argb, int32_t pitch, const HdView *v, int32_t goal)
{
    if (v->snap < 0 || !HdGround_On() || !sheet_ready() || !goals_ready())
        return;
    const Scene *s = &s_scene[v->snap];
    enum { OFF = (ROOM_T % F) * GW + ROOM_L % F };
    if (goal) {
        if (goal_front(v))
            paste(argb, pitch, v, &s_front[0][0][0] + OFF * 4, GW, GW / F - 1, GH / F, s->gx - ROOM_L / F, s->gy - ROOM_T / F);
        return;
    }
    for (int32_t i = 0; i < TOPS; i++)
        paste_place(argb, pitch, v, s_place[kTop[i].art], kTop[i].x - v->cx, kTop[i].y - v->cy);
    for (int32_t i = 0; i < BOTTOMS; i++)
        paste_place(argb, pitch, v, s_place[kBottom[i].art], kBottom[i].x - v->cx, kBottom[i].y - v->cy);
    for (int32_t i = 0; i < 2; i++) {
        const int32_t x = 11 - v->cx, y = 368 + 96 * i - v->cy;
        paste_place(argb, pitch, v, s_place[HDART_DUG_FLOOR], x, y);
        for (int32_t up = 0; up < 2; up++) {
            for (int32_t n = 0; n < s->men; n++)
                if (s->man[n].up == up && (s->man[n].y + v->cy > 448) == i)
                    paste_place(argb, pitch, v, s->man[n].sub ? sub_of(s->man[n].art, s->man[n].shirt, s->man[n].c) : s_place[s->man[n].art], s->man[n].x, s->man[n].y);
            if (!up)
                paste_place(argb, pitch, v, s_place[HDART_DUG_ROOF], x, y);
        }
    }
    for (int32_t bottom = 0; bottom < 2; bottom++) {
        goal_ground(bottom);
        paste(argb, pitch, v, &s_back[bottom][0][0][0] + OFF * 4, GW, GW / F - 1, GH / F, GOAL_AT - ROOM_L / F - v->cx, (bottom ? BOTTOM_Y : TOP_Y) - ROOM_T / F - v->cy);
    }
}

#endif
