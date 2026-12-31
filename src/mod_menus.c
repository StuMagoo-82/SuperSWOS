/*
 * mod_menus.c -- TV Menus (SuperSWOS, bin/mods/tvmenus): the menus in the match graphics' style: slanted buttons with gold
 * trim, titles and league tables in the clubs' colours, and players in their position's: keepers gold, defenders blue,
 * midfielders green, attackers red. Style C of the three Stuart was shown (22 Dec 2026).
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The screens stay the game's own, entry for entry: DrawMenuItem tells of each box it fills, and at the present every pixel
 * that still has the box's colour (the text and pictures on it have others) is painted over in true colours. A button's
 * corners are cut in the frame itself, with the backdrop. What a colour means on a screen (a player's place, a club) the
 * screens say through menu_look.h; every other box goes by its colour.
 *
 * Drawing only: no game state changes, and no random numbers.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "mods.h"
#include "menu_look.h"
#include "hd_lineup.h"
#include "hd_menus.h"
#include "team_colors.h"
#include "text_render.h"
#include "display.h"
#include "gfx.h"
#include "platform_sdl.h"
#include "world.h"
#include "kit_art.h"
#include "kit_patterns.h"
#include "kit_variants.h"
#include <stdio.h>

#include <stdlib.h>
#include <string.h>

#define SLUG "tvmenus"
#ifndef CAREER
#define CAREER 4                        /* _gameType */
#endif

extern uint8_t  _frontbufferMaskBuffer[];
extern uint16_t _menuPalette[];
extern uint16_t _gameType;
extern TeamFileEx _careerTeam;
extern int _menu_draw_x_offset;
extern void *_charTables[];
extern uint8_t _currentMenu[];
extern MenuEntry _menuEntries[];
extern void DrawMenuItemBackgroundMasked(uint16_t x, uint16_t y, uint16_t w, uint16_t h);

typedef MenuRgb Rgb;
static const Rgb kCell[2] = { { 54, 56, 64 }, { 36, 37, 42 } }, kDark = { 22, 23, 27 }, kGold = { 226, 178, 62 }, kWhite = { 250, 250, 250 },
                 kBlack = { 0, 0, 0 }, kInk = { 12, 12, 14 }, kPink = { 255, 150, 150 };
/* the menus' sixteen colours */
static const Rgb kLook[16] = {
    { 22, 23, 27 },   { 112, 116, 130 }, { 200, 204, 214 }, { 44, 66, 132 },  { 122, 62, 24 },  { 200, 98, 20 }, { 226, 130, 30 }, { 74, 78, 92 },
    { 34, 58, 124 },  { 52, 55, 66 },    { 176, 30, 42 },   { 32, 66, 176 },  { 140, 24, 44 },  { 72, 118, 214 }, { 30, 122, 58 }, { 206, 154, 20 },
};
static const Rgb kPlace[4] = { { 206, 134, 12 }, { 32, 92, 200 }, { 24, 138, 70 }, { 196, 40, 48 } };   /* G D M A */

enum { NONE, CLUB, PLAYER, CELL, HEAD, GOLD, PLAIN, ROW, CHIP };          /* a tag's kind */

typedef struct { const MenuEntry *e, *to; uint16_t bg; uint8_t kind, flags; Rgb c; } Tag;
typedef MenuShape Shape;
enum { TAGS = 160, SHAPES = 900 };
static Tag   s_tag[TAGS];
static Shape s_shape[SHAPES];
static int32_t s_tags, s_shapes, s_ties;
static struct { const MenuEntry *e; Rgb a, b; uint8_t both, mine; const TeamFile *club[2]; } s_tie[8];      /* a cup's ties (MenuLook_Tie) */
static struct { const MenuEntry *e; int32_t country; MenuEntryFn menu; uint32_t since; } s_contest;       /* a competition's title (MenuLook_Contest) */
typedef struct { int16_t x, y, w, h; uint8_t colour; const uint8_t *px; } Pic;
enum { PICS = 48 };
static Pic s_pic[PICS];
static int32_t s_pics;
enum { PITCH_W = 132, PITCH_H = 125, SHIRT_W = 11, SHIRT_H = 9 };
static struct {
    const MenuEntry *e;
    MenuEntryFn menu;
    TeamFileEx *left, *right;
    int32_t leftIsTop, side, formation, stale, x, y, going;    /* (going: another menu begins; ours stays up until it is drawn) */
    char name[11][16];
    Rgb px[PITCH_H][PITCH_W];
} s_line;
static struct { int32_t x, y, w, h, cutL, cutR, tight; uint64_t ms; } s_sel;
static uint32_t s_draws;                /* the menus' drawings */
static HdMenu *s_hd;                    /* being drawn in HD */

int32_t MenuLook_On(void)
{
    extern int ReplayExitMenu_Up(void);                 /* (REPLAY / EXIT after a match: replay_menu.c) */
    return Mods_IsOn(SLUG) && (ModApi_InMenus() || ReplayExitMenu_Up());
}

/* ---- colours ---- */

static Rgb mix(Rgb a, Rgb b, int32_t t)                 /* t of 256 */
{
    return (Rgb){ (uint8_t)(a.r + (b.r - a.r) * t / 256), (uint8_t)(a.g + (b.g - a.g) * t / 256), (uint8_t)(a.b + (b.b - a.b) * t / 256) };
}
static int32_t light(Rgb c) { return (c.r * 30 + c.g * 59 + c.b * 11) / 100; }

static Rgb kit_rgb(uint8_t colour)
{
    static const struct { uint8_t i; Rgb c; } kKit[] = {        /* the game's own kit colours, as a broadcast has them */
        { 1, { 124, 128, 142 } }, { 6, { 214, 106, 16 } }, { 10, { 196, 28, 40 } }, { 11, { 26, 70, 200 } }, { 12, { 128, 26, 56 } },
        { 13, { 62, 132, 214 } }, { 14, { 28, 146, 62 } }, { 15, { 206, 150, 20 } },
    };
    const uint8_t i = (uint8_t)TeamColors_MenuEntry(colour);
    for (uint32_t k = 0; k < sizeof kKit / sizeof kKit[0]; k++)
        if (kKit[k].i == i)
            return kKit[k].c;
    const uint16_t v = _menuPalette[i];
    return (Rgb){ (uint8_t)((v >> 8 & 15) * 17), (uint8_t)((v >> 4 & 15) * 17), (uint8_t)((v & 15) * 17) };
}

/* A club's colour, dark enough for the white names: the shirt's, or a white shirt's other one, or its shorts'. */
static Rgb club_rgb(const TeamFile *club)
{
    TeamFile plain;
    const TeamFile *t = club;
    if (KitPattern_Ext(club->prShirtType) == KIT_TRIM) {        /* (its collar's colour is not the club's) */
        plain = *club;
        plain.prShirtType = 0;
        plain.prBasicColor = club->prStripesColor;
        t = &plain;
    }
    Rgb c = kit_rgb(t->prBasicColor);
    if (light(c) > 200 && t->prShirtType)
        c = kit_rgb(t->prStripesColor);
    else if (light(c) < 26 && t->prShirtType && light(kit_rgb(t->prStripesColor)) <= 200)      /* (Milan's red, not its black) */
        c = kit_rgb(t->prStripesColor);
    if (light(c) > 200)
        c = kit_rgb(t->prShortsColor);
    if (light(c) > 200)
        return (Rgb){ 120, 126, 142 };
    if (light(c) < 26)                                  /* (black: seen on the charcoal) */
        return (Rgb){ 58, 60, 70 };
    const int32_t l = light(c);
    return l > 118 ? mix(c, kBlack, 256 - 118 * 256 / l) : mix(c, kWhite, 14);
}

static Rgb place_rgb(const PlayerFile *p, int32_t how)
{
    static const uint8_t kOf[8] = { 0, 1, 1, 1, 2, 2, 2, 3 };       /* G RB LB D RW LW M A */
    const Rgb c = kPlace[kOf[(p->positionAndFace & PF_POSITION_MASK) >> 5]];
    return how & LOOK_OUT ? mix(c, kDark, 176) : how & LOOK_BENCH ? mix(c, kDark, 120) : c;
}

/* ---- what the screens say ---- */

static void tag(const MenuEntry *e, int32_t kind, Rgb c, int32_t flags)
{
    int32_t i = 0;
    if (!MenuLook_On())
        return;
    while (i < s_tags && s_tag[i].e != e)
        i++;
    if (i == TAGS)
        return;
    if (i == s_tags)
        s_tags++;
    s_tag[i] = (Tag){ e, NULL, e->bgColor, (uint8_t)kind, (uint8_t)flags, c };
}

void MenuLook_Club(const MenuEntry *e, const TeamFile *club, int32_t mine) { if (club && MenuLook_On()) tag(e, CLUB, club_rgb(club), mine); }
void MenuLook_Player(const MenuEntry *e, const PlayerFile *p, int32_t how) { if (p && MenuLook_On()) tag(e, PLAYER, place_rgb(p, how), how); }
static int32_t apart(Rgb a, Rgb b) { return abs(a.r - b.r) + abs(a.g - b.g) + abs(a.b - b.b); }
static void sides(const uint8_t *kitA, const uint8_t *kitB, Rgb c[2])
{
    static const Rgb kPale = { 128, 134, 150 };
    const uint8_t *const kit[2] = { kitA, kitB };
    for (int32_t i = 0; i < 2; i++) {
        TeamFile t;
        memset(&t, 0, sizeof t);
        t.prShirtType = kit[i][0];
        t.prStripesColor = KitPattern_Ext(kit[i][0]) == KIT_TRIM ? kit[i][1] : kit[i][2];
        t.prBasicColor = kit[i][1];
        t.prShortsColor = kit[i][3];
        c[i] = club_rgb(&t);
    }
    if (kitA != kitB && apart(c[0], c[1]) < 90) {               /* (two blues, one of them a white shirt's shorts: that one pale) */
        const int32_t pale = light(kit_rgb(kitA[1])) > 200 ? 0 : light(kit_rgb(kitB[1])) > 200 ? 1 : -1;
        if (pale >= 0 && apart(c[!pale], kPale) >= 60)
            c[pale] = kPale;
        else
            c[1] = light(c[1]) > 60 ? mix(c[1], kBlack, 130) : mix(c[1], kWhite, 110);
    }
}
void MenuLook_SideColours(const uint8_t *kitA, const uint8_t *kitB, uint8_t rgb[2][3])
{
    Rgb c[2];
    sides(kitA, kitB, c);
    for (int32_t i = 0; i < 2; i++) {
        rgb[i][0] = c[i].r;
        rgb[i][1] = c[i].g;
        rgb[i][2] = c[i].b;
    }
}
void MenuLook_KitColour(uint8_t colour, uint8_t rgb[3])
{
    const Rgb c = kit_rgb(colour);
    rgb[0] = c.r;
    rgb[1] = c.g;
    rgb[2] = c.b;
}
void MenuLook_Sides(const MenuEntry *a, const uint8_t *kitA, const MenuEntry *b, const uint8_t *kitB)
{
    Rgb c[2];
    if (!MenuLook_On() || !kitA || !kitB)
        return;
    sides(kitA, kitB, c);
    tag(a, CLUB, c[0], 0);
    tag(b, CLUB, c[1], 0);
}
void MenuLook_Cell(const MenuEntry *e) { tag(e, CELL, kDark, 0); }
void MenuLook_Plain(const MenuEntry *e) { tag(e, PLAIN, kDark, 0); }
void MenuLook_Head(const MenuEntry *e) { tag(e, HEAD, kDark, 0); }
void MenuLook_Gold(const MenuEntry *e) { tag(e, GOLD, kGold, 0); }
void MenuLook_Heading(const MenuEntry *e) { tag(e, CLUB, (Rgb){ 78, 80, 92 }, 0); }

/* ---- flags, and the trophy ---- */

enum { TITLE_W = 20, TITLE_H = 14, TIE_W = 11, TIE_H = 8, ROW_W = 9, ROW_H = 6 };
extern const char *Flags_Picture(uint8_t country, const char *name, uint8_t *out);      /* (mod_flags.c: 22 x 16) */

typedef struct { uint8_t country, there; char name[18]; uint8_t title[TITLE_W * TITLE_H * 4], tie[TIE_W * TIE_H * 4], row[ROW_W * ROW_H * 4]; } Flag;

/* `in` 22 x 16, its columns from x0 on: made w x h, each pixel the mean of what it covers. */
static void shrink(const uint8_t *in, int32_t x0, int32_t x1, uint8_t *out, int32_t w, int32_t h)
{
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            float sum[3] = { 0, 0, 0 }, all = 0;
            const float l = (float)x0 + (float)(x * (x1 - x0)) / (float)w, r = (float)x0 + (float)((x + 1) * (x1 - x0)) / (float)w;
            const float t = (float)(y * 16) / (float)h, b = (float)((y + 1) * 16) / (float)h;
            for (int32_t j = (int32_t)t; j < 16 && (float)j < b; j++)
                for (int32_t i = (int32_t)l; i < 22 && (float)i < r; i++) {
                    const float across = ((float)(i + 1) < r ? (float)(i + 1) : r) - ((float)i > l ? (float)i : l);
                    const float down = ((float)(j + 1) < b ? (float)(j + 1) : b) - ((float)j > t ? (float)j : t);
                    for (int32_t k = 0; k < 3; k++)
                        sum[k] += (float)in[(j * 22 + i) * 4 + k] * across * down;
                    all += across * down;
                }
            for (int32_t k = 0; k < 3; k++)
                out[(y * w + x) * 4 + k] = (uint8_t)(all > 0 ? sum[k] / all + 0.5f : 0);
            out[(y * w + x) * 4 + 3] = 255;
        }
}

static const Flag *flag_of(uint8_t country, const char *name)
{
    static Flag s_flag[64];
    static int32_t n, next;
    static char world[16];
    if (strcmp(world, World_Tag()) != 0) {      /* (another world: its own flags) */
        snprintf(world, sizeof world, "%s", World_Tag());
        n = next = 0;
    }
    for (int32_t i = 0; i < n; i++)
        if (s_flag[i].country == country && strncmp(s_flag[i].name, name, 17) == 0)
            return s_flag[i].there ? &s_flag[i] : NULL;
    Flag *f = &s_flag[n < 64 ? n++ : (next = (next + 1) % 64)];
    uint8_t px[22 * 16 * 4];
    memset(f, 0, sizeof *f);
    f->country = country;
    snprintf(f->name, sizeof f->name, "%.17s", name);
    const char *file = Flags_Picture(country, f->name, px);
    if (!file)
        return NULL;
    f->there = 1;
    const int32_t square = strcmp(file, "Switzerland") == 0;   /* (its flag is) */
    shrink(px, square ? 3 : 0, square ? 19 : 22, f->tie, TIE_W, TIE_H);
    shrink(px, square ? 3 : 0, square ? 19 : 22, f->row, ROW_W, ROW_H);
    for (int32_t y = 0; y < TITLE_H; y++)                       /* (as it is, less its edge) */
        memcpy(f->title + y * TITLE_W * 4, px + ((y + 1) * 22 + 1) * 4, TITLE_W * 4);
    if (square)
        for (int32_t y = 0; y < TITLE_H; y++)
            for (int32_t x = 0; x < TITLE_W; x++)
                if (x < 2 || x >= 18)
                    f->title[(y * TITLE_W + x) * 4 + 3] = 0;
    return f;
}

/* A club's country's, or a national team's own. */
static const Flag *club_flag(const TeamFile *club)
{
    extern void *_countriesTable[];
    char name[18];
    if (!club)
        return NULL;
    if (club->countryNumber >= 80 && club->countryNumber <= 85) {
        snprintf(name, sizeof name, "%.17s", (const char *)club->teamName);
        return flag_of(club->countryNumber, name);
    }
    const uint8_t c = World_FileCountry(club->countryNumber);
    const uint8_t *e = c < 100 ? (const uint8_t *)_countriesTable[c] : NULL;
    snprintf(name, sizeof name, "%.17s", e ? (const char *)e + 1 : "");
    return flag_of(c, name);
}

/* Our own cup, gold, 11 x 11 and its shadow. */
static const uint8_t *trophy(void)
{
    static const char kT[11][12] = { "..GGGGGGG..", "GGHLLGGGDGG", "G.HLLGGGD.G", "G.HLLGGGD.G", ".GHLGGGGDG.", "...HGGGD...", "....HGD....",
                                     ".....G.....", ".....G.....", "....HGD....", "...HGGGD..." };
    static uint8_t px[12 * 12 * 4];
    if (!px[3 + 4 * 2]) {
        for (int32_t pass = 0; pass < 2; pass++)
            for (int32_t y = 0; y < 11; y++)
                for (int32_t x = 0; x < 11; x++) {
                    const char c = kT[y][x];
                    const Rgb k = !pass ? (Rgb){ 15, 15, 20 } : c == 'H' ? (Rgb){ 250, 222, 130 } : c == 'L' ? (Rgb){ 255, 244, 196 } :
                                  c == 'D' ? (Rgb){ 158, 112, 28 } : kGold;
                    uint8_t *p = &px[((y + !pass) * 12 + x + !pass) * 4];
                    if (c == '.')
                        continue;
                    p[0] = k.r;
                    p[1] = k.g;
                    p[2] = k.b;
                    p[3] = 255;
                }
    }
    return px;
}

int32_t MenuLook_FlagOf(const TeamFile *club, uint8_t out[TITLE_W * TITLE_H * 4])
{
    const Flag *f = club_flag(club);
    if (f)
        memcpy(out, f->title, sizeof f->title);
    return f != NULL;
}
const uint8_t *MenuLook_Trophy(void) { return trophy(); }

void MenuLook_Contest(const MenuEntry *title, int32_t country)
{
    s_contest.e = MenuLook_On() ? title : NULL;
    s_contest.menu = (MenuEntryFn)((const Menu *)_currentMenu)->onInit;
    s_contest.since = s_draws;
    s_contest.country = country >= 80 && country <= 85 ? -1 : country;
}
int32_t MenuLook_Contested(void) { return MenuLook_On() && s_contest.e && s_contest.menu == (MenuEntryFn)((const Menu *)_currentMenu)->onInit && s_contest.country < 0; }

static void pic(int32_t x, int32_t y, int32_t w, int32_t h, int32_t colour, const uint8_t *px)
{
    int32_t i = 0;
    while (i < s_pics && (s_pic[i].x != x || s_pic[i].y != y))
        i++;
    if (i == PICS)
        return;
    if (i == s_pics)
        s_pics++;
    s_pic[i] = (Pic){ (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint8_t)colour, px };
}
void MenuLook_ClubFlag(const MenuEntry *e, const TeamFile *club)
{
    const Flag *f = MenuLook_On() ? club_flag(club) : NULL;
    if (f)
        pic(e->x + _menu_draw_x_offset + e->dwWidth - ROW_W - 1, e->y + (e->dwHeight - ROW_H) / 2, ROW_W, ROW_H, e->bgColor & 15, f->row);
}

void MenuLook_NewMenu(void)
{
    s_ties = 0;
    s_contest.e = NULL;
    s_line.going = 1;
    s_tags = 0;                         /* (the shapes stay while the last menu does: draw_begin) */
    s_sel.ms = 0;
}

/* ---- the shapes on the screen ---- */

/* Something is drawn there anew: what was wholly inside is gone. */
void MenuLook_Erased(int32_t x, int32_t y, int32_t w, int32_t h)
{
    int32_t n = 0;
    x += _menu_draw_x_offset;
    for (int32_t i = 0; i < s_shapes; i++) {
        const Shape *s = &s_shape[i];
        if (!(s->x >= x && s->y >= y && s->x + s->w <= x + w && s->y + s->h <= y + h))
            s_shape[n++] = *s;
    }
    s_shapes = n;
    n = 0;
    for (int32_t i = 0; i < s_pics; i++)
        if (!(s_pic[i].x >= x && s_pic[i].y >= y && s_pic[i].x + s_pic[i].w <= x + w && s_pic[i].y + s_pic[i].h <= y + h))
            s_pic[n++] = s_pic[i];
    s_pics = n;
}

static void add(int32_t x, int32_t y, int32_t w, int32_t h, int32_t colour, int32_t flags, Rgb a, Rgb b)
{
    int32_t i = 0;
    if (w <= 0 || h <= 0)
        return;
    x += _menu_draw_x_offset;
    for (; i < s_shapes; i++)                           /* (drawn again) */
        if (s_shape[i].x == x && s_shape[i].y == y && s_shape[i].h == h && ((s_shape[i].flags ^ flags) & (BARE | INK | (flags & BARE ? FLAT : 0))) == 0)
            break;
    if (i == SHAPES)
        return;
    if (i == s_shapes)
        s_shapes++;
    s_shape[i] = (Shape){ (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint16_t)flags, (uint8_t)colour, a, b };
}

void MenuLook_Strip(int32_t x, int32_t y, int32_t w, int32_t h, int32_t odd, int32_t mine)
{
    if (MenuLook_On())
        add(x, y, w, h, 0, BARE | FLAT | (mine ? LINES : 0), kCell[odd & 1], kCell[odd & 1]);
}

void MenuLook_PlayerStrip(int32_t x, int32_t y, int32_t w, int32_t h, const PlayerFile *p, int32_t how)
{
    if (MenuLook_On()) {
        const Rgb c = place_rgb(p, how);
        add(x, y, w, h, 0, BARE | ACROSS | (how & LOOK_OUT ? PINK : 0) | (how & LOOK_PICKED ? LINES | WHITES : 0), c, mix(c, kDark, 205));
    }
}

void MenuLook_ClubRow(const MenuEntry *from, const MenuEntry *to, const TeamFile *club, int32_t odd)
{
    if (!club || !MenuLook_On())
        return;
    tag(from, ROW, club_rgb(club), odd & 1);
    for (int32_t i = 0; i < s_tags; i++)
        if (s_tag[i].e == from)
            s_tag[i].to = to;
}

static int32_t cut_of(int32_t h, int32_t flags) { return MenuShape_Cut(h, flags); }

/* A cup tie: its row's first entry (the V in the middle); a club NULL: one of two, still to be decided. */
void MenuLook_Tie(const MenuEntry *v, const TeamFile *a, const TeamFile *b, int32_t mine)
{
    int32_t i = 0;
    if (!MenuLook_On())
        return;
    while (i < s_ties && s_tie[i].e != v)
        i++;
    if (i == 8)
        return;
    if (i == s_ties)
        s_ties++;
    s_tie[i].e = v;
    s_tie[i].a = a ? club_rgb(a) : kCell[0];
    s_tie[i].b = b ? club_rgb(b) : kCell[0];
    s_tie[i].both = !a || !b;
    s_tie[i].mine = mine != 0;
    s_tie[i].club[0] = a;
    s_tie[i].club[1] = b;
}

static void ties_begin(void)
{
    for (int32_t i = 0; i < s_ties; i++) {
        const MenuEntry *e = s_tie[i].e;
        if (e->isInvisible)
            continue;
        const int32_t h = s_tie[i].both ? 23 : 13, cut = cut_of(h, 0), y = e->y - 7, x = e->x, l = x - 14 - cut / 2, r = x + 14 - cut / 2;
        add(x - 132, y, l + cut - (x - 132), h, 0, BARE | CUT_L | CUT_R, mix(s_tie[i].a, kWhite, 16), mix(s_tie[i].a, kBlack, 50));
        add(l, y, r + cut - l, h, 0, BARE | CUT_L | CUT_R, kDark, kDark);
        add(r, y, x + 132 + cut - r, h, 0, BARE | CUT_L | CUT_R, mix(s_tie[i].b, kWhite, 16), mix(s_tie[i].b, kBlack, 50));
        if (s_tie[i].mine) {
            add(x - 132 + cut, y - 1, 264, 1, 0, BARE | ACROSS, kGold, kGold);
            add(x - 132, y + h, 264, 1, 0, BARE | ACROSS, kGold, kGold);
        }
    }
}

/* The same with no club, as high as the row's text and a little more. */
void MenuLook_Row(const MenuEntry *from, const MenuEntry *to, int32_t odd)
{
    if (!MenuLook_On())
        return;
    tag(from, ROW, kDark, (odd & 1) | 2);
    for (int32_t i = 0; i < s_tags; i++)
        if (s_tag[i].e == from)
            s_tag[i].to = to;
}

void MenuLook_MoneyRow(const MenuEntry *from, const MenuEntry *to, int32_t odd, int32_t kind)
{
    MenuLook_Row(from, to, odd);
    for (int32_t i = 0; i < s_tags; i++)
        if (s_tag[i].e == from)
            s_tag[i].flags = (uint8_t)((odd & 1) | 2 | kind << 2);
}
void MenuLook_Money(int32_t x, int32_t y, int32_t w, int32_t h, int32_t figure, int32_t odd, int32_t kind)
{
    static const Rgb kOf[9] = { { 0, 0, 0 }, { 70, 74, 86 }, { 36, 140, 62 }, { 176, 34, 52 }, { 44, 84, 178 }, { 36, 140, 62 }, { 176, 34, 52 }, { 226, 178, 62 }, { 176, 34, 52 } };
    static const Rgb kFaint = { 170, 174, 184 };
    if (!MenuLook_On() || kind < MONEY_NONE || kind > MONEY_DEBT)
        return;
    const Rgb base = kCell[odd & 1], c = kOf[kind], strip = mix(c, kWhite, 24);
    const int32_t sum = kind == MONEY_TOTAL || kind == MONEY_LOSS, now = kind == MONEY_NEW, half = w * 45 / 100;
    const Rgb from = sum ? mix(base, c, 116) : base, to = now ? base : kind == MONEY_NONE ? mix(base, c, 150) : mix(c, kBlack, 20);
    add(x, y, 3, h, 0, BARE | FLAT, strip, strip);
    add(x + 3, y, half - 3, h, 0, BARE | FLAT, from, from);
    add(x + half, y, w - half, h, 0, BARE | ACROSS, from, to);
    if (now || kind == MONEY_DEBT) {
        add(x, y - 1, w, 1, 0, BARE | FLAT, kGold, kGold);
        add(x, y + h, w, 1, 0, BARE | FLAT, kGold, kGold);
    }
    if (now || kind == MONEY_NONE)
        add(figure, y, x + w - figure, h, 2, INK, now ? kGold : kFaint, kGold);
}

void MenuLook_ClubStrip(int32_t x, int32_t y, int32_t w, int32_t h, const TeamFile *club)
{
    if (MenuLook_On() && club)
        add(x, y, w, h, 0, BARE | ACROSS, club_rgb(club), mix(club_rgb(club), kCell[1], 236));
}

/* Any colour (0xRRGGBB) over the backdrop: `b` at its right end; slanted, one of a row of them. */
static Rgb hex(uint32_t c) { return (Rgb){ (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c }; }
void MenuLook_Fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t a, uint32_t b, int32_t slanted)
{
    if (MenuLook_On())
        add(x, y, w, h, 0, BARE | ACROSS | (slanted ? CUT_L | CUT_R : 0), hex(a), hex(b));
}
uint32_t MenuLook_Place(const PlayerFile *p) { const Rgb c = place_rgb(p, 0); return (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b; }
uint32_t MenuLook_PlaceOf(int32_t position)
{
    PlayerFile p;
    memset(&p, 0, sizeof p);
    p.positionAndFace = (uint8_t)((position & 7) << 5);
    return MenuLook_Place(&p);
}

/* Text in one of the menus' darker colours (DrawMenuText): on the charcoal in a light one. */
int32_t MenuLook_Ink(int32_t colour, Rgb *c)
{
    static const struct { uint8_t i; Rgb c; } kInks[] = {
        { 1, { 176, 180, 194 } }, { 10, { 255, 112, 112 } }, { 12, { 255, 112, 112 } }, { 14, { 84, 214, 120 } }, { 250, { 84, 214, 120 } }, { 15, { 236, 188, 74 } }, { 11, { 122, 166, 255 } }, { 13, { 150, 184, 255 } },
        { 3, { 122, 166, 255 } }, { 6, { 246, 160, 70 } }, { 5, { 246, 160, 70 } },
    };
    for (uint32_t i = 0; i < sizeof kInks / sizeof kInks[0]; i++)
        if (kInks[i].i == colour) {
            *c = kInks[i].c;
            return 1;
        }
    return 0;
}
void MenuLook_Text(int32_t x, int32_t y, int32_t w, int32_t h, int32_t colour)
{
    Rgb c;
    if (colour != 2 && MenuLook_On() && MenuLook_Ink(colour, &c))
        add(x, y, w, h, colour, INK, c, c);
}


/* No other box beside it (the career hub's three): room for a title's gold. */
static int32_t alone(const MenuEntry *e)
{
    const uint16_t n = ((const Menu *)_currentMenu)->numEntries;
    for (uint16_t i = 0; i < n; i++) {
        const MenuEntry *o = &_menuEntries[i];
        if (o != e && !o->isInvisible && o->background == ENTRY_FRAME_AND_BACK_COLOR && o->bgColor && o->y < e->y + e->dwHeight && o->y + o->dwHeight > e->y &&
            o->dwHeight >= 11 && o->x + o->dwWidth + 10 > e->x && o->x < e->x + e->dwWidth + 10)
            return 0;
    }
    return 1;
}

int32_t MenuLook_Box(const MenuEntry *e, int32_t colour)
{
    const int32_t x = e->x, y = e->y, w = e->dwWidth, h = e->dwHeight;
    const Tag *t = NULL;
    if (!MenuLook_On() || !w || !h)
        return 0;
    for (int32_t i = 0; i < s_tags; i++)
        if (s_tag[i].e == e && (s_tag[i].bg & 15) == (e->bgColor & 15))
            t = &s_tag[i];
    const Rgb c = kLook[colour & 15];
    const int32_t grey = colour == 7 || colour == 9;
    if (t && t->kind == CLUB && h < 10) {
        add(x, y, w, h, colour, ACROSS, t->c, mix(t->c, kCell[1], 236));
        return 1;
    }
    if (t && t->kind == PLAYER) {
        add(x, y, w, h, colour, ACROSS | (t->flags & LOOK_OUT ? PINK : 0) | (t->flags & LOOK_PICKED ? LINES | WHITES : 0), t->c, mix(t->c, kDark, 205));
        return 1;
    }
    if (t && t->kind == CELL) {
        const Rgb k = grey ? kCell[colour == 7] : mix(c, kDark, 90);
        add(x, y, w, h, colour, FLAT, k, k);
        return 1;
    }
    if (t && t->kind == PLAIN) {
        add(x, y, w, h, colour, FLAT, kCell[1], kCell[1]);
        return 1;
    }
    if (t && t->kind == CHIP) {
        const Rgb k = t->flags ? (Rgb){ 200, 150, 38 } : (Rgb){ 52, 55, 66 };
        add(x, y, w, h, colour, 0, mix(k, kWhite, 20), mix(k, kBlack, 40));
        return 1;
    }
    if (t && t->kind == HEAD) {
        add(x, y, w, h, colour, UNDER | FLAT, kDark, kDark);
        return 1;
    }
    /* a title: wide, at the top, and not a button */
    if (y < 48 && h >= 11 && h <= 24 && w >= 100 && !e->onSelect) {
        const Rgb k = t && t->kind == CLUB ? t->c : _gameType == CAREER ? club_rgb(&_careerTeam.team) : kLook[8];
        const int32_t cut = cut_of(h, 0);
        for (int32_t r = 0; r < h; r++) {
            const int32_t l = (h - 1 - r) * cut / h, q = r * cut / h;
            if (l) DrawMenuItemBackgroundMasked((uint16_t)x, (uint16_t)(y + r), (uint16_t)l, 1);
            if (q) DrawMenuItemBackgroundMasked((uint16_t)(x + w - q), (uint16_t)(y + r), (uint16_t)q, 1);
        }
        add(x, y, w, h, colour, CUT_L | CUT_R | (alone(e) ? SLASHES : 0), mix(k, kWhite, 22), mix(k, kBlack, 60));
        return 1;
    }
    if (h < 10 || w < 24 || ((e->content == NO_FOREGROUND && !(e->stringFlags & (1 << 13))) || e->content == ENTRY_SPRITE2 || e->content == ENTRY_SPRITE_COPY || e->content == ENTRY_FUNC2) || w < h * 2 || h > 26) {      /* a row, a little button, or a panel */
        if (h > 26)
            add(x, y, w, h, colour, 0, grey ? kCell[1] : mix(c, kDark, 60), grey ? kDark : mix(c, kDark, 160));
        else if (grey && h < 10)
            add(x, y, w, h, colour, FLAT, kCell[colour == 9], kCell[colour == 9]);
        else if (h < 10 && w >= 60)
            add(x, y, w, h, colour, ACROSS, c, mix(c, kDark, 150));
        else
            add(x, y, w, h, colour, 0, mix(c, kWhite, 28), mix(c, kBlack, 80));
        return 1;
    }
    /* a button; one whose words blink (JOB OFFERS) stays a button without them. (Left- and right-aligned text begins at its edge: that side stays straight.) */
    int32_t tight = 0;
    if (e->content == ENTRY_STRING && e->fg && e->fg != 0xFFFFFFFF) {       /* (a name as long as the box) */
        uint8_t *chars = (uint8_t *)_charTables[(e->stringFlags & STR_FLAGS_MASK) >> 4];
        tight = chars && GetTextWidth((uint8_t *)e->fg, chars) + 2 * cut_of(h, 0) + 4 > w ? TIGHT : 0;
    }
    const int32_t cut = cut_of(h, tight);
    const int32_t left = !(e->content && (e->stringFlags & 0x8000)), right = !(e->content && !(e->stringFlags & 0x8000) && (e->stringFlags & 0x4000));
    for (int32_t r = 0; r < h; r++) {
        const int32_t l = left ? (h - 1 - r) * cut / h : 0, q = right ? r * cut / h : 0;
        if (l) DrawMenuItemBackgroundMasked((uint16_t)x, (uint16_t)(y + r), (uint16_t)l, 1);
        if (q) DrawMenuItemBackgroundMasked((uint16_t)(x + w - q), (uint16_t)(y + r), (uint16_t)q, 1);
    }
    const Rgb k = t && t->kind == GOLD ? (Rgb){ 190, 142, 34 } : t && t->kind == CLUB ? t->c : c;
    add(x, y, w, h, colour, (left ? CUT_L : 0) | (right ? CUT_R : 0) | (e->isDisabled || !e->onSelect || !right ? 0 : SLASH) | tight, mix(k, kWhite, 30), mix(k, kBlack, 90));
    return 1;
}

int32_t MenuLook_Selected(const MenuEntry *e)
{
    if (!MenuLook_On())
        return 0;
    s_sel.x = e->x + _menu_draw_x_offset;
    s_sel.y = e->y;
    s_sel.w = e->dwWidth;
    s_sel.h = e->dwHeight;
    s_sel.cutL = s_sel.cutR = 0;
    for (int32_t i = 0; i < s_shapes; i++)
        if (s_shape[i].x == s_sel.x && s_shape[i].y == s_sel.y && s_shape[i].w == s_sel.w && s_shape[i].h == s_sel.h) {
            s_sel.cutL = (s_shape[i].flags & CUT_L) != 0;
            s_sel.cutR = (s_shape[i].flags & CUT_R) != 0;
            s_sel.tight = s_shape[i].flags & TIGHT;
        }
    s_sel.ms = Platform_NowMs();
    return 1;
}

/* ---- at the present ---- */

static uint8_t *s_px;
static int32_t s_w, s_h, s_fade;
static GfxTexture *s_tex;
static const uint8_t *s_fb;

static void put(int32_t x, int32_t y, Rgb c)
{
    if (x < 0 || y < 0 || x >= s_w || y >= s_h)
        return;
    uint8_t *p = s_px + ((size_t)y * (size_t)s_w + (size_t)x) * 4;
    p[0] = (uint8_t)(c.r * s_fade / 255);
    p[1] = (uint8_t)(c.g * s_fade / 255);
    p[2] = (uint8_t)(c.b * s_fade / 255);
    p[3] = 255;
}
static int32_t at(int32_t x, int32_t y)
{
    return x < 0 || y < 0 || x >= s_w || y >= s_h ? -1 : s_fb[(size_t)y * FRONTBUFFER_ROW_STRIDE_BYTES + (size_t)x];
}
/* Nothing but the backdrop there. */
static int32_t bare(int32_t x, int32_t y)
{
    return at(x, y) >= 0 && at(x, y) == _frontbufferMaskBuffer[(size_t)y * FRONTBUFFER_ROW_STRIDE_BYTES + (size_t)x];
}

static void shape_draw(const Shape *s)
{
    const int32_t cut = cut_of(s->h, s->flags);
    int32_t there = 0;
    for (int32_t r = 0; r < s->h; r++) {
        const int32_t y = s->y + r;
        const int32_t l = s->flags & CUT_L ? (s->h - 1 - r) * cut / s->h : 0, q = s->flags & CUT_R ? r * cut / s->h : 0;
        const Rgb down = mix(s->a, s->b, s->h > 1 ? (r * 4 + (s->h - 1) / 2) / (s->h - 1) * 64 : 0);
        for (int32_t c = l; c < s->w - q; c++) {
            const int32_t x = s->x + c, v = at(x, y);
            if (v < 0)
                continue;
            if (s->flags & INK) {
                if (v == s->colour && !bare(x, y))
                    put(x, y, s->a);
                continue;
            }
            if (s->flags & BARE ? !bare(x, y) : v != s->colour) {
                if (v == 8)
                    put(x, y, kInk);                    /* (the letters' shadow) */
                else if (v == 2 && (s->flags & PINK))
                    put(x, y, kPink);
                continue;
            }
            there = 1;
            if ((s->flags & SLASH) && c >= s->w - q - 2)
                put(x, y, kGold);
            else if ((s->flags & UNDER) && r == s->h - 1)
                put(x, y, kGold);
            else
                put(x, y, s->flags & FLAT ? s->a : s->flags & ACROSS ? mix(s->a, s->b, c * 256 / s->w) : down);
        }
    }
    if (!there)
        return;
    if (s->flags & SLASHES)                             /* a title's gold, either side */
        for (int32_t r = 0; r < s->h; r++)
            for (int32_t c = 0; c < 6; c++) {
                const int32_t l = s->x + (s->h - 1 - r) * cut / s->h - 8 + c, q = s->x + s->w - r * cut / s->h + 2 + c;
                if (bare(l, s->y + r))
                    put(l, s->y + r, kGold);
                if (bare(q, s->y + r))
                    put(q, s->y + r, kGold);
            }
    if (s->flags & LINES)
        for (int32_t c = 0; c < s->w; c++) {
            put(s->x + c, s->y - 1, s->flags & WHITES ? kWhite : kGold);
            put(s->x + c, s->y + s->h, s->flags & WHITES ? kWhite : kGold);
        }
    if (s->flags & WHITES)
        for (int32_t r = 0; r < s->h; r++) {
            put(s->x, s->y + r, kWhite);
            put(s->x + s->w - 1, s->y + r, kWhite);
        }
}

/* The cursor: a line round the entry, white and gold in turn. */
static void selected_draw(void)
{
    const uint64_t now = Platform_NowMs();
    if (!s_sel.ms || now - s_sel.ms > 250 || s_sel.w < 3 || s_sel.h < 3)
        return;
    const int32_t t = (int32_t)(now % 900), k = t < 450 ? t * 256 / 450 : (900 - t) * 256 / 450, cut = cut_of(s_sel.h, s_sel.tight);
    const Rgb c = mix(kWhite, kGold, k);
    int32_t wasL = 0, wasR = 0;
    for (int32_t r = 0; r < s_sel.h; r++) {
        const int32_t l = s_sel.x + (s_sel.cutL ? (s_sel.h - 1 - r) * cut / s_sel.h : 0), q = s_sel.x + s_sel.w - 1 - (s_sel.cutR ? r * cut / s_sel.h : 0);
        if (!r || r == s_sel.h - 1)
            for (int32_t x = l; x <= q; x++)
                put(x, s_sel.y + r, c);
        put(l, s_sel.y + r, c);
        put(q, s_sel.y + r, c);
        for (int32_t x = l; r && x < wasL; x++)
            put(x, s_sel.y + r, c);
        for (int32_t x = wasR; r && x > q; x--)
            put(x, s_sel.y + r - 1, c);
        wasL = l;
        wasR = q;
    }
}

static void pic_draw(int32_t x, int32_t y, int32_t w, int32_t h, int32_t colour, const uint8_t *px)
{
    for (int32_t r = 0; r < h; r++)
        for (int32_t c = 0; c < w; c++) {
            const uint8_t *p = &px[(r * w + c) * 4];
            const int32_t v = at(x + c, y + r);
            if (p[3] && v >= 0 && (v == colour || bare(x + c, y + r)))      /* (never over letters, or a box put on top) */
                put(x + c, y + r, (Rgb){ p[0], p[1], p[2] });
        }
}

/* ---- the line-up screen's pitch ----
 *
 * Shirts in the kit the side will wear and small names under them, Stuart's choice of three (24 Dec 2026). The game's own
 * picture stays in the frame, its names left out, and ours is put where the picture still shows: a box over it stays over. */


/* A shirt's middle and its top, on a pitch 115 lines deep; the players in the tactics' order. */
static const uint8_t kSpot[12][11][2] = {
    { { 66, 2 }, { 17, 31 }, { 45, 22 }, { 87, 22 }, { 115, 31 }, { 17, 62 }, { 46, 53 }, { 86, 53 }, { 115, 62 }, { 45, 91 }, { 87, 91 } },       /* 4-4-2 */
    { { 66, 2 }, { 15, 46 }, { 66, 21 }, { 94, 29 }, { 117, 46 }, { 38, 60 }, { 38, 29 }, { 66, 49 }, { 94, 60 }, { 66, 73 }, { 66, 94 } },       /* 5-4-1 */
    { { 66, 2 }, { 17, 31 }, { 45, 22 }, { 87, 22 }, { 115, 31 }, { 15, 66 }, { 66, 47 }, { 92, 58 }, { 117, 66 }, { 40, 58 }, { 66, 93 } },      /* 4-5-1 */
    { { 66, 2 }, { 15, 46 }, { 66, 21 }, { 94, 29 }, { 117, 46 }, { 24, 65 }, { 38, 29 }, { 66, 65 }, { 108, 65 }, { 45, 92 }, { 87, 92 } },      /* 5-3-2 */
    { { 66, 2 }, { 36, 29 }, { 66, 21 }, { 88, 49 }, { 96, 29 }, { 15, 60 }, { 44, 49 }, { 66, 69 }, { 117, 60 }, { 42, 93 }, { 90, 93 } },       /* 3-5-2 */
    { { 66, 2 }, { 17, 31 }, { 45, 22 }, { 87, 22 }, { 115, 31 }, { 24, 58 }, { 66, 53 }, { 100, 84 }, { 108, 58 }, { 32, 84 }, { 66, 93 } },     /* 4-3-3 */
    { { 66, 2 }, { 17, 31 }, { 45, 22 }, { 87, 22 }, { 115, 31 }, { 15, 78 }, { 45, 55 }, { 87, 55 }, { 117, 78 }, { 45, 93 }, { 87, 93 } },      /* 4-2-4 */
    { { 66, 2 }, { 36, 29 }, { 66, 21 }, { 45, 53 }, { 96, 29 }, { 15, 62 }, { 87, 53 }, { 100, 84 }, { 117, 62 }, { 32, 84 }, { 66, 93 } },      /* 3-4-3 */
    { { 66, 2 }, { 20, 32 }, { 66, 20 }, { 66, 38 }, { 112, 32 }, { 15, 66 }, { 45, 58 }, { 87, 58 }, { 117, 66 }, { 45, 92 }, { 87, 92 } },      /* SWEEP */
    { { 66, 2 }, { 15, 46 }, { 66, 21 }, { 94, 29 }, { 117, 46 }, { 26, 85 }, { 38, 29 }, { 87, 62 }, { 106, 85 }, { 45, 62 }, { 66, 93 } },      /* 5-2-3 */
    { { 66, 2 }, { 36, 29 }, { 66, 21 }, { 45, 51 }, { 96, 29 }, { 15, 80 }, { 87, 51 }, { 66, 71 }, { 117, 80 }, { 44, 93 }, { 88, 93 } },       /* ATTACK */
    { { 66, 2 }, { 38, 39 }, { 47, 21 }, { 85, 21 }, { 94, 39 }, { 13, 31 }, { 45, 58 }, { 87, 58 }, { 119, 31 }, { 66, 77 }, { 66, 95 } },       /* DEFEND */
};

/* 3 x 5 letters: width, then the rows. */
static const struct { char c; uint8_t w, row[5]; } kSmall[] = {
    { 'A', 3, { 2, 5, 7, 5, 5 } }, { 'B', 3, { 6, 5, 6, 5, 6 } }, { 'C', 3, { 3, 4, 4, 4, 3 } }, { 'D', 3, { 6, 5, 5, 5, 6 } }, { 'E', 3, { 7, 4, 6, 4, 7 } }, { 'F', 3, { 7, 4, 6, 4, 4 } },
    { 'G', 3, { 3, 4, 5, 5, 3 } }, { 'H', 3, { 5, 5, 7, 5, 5 } }, { 'I', 1, { 1, 1, 1, 1, 1 } }, { 'J', 3, { 1, 1, 1, 5, 2 } }, { 'K', 3, { 5, 5, 6, 5, 5 } }, { 'L', 3, { 4, 4, 4, 4, 7 } },
    { 'O', 3, { 2, 5, 5, 5, 2 } }, { 'P', 3, { 6, 5, 6, 4, 4 } }, { 'Q', 3, { 2, 5, 5, 6, 3 } }, { 'R', 3, { 6, 5, 6, 5, 5 } }, { 'S', 3, { 3, 4, 2, 1, 6 } }, { 'T', 3, { 7, 2, 2, 2, 2 } },
    { 'U', 3, { 5, 5, 5, 5, 7 } }, { 'V', 3, { 5, 5, 5, 5, 2 } }, { 'X', 3, { 5, 5, 2, 5, 5 } }, { 'Y', 3, { 5, 5, 2, 2, 2 } }, { 'Z', 3, { 7, 1, 2, 4, 7 } }, { '1', 2, { 1, 3, 1, 1, 1 } },
    { '2', 3, { 6, 1, 2, 4, 7 } }, { '3', 3, { 6, 1, 2, 1, 6 } }, { '4', 3, { 5, 5, 7, 1, 1 } }, { '5', 3, { 7, 4, 6, 1, 6 } }, { '6', 3, { 3, 4, 6, 5, 2 } }, { '7', 3, { 7, 1, 2, 4, 4 } },
    { '8', 3, { 2, 5, 2, 5, 2 } }, { '9', 3, { 2, 5, 3, 1, 6 } }, { '0', 3, { 2, 5, 5, 5, 2 } }, { '\'', 1, { 1, 1, 0, 0, 0 } }, { '.', 1, { 0, 0, 0, 0, 1 } }, { '-', 3, { 0, 0, 7, 0, 0 } },
    { ' ', 3, { 0, 0, 0, 0, 0 } }, { 'M', 5, { 17, 27, 21, 17, 17 } }, { 'N', 4, { 9, 13, 11, 9, 9 } }, { 'W', 5, { 17, 17, 21, 27, 17 } }
};
static int32_t small_glyph(char c)
{
    for (uint32_t i = 0; i < sizeof kSmall / sizeof kSmall[0]; i++)
        if (kSmall[i].c == c)
            return (int32_t)i;
    return -1;
}
static void pitch_put(int32_t x, int32_t y, Rgb c)
{
    if (x >= 0 && y >= 0 && x < PITCH_W && y < PITCH_H)
        s_line.px[y][x] = c;
}
static void small_text(int32_t x, int32_t y, const char *s, Rgb c)
{
    for (; *s; s++) {
        const int32_t g = small_glyph(*s);
        for (int32_t r = 0; r < 5 && g >= 0; r++)
            for (int32_t k = 0; k < kSmall[g].w; k++)
                if (kSmall[g].row[r] >> (kSmall[g].w - 1 - k) & 1)
                    pitch_put(x + k, y + r, c);
        x += g >= 0 ? kSmall[g].w + 1 : 3;
    }
}
static int32_t small_width(const char *s)
{
    int32_t w = -1;
    for (; *s; s++)
        w += small_glyph(*s) >= 0 ? kSmall[small_glyph(*s)].w + 1 : 3;
    return w > 0 ? w : 0;
}

static void shirt_put(int32_t x, int32_t y, uint8_t type, Rgb one, Rgb two)
{
    static const char *const kShirt[SHIRT_H] = { "..bbb.bbb..", ".ssbbbbbss.", "sssbbbbbsss", "sssbbbbbsss", "ss.bbbbb.ss", "...bbbbb...", "...bbbbb...", "...bbbbb...", "...bbbbb..." };
    /* (seen on the grass: a dark shirt, or a green one, in a pale line) */
    const int32_t dim = (light(one) + (type ? light(two) : light(one))) / 2, green = one.g > one.r + 40 && one.g > one.b + 30;
    const Rgb edge = dim < 96 || (green && dim < 130 && !type) ? (Rgb){ 226, 228, 232 } : (Rgb){ 14, 22, 14 };
    for (int32_t r = -1; r <= SHIRT_H; r++)
        for (int32_t c = -1; c <= SHIRT_W; c++) {
#define THERE(i, j) ((i) >= 0 && (i) < SHIRT_W && (j) >= 0 && (j) < SHIRT_H && kShirt[j][i] != '.')
            if (THERE(c, r)) {
                const int32_t sleeve = kShirt[r][c] == 's';
                int32_t second;
                if (KitPattern_Ext(type) == KIT_CHECKS)
                    second = (c / 2 + r / 2) & 1;
                else if (KitPattern_Base(type) == 2 && !KitPattern_Ext(type))
                    second = c / 2 & 1;
                else if (KitPattern_Base(type) == 3 && !KitPattern_Ext(type))
                    second = (r / 2) & 1;
                else
                    second = KitDesign_Second(type, c - 3, r, 5, SHIRT_H, !sleeve ? 0 : r == 4 ? KIT_CUFF : KIT_SLEEVE);
                const Rgb k = second ? two : one;
                pitch_put(x + c, y + r, c > 7 ? mix(k, kBlack, 44) : k);
            } else if (THERE(c - 1, r) || THERE(c + 1, r) || THERE(c, r - 1) || THERE(c, r + 1))
                pitch_put(x + c, y + r, edge);
        }
}

static void line_build(int32_t h)
{
    extern void Uniform_Shown(TeamFileEx *left, TeamFileEx *right, int32_t leftIsTop, int32_t side, KitLook *out);
    static const Rgb kGrass[2] = { { 62, 122, 40 }, { 51, 107, 33 } }, kPaint = { 150, 184, 134 }, kKeeper = { 238, 196, 40 }, kShadow = { 8, 14, 8 };
    KitLook kit;
    uint32_t seed = 3;
    for (int32_t y = 0; y < PITCH_H; y++)
        for (int32_t x = 0; x < PITCH_W; x++) {
            Rgb c = kGrass[y / 10 & 1];
            seed = seed * 1664525u + 1013904223u;
            const int32_t n = (seed >> 24) % 6;
            s_line.px[y][x] = n == 0 ? mix(c, kWhite, 5) : n == 1 ? mix(c, kBlack, 9) : c;
        }
    for (int32_t x = 2; x < PITCH_W - 2; x++)
        pitch_put(x, 2, kPaint), pitch_put(x, h - 3, kPaint), pitch_put(x, h / 2, kPaint);
    for (int32_t y = 2; y < h - 2; y++)
        pitch_put(2, y, kPaint), pitch_put(PITCH_W - 3, y, kPaint);
    for (int32_t t = 0; t < 2; t++) {
#define END(y) (t ? h - 1 - (y) : (y))
        for (int32_t x = 34; x <= 97; x++)
            pitch_put(x, END(20), kPaint);
        for (int32_t x = 49; x <= 82; x++)
            pitch_put(x, END(8), kPaint);
        for (int32_t y = 2; y <= 20; y++)
            pitch_put(34, END(y), kPaint), pitch_put(97, END(y), kPaint);
        for (int32_t y = 2; y <= 8; y++)
            pitch_put(49, END(y), kPaint), pitch_put(82, END(y), kPaint);
        static const uint8_t arc[10] = { 6, 6, 6, 5, 5, 5, 4, 3, 2, 1 };       /* (its depth from the middle out) */
        for (int32_t x = 0; x < 10; x++)
            for (int32_t d = x < 9 ? arc[x + 1] + (arc[x + 1] < arc[x]) : 1; d <= arc[x]; d++)
                pitch_put(65 - x, END(20 + d), kPaint), pitch_put(66 + x, END(20 + d), kPaint);
    }
    for (int32_t y = -15; y <= 15; y++)
        for (int32_t x = -15; x <= 15; x++)
            if (x * x + y * y <= 15 * 15 + 7 && x * x + y * y > 14 * 14 + 7)
                pitch_put(PITCH_W / 2 + x, h / 2 + y, kPaint);
    Uniform_Shown(s_line.left, s_line.right, s_line.leftIsTop, s_line.side, &kit);
    const Rgb one = kit_rgb(kit.stripes), two = kit_rgb(kit.basic);
    const uint8_t (*spot)[2] = kSpot[s_line.formation >= 0 && s_line.formation < 12 ? s_line.formation : 0];
    for (int32_t i = 0; i < 11; i++)
        shirt_put(spot[i][0] - SHIRT_W / 2, spot[i][1] * h / 115, i ? kit.type : 0, i ? one : kKeeper, i ? two : kKeeper);
    for (int32_t i = 0; i < 11; i++) {
        const int32_t w = small_width(s_line.name[i]), y = spot[i][1] * h / 115 + SHIRT_H + 2;
        int32_t x = spot[i][0] - w / 2;
        x = x < 2 ? 2 : x > PITCH_W - 3 - w ? PITCH_W - 3 - w : x;
        for (int32_t d = 1; d < 4; d++)                         /* (their shadow) */
            small_text(x + (d & 1), y + (d >> 1), s_line.name[i], kShadow);
        small_text(x, y, s_line.name[i], (Rgb){ 250, 250, 250 });
    }
}

void MenuLook_LineUp(const MenuEntry *pitch, TeamFileEx *left, TeamFileEx *right, int32_t leftIsTop, int32_t side, int32_t formation, const char names[11][16])
{
    s_line.e = MenuLook_On() ? pitch : NULL;
    s_line.menu = (MenuEntryFn)((const Menu *)_currentMenu)->onInit;
    s_line.left = left;
    s_line.right = right;
    s_line.leftIsTop = leftIsTop;
    s_line.side = side;
    s_line.formation = formation;
    s_line.stale = 1;
    s_line.going = 0;
    memcpy(s_line.name, names, sizeof s_line.name);
}
void MenuLook_Chip(const MenuEntry *e, int32_t chosen) { tag(e, CHIP, kDark, chosen != 0); }

static void line_draw(void)
{
    const MenuEntry *e = s_line.e;
    extern int32_t ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);
    const uint8_t *pix;
    int32_t stride, w, h;
    if (!e || (!s_line.going && (s_line.menu != (MenuEntryFn)((const Menu *)_currentMenu)->onInit || e->isInvisible || e->fgWord != 225)) || !ModApi_SpritePixels(225, &pix, &stride, &w, &h))
        return;
    if (h > PITCH_H)
        h = PITCH_H;
    if (w > PITCH_W)
        w = PITCH_W;
    int32_t full = h;
    for (; h > 60; h--) {                       /* (the PC's picture: ten lines of nothing at its foot) */
        int32_t any = 0;
        for (int32_t x = 0; x < w && !any; x++)
            any = pix[(h - 1) * stride + x] != 0;
        if (any)
            break;
    }
    if (!s_line.going) {
        s_line.x = e->x;
        s_line.y = e->y;
        if (s_line.stale)
            line_build(h);
        s_line.stale = 0;
    }
    const int32_t x0 = s_line.x + _menu_draw_x_offset, y0 = s_line.y;
    if (s_hd) {                                 /* (in HD: where it shows is left to it, if most of it does) */
        extern void Uniform_Shown(TeamFileEx *left, TeamFileEx *right, int32_t leftIsTop, int32_t side, KitLook *out);
        int32_t shows = 0;
        for (int32_t pass = 0; pass < 2; pass++) {
            for (int32_t y = 0; y < h; y++)
                for (int32_t x = 0; x < w; x++) {
                    const uint8_t p = pix[y * stride + x];
                    if (!(p ? at(x0 + x, y0 + y) == p : bare(x0 + x, y0 + y)))
                        continue;
                    if (!pass)
                        shows++;
                    else if (x0 + x >= 0 && x0 + x < s_w && y0 + y >= 0 && y0 + y < s_h)
                        s_px[((size_t)(y0 + y) * (size_t)s_w + (size_t)(x0 + x)) * 4 + 3] = 0;
                }
            if (shows * 3 < w * h)
                break;
        }
        if (shows * 3 >= w * h) {
            KitLook kit;
            const uint8_t (*spot)[2] = kSpot[s_line.formation >= 0 && s_line.formation < 12 ? s_line.formation : 0];
            Uniform_Shown(s_line.left, s_line.right, s_line.leftIsTop, s_line.side, &kit);
            s_hd->pitch.up = 1;
            s_hd->pitch.x = x0, s_hd->pitch.y = y0, s_hd->pitch.w = w, s_hd->pitch.h = h;
            for (int32_t i = 0; i < 11; i++) {
                s_hd->pitch.man[i][0] = spot[i][0];
                s_hd->pitch.man[i][1] = (int16_t)(spot[i][1] * h / 115);
            }
            s_hd->pitch.name = s_line.name;
            s_hd->pitch.type = kit.type;
            s_hd->pitch.one = kit_rgb(kit.stripes);
            s_hd->pitch.two = kit_rgb(kit.basic);
            s_hd->pitch.keeper = (Rgb){ 238, 196, 40 };
            return;
        }
    }
    for (int32_t y = 0; y < full && y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            const uint8_t p = pix[y * stride + x];
            if (p ? at(x0 + x, y0 + y) == p : bare(x0 + x, y0 + y))
                put(x0 + x, y0 + y, s_line.px[y][x]);
        }
    for (int32_t x = -1; x <= w; x++)
        for (int32_t t = 0; t < 2; t++)
            if (bare(x0 + x, t ? y0 + h : y0 - 1))
                put(x0 + x, t ? y0 + h : y0 - 1, (Rgb){ 60, 62, 70 });
    for (int32_t y = 0; y < h; y++)
        for (int32_t t = 0; t < 2; t++)
            if (bare(t ? x0 + w : x0 - 1, y0 + y))
                put(t ? x0 + w : x0 - 1, y0 + y, (Rgb){ 60, 62, 70 });
}

/* A competition's title: its country's flag, or the trophy, either side of its name. */
static void contest_draw(void)
{
    const MenuEntry *e = s_contest.e;
    extern void *_countriesTable[];
    if (!e || s_contest.since == s_draws /* (its menu is not up yet) */ || s_contest.menu != (MenuEntryFn)((const Menu *)_currentMenu)->onInit || e->isInvisible || e->content != ENTRY_STRING || !e->fg || e->fg == 0xFFFFFFFF)
        return;
    uint8_t *chars = (uint8_t *)_charTables[(e->stringFlags & STR_FLAGS_MASK) >> 4];
    const Flag *f = NULL;
    if (s_contest.country >= 0) {
        const uint8_t *n = s_contest.country < 100 ? (const uint8_t *)_countriesTable[s_contest.country] : NULL;
        char name[18];
        snprintf(name, sizeof name, "%.17s", n ? (const char *)n + 1 : "");
        if (!(f = flag_of((uint8_t)s_contest.country, name)))
            return;
    }
    const int32_t low = e->dwHeight < TITLE_H, w = f ? low ? TIE_W : TITLE_W : 12, h = f ? low ? TIE_H : TITLE_H : 12;
    const int32_t half = chars ? GetTextWidth((uint8_t *)e->fg, chars) / 2 : 0, mid = e->x + _menu_draw_x_offset + e->dwWidth / 2;
    if (!chars || half + 7 + w > e->dwWidth / 2 - cut_of(e->dwHeight, 0) || h > e->dwHeight)
        return;                                 /* (a name with no room beside it) */
    const uint8_t *px = f ? low ? f->tie : f->title : trophy();
    const int32_t y = e->y + (e->dwHeight - h) / 2 + !f;
    pic_draw(mid - half - 7 - w, y, w, h, e->bgColor & 15, px);
    pic_draw(mid + half + 7, y, w, h, e->bgColor & 15, px);
}

static void pics_draw(void)
{
    for (int32_t i = 0; i < s_pics; i++)
        pic_draw(s_pic[i].x, s_pic[i].y, s_pic[i].w, s_pic[i].h, s_pic[i].colour, s_pic[i].px);
    contest_draw();
    for (int32_t i = 0; MenuLook_Contested() && i < s_ties; i++) {      /* (a tie's: at the outer end of each name's bar) */
        const MenuEntry *e = s_tie[i].e;
        const int32_t x = e->x + _menu_draw_x_offset, y = e->y - 7 + ((s_tie[i].both ? 23 : 13) - TIE_H) / 2;
        const Flag *a = e->isInvisible ? NULL : club_flag(s_tie[i].club[0]), *b = e->isInvisible ? NULL : club_flag(s_tie[i].club[1]);
        if (a)
            pic_draw(x - 124, y, TIE_W, TIE_H, -1, a->tie);
        if (b)
            pic_draw(x + 124 - TIE_W, y, TIE_W, TIE_H, -1, b->tie);
    }
}

static void pictures(void)
{
    line_draw();
    pics_draw();
}

static void menus_present(void)
{
    uint8_t g, b, white;
    int32_t w, h;
    if (!MenuLook_On() || (!s_shapes && !s_sel.ms && !HdMenus_On()) || !(s_fb = Platform_FrameShown()))
        return;
    ModApi_ScreenSize(&w, &h);
    if (!s_px || s_w != w || s_h != h) {
        free(s_px);
        if (s_tex)
            Gfx_DestroyTexture(s_tex);
        s_px = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
        s_tex = s_px ? Gfx_CreateTexture(w, h, 0) : NULL;
        s_w = w;
        s_h = h;
    }
    if (!s_px || !s_tex)
        return;
    Platform_PaletteRgb(2, &white, &g, &b);             /* (white as it is now: the menus fade) */
    s_fade = white;
    memset(s_px, 0, (size_t)w * (size_t)h * 4);
    const int32_t hd = HdMenus_On();
    HdMenu m = { .shape = s_shape, .shapes = s_shapes, .px = s_px, .w = w, .h = h, .fade = s_fade, .frame = s_fb, .asBefore = shape_draw, .pictures = pictures };
    if (hd) {
        const uint64_t now = Platform_NowMs();
        const int32_t t = (int32_t)(now % 900);
        m.cursor.up = s_sel.ms && now - s_sel.ms <= 250 && s_sel.w >= 3 && s_sel.h >= 3;
        m.cursor.x = s_sel.x, m.cursor.y = s_sel.y, m.cursor.w = s_sel.w, m.cursor.h = s_sel.h;
        m.cursor.cutL = s_sel.cutL, m.cursor.cutR = s_sel.cutR, m.cursor.tight = s_sel.tight;
        m.cursor.c = mix(kWhite, kGold, t < 450 ? t * 256 / 450 : (900 - t) * 256 / 450);
        s_hd = &m;
        HdMenus_Under(&m);
        s_hd = NULL;
    } else {
        for (int32_t pass = 0; pass < 4; pass++)
            for (int32_t i = 0; i < s_shapes; i++)
                if (MenuShape_Pass(&s_shape[i]) == pass)
                    shape_draw(&s_shape[i]);
        pictures();
        selected_draw();
    }
    Gfx_UpdateTexture(s_tex, s_px, w * 4);
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    Gfx_DrawTexture(s_tex, NULL, NULL);
    if (hd) {
        HdMenus_Over(&m);
        HdLineUp_Draw();
    }
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

/* The whole menu is drawn again: from before its own drawing (onDraw), which comes ahead of its entries' (menuDrawBegin). */
static int32_t s_begun;
void MenuLook_Begin(void) { s_shapes = s_pics = 0; s_begun = 1; HdMenus_Begin(); }

static void draw_begin(void)
{
    s_draws++;
    if (!s_begun) {
        s_shapes = s_pics = 0;
        HdMenus_Begin();
    }
    s_begun = 0;
    if (s_line.going)
        s_line.e = NULL;
    s_line.stale = 1;                   /* (another kit chosen, perhaps) */
    ties_begin();
    for (int32_t i = 0; i < s_tags; i++) {
        const MenuEntry *e = s_tag[i].e, *to = s_tag[i].to;
        if (s_tag[i].kind != ROW || !to || e->isInvisible)
            continue;
        const int32_t h = e->dwHeight ? e->dwHeight : 8;
        if (s_tag[i].flags >> 2) {
            MenuLook_Money(e->x - 4, e->y - 2, to->x + to->dwWidth + 8 - e->x, h + 4, to->x, s_tag[i].flags & 1, s_tag[i].flags >> 2);
            continue;
        }
        if (s_tag[i].flags & 2) {
            add(e->x - 4, e->y - 2, to->x + to->dwWidth + 8 - e->x, h + 4, 0, BARE | FLAT, kCell[s_tag[i].flags & 1], kCell[s_tag[i].flags & 1]);
            continue;
        }
        add(e->x - 3, e->y, to->x + to->dwWidth + 3 - (e->x - 3), h, 0, BARE | FLAT, kCell[s_tag[i].flags & 1], kCell[s_tag[i].flags & 1]);
        add(e->x - 4, e->y, 154, h, 0, BARE | ACROSS, s_tag[i].c, mix(s_tag[i].c, kCell[1], 236));
    }
}

const ModDef ModDef_tvmenus = {
    .slug = SLUG,
    .menuDrawBegin = draw_begin,
    .frameUnder = menus_present,
};

#endif /* SWOS_SDL_BUILD */
