/* menu_look.h -- TV Menus (src/mod_menus.c, bin/mods/tvmenus): what the screens tell it. Copyright (C) 2026 Stu Magoo Games;
 * GPL-3.0-or-later. Everything here does nothing with the mod off, and off SDL. */
#ifndef MENU_LOOK_H
#define MENU_LOOK_H

#include <stdint.h>
#include "menu_system.h"
#include "game_types.h"

enum { LOOK_BENCH = 1, LOOK_OUT = 2, LOOK_PICKED = 4 };
enum { LOOK_GOLD = 0xE2B23E, LOOK_CHARCOAL = 0x24252A, LOOK_LIGHTER = 0x363840, LOOK_DARK = 0x16171B, LOOK_UP = 0x46C878, LOOK_DOWN = 0xDC3C46,
       LOOK_BLUE = 0x5A8CF0, LOOK_GREY = 0x787E8E };

#ifdef SWOS_SDL_BUILD
int32_t MenuLook_On(void);
/* An entry's box is filled (DrawMenuItem): remembered, and its corners cut. 1: no frame of the game's round it. */
int32_t MenuLook_Box(const MenuEntry *e, int32_t colour);
int32_t MenuLook_Selected(const MenuEntry *e);              /* 1: the cursor's frame is drawn here */
void MenuLook_Erased(int32_t x, int32_t y, int32_t w, int32_t h);
void MenuLook_NewMenu(void);
void MenuLook_Begin(void);
/* What the entry's box is, until told otherwise (it holds only while the entry keeps the colour it has now). */
void MenuLook_Club(const MenuEntry *e, const TeamFile *club, int32_t mine);
void MenuLook_Player(const MenuEntry *e, const PlayerFile *p, int32_t how);
/* Two sides' names in the colours of the shirts they wear (TeamColors_Worn's bytes), told apart when they are alike. */
void MenuLook_Sides(const MenuEntry *a, const uint8_t *kitA, const MenuEntry *b, const uint8_t *kitB);
void MenuLook_SideColours(const uint8_t *kitA, const uint8_t *kitB, uint8_t rgb[2][3]);
void MenuLook_KitColour(uint8_t colour, uint8_t rgb[3]);
int32_t MenuLook_FlagOf(const TeamFile *club, uint8_t *out);            /* its flag, 20 x 14, R, G, B, A; 0 none */
const uint8_t *MenuLook_Trophy(void);                       /* the little cup, 12 x 12 */
/* A competition's title: the country of all its clubs, whose flag stands either side of its name, or -1 more than one's (a cup
 * of cups: a trophy). MenuLook_Contested: 1 the latter, and the clubs then have their flags. */
void MenuLook_Contest(const MenuEntry *title, int32_t country);
int32_t MenuLook_Contested(void);
void MenuLook_ClubFlag(const MenuEntry *e, const TeamFile *club);       /* at the right end of its name's box, drawn already */
void MenuLook_Heading(const MenuEntry *e);                  /* a group's heading: charcoal */
void MenuLook_Cell(const MenuEntry *e);                     /* one of a table's */
void MenuLook_Plain(const MenuEntry *e);                    /* a dark one, whatever its colour */
void MenuLook_Head(const MenuEntry *e);                     /* a table's heading */
void MenuLook_Gold(const MenuEntry *e);
/* The dark strip behind a row, or (player) his position's colour, over the backdrop alone. */
void MenuLook_Strip(int32_t x, int32_t y, int32_t w, int32_t h, int32_t odd, int32_t mine);
void MenuLook_PlayerStrip(int32_t x, int32_t y, int32_t w, int32_t h, const PlayerFile *p, int32_t how);
/* A row with no boxes, from one entry to another, in the club's colour: said once, as the screen is made ready. */
void MenuLook_ClubRow(const MenuEntry *from, const MenuEntry *to, const TeamFile *club, int32_t odd);
void MenuLook_Tie(const MenuEntry *v, const TeamFile *a, const TeamFile *b, int32_t mine);
void MenuLook_Row(const MenuEntry *from, const MenuEntry *to, int32_t odd);
/* A row of accounts, by what it is: its colour comes in towards its figure (Stuart's mock-up, 24 Dec 2026). MONEY_ROW: `sum`'s
 * own, in, out or nothing. The second for a row drawn from an onDraw, its box given and its figure's from `figure` on. */
enum { MONEY_NONE = 1, MONEY_IN, MONEY_OUT, MONEY_HELD, MONEY_TOTAL, MONEY_LOSS, MONEY_NEW, MONEY_DEBT };
#define MONEY_ROW(sum) ((sum) > 0 ? MONEY_IN : (sum) < 0 ? MONEY_OUT : MONEY_NONE)
void MenuLook_MoneyRow(const MenuEntry *from, const MenuEntry *to, int32_t odd, int32_t kind);
void MenuLook_Money(int32_t x, int32_t y, int32_t w, int32_t h, int32_t figure, int32_t odd, int32_t kind);
void MenuLook_ClubStrip(int32_t x, int32_t y, int32_t w, int32_t h, const TeamFile *club);
/* Any colours (0xRRGGBB, from left to right) over the backdrop; slanted or not. MenuLook_Place: a position's. */
void MenuLook_Fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t a, uint32_t b, int32_t slanted);
uint32_t MenuLook_Place(const PlayerFile *p);
uint32_t MenuLook_PlaceOf(int32_t position);
void MenuLook_Text(int32_t x, int32_t y, int32_t w, int32_t h, int32_t colour);
/* The line-up screen's pitch (its picture's entry): grass, and each player's shirt in the kit he will wear, by formation
 * (0 to 11, _sidePitchSurnamePositionsTable's). MenuLook_Chip: a formation's button; the chosen one gold. */
void MenuLook_LineUp(const MenuEntry *pitch, TeamFileEx *left, TeamFileEx *right, int32_t leftIsTop, int32_t side, int32_t formation, const char names[11][16]);
void MenuLook_Chip(const MenuEntry *e, int32_t chosen);
#else
#define MenuLook_LineUp(p, l, r, t, s, f, n) ((void)0)
#define MenuLook_Chip(e, c) ((void)0)
#define MenuLook_Fill(x, y, w, h, a, b, s) ((void)0)
#define MenuLook_Place(p) 0
#define MenuLook_PlaceOf(p) 0
#define MenuLook_Tie(v, a, b, m) ((void)0)
#define MenuLook_Row(a, b, o) ((void)0)
#define MONEY_ROW(sum) 0
#define MenuLook_MoneyRow(a, b, o, k) ((void)0)
#define MenuLook_Money(x, y, w, h, f, o, k) ((void)0)
#define MenuLook_ClubRow(a, b, c, o) ((void)0)
#define MenuLook_ClubStrip(x, y, w, h, c) ((void)0)
#define MenuLook_On() 0
#define MenuLook_Club(e, c, m) ((void)0)
#define MenuLook_Player(e, p, h) ((void)0)
#define MenuLook_Cell(e) ((void)0)
#define MenuLook_Contest(e, c) ((void)0)
#define MenuLook_Contested() 0
#define MenuLook_ClubFlag(e, c) ((void)0)
#define MenuLook_Heading(e) ((void)0)
#define MenuLook_Sides(a, k, b, l) ((void)0)
#define MenuLook_Plain(e) ((void)0)
#define MenuLook_Head(e) ((void)0)
#define MenuLook_Gold(e) ((void)0)
#define MenuLook_Strip(x, y, w, h, o, m) ((void)0)
#define MenuLook_PlayerStrip(x, y, w, h, p, o) ((void)0)
#endif

#endif
