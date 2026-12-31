/*
 * mod_nets.c -- Bulging Nets (SuperSWOS, bin/mods/bulgingnets): the net gives when the ball hits it, a nudge for a tap-in and a
 * big one for a thunderbolt, and springs back. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The ball's own numbers tell when it hits: inside a goal it loses most of its speed in one frame (ball_physics.c's back net
 * and roof). The nets are the goals' two sprites (images 1091, the far goal's roof, and 1092, the near goal seen from behind)
 * and, in the far goal, the back wall on the pitch itself. A sprite is left out and drawn here with its columns moved; the
 * wall's pixels are moved in the frame before anybody is drawn on it.
 *
 * A hit is remembered with where the ball was on the picture, so a replay of it, which has no ball but a sprite at a place,
 * bulges the net again. Drawing only: nothing here is seen by the match, and it draws no random numbers.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "hd_ground.h"
#include "mod_api.h"
#include "mods.h"
#include "game_types.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define SLUG "bulgingnets"

extern int32_t ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);

enum { IMG_FAR = 1091, IMG_NEAR = 1092 };
enum { LEFT = 300, FAR_TOP = 106, WIDE = 73, MOUTH = 302, MOUTH_END = 366, FAR_LINE = 129, NEAR_LINE = 769 };

/* One goal's net now. */
typedef struct {
    uint32_t start;                     /* ms; 0 still */
    float    size, x, high;             /* its most, in pixels; across the sprite; 0 along the ground .. 1 at the bar */
} Net;
static Net s_net[2];                    /* far, near */

/* The match's hits, for its replays. */
typedef struct { int16_t left, top; uint16_t image; uint8_t goal; float size, x, high; } Hit;
enum { HITS = 64 };
static Hit s_hit[HITS];
static int32_t s_hits, s_waits;         /* s_waits: the last one has no picture yet */

static ModBall s_was;
static int32_t s_nearTop = 751;         /* the near goal's sprite's top in the world */
static int32_t s_known;
static int16_t s_rLeft, s_rTop;
static uint32_t s_rSaid;

static int32_t setting_big(void)
{
    const char *c = ModApi_Setting(SLUG, "size", "normal");
    return c[0] == 's' ? 60 : c[0] == 'b' ? 150 : 100;
}

/* ---- the hit ---- */

static float swing(const Net *n);
static void net_hit(int32_t goal, float size, float x, float high)
{
    if (fabsf(swing(&s_net[goal])) > size)      /* (the same ball rolling back into a net still full of it) */
        return;
    s_net[goal] = (Net){ ModApi_Ticks() | 1, size, x, high };
}

static void match_start(void)
{
    s_hits = s_waits = s_known = 0;
    s_net[0].start = s_net[1].start = 0;
}

static void match_frame(void)
{
    ModBall b;
    if (!ModApi_Ball(&b)) {
        s_known = 0;
        return;
    }
    const ModBall w = s_was;
    const int32_t had = s_known;
    s_was = b;
    s_known = 1;
    if (!had || w.speed < 160 || b.speed > w.speed / 2)
        return;
    if (b.x < MOUTH - 3 || b.x > MOUTH_END + 3 || b.z > 20 || abs(b.x - w.x) > 24 || abs(b.y - w.y) > 24)
        return;
    const int32_t goal = b.y < FAR_LINE - 2 && b.y > 112 ? 0 : b.y > NEAR_LINE + 2 && b.y < 785 ? 1 : -1;
    if (goal < 0)
        return;
    float size = 1.0f + (float)(w.speed - 300) / 480.0f;        /* (a rolling ball 700, a shot 1500 .. 2800) */
    size = size > 6 ? 6 : size < 1 ? 1 : size;
    const float x = (float)(b.x - 1 - LEFT), high = b.z > 15 ? 1 : (float)b.z / 15;
    net_hit(goal, size, x, high);
    if (s_hits == HITS) {
        for (int32_t i = 1; i < HITS; i++)
            s_hit[i - 1] = s_hit[i];
        s_hits--;
    }
    s_hit[s_hits++] = (Hit){ 0, 0, 0, (uint8_t)goal, size, x, high };
    s_waits = 1;
    fprintf(stderr, "[nets] (%d) %s goal hit at %d, %d high, speed %d: %.1f pixels\n", (int)s_nearTop, goal ? "near" : "far", (int)b.x, (int)b.z, (int)w.speed, (double)size);
}

/* ---- how far it is out now ---- */

static float swing(const Net *n)
{
    if (!n->start)
        return 0;
    const float t = (float)(ModApi_Ticks() - n->start) / 1000.0f, most = n->size * (float)setting_big() / 100.0f;
    if (t > 1.6f)
        return 0;
    if (t < 0.05f)
        return most * t / 0.05f;
    const float u = t - 0.05f;
    return most * (expf(-u / 0.20f) * 0.55f + expf(-u / 0.38f) * 0.45f * cosf(u * 26.4f));
}

/* `x` across the sprite: nothing at the posts, the most where the ball hit. */
static float across(const Net *n, int32_t x, float wide)
{
    const float k = ((float)x - n->x) / wide;
    float e = (float)(x < WIDE / 2 ? x - 1 : WIDE - 2 - x) / 9.0f;
    e = e < 0 ? 0 : e > 1 ? 1 : e;
    return expf(-k * k) * e;
}

/* For the goals in HD (hd_ground.c), whose nets are finer and need more to be seen: a bigger pocket, held a moment, that shakes
 * as it goes. */
float Nets_Out(int32_t goal, float *x, float *high)
{
    const Net *n = &s_net[goal != 0];
    *x = n->x;
    *high = n->high;
    if (!n->start || !Mods_IsOn(SLUG))
        return 0;
    const float t = (float)(ModApi_Ticks() - n->start) / 1000.0f, most = (1.2f + n->size * 1.5f) * (float)setting_big() / 100.0f;
    if (t < 0.06f)
        return most * t / 0.06f;
    const float u = t < 0.18f ? 0 : t - 0.18f;
    return u > 2.4f ? 0 : most * (expf(-u / 0.42f) * 0.6f + expf(-u / 0.5f) * 0.4f * cosf(u * 17));
}

static int32_t near_int(float v) { return (int32_t)floorf(v + 0.5f); }

static uint8_t *s_px;
static int32_t s_stride, s_w, s_h;
static int32_t frame_get(void)
{
    s_px = ModApi_Frame(&s_stride);
    ModApi_ScreenSize(&s_w, &s_h);
    return s_px != NULL;
}
static void dot(int32_t x, int32_t y, uint8_t c)
{
    if (x >= 0 && y >= 0 && x < s_w && y < s_h)
        s_px[y * s_stride + x] = c;
}

/* The far goal's roof: its back edge rises, the mesh stretched under it; the bar stays. */
static void far_draw(int32_t x0, int32_t y0, const uint8_t *pix, int32_t stride, int32_t w, int32_t h)
{
    const Net *n = &s_net[0];
    const float out = swing(n) * (0.55f + 0.45f * n->high);
    for (int32_t x = 0; x < w; x++) {
        const int32_t d = near_int(out * across(n, x, 16));
        for (int32_t y = -8; y < h; y++) {
            uint8_t c = 0;
            if (y >= 4 || d == 0 || x < 3 || x >= w - 3)
                c = y >= 0 ? pix[y * stride + x] : 0;
            else if (y == -d)
                c = 2;                                  /* the edge */
            else if (y > -d)
                c = pix[(3 - ((3 - y) & 1)) * stride + x];      /* the mesh's rows, white and grey in turn */
            if (y < 4 && y > -d && d && x >= 3 && x < w - 3 && ((3 - y) & 1))
                c = pix[3 * stride + x] ? 0 : 1;        /* (the row between: the knots the other way) */
            if (c)
                dot(x0 + x, y0 + y, c);
        }
    }
}

/* The near goal, seen from behind: the net comes towards us round the ball. How far down pixel x, y of its sprite moves. */
static int32_t near_shift(int32_t x, int32_t y)
{
    const Net *n = &s_net[1];
    const float row = 21.0f - 12.0f * n->high, k = ((float)y - row) / 9.0f;
    if (y < 2)
        return 0;
    return near_int(swing(n) * 1.25f * across(n, x, 15) * expf(-k * k) * (y > 8 ? 1.0f : (float)(y - 2) / 6.0f));
}

static void near_draw(int32_t x0, int32_t y0, const uint8_t *pix, int32_t stride, int32_t w, int32_t h)
{
    for (int32_t y = 0; y < h + 8; y++)
        for (int32_t x = 0; x < w; x++) {
            const int32_t by = near_shift(x, y), from = y - by;
            uint8_t c = from >= (by ? 2 : 0) && from < h ? pix[from * stride + x] : 0;
            if (c == 1 && by >= 3 && !((x + y) & 1) && near_shift(x, y - 2) < by)       /* (its brow, to the light) */
                c = 2;
            if (c)
                dot(x0 + x, y0 + y, c);
        }
}

/* The goals are on the pitch as well, under their sprites, and show through the mesh: moved with it, before anybody is drawn. */
static void pitch_moved(void)
{
    enum { NEAR_HIGH = 28 };
    const int32_t NEAR_TOP = s_nearTop;
    const float out = swing(&s_net[0]);
    int16_t cx, cy;
    if (HdGround_On() || (fabsf(out) < 0.4f && fabsf(swing(&s_net[1])) < 0.4f) || !frame_get())
        return;
    ModApi_Camera(&cx, &cy);
#define AT(y_) s_px[((y_) - cy) * s_stride + sx]
#define ON(y_) ((y_) - cy >= 0 && (y_) - cy < s_h)
    for (int32_t x = 0; x < WIDE; x++) {
        const int32_t sx = LEFT + x - cx;
        if (sx < 0 || sx >= s_w)
            continue;
        if (fabsf(out) >= 0.4f && x >= 3 && x < WIDE - 3) {
            /* the far goal's back wall pushed away from us; grass where its roof was */
            const int32_t d = near_int(out * (0.75f - 0.35f * s_net[0].high) * across(&s_net[0], x, 14));
            for (int32_t y = FAR_TOP + 7; d > 0 && y <= FAR_TOP + 14; y++)
                if (ON(y) && ON(y + d))
                    AT(y) = AT(y + d);
            if (near_int(out * (0.55f + 0.45f * s_net[0].high) * across(&s_net[0], x, 16)))
                for (int32_t y = FAR_TOP; y < FAR_TOP + 4; y++)
                    if (ON(y) && ON(y - 8))
                        AT(y) = AT(y - 8);
        }
        if (fabsf(swing(&s_net[1])) >= 0.4f) {
            uint8_t was[NEAR_HIGH + 8];
            for (int32_t y = 0; y < NEAR_HIGH + 8; y++)
                was[y] = ON(NEAR_TOP + y) ? AT(NEAR_TOP + y) : 0;
            for (int32_t y = 2; y < NEAR_HIGH + 8; y++) {
                const int32_t by = near_shift(x, y), from = y - by;
                if (by && from >= 2 && from < NEAR_HIGH && ON(NEAR_TOP + y) && ON(NEAR_TOP + from))
                    AT(NEAR_TOP + y) = was[from];
            }
        }
    }
#undef AT
#undef ON
}

static int32_t net_draw(int32_t image, int32_t x, int32_t y)
{
    const Net *n = &s_net[image == IMG_NEAR];
    const uint8_t *pix;
    if (image == IMG_NEAR) {
        int16_t cx, cy;
        ModApi_Camera(&cx, &cy);
        s_nearTop = y + cy;
    }
    int32_t stride, w, h;
    if (HdGround_On() || fabsf(swing(n)) < 0.4f || !ModApi_SpritePixels(image, &pix, &stride, &w, &h) || w != WIDE || !frame_get())
        return 0;
    (image == IMG_NEAR ? near_draw : far_draw)(x, y, pix, stride, w, h);
    return 1;
}

/* ---- the hooks ---- */

static int32_t sprite_draw(const Sprite *s, const SpriteGraphics *gfx, int16_t *x, int16_t *y)
{
    extern int _menu_draw_x_offset;
    if (ModApi_InReplay())
        return 0;
    if (s_waits && ModApi_SpriteKind(s) == MODSPRITE_BALL) {
        int16_t cx, cy;
        ModApi_Camera(&cx, &cy);
        s_hit[s_hits - 1].left = (int16_t)(*x + _menu_draw_x_offset + cx);
        s_hit[s_hits - 1].top = (int16_t)(*y + cy);
        s_hit[s_hits - 1].image = (uint16_t)s->imageIndex;
        s_waits = 0;
    }
    (void)gfx;
    return s->imageIndex == IMG_FAR || s->imageIndex == IMG_NEAR ? net_draw(s->imageIndex, *x + _menu_draw_x_offset, *y) : 0;
}

static int32_t replay_draw(uint16_t image, int16_t left, int16_t top, int16_t screenX, int16_t screenY)
{
    for (int32_t i = 0; i < s_hits; i++) {
        const Hit *h = &s_hit[i];
        if (!h->image || abs((int)image - h->image) > 6 || abs(left - h->left) > 1 || abs(top - h->top) > 1)
            continue;
        if ((s_rLeft != left || s_rTop != top) && ModApi_Ticks() - s_rSaid > 700) {
            net_hit(h->goal, h->size, h->x, h->high);
            s_rSaid = ModApi_Ticks();
        }
        s_rLeft = left;
        s_rTop = top;
        break;
    }
    return image == IMG_FAR || image == IMG_NEAR ? net_draw(image, screenX, screenY) : 0;      /* (the frame's own column) */
}

static void replay_begin(int32_t first, int32_t fresh)
{
    (void)fresh;
    if (first) {
        s_net[0].start = s_net[1].start = 0;
        s_rSaid = 0;
        s_rLeft = s_rTop = 0;
    }
    pitch_moved();
}

const ModDef ModDef_bulgingnets = {
    .slug = SLUG,
    .matchStart = match_start,
    .matchFrame = match_frame,
    .pitchDrawn = pitch_moved,
    .spriteDraw = sprite_draw,
    .replayFrameBegin = replay_begin,
    .replaySpriteDraw = replay_draw,
};

/* Several Subs (bin/mods/manysubs): the bench does it (bench_subs.c). */
const ModDef ModDef_manysubs = { .slug = "manysubs" };

#endif /* SWOS_SDL_BUILD */
