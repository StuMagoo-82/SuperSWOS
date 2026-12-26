/*
 * mod_superweather.c -- SuperSWOS Weather (bin/mods/superweather): snow, thunderstorms, rain, drizzle, fog and the shadows
 * of clouds over a match. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * What a match gets suits its pitch and its country (snow on a winter pitch, never where it does not snow) and many get
 * nothing at all. What falls belongs to the world, not the screen: it goes by as the camera moves, the nearest the fastest.
 * No footprints. The lightning is one flash that dies away, half a minute and more from the next, never while the ball is
 * near a goal, and can be switched off. The sounds are super_weather_sound.c's.
 *
 * Nothing here is seen by the match: it is drawn over the finished frame (the drops' splashes into the frame, under the
 * players), its clock is real time and its chances are its own. The weather of the last matches is kept
 * (mod_superpitches.c), so that a replay watched later has the weather its match had.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "game_types.h"
#include "gfx.h"
#include "mod_api.h"
#include "super_ground.h"
#include "super_pitches.h"
#include "super_weather.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "superweather"

extern int32_t Mods_IsOn(const char *id);
extern int32_t Night_Now(void);
extern float   Night_LitAt(int32_t x, int32_t y);

enum { NONE, SNOW, STORM, RAIN, DRIZZLE, FOG, CLOUDS, KINDS };
static const char *const kName[KINDS] = { "none", "snow", "thunderstorm", "rain", "drizzle", "fog", "cloud shadows" };

static int32_t s_kind, s_pending;
static uint32_t s_from;                 /* ms: when it was chosen */
static float s_wind = 1;                /* which way it blows, and how hard: -1.2 .. 1.2 */
static uint32_t s_flash, s_flashNext, s_thunder;
static int32_t s_thunderNear;

int32_t SuperWeather_On(void) { return Mods_IsOn(SLUG); }

static uint32_t mix(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9e3779b1u ^ (b + 1) * 0x85ebca77u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    return h ^ h >> 15;
}
static float part(uint32_t a, uint32_t b) { return (float)(mix(a, b) & 0xFFFF) / 65536.0f; }
static uint32_t s_rnd = 0x9d2c5681u;
static int32_t rnd(int32_t n)           /* (its own chances) */
{
    s_rnd ^= s_rnd << 13;
    s_rnd ^= s_rnd >> 17;
    s_rnd ^= s_rnd << 5;
    return (int32_t)(s_rnd % (uint32_t)n);
}
static float wrap(float v, float by) { return v - floorf(v / by) * by; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- which weather ---- */

static int32_t choose(int32_t dice, int32_t chance)
{
    /* of 100 matches on each ground, SNOW .. CLOUDS; the rest have none */
    static const uint8_t kOf100[GROUNDS][KINDS] = {
        [GROUND_WINTER] = { 0, 45,  0,  0,  0, 10,  0 },
        [GROUND_MUDDY]  = { 0,  0, 12, 25,  8,  0,  0 },
        [GROUND_WET]    = { 0,  0,  7, 28, 12,  0,  0 },
        [GROUND_SOFT]   = { 0,  0,  0,  5, 22, 12,  0 },
        [GROUND_NORMAL] = { 0,  0,  0,  0,  4,  4, 30 },
        [GROUND_DRY]    = { 0,  0,  0,  0,  0,  0, 35 },
        [GROUND_HARD]   = { 0,  0,  0,  0,  0,  0, 30 },
        [GROUND_FROSTY] = { 0,  0,  0,  0,  0, 22,  0 },
    };
    const char *own = ModApi_Setting(SLUG, "kind", "as it comes"), *often = ModApi_Setting(SLUG, "often", "now and then");
    for (int32_t k = SNOW; k < KINDS; k++)
        if (strcmp(own, kName[k]) == 0)
            return k == CLOUDS && Night_Now() ? NONE : k;    /* (no sun, no shadows of clouds) */
    int32_t ground = SuperPitches_Ground(), sum = 0;
    if (ground < 0) {
        ground = ModApi_PitchType();
        if (ground < 0 || ground > GROUND_HARD)
            return NONE;
        if (ground == GROUND_WINTER && !SuperPitches_SnowCountry())
            ground = GROUND_FROSTY;
    }
    for (int32_t k = SNOW; k < KINDS; k++)
        sum += kOf100[ground][k];
    const int32_t any = strcmp(often, "every match") == 0 ? 100 : strcmp(often, "often") == 0 ? sum * 8 / 5 : sum;
    if (chance >= any)
        return NONE;
    dice = dice % sum;
    for (int32_t k = SNOW; k < KINDS; k++)
        if ((dice -= kOf100[ground][k]) < 0)
            return k == CLOUDS && Night_Now() ? NONE : k;
    return NONE;
}

static void begin(int32_t kind)
{
    s_kind = kind;
    s_from = ModApi_Ticks();
    s_flash = s_thunder = 0;
    s_flashNext = s_from + 12000 + (uint32_t)rnd(14000);
}

static void match_start(void)
{
    s_pending = 1;
    s_kind = NONE;
}

/* Chosen once the match has its pitch: at its first frame. */
static void match_first(void)
{
    s_pending = 0;
    s_rnd ^= ModApi_Ticks() * 2654435761u | 1;
    rnd(9);
    const int32_t dice = rnd(10007), kind = choose(dice, rnd(100));
    s_wind = (float)(rnd(2) ? 1 : -1) * (0.6f + (float)rnd(600) / 1000.0f);
    begin(kind);
    SuperMatch_Keep(kind);
    fprintf(stderr, "[weather] %s\n", kName[kind]);
}

/* A replay with no match round it (VIEW's, or after the final whistle). */
static void replay_first(void)
{
    const uint32_t now = SuperMatch_Key();
    int32_t kind, snows;
    if (SuperMatch_Kept(&kind, &snows)) {
        begin(kind < NONE || kind >= KINDS ? NONE : kind);
        return;
    }
    begin(choose((int32_t)(mix(now, 1) % 10007), (int32_t)(mix(now, 2) % 100)));
}

/* ---- drawing ---- */

static float s_w, s_h, s_in;            /* the picture's size; how far the match has faded in */
static float s_cx, s_cy, s_t;           /* the camera; seconds */

static SDL_Color tone(float r, float g, float b, float a)
{
    const SDL_Color c = { (Uint8)clampf(r, 0, 255), (Uint8)clampf(g, 0, 255), (Uint8)clampf(b, 0, 255), (Uint8)clampf(a * 255.0f, 0, 255) };
    return c;
}

enum { QUADS = 1500 };
static GfxVertex s_v[QUADS * 4];
static int s_i[QUADS * 6];
static int32_t s_n;
static void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, SDL_Color head, SDL_Color tail)
{
    static const int kIn[6] = { 0, 1, 2, 0, 2, 3 };
    if (s_n >= QUADS)
        return;
    GfxVertex *v = &s_v[s_n * 4];
    const SDL_FPoint at[4] = { { x0, y0 }, { x1, y1 }, { x2, y2 }, { x3, y3 } };
    for (int32_t i = 0; i < 4; i++) {
        v[i].position = at[i];
        v[i].color = i < 2 ? head : tail;
        v[i].tex_coord.x = i == 1 || i == 2 ? 1.0f : 0.0f;
        v[i].tex_coord.y = i >= 2 ? 1.0f : 0.0f;
    }
    for (int32_t i = 0; i < 6; i++)
        s_i[s_n * 6 + i] = s_n * 4 + kIn[i];
    s_n++;
}
static void quads_out(GfxTexture *tex)
{
    if (s_n)
        Gfx_Geometry(tex, s_v, s_n * 4, s_i, s_n * 6);
    s_n = 0;
}

static void fill(GfxBlend blend, SDL_Color c)
{
    const SDL_FRect all = { 0, 0, s_w, s_h };
    Gfx_SetBlend(blend);
    Gfx_FillRect(&all, c);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
}
/* The light going: the picture times a colour. `most` 1 all of it. */
static void gloom(float r, float g, float b, float most)
{
    most *= s_in * (Night_Now() ? 0.45f : 1.0f);
    fill(GFX_BLEND_MOD, tone(255 - (255 - r) * most, 255 - (255 - g) * most, 255 - (255 - b) * most, 1));
}

/* A place on the screen for what is at x, y of a patch of sky `by` larger than it, `depth` as near (1 on the ground). */
static float over(float at, float cam, float size, float by, float depth) { return wrap(at - cam * depth, size + by * 2) - by; }

static void snow(void)
{
    static GfxTexture *flake;
    if (!flake) {
        uint8_t px[16 * 16 * 4];
        for (int32_t i = 0; i < 256; i++) {
            const float dx = (float)(i % 16) - 7.5f, dy = (float)(i / 16) - 7.5f, r = sqrtf(dx * dx + dy * dy);
            px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 255;
            px[i * 4 + 3] = (uint8_t)(clampf((7.6f - r) / 2.6f, 0, 1) * 255);
        }
        flake = Gfx_CreateTexture(16, 16, 1);
        if (!flake)
            return;
        Gfx_UpdateTexture(flake, px, 16 * 4);
    }
    static const struct { float n, size, fall, drift, alpha, depth; } kLayer[3] = {
        { 190, 0.80f, 30, 14, 0.72f, 1.0f }, { 130, 1.10f, 50, 24, 0.90f, 1.06f }, { 46, 1.90f, 78, 38, 0.92f, 1.18f } };
    const float area = s_w * s_h / (436.0f * 272.0f), lit = Night_Now() ? 0.86f : 1.0f;
    gloom(236, 240, 246, 1);
    for (uint32_t l = 0; l < 3; l++) {
        const int32_t n = (int32_t)(kLayer[l].n * area * (0.80f + 0.20f * sinf(s_t * 0.05f)));
        for (int32_t i = 0; i < n; i++) {
            const uint32_t id = l * 4096 + (uint32_t)i;
            const float sway = sinf(s_t * (0.7f + part(id, 5)) + part(id, 6) * 6.28f) * 5.0f, pace = 0.85f + 0.3f * part(id, 3);
            const float x = over(part(id, 1) * (s_w + 16) + s_t * kLayer[l].drift * s_wind * pace + sway, s_cx, s_w, 8, kLayer[l].depth);
            const float y = over(part(id, 2) * (s_h + 16) + s_t * kLayer[l].fall * pace, s_cy, s_h, 8, kLayer[l].depth);
            const float r = kLayer[l].size * (0.85f + 0.3f * part(id, 4));
            const SDL_Color c = tone(246 * lit, 249 * lit, 252 * lit, kLayer[l].alpha * s_in);
            quad(x - r, y - r, x + r, y - r, x + r, y + r, x - r, y + r, c, c);
        }
    }
    quads_out(flake);
}

static void rain(const float n[3], float fall, float length, float alpha)
{
    static const struct { float fall, length, alpha, wide, depth; } kLayer[3] = {
        { 0.80f, 0.62f, 0.62f, 0.55f, 1.0f }, { 1.0f, 1.0f, 1.0f, 0.65f, 1.06f }, { 1.3f, 1.44f, 1.15f, 1.0f, 1.2f } };
    const float area = s_w * s_h / (436.0f * 272.0f), slant = 0.27f * s_wind, across = 1 / sqrtf(1 + slant * slant);
    for (uint32_t l = 0; l < 3; l++)
        for (int32_t i = 0; i < (int32_t)(n[l] * area); i++) {
            const uint32_t id = 20000 + l * 4096 + (uint32_t)i;
            const float len = length * kLayer[l].length, v = fall * kLayer[l].fall * (0.88f + 0.24f * part(id, 3)), by = len + 4;
            const float x = over(part(id, 1) * (s_w + by * 2) + s_t * v * slant, s_cx, s_w, by, kLayer[l].depth);
            const float y = over(part(id, 2) * (s_h + by * 2) + s_t * v, s_cy, s_h, by, kLayer[l].depth);
            const float hx = kLayer[l].wide / 2 * across, hy = -hx * slant, tx = x - len * slant, ty = y - len;
            const float a = alpha * kLayer[l].alpha * (0.7f + 0.3f * part(id, 4)) * s_in;
            quad(x - hx, y - hy, x + hx, y + hy, tx + hx, ty + hy, tx - hx, ty - hy, tone(208, 220, 234, a), tone(208, 220, 234, a * 0.25f));
        }
    quads_out(NULL);
}

/* Noise over the world, 0..1, in blobs of about `size`. */
static float haze(float x, float y, float size, uint32_t salt)
{
    const float fx = floorf(x / size), fy = floorf(y / size);
    float u = x / size - fx, v = y / size - fy;
    const uint32_t cx = (uint32_t)(int32_t)fx, cy = (uint32_t)(int32_t)fy;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    const float a = part(cx * 73856093u ^ cy, salt), b = part((cx + 1) * 73856093u ^ cy, salt);
    const float c = part(cx * 73856093u ^ (cy + 1), salt), d = part((cx + 1) * 73856093u ^ (cy + 1), salt);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
/* The same with no squares to be seen in it: two of them, each at its own angle, pushed about by a third. */
static float drift(float x, float y, float size, uint32_t salt)
{
    const float px = x + (haze(x, y, size * 0.6f, salt + 7) - 0.5f) * size * 0.7f, py = y + (haze(y, x, size * 0.6f, salt + 8) - 0.5f) * size * 0.7f;
    return haze(px * 0.80f + py * 0.60f, py * 0.80f - px * 0.60f, size, salt) * 0.55f +
           haze(px * 0.34f - py * 0.94f + 500, px * 0.94f + py * 0.34f, size * 0.77f, salt + 1) * 0.45f;
}

/* Fog, or the clouds' shadows: a small picture of it, a quarter the size, drawn large and soft. */
static void veil(int32_t fog)
{
    enum { STEP = 4, MOST_W = 260, MOST_H = 80 };
    static uint8_t px[MOST_W * MOST_H * 4];
    static GfxTexture *tex;
    static int32_t tw, th;
    const int32_t w = (int32_t)s_w / STEP + 2, h = (int32_t)s_h / STEP + 2;
    if (w > MOST_W || h > MOST_H)
        return;
    if (!tex || tw != w || th != h) {
        if (tex)
            Gfx_DestroyTexture(tex);
        tex = Gfx_CreateTexture(w, h, 1);
        tw = w;
        th = h;
        if (!tex)
            return;
    }
    static float bx = -1, by;                   /* (where it is thin: the ball, followed gently) */
    ModBall ball;
    float gx = s_w / 2, gy = s_h / 2;
    if (!ModApi_InReplay() && ModApi_Ball(&ball)) {
        gx = clampf((float)ball.x - s_cx, 0, s_w);
        gy = clampf((float)ball.y - s_cy, 0, s_h);
    }
    if (bx < 0) {
        bx = gx;
        by = gy;
    }
    bx += (gx - bx) * 0.06f;
    by += (gy - by) * 0.06f;
    const int32_t dark = Night_Now();
    const float go = s_t * s_wind;
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            const float sx = (float)(x * STEP), sy = (float)(y * STEP), wx = sx + s_cx, wy = sy + s_cy;
            uint8_t *o = &px[(y * w + x) * 4];
            float a;
            if (fog) {
                const float n = drift(wx - go * 9, wy + s_t * 2, 130, 61) * 0.7f + haze(wx - go * 15, wy, 44, 65) * 0.3f;
                const float dx = sx - bx, dy = (sy - by) * 1.25f, d = clampf((sqrtf(dx * dx + dy * dy) - 45) / 130, 0, 1);
                a = clampf(0.22f + (n - 0.3f) * 0.75f, 0.10f, 0.62f) * (0.30f + 0.70f * d * d * (3 - 2 * d));
                float night = 1;
                if (dark) {                 /* (the fog has the light of its place: bright by a lamp, thin and dark away from them) */
                    const float t = clampf((Night_LitAt((int32_t)wx, (int32_t)wy) - 0.5f) / 1.1f, 0, 1);
                    night = 0.36f + 0.46f * t;
                    a *= 0.62f + 0.24f * t;
                }
                o[0] = (uint8_t)(208 * night);
                o[1] = (uint8_t)(214 * night);
                o[2] = (uint8_t)(220 * night);
            } else {
                const float n = drift(wx - go * 17, wy + s_t * 6, 210, 71) * 0.82f + haze(wx - go * 17, wy + s_t * 6, 60, 75) * 0.18f;
                const float k = clampf((n - 0.49f) / 0.11f, 0, 1);
                a = 0.25f * k * k * (3 - 2 * k);
                o[0] = 8;
                o[1] = 18;
                o[2] = 34;
            }
            o[3] = (uint8_t)(a * s_in * 255);
        }
    Gfx_UpdateTexture(tex, px, w * 4);
    const SDL_FRect dst = { -(float)STEP / 2, -(float)STEP / 2, (float)(w * STEP), (float)(h * STEP) };
    Gfx_DrawTexture(tex, NULL, &dst);
}

/* The next flash's turn: only while the match is on, and nothing is about to happen at a goal. */
static void lightning(uint32_t now)
{
    ModBall b;
    if (s_thunder && (int32_t)(now - s_thunder) >= 0) {
        if (ModApi_SettingInt(SLUG, "thunder", 1))
            /* (the weather's one sound: under a match, any hiss of rain or wind is a distraction) */
            WeatherSound_Thunder(s_thunderNear);
        s_thunder = 0;
    }
    if (ModApi_InReplay() || !ModApi_InMatch() || (int32_t)(now - s_flashNext) < 0)
        return;
    if (ModApi_Ball(&b) && (b.y < 260 || b.y > 640)) {
        s_flashNext = now + 1500;
        return;
    }
    s_flash = now | 1;
    s_flashNext = now + 28000 + (uint32_t)rnd(45000);
    s_thunder = now + 500 + (uint32_t)rnd(2600);
    s_thunderNear = 256 - (int32_t)(s_thunder - now) / 16;
    s_thunder |= 1;
}

static void frame_under(void)
{
    const int32_t live = ModApi_InMatch(), replay = ModApi_InReplay();
    int sw, sh;
    if (live && s_pending)
        match_first();
    if ((!live && !replay) || s_kind == NONE || ModApi_InMenus())
        return;
    const uint32_t now = ModApi_Ticks();
    int16_t cx, cy;
    uint8_t r, g, b;
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SpaceSize(&sw, &sh);
    ModApi_Camera(&cx, &cy);
    ModApi_PaletteColour(2, &r, &g, &b);
    s_w = (float)sw;
    s_h = (float)sh;
    s_cx = cx;
    s_cy = cy;
    s_in = clampf((float)g / 238.0f, 0, 1);
    s_t = (float)(now - s_from) / 1000.0f + 100;
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    switch (s_kind) {
    case SNOW:
        snow();
        break;
    case STORM: {
        float lit = 0;
        lightning(now);
        if (s_flash && now - s_flash < 700 && ModApi_SettingInt(SLUG, "lightning", 1)) {
            const float t = (float)(now - s_flash) / 1000.0f;
            lit = t < 0.05f ? t / 0.05f : expf(-(t - 0.05f) / 0.13f);
        }
        gloom(188, 199, 222, 1 - lit);
        if (lit > 0.01f)
            fill(GFX_BLEND_ALPHA, tone(214, 226, 255, 0.24f * lit * s_in));
        rain((const float[3]){ 150, 120, 44 }, 640, 17, 0.46f);
        break;
    }
    case RAIN:
        gloom(214, 221, 234, 1);
        rain((const float[3]){ 120, 85, 22 }, 560, 13, 0.42f);
        break;
    case DRIZZLE:
        gloom(224, 229, 236, 1);
        fill(GFX_BLEND_ALPHA, tone(196, 204, 210, (Night_Now() ? 0.05f : 0.11f) * s_in));
        rain((const float[3]){ 210, 120, 0 }, 290, 5, 0.42f);
        break;
    case FOG:
        veil(1);
        break;
    case CLOUDS:
        veil(0);
        break;
    }
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

/* ---- the splashes: in the frame, on the pitch, before anybody is drawn ---- */

static void splashes(void)
{
    enum { ACROSS = 1024, DOWN = 320 };
    const int32_t n = s_kind == STORM ? 330 : s_kind == RAIN ? 210 : s_kind == DRIZZLE ? 90 : 0;
    int32_t stride, w, h;
    int16_t cx, cy;
    uint8_t *fb = n && (ModApi_InMatch() || ModApi_InReplay()) ? ModApi_Frame(&stride) : NULL;
    if (!fb)
        return;
    static uint8_t bright, dim;
    static uint32_t when;
    const uint32_t now = ModApi_Ticks();
    if (!bright || now - when > 400) {          /* (the match's colours fade in) */
        when = now;
        bright = ModApi_NearestColour(176, 192, 204);
        dim = ModApi_NearestColour(120, 146, 140);
    }
    ModApi_ScreenSize(&w, &h);
    ModApi_Camera(&cx, &cy);
    for (int32_t i = 0; i < n; i++) {
        const uint32_t t = now + (mix((uint32_t)i, 91) & 1023), cycle = t / 420, age = t % 420, at = mix((uint32_t)i * 977 + 13, cycle);
        if (age >= 180)
            continue;
        const int32_t x = (int32_t)((at & 1023) - (uint32_t)(int32_t)cx) & (ACROSS - 1);
        const int32_t y = (int32_t)wrap((float)((at >> 10) % DOWN) - (float)cy, DOWN);
        const int32_t wx = x + cx, wy = y + cy;
        if (x < 3 || y < 2 || x >= w - 3 || y >= h - 2 || wx < 58 || wx > 622 || wy < 132 || wy > 766)
            continue;
        uint8_t *p = fb + y * stride + x;
        if (age < 60)
            *p = bright;
        else if (age < 120)
            p[-1 - stride] = p[1 - stride] = bright;
        else
            p[-2 - stride] = p[2 - stride] = dim;
    }
}

static void replay_begin(int32_t first, int32_t fresh)
{
    (void)fresh;
    if (first && !ModApi_InMatch())
        replay_first();
    splashes();
}

const ModDef ModDef_superweather = {
    .slug = SLUG,
    .matchStart = match_start,
    .pitchDrawn = splashes,
    .replayFrameBegin = replay_begin,
    .frameUnder = frame_under,
};

#endif /* SWOS_SDL_BUILD */
