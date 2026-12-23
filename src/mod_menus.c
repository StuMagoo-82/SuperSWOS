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
#include "team_colors.h"
#include "text_render.h"
#include "display.h"
#include "gfx.h"
#include "platform_sdl.h"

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

typedef struct { uint8_t r, g, b; } Rgb;
static const Rgb kCell[2] = { { 54, 56, 64 }, { 36, 37, 42 } }, kDark = { 22, 23, 27 }, kGold = { 226, 178, 62 }, kWhite = { 250, 250, 250 },
                 kBlack = { 0, 0, 0 }, kInk = { 12, 12, 14 }, kPink = { 255, 150, 150 };
/* the menus' sixteen colours */
static const Rgb kLook[16] = {
    { 22, 23, 27 },   { 112, 116, 130 }, { 200, 204, 214 }, { 44, 66, 132 },  { 122, 62, 24 },  { 200, 98, 20 }, { 226, 130, 30 }, { 74, 78, 92 },
    { 34, 58, 124 },  { 52, 55, 66 },    { 176, 30, 42 },   { 32, 66, 176 },  { 140, 24, 44 },  { 72, 118, 214 }, { 30, 122, 58 }, { 206, 154, 20 },
};
static const Rgb kPlace[4] = { { 206, 134, 12 }, { 32, 92, 200 }, { 24, 138, 70 }, { 196, 40, 48 } };   /* G D M A */

enum { NONE, CLUB, PLAYER, CELL, HEAD, GOLD, PLAIN, ROW };          /* a tag's kind */
enum { CUT_L = 1, CUT_R = 2, SLASH = 4, ACROSS = 8, LINES = 16, WHITES = 32, SLASHES = 64, PINK = 128, FLAT = 256, UNDER = 512, BARE = 1024, TIGHT = 2048, INK = 4096 };

typedef struct { const MenuEntry *e, *to; uint16_t bg; uint8_t kind, flags; Rgb c; } Tag;
typedef struct { int16_t x, y, w, h; uint16_t flags; uint8_t colour; Rgb a, b; } Shape;
enum { TAGS = 160, SHAPES = 900 };
static Tag   s_tag[TAGS];
static Shape s_shape[SHAPES];
static int32_t s_tags, s_shapes, s_ties;
static struct { const MenuEntry *e; Rgb a, b; uint8_t both, mine; } s_tie[8];      /* a cup's ties (MenuLook_Tie) */
static struct { int32_t x, y, w, h, cutL, cutR, tight; uint64_t ms; } s_sel;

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
static Rgb club_rgb(const TeamFile *t)
{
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
void MenuLook_Cell(const MenuEntry *e) { tag(e, CELL, kDark, 0); }
void MenuLook_Plain(const MenuEntry *e) { tag(e, PLAIN, kDark, 0); }
void MenuLook_Head(const MenuEntry *e) { tag(e, HEAD, kDark, 0); }
void MenuLook_Gold(const MenuEntry *e) { tag(e, GOLD, kGold, 0); }

void MenuLook_NewMenu(void)
{
    s_ties = 0;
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

static int32_t cut_of(int32_t h, int32_t flags) { return flags & TIGHT ? 2 : h * 2 / 5; }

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
void MenuLook_Text(int32_t x, int32_t y, int32_t w, int32_t h, int32_t colour)
{
    static const struct { uint8_t i; Rgb c; } kInks[] = {
        { 1, { 176, 180, 194 } }, { 10, { 255, 112, 112 } }, { 12, { 255, 112, 112 } }, { 14, { 84, 214, 120 } }, { 250, { 84, 214, 120 } }, { 15, { 236, 188, 74 } }, { 11, { 122, 166, 255 } }, { 13, { 150, 184, 255 } },
        { 3, { 122, 166, 255 } }, { 6, { 246, 160, 70 } }, { 5, { 246, 160, 70 } },
    };
    if (colour == 2 || !MenuLook_On())
        return;
    for (uint32_t i = 0; i < sizeof kInks / sizeof kInks[0]; i++)
        if (kInks[i].i == colour)
            add(x, y, w, h, colour, INK, kInks[i].c, kInks[i].c);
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
    if (h < 10 || w < 24 || (e->content == NO_FOREGROUND || e->content == ENTRY_SPRITE2 || e->content == ENTRY_SPRITE_COPY || e->content == ENTRY_FUNC2) || w < h * 2 || h > 26) {      /* a row, a little button, or a panel */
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
    /* a button. (Left- and right-aligned text begins at its edge: that side stays straight.) */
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

static void menus_present(void)
{
    uint8_t g, b, white;
    int32_t w, h;
    if (!MenuLook_On() || (!s_shapes && !s_sel.ms) || !(s_fb = Platform_FrameShown()))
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
    for (int32_t pass = 0; pass < 4; pass++)            /* (the rows' strips, the names' on them, the boxes, the letters) */
        for (int32_t i = 0; i < s_shapes; i++)
            if ((s_shape[i].flags & INK ? 3 : !(s_shape[i].flags & BARE) ? 2 : s_shape[i].flags & FLAT ? 0 : 1) == pass)
                shape_draw(&s_shape[i]);
    selected_draw();
    Gfx_UpdateTexture(s_tex, s_px, w * 4);
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    Gfx_DrawTexture(s_tex, NULL, NULL);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

/* The whole menu is drawn again: from before its own drawing (onDraw), which comes ahead of its entries' (menuDrawBegin). */
static int32_t s_begun;
void MenuLook_Begin(void) { s_shapes = 0; s_begun = 1; }

static void draw_begin(void)
{
    if (!s_begun)
        s_shapes = 0;
    s_begun = 0;
    ties_begin();
    for (int32_t i = 0; i < s_tags; i++) {
        const MenuEntry *e = s_tag[i].e, *to = s_tag[i].to;
        if (s_tag[i].kind != ROW || !to || e->isInvisible)
            continue;
        const int32_t h = e->dwHeight ? e->dwHeight : 8;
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
