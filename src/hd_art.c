/*
 * hd_art.c -- the menus' small pictures in HD (hd_art.h): the shirts, shorts and socks of the kits' screens, the designs to choose
 * from, the players in them, the tactics' pitch, the arrows and ticks. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later.
 *
 * Each is kept with the pixels it left in the frame, so what has gone or been covered since is not drawn. Their pictures are
 * made once at the size shown, on one sheet, and made again only when a kit, a man or the window's size changes.
 */
#ifdef SWOS_SDL_BUILD
#include "hd_art.h"

#include "display.h"
#include "gfx.h"
#include "hd_menus.h"
#include "hd_sprites.h"
#include "hd_tv.h"
#include "kit_parts.h"
#include "kit_patterns.h"
#include "kit_variants.h"
#include "look_preview.h"
#include "player_hair.h"
#include "player_looks.h"
#include "team_colors.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint16_t _menuPalette[256];
extern volatile uintptr_t _frontbufferBasePtr;

enum { ARTS = 160, SHEET_W = 2048, SHEET_H = 1024, CELLS = 192 };
typedef struct {
    HdArt    a;
    int32_t  size, stands;
    int16_t *was;               /* its pixels as it left them; -1 not its own */
} Art;
static Art      s_art[ARTS];
static int32_t  s_arts;
static uint8_t *s_before;
static struct { int32_t x, y, w, h, size; } s_took;

static int32_t frame_at(int32_t x, int32_t y)
{
    const uint8_t *fb = (const uint8_t *)_frontbufferBasePtr;
    return x < 0 || y < 0 || x >= FRONTBUFFER_ROW_STRIDE_BYTES || y >= SCREEN_HEIGHT ? -1 : fb[(size_t)y * FRONTBUFFER_ROW_STRIDE_BYTES + (size_t)x];
}

void HdArt_Begin(void) { s_arts = 0; }
static void drop(int32_t i)
{
    const Art gone = s_art[i];
    memmove(&s_art[i], &s_art[i + 1], (size_t)(--s_arts - i) * sizeof *s_art);
    s_art[s_arts] = gone;       /* (its room kept for another) */
}
void HdArt_Clear(int32_t x, int32_t y, int32_t w, int32_t h)
{
    x += _menu_draw_x_offset;
    for (int32_t i = s_arts - 1; i >= 0; i--) {
        const HdArt *a = &s_art[i].a;
        if (a->x + a->w / 2 >= x && a->x + a->w / 2 < x + w && a->y + a->h / 2 >= y && a->y + a->h / 2 < y + h)
            drop(i);
    }
}

void HdArt_Before(int32_t x, int32_t y, int32_t w, int32_t h)
{
    s_took.w = 0;
    if (!HdMenus_On() || w <= 0 || h <= 0)
        return;
    if (s_took.size < w * h) {
        free(s_before);
        s_before = malloc((size_t)(w * h));
        s_took.size = s_before ? w * h : 0;
        if (!s_before)
            return;
    }
    x += _menu_draw_x_offset;
    for (int32_t j = 0; j < h; j++)
        for (int32_t i = 0; i < w; i++)
            s_before[j * w + i] = (uint8_t)frame_at(x + i, y + j);
    s_took.x = x, s_took.y = y, s_took.w = w, s_took.h = h;
}

void HdArt_Drawn(const HdArt *a)
{
    const int32_t x = a->x + _menu_draw_x_offset, took = s_took.w == a->w && s_took.h == a->h && s_took.x == x && s_took.y == a->y;
    s_took.w = 0;
    if (!HdMenus_On() || a->w <= 0 || a->h <= 0 || !_frontbufferBasePtr)
        return;
    for (int32_t i = s_arts - 1; i >= 0; i--)
        if (s_art[i].a.x == x && s_art[i].a.y == a->y && s_art[i].a.w == a->w && s_art[i].a.h == a->h && (s_art[i].a.what == HDART_NUMBER) == (a->what == HDART_NUMBER)) {
            drop(i);
            break;
        }
    if (s_arts == ARTS)
        return;
    Art *o = &s_art[s_arts];
    if (o->size < a->w * a->h) {
        free(o->was);
        o->was = malloc((size_t)(a->w * a->h) * sizeof *o->was);
        o->size = o->was ? a->w * a->h : 0;
        if (!o->was)
            return;
    }
    o->a = *a;
    o->a.x = x;
    for (int32_t j = 0; j < a->h; j++)
        for (int32_t i = 0; i < a->w; i++) {
            const int32_t v = frame_at(x + i, a->y + j), k = j * a->w + i;
            o->was[k] = (int16_t)((took && s_before[k] == v) || (a->what == HDART_PANEL && v != a->value) ? -1 : v);
        }
    s_arts++;
}

void HdArt_Sprite(int32_t index, int32_t x, int32_t y, int32_t w, int32_t h)
{
    if (index >= 113 && index <= 122) {         /* (a rating: half a star to five) */
        HdArt_Drawn(&(HdArt){ .what = HDART_STARS, .x = x, .y = y, .w = w, .h = h, .value = index - 112 });
        return;
    }
    static const struct { int16_t index, what; } kKnown[] = { { 183, HDART_UP }, { 184, HDART_DOWN }, { 206, HDART_TICK }, { 207, HDART_CROSS }, { 208, HDART_TICK }, { 209, HDART_CROSS } };
    for (uint32_t i = 0; i < sizeof kKnown / sizeof kKnown[0]; i++)
        if (kKnown[i].index == index)
            HdArt_Drawn(&(HdArt){ .what = kKnown[i].what, .x = x, .y = y, .w = w, .h = h });
}

void HdArt_Look(const uint8_t *frame, int32_t w, int32_t h, uint8_t *mark)
{
    for (int32_t i = 0; i < s_arts; i++) {
        Art *o = &s_art[i];
        const HdArt *a = &o->a;
        const int32_t under = a->what == HDART_PANEL || a->what == HDART_PITCH;
        int32_t all = 0, there = 0;
        for (int32_t pass = 0; pass < 2; pass++) {
            for (int32_t j = 0; j < a->h; j++)
                for (int32_t k = 0; k < a->w; k++) {
                    const int32_t v = o->was[j * a->w + k], x = a->x + k, y = a->y + j;
                    if (v < 0 || x < 0 || y < 0 || x >= w || y >= h)
                        continue;
                    all += !pass;
                    if (frame[(size_t)y * FRONTBUFFER_ROW_STRIDE_BYTES + (size_t)x] != v)
                        continue;
                    if (!pass)
                        there++;
                    else
                        mark[(size_t)y * (size_t)w + (size_t)x] = under ? 1 : mark[(size_t)y * (size_t)w + (size_t)x] == 1 ? 3 : 2;
                }
            o->stands = all > 0 && there * 100 >= all * (under ? 40 : a->what == HDART_MAN || a->what == HDART_NUMBER || a->what == HDART_BALL ? 45 : 90);
            if (!o->stands)
                break;
        }
    }
}

/* ---- the pictures ---- */

typedef struct { float r, g, b; } Ink;
static Ink colour_of(uint8_t kitColour)
{
    const uint16_t v = _menuPalette[TeamColors_MenuEntry(kitColour)];
    uint8_t c[3] = { (uint8_t)((v >> 8 & 15) * 17), (uint8_t)((v >> 4 & 15) * 17), (uint8_t)((v & 15) * 17) };
    HdSprites_Cloth(c);
    if (c[0] + c[1] + c[2] < 130)               /* (the menus' black is a purple one) */
        c[0] = c[1] = c[2] = (uint8_t)((c[0] + c[1] + c[2]) / 3);
    return (Ink){ c[0], c[1], c[2] };
}

static int32_t inside(const float (*p)[2], int32_t n, float x, float y)
{
    int32_t in = 0;
    for (int32_t i = 0, j = n - 1; i < n; j = i++)
        if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0])
            in = !in;
    return in;
}
/* How far from a shape's edge. */
static float edge_of(const float (*p)[2], int32_t n, float x, float y)
{
    float near = 100;
    for (int32_t i = 0, j = n - 1; i < n; j = i++) {
        const float dx = p[i][0] - p[j][0], dy = p[i][1] - p[j][1], t = fmaxf(0, fminf(1, ((x - p[j][0]) * dx + (y - p[j][1]) * dy) / (dx * dx + dy * dy)));
        near = fminf(near, hypotf(x - p[j][0] - t * dx, y - p[j][1] - t * dy));
    }
    return near;
}
#define COUNT(a) ((int32_t)(sizeof(a) / sizeof(a)[0]))

/* A shirt round x 0, 13 across and 10.3 down. Its torso is 7 of them. */
static const float kShirt[][2] = { { -2, 0 }, { -1.1f, 0.5f }, { 1.1f, 0.5f }, { 2, 0 }, { 3.4f, 0.5f }, { 4.4f, 1.3f }, { 6.5f, 4.5f }, { 4.5f, 5.9f }, { 3.5f, 4.7f }, { 3.6f, 10.1f },
                                   { 1.8f, 10.3f }, { -1.8f, 10.3f }, { -3.6f, 10.1f }, { -3.5f, 4.7f }, { -4.5f, 5.9f }, { -6.5f, 4.5f }, { -4.4f, 1.3f }, { -3.4f, 0.5f } };
static const float kNeck[][2] = { { -1.7f, -0.2f }, { 1.7f, -0.2f }, { 1.1f, 0.9f }, { 0, 1.7f }, { -1.1f, 0.9f } };
static const float kShorts[][2] = { { -3.7f, 0 }, { 3.7f, 0 }, { 4.9f, 5.7f }, { 0.9f, 6 }, { 0, 2.8f }, { -0.9f, 6 }, { -4.9f, 5.7f } };
static const float kSock[][2] = { { 1.6f, 0 }, { 4.3f, 0 }, { 4.2f, 3.2f }, { 4.5f, 4 }, { 6.7f, 5 }, { 6.6f, 6 }, { 2.6f, 6 }, { 1.9f, 4.6f } };

/* What is at x, y of a part: 0 nothing. `rim`: how wide its darker edge is. */
static int32_t cloth(int32_t what, const KitLook *kit, const Ink *c, float x, float y, float rim, Ink *out)
{
    const int32_t base = KitPattern_Base(kit->type), ext = KitPattern_Ext(kit->type);
    float lit, near;
    Ink k;
    const int32_t shorts = what == HDART_SHORTS || what == HDART_SHORTS_ICON;
    if (what == HDART_SHIRT || what == HDART_DESIGN) {
        if (!inside(kShirt, COUNT(kShirt), x, y))
            return 0;
        near = edge_of(kShirt, COUNT(kShirt), x, y);
        lit = 1.06f - 0.012f * (x + 6.5f);
        const float collar = edge_of(kNeck, COUNT(kNeck), x, y);
        if (inside(kNeck, COUNT(kNeck), x, y)) {
            *out = what == HDART_DESIGN ? (Ink){ 70, 73, 82 } : (Ink){ c[0].r * 0.38f, c[0].g * 0.38f, c[0].b * 0.38f };
            return 1;
        }
        const int32_t arm = fabsf(x) > 3.5f - (y < 1.2f ? (1.2f - y) * 0.6f : 0) && y < 6;
        const int32_t sleeve = !arm ? 0 : fabsf(x) - 3.5f > (5.2f - y) * 1.1f + 1.35f || (fabsf(x) * 0.57f + y * 0.82f > 6.55f) ? KIT_CUFF : KIT_SLEEVE;
        const int32_t two = !ext && base == 2 ? !arm && ((int32_t)floorf(x + 3.5f) & 1) : !ext && base == 3 ? (int32_t)(y / 1.47f) & 1
                          : KitDesign_Second(kit->type, (int32_t)fmaxf(0, fminf(19, (x + 3.5f) / 7 * 20)), (int32_t)(y / 10.3f * 28), 20, 28, sleeve);
        const int32_t ribbed = ext == KIT_TRIM;             /* (its collar an even band round the neck) */
        k = c[ribbed ? sleeve == KIT_CUFF || collar < 0.62f : two != 0];
        if (collar < (ribbed ? 0.14f : 0.42f) || (ribbed && collar > 0.62f && collar < 0.74f))
            lit *= 0.80f;
        if (fabsf(fabsf(x) - 3.5f) < 0.09f && y > 0.8f && y < 4.7f)     /* the seam of the sleeve */
            lit *= 0.80f;
        if (!arm && y > 4.4f && y < 9.6f)                               /* folds, soft, down from under the arms */
            lit *= 1 - 0.10f * expf(-powf((fabsf(x) - 2.9f + (y - 4.4f) * 0.16f) / 0.42f, 2));
        if (y > 9.75f)
            lit *= 0.86f;
    } else if (shorts) {
        if (!inside(kShorts, COUNT(kShorts), x, y))
            return 0;
        near = edge_of(kShorts, COUNT(kShorts), x, y);
        const int32_t two = kit->parts.shorts == SHORTS_TRIM ? y > 4.75f : kit->parts.shorts == SHORTS_BARS && 3.7f + 1.2f * y / 5.7f - fabsf(x) < 0.9f;
        k = c[two ? 4 : 2];
        lit = 1.05f - 0.016f * (x + 4.9f);
        if (y < 0.75f)
            lit *= 0.84f;
        if (fabsf(x) < 0.09f && y < 2.8f)
            lit *= 0.80f;
        lit *= 1 - 0.10f * expf(-powf((fabsf(x) - 1.5f - (y - 0.7f) * 0.3f) / 0.45f, 2));
        if (fabsf(x) > 0.5f && y > 5.35f)
            lit *= 0.88f;
    } else {
        const float u = fabsf(x);
        if (!inside(kSock, COUNT(kSock), u, y))
            return 0;
        near = edge_of(kSock, COUNT(kSock), u, y);
        const int32_t two = kit->parts.socks == SOCKS_TOPS ? y < 1.35f : kit->parts.socks == SOCKS_HOOPS && y < 4.2f && !((int32_t)(y / 0.7f) & 1);
        k = c[two ? 5 : 3];
        lit = x < 0 ? 1.04f - 0.03f * (x + 5) : 1.04f - 0.05f * (x - 1.6f);
        if (y < 1.1f)
            lit *= y > 0.95f ? 0.72f : 1.08f;
        if (u > 4 && y > 3.9f && y < 5.2f)
            lit *= 0.96f;
    }
    if (near < rim)
        lit *= 0.70f;
    const float up = k.r + k.g + k.b < 120 ? 26 : 0;                    /* (black: to be seen on the dark) */
    *out = (Ink){ fminf(255, (k.r + up) * lit), fminf(255, (k.g + up) * lit), fminf(255, (k.b + up * 1.15f) * lit) };
    return 1;
}

static uint8_t (*s_sheet)[SHEET_W][4];
typedef struct { int32_t what, view, look, skin, w, h; KitLook kit; } Key;
static struct { Key key; int16_t x, y; } s_cell[CELLS];
static int32_t s_cells, s_x, s_y, s_row, s_fresh;

/* Which cell has it, made if none does; -1 no room. `scale`: the window's pixels to one of the game's. */
static int32_t cell_of(const HdArt *a, float scale)
{
    static const float kBig[HDART_BALL + 1][2] = { { 40, 32 }, { 31, 19 }, { 38, 18 }, { 17, 14 }, { 17, 14 }, { 17, 14 }, { 16, 13 }, { HAIR_FRAME_W * 5 + 30, 27 * 5 }, { 38, 9 }, { 7, 7 } };
    Key key;
    memset(&key, 0, sizeof key);
    key.what = a->what;
    key.w = (int32_t)ceilf(kBig[a->what][0] * scale);
    key.h = (int32_t)ceilf(kBig[a->what][1] * scale);
    if (a->what == HDART_STARS)
        key.view = a->value;
    else if (a->what != HDART_BALL)
        key.kit = a->kit;
    if (a->what == HDART_MAN || a->what == HDART_FIGURE)
        key.view = a->view, key.look = a->look, key.skin = a->skin;
    for (int32_t i = 0; i < s_cells; i++)
        if (memcmp(&s_cell[i].key, &key, sizeof key) == 0)
            return i;
    if (s_x + key.w + 2 > SHEET_W)
        s_x = 2, s_y += s_row + 2, s_row = 0;
    if (s_cells == CELLS || s_y + key.h + 2 > SHEET_H || key.w + 4 > SHEET_W)
        return -1;
    const int32_t x0 = s_x, y0 = s_y;
    enum { N = 4 };
    if (a->what == HDART_MAN || a->what == HDART_FIGURE) {      /* (his picture in HD, brought to this size) */
        extern int32_t LookPreview_HdView(const KitLook *kit, int32_t look, int32_t skin, int32_t view, HdPicture *out);
        HdPicture p = { 0 };
        const int32_t there = LookPreview_HdView(&a->kit, a->look, a->skin, a->view, &p) && p.rgba, W = p.w * HD_FINER + 2, H = p.h * HD_FINER + 2;
        /* a figure: five of the game's pixels to each of his; a man: 12 of them tall */
        int32_t top = H, foot = 0, left = W, right = 0;
        for (int32_t k = 0; there && k < W * H; k++)
            if (p.rgba[k * 4 + 3] == 255) {
                top = k / W < top ? k / W : top;
                foot = k / W;
                left = k % W < left ? k % W : left;
                right = k % W > right ? k % W : right;
            }
        const float step = a->what == HDART_FIGURE ? HD_FINER / (5 * scale) : (float)(foot + 1 - top) / (12 * scale);
        const float mid = a->what == HDART_FIGURE ? (float)W / 2 : (float)(left + right + 1) / 2, last = a->what == HDART_FIGURE ? (float)H - 1 : (float)foot + 1;
        for (int32_t j = 0; there && j < key.h; j++)
            for (int32_t i = 0; i < key.w; i++) {
                float sum[4] = { 0 };
                for (int32_t n = 0; n < N * N; n++) {
                    const int32_t u = (int32_t)floorf(mid + ((float)i + ((float)(n % N) + 0.5f) / N - (float)key.w / 2) * step);
                    const int32_t v = (int32_t)floorf(last + ((float)j + ((float)(n / N) + 0.5f) / N - (float)key.h) * step);
                    const uint8_t *q = u < 0 || v < 0 || u >= W || v >= H ? NULL : p.rgba + (v * W + u) * 4;
                    if (!q || q[3] != 255)
                        continue;
                    for (int32_t c = 0; c < 3; c++)
                        sum[c] += q[c];
                    sum[3]++;
                }
                uint8_t *o = s_sheet[y0 + j][x0 + i];
                for (int32_t c = 0; c < 3; c++)
                    o[c] = (uint8_t)(sum[3] > 0 ? sum[c] / sum[3] : 0);
                o[3] = (uint8_t)(sum[3] * 255 / (N * N));
            }
        HdSprites_Free(&p);
    } else {
        const int32_t icon = a->what == HDART_DESIGN || a->what == HDART_SHORTS_ICON || a->what == HDART_SOCKS_ICON;
        const Ink grey = { 158, 163, 176 }, white = { 252, 252, 252 };
        const Ink c[6] = { icon ? grey : colour_of(a->kit.stripes), icon ? white : colour_of(a->kit.basic), icon ? grey : colour_of(a->kit.shorts),
                           icon ? grey : colour_of(a->kit.socks), icon ? white : colour_of(a->kit.parts.shorts2), icon ? white : colour_of(a->kit.parts.socks2) };
        /* one of a part's own units, in the window's pixels */
        const float unit = scale * (a->what == HDART_DESIGN ? 1.12f : a->what == HDART_SOCKS_ICON ? 1.0f : icon ? 1.35f : a->what == HDART_BALL || a->what == HDART_STARS ? 1 : 2.85f), tall = a->what == HDART_SHIRT || a->what == HDART_DESIGN ? 10.3f : 6;
        for (int32_t j = 0; j < key.h; j++)
            for (int32_t i = 0; i < key.w; i++) {
                float sum[4] = { 0 };
                for (int32_t n = 0; n < N * N; n++) {
                    const float x = ((float)i + ((float)(n % N) + 0.5f) / N - (float)key.w / 2) / unit, y = ((float)j + ((float)(n / N) + 0.5f) / N - (float)key.h / 2) / unit;
                    Ink k;
                    if (a->what == HDART_BALL) {
                        const float d = hypotf(x, y);
                        if (d > 2.7f)
                            continue;
                        const float l = d > 2.2f ? 30 : 250 - 46 * fmaxf(0, x + y) / 2;
                        k = hypotf(x + 0.1f, y) < 0.75f ? (Ink){ 40, 40, 46 } : (Ink){ l, l, l };
                    } else if (a->what == HDART_STARS) {
                        static const uint8_t kOf[5] = { 12, 10, 6, 15, 2 };     /* (the menus' own colours) */
                        int32_t at = -1, body = 0;
                        for (int32_t q = 0; q * 2 < a->value && !body; q++) {   /* (the first of two over the other) */
                            const float r = q < a->value / 2 ? 3.9f : 2.6f, sx = x + 16 - (float)q * 6 - 3.5f, sy = y - 0.1f, d = hypotf(sx, sy);
                            /* its edge, straight from a point (r) to a notch (0.45 r) */
                            const float w = 0.62831853f - fabsf(fmodf(atan2f(sx, -sy) + 6.2831853f + 0.62831853f, 1.2566371f) - 0.62831853f);
                            const float n1 = 0.45f * r, f = 0.62831853f - w, reach = r * n1 * sinf(0.62831853f) / (r * sinf(f) + n1 * sinf(0.62831853f - f));
                            body = d <= reach;
                            at = body || (at < 0 && d <= reach + 0.5f) ? q : at;
                        }
                        if (at < 0)
                            continue;
                        const uint16_t v = _menuPalette[kOf[at]];
                        const float l = 1.02f - 0.03f * y;
                        k = !body ? (Ink){ 14, 14, 18 } : (Ink){ fminf(255, (float)((v >> 8 & 15) * 17) * l), fminf(255, (float)((v >> 4 & 15) * 17) * l), fminf(255, (float)((v & 15) * 17) * l) };
                    } else if (!cloth(a->what, &a->kit, c, x, y + tall / 2, fmaxf(0.14f, 0.7f / unit), &k))
                        continue;
                    sum[0] += k.r, sum[1] += k.g, sum[2] += k.b, sum[3]++;
                }
                uint8_t *o = s_sheet[y0 + j][x0 + i];
                for (int32_t q = 0; q < 3; q++)
                    o[q] = (uint8_t)(sum[3] > 0 ? sum[q] / sum[3] : 0);
                o[3] = (uint8_t)(sum[3] * 255 / (N * N));
            }
    }
    s_cell[s_cells].key = key;
    s_cell[s_cells].x = (int16_t)x0;
    s_cell[s_cells].y = (int16_t)y0;
    s_x += key.w + 2;
    s_row = key.h > s_row ? key.h : s_row;
    s_fresh = 1;
    return s_cells++;
}
static void sheet_empty(void)
{
    memset(s_sheet, 0, sizeof(uint8_t[SHEET_H][SHEET_W][4]));
    s_cells = s_row = 0;
    s_x = s_y = 2;
    s_fresh = 1;
}

/* The tactics' pitch, 130 x 200: its lines where the game's are. */
static void pitch(HdTvList *l, float x, float y, float w, float h)
{
    static const HdTvRgb kGrass[2] = { { 64, 126, 42 }, { 52, 110, 35 } }, kPaint = { 158, 190, 142 };
    const float mid = x + w / 2, thick = 0.8f;
    for (int32_t i = 0; i < 12; i++)
        HdTv_Block(l, x, y + h * (float)i / 12, x + w, y + h * (float)(i + 1) / 12, 0, kGrass[i & 1], kGrass[i & 1], 255, HDTV_FLAT);
#define PAINT(a, b, c, d) HdTv_Line(l, (a), (b), (c), (d), thick, kPaint)
    PAINT(x + 0.1f, y + 0.5f, x + w - 0.1f, y + 0.5f);
    PAINT(x + 0.1f, y + h - 0.5f, x + w - 0.1f, y + h - 0.5f);
    PAINT(x + 0.5f, y, x + 0.5f, y + h);
    PAINT(x + w - 0.5f, y, x + w - 0.5f, y + h);
    PAINT(x, y + h / 2, x + w, y + h / 2);
    for (int32_t t = 0; t < 2; t++) {
#define END(v) (t ? y + h - (v) : y + (v))
        for (int32_t k = 0; k < 2; k++) {
            const float half = k ? 17.5f : 36.5f, deep = k ? 7.5f : 22.5f;
            PAINT(mid - half, END(0.5f), mid - half, END(deep + 0.4f));
            PAINT(mid + half, END(0.5f), mid + half, END(deep + 0.4f));
            PAINT(mid - half, END(deep), mid + half, END(deep));
        }
        PAINT(mid - 0.5f, END(15), mid + 0.5f, END(15));
        for (int32_t i = 0; i < 12; i++) {
            const float a = 3.14159265f * (float)i / 12, b = 3.14159265f * (float)(i + 1) / 12;
            PAINT(mid - 12 * cosf(a), END(22.5f + 6 * sinf(a)), mid - 12 * cosf(b), END(22.5f + 6 * sinf(b)));
        }
        for (int32_t s = 0; s < 2; s++)
            for (int32_t i = 0; i < 4; i++) {
                const float a = 1.5707963f * (float)i / 4, b = 1.5707963f * (float)(i + 1) / 4, cx = s ? x + w : x, d = s ? -1 : 1;
                PAINT(cx + d * 4 * cosf(a), END(4 * sinf(a)), cx + d * 4 * cosf(b), END(4 * sinf(b)));
            }
    }
    for (int32_t i = 0; i < 40; i++) {
        const float a = 6.2831853f * (float)i / 40, b = 6.2831853f * (float)(i + 1) / 40;
        PAINT(mid + 15.5f * cosf(a), y + h / 2 + 14.5f * sinf(a), mid + 15.5f * cosf(b), y + h / 2 + 14.5f * sinf(b));
    }
}

void HdArt_Show(float light, int32_t which)
{
    static HdTvList under, over;
    static GfxTexture *tex;
    static float made;
    static const HdTvRgb kRed = { 226, 40, 40 }, kGreen = { 60, 200, 80 }, kInk = { 12, 12, 16 }, kWhite = { 250, 250, 250 };
    int w, h, up = 0;
    float px, py, pw, ph;
    under.n = over.n = 0;
    for (int32_t i = 0; i < s_arts; i++) {
        const HdArt *a = &s_art[i].a;
        const float x = (float)a->x, y = (float)a->y, mx = x + (float)a->w / 2, my = y + (float)a->h / 2;
        if (!s_art[i].stands || !((a->what == HDART_PANEL || a->what == HDART_PITCH ? 1 : 2) & which))
            continue;
        up = 1;
        if (a->what == HDART_PITCH)
            pitch(&under, x, y, (float)a->w, (float)a->h);
        else if (a->what == HDART_PANEL) {
            static const HdTvRgb kTop = { 52, 55, 66 }, kFoot = { 26, 27, 34 }, kLine = { 150, 154, 168 };
            HdTv_Block(&under, x, y, x + (float)a->w, y + (float)a->h, 0, kLine, kLine, 255, HDTV_FLAT);
            HdTv_Block(&under, x + 0.7f, y + 0.7f, x + (float)a->w - 0.7f, y + (float)a->h - 0.7f, 0, kTop, kFoot, 255, HDTV_DOWN);
        } else if (a->what == HDART_NUMBER) {
            char t[8];
            snprintf(t, sizeof t, "%d", (int)a->value);
            for (int32_t d = 0; d < 4; d++)
                HdTv_Text(&over, mx + (d & 1 ? 0.45f : -0.45f), my + (d & 2 ? 0.45f : -0.45f), 8.6f, t, kInk, 0);
            HdTv_Text(&over, mx, my, 8.6f, t, kWhite, 0);
        } else if (a->what == HDART_LEFT || a->what == HDART_RIGHT) {
            const float s = a->what == HDART_LEFT ? -1 : 1;
            for (int32_t p = 0; p < 2; p++)
                for (int32_t k = 0; k < 10; k++) {
                    const float o = p ? 0 : 0.6f, at = mx + s * (2.4f - 0.48f * (float)k);
                    HdTv_Line(&over, at, my - 0.33f * (float)k - o, at, my + 0.33f * (float)k + o, 0.6f + 2 * o, p ? (HdTvRgb){ 226, 178, 62 } : kInk);
                }
        } else if (a->what == HDART_UP || a->what == HDART_DOWN) {      /* (a head and a stem, edged) */
            const float s = a->what == HDART_UP ? 1 : -1;
            for (int32_t p = 0; p < 2; p++) {
                const HdTvRgb c = p ? kRed : kInk;
                const float o = p ? 0 : 0.7f;
                HdTv_Line(&over, mx, my - s * 1, mx, my + s * (4.6f + o), 2 + 2 * o, c);
                for (int32_t k = 0; k < 10; k++)                        /* (its head, in strips) */
                    HdTv_Line(&over, mx - (0.38f * (float)k + o), my - s * (4.8f - 0.48f * (float)k), mx + 0.38f * (float)k + o, my - s * (4.8f - 0.48f * (float)k), 0.6f + 2 * o, c);
            }
        } else if (a->what == HDART_TICK || a->what == HDART_CROSS) {
            const float r = fminf((float)a->w, (float)a->h) * 0.36f;
            for (int32_t p = 0; p < 2; p++) {
                const float t = p ? 1.8f : 3.2f;
                const HdTvRgb c = !p ? kInk : a->what == HDART_TICK ? kGreen : kRed;
                if (a->what == HDART_TICK) {
                    HdTv_Line(&over, mx - r, my, mx - r * 0.2f, my + r * 0.8f, t, c);
                    HdTv_Line(&over, mx - r * 0.35f, my + r * 0.8f, mx + r, my - r * 0.9f, t, c);
                } else {
                    HdTv_Line(&over, mx - r, my - r, mx + r, my + r, t, c);
                    HdTv_Line(&over, mx - r, my + r, mx + r, my - r, t, c);
                }
            }
        }
    }
    if (!up)
        return;
    HdTv_ShowFaded(&under, light);

    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SpaceSize(&w, &h);
    Gfx_PictureRect(&px, &py, &pw, &ph);
    const float scale = h > 0 ? ph / (float)h : 0;
    if ((which & 2) && scale > 0.5f && (s_sheet || (s_sheet = calloc(SHEET_H, sizeof *s_sheet)))) {
        static GfxVertex v[ARTS * 6];
        const float at = fminf(scale, 7);       /* (a very large window: theirs a little smaller than shown) */
        int32_t nv = 0;
        if (fabsf(made - at) > 0.001f || !s_x) {  /* (never !=: the 32-bit sums keep more places than they store) */
            sheet_empty();
            made = at;
        }
        for (int32_t again = 0; again < 2; again++) {
            int32_t full = 0;
            nv = 0;
            for (int32_t i = 0; i < s_arts; i++) {
                const HdArt *a = &s_art[i].a;
                if (!s_art[i].stands || a->what > HDART_BALL)
                    continue;
                const int32_t c = cell_of(a, at);
                if (c < 0) {
                    full = 1;
                    continue;
                }
                const float up_ = scale / at, W = (float)s_cell[c].key.w, H = (float)s_cell[c].key.h, foot = (float)a->y + (float)a->h;
                const float left = floorf(((float)a->x + (float)a->w / 2) * scale + 0.5f) - floorf(W * up_ / 2);
                const float top = a->what == HDART_MAN || a->what == HDART_FIGURE ? floorf(foot * scale + 0.5f) - H * up_ : floorf(((float)a->y + (float)a->h / 2) * scale + 0.5f) - floorf(H * up_ / 2);
                static const uint8_t kOf[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
                const uint8_t l = (uint8_t)(255 * light);
                for (int32_t k = 0; k < 6; k++) {
                    GfxVertex *o = &v[nv++];
                    o->position.x = (left + (float)kOf[k][0] * W * up_) / scale;
                    o->position.y = (top + (float)kOf[k][1] * H * up_) / scale;
                    o->color = (SDL_Color){ l, l, l, 255 };
                    o->tex_coord.x = ((float)s_cell[c].x + (float)kOf[k][0] * W) / SHEET_W;
                    o->tex_coord.y = ((float)s_cell[c].y + (float)kOf[k][1] * H) / SHEET_H;
                }
            }
            if (!full)
                break;
            if (!again)
                sheet_empty();                  /* (what is not shown any more goes) */
        }
        if (!tex)
            tex = Gfx_CreateTexture(SHEET_W, SHEET_H, 1);
        if (tex && s_fresh)
            Gfx_UpdateTexture(tex, s_sheet, SHEET_W * 4);
        s_fresh = s_fresh && !tex;
        Gfx_SetBlend(GFX_BLEND_ALPHA);
        if (tex && nv)
            Gfx_Geometry(tex, v, nv, NULL, 0);
    }
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
    HdTv_ShowFaded(&over, light);
}

#endif /* SWOS_SDL_BUILD */
