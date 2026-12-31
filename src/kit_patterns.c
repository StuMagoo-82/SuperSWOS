/* kit_patterns.c -- SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The shirts beyond the original's four: chest band, centre stripe, sash, halves, checks, collar and cuffs, thin
 * stripe, cross, diagonal halves, top and bottom, a V (a shirt type byte's upper nibble, include/kit_variants.h). There is no art of theirs: each is painted on the sprites the game has loaded, in
 * whichever graphics are played. All of them are kept with the original's coloured sleeves as their base, whose
 * sprites say what is sleeve (kit slot 10) and what is body (11); here every shirt pixel is given its slot again:
 * 11 the shirt's first colour, 10 its second.
 */
#include "kit_patterns.h"
#include "kit_variants.h"
#include "jag_graphics.h"
#include "menu_system.h"
#include "kit_art.h"
#include "team_colors.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void *_spriteGraphicsPtr;

enum { FRAMES = 101, SKINS = 3 };
enum { N, S, E, W, NE, NW, SE, SW, LIE };       /* what is seen of him: his back, his front, his right side, his left ... */

/* A set's 101 frames. LIE: not upright (a slide, a dive, an overhead kick): along his own axis. */
static const uint8_t kSeen[FRAMES] = {
    N, N, N, S, S, S, E, E, E, W, W, W, SW, SW, SW, SE, SE, SE, NW, NW, NW, NE, NE, NE,
    N, N, N, S, S, S, N, N, N, S, S, S, E, E, E, W, W, W, SW, SW, SW, SE, SE, SE, NW, NW, NW, NE, NE, NE,
    LIE, S, LIE, LIE, LIE, LIE, LIE, LIE, N, LIE, LIE, LIE, LIE, LIE, LIE, LIE, LIE, LIE, LIE, LIE, S, S,
    N, S, E, W, SW, SE, NW, NE, N, S, E, W, SW, SE, NW, NE, N, S, E, W, SW, SE, NW, NE, NE,
};

static const uint8_t kDesign[KIT_DESIGNS] = { 0, 1, 2, 3, 0x11, 0x21, 0x41, 0x51, 0x61, 0x71, 0x81, 0x91, 0xA1, 0xB1, 0xC1 };

uint8_t KitDesign_Type(int32_t i) { return i >= 0 && i < KIT_DESIGNS ? kDesign[i] : 0; }

int32_t KitDesign_Of(uint8_t type)
{
    const uint8_t ext = KitPattern_Ext(type) == KIT_SASH_BACK ? KIT_SASH : KitPattern_Ext(type);
    for (int32_t i = 4; ext && i < KIT_DESIGNS; i++)
        if (KitPattern_Ext(kDesign[i]) == ext)
            return i;
    return KitPattern_Base(type);
}

uint8_t KitDesign_Pressed(uint8_t worn, int32_t i)
{
    const uint8_t type = KitDesign_Type(i);
    return KitPattern_Ext(type) == KIT_SASH && KitPattern_Ext(worn) == KIT_SASH ? KIT_SASH_BACK << 4 | 1 : type;
}

static int32_t painted(uint8_t ext) { return ext >= KIT_BAND && ext <= KIT_SASH_BACK && ext != 3; }

/* 1: the pixel takes the shirt's second colour. c, r from the torso's left and top (viewer's), bw its width; side -1
 * a sleeve left of it, 1 right of it, 0 the torso. In quarters of a pixel where he is not upright. */
static int32_t second(uint8_t ext, int32_t seen, int32_t c, int32_t r, int32_t bw, int32_t side)
{
    const int32_t back = seen == N || seen == NE || seen == NW, profile = seen == E || seen == W;
    switch (ext) {
    case KIT_BAND:
        return r == 1;
    case KIT_CENTRE:                    /* (the stripe the first colour, the sides and sleeves the second) */
        if (side || profile)
            return 1;
        if (bw >= 5)
            return c < 1 || c > bw - 2;
        return bw >= 3 ? (seen == SW || seen == NE ? c == bw - 1 : c == 0) : 0;
    case KIT_SASH:
    case KIT_SASH_BACK: {
        if (side || profile)
            return 0;
        const int32_t x = back == (ext == KIT_SASH) ? bw - 1 - c : c, d = x * 3 - r * (bw - 1);      /* (thirds) */
        return 3 * abs(d) <= (bw >= 5 ? 7 : 5);
    }
    case KIT_HALVES: {                  /* his right half the first colour */
        int32_t left;
        if (seen == E) return side == 0;
        if (seen == W) return side != 0;
        if (side)
            left = side < 0;
        else
            left = 6 * c + 3 < (seen == SE || seen == NW ? 4 * bw : seen == SW || seen == NE ? 2 * bw : 3 * bw) + (back ? 0 : 1);
        return back ? left : !left;
    }
    case KIT_CHECKS:
        return (c + r) & 1;
    case KIT_THIN:                      /* (down his front, and his back) */
        return !side && !profile && bw >= 3 && c == (seen == SW || seen == NE ? bw / 2 : (bw - 1) / 2);
    case KIT_CROSS:
        return r == 1 || (!side && !profile && bw >= 3 && c == (seen == SW || seen == NE ? bw / 2 : (bw - 1) / 2));
    case KIT_DIAGONAL: {                /* from his right shoulder to his left hip: the second above it, over his heart (Monaco's) */
        if (side || seen == E)
            return !side && r == 0;
        if (seen == W)
            return 1;
        const int32_t x = back ? bw - 1 - c : c;
        return bw < 2 ? r < 2 : 2 * x >= r * (bw - 1);
    }
    case KIT_TOPS:
        return !side && r >= 2;
    case KIT_V:                         /* (from his shoulders to the middle of his chest, and his back) */
        return !side && !profile && (c < bw - 1 - c ? c : bw - 1 - c) == r;
    }
    return side != 0;
}

/* Collar and cuffs: the shirt's top row where his head meets it, a sleeve's end where his hand comes out. */
static int32_t trim(const SpriteGraphics *g, int32_t pitch, int32_t x, int32_t y, int32_t top, int32_t lying, int32_t sleeve)
{
    static const int8_t kBy[4][2] = { { 0, -1 }, { -1, 0 }, { 1, 0 }, { 0, 1 } };
    int32_t head = 0, skin = 0;
    for (int32_t i = 0; i < 4; i++) {
        const int32_t c = x + kBy[i][0], r = y + kBy[i][1];
        if (c < 0 || r < 0 || c >= g->pixWidth || r >= g->nlines)
            continue;
        const uint8_t p = g->sprData[r * pitch + c];
        if (p >= 4 && p <= 6)
            skin |= 1 << i;
        if (i < 3 && (p == 1 || p == 2 || (p >= 4 && p <= 6) || p == 9 || p == 12 || p == 13))
            head = 1;
    }
    if (lying)
        return sleeve && skin;
    return (y == top && head) || (sleeve && y > top && (skin & 0xE));
}

/* One sprite's shirt painted: its pixels of slots 10 and 11, as the coloured sleeves' sprite has them. */
static void paint(SpriteGraphics *g, uint8_t ext, int32_t seen)
{
    if (!g || !g->sprData || g->pixWidth <= 0 || g->nlines <= 0)
        return;
    const int32_t pitch = g->wquads * 16;
    int32_t x0 = 999, x1 = -1, y0 = 999, n = 0, m = 0, bx = 0, by = 0, sx = 0, sy = 0;
    for (int32_t pass = 0; pass < 2 && !n; pass++)      /* (a frame with no torso to see: the sleeves) */
        for (int32_t y = 0; y < g->nlines; y++)
            for (int32_t x = 0; x < g->pixWidth; x++) {
                const uint8_t p = g->sprData[y * pitch + x];
                if (p == 14 && !pass)
                    m++, sx += x, sy += y;
                if (p != (pass ? 10 : 11))
                    continue;
                n++, bx += x, by += y;
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
            }
    if (!n)
        return;
    if (seen == E || seen == W) {       /* (the arm is in front of him) */
        for (int32_t y = 0; y < g->nlines; y++)
            for (int32_t x = 0; x < g->pixWidth; x++)
                if (g->sprData[y * pitch + x] == 10) {
                    x0 = x < x0 ? x : x0;
                    x1 = x > x1 ? x : x1;
                    y0 = y < y0 && ext != KIT_BAND ? y : y0;
                }
    }
    int32_t first = 0;                  /* (the shirt's top row, a sleeve's too) */
    for (; first < g->nlines; first++) {
        int32_t x = 0;
        while (x < g->pixWidth && g->sprData[first * pitch + x] != 10 && g->sprData[first * pitch + x] != 11)
            x++;
        if (x < g->pixWidth)
            break;
    }
    /* lying: the way from his shorts to his shoulders, in eighths */
    int32_t ux = 0, uy = -8, top = -100000;
    if (seen == LIE && m) {
        const int32_t dx = bx * 16 / n - sx * 16 / m, dy = by * 16 / n - sy * 16 / m;
        const int32_t ax = abs(dx), ay = abs(dy);
        if (ax > 2 * ay)      ux = dx > 0 ? 8 : -8, uy = 0;
        else if (ay > 2 * ax) ux = 0, uy = dy > 0 ? 8 : -8;
        else                  ux = dx > 0 ? 6 : -6, uy = dy > 0 ? 6 : -6;
        for (int32_t y = 0; y < g->nlines; y++)
            for (int32_t x = 0; x < g->pixWidth; x++)
                if (g->sprData[y * pitch + x] == 11 && x * ux + y * uy > top)
                    top = x * ux + y * uy;
    }
    for (int32_t y = 0; y < g->nlines; y++)
        for (int32_t x = 0; x < g->pixWidth; x++) {
            uint8_t *p = &g->sprData[y * pitch + x];
            if (*p != 10 && *p != 11)
                continue;
            const int32_t sleeve = *p == 10;
            if (ext == KIT_TRIM && (seen != LIE || sleeve)) {
                *p = trim(g, pitch, x, y, first, seen == LIE, sleeve) ? 10 : 11;
                continue;
            }
            if (seen != LIE) {
                const int32_t side = !sleeve ? 0 : x < x0 ? -1 : x > x1 ? 1 : 2 * (x - x0) < x1 - x0 + 1 ? -1 : 1;
                *p = second(ext, seen, x - x0, y - y0, x1 - x0 + 1, side) ? 10 : 11;
                continue;
            }
            /* along him from the shoulders, and across him from the middle (his right: below 0), in eighths of a pixel */
            const int32_t down = top - (x * ux + y * uy), across = (x - bx / n) * -uy + (y - by / n) * ux;
            int32_t two = sleeve;
            switch (ext) {
            case KIT_BAND:   two = !sleeve && down >= 5 && down < 13; break;
            case KIT_CENTRE: two = sleeve || abs(across) > 8; break;
            case KIT_SASH:   two = !sleeve && abs(across - (down - 10)) <= 5; break;
            case KIT_SASH_BACK: two = !sleeve && abs(across + (down - 10)) <= 5; break;
            case KIT_HALVES: two = across > 0; break;
            case KIT_CHECKS: two = (x + y) & 1; break;
            case KIT_TRIM:   two = down < 5; break;
            case KIT_THIN:   two = !sleeve && abs(across) <= 4; break;
            case KIT_CROSS:  two = (down >= 5 && down < 13) || (!sleeve && abs(across) <= 4); break;
            case KIT_DIAGONAL: two = !sleeve && across > down - 10; break;
            case KIT_TOPS:   two = !sleeve && down >= 13; break;
            case KIT_V:      two = !sleeve && abs(down - 18 + abs(across)) <= 5; break;
            }
            *p = two ? 10 : 11;
        }
}

/* A side's three sets (each skin's 101 frames from `first`), raw as they are loaded, before their colours. */
void KitPattern_PaintSets(uint16_t first, uint8_t shirtType)
{
    SpriteGraphics **table = (SpriteGraphics **)_spriteGraphicsPtr;
    const uint8_t ext = KitPattern_Ext(shirtType);
    if (!table || JagGfx_Enabled() || !painted(ext) || KitPattern_Base(shirtType) != 1)
        return;
    for (int32_t i = 0; i < FRAMES * SKINS; i++)
        paint(table[first + i], ext, kSeen[i % FRAMES]);
    if (getenv("SWOS_KIT_DUMP")) {      /* (a test: the first set's frames as painted, u16 width, height, then the pixels) */
        char path[600];
        snprintf(path, sizeof path, "%s.%d", getenv("SWOS_KIT_DUMP"), first == 227 ? 1 : 2);
        FILE *f = fopen(path, "wb");
        for (int32_t i = 0; f && i < FRAMES; i++) {
            const SpriteGraphics *g = table[first + i];
            const uint16_t d[2] = { (uint16_t)(g ? g->pixWidth : 0), (uint16_t)(g ? g->nlines : 0) };
            fwrite(d, 2, 2, f);
            for (int32_t y = 0; g && y < g->nlines; y++)
                fwrite(g->sprData + y * g->wquads * 16, 1, (size_t)g->pixWidth, f);
        }
        if (f)
            fclose(f);
    }
}

/* A menu's little player (seen from the front), a copy of the coloured sleeves' one. */
void KitPattern_PaintLittle(uint16_t sprite, uint8_t shirtType)
{
    SpriteGraphics **table = (SpriteGraphics **)_spriteGraphicsPtr;
    if (table && painted(KitPattern_Ext(shirtType)))
        paint(table[sprite], KitPattern_Ext(shirtType), S);
}

void KitPattern_PaintFrame(SpriteGraphics *g, uint8_t shirtType, int32_t frame)
{
    if (painted(KitPattern_Ext(shirtType)) && KitPattern_Base(shirtType) == 1 && frame >= 0 && frame < FRAMES)
        paint(g, KitPattern_Ext(shirtType), kSeen[frame]);
}

/* ---- the menus' big shirt ---- */

/* 1: a pixel of the drawn shirt takes the second colour. x, y in the torso of w x h (the viewer's left, the top; a
 * sleeve's are outside it or say so). Every design, the original's four too (the small pictures'). */
int32_t KitDesign_Second(uint8_t type, int32_t x, int32_t y, int32_t w, int32_t h, int32_t sleeve)
{
    switch (KitPattern_Ext(type)) {
    case KIT_BAND:   return y * 10 >= h * 3 && y * 10 < h * 5;
    case KIT_CENTRE: return sleeve || x * 10 < w * 3 || x * 10 >= w * 7;
    case KIT_SASH:   return !sleeve && abs(x * h - y * w) * 100 <= w * h * 16;
    case KIT_SASH_BACK: return !sleeve && abs((w - 1 - x) * h - y * w) * 100 <= w * h * 16;
    case KIT_HALVES: return x * 2 >= w;
    case KIT_CHECKS: return sleeve ? ((x + w * 4) * 5 / w + y * 6 / h) & 1 : (x * 5 / w + y * 6 / h) & 1;
    case KIT_TRIM:
        if (sleeve || w < 12)
            return sleeve ? sleeve == KIT_CUFF : y == 0 || (w > 5 && y == 1 && x >= 2 && x < w - 2);
        return (x >= 4 && x < w - 4 && y < 2) || (x >= 6 && x < w - 6 && (y == 2 || (y == 3 && (x < 8 || x >= w - 8))));
    case KIT_THIN:   return !sleeve && (w >= 12 ? x * 5 >= w * 2 && x * 5 < w * 3 : x == w / 2);
    case KIT_CROSS:  return (!sleeve && (w >= 12 ? x * 5 >= w * 2 && x * 5 < w * 3 : x == w / 2)) || (w >= 12 ? y >= 9 && y < 13 : w > 5 ? y == 3 || y == 4 : y == 3);
    case KIT_DIAGONAL: return !sleeve && x * h >= y * w;
    case KIT_TOPS:   return !sleeve && y * 2 >= h - 1;
    case KIT_V: {
        const int32_t in = x < w - 1 - x ? x : w - 1 - x;       /* (how far in from the nearer side) */
        return !sleeve && in >= 0 && (w >= 12 ? y >= in && y < in + 6 : w > 5 ? y == in || y == in + 1 : y == in);
    }
    }
    switch (KitPattern_Base(type)) {
    case 1: return sleeve;
    case 2: return sleeve ? 0 : (x * 5 / w) & 1;
    case 3: return (y * 5 / h) & 1;
    }
    return 0;
}

/* ---- the small pictures of the designs ---- */

/* 15 x 11, at x, y: the body in one entry, the second colour in another, an outline below. */
void KitDesign_Icon(uint8_t type, int32_t x, int32_t y, uint8_t one, uint8_t two, void (*plot)(int32_t, int32_t, uint8_t))
{
    static const char *const kShape[11] = {
        "....bb...bb....", "..ssbbbbbbbss..", ".sssbbbbbbbsss.", "ssssbbbbbbbssss", "sss.bbbbbbb.sss", ".s..bbbbbbb..s.",
        "....bbbbbbb....", "....bbbbbbb....", "....bbbbbbb....", "....bbbbbbb....", "....bbbbbbb....",
    };
    for (int32_t r = 0; r < 11; r++)
        for (int32_t c = 0; c < 15; c++) {
            const char k = kShape[r][c];
            if (k == '.')
                continue;
            int32_t sec;
            if (KitPattern_Ext(type) == KIT_CHECKS)
                sec = (c / 2 + r / 2) & 1;
            else if (KitPattern_Base(type) == 2 && !KitPattern_Ext(type))
                sec = k == 'b' && (c & 1);
            else
                sec = KitDesign_Second(type, c - 4, r, 7, 11, k != 's' ? 0 : r >= 4 ? KIT_CUFF : KIT_SLEEVE);
            plot(x + c + 1, y + r + 1, 8);
            plot(x + c, y + r, sec ? two : one);
        }
}

/* ---- who wears them: the mod "newkits" (bin/mods/newkits), a list for 96/97 and one for World 2026-27 ---- */

#if SWOS_WORLDS
#include "teamdb.h"
#include "mod_api.h"
#include "mods.h"
#include "world.h"

#include "kit_parts.h"

#define KITS_SLUG "newkits"
enum { KITS_MAX = 512, CUSTOM_COUNTRY = 72 };
typedef struct { uint8_t country, second, kit[5], keep; char name[17]; } KitLine;       /* keep: bit 0 the shorts, 1 the socks */
/* A line that begins with '+': a plain shirt's collar and cuffs, and the shorts' and socks' designs, whatever the shirt. */
typedef struct { uint8_t country, second, collared, collar; KitParts parts; char name[17]; } TrimLine;
static TrimLine s_trim[KITS_MAX];
static int32_t  s_trims;
static KitLine s_line[KITS_MAX];
static int32_t s_lines, s_linesOf = -1;

static int32_t colour_named(const char *t)
{
    static const struct { const char *name; uint8_t byte; } k[] = {
    { "grey", 0x00 }, { "white", 0x01 }, { "black", 0x02 }, { "orange", 0x03 }, { "red", 0x04 },
    { "blue", 0x05 }, { "burgundy", 0x06 }, { "light-blue", 0x07 }, { "green", 0x08 }, { "yellow", 0x09 },
    { "silver", 0x10 }, { "dark-grey", 0x20 }, { "cream", 0x11 }, { "anthracite", 0x12 }, { "graphite", 0x22 },
    { "neon-orange", 0x13 }, { "copper", 0x23 }, { "light-orange", 0x33 }, { "apricot", 0x43 }, { "coral", 0x14 },
    { "salmon", 0x24 }, { "carmine", 0x34 }, { "dark-red", 0x44 }, { "royal-blue", 0x15 }, { "steel-blue", 0x25 },
    { "teal", 0x35 }, { "azure", 0x45 }, { "navy", 0x55 }, { "chocolate", 0x16 }, { "brown", 0x26 },
    { "fuchsia", 0x36 }, { "purple", 0x46 }, { "violet", 0x56 }, { "neon-pink", 0x66 }, { "lilac", 0x76 },
    { "pink", 0x86 }, { "sky-blue", 0x17 }, { "cyan", 0x27 }, { "neon-green", 0x18 }, { "lime", 0x28 },
    { "mint", 0x38 }, { "turquoise", 0x48 }, { "emerald", 0x58 }, { "dark-green", 0x68 }, { "neon-yellow", 0x19 },
    { "lemon", 0x29 }, { "beige", 0x39 }, { "mustard", 0x49 }, { "gold", 0x59 }, { "olive", 0x69 },
    };
    for (uint32_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (!strcmp(k[i].name, t))
            return k[i].byte;
    return -1;
}

static int32_t design_named(const char *t)
{
    static const char *const k[KIT_DESIGNS] = { "plain", "sleeves", "stripes", "hoops", "band", "centre", "sash", "halves", "checks",
                                               "trim", "thin", "cross", "diagonal", "tops", "v" };
    for (int32_t i = 0; i < KIT_DESIGNS; i++)
        if (!strcmp(k[i], t))
            return i;
    return -1;
}

/* "tops white", "bars red", "-": a design and its colour. 0: not understood. */
static int32_t part_named(const char *t, int32_t socks, uint8_t *design, uint8_t *colour)
{
    char d[12], c[20];
    *design = *colour = 0;
    if (!strcmp(t, "-"))
        return 1;
    if (sscanf(t, "%11s %19s", d, c) != 2 || colour_named(c) < 0)
        return 0;
    *colour = (uint8_t)colour_named(c);
    *design = (uint8_t)(!strcmp(d, socks ? "tops" : "trim") ? 1 : !strcmp(d, socks ? "hoops" : "bars") ? 2 : 0);
    return *design != 0;
}

static void trim_read(const char *line)
{
    char name[32], c[3][36];
    int country, which;
    if (s_trims == KITS_MAX || sscanf(line, "+%d|%31[^|]|%d|%35[^|]|%35[^|]|%35[^|]", &country, name, &which, c[0], c[1], c[2]) != 6 || which < 1 || which > 2)
        return;
    TrimLine *l = &s_trim[s_trims];
    memset(l, 0, sizeof *l);
    const int32_t collar = colour_named(c[0]);
    if ((collar < 0 && strcmp(c[0], "-") != 0) || !part_named(c[1], 0, &l->parts.shorts, &l->parts.shorts2) || !part_named(c[2], 1, &l->parts.socks, &l->parts.socks2)) {
        fprintf(stderr, "[kits] not understood: %s\n", line);
        return;
    }
    l->country = (uint8_t)country;
    l->second = which == 2;
    l->collared = collar >= 0;
    l->collar = (uint8_t)(collar >= 0 ? collar : 0);
    snprintf(l->name, sizeof l->name, "%.16s", name);
    s_trims++;
}

/* The shorts' and socks' designs the dressed teams came with, by a team's name and the kit (kit_parts.c asks last of all). */
enum { DRESSED = 8192 };                /* (a power of two; a world has some 2,400) */
static struct { char name[18]; uint8_t key[KIT_KEY]; KitParts parts; } *s_dressed;
static int32_t s_dressedN;

static int32_t dressed_at(const char *name, const uint8_t key[KIT_KEY])
{
    uint32_t h = 2166136261u;
    for (const char *p = name; *p; p++)
        h = (h ^ (uint8_t)*p) * 16777619u;
    for (int32_t i = 0; i < KIT_KEY; i++)
        h = (h ^ key[i]) * 16777619u;
    int32_t at = (int32_t)(h & (DRESSED - 1));
    while (s_dressed[at].name[0] && (strcmp(s_dressed[at].name, name) != 0 || memcmp(s_dressed[at].key, key, KIT_KEY) != 0))
        at = (at + 1) & (DRESSED - 1);
    return at;
}

static void dressed_put(const char *name, const uint8_t key[KIT_KEY], const KitParts *p)
{
    if (!name[0] || (!s_dressed && !(s_dressed = calloc(DRESSED, sizeof *s_dressed))))
        return;
    const int32_t at = dressed_at(name, key);
    if (!s_dressed[at].name[0]) {
        if (!KitParts_Any(p) || s_dressedN > DRESSED * 3 / 4)
            return;
        s_dressedN++;
        snprintf(s_dressed[at].name, sizeof s_dressed[at].name, "%s", name);
        memcpy(s_dressed[at].key, key, KIT_KEY);
    }
    s_dressed[at].parts = *p;
}

int32_t NewKits_Parts(const char *name, const uint8_t key[5], KitParts *out)
{
    const int32_t at = s_dressed && name[0] ? dressed_at(name, key) : -1;
    if (at < 0 || !s_dressed[at].name[0])
        return 0;
    *out = s_dressed[at].parts;
    return 1;
}

static void kit_key(const TeamFile *f, int32_t second, uint8_t key[KIT_KEY])
{
    const uint8_t *b = second ? &f->secShirtType : &f->prShirtType;
    KitParts_Key(b[0], b[1], b[2], b[3], b[4], key);
}

/* A team is given another name (EDIT WORLD): its designs under that one too. */
void NewKits_Renamed(const TeamFile *f, const char *name)
{
    char was[18];
    snprintf(was, sizeof was, "%.16s", (const char *)f->teamName);
    for (int32_t k = 0; k < 2; k++) {
        uint8_t key[KIT_KEY];
        KitParts p;
        kit_key(f, k, key);
        if (NewKits_Parts(was, key, &p))
            dressed_put(name, key, &p);
    }
}

/* Its colour as the eye takes it: white, silver and cream are one. */
static int32_t family(uint8_t colour) { return (colour & 15) <= 1 ? 1 : colour & 15; }

/* A kit's trim: a plain shirt gets a collar and cuffs -- the list's, or of the first of the kit's colours that is not the
 * shirt's: its shorts', its socks', the other kit's shirt's; else white, black on white. All of one colour, its socks get tops
 * of it too. And the designs of the shorts and the socks that the list has. `on` 0: as it was before we did that. */
static void trimmed(TeamFile *f, int32_t second, const TrimLine *l, int32_t listed, int32_t on)
{
    uint8_t *b = second ? &f->secShirtType : &f->prShirtType, *o = second ? &f->prShirtType : &f->secShirtType;     /* (type, stripes, basic, shorts, socks) */
    const uint8_t collar = KitDesign_Type(9);
    KitParts p = { 0 };
    if (!on) {
        if (b[0] == collar && !listed) {
            b[0] = 0;
            b[2] = b[1];
        }
        return;
    }
    if (b[0] == 0) {
        const uint8_t from[3] = { b[3], b[4], o[1] };
        uint8_t c = family(b[1]) == 1 ? 0x02 : 0x01;
        for (int32_t i = 2; i >= 0; i--)
            if (family(from[i]) != family(b[1]))
                c = from[i];
        b[0] = collar;
        b[2] = l && l->collared && l->collar != b[1] ? l->collar : c;
    }
    if (l) {
        p = l->parts;
        if (p.shorts2 == b[3])
            p.shorts = p.shorts2 = 0;
        if (p.socks2 == b[4])
            p.socks = p.socks2 = 0;
    } else if (b[0] == collar && family(b[3]) == family(b[1]) && family(b[4]) == family(b[1])) {
        p.socks = SOCKS_TOPS;
        p.socks2 = b[2];
    }
    char name[18];
    uint8_t key[KIT_KEY];
    snprintf(name, sizeof name, "%.16s", (const char *)f->teamName);
    for (int32_t n = (int32_t)strlen(name); n > 0 && name[n - 1] == ' '; )
        name[--n] = 0;
    kit_key(f, second, key);
    dressed_put(name, key, &p);
}

static void lines_read(int32_t of)
{
    char path[1024];
    uint32_t len = 0;
    const char *dir = ModApi_ModDir(KITS_SLUG);
    s_lines = s_trims = 0;
    s_linesOf = of;
    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/%s", dir, of == 1 ? "kits2627.txt" : of == 2 ? "kits8485.txt" : "kits9697.txt");
    char *t = (char *)ModApi_ReadFile(path, &len);
    for (uint32_t at = 0; t && at < len && s_lines < KITS_MAX; ) {
        char line[200], name[32], design[16], c[4][20];
        int country, which;
        uint32_t n = 0;
        for (; at < len && t[at] != '\n'; at++)
            if (n + 1 < sizeof line && t[at] != '\r')
                line[n++] = t[at];
        at++;
        line[n] = 0;
        if (line[0] == '+') {
            trim_read(line);
            continue;
        }
        if (line[0] == '#' || sscanf(line, "%d|%31[^|]|%d|%15[^|]|%19[^|]|%19[^|]|%19[^|]|%19[^| ]", &country, name, &which, design,
                                     c[0], c[1], c[2], c[3]) != 8)
            continue;
        KitLine *k = &s_line[s_lines];
        memset(k, 0, sizeof *k);
        const int32_t d = design_named(design);
        const int32_t back = !strcmp(design, "sash-back");
        int32_t ok = (d >= 0 || back) && (which == 1 || which == 2);
        for (int32_t i = 0; i < 4 && ok; i++) {
            const int32_t b = colour_named(c[i]);
            if (b < 0 && (i < 2 || strcmp(c[i], "-") != 0))
                ok = 0;
            else if (b < 0)
                k->keep |= (uint8_t)(1 << (i - 2));
            else
                k->kit[1 + i] = (uint8_t)b;
        }
        if (!ok) {
            fprintf(stderr, "[kits] not understood: %s\n", line);
            continue;
        }
        k->country = (uint8_t)country;
        k->second = which == 2;
        k->kit[0] = back ? KIT_SASH_BACK << 4 | 1 : KitDesign_Type(d);
        snprintf(k->name, sizeof k->name, "%.16s", name);
        s_lines++;
    }
    free(t);
    fprintf(stderr, "[kits] %d kits of new designs, %d with their trim\n", (int)s_lines, (int)s_trims);
}

/* A team as its file has it: in its new shirt, when the list has one. */
void NewKits_Dress(TeamFileEx *t, int32_t n)
{
    const int32_t of = World_Current() == WORLD_2627 ? 1 : World_Current() == WORLD_8485 ? 2 : World_Current() == WORLD_9697 && !TeamDb_SeasonYear() ? 0 : -1;
    if (of < 0 || !Mods_IsOn(KITS_SLUG))
        return;
    if (s_linesOf != of)
        lines_read(of);
    const int32_t on = ModApi_SettingInt(KITS_SLUG, "trim", 1);
    for (int32_t i = 0; i < n; i++) {
        TeamFile *f = &t[i].team;
        int32_t listed[2] = { 0, 0 };
        for (int32_t k = 0; k < s_lines; k++) {
            const KitLine *l = &s_line[k];
            if (l->country != f->countryNumber || strncmp(l->name, (const char *)f->teamName, 16) != 0)
                continue;
            listed[l->second] = 1;
            uint8_t *b = l->second ? &f->secShirtType : &f->prShirtType;        /* (type, stripes, basic, shorts, socks) */
            for (int32_t j = 0; j < 5; j++)
                if (j < 3 || !((l->keep >> (j - 3)) & 1))
                    b[j] = l->kit[j];
        }
        if (f->countryNumber == CUSTOM_COUNTRY)     /* (his own teams are as he made them) */
            continue;
        const TrimLine *l[2] = { NULL, NULL };
        for (int32_t k = 0; k < s_trims; k++)
            if (s_trim[k].country == f->countryNumber && strncmp(s_trim[k].name, (const char *)f->teamName, 16) == 0)
                l[s_trim[k].second] = &s_trim[k];
        trimmed(f, 0, l[0], listed[0], on);
        trimmed(f, 1, l[1], listed[1], on);
    }
}
#else
void NewKits_Dress(TeamFileEx *t, int32_t n) { (void)t; (void)n; }
int32_t NewKits_Parts(const char *name, const uint8_t key[5], KitParts *out) { (void)name; (void)key; (void)out; return 0; }
void NewKits_Renamed(const TeamFile *f, const char *name) { (void)f; (void)name; }
#endif
