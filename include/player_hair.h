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
enum { HAIR_TAIL = 1, HAIR_LONG = 2 };
enum { HAIR_RAW_SHINE = 16 };                           /* a raw colour of our own: a glint in the hair */
/* A shape over a raw frame of nl rows. shift: the columns it was moved right by for room. 0, or how many pixels had no
 * room (a test's). */
int32_t PlayerHair_Shape(uint8_t *px, int32_t nl, int32_t frame, int32_t shape, int32_t *shift);

/* ---- who has what ---- */
#define HAIR_SHIFT      3
#define HAIR_BITS       (7 << HAIR_SHIFT)               /* LOOK_BLOND.. less LOOK_BLOND - 1 */
#define HAIR_BROWN_BIT  0x40
#define HAIR_HAND_BIT   0x80

int32_t PlayerHair_On(void);
/* The names' lists count for a player as he is in this world (not online, not another season's teams). */
int32_t PlayerHair_ListsApply(void);
/* A record's hair (a LOOK_*, LOOK_NONE when neither it nor our list says) and its light brown skin. */
int32_t PlayerHair_Of(const struct PlayerFile *pf);
int32_t PlayerHair_Brown(const struct PlayerFile *pf);
int32_t PlayerHair_ByHand(const struct PlayerFile *pf);
/* The team editor: the next skin (light, light brown, dark), the next hair. */
void    PlayerHair_NextSkin(struct PlayerFile *pf);
void    PlayerHair_NextHair(struct PlayerFile *pf);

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
/* The skin's colour in the menus, for the editor's swatch. */
uint8_t PlayerHair_MenuSkin(const struct PlayerFile *pf);

#endif
