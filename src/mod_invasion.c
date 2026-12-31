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
 *
 * And Angry Fans (bin/mods/angryfans): a home defeat with the career's board already warning its manager about the league
 * (career_status.c, _performanceWarningState). Warned once: boos, a little rubbish thrown on. Twice: louder, and more of it.
 * "No more than 3 matches": they walk on and stand there, arms up and signs over their heads. Nobody is touched.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "big_matches.h"
#include "dos_graphics.h"
#include "dos_mode.h"
#include "dos_sound.h"
#include "game_types.h"
#include "hd_crowd.h"
#include "player_looks.h"
#include "mod_api.h"
#include "sfx_ids.h"
#include "team_colors.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "pitchinvasion"
#define ANGRY "angryfans"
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

typedef HdRgb Rgb3;
typedef struct {
    Rgb3    hd[5];                      /* (HD: his hair, shirt, its second colour, trousers, shoes) */
    float   x, y, toX, toY, speed, up, wait, phase, next;
    uint8_t dark, hair[3], leg[2], shoe, top[2], scarf, after, still, dir, sign;
} Fan;
static Fan      s_fan[FANS];
static uint8_t  s_shot[SHOTS][TALL][WIDE], s_w[SHOTS], s_h[SHOTS];
static int32_t  s_shots, s_on, s_asked, s_last, s_bottom, s_side, s_order[FANS], s_at;
static float    s_time, s_lastTime;     /* since the whistle; of the last picture */
static uint32_t s_ticks, s_rnd = 9;
static uint8_t  s_colours[256][3];
static Rgb3     s_hdKit[2];             /* (in HD: the club's colours) */
static void     hd_clear(void);
enum { PARTY, PROTEST };
static int32_t  s_kind, s_level, s_angryAsked;      /* the mod whose they are; how far the board has gone, 1..3 */
typedef struct { float x, y, fromX, fromY, when, flight; uint8_t kind, turn, c[3]; } Bit;
enum { BITS = 64 };
static Bit      s_bit[BITS];
static int32_t  s_bits;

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
    o->hd[0] = o->dark ? (Rgb3){ 30, 26, 28 } : (Rgb3){ h[0][0], h[0][1], h[0][2] };
    for (int32_t k = 0; k < 2; k++)
        o->hd[1 + k] = (Rgb3){ s_colours[o->top[k]][0], s_colours[o->top[k]][1], s_colours[o->top[k]][2] };
    o->hd[3] = (Rgb3){ l[0][0], l[0][1], l[0][2] };
    o->hd[4] = (Rgb3){ 34, 30, 36 };
}

static void roam(Fan *o);
static float at_end(float y) { return s_bottom ? 898 - y : y; }     /* (`y` from the top of the pitch, at their end) */

static void in_stand(Fan *o, float from, float to)
{
    o->x = between(from, to);
    if (fabsf(o->x - 336) < 52)                 /* (not behind the goal) */
        o->x += o->x < 336 ? -70 : 70;
    o->y = at_end(between(34, 56));
    o->still = 0;
}

/* What is thrown on: paper, cups, cans, a roll of paper with its tail, a packet. */
static void rubbish(int32_t n, float over)
{
    static const uint8_t kThing[7][3][3] = {
        { { 248, 248, 248 }, { 206, 206, 210 }, { 248, 248, 248 } }, { { 248, 248, 248 }, { 206, 206, 210 }, { 248, 248, 248 } },
        { { 250, 250, 250 }, { 214, 40, 36 }, { 250, 250, 250 } }, { { 214, 40, 36 }, { 244, 244, 246 }, { 150, 24, 24 } },
        { { 60, 110, 220 }, { 234, 236, 244 }, { 36, 66, 150 } }, { { 248, 248, 248 }, { 222, 222, 226 }, { 248, 248, 248 } },
        { { 246, 206, 50 }, { 220, 60, 40 }, { 246, 206, 50 } },
    };
    s_bits = n > BITS ? BITS : n;
    for (int32_t i = 0; i < s_bits; i++) {
        Bit *b = &s_bit[i];
        b->x = between(178, 494);
        b->y = at_end(rnd() < 0.7f ? between(96, 176) : between(176, 236));
        if (fabsf(b->x - 336) < 46 && (b->y < 449 ? b->y : 898 - b->y) < 132)      /* (not in the goal) */
            b->x += b->x < 336 ? -60 : 60;
        b->fromX = b->x + between(-70, 70);
        b->fromY = at_end(between(28, 52));
        b->when = between(0.3f, over);
        b->flight = between(0.9f, 1.5f);
        b->kind = (uint8_t)one_of(7);
        b->turn = (uint8_t)one_of(4);
        for (int32_t k = 0; k < 3; k++)
            b->c[k] = nearest(kThing[b->kind][k][0], kThing[b->kind][k][1], kThing[b->kind][k][2]);
    }
}

static void palette_now(void)
{
    if (_gDosGraphics)
        DosGfx_BuildPalette(_pitchType, &s_colours[0][0]);
    else
        for (int32_t i = 0; i < 256; i++)
            for (int32_t k = 0; k < 3; k++)
                s_colours[i][k] = (uint8_t)((_gamePalette[i] >> (8 - 4 * k) & 15) * 17);
}

static void begin(int32_t side)
{
    const TeamGame *t = side ? &_bottomTeamInGame : &_topTeamInGame;
    const uint8_t kit[2] = { (uint8_t)TeamColors_PartEntry(t, 0, (uint16_t)t->prShirtCol, 0),
                             (uint8_t)TeamColors_PartEntry(t, 1, (uint16_t)t->prStripesCol, 0) };
    s_side = side;
    s_bottom = _fansSidesSwapped ? side == 1 : side == 0;       /* (their end: animated_patterns.c) */
    palette_now();
    s_kind = PARTY;
    s_bits = 0;
    s_rnd ^= ModApi_Ticks() | 1u;
    if (!s_rnd)
        s_rnd = 1;
    memset(s_fan, 0, sizeof s_fan);
    hd_clear();
    for (int32_t k = 0; k < 2; k++)
        s_hdKit[k] = (Rgb3){ s_colours[kit[k]][0], s_colours[kit[k]][1], s_colours[kit[k]][2] };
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

/* `level` 1..3: the home side's own supporters, at their end. */
static void angry_begin(int32_t side, int32_t level)
{
    extern void DosSound_Boo(int32_t volume);
    extern void LivingCrowd_Angry(int32_t bottomEnd);
    static const int32_t kBits[4] = { 0, 13, 34, 26 }, kLoud[4] = { 100, 115, 150, 175 };
    const TeamGame *t = side ? &_bottomTeamInGame : &_topTeamInGame;
    const uint8_t kit[2] = { (uint8_t)TeamColors_PartEntry(t, 0, (uint16_t)t->prShirtCol, 0),
                             (uint8_t)TeamColors_PartEntry(t, 1, (uint16_t)t->prStripesCol, 0) };
    s_side = side;
    s_bottom = _fansSidesSwapped ? side == 1 : side == 0;
    palette_now();
    s_kind = PROTEST;
    s_level = level;
    s_rnd ^= ModApi_Ticks() | 1u;
    if (!s_rnd)
        s_rnd = 1;
    memset(s_fan, 0, sizeof s_fan);
    hd_clear();
    for (int32_t k = 0; k < 2; k++)
        s_hdKit[k] = (Rgb3){ s_colours[kit[k]][0], s_colours[kit[k]][1], s_colours[kit[k]][2] };
    for (int32_t i = 0; i < FANS; i++) {
        Fan *o = &s_fan[i];
        o->wait = 1e9f;                         /* (nobody but at the last) */
        if (level < 3 || i >= 42)
            continue;
        dress(o, i, kit);
        o->scarf = 0;
        o->sign = (uint8_t)(i % 3 == 0 ? 1 + one_of(3) : 0);
        in_stand(o, 120, 552);
        o->wait = 0.4f + 5.0f * (float)i / 42 + between(0, 0.6f);
        o->speed = between(40, 54);
        o->phase = between(0, 9);
        roam(o);
    }
    rubbish(kBits[level] + one_of(kBits[level] / 3 + 1), level == 1 ? 5.0f : 7.0f);
    s_on = 1;
    s_last = 0;
    s_time = s_lastTime = 0;
    s_ticks = ModApi_Ticks();
    LivingCrowd_Angry(s_bottom);
    AudioSDL_CrowdBoost(kLoud[level]);
    DosSound_Boo(level == 1 ? 100 : 127);
    fprintf(stderr, "[angry] the supporters of %.16s, step %d, %d bits, at the %s\n", (const char *)t->teamName, (int)level, (int)s_bits,
            s_bottom ? "bottom" : "top");
}

/* ---- what they do ---- */

static void roam(Fan *o)
{
    if (s_kind == PROTEST) {                    /* (a place in the crowd of them, and there he stands) */
        const float a = between(0, 6.2832f), r = sqrtf(rnd());
        o->toX = 336 + cosf(a) * r * 128;
        o->toY = at_end(186 + sinf(a) * r * 38);
        o->next = between(6, 20);
        return;
    }
    o->toX = between(195, 480);
    o->toY = at_end(rnd() < 0.75f ? between(142, 222) : between(222, 276));
    o->next = between(1.6f, 4.5f);
}

/* The last picture: most have got there, a ring of them jumping together; some are still coming. */
static void last_picture(void)
{
    for (int32_t i = 0; i < FANS; i++) {
        Fan *o = &s_fan[i];
        if (s_kind == PROTEST && o->wait > 1e6f)
            continue;
        roam(o);
        if (s_kind == PROTEST && i % 6 != 5) {
            o->x = o->toX;
            o->y = o->toY;
            o->wait = 0;
            o->still = 1;
            continue;
        }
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
    if (last && !s_last) {
        last_picture();
        for (int32_t i = 0; i < s_bits; i += 3)         /* (some of it still comes) */
            s_bit[i].when = s_time + between(0.3f, 6);
    }
    s_last = last;
    s_time += dt;
    s_lastTime += last ? dt : 0;
    for (int32_t i = 0; i < FANS; i++) {
        Fan *o = &s_fan[i];
        if ((o->wait -= dt) > 0)
            continue;
        if (!last && players && s_kind == PARTY) {                 /* round a player; and by the tunnel once he is gone down it */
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
            o->up = s_kind == PROTEST ? 0 : fmaxf(0, 4.2f * sinf(s_time * 9.5f + o->phase));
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

static uint8_t s_yellow, s_red, s_wood;          /* (the signs') */
static uint8_t *s_px;
static int32_t s_stride, s_sw, s_sh;
static void put(int32_t x, int32_t y, uint8_t c)
{
    if (x >= 0 && y >= 0 && x < s_sw && y < s_sh)
        s_px[y * s_stride + x] = c;
}

/* A board on a stick, over his head: scrawled on, no word to read. Shaken. */
static void sign(const Fan *o, int32_t left, int32_t top)
{
    const int32_t shake = (int32_t)lroundf(1.4f * sinf(s_time * 6 + o->phase)), lift = o->still && sinf(s_time * 6 + o->phase * 2) > 0;
    const int32_t x = left + 1 + shake, y = top - 10 - lift;
    const uint8_t paper = o->sign == 2 ? s_yellow : WHITE, ink = o->sign == 3 ? s_red : BLACK;
    static const char *const kScrawl[3][3] = { { "##.#.##", ".......", ".###.#." }, { "#.##.##", ".......", "##.#..." }, { "###.#.#", ".......", "#.####." } };
    for (int32_t r = 0; r < 7; r++)
        for (int32_t c = 0; c < 11; c++) {
            const int32_t edge = r == 6 || c == 10;
            const int32_t mark = r >= 1 && r <= 3 && c >= 2 && c <= 8 && kScrawl[o->sign - 1][r - 1][c - 2] == '#';
            put(x + c - 1, y + r, mark || (r == 4 && c >= 3 && c <= 7 && (c ^ o->sign) & 1) ? ink : edge ? 1 : paper);
        }
    for (int32_t r = 7; r < 13; r++)
        put(left + 4 + (r < 10 ? shake : 0), y + r, s_wood);
}

/* ---- in HD (HD Sprites) ---- */

/* The same men made finer, each in his own hair -- long, shaved, an afro, a ponytail -- as they are first wanted; their shadows,
 * scarves and boards too. Put among the match's men in the order they are drawn (hd_sprites.h). */
enum { WAVES = HD_WAVES };
static HdPicture (*s_hd)[SHOTS], s_hdShadow[SHOTS], s_hdScarf[WAVES], s_hdSign[3];

static void hd_clear(void)
{
    for (int32_t i = 0; i < SHOTS; i++)
        HdSprites_Free(&s_hdShadow[i]);
    for (int32_t i = 0; s_hd && i < FANS * SHOTS; i++)
        HdSprites_Free(&s_hd[0][i]);
    for (int32_t i = 0; i < WAVES; i++)
        HdSprites_Free(&s_hdScarf[i]);
    for (int32_t i = 0; i < 3; i++)
        HdSprites_Free(&s_hdSign[i]);
}

static uint8_t *hd_new(HdPicture *p, int32_t w, int32_t h)
{
    p->w = (uint8_t)w;
    p->h = (uint8_t)h;
    p->rgba = calloc((size_t)(w * HD_FINER + 2) * (size_t)(h * HD_FINER + 2), 4);
    return p->rgba;
}
static void hd_dot(HdPicture *p, int32_t x, int32_t y, Rgb3 c, float light, int32_t alpha)
{
    const int32_t W = p->w * HD_FINER, H = p->h * HD_FINER;
    if (x < 0 || y < 0 || x >= W || y >= H)
        return;
    uint8_t *q = p->rgba + ((y + 1) * (W + 2) + x + 1) * 4;
    q[0] = (uint8_t)fminf(255, c.r * light);
    q[1] = (uint8_t)fminf(255, c.g * light);
    q[2] = (uint8_t)fminf(255, c.b * light);
    q[3] = (uint8_t)alpha;
}

static const HdPicture *hd_man(int32_t who, int32_t shot)
{
    if (!s_hd && !(s_hd = calloc(FANS, sizeof *s_hd)))
        return NULL;
    HdPicture *p = &s_hd[who][shot];
    const Fan *o = &s_fan[who];
    if (p->rgba)
        return p;
    static const int16_t kLook[10] = { LOOK_NONE, LOOK_NONE, LOOK_NONE, LOOK_NONE, LOOK_LONG, LOOK_SHAVED, LOOK_NONE, LOOK_TAIL, LOOK_NONE, LOOK_AFRO };
    int32_t look = kLook[who * 7 % 10];
    if (look == LOOK_AFRO && !o->dark && o->hd[0].r > 60)
        look = LOOK_NONE;
    const HdFan f = { .hair = o->hd[0], .shirt = o->hd[1], .second = o->hd[2], .legs = o->hd[3], .shoes = o->shoe == 1 ? (HdRgb){ 160, 160, 166 } : o->hd[4], .dark = o->dark };
    return HdFan_Make(p, &s_shot[shot][0][0], WIDE, TALL, shot, look, &f) ? p : NULL;
}

/* His shadow stays on the grass as he jumps. */
static const HdPicture *hd_shadow(int32_t shot)
{
    HdPicture *p = &s_hdShadow[shot];
    if (p->rgba || !hd_new(p, WIDE, TALL))
        return p->rgba ? p : NULL;
    int32_t n = 0;
    float mx = 0, my = 0, xx = 0, yy = 0, xy = 0;
    for (int32_t y = 0; y < s_h[shot]; y++)
        for (int32_t x = 0; x < s_w[shot]; x++)
            if (s_shot[shot][y][x] == SHADOW) {
                n++;
                mx += (float)x;
                my += (float)y;
            }
    if (!n)
        return p;
    mx /= (float)n;
    my /= (float)n;
    for (int32_t y = 0; y < s_h[shot]; y++)
        for (int32_t x = 0; x < s_w[shot]; x++)
            if (s_shot[shot][y][x] == SHADOW) {
                xx += ((float)x - mx) * ((float)x - mx);
                yy += ((float)y - my) * ((float)y - my);
                xy += ((float)x - mx) * ((float)y - my);
            }
    /* (an oval of the same place, size and lean) */
    xx = xx / (float)n + 0.2f;
    yy = yy / (float)n + 0.2f;
    xy /= (float)n;
    const float det = xx * yy - xy * xy;
    for (int32_t y = 0; y < TALL * HD_FINER; y++)
        for (int32_t x = 0; x < WIDE * HD_FINER; x++) {
            const float u = ((float)x + 0.5f) / HD_FINER - 0.5f - mx, v = ((float)y + 0.5f) / HD_FINER - 0.5f - my;
            if ((yy * u * u - 2 * xy * u * v + xx * v * v) / det < 4.4f)
                hd_dot(p, x, y, (Rgb3){ 8, 20, 6 }, 1, 150);
        }
    return p;
}

/* A scarf held up between his hands, waving: his club's colours in bars, a fringe at its ends. */
static const HdPicture *hd_scarf(int32_t wave)
{
    HdPicture *p = &s_hdScarf[wave];
    return p->rgba || HdFan_Scarf(p, wave, s_hdKit[0], s_hdKit[1]) ? p : NULL;
}

/* A board on a stick: scrawled on, no word to read. */
static const HdPicture *hd_sign(int32_t kind)
{
    HdPicture *p = &s_hdSign[kind];
    if (p->rgba || !hd_new(p, 13, 14))
        return p->rgba ? p : NULL;
    static const Rgb3 kPaper[3] = { { 248, 246, 238 }, { 248, 216, 74 }, { 248, 246, 238 } }, kInk[3] = { { 34, 30, 36 }, { 34, 30, 36 }, { 196, 34, 34 } };
    for (int32_t y = 26; y < 56; y++)
        for (int32_t x = 0; x < 4; x++)
            hd_dot(p, 22 + x, y, (Rgb3){ 150, 108, 62 }, x == 0 ? 1.2f : x == 3 ? 0.7f : 1, 255);
    for (int32_t y = 0; y < 30; y++)
        for (int32_t x = 0; x < 48; x++) {
            const int32_t corner = (x < 2 || x > 45) && (y < 2 || y > 27) && (x < 1 || x > 46 || y < 1 || y > 28);
            if (!corner)
                hd_dot(p, x + 1, y, kPaper[kind], y == 29 || x == 47 ? 0.66f : y == 0 ? 1.05f : 1 - (float)y * 0.003f, 255);
        }
    for (int32_t line = 0; line < 3; line++) {      /* (three lines in a thick pen) */
        const int32_t from = 6 + (line * 5 + kind * 3) % 5, to = 42 - (line * 7 + kind * 4) % 9;
        for (int32_t x = from; x < to; x++) {
            const float a = (float)(x + line * 13 + kind * 29);
            if ((x + line * 5 + kind * 7) % 15 < 3)
                continue;                               /* (between two words) */
            const int32_t y = 6 + line * 8 + (int32_t)lroundf(2.3f * sinf(a * 1.3f) + 0.8f * sinf(a * 2.9f));
            for (int32_t k = 0; k < 6; k++)
                hd_dot(p, x + 1 + k % 2, y + k / 2, kInk[kind], 1, 255);
        }
    }
    return p;
}

static int32_t hd_draw(const Fan *o, int32_t shot, int32_t left, int32_t top, int32_t ground)
{
    const int32_t who = (int32_t)(o - s_fan);
    const HdPicture *p;
    if (!HdSprites_On() || !(p = hd_shadow(shot)) || !HdSprites_Put(p, left, ground))
        return 0;
    if (o->sign && (p = hd_sign(o->sign - 1)))
        HdSprites_Put(p, left + (int32_t)lroundf(1.4f * sinf(s_time * 6 + o->phase)), top - 10 - (o->still && sinf(s_time * 6 + o->phase * 2) > 0));
    if ((p = hd_man(who, shot)))
        HdSprites_Put(p, left - HD_ROOM_X, top - HD_ROOM_Y);
    if (o->scarf && o->still && (p = hd_scarf(((int32_t)(s_time * 9 + o->phase) % WAVES + WAVES) % WAVES)))
        HdSprites_Put(p, left - 2, top - 3);
    return 1;
}

static void draw(const Fan *o)
{
    static const uint8_t kRun[8][4] = { { 229, 227, 228, 227 }, { 250, 249, 248, 249 }, { 235, 233, 234, 233 }, { 244, 243, 242, 243 },
                                        { 232, 230, 231, 230 }, { 241, 240, 239, 240 }, { 238, 236, 237, 236 }, { 247, 246, 245, 246 } };
    static const uint8_t kSkin[2][3] = { { 4, 5, 6 }, { 3, 4, 4 } };
    int16_t cx, cy;
    ModApi_Camera(&cx, &cy);
    const int32_t fists = o->still && (o->sign || sinf(s_time * 5 + o->phase) > -0.2f);
    const int32_t shot = (s_kind == PROTEST && o->still ? s_bottom ? fists ? 251 : 227 : fists ? STANDING : 230 : o->still ? o->up > 1.2f ? ARMS_UP : STANDING : kRun[o->dir][(int32_t)(s_time * 11 + o->phase) & 3]) - FIRST;
    const int32_t left = (int32_t)lroundf(o->x) - cx - 5, ground = (int32_t)lroundf(o->y) - cy - 12, top = ground - (int32_t)lroundf(o->up);
    int32_t shorts = 0;
    if (hd_draw(o, shot, left, top, ground))
        return;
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
    if (o->sign)
        sign(o, left, top);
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

static void bit_draw(const Bit *b, int32_t air)
{
    const float t = (s_time - b->when) / b->flight;
    int16_t cx, cy;
    if (t < 0 || (t < 1) != air)
        return;
    ModApi_Camera(&cx, &cy);
    const float k = t < 1 ? t : 1, up = 46 * 4 * k * (1 - k) + 14 * (1 - k);
    const int32_t x = (int32_t)lroundf(b->fromX + (b->x - b->fromX) * k) - cx, g = (int32_t)lroundf(b->fromY + (b->y - b->fromY) * k) - cy;
    const int32_t y = g - (int32_t)lroundf(up), turn = air ? (int32_t)(s_time * 9 + b->turn) & 1 : b->turn & 1;
    put(x + 1, g + 1, SHADOW);
    put(x + 2, g + 1, SHADOW);
    switch (b->kind) {
    case 0: case 1:                             /* paper, in a ball or flat */
        put(x, y, b->c[0]); put(x + 1, y, b->c[0]); put(x + (turn ? 0 : 2), y - 1, b->c[0]); put(x + 1, y - 1, b->c[1]);
        break;
    case 2:                                     /* a cup */
        for (int32_t i = 0; i < 3; i++) { put(turn ? x + i : x, turn ? y : y - i, b->c[i == 1]); put(turn ? x + i : x + 1, turn ? y - 1 : y - i, b->c[i == 1]); }
        break;
    case 3: case 4:                             /* a can */
        for (int32_t i = 0; i < 3; i++) { put(turn ? x + i : x, turn ? y : y - i, b->c[i == 1]); put(turn ? x + i : x + 1, turn ? y - 1 : y - i, b->c[2]); }
        break;
    case 5: {                                   /* a roll, its paper behind it */
        const int32_t way = b->x > b->fromX ? -1 : 1;
        put(x, y, b->c[0]); put(x + 1, y, b->c[0]); put(x, y - 1, b->c[0]); put(x + 1, y - 1, b->c[1]);
        for (int32_t i = 1; i < 11; i++)
            put(x + way * i, y - (air ? i / 2 : 0) + ((i + (air ? (int32_t)(s_time * 12) : b->turn)) >> 1 & 1), b->c[i % 4 == 0]);
        break;
    }
    default:                                    /* a packet */
        for (int32_t i = 0; i < 3; i++) { put(x + i, y, b->c[i == 1]); put(x + i, y - 1, b->c[0]); }
    }
}
static void bits_draw(int32_t air)
{
    for (int32_t i = 0; i < s_bits; i++)
        bit_draw(&s_bit[i], air);
}

static int32_t running(void) { return s_on && ModApi_InMatch() && !ModApi_InReplay(); }

static void upto(float y)                       /* those further up the picture than `y`, not drawn yet */
{
    for (; s_at < FANS && s_fan[s_order[s_at]].y <= y; s_at++)
        if (s_fan[s_order[s_at]].wait <= 0)
            draw(&s_fan[s_order[s_at]]);
}

static void frame(void)
{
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
    bits_draw(0);
}

static void sprites_begin(void)
{
    if (!s_asked && s_shots && _gameState == ST_GAME_ENDED && ModApi_InMatch() && !NetplayMatch_Enabled()) {
        const int32_t side = BigMatches_WonNow();
        s_asked = 1;
        if (side >= 0)
            begin(side);
    }
    if (s_kind == PARTY)
        frame();
}
static int32_t sprite_draw(const Sprite *s, const SpriteGraphics *gfx, int16_t *x, int16_t *y)
{
    (void)gfx;
    (void)x;
    (void)y;
    if (s_kind == PARTY && running() && ModApi_SpriteKind(s) == MODSPRITE_OTHER && s->x.s.i > 0 && s->x.s.i < 672 && s->y.s.i > 0 && s->y.s.i < 880)
        upto(s->y.s.i);
    return 0;
}
static void sprites_end(void)
{
    if (s_kind == PARTY && running())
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
int32_t PitchInvasion_On(void) { return s_on && s_kind == PARTY; }
/* The statistics wait (statistics.c). */
int32_t PitchInvasion_Holds(void) { return s_on && _gameState == ST_RESULT_AFTER_THE_GAME && s_lastTime < (s_kind == PARTY || s_level == 3 ? 15 : 6); }

const ModDef ModDef_pitchinvasion = {
    .slug = SLUG,
    .playerSetsRaw = sets_raw,
    .matchStart = match_start,
    .spritesBegin = sprites_begin,
    .spriteDraw = sprite_draw,
    .spritesEnd = sprites_end,
    .matchEnded = match_ended,
};

/* ---- Angry Fans ---- */

/* The home side (0 the top team, 1 the bottom), just beaten, whose board has warned its manager; -1 none. `*level`: how far. */
static int32_t angry_side(int32_t *level)
{
    extern uint16_t _performanceWarningState, _selTeamNumber, _isNationalSelector, _trainingGame, _gameType;
    extern TeamGame *_winningTeamPtr;
    extern TeamFileEx *_gameTeam1;
    extern int32_t BigMatches_Final(void);
    const char *test = getenv("SWOS_ANGRY_TEST");
    ModMatchTeam m;
    if (_trainingGame || !_gameTeam1 || !_winningTeamPtr)
        return -1;
    *level = test ? atoi(test) : _performanceWarningState > 3 ? 3 : _performanceWarningState;
    if (*level < 1 || *level > 3)
        return -1;
    if (!test && (_gameType != 4 /* a career */ || _isNationalSelector || BigMatches_Final() ||
                  (uint16_t)(_gameTeam1->team.countryNumber << 8 | (uint8_t)_gameTeam1->team.teamOrdinal) != _selTeamNumber))
        return -1;
    if (!ModApi_MatchTeam(0, &m))               /* (0: the home side) */
        return -1;
    const TeamGame *home = strncmp(m.name, (const char *)_topTeamInGame.teamName, 16) == 0 ? &_topTeamInGame : &_bottomTeamInGame;
    return _winningTeamPtr == home ? -1 : home == &_bottomTeamInGame;
}

static void angry_sprites_begin(void)
{
    if (!s_angryAsked && s_shots && _gameState == ST_GAME_ENDED && ModApi_InMatch() && !NetplayMatch_Enabled()) {
        int32_t level = 0;
        const int32_t side = angry_side(&level);
        s_angryAsked = 1;
        if (side >= 0 && !s_on) {
            angry_begin(side, level);
            s_yellow = nearest(246, 214, 70);
            s_red = nearest(200, 30, 30);
            s_wood = nearest(150, 108, 62);
        }
    }
    if (s_kind == PROTEST)
        frame();
}
static int32_t angry_sprite_draw(const Sprite *s, const SpriteGraphics *gfx, int16_t *x, int16_t *y)
{
    (void)gfx;
    (void)x;
    (void)y;
    if (s_kind == PROTEST && running() && ModApi_SpriteKind(s) == MODSPRITE_OTHER && s->x.s.i > 0 && s->x.s.i < 672 && s->y.s.i > 0 && s->y.s.i < 880)
        upto(s->y.s.i);
    return 0;
}
static void angry_sprites_end(void)
{
    if (s_kind != PROTEST || !running())
        return;
    upto(5000);
    bits_draw(1);
}
static void angry_match_start(void) { s_on = s_angryAsked = 0; }

const ModDef ModDef_angryfans = {
    .slug = ANGRY,
    .playerSetsRaw = sets_raw,
    .matchStart = angry_match_start,
    .spritesBegin = angry_sprites_begin,
    .spriteDraw = angry_sprite_draw,
    .spritesEnd = angry_sprites_end,
    .matchEnded = match_ended,
};

#else
typedef int mod_invasion_is_empty;
#endif
