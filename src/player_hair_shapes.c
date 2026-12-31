/*
 * player_hair_shapes.c -- SuperSWOS's hairstyles, frame by frame (include/player_hair.h): blond, shaved, a ponytail,
 * long hair, over the game's own 101 frames of an outfield player, in raw colours. No tail floats: every pixel added
 * touches the hair it hangs from, in every frame.
 *
 * What the head is seen from is known per frame (kView). An upright frame's hair is five wide and four rows high at
 * most, so what is added stands at fixed places from its top row and its outer columns; a falling or sliding one's goes
 * away from the face, along the line from the face's middle to the hair's.
 */
#include "player_hair.h"

#ifdef SWOS_SDL_BUILD
#include <math.h>
#include <string.h>

enum { W = HAIR_FRAME_W };

/* b from behind, f the face, r / l facing right / left, d / e the face half left / half right, u / v away and half left /
 * half right, x falling; a capital letter: running, the hair in the air. */
static const char kView[] =
    "bBBfffrRRlLLdDDeEEuUUvVV"          /*   0..23 the eight ways, standing and two of running */
    "bbbfffbbbfffrrrlllddd" "eeeuuuvvv" /*  24..53 arms up, the ball held for a throw-in (three each) */
    "xfxxxxxxbxxxxxxxxxxx"              /*  54..73 falls, slides, headers */
    "ffbfrldeuv" "bfrldeuv" "BFRLDEUV" "v"; /* 74..100 up in the air */

int32_t PlayerHair_View(int32_t f)
{
    const char v = f >= 0 && f < HAIR_FRAMES ? kView[f] : 'x';
    return v >= 'A' && v <= 'Z' ? v + 32 : v;
}

static int32_t is_hair(uint8_t c) { return c == 13 || c == 9 || c == 12; }

typedef struct { uint8_t *px; int32_t nl, bad; } Frame;

static void set(Frame *o, int32_t x, int32_t y, uint8_t c)
{
    if (x < 0 || x >= W || y < 0 || y >= o->nl) {
        o->bad++;
        return;
    }
    for (int32_t dy = -1; dy <= 1; dy++)        /* (only where it touches hair: nothing floats) */
        for (int32_t dx = -1; dx <= 1; dx++) {
            const int32_t a = x + dx, b = y + dy;
            if (a >= 0 && a < W && b >= 0 && b < o->nl && (is_hair(o->px[b * W + a]) || o->px[b * W + a] == HAIR_RAW_SHINE)) {
                o->px[y * W + x] = c;
                return;
            }
        }
}

/* A falling player's: the hair's end away from his face. */
static void falling(Frame *o, int32_t style)
{
    double hx = 0, hy = 0, fx = 0, fy = 0, best = -99;
    int32_t hn = 0, fn = 0, bx = 0, by = 0;
    uint8_t was[HAIR_FRAME_H * W];
    memcpy(was, o->px, (size_t)o->nl * W);
#define AT(x, y) was[(y) * W + (x)]
    for (int32_t y = 0; y < o->nl; y++)
        for (int32_t x = 0; x < W; x++)
            if (is_hair(AT(x, y))) { hx += x; hy += y; hn++; }
    if (!hn)
        return;
    hx /= hn, hy /= hn;
    for (int32_t y = 0; y < o->nl; y++)
        for (int32_t x = 0; x < W; x++)
            if ((AT(x, y) == 6 || AT(x, y) == 5 || AT(x, y) == 2 || AT(x, y) == 1) && hypot(x - hx, y - hy) < 3.3) { fx += x; fy += y; fn++; }
    if (!fn)
        return;
    double dx = hx - fx / fn, dy = hy - fy / fn;
    const double len = hypot(dx, dy);
    if (len < 0.1)
        return;
    dx /= len, dy /= len;
    dy += 0.45;                                 /* (and down: hair falls too) */
    const double l2 = hypot(dx, dy);
    if (l2 > 0.1) dx /= l2, dy /= l2;
    for (int32_t y = 0; y < o->nl; y++)
        for (int32_t x = 0; x < W; x++) {
            const double d = (x - hx) * dx + (y - hy) * dy;
            if (is_hair(AT(x, y)) && d > best) { best = d; bx = x; by = y; }
        }
    if (style == HAIR_BIG) {                    /* an afro: a block more all round, where there is only grass or his shadow */
        for (int32_t y = 0; y < o->nl; y++)
            for (int32_t x = 0; x < W; x++)
                if (AT(x, y) == 0 || AT(x, y) == 8)
                    if ((x > 0 && is_hair(AT(x - 1, y))) || (x < W - 1 && is_hair(AT(x + 1, y))) || (y > 0 && is_hair(AT(x, y - 1))) ||
                        (y < o->nl - 1 && is_hair(AT(x, y + 1))))
                        set(o, x, y, 9);
        return;
    }
    if (style == HAIR_TAIL) {
        const int32_t sx = dx > 0.38 ? 1 : dx < -0.38 ? -1 : 0, sy = dy > 0.38 ? 1 : dy < -0.38 ? -1 : 0;
        for (int32_t k = 1; k <= 2; k++) {
            const int32_t x = bx + sx * k, y = by + sy * k;
            if (x >= 0 && x < W && y >= 0 && y < o->nl)
                set(o, x, y, 9);
            else
                break;
        }
        return;
    }
    for (int32_t y = 0; y < o->nl; y++)         /* long: over the shirt and the shadow beside it */
        for (int32_t x = 0; x < W; x++) {
            const uint8_t c = AT(x, y);
            if (c != 10 && c != 11 && c != 8 && c != 0)
                continue;
            if ((x - hx) * dx + (y - hy) * dy < 1.0)
                continue;
            if ((x > 0 && is_hair(AT(x - 1, y))) || (x < W - 1 && is_hair(AT(x + 1, y))) || (y > 0 && is_hair(AT(x, y - 1))) ||
                (y < o->nl - 1 && is_hair(AT(x, y + 1))))
                set(o, x, y, 9);
        }
#undef AT
}

int32_t PlayerHair_Shape(uint8_t *px, int32_t nl, int32_t f, int32_t style, int32_t *shift)
{
    int32_t top = 99, lo = 99, hi = -1;
    *shift = 0;
    if (f < 0 || f >= HAIR_FRAMES || (style != HAIR_TAIL && style != HAIR_LONG && style != HAIR_BIG))
        return 0;
    for (int32_t y = 0; y < nl; y++)
        for (int32_t x = 0; x < W; x++)
            if (is_hair(px[y * W + x])) {
                if (y < top) top = y;
                if (x < lo) lo = x;
                if (x > hi) hi = x;
            }
    if (hi < 0)
        return 0;
    Frame o = { px, nl, 0 };
    char v = kView[f];
    const int32_t run = v >= 'A' && v <= 'Z', two = f % 3 == 2;     /* (the second running frame) */
    if (run)
        v = (char)(v + 32);
    if (v == 'x') {
        falling(&o, style);
        return o.bad;
    }
    if (f >= 30 && f <= 53 && f % 3 != 2)       /* (the ball over his head hides the top row) */
        top--;
    /* room on the side the hair goes to: the frame moved right in its sixteen columns */
    const int32_t need = style == HAIR_BIG ? 1 : style != HAIR_TAIL ? 0 : v == 'r' ? (run ? 2 : 1) : v == 'e' ? 1 : 0;
    if (lo < need) {
        const int32_t by = need - lo;
        for (int32_t y = 0; y < nl; y++) {
            for (int32_t x = W - by; x < W; x++)
                o.bad += px[y * W + x] != 0;
            memmove(px + y * W + by, px + y * W, (size_t)(W - by));
            memset(px + y * W, 0, (size_t)by);
        }
        *shift = by;
        lo += by;
        hi += by;
    }
    if (style == HAIR_BIG) {                    /* an afro: seven wide, five high, down past his ears */
        const int32_t face = v == 'r' || v == 'e' ? 1 : v == 'l' || v == 'd' ? -1 : 0, away = v == 'b' || v == 'u' || v == 'v';
        for (int32_t y = 0; y < 5; y++)
            for (int32_t x = lo - 1; x <= hi + 1; x++) {
                const int32_t out = x < lo || x > hi, front = (face > 0 && x > hi) || (face < 0 && x < lo);
                const uint8_t c = x >= 0 && x < W && top + y >= 0 && top + y < nl ? px[(top + y) * W + x] : 3;
                if ((out && (y == 0 || (away && y == 4) || (front && y > 0))) || (y == 4 && !out && !away && x != lo && x != hi))
                    continue;
                if (c == 0 || c == 8 || is_hair(c) || ((c == 10 || c == 11) && (y == 4 || away)) || (away && c >= 4 && c <= 6))
                    set(&o, x, top + y, y == 0 || (y < 3 && x <= lo) ? 13 : x > hi || y == 4 ? 12 : !away && (c == 13 || c == 12) ? c : 9);
            }
        return o.bad;
    }
    const int32_t mid = (lo + hi) / 2;
    if (style == HAIR_TAIL)
        switch (v) {
        case 'b':
            set(&o, mid, top + 3, HAIR_RAW_SHINE);
            set(&o, mid, top + 4, HAIR_RAW_SHINE);
            set(&o, mid + (run ? (two ? 1 : -1) : 0), top + 5, 9);
            break;
        case 'r': case 'l': {
            const int32_t s = v == 'r' ? -1 : 1, e = v == 'r' ? lo : hi;
            if (!run) { set(&o, e + s, top + 2, 9); set(&o, e + s, top + 3, 9); set(&o, e + s, top + 4, 9); }
            else if (two) { set(&o, e + s, top + 1, 9); set(&o, e + 2 * s, top + 2, 9); set(&o, e + 2 * s, top + 3, 9); }
            else { set(&o, e + s, top + 2, 9); set(&o, e + 2 * s, top + 3, 9); set(&o, e + 2 * s, top + 4, 9); }
            break;
        }
        case 'd': case 'e': {
            const int32_t s = v == 'e' ? -1 : 1, e = v == 'e' ? lo : hi;
            const int32_t x = e + s;
            set(&o, x, top + 2, 9);
            set(&o, x, top + 3, 9);
            if (run && !two)
                set(&o, x, top + 4, 9);
            break;
        }
        case 'u': case 'v': {
            const int32_t x = v == 'u' ? hi - 1 : lo + 1;
            set(&o, x, top + 3, HAIR_RAW_SHINE);
            set(&o, x, top + 4, HAIR_RAW_SHINE);
            set(&o, x + (run ? (v == 'u' ? 1 : -1) : 0), top + 5, 9);
            break;
        }
        default: break;                         /* (the face: it hangs behind him) */
        }
    else
        switch (v) {
        case 'b':
            for (int32_t x = lo; x <= hi; x++) set(&o, x, top + 3, 9);
            for (int32_t x = lo + (run && two); x <= hi - (run && !two); x++)
                set(&o, x, top + 4, x == lo || x == hi ? 12 : 9);
            for (int32_t x = lo + 1; x <= hi - 1; x++) set(&o, x, top + 5, 12);
            break;
        case 'f':
            for (int32_t y = 2; y <= 4; y++) { set(&o, lo, top + y, y == 4 ? 12 : 9); set(&o, hi, top + y, y == 4 ? 12 : 9); }
            break;
        case 'r': case 'l': {
            const int32_t s = v == 'r' ? 1 : -1, e = v == 'r' ? lo : hi;
            set(&o, e, top + 3, 9); set(&o, e + s, top + 3, 9);
            set(&o, e, top + 4, 9); set(&o, e + s, top + 4, 12);
            if (!run || !two) set(&o, e, top + 5, 12);
            break;
        }
        case 'd': case 'e': {
            const int32_t s = v == 'e' ? 1 : -1, e = v == 'e' ? lo : hi, w = v == 'e' ? hi : lo;
            for (int32_t y = 2; y <= 4; y++) set(&o, e, top + y, 9);
            set(&o, e + s, top + 4, 12);
            if (!run || !two) set(&o, e, top + 5, 12);
            set(&o, w, top + 2, 9);
            break;
        }
        case 'u': case 'v': {
            const int32_t a = v == 'u' ? lo + 1 : lo, b = v == 'u' ? hi : hi - 1;
            for (int32_t x = a; x <= b; x++) { set(&o, x, top + 3, 9); set(&o, x, top + 4, 9); }
            for (int32_t x = v == 'u' ? a + 1 : a; x <= (v == 'u' ? b : b - 1); x++) set(&o, x, top + 5, 12);
            break;
        }
        default: break;
        }
    return o.bad;
}
#endif
