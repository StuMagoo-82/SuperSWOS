/*
 * super_ground.c -- what SuperSWOS Pitches' grounds look like: the grass's colours, and what lies on it (snow a groundsman
 * has scraped to the boards, churned mud, sand). Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * All of it is made here from noise and the pitch's own lines, one map the size of the game's, the same again from the same
 * seed. Nothing of the game is in this file but where its lines and boards are.
 */
#ifdef SWOS_SDL_BUILD
#include "super_ground.h"

#include <math.h>
#include <string.h>

GroundPx g_groundCover[GROUND_H][GROUND_W];

/* light, middle and dark of the mowing (Stuart's greens: the mock-ups of 23 Dec 2026) */
static const uint8_t kGrass[GROUNDS][3][3] = {
    [GROUND_WINTER] = { { 60, 100, 62 }, { 53, 92, 56 }, { 45, 80, 49 } },
    [GROUND_MUDDY]  = { { 74, 100, 40 }, { 64, 90, 36 }, { 54, 80, 32 } },
    [GROUND_WET]    = { { 50, 112, 52 }, { 42, 101, 46 }, { 34, 88, 40 } },
    [GROUND_SOFT]   = { { 66, 112, 42 }, { 57, 101, 38 }, { 48, 89, 34 } },
    [GROUND_NORMAL] = { { 62, 122, 40 }, { 54, 112, 36 }, { 46, 100, 32 } },
    [GROUND_DRY]    = { { 104, 130, 50 }, { 94, 119, 45 }, { 83, 107, 40 } },
    [GROUND_HARD]   = { { 128, 134, 66 }, { 116, 123, 59 }, { 103, 111, 53 } },
    [GROUND_FROSTY] = { { 104, 136, 104 }, { 92, 124, 95 }, { 80, 111, 85 } },
};

/* ---- noise ---- */

static uint32_t s_seed;
static uint32_t hash(int32_t x, int32_t y, uint32_t salt)
{
    uint32_t h = (uint32_t)x * 0x9e3779b1u ^ (uint32_t)y * 0x85ebca77u ^ (s_seed + salt) * 0xc2b2ae3du;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    return h ^ h >> 15;
}
static float grain(int32_t x, int32_t y, uint32_t salt) { return (float)(hash(x, y, salt) & 0xFFFF) / 65535.0f; }

/* 0..1, in blobs of about sx by sy */
static float noise(int32_t x, int32_t y, int32_t sx, int32_t sy, uint32_t salt)
{
    const int32_t cx = x / sx, cy = y / sy;
    float u = (float)(x % sx) / (float)sx, v = (float)(y % sy) / (float)sy;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    const float a = grain(cx, cy, salt), b = grain(cx + 1, cy, salt), c = grain(cx, cy + 1, salt), d = grain(cx + 1, cy + 1, salt);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
static float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float bell(float x, float y, float cx, float cy, float rx, float ry)
{
    const float a = (x - cx) / rx, b = (y - cy) / ry;
    return expf(-(a * a + b * b));
}

/* ---- the pitch ---- */

enum { LEFT = 81, RIGHT = 590, TOP = 129, BOTTOM = 769, HALF = 449, MIDDLE = 336 };

static int32_t near_box(int32_t x, int32_t y, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    enum { N = 2 };
    if (x < x0 - N || x > x1 + N || y < y0 - N || y > y1 + N)
        return 0;
    return x < x0 + N || x > x1 - N || y < y0 + N || y > y1 - N;
}
/* by a line: swept, so that it can be seen */
static int32_t near_line(int32_t x, int32_t y)
{
    if (near_box(x, y, LEFT, TOP, RIGHT, BOTTOM) || (y > HALF - 2 && y < HALF + 2 && x > LEFT && x < RIGHT) ||
        near_box(x, y, 193, TOP, 478, 216) || near_box(x, y, 193, 682, 478, BOTTOM) || near_box(x, y, 273, TOP, 398, 158) ||
        near_box(x, y, 273, 740, 398, BOTTOM))
        return 1;
    const float dx = (float)(x - MIDDLE);
    const float at[3][2] = { { HALF, 0 }, { 188, 1 }, { 711, 2 } };
    for (int32_t i = 0; i < 3; i++) {
        const float dy = (float)y - at[i][0], r = sqrtf(dx * dx / (63.5f * 63.5f) + dy * dy / (49.0f * 49.0f));
        if (fabsf(r - 1) < 0.045f && (i == 0 || (i == 1 ? y > 216 : y < 682)))
            return 1;
    }
    return 0;
}

/* where a pitch wears: the goalmouths, the spots, the centre, and down the middle */
static float wear(float x, float y)
{
    const float up = y < HALF ? y - TOP : BOTTOM - y;           /* from the nearer goal line */
    float w = 1.00f * bell(x, up, MIDDLE, 14, 58, 26);
    w += 0.62f * bell(x, up, MIDDLE, 62, 48, 34);
    w += 0.70f * bell(x, y, MIDDLE, HALF, 66, 46);
    w += 0.30f * expf(-(x - MIDDLE) * (x - MIDDLE) / (90.0f * 90.0f));
    return w;
}

static void lay(int32_t x, int32_t y, int32_t r, int32_t g, int32_t b, int32_t a)
{
    g_groundCover[y][x] = (GroundPx){ (uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a };
}

/* How far a place is from the foot of the boards round the pitch (their inside), in pixels; big where there are none. */
static float from_boards(int32_t x, int32_t y)
{
    float d = 999;
    if (x >= 54 && x <= 626) {
        if (y >= 97 && y < 400)
            d = (float)(y - 97);
        if (y <= 799 && y > 500)
            d = (float)(799 - y);
    }
    if (y >= 97 && y <= 799) {
        if (x >= 55 && x < 120 && (y < 366 || y > 545))
            d = fminf(d, (float)(x - 55));
        if (x <= 625 && x > 540 && (y < 397 || y > 497))
            d = fminf(d, (float)(625 - x));
    }
    return d;
}

/* ---- a club's season ---- */

static GroundSeason s_of;
enum { WORN_STEP = 2, WORN_W = GROUND_W / WORN_STEP + 2, WORN_H = GROUND_H / WORN_STEP + 2 };
static float s_worn[WORN_H][WORN_W];            /* club_wear, every other pixel */

void SuperGround_Season(const GroundSeason *season) { s_of = *season; }

/* Where the club's pitch goes: as wear(), a little to one side, its own bad places, and the linesmen's runs. */
static float club_wear(float x, float y)
{
    const float up = y < HALF ? y - TOP : BOTTOM - y;
    const float o = (grain(y < HALF ? 0 : 1, 1, 60) - 0.5f) * 26;
    float w = 1.10f * bell(x, up, MIDDLE + o * 0.5f, 10, 50, 22);
    w += 0.70f * bell(x, up, MIDDLE + o, 58, 36, 26);
    w += 0.72f * bell(x, y, MIDDLE - o * 0.4f, HALF, 48, 34);
    w += 0.26f * expf(-(x - MIDDLE - o) * (x - MIDDLE - o) / (80.0f * 80.0f));
    for (int32_t i = 0; i < 5; i++)
        w += (0.34f + 0.2f * grain(i, 2, 61)) * bell(x, y, 120 + 430 * grain(i, 3, 62), 190 + 520 * grain(i, 4, 63), 34 + 22 * grain(i, 5, 64), 20 + 16 * grain(i, 6, 65));
    if (y > TOP + 20 && y < BOTTOM - 20) {
        const float a = x - (RIGHT + 9), b = x - (LEFT - 9);
        w += 0.62f * (y < HALF ? expf(-a * a / 22) : expf(-b * b / 22));
    }
    return w;
}
static void worn_make(void)
{
    for (int32_t y = 0; y < WORN_H; y++)
        for (int32_t x = 0; x < WORN_W; x++)
            s_worn[y][x] = club_wear((float)(x * WORN_STEP), (float)(y * WORN_STEP));
}
static float worn(int32_t x, int32_t y)
{
    const float *a = &s_worn[y / WORN_STEP][x / WORN_STEP], *b = x % WORN_STEP ? a + 1 : a;
    const int32_t down = y % WORN_STEP ? WORN_W : 0;
    return (a[0] + b[0] + a[down] + b[down]) / 4;
}
/* How worn a place is: under 0.2 not at all, thin to 0.38, then bare. */
static float worn_at(int32_t x, int32_t y)
{
    const float n = (noise(x, y, 26, 16, 21) - 0.5f) * 0.80f + (noise(x, y, 8, 5, 22) - 0.5f) * 0.56f + (grain(x, y, 23) - 0.5f) * 0.22f;
    return worn(x, y) * s_of.wear * 1.05f + n * (0.10f + 0.90f * s_of.wear) - (near_line(x, y) ? 0.10f : 0);
}

/* The wear laid over a ground. The normal one's is Stuart's mock-ups (24 Dec 2026); the others' own earth, where it is bare. */
static void season(int32_t ground)
{
    static const uint8_t kWet[4][3] = { { 86, 84, 42 }, { 88, 72, 40 }, { 78, 60, 35 }, { 66, 50, 30 } };
    static const uint8_t kDry[4][3] = { { 112, 116, 52 }, { 122, 104, 58 }, { 130, 106, 64 }, { 136, 110, 70 } };
    static const uint8_t kSand[4][3] = { { 138, 130, 70 }, { 144, 126, 76 }, { 158, 138, 86 }, { 170, 148, 96 } };
    static const uint8_t kFrozen[4][3] = { { 98, 104, 82 }, { 104, 98, 82 }, { 98, 88, 74 }, { 88, 78, 66 } };
    const int32_t snow = ground == GROUND_WINTER, sand = ground == GROUND_DRY || ground == GROUND_HARD;
    const uint8_t (*wet)[3] = snow || ground == GROUND_FROSTY ? kFrozen : sand ? kSand : kWet, (*dry)[3] = wet == kWet ? kDry : wet;
    const float cold = ground == GROUND_MUDDY || ground == GROUND_WET || ground == GROUND_SOFT ? 1.0f : s_of.cold;
    const int32_t normal = ground == GROUND_NORMAL;
    for (int32_t y = 98; y < 800; y++)
        for (int32_t x = 55; x < 626; x++) {
            const float p = worn_at(x, y) - (snow ? 0.10f : 0);
            if (p > 0.20f && p <= 0.38f && s_of.wear > 0.12f && !snow && !g_groundCover[y][x].a)
                lay(x, y, (int32_t)(84 + 14 * (1 - cold)) + (sand ? 26 : 0), (int32_t)(100 + 8 * (1 - cold)) + (sand ? 14 : 0), sand ? 56 : 42,
                    (int32_t)(150 * (p - 0.20f) / 0.18f));
            if (p > 0.38f) {
                const int32_t k = p > 0.98f ? 3 : p > 0.74f ? 2 : p > 0.52f ? 1 : grain(x, y, 24) < 0.45f;
                float c[3];
                for (int32_t i = 0; i < 3; i++)
                    c[i] = (float)dry[k][i] + (float)(wet[k][i] - dry[k][i]) * cold;
                lay(x, y, (int32_t)c[0], (int32_t)c[1], (int32_t)c[2], k ? 245 : 190);
            }
            if (normal && s_of.grow > 0 && p > 0.30f && noise(x, y, 11, 8, 66) * 0.6f + grain(x, y, 67) * 0.4f < 0.30f + 0.36f * s_of.grow)
                lay(x, y, 78, 134, 48, 215);    /* (sown again, and through) */
        }
}

/* The grass between: the club's mowing, the sharper the less worn. */
static void season_colour(int32_t ground, int32_t tone, int32_t x, int32_t y, float c[3])
{
    static const float kTint[3] = { 0.98f, 0.90f, 1.02f };
    const uint8_t (*g)[3] = kGrass[ground];
    const int32_t u = x - LEFT, v = y - TOP;
    const float dx = (float)(x - MIDDLE), dy = (float)(y - HALF) * 63.5f / 49.0f;
    const int32_t light = (s_of.cut == CUT_BANDS ? (v + 640) / 40 : s_of.cut == CUT_CHECKS ? (u + 510) / 51 + (v + 640) / 40 :
                           s_of.cut == CUT_RINGS ? (int32_t)(sqrtf(dx * dx + dy * dy) / 40.0f) : (u + 510) / 51) & 1;
    const float d = (light ? 1.0f : -1.0f) * (1.0f - 0.72f * s_of.wear) * (ground == GROUND_NORMAL ? 1.0f : 0.8f);
    const float n = tone == TONE_LIGHT || tone == TONE_BRIGHT ? 0.30f : tone == TONE_DARK ? -0.30f : 0;      /* (the game's own grain) */
    if (ground == GROUND_NORMAL) {
        c[0] = 54 + 7 * d + 6 * n;
        c[1] = 112 + 10 * d + 9 * n;
        c[2] = 36 + 4 * d + 3 * n;
        for (int32_t i = 0; i < 3; i++)
            c[i] *= 1 + (kTint[i] - 1) * s_of.cold;
        return;
    }
    for (int32_t i = 0; i < 3; i++)
        c[i] = (float)g[1][i] + (d + n) * (float)(g[0][i] - g[2][i]) / 2;
}

static void winter(int32_t boards)
{
    for (int32_t y = 0; y < GROUND_H; y++) {
        const float lane = powf((sinf((float)y * 6.2832f / 23.0f) + 1) / 2, 6);
        for (int32_t x = 0; x < GROUND_W; x++) {
            /* what the scraper left: thin streaks the way it was pushed, scraps, and a dusting */
            float p = (noise(x, y, 34, 20, 1) - 0.5f) * 0.80f + (noise(x, y, 18, 3, 2) - 0.5f) * 0.68f + (noise(x, y, 5, 2, 3) - 0.5f) * 0.46f +
                      (grain(x, y, 4) - 0.5f) * 0.26f + lane * 0.12f;
            const int32_t off = x < LEFT || x > RIGHT || y < TOP || y > BOTTOM;
            const float d = boards ? from_boards(x, y) : 999;
            const int32_t outside = boards && (y < 97 || y > 799 || x < 52 || x > 628);
            if (outside)
                p += 0.55f;                     /* (nobody clears behind the boards) */
            else if (off)
                p += 0.24f;
            p -= 0.05f * clamp(wear((float)x, (float)y), 0, 1);     /* (trodden away where they play most) */
            if (near_line(x, y))
                p -= 0.40f;
            const float g = grain(x, y, 5);
            if (p > 0.50f)
                lay(x, y, 196, 212, 220, 255);
            else if (p > 0.385f)
                lay(x, y, 142, 170, 162, 255);
            else if (p > 0.22f && g < 0.30f)
                lay(x, y, 86, 122, 96, 255);
            if (outside && p > 0.62f)
                lay(x, y, p > 0.86f ? 232 : 214, p > 0.86f ? 239 : 225, p > 0.86f ? 246 : 234, 255);
            /* the bank he heaped against the boards */
            const int32_t along = x < 60 || x > 620 ? y : x;
            const float deep = 7.0f + 4.5f * noise(along, 7, 37, 40, 6) + 2.2f * noise(along, 3, 7, 40, 7) + (noise(x, y, 3, 3, 8) - 0.5f) * 3.2f;
            const float t = d / deep;
            if (d < 900 && t <= 1) {
                const float s = t + (noise(x, y, 6, 3, 9) - 0.5f) * 0.5f + (grain(x, y, 10) - 0.5f) * 0.16f;
                if (s < 0.42f)
                    lay(x, y, 238, 243, 249, 255);
                else if (s < 0.74f)
                    lay(x, y, 214, 225, 236, 255);
                else
                    lay(x, y, 178, 196, 214, 255);
            } else if (d < 900 && t <= 1.13f)
                lay(x, y, 70, 100, 92, 255);
            else if (d < 900 && t < 1.8f && g < 0.13f)
                lay(x, y, 196, 212, 220, 255);
        }
    }
}

/* Churned earth: `much` how far it spreads, four browns from its edge in. */
static void earth(float much, const uint8_t c[4][3], int32_t thick)
{
    const float rough = s_of.on ? 0.62f + 0.48f * s_of.wear : 1.0f;     /* (new grass holds, but where they play) */
    for (int32_t y = 100; y < 798; y++)
        for (int32_t x = 56; x < 625; x++) {
            const float p = (s_of.on ? worn(x, y) * (0.45f + 0.70f * s_of.wear) : wear((float)x, (float)y)) * much + rough * ((noise(x, y, 24, 15, 21) - 0.5f) * 0.92f +
                            (noise(x, y, 7, 5, 22) - 0.5f) * 0.58f + (grain(x, y, 23) - 0.5f) * 0.22f) - (near_line(x, y) ? 0.12f : 0);
            if (p < 0.40f)
                continue;
            const int32_t k = p > 1.02f ? 3 : p > 0.80f ? 2 : grain(x, y, 24) < 0.55f;
            lay(x, y, c[k][0], c[k][1], c[k][2], thick);
        }
}

/* Patches of the grass turned: `at` how much of it, a colour. */
static void patches(float at, int32_t size, int32_t r, int32_t g, int32_t b, int32_t most, uint32_t salt)
{
    for (int32_t y = 0; y < GROUND_H; y++)
        for (int32_t x = 0; x < GROUND_W; x++) {
            const float p = noise(x, y, size, size * 3 / 4, salt) * 0.55f + noise(x, y, size / 3, size / 4, salt + 1) * 0.35f + grain(x, y, salt + 2) * 0.22f - 0.05f;
            const float k = clamp((p - (1 - at)) / 0.22f, 0, 1);
            if (k > 0.05f && !g_groundCover[y][x].a)
                lay(x, y, r, g, b, (int32_t)(k * (float)most));
        }
}

void SuperGround_Make(int32_t ground, uint32_t seed, int32_t boards)
{
    static const uint8_t kMud[4][3] = { { 92, 70, 40 }, { 80, 60, 34 }, { 70, 52, 30 }, { 58, 43, 26 } };
    static const uint8_t kDamp[4][3] = { { 78, 80, 40 }, { 70, 72, 36 }, { 74, 62, 36 }, { 66, 54, 32 } };
    static const uint8_t kSand[4][3] = { { 150, 136, 76 }, { 140, 126, 70 }, { 164, 142, 88 }, { 176, 152, 98 } };
    if (!boards)
        s_of.on = 0;                            /* (the training pitch is nobody's) */
    s_seed = (s_of.on ? s_of.club : seed) * 2654435761u + 77;
    if (s_of.on)
        worn_make();
    memset(g_groundCover, 0, sizeof g_groundCover);
    switch (ground) {
    case GROUND_WINTER: winter(boards); break;
    case GROUND_MUDDY:  earth(0.92f, kMud, 255); break;
    case GROUND_WET:    earth(0.42f, kDamp, 180); patches(0.50f, 40, 27, 72, 38, 150, 41); break;
    case GROUND_SOFT:   earth(0.66f, kDamp, 225); patches(0.36f, 40, 72, 98, 40, 110, 44); break;
    case GROUND_NORMAL: if (!s_of.on) earth(0.30f, kDamp, 48); break;
    case GROUND_DRY:    earth(0.62f, kSand, 215); patches(0.50f, 34, 132, 138, 60, 120, 47); break;
    case GROUND_HARD:   earth(0.86f, kSand, 235); patches(0.55f, 34, 150, 142, 78, 125, 50); break;
    case GROUND_FROSTY: patches(0.52f, 20, 176, 198, 186, 105, 53); break;
    }
    if (s_of.on)
        season(ground);
}

void SuperGround_Colour(int32_t ground, int32_t tone, int32_t x, int32_t y, uint8_t rgb[3])
{
    static const float kLine[2] = { 0.72f, 0.66f };
    const uint8_t (*g)[3] = kGrass[ground];
    const int32_t from = tone == TONE_LIGHT || tone == TONE_BRIGHT ? 0 : tone == TONE_DARK ? 2 : 1;
    float c[3] = { g[from][0], g[from][1], g[from][2] };
    if (s_of.on && ground != GROUND_WINTER)
        season_colour(ground, tone, x, y, c);
    if (x >= 0 && y >= 0 && x < GROUND_W && y < GROUND_H && g_groundCover[y][x].a) {
        const GroundPx p = g_groundCover[y][x];
        const float k = (float)p.a / 255.0f;
        c[0] += ((float)p.r - c[0]) * k;
        c[1] += ((float)p.g - c[1]) * k;
        c[2] += ((float)p.b - c[2]) * k;
    }
    for (int32_t i = 0; i < 3; i++) {
        if (tone == TONE_LINE || tone == TONE_LINE2)
            c[i] += (250.0f - c[i]) * kLine[tone - TONE_LINE];
        else if (tone == TONE_BRIGHT)
            c[i] = c[i] * 1.14f + 6;
        else if (tone == TONE_SHADE)
            c[i] *= 0.40f;
        else if (tone == TONE_SHADE2)
            c[i] *= 0.52f;
        else if (tone == TONE_SHADE3)
            c[i] *= 0.64f;
        rgb[i] = (uint8_t)(c[i] > 255 ? 255 : c[i]);
    }
}
#else
typedef int super_ground_is_empty;
#endif
