/*
 * mod_invasion.c -- Pitch Invasion (SuperSWOS, bin/mods/pitchinvasion): a title, a cup final or promotion won on the pitch,
 * and the winners' supporters run on at the final whistle. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * They come over the wall at their own end and make for the players; in the last picture (at that end) they are round the
 * goal, till the game's own time for it is up or a press. They are the game's little players, in the shirt with their own
 * legs, hair and coats, some with a scarf. When: BigMatches_WonNow, and the winners a player's team.
 *
 * Only what is seen, after the match is over: nobody here is one of the match's sprites, its clock is real time, its chances
 * its own (never Rand()). The last picture is at the winners' end and the statistics wait a little (match_setup.c,
 * move_camera.c, statistics.c); not in an online match.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "big_matches.h"
#include "dos_graphics.h"
#include "dos_mode.h"
#include "dos_sound.h"
#include "game_types.h"
#include "mod_api.h"
#include "sfx_ids.h"
#include "team_colors.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "pitchinvasion"
enum { FIRST = 227, SHOTS = 30, FANS = 54, TALL = 16, WIDE = 14, STANDING = 254, ARMS_UP = 255 };
enum { SHADOW = 8, WHITE = 2, BLACK = 3 };          /* colours of the game's */
enum { R_BOOT = 3, R_HAIR = 9, R_STRIPE = 10, R_SHIRT = 11, R_HAIR_DARK = 12, R_HAIR_LIGHT = 13, R_SHORTS = 14, R_SOCKS = 15 };  /* a player's, before his kit */

extern uint16_t  _gameState, _fansSidesSwapped, _pitchType, _gamePalette[];
extern uint8_t   _paletteIndices[];
extern TeamGame  _topTeamInGame, _bottomTeamInGame;
extern Sprite  **_team1SpritesTable, **_team2SpritesTable;
extern int32_t   ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);
extern int32_t   Mods_IsOn(const char *id);
extern int32_t   NetplayMatch_Enabled(void);
extern void      LivingCrowd_Party(int32_t bottomEnd);
extern void      AudioSDL_CrowdBoost(int32_t percent);
extern void      PlaySample(uint16_t preset);

typedef struct {
    float   x, y, toX, toY, speed, up, wait, phase, next;
    uint8_t dark, hair[3], leg[2], shoe, top[2], scarf, after, still, dir;
} Fan;
static Fan      s_fan[FANS];
static uint8_t  s_shot[SHOTS][TALL][WIDE], s_w[SHOTS], s_h[SHOTS];
static int32_t  s_shots, s_on, s_asked, s_last, s_bottom, s_side, s_order[FANS], s_at;
static float    s_time, s_lastTime;     /* since the whistle; of the last picture */
static uint32_t s_ticks, s_rnd = 9;
static uint8_t  s_colours[256][3];

static float rnd(void)
{
    s_rnd ^= s_rnd << 13;
    s_rnd ^= s_rnd >> 17;
    s_rnd ^= s_rnd << 5;
    return (float)(s_rnd & 0xFFFF) / 65536.0f;
}
static float between(float a, float b) { return a + (b - a) * rnd(); }
static int32_t one_of(int32_t n) { return (int32_t)(rnd() * (float)n); }

/* The players' pictures before they are given a kit. */
static void sets_raw(void)
{
    s_shots = 0;
    for (int32_t i = 0; i < SHOTS; i++) {
        const uint8_t *p;
        int32_t stride, w, h;
        if (!ModApi_SpritePixels(FIRST + i, &p, &stride, &w, &h))
            return;
        s_w[i] = (uint8_t)(w > WIDE ? WIDE : w);
        s_h[i] = (uint8_t)(h > TALL ? TALL : h);
        for (int32_t y = 0; y < s_h[i]; y++)
            memcpy(s_shot[i][y], p + y * stride, s_w[i]);
    }
    s_shots = 1;
}

/* ---- who they are ---- */

static uint8_t nearest(int32_t r, int32_t g, int32_t b)
{
    int32_t best = 1 << 30, at = BLACK;
    for (int32_t i = 1; i < 160; i++) {
        int32_t not = i >= 0x70 && i < 0x80;    /* (the replay's R; the ground's) */
        for (int32_t k = 0; k < 9; k++)
            not |= _paletteIndices[k] == i;
        const int32_t x = s_colours[i][0] - r, y = s_colours[i][1] - g, z = s_colours[i][2] - b, d = x * x + y * y + z * z;
        if (!not && d < best) {
            best = d;
            at = i;
        }
    }
    return (uint8_t)at;
}

static void dress(Fan *o, int32_t i, const uint8_t kit[2])
{
    static const uint8_t kHair[7][3][3] = {     /* (its middle, light and dark) */
        { { 20, 16, 18 }, { 46, 38, 36 }, { 10, 8, 12 } }, { { 20, 16, 18 }, { 46, 38, 36 }, { 10, 8, 12 } },
        { { 90, 48, 20 }, { 124, 72, 34 }, { 60, 30, 12 } }, { { 90, 48, 20 }, { 124, 72, 34 }, { 60, 30, 12 } },
        { { 222, 176, 60 }, { 250, 220, 120 }, { 170, 120, 40 } }, { { 180, 76, 20 }, { 226, 110, 40 }, { 120, 46, 12 } },
        { { 150, 146, 150 }, { 196, 196, 200 }, { 104, 100, 106 } },
    };
    static const uint8_t kLegs[7][2][3] = {     /* (jeans, black, tan, grey; lit and not) */
        { { 48, 72, 130 }, { 30, 46, 90 } }, { { 48, 72, 130 }, { 30, 46, 90 } }, { { 34, 50, 100 }, { 20, 30, 66 } },
        { { 110, 140, 190 }, { 70, 96, 150 } }, { { 60, 60, 68 }, { 36, 36, 42 } }, { { 150, 122, 88 }, { 110, 86, 58 } },
        { { 110, 108, 114 }, { 76, 74, 80 } },
    };
    static const uint8_t kCoat[4][3] = { { 40, 40, 46 }, { 120, 116, 122 }, { 110, 66, 34 }, { 34, 50, 100 } };
    const uint8_t (*h)[3] = kHair[one_of(7)], (*l)[3] = kLegs[one_of(7)];
    o->dark = rnd() < 0.14f;
    for (int32_t k = 0; k < 3; k++)
        o->hair[k] = o->dark ? BLACK : nearest(h[k][0], h[k][1], h[k][2]);
    for (int32_t k = 0; k < 2; k++)
        o->leg[k] = nearest(l[k][0], l[k][1], l[k][2]);
    o->shoe = rnd() < 0.5f ? 1 : BLACK;
    o->top[0] = kit[0];
    o->top[1] = kit[1];
    if (i % 5 == 3) {                           /* (in a coat: he has a scarf) */
        const uint8_t *c = kCoat[one_of(4)];
        o->top[0] = nearest(c[0], c[1], c[2]);
        o->top[1] = nearest(c[0] * 7 / 10, c[1] * 7 / 10, c[2] * 7 / 10);
    }
    o->scarf = i % 4 == 1 || i % 5 == 3;
}

static float at_end(float y) { return s_bottom ? 898 - y : y; }     /* (`y` from the top of the pitch, at their end) */

static void in_stand(Fan *o, float from, float to)
{
    o->x = between(from, to);
    if (fabsf(o->x - 336) < 52)                 /* (not behind the goal) */
        o->x += o->x < 336 ? -70 : 70;
    o->y = at_end(between(34, 56));
    o->still = 0;
}

static void begin(int32_t side)
{
    const TeamGame *t = side ? &_bottomTeamInGame : &_topTeamInGame;
    const uint8_t kit[2] = { (uint8_t)TeamColors_PartEntry(t, 0, (uint16_t)t->prShirtCol, 0),
                             (uint8_t)TeamColors_PartEntry(t, 1, (uint16_t)t->prStripesCol, 0) };
    s_side = side;
    s_bottom = _fansSidesSwapped ? side == 1 : side == 0;       /* (their end: animated_patterns.c) */
    if (_gDosGraphics)
        DosGfx_BuildPalette(_pitchType, &s_colours[0][0]);
    else
        for (int32_t i = 0; i < 256; i++)
            for (int32_t k = 0; k < 3; k++)
                s_colours[i][k] = (uint8_t)((_gamePalette[i] >> (8 - 4 * k) & 15) * 17);
    s_rnd ^= ModApi_Ticks() | 1u;
    if (!s_rnd)
        s_rnd = 1;
    memset(s_fan, 0, sizeof s_fan);
    for (int32_t i = 0; i < FANS; i++) {
        Fan *o = &s_fan[i];
        dress(o, i, kit);
        in_stand(o, 70, 602);
        o->wait = 0.2f + 5.5f * powf((float)i / FANS, 1.2f) + between(0, 0.5f);
        o->speed = between(82, 118);
        o->phase = between(0, 9);
        o->after = (uint8_t)(1 + one_of(10));
    }
    s_on = 1;
    s_last = 0;
    s_time = s_lastTime = 0;
    s_ticks = ModApi_Ticks();
    LivingCrowd_Party(s_bottom);
    AudioSDL_CrowdBoost(165);
    DOS_SOUND(DOS_EV_GOAL_CROWD, 0);
    if (!DosSound_Live())
        PlaySample(SFX_PRESET_NOT_TRAINING_2);
    fprintf(stderr, "[invasion] the supporters of %.16s, at the %s\n", (const char *)t->teamName, s_bottom ? "bottom" : "top");
}

/* ---- what they do ---- */

static void roam(Fan *o)
{
    o->toX = between(195, 480);
    o->toY = at_end(rnd() < 0.75f ? between(142, 222) : between(222, 276));
    o->next = between(1.6f, 4.5f);
}

/* The last picture: most have got there, a ring of them jumping together; some are still coming. */
static void last_picture(void)
{
    for (int32_t i = 0; i < FANS; i++) {
        Fan *o = &s_fan[i];
        roam(o);
        if (i % 3 == 2) {
            in_stand(o, 190, 482);
            o->wait = between(0.2f, 6);
            continue;
        }
        if (i < 18) {
            const float a = (float)i / 12 * 6.2832f;
            o->toX = 336 + cosf(a) * between(5, 34);
            o->toY = at_end(190) + sinf(a) * between(4, 24);
            o->next = 99;
        }
        o->x = o->toX;
        o->y = o->toY;
        o->wait = 0;
        o->still = 1;
    }
}

static void step(float dt)
{
    const int32_t last = _gameState == ST_RESULT_AFTER_THE_GAME;
    Sprite *const *players = s_side ? _team2SpritesTable : _team1SpritesTable;
    if (last && !s_last)
        last_picture();
    s_last = last;
    s_time += dt;
    s_lastTime += last ? dt : 0;
    for (int32_t i = 0; i < FANS; i++) {
        Fan *o = &s_fan[i];
        if ((o->wait -= dt) > 0)
            continue;
        if (!last && players) {                 /* round a player; and by the tunnel once he is gone down it */
            const Sprite *p = players[o->after];
            const float a = (float)i * 2.39996f, r = 4 + 5.2f * sqrtf((float)i);
            o->toX = p->x.s.i + cosf(a) * 16;
            o->toY = p->y.s.i + sinf(a) * 12;
            if (o->toX > 548) {
                o->toX = 540 + cosf(a) * r * 1.25f;
                o->toY = 449 + sinf(a) * r;
            }
        } else if ((o->next -= dt) < 0)
            roam(o);
        float dx = o->toX - o->x, dy = o->toY - o->y, d = hypotf(dx, dy);
        if (d > (o->still ? 16 : 5)) {
            const float top = o->y < 449 ? o->y : 898 - o->y;
            o->still = 0;
            if (top > 78 && top < 138 && fabsf(o->x - 336) < 52) {      /* (round the goal) */
                dx = o->x < 336 ? -1 : 1;
                dy = o->y < 449 ? 0.25f : -0.25f;
                d = 1.03f;
            }
            o->x += dx / d * o->speed * dt;
            o->y += dy / d * o->speed * dt;
            o->dir = (uint8_t)((int32_t)floorf(atan2f(dx, -dy) / 0.785398f + 8.5f) & 7);
            static const float kOver[4] = { 68, 93, 797, 819 };         /* (the wall and the boards: over them) */
            o->up = 0;
            for (int32_t k = 0; k < 4; k++) {
                const float q = 1 - fabsf(o->y - kOver[k]) / 11;
                o->up = q > 0 ? fmaxf(o->up, 9 * sqrtf(q)) : o->up;
            }
        } else {
            o->still = 1;
            o->up = fmaxf(0, 4.2f * sinf(s_time * 9.5f + o->phase));
        }
        for (int32_t k = 0; k < FANS; k++) {    /* (not through each other) */
            const float x = o->x - s_fan[k].x, y = (o->y - s_fan[k].y) * 1.3f, e = x * x + y * y;
            if (k != i && s_fan[k].wait <= 0 && e < 90 && e > 0.01f) {
                const float push = (1 - sqrtf(e / 90)) * 26 * dt / sqrtf(e);
                o->x += x * push;
                o->y += y * push;
            }
        }
    }
}

/* ---- how they are drawn ---- */

static uint8_t *s_px;
static int32_t s_stride, s_sw, s_sh;
static void put(int32_t x, int32_t y, uint8_t c)
{
    if (x >= 0 && y >= 0 && x < s_sw && y < s_sh)
        s_px[y * s_stride + x] = c;
}

static void draw(const Fan *o)
{
    static const uint8_t kRun[8][4] = { { 229, 227, 228, 227 }, { 250, 249, 248, 249 }, { 235, 233, 234, 233 }, { 244, 243, 242, 243 },
                                        { 232, 230, 231, 230 }, { 241, 240, 239, 240 }, { 238, 236, 237, 236 }, { 247, 246, 245, 246 } };
    static const uint8_t kSkin[2][3] = { { 4, 5, 6 }, { 3, 4, 4 } };
    int16_t cx, cy;
    ModApi_Camera(&cx, &cy);
    const int32_t shot = (o->still ? o->up > 1.2f ? ARMS_UP : STANDING : kRun[o->dir][(int32_t)(s_time * 11 + o->phase) & 3]) - FIRST;
    const int32_t left = (int32_t)lroundf(o->x) - cx - 5, ground = (int32_t)lroundf(o->y) - cy - 12, top = ground - (int32_t)lroundf(o->up);
    int32_t shorts = 0;
    for (int32_t y = 0; y < s_h[shot]; y++)
        for (int32_t x = 0; x < s_w[shot]; x++)
            shorts = s_shot[shot][y][x] == R_SHORTS ? y : shorts;
    for (int32_t y = 0; y < s_h[shot]; y++)
        for (int32_t x = 0; x < s_w[shot]; x++) {
            const uint8_t v = s_shot[shot][y][x];
            uint8_t c = v;
            if (!v)
                continue;
            if (v == SHADOW) {
                put(left + x, ground + y, v);
                continue;
            }
            if (v == R_HAIR || v == R_HAIR_LIGHT || v == R_HAIR_DARK)
                c = o->hair[v == R_HAIR ? 0 : v == R_HAIR_LIGHT ? 1 : 2];
            else if (v == R_SHIRT || v == R_STRIPE)
                c = o->top[v == R_STRIPE];
            else if (v == R_SHORTS || v == R_SOCKS)
                c = o->leg[0];
            else if (y > shorts)                /* (bare legs: trousers) */
                c = v == R_BOOT ? o->shoe : o->leg[v == 4 || v == 5];
            else if (v >= 4 && v <= 6)
                c = kSkin[o->dark][v - 4];
            put(left + x, top + y, c);
        }
    if (o->scarf && o->still)                   /* (held up between his hands) */
        for (int32_t k = 0; k < 14; k++)
            for (int32_t j = 0; j < 2; j++)
                put(left - 1 + k, top - 2 + j + ((k - 1 + (int32_t)(s_time * 8)) % 6 == 0), k / 3 & 1 ? WHITE : s_fan[0].top[0]);
}

static int by_place(const void *a, const void *b)
{
    const float d = s_fan[*(const int32_t *)a].y - s_fan[*(const int32_t *)b].y;
    return d < 0 ? -1 : d > 0;
}

static int32_t running(void) { return s_on && ModApi_InMatch() && !ModApi_InReplay(); }

static void upto(float y)                       /* those further up the picture than `y`, not drawn yet */
{
    for (; s_at < FANS && s_fan[s_order[s_at]].y <= y; s_at++)
        if (s_fan[s_order[s_at]].wait <= 0)
            draw(&s_fan[s_order[s_at]]);
}

static void sprites_begin(void)
{
    if (!s_asked && s_shots && _gameState == ST_GAME_ENDED && ModApi_InMatch() && !NetplayMatch_Enabled()) {
        const int32_t side = BigMatches_WonNow();
        s_asked = 1;
        if (side >= 0)
            begin(side);
    }
    if (!running())
        return;
    const uint32_t now = ModApi_Ticks(), ms = now - s_ticks;
    s_ticks = now;
    step((float)(ms > 100 ? 100 : ms) / 1000);
    for (int32_t i = 0; i < FANS; i++)
        s_order[i] = i;
    qsort(s_order, FANS, sizeof *s_order, by_place);
    s_at = 0;
    s_px = ModApi_Frame(&s_stride);
    ModApi_ScreenSize(&s_sw, &s_sh);
}
static int32_t sprite_draw(const Sprite *s, const SpriteGraphics *gfx, int16_t *x, int16_t *y)
{
    (void)gfx;
    (void)x;
    (void)y;
    if (running() && ModApi_SpriteKind(s) == MODSPRITE_OTHER && s->x.s.i > 0 && s->x.s.i < 672 && s->y.s.i > 0 && s->y.s.i < 880)
        upto(s->y.s.i);
    return 0;
}
static void sprites_end(void)
{
    if (running())
        upto(5000);
}

static void match_start(void) { s_on = s_asked = 0; }
static void match_ended(const ModMatchResult *r)
{
    (void)r;
    if (s_on)
        AudioSDL_CrowdBoost(100);
    s_on = 0;
}

/* The last picture is at the bottom end (match_setup.c, move_camera.c). */
int32_t PitchInvasion_AtBottom(void) { return s_on && s_bottom; }
/* The home crowd cheers the winners: no boos over them, and a cup won on penalties is no draw (dos_sound.c). */
int32_t PitchInvasion_On(void) { return s_on; }
/* The statistics wait (statistics.c). */
int32_t PitchInvasion_Holds(void) { return s_on && _gameState == ST_RESULT_AFTER_THE_GAME && s_lastTime < 15; }

const ModDef ModDef_pitchinvasion = {
    .slug = SLUG,
    .playerSetsRaw = sets_raw,
    .matchStart = match_start,
    .spritesBegin = sprites_begin,
    .spriteDraw = sprite_draw,
    .spritesEnd = sprites_end,
    .matchEnded = match_ended,
};

#else
typedef int mod_invasion_is_empty;
#endif
