/*
 * super_stand.c -- the home team's name between the stand's rows, in its colours. Copyright (C) 2026 Stu Magoo Games;
 * GPL-3.0-or-later, as OpenSWOS.
 *
 * The stand behind the top goal has a plain grey strip across it, a white line on it, cut by the stairs. It is found in the
 * pitch's own tiles; what is still the strip in a frame's pitch is shown in the sign's colours, so a fan who stands up is
 * before it. Nothing is written into the pitch, and only what is seen changes.
 */
#ifdef SWOS_SDL_BUILD
#include "super_stand.h"
#include "mod_api.h"

#include <stdio.h>
#include <string.h>

enum { WORLD_W = 672, COLS = 42, CLEAR = 5, ROWS = CLEAR + 2, GAP = 12 };     /* (its line, five clear rows, one behind the fans) */
extern uint8_t *_s_pitchFullPtrs[];

/* 5 dots high: A to Z, 0 to 9, then . - ' & / * (the star between two names) */
typedef struct { char c; uint8_t w, row[CLEAR]; } Letter;
static const Letter kLetter[] = {
    { 'A', 5, { 14, 17, 31, 17, 17 } }, { 'B', 5, { 30, 17, 30, 17, 30 } }, { 'C', 5, { 15, 16, 16, 16, 15 } }, { 'D', 5, { 30, 17, 17, 17, 30 } },
    { 'E', 5, { 31, 16, 30, 16, 31 } }, { 'F', 5, { 31, 16, 30, 16, 16 } }, { 'G', 5, { 15, 16, 19, 17, 15 } }, { 'H', 5, { 17, 17, 31, 17, 17 } },
    { 'I', 1, { 1, 1, 1, 1, 1 } },      { 'J', 5, { 1, 1, 1, 17, 14 } },    { 'K', 5, { 17, 18, 28, 18, 17 } }, { 'L', 5, { 16, 16, 16, 16, 31 } },
    { 'M', 5, { 17, 27, 21, 17, 17 } }, { 'N', 5, { 17, 25, 21, 19, 17 } }, { 'O', 5, { 14, 17, 17, 17, 14 } }, { 'P', 5, { 30, 17, 30, 16, 16 } },
    { 'Q', 5, { 14, 17, 21, 18, 13 } }, { 'R', 5, { 30, 17, 30, 18, 17 } }, { 'S', 5, { 15, 16, 14, 1, 30 } },  { 'T', 5, { 31, 4, 4, 4, 4 } },
    { 'U', 5, { 17, 17, 17, 17, 14 } }, { 'V', 5, { 17, 17, 10, 10, 4 } },  { 'W', 5, { 17, 17, 21, 27, 17 } }, { 'X', 5, { 17, 10, 4, 10, 17 } },
    { 'Y', 5, { 17, 10, 4, 4, 4 } },    { 'Z', 5, { 31, 2, 4, 8, 31 } },    { '0', 5, { 14, 19, 21, 25, 14 } }, { '1', 3, { 2, 6, 2, 2, 7 } },
    { '2', 5, { 30, 1, 14, 16, 31 } },  { '3', 5, { 30, 1, 14, 1, 30 } },   { '4', 5, { 18, 18, 31, 2, 2 } },   { '5', 5, { 31, 16, 30, 1, 30 } },
    { '6', 5, { 14, 16, 30, 17, 14 } }, { '7', 5, { 31, 1, 2, 4, 4 } },     { '8', 5, { 14, 17, 14, 17, 14 } }, { '9', 5, { 14, 17, 15, 1, 14 } },
    { '.', 1, { 0, 0, 0, 0, 1 } },      { '-', 3, { 0, 0, 7, 0, 0 } },      { '\'', 1, { 1, 1, 0, 0, 0 } },     { '&', 5, { 12, 18, 13, 18, 13 } },
    { '/', 3, { 1, 1, 2, 4, 4 } },      { '*', 5, { 0, 4, 14, 4, 0 } },
};
static const Letter *letter(char c)
{
    for (uint32_t i = 0; i < sizeof kLetter / sizeof *kLetter; i++)
        if (kLetter[i].c == c)
            return &kLetter[i];
    return NULL;                                /* (a space) */
}
static int32_t width(const char *s)
{
    int32_t w = 0;
    for (; *s; s++) {
        const Letter *l = letter(*s);
        w += (l ? l->w : 3) + 1;
    }
    return w - 1;
}

static struct {
    int32_t on, top;                            /* top: the white line's row in the world */
    uint8_t grey, line;                         /* the palette entries they are */
    uint8_t dot[CLEAR][WORLD_W];                /* 1 a letter's, 2 the star's */
    StandSign sign;
} s_stand;

static int32_t luma(const uint8_t c[3]) { return (c[0] * 30 + c[1] * 59 + c[2] * 11) / 100; }

void SuperStand_Colours(StandSign *s, const uint8_t shirt[3], const uint8_t other[3])
{
    static const uint8_t kWhite[3] = { 250, 250, 250 }, kDark[3] = { 24, 25, 30 }, kGold[3] = { 255, 214, 60 };
    const int32_t swap = luma(shirt) > luma(other);
    memcpy(s->band, swap ? other : shirt, 3);
    memcpy(s->ink, swap ? shirt : other, 3);
    if (luma(s->ink) - luma(s->band) < 80)      /* (too alike to be read) */
        memcpy(s->ink, luma(s->band) < 150 ? kWhite : kDark, 3);
    memcpy(s->star, luma(s->band) >= 150 ? kDark : luma(s->ink) > 235 ? kGold : kWhite, 3);
}

static uint8_t at(int32_t x, int32_t y)
{
    const uint8_t *t = _s_pitchFullPtrs[y / 16 * COLS + x / 16];
    return t ? t[y % 16 * 16 + x % 16] : 0;
}
/* The entry most of a row is, 0 when none has 400 of its 672. */
static uint8_t most(int32_t y)
{
    static uint16_t n[256];
    memset(n, 0, sizeof n);
    for (int32_t x = 0; x < WORLD_W; x++)
        if (++n[at(x, y)] >= 400)
            return at(x, y);
    return 0;
}
static int32_t find(void)
{
    for (int32_t y = 1; y < 80; y++) {
        const uint8_t g = most(y), line = g ? most(y - 1) : 0;
        int32_t rows = 1;
        while (g && rows < CLEAR && most(y + rows) == g)
            rows++;
        if (!g || rows < CLEAR || !line || line == g)
            continue;
        s_stand.top = y - 1;
        s_stand.grey = g;
        s_stand.line = line;
        return 1;
    }
    return 0;
}

static void write_at(int32_t x, const char *s, uint8_t what)
{
    for (; *s; s++) {
        const Letter *l = letter(*s);
        for (int32_t r = 0; l && r < CLEAR; r++)
            for (int32_t i = 0; i < l->w; i++)
                if (l->row[r] >> (l->w - 1 - i) & 1 && x + i >= 0 && x + i < WORLD_W)
                    s_stand.dot[r][x + i] = what;
        x += (l ? l->w : 3) + 1;
    }
}

int32_t SuperStand_Make(const StandSign *s)
{
    s_stand.on = 0;
    if (!s->text[0] || !find())
        return 0;
    s_stand.sign = *s;
    memset(s_stand.dot, 0, sizeof s_stand.dot);
    const int32_t w = width(s->text), step = w + GAP + 5 + GAP;
    for (int32_t x = 0; x < WORLD_W;) {         /* (from one stair to the next) */
        while (x < WORLD_W && at(x, s_stand.top + 2) != s_stand.grey)
            x++;
        int32_t end = x;
        while (end < WORLD_W && at(end, s_stand.top + 2) == s_stand.grey)
            end++;
        const int32_t room = end - x - 14, n = room >= w ? 1 + (room - w) / step : 0;
        int32_t to = x + (end - x - (w + (n - 1) * step)) / 2;
        for (int32_t i = 0; i < n; i++, to += step) {
            write_at(to, s->text, 1);
            if (i + 1 < n)
                write_at(to + w + GAP, "*", 2);
        }
        x = end + 1;
    }
    return s_stand.on = 1;
}

int32_t SuperStand_Rows(int32_t *from, int32_t *to)
{
    *from = s_stand.top;
    *to = s_stand.top + ROWS;
    return s_stand.on;
}

int32_t SuperStand_At(uint8_t index, int32_t x, int32_t y, uint8_t rgb[3])
{
    const int32_t r = y - s_stand.top;
    if (!s_stand.on || r < 0 || r >= ROWS || x < 0 || x >= WORLD_W || index != (r ? s_stand.grey : s_stand.line))
        return 0;
    const uint8_t dot = r > 0 && r <= CLEAR ? s_stand.dot[r - 1][x] : 0;
    memcpy(rgb, dot == 1 ? s_stand.sign.ink : dot ? s_stand.sign.star : s_stand.sign.band, 3);
    if (!r)
        for (int32_t i = 0; i < 3; i++)
            rgb[i] = (uint8_t)(rgb[i] / 2);
    return 1;
}
#else
typedef int super_stand_is_empty;
#endif
