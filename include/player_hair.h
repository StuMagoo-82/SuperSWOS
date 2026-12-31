/*
 * player_hair.h -- SuperSWOS's hairstyles and its light brown skin (src/player_hair.c, player_hair_shapes.c): real
 * players by name, and the team editor's own. With the Living Career mod on, offline; drawing only, as the looks
 * (player_looks.h) they stand beside: nothing here is match state.
 *
 * In a player's record they are byte 25's bits above the looks' three: 3..5 the hair (0 none of these), 6 the skin
 * (with a dark face), 7 chosen by hand in the team editor -- no list of ours changes him.
 */
#ifndef PLAYER_HAIR_H
#define PLAYER_HAIR_H

#include "swos_types.h"
#include "player_looks.h"

struct PlayerFile;
struct PlayerInfo;
struct TeamGame;

/* ---- the shapes, frame by frame (player_hair_shapes.c) ---- */
enum { HAIR_FRAME_W = 16, HAIR_FRAME_H = 24, HAIR_FRAMES = 101 };
enum { HAIR_TAIL = 1, HAIR_LONG = 2, HAIR_BIG = 3 };
/* How a frame shows his head: b from behind, f, r, l, d e half left / right, u v away and half left / right, x falling. */
int32_t PlayerHair_View(int32_t frame);
enum { HAIR_RAW_SHINE = 16 };                           /* a raw colour of our own: a glint in the hair */
/* A shape over a raw frame of nl rows. shift: the columns it was moved right by for room. 0, or how many pixels had no
 * room (a test's). */
int32_t PlayerHair_Shape(uint8_t *px, int32_t nl, int32_t frame, int32_t shape, int32_t *shift);

/* ---- who has what ---- */
#define HAIR_SHIFT      3
#define HAIR_BITS       (7 << HAIR_SHIFT)               /* LOOK_BLOND.. less LOOK_BLOND - 1; HAIR_MORE: LOOK_BROWN + the looks' three bits */
#define HAIR_MORE       6
#define HAIR_AFROS      7                               /* an afro: the looks' three bits its colour (HAIR_BLACK..) */
#define HAIR_BROWN_BIT  0x40
#define HAIR_HAND_BIT   0x80

int32_t PlayerHair_On(void);
/* The names' lists count for a player as he is in this world (not online, not another season's teams). */
int32_t PlayerHair_ListsApply(void);
/* A record's hair (a LOOK_*, LOOK_NONE when neither it nor our list says) and its light brown skin. */
int32_t PlayerHair_Of(const struct PlayerFile *pf);
int32_t PlayerHair_Brown(const struct PlayerFile *pf);
int32_t PlayerHair_ByHand(const struct PlayerFile *pf);
/* A look's two halves. (A light face 1's black hair is fair; shaved and receding heads have no colour of their own.) */
enum { HAIR_SHORT, HAIR_PONYTAIL, HAIR_LONGER, HAIR_AFRO, HAIR_SHAVED, HAIR_RECEDING, HAIR_DREADS, HAIR_CURLS, HAIR_CURLY, HAIR_MULLET, HAIR_CURTAINS, HAIR_STYLES };
#define HAIR_COLOURED(style) ((style) != HAIR_SHAVED && (style) != HAIR_RECEDING)
/* A look the game's own sprites have: itself, or for a style of HD's alone the nearest, in its colour. */
int32_t PlayerHair_Nearest(int32_t look);
const char *PlayerHair_StyleName(int32_t style);
enum { HAIR_BLACK, HAIR_CBROWN, HAIR_FAIR, HAIR_BLOND, HAIR_WHITE, HAIR_COLOURS };
int32_t PlayerHair_Style(int32_t look);
int32_t PlayerHair_Colour(int32_t look, int32_t face);
/* The team editor: the next skin (light, light brown, dark), the next style, the next colour. */
void    PlayerHair_NextColour(struct PlayerFile *pf);
void    PlayerHair_NextSkin(struct PlayerFile *pf);
void    PlayerHair_NextHair(struct PlayerFile *pf);
void    PlayerHair_Keep(const struct PlayerFile *from, struct PlayerFile *to);

/* ---- drawing ---- */
#define HAIR_SKINS      4                               /* faces 0, 1, 2; 3 the light brown */
#define HAIR_BROWN      3
/* A raw colour table with a skin of HAIR_SKINS; the match's own colours beyond the sixteen (`style` a LOOK_*). */
void    PlayerHair_SkinTable(int32_t skin, uint16_t *table);
void    PlayerHair_Colours(int32_t style, int32_t skin, uint16_t *table /* [17], SkinTable done */);
int32_t PlayerHair_InMatchBrown(const struct TeamGame *team, const struct PlayerInfo *pi);
/* A goalkeeper's sprites: his light brown over the dark face's table. */
void    PlayerHair_KeeperTable(const struct TeamGame *team, uint16_t *table);
/* A menu face icon (8 x 8, 16 wide) of a face, reshaped and coloured. */
void    PlayerHair_Icon(uint8_t *px, int32_t nl, int32_t style, int32_t skin);
void    PlayerHair_LittleTable(int32_t style, int32_t brown, uint16_t *table);
/* A raw frame's colours (1..HAIR_RAW_SHINE) with a hair and a skin, red green blue, as in a match. */
void    PlayerHair_Rgb(int32_t style, int32_t skin, uint8_t out[HAIR_RAW_SHINE + 1][3]);
void    PlayerLooks_OnFrame(uint8_t *px, int32_t nl, int32_t f, int32_t look, int32_t skin, int32_t *shift);
/* The skin's colour in the menus, for the editor's swatch. */
uint8_t PlayerHair_MenuSkin(const struct PlayerFile *pf);
enum { HAIR_MENU_FIRST = 226, HAIR_MENU_LAST = 248 };   /* (five hair colours, then look_preview.c's) */
void    PlayerHair_MenuColours(void);
uint8_t PlayerHair_MenuHair(const struct PlayerFile *pf);       /* 0: none to choose */

#endif
