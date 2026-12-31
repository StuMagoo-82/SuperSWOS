/*
 * hd_crowd.c -- the crowd in HD (HD Sprites, mod_hdsprites.c): both stands filled with supporters as fine as the players,
 * each his own: hair, skin, his club's shirt or a coat, a scarf. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later.
 *
 * The game's crowd is in the pitch's tiles. With this on those cells are given empty stands (HdCrowd_Tiles), so the ground,
 * the night and the club's name on the stand are done as ever; the people are then drawn over the shown picture, row by row
 * from the back. What the game drew after its pitch in front of them (a result, a name, the pause menu) is found by looking
 * for what changed, and put back over them. Who sits, stands and leaps, and when: Living Crowd (mod_crowd.c); without that
 * mod, whatever the game's own tile there does.
 *
 * Only what is seen. Its clock is real time and its chances are sums on a seat's number: never Rand().
 */
#include "hd_crowd.h"
#include "hd_ground.h"

#ifdef SWOS_SDL_BUILD

#include "display.h"
#include "dos_graphics.h"
#include "dos_mode.h"
#include "game_types.h"
#include "gfx.h"
#include "player_looks.h"
#include "team_colors.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { COLS = 42, TOP_FROM = 1, TOP_TO = 3, BOTTOM_FROM = 51, BOTTOM_TO = 54, FANS_LAST = 24, TRAINING = 5 };
enum { SHADOW = 8, WHITE = 2, GREY = 1, BLACK = 3, R_BOOT = 3, R_HAIR = 9, R_STRIPE = 10, R_SHIRT = 11, R_HAIR_DARK = 12, R_HAIR_LIGHT = 13, R_SHORTS = 14, R_SOCKS = 15 };

extern uint8_t  _pitchChunkyBuffer[];
extern uint8_t *_s_pitchFullPtrs[];
extern uint16_t _fansSidesSwapped, _pitchNumberAndType, _pitchType, _gamePalette[];
extern TeamGame _topTeamInGame, _bottomTeamInGame;
extern int32_t  ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);
extern int32_t  ModHooks_PitchBare(void), PitchMap_Drawn(void), Night_Paints(const uint8_t *frame);
extern void     Night_Light(int32_t x, int32_t y, uint8_t rgb[3]);
extern void     LivingCrowd_Tick(void);
extern int32_t  LivingCrowd_Fan(int32_t bottomEnd, int32_t col, int32_t rowsUp, uint32_t who, float *lift);

/* ---- a fan ---- */

int32_t HdFan_Make(HdPicture *out, const uint8_t *shot, int32_t w, int32_t h, int32_t frame, int32_t look, const HdFan *o)
{
    uint8_t raw[24 * 16] = { 0 }, rgb[HD_COLOURS][3] = { { 0 } };
    int32_t shorts = 0;
    if (w > 16 || h > 24)
        return 0;
    for (int32_t i = 0; i < w * h; i++)
        shorts = shot[i] == R_SHORTS ? i / w : shorts;
    for (int32_t i = 0; i < w * h; i++) {
        uint8_t v = shot[i];
        if (v == SHADOW)
            v = 0;
        else if (i / w > shorts && v >= 4 && v <= 6)            /* (bare legs: trousers) */
            v = v == 6 ? R_SHORTS : R_SOCKS;
        raw[i] = v;
    }
    static const HdRgb kSkin[2] = { { 238, 170, 118 }, { 128, 78, 50 } }, kWhite = { 246, 246, 250 }, kGrey = { 160, 160, 166 };
    const HdRgb *c[HD_COLOURS] = { 0 };
    c[GREY] = &kGrey;
    c[WHITE] = &kWhite;
    c[R_BOOT] = &o->shoes;
    c[4] = c[5] = c[6] = &kSkin[o->dark != 0];
    c[R_HAIR] = c[R_HAIR_DARK] = c[R_HAIR_LIGHT] = c[16] = &o->hair;
    c[R_SHIRT] = &o->shirt;
    c[R_STRIPE] = &o->second;
    c[R_SHORTS] = c[R_SOCKS] = &o->legs;
    for (int32_t k = 1; k < HD_COLOURS; k++)
        if (c[k]) {
            const float dark = k == R_SOCKS ? 0.86f : 1;
            rgb[k][0] = (uint8_t)(c[k]->r * dark);
            rgb[k][1] = (uint8_t)(c[k]->g * dark);
            rgb[k][2] = (uint8_t)(c[k]->b * dark);
        }
    return HdSprites_MakeRaw(out, raw, w, h, frame, look, 0, rgb);
}

int32_t HdFan_Scarf(HdPicture *p, int32_t wave, HdRgb one, HdRgb two)
{
    const HdRgb white = { 246, 246, 250 }, bar = one.r + one.g + one.b > 660 ? two : one;
    p->w = 16;
    p->h = 5;
    const int32_t W = p->w * HD_FINER + 2, H = p->h * HD_FINER + 2;
    p->rgba = calloc((size_t)(W * H), 4);
    if (!p->rgba)
        return 0;
    for (int32_t x = 0; x < 58; x++) {
        const float a = (float)x / 9.0f + (float)wave * 6.2832f / HD_WAVES;
        const int32_t mid = 9 + (int32_t)lroundf(2.0f * sinf(a)), fringe = x < 3 || x > 54;
        for (int32_t y = -4; y < 5; y++) {
            if (fringe && !(y & 1))
                continue;
            const HdRgb c = fringe || x / 9 & 1 ? white : bar;
            const float light = (1 + 0.14f * cosf(a)) * (y == 4 ? 0.74f : y == -4 ? 1.06f : 1);
            uint8_t *q = p->rgba + ((mid + y + 1) * W + x + 4) * 4;
            q[0] = (uint8_t)fminf(255, c.r * light);
            q[1] = (uint8_t)fminf(255, c.g * light);
            q[2] = (uint8_t)fminf(255, c.b * light);
            q[3] = 255;
        }
    }
    return 1;
}

/* ---- the two ends' people ---- */

enum { PEOPLE = 48, POSES = 2, SHOT_W = 14, SHOT_H = 16, CW = (SHOT_W + HD_ROOM_X * 2) * HD_FINER + 2, CH = (SHOT_H + HD_ROOM_Y) * HD_FINER + 2,
       ACROSS = 12, DOWN = 8, SCARF_W = 66, SCARF_H = 22, SHEET_W = ACROSS * CW, SHEET_H = DOWN * CH + SCARF_H };
/* (the match's frames: standing, and his arms up; facing us, and his back) */
static const uint8_t kFrame[2][POSES] = { { 3, 27 }, { 0, 24 } };
static uint8_t s_shot[2][2][POSES][SHOT_H][SHOT_W];     /* a team's (its shirt's pattern), an end's way round */
static int32_t s_shots;

void HdCrowd_Raw(void)
{
    s_shots = 0;
    memset(s_shot, 0, sizeof s_shot);
    if (!HdSprites_On())
        return;
    for (int32_t i = 0; i < 2 * 2 * POSES; i++) {
        const uint8_t *p;
        int32_t stride, w, h;
        if (!ModApi_SpritePixels((i >> 2 ? 530 : 227) + kFrame[i >> 1 & 1][i & 1], &p, &stride, &w, &h))
            return;
        for (int32_t y = 0; y < h && y < SHOT_H; y++)
            memcpy(s_shot[i >> 2][i >> 1 & 1][i & 1][y], p + y * stride, (size_t)(w < SHOT_W ? w : SHOT_W));
    }
    s_shots = 1;
}

typedef struct { GfxTexture *tex[2]; uint32_t key; int32_t made; uint8_t *px; } End;
static End s_end[2];                            /* the top stand, the bottom */

static uint32_t mix(uint32_t h)
{
    h *= 2654435761u;
    h ^= h >> 15;
    h *= 0x5bd1e995u;
    return h ^ h >> 13;
}
static float part(uint32_t h, int32_t k) { return (float)(mix(h + (uint32_t)k * 7919u) & 0xFFFF) / 65536.0f; }

static const TeamGame *team_of(int32_t bottomEnd) { return bottomEnd != (_fansSidesSwapped != 0) ? &_topTeamInGame : &_bottomTeamInGame; }

/* The match's own palette, whatever fade it is at. */
HdRgb HdCrowd_Colour(uint8_t i)
{
    static uint8_t dos[256][3];
    if (_gDosGraphics) {
        DosGfx_BuildPalette(_pitchType, &dos[0][0]);
        return (HdRgb){ dos[i][0], dos[i][1], dos[i][2] };
    }
    return (HdRgb){ (float)((_gamePalette[i] >> 8 & 15) * 17), (float)((_gamePalette[i] >> 4 & 15) * 17), (float)((_gamePalette[i] & 15) * 17) };
}

static void copy_in(uint8_t *px, int32_t x, int32_t y, const HdPicture *p)
{
    const int32_t W = p->w * HD_FINER + 2, H = p->h * HD_FINER + 2;
    for (int32_t j = 0; j < H; j++)
        memcpy(px + ((y + j) * SHEET_W + x) * 4, p->rgba + j * W * 4, (size_t)W * 4);
}

static int32_t end_ready(int32_t bottom, int32_t linear)
{
    End *e = &s_end[bottom];
    const TeamGame *t = team_of(bottom);
    const uint8_t kit[2] = { (uint8_t)TeamColors_PartEntry(t, 0, (uint16_t)t->prShirtCol, 0), (uint8_t)TeamColors_PartEntry(t, 1, (uint16_t)t->prStripesCol, 0) };
    const HdRgb shirt = HdCrowd_Colour(kit[0]), second = HdCrowd_Colour(kit[1]);
    const int32_t set = t == &_bottomTeamInGame;
    uint32_t key = mix((uint32_t)(shirt.r * 65536 + shirt.g * 256 + shirt.b)) ^ mix((uint32_t)(second.r * 65536 + second.g * 256 + second.b) + 77);
    for (int32_t i = 0; i < SHOT_W * SHOT_H; i++)
        key = key * 31 + s_shot[set][bottom][0][i / SHOT_W][i % SHOT_W];
    if (!e->px && !(e->px = malloc((size_t)SHEET_W * SHEET_H * 4)))
        return 0;
    if (!e->made || e->key != key) {
        static const float kHair[8][3] = { { 30, 26, 28 }, { 30, 26, 28 }, { 90, 48, 20 }, { 90, 48, 20 }, { 116, 68, 32 }, { 222, 176, 60 }, { 200, 92, 36 }, { 150, 146, 150 } };
        static const float kLegs[7][3] = { { 48, 72, 130 }, { 48, 72, 130 }, { 34, 50, 100 }, { 110, 140, 190 }, { 60, 60, 68 }, { 150, 122, 88 }, { 110, 108, 114 } };
        static const float kCoat[4][3] = { { 44, 44, 50 }, { 120, 116, 122 }, { 110, 66, 34 }, { 34, 50, 100 } };
        static const uint8_t kLook[12] = { LOOK_NONE, LOOK_NONE, LOOK_NONE, LOOK_LONG, LOOK_NONE, LOOK_SHAVED, LOOK_NONE, LOOK_TAIL, LOOK_NONE, LOOK_NONE, LOOK_NONE, LOOK_AFRO };
        memset(e->px, 0, (size_t)SHEET_W * SHEET_H * 4);
        for (int32_t i = 0; i < PEOPLE; i++) {
            const uint32_t h = mix((uint32_t)(i + bottom * 100 + 1));
            const float *hair = kHair[(int32_t)(part(h, 1) * 8)], *legs = kLegs[(int32_t)(part(h, 2) * 7)], *coat = kCoat[(int32_t)(part(h, 3) * 4)];
            HdFan o = { .hair = { hair[0], hair[1], hair[2] }, .shirt = shirt, .second = second, .legs = { legs[0], legs[1], legs[2] },
                        .shoes = { 34, 30, 36 }, .dark = part(h, 4) < 0.16f };
            if (o.dark)
                o.hair = (HdRgb){ 30, 26, 28 };
            if (i % 4 == 3) {
                o.shirt = (HdRgb){ coat[0], coat[1], coat[2] };
                o.second = (HdRgb){ coat[0] * 0.7f, coat[1] * 0.7f, coat[2] * 0.7f };
            }
            int32_t look = kLook[i % 12];
            if (look == LOOK_AFRO && !o.dark && o.hair.r > 60)
                look = LOOK_NONE;
            for (int32_t k = 0; k < POSES; k++) {
                HdPicture p = { 0 };
                const int32_t cell = i * POSES + k;
                if (!HdFan_Make(&p, &s_shot[set][bottom][k][0][0], SHOT_W, SHOT_H, kFrame[bottom][k], look, &o))
                    return 0;
                copy_in(e->px, cell % ACROSS * CW, cell / ACROSS * CH, &p);
                HdSprites_Free(&p);
            }
        }
        for (int32_t i = 0; i < HD_WAVES; i++) {
            HdPicture p = { 0 };
            if (HdFan_Scarf(&p, i, shirt, second))
                copy_in(e->px, i * SCARF_W, DOWN * CH, &p);
            HdSprites_Free(&p);
        }
        e->key = key;
        e->made = 1;
        for (int32_t i = 0; i < 2; i++)
            if (e->tex[i])
                Gfx_UpdateTexture(e->tex[i], e->px, SHEET_W * 4);
    }
    if (!e->tex[linear]) {
        if (!(e->tex[linear] = Gfx_CreateTexture(SHEET_W, SHEET_H, linear)))
            return 0;
        Gfx_UpdateTexture(e->tex[linear], e->px, SHEET_W * 4);
    }
    return 1;
}

/* ---- the stands ---- */

/* A band of a stand between its rails: rows of people from the back, each a line of heads. */
typedef struct { int32_t bottom, from, to, calm; float head[8]; int32_t rows; } Band;
static const Band kBand[3] = {
    { 0, 16, 32, 0, { 14.5f, 22.5f }, 2 },
    { 0, 39, 64, 1, { 39.6f, 47.4f, 55.2f }, 3 },                    /* (calm: its back row is under the club's name: no arms over it) */
    { 1, 816, 880, 0, { 816, 824, 832, 840, 848, 856, 864, 872 }, 8 },
};
enum { ROWS = 13, SEATS = 90 };
typedef struct { float x; uint8_t who, scarf; } Seat;
static Seat    s_seat[ROWS][SEATS];
static int32_t s_soon;
static int32_t s_seats[ROWS], s_layout;         /* s_layout: 1 there are stands, -1 none like the game's */
static float   s_up[ROWS][SEATS];               /* 0 sitting .. 1 standing */
static uint8_t s_stands[2310];                  /* the game's own tile there: on their feet */

static int32_t fans_tile(int32_t cell)
{
    const uint8_t *t = _s_pitchFullPtrs[cell];
    const ptrdiff_t k = t ? (t - _pitchChunkyBuffer) / 256 : -1;
    return k >= 1 && k <= FANS_LAST && (k < 9 || k > 12);
}

static void layout(void)
{
    int32_t n = 0;
    s_layout = -1;
    for (int32_t c = 0; c < COLS; c++)
        n += fans_tile(2 * COLS + c) + fans_tile(3 * COLS + c) + fans_tile(52 * COLS + c) + fans_tile(53 * COLS + c);
    if (n < 3 * COLS)
        return;
    int32_t row = 0;
    for (int32_t b = 0; b < 3; b++)
        for (int32_t r = 0; r < kBand[b].rows; r++, row++) {
            const int32_t line = kBand[b].bottom ? 52 : 3;
            s_seats[row] = 0;
            for (int32_t c = 0; c < COLS;) {
                if (!fans_tile(line * COLS + c)) {
                    c++;
                    continue;
                }
                int32_t end = c;
                while (end < COLS && fans_tile(line * COLS + end))
                    end++;
                float x = (float)(c * 16) + (row & 1 ? 9.0f : 5.0f);
                for (; x < (float)(end * 16) - 3 && s_seats[row] < SEATS; x += 8.4f) {
                    const uint32_t h = mix((uint32_t)(row * 1000) + (uint32_t)(x * 4));
                    Seat *s = &s_seat[row][s_seats[row]++];
                    s->x = x + (part(h, 1) - 0.5f) * 1.8f;
                    s->who = (uint8_t)(part(h, 2) * PEOPLE);
                    s->scarf = part(h, 3) < 0.42f;
                }
                c = end;
            }
        }
    memset(s_up, 0, sizeof s_up);
    s_soon = 2;
    s_layout = 1;
}

static int32_t crowd_on(void)
{
    return s_shots && HdSprites_On() && (ModApi_InMatch() || ModApi_InReplay()) && _pitchNumberAndType >> 8 != TRAINING && !ModHooks_PitchBare() && !PitchMap_Drawn();
}

/* The game's cell with nobody in it: the ground, the rails and the club's strip where they are, dark steps for the rest. */
static const uint8_t *empty_tile(int32_t cell, const uint8_t *tile)
{
    static uint8_t made[8][COLS][256];
    const int32_t row = cell / COLS, col = cell % COLS, bottom = row >= BOTTOM_FROM;
    if (!tile || cell < 0 || cell >= 2310 || !((row >= TOP_FROM && row <= TOP_TO) || (bottom && row <= BOTTOM_TO)) || tile < _pitchChunkyBuffer)
        return tile;
    const ptrdiff_t k = (tile - _pitchChunkyBuffer) / 256;
    uint8_t *to = made[bottom ? row - BOTTOM_FROM + 4 : row][col];
    if (k < 1 || k > FANS_LAST || (k >= 9 && k <= 12)) {        /* (the stairs: without the sleeves at their edges) */
        const TeamGame *t = team_of(bottom);
        const uint8_t kit[2] = { (uint8_t)TeamColors_PartEntry(t, 0, (uint16_t)t->prShirtCol, 0), (uint8_t)TeamColors_PartEntry(t, 1, (uint16_t)t->prStripesCol, 0) };
        for (int32_t i = 0; i < 256; i++)
            to[i] = (i % 16 < 3 || i % 16 > 12) && (tile[i] == kit[0] || tile[i] == kit[1]) ? BLACK : tile[i];
        return to;
    }
    s_stands[cell] = !(k & 1);
    const uint8_t *seat = _pitchChunkyBuffer + (((k - 1) & ~1) + 1) * 256;
    const uint8_t *grass = _s_pitchFullPtrs[(BOTTOM_FROM - 1) * COLS + 1];
    for (int32_t y = 0; y < 16; y++) {
        uint8_t c = y % 8 == 5 ? (bottom ? BLACK : SHADOW) : bottom ? SHADOW : BLACK;
        if (row == 2 && y < 7) {                /* (the strip: the colour most of the row has) */
            uint8_t n[256] = { 0 };
            c = seat[y * 16];
            for (int32_t x = 0; x < 16; x++)
                if (++n[seat[y * 16 + x]] > n[c])
                    c = seat[y * 16 + x];
            c = y ? GREY : c;
        }
        if (row == BOTTOM_FROM && y == 5)
            c = GREY;
        memset(to + y * 16, c, 16);
        if (row == BOTTOM_FROM && y < 5 && grass)
            memcpy(to + y * 16, grass + (y + 6) * 16, 16);
    }
    return to;
}

static const uint8_t *ground_tile(int32_t cell, const uint8_t *tile)
{
    const uint8_t *t = empty_tile(cell, tile);
    return t == tile && HdGround_Looks() ? HdGround_Tile(cell, tile) : t;
}

int32_t HdCrowd_Ready(void) { return s_layout == 1 && crowd_on(); }

ModPitchTileFn HdCrowd_Tiles(void)
{
    if (!crowd_on())
        return NULL;
    if (!s_layout)
        layout();
    if (s_layout < 0)
        return NULL;
    LivingCrowd_Tick();
    return ground_tile;
}

void HdCrowd_Match(void)                        /* (another pitch) */
{
    s_layout = 0;
    HdGround_Match();
}

/* ---- each frame ---- */

/* The screen as the pitch alone has it (y0..y1: the rows a stand is on). */
enum { SNAPS = 4, WIDEST = 512, HIGH = SCREEN_HEIGHT };
typedef struct { const uint8_t *frame; int16_t cx, cy, w, h; int32_t y0, y1; uint8_t px[HIGH][WIDEST]; } Snap;
static Snap    s_snap[SNAPS];
static int32_t s_next;

void HdCrowd_Keep(void)
{
    int32_t stride, w, h, i = 0;
    const uint8_t *f = ModApi_Frame(&stride);
    while (i < SNAPS && s_snap[i].frame != f)
        i++;
    if (f && !s_layout && crowd_on())
        layout();
    if (!f || !crowd_on() || s_layout != 1) {
        if (i < SNAPS)
            s_snap[i].frame = NULL;
        HdGround_Keep(-1);
        return;
    }
    if (i == SNAPS) {
        i = s_next;
        s_next = (s_next + 1) % SNAPS;
    }
    Snap *s = &s_snap[i];
    ModApi_ScreenSize(&w, &h);
    ModApi_Camera(&s->cx, &s->cy);
    s->frame = w <= WIDEST ? f : NULL;
    s->w = (int16_t)w;
    s->h = (int16_t)h;
    s->y0 = s->cy < 64 ? 0 : 800 - s->cy < h ? 800 - s->cy : h;
    s->y1 = s->cy < 64 ? 64 - s->cy : h;
    s->y0 = s->y0 < 0 ? 0 : s->y0;
    s->y1 = s->y1 > h ? h : s->y1;
    for (int32_t y = 0; y < h && s->frame; y++)
        memcpy(s->px[y], f + y * stride, (size_t)w);
    HdGround_Keep(s->frame ? i : -1);
}

enum { QUADS = 1400 };
static GfxVertex s_v[QUADS * 6];
static int32_t   s_n;
void HdDraw_Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float tw, float th, const uint8_t rgb[3], uint8_t alpha)
{
    static const uint8_t kCorner[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    if (s_n >= QUADS * 6 || y1 <= y0)
        return;
    for (int32_t k = 0; k < 6; k++) {
        GfxVertex *o = &s_v[s_n++];
        o->position.x = kCorner[k][0] ? x1 : x0;
        o->position.y = kCorner[k][1] ? y1 : y0;
        o->tex_coord.x = (kCorner[k][0] ? u1 : u0) / tw;
        o->tex_coord.y = (kCorner[k][1] ? v1 : v0) / th;
        o->color.r = rgb[0];
        o->color.g = rgb[1];
        o->color.b = rgb[2];
        o->color.a = alpha;
    }
}
/* F12's picture: a fan put in it, the middle of each block of him, where nothing of the game's is over him. */
static struct { uint32_t *argb; int32_t pitch; const Snap *s; const uint8_t *shown, *px; } s_f12;
static void put_f12(float left, float top, float foot, int32_t u, int32_t v, int32_t w, int32_t h, const uint8_t rgb[3])
{
    const Snap *s = s_f12.s;
    const int32_t x0 = (int32_t)floorf(left + 0.5f), y0 = (int32_t)floorf(top + 0.5f);
    for (int32_t j = 0; j < h / HD_FINER; j++)
        for (int32_t i = 0; i < w / HD_FINER; i++) {
            const int32_t x = x0 + i, y = y0 + j;
            const uint8_t *p = s_f12.px + ((v + 1 + j * HD_FINER + 2) * SHEET_W + u + 1 + i * HD_FINER + 1) * 4;
            if (x < 0 || y < 0 || x >= s->w || y >= s->h || (float)y >= foot || p[3] != 255 || s_f12.shown[y * FRONTBUFFER_ROW_STRIDE_BYTES + x] != s->px[y][x])
                continue;
            s_f12.argb[y * s_f12.pitch + x] = 0xFF000000u | (uint32_t)(p[0] * rgb[0] / 255) << 16 | (uint32_t)(p[1] * rgb[1] / 255) << 8 | (uint32_t)(p[2] * rgb[2] / 255);
        }
}

/* A picture w x h of the sheet's pixels with its middle at x and its top at y, cut at `foot`. */
static void put(float x, float y, float foot, int32_t u, int32_t v, int32_t w, int32_t h, const uint8_t rgb[3])
{
    const float left = floorf((x - (float)w / 2 / HD_FINER) * HD_FINER + 0.5f) / HD_FINER, top = floorf(y * HD_FINER + 0.5f) / HD_FINER;
    float down = top + (float)h / HD_FINER, vh = (float)h;
    if (s_f12.argb) {
        put_f12(left, top, foot, u, v, w, h, rgb);
        return;
    }
    if (down > foot) {
        vh -= (down - foot) * HD_FINER;
        down = foot;
    }
    HdDraw_Quad(left, top, left + (float)w / HD_FINER, down, (float)u, (float)v, (float)(u + w), (float)v + vh, SHEET_W, SHEET_H, rgb, 255);
}

void HdDraw_Show(GfxTexture *tex)
{
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    if (s_n)
        Gfx_Geometry(tex, s_v, s_n, NULL, 0);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
    s_n = 0;
}

/* What the game drew over them after its pitch, and the score and names that do not scroll: put back, where anything of ours is. */
typedef struct { int32_t x0, y0, x1, y1; } Rect;
enum { COVERS = 24 };
static Rect    s_cover[COVERS];
static int32_t s_covers;

void HdDraw_Cover(float x0, float y0, float x1, float y1)
{
    if (s_covers < COVERS)
        s_cover[s_covers++] = (Rect){ (int32_t)floorf(x0) - 1, (int32_t)floorf(y0) - 1, (int32_t)ceilf(x1) + 1, (int32_t)ceilf(y1) + 1 };
}

static void over_again(const Snap *s, const uint8_t *shown, const uint8_t *hud, float qx, float qy)
{
    static GfxTexture *tex[2];
    static uint8_t px[HIGH][WIDEST][4];
    const uint8_t white[3] = { 255, 255, 255 };
    for (int32_t layer = 0; layer < 2; layer++) {
        int32_t any = 0;
        if (layer && !hud)
            break;
        for (int32_t i = 0; i < s_covers; i++) {
            const Rect r = s_cover[i];
            for (int32_t y = r.y0 < 0 ? 0 : r.y0; y < r.y1 && y < s->h; y++) {
                const uint8_t *f = layer ? hud + y * s->w : shown + y * FRONTBUFFER_ROW_STRIDE_BYTES, *was = s->px[y];
                for (int32_t x = r.x0 < 0 ? 0 : r.x0; x < r.x1 && x < s->w; x++)
                    if (layer ? f[x] != 0 : f[x] != was[x]) {
                        if (!any++)
                            memset(px, 0, sizeof px);
                        uint8_t *o = px[y][x];
                        ModApi_PaletteColour(f[x], &o[0], &o[1], &o[2]);
                        o[3] = 255;
                    }
            }
        }
        if (!any || (!tex[layer] && !(tex[layer] = Gfx_CreateTexture(WIDEST, HIGH, 0))))
            continue;
        Gfx_UpdateTexture(tex[layer], px, WIDEST * 4);
        const float x = layer ? 0 : -qx, y = layer ? 0 : -qy;
        HdDraw_Quad(x, y, x + WIDEST, y + HIGH, 0, 0, WIDEST, HIGH, WIDEST, HIGH, white, 255);
        HdDraw_Show(tex[layer]);
    }
}

/* The frame's view for hd_ground.c; its snap -1 when the picture is not one of ours. */
HdView HdCrowd_View(const uint8_t *shown, const uint8_t *hud, float qx, float qy, float fade, int32_t linear)
{
    HdView v = { .shown = shown, .hud = hud, .snap = -1, .linear = linear != 0, .qx = qx, .qy = qy, .fade = fade };
    for (int32_t i = 0; i < SNAPS && shown && v.snap < 0; i++)
        if (s_snap[i].frame == shown) {
            v.snap = i;
            v.cx = s_snap[i].cx;
            v.cy = s_snap[i].cy;
            v.w = s_snap[i].w;
            v.h = s_snap[i].h;
            v.night = Night_Paints(shown) != 0;
        }
    return v;
}

void HdCrowd_Draw(const uint8_t *shown, const uint8_t *hud, float qx, float qy, float fade, int32_t linear)
{
    static uint32_t last;
    const Snap *s = NULL;
    for (int32_t i = 0; i < SNAPS && !s; i++)
        if (shown && s_snap[i].frame == shown)
            s = &s_snap[i];
    const uint32_t now = ModApi_Ticks();
    const float dt = now - last > 100 ? 0.1f : (float)(now - last) / 1000, t = (float)(now % 1000000) / 1000;
    last = now;
    if (!crowd_on() || s_layout != 1)
        return;
    if (s_soon) {                               /* (both ends' people made at the kick-off, not as they come into view) */
        s_soon--;
        end_ready(s_soon, linear != 0);
    }
    if (!s)
        return;
    const HdView view = HdCrowd_View(shown, hud, qx, qy, fade, linear);
    const int32_t night = view.night, bottom = s->cy >= 64;
    int32_t row = 0;
    s_n = s_covers = 0;
    if (!s_f12.argb)
        HdGround_Draw(&view, 1);
    s_f12.s = s;
    s_f12.px = NULL;
    if (s->y1 > s->y0 && end_ready(bottom, linear != 0)) {
        s_f12.px = s_end[bottom].px;
        for (int32_t b = 0; b < 3; b++) {
            const Band *k = &kBand[b];
            for (int32_t r = 0; r < k->rows; r++, row++) {
                if (k->bottom != bottom || k->head[r] - 10 > (float)(s->cy + s->h) || k->head[r] + 16 < s->cy)
                    continue;
                /* those holding a scarf up are drawn after their row, over each other's arms */
                for (int32_t scarves = 0; scarves < 2; scarves++)
                    for (int32_t i = 0; i < s_seats[row]; i++) {
                        const Seat *a = &s_seat[row][i];
                        const float x = a->x - (float)s->cx - qx;
                        if (x < -12 || x > (float)s->w + 12)
                            continue;
                        const int32_t col = (int32_t)(a->x / 16), rowsUp = bottom ? r : (b ? k->rows - 1 - r : k->rows + 2 - r);
                        const uint32_t who = mix((uint32_t)(row * SEATS + i + 1));
                        float lift = 0;
                        int32_t how = LivingCrowd_Fan(bottom, col, rowsUp, who, &lift);
                        if (how < 0)                /* (no Living Crowd: as the game's tile is) */
                            how = s_stands[(int32_t)(k->head[r] < k->from ? k->from : k->head[r]) / 16 * COLS + (col < COLS ? col : COLS - 1)] ? 1 : 0;
                        if (k->calm && !r) {
                            how = how > 1 ? 1 : how;
                            lift = lift > 1.2f ? 1.2f : lift;
                        }
                        if (!scarves) {
                            const float want = how ? 1 : 0;
                            s_up[row][i] += (want - s_up[row][i]) * (1 - expf(-dt * 11));
                        } else if (how < 2 || !a->scarf)
                            continue;
                        const float head = k->head[r] - (float)s->cy - qy + 3.0f * (1 - s_up[row][i]) - lift, foot = (float)(k->to - s->cy) - qy;
                        uint8_t light[3] = { 255, 255, 255 };
                        if (night) {                /* (as the lights have a grey there) */
                            uint8_t g[3] = { 128, 128, 128 };
                            Night_Light((int32_t)a->x, (int32_t)k->head[r], g);
                            for (int32_t c = 0; c < 3; c++)
                                light[c] = g[c] > 127 ? 255 : (uint8_t)(g[c] * 2);
                        }
                        for (int32_t c = 0; c < 3; c++)
                            light[c] = (uint8_t)((float)light[c] * fade);
                        if (scarves) {
                            const int32_t wave = (int32_t)(t * 9 + (float)(who & 7)) % HD_WAVES;
                            put(x, head - 3, foot, wave * SCARF_W, DOWN * CH, SCARF_W, SCARF_H, light);
                            continue;
                        }
                        const int32_t cell = a->who * POSES + (how == 2);
                        put(x + 1.5f, head - HD_ROOM_Y - 0.25f, foot, cell % ACROSS * CW, cell / ACROSS * CH, CW, CH, light);
                    }
            }
        }
        if (s_f12.argb)
            return;
        HdDraw_Show(s_end[bottom].tex[linear != 0]);
        HdDraw_Cover(0, (float)s->y0, s->w, (float)s->y1);
    }
    if (s_f12.argb)
        return;
    HdGround_Draw(&view, 0);
    over_again(s, shown, hud, qx, qy);
}

void HdCrowd_Paste(uint32_t *argb, int32_t pitch, const uint8_t *shown)
{
    s_f12.argb = argb;
    s_f12.pitch = pitch;
    s_f12.shown = shown;
    HdCrowd_Draw(shown, NULL, 0, 0, 1, 0);
    s_f12.argb = NULL;
}

#endif
