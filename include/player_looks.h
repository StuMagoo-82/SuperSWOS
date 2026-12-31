/*
 * player_looks.h -- the players' looks of the SWOS 96/97 Mod: receding hairline, shaved head and
 * white hair (src/player_looks.c; the Mod's tools/blond.py, bald.c, shavedart.py; docs/WORLD_2026_27.md
 * §6l). Drawing only: nothing here is match state.
 *
 * A look is in the player record's byte 25 (PlayerFile.playerName[22], the name's terminator when it
 * has the full 22 letters, so a look needs a shorter name), as the Mod keeps it in its team files and
 * CUSTOMS.EDT: bit 0 bald (alone: receding), bit 1 shaved (with bit 0), bit 2 white hair (bit 0
 * wins). Bits 3..7 are kept as they are.
 */
#ifndef PLAYER_LOOKS_H
#define PLAYER_LOOKS_H

#include "swos_types.h"
#include "player_face3.h"

struct PlayerFile;
struct PlayerInfo;
struct TeamGame;
struct Sprite;
struct SpriteGraphics;

enum { LOOK_NONE = 0, LOOK_RECEDING = 1, LOOK_SHAVED = 2, LOOK_WHITE = 3, LOOK_COUNT = 4,
       LOOK_BLOND = 4, LOOK_TAIL, LOOK_LONG, LOOK_BLOND_TAIL, LOOK_BLOND_LONG,       /* (SuperSWOS's: player_hair.h) */
       LOOK_BROWN, LOOK_BROWN_TAIL, LOOK_BROWN_LONG, LOOK_FAIR, LOOK_FAIR_TAIL, LOOK_FAIR_LONG,        /* (fair: a dark face's) */
       LOOK_WHITE_TAIL, LOOK_WHITE_LONG, LOOK_AFRO, LOOK_AFRO_BROWN, LOOK_AFRO_FAIR, LOOK_AFRO_BLOND, LOOK_AFRO_WHITE,
       LOOK_FAMOUS,        /* dreadlocks, tight curls, loose curls, a mullet, curtains: five colours (HAIR_BLACK ..) of each. In HD alone; */
       LOOK_ALL = LOOK_FAMOUS + 25 };      /* elsewhere the nearest of those before (PlayerHair_Nearest) */

#define LOOKS_BIT_BALD    1
#define LOOKS_BIT_SHAVED  2
#define LOOKS_BIT_WHITE   4
#define LOOKS_BITS        (LOOKS_BIT_BALD | LOOKS_BIT_SHAVED | LOOKS_BIT_WHITE)

/* A player record's look (LOOK_*): its byte 25 (a world's data, a custom team); the original
 * 1996-97 files hold none. */
int32_t PlayerLooks_Of(const struct PlayerFile *pf);
/* The look written into the record (LOOK_NONE clears it); 0 when the name is 22 letters long. */
int32_t PlayerLooks_Set(struct PlayerFile *pf, int32_t look);
/* Can the record hold a look (a name shorter than 22 letters)? */
int32_t PlayerLooks_Room(const struct PlayerFile *pf);
/* Byte 25 as the Mod writes it, for a look (LOOK_*). */
uint8_t PlayerLooks_Bits(int32_t look);
int32_t PlayerLooks_FromBits(uint8_t bits);
/* What of byte 25 a custom team keeps: the look, or the whole of what SuperSWOS's editor chose (player_hair.h). */
uint8_t PlayerLooks_KeptBits(uint8_t bits);
const char *PlayerLooks_Name(int32_t look);   /* "receding", "shaved", "white", "" */

/* The face icon of the menus for a face (0..3) and a look: the look's own when it has one. */
int16_t PlayerLooks_MenuIcon(uint16_t face, int32_t look);
int16_t PlayerLooks_PlayerMenuIcon(const struct PlayerFile *pf);

/* ---- a match ---- */

/* InitInGamePlayer: the look of a player of _topTeamInGame / _bottomTeamInGame (by his file index). */
void PlayerLooks_NotePlayer(const struct PlayerInfo *pi, const struct PlayerFile *pf);
/* The look of a player of a match's team. */
int32_t PlayerLooks_InMatch(const struct TeamGame *team, const struct PlayerInfo *pi);

/* ConvertColorsAndTextSprites: the teams' raw first sets copied before they are recoloured; after a
 * team's sets are, its look sets made from the copy with its colour table (team 0 / 1). */
void PlayerLooks_CopySets(void);
void PlayerLooks_ConvertSets(int32_t team, uint16_t *colorTable);

/* The picture a player sprite is drawn with: its look's frame, else the one it has. Its image
 * index the same way (what a replay records). The sprite itself is never changed. */
const struct SpriteGraphics *PlayerLooks_Graphics(const struct Sprite *s, const struct SpriteGraphics *g);
/* A team's (0, 1) set of 101 frames a player of his record is drawn from: the first image. */
int32_t PlayerLooks_FirstImage(int32_t team, const struct PlayerFile *pf);
int16_t PlayerLooks_Image(const struct Sprite *s, int16_t image);

/* The line-up screen's little players (StadiumPlayerSpritesBeforeDraw): the look's colours in the
 * table, and its sprite (receding: a copy without the top of the hair). */
uint16_t PlayerLooks_LittlePlayer(int32_t look, uint16_t srcSprite, uint16_t *colTable);

/* ---- the sprite table's slots (SDL: a match's looks; the Amiga draws none, docs §6l) ---- */
#define LOOKS_VARIANTS        6                   /* (look - 1) * 2 + dark */
#define LOOKS_SPRITE_FIRST    FACE3_SPRITES_END
#define LOOKS_MENU_ICON_FIRST (LOOKS_SPRITE_FIRST + 2 * LOOKS_VARIANTS * 101)
#define LOOKS_LITTLE_FIRST    (LOOKS_MENU_ICON_FIRST + LOOKS_VARIANTS)
#define LOOKS_LITTLE_SLOTS    8
/* SuperSWOS's hair and skins (player_hair.h): every hair in the four skins, a team after the other; their icons */
#define HAIR_SPRITE_FIRST     (LOOKS_LITTLE_FIRST + LOOKS_LITTLE_SLOTS)
#define HAIR_VARIANTS         88                  /* LOOK_FAMOUS * HAIR_SKINS */
#define HAIR_FIRST_VARIANTS   36                  /* (beta 26's and 27's: a replay holds their images, which stay; the rest come after) */
#define HAIR_SECOND_VARIANTS  68                  /* (beta 28's to 1.1's; the afros after them) */
#define HAIR_ICON_FIRST       (HAIR_SPRITE_FIRST + 2 * HAIR_FIRST_VARIANTS * 101)
#define HAIR_MORE_FIRST       (HAIR_ICON_FIRST + HAIR_SECOND_VARIANTS)
#define HAIR_THIRD_FIRST      (HAIR_MORE_FIRST + 2 * (HAIR_SECOND_VARIANTS - HAIR_FIRST_VARIANTS) * 101)
#define HAIR_THIRD_ICONS      (HAIR_THIRD_FIRST + 2 * (HAIR_VARIANTS - HAIR_SECOND_VARIANTS) * 101)
/* The styles from LOOK_FAMOUS on: a set of images for each one on the pitch, given out as it is first drawn. A replay holds
 * neither these nor a slot, but whose it is: HAIR_REPLAY_FIRST + (team, look, skin, frame) -- PlayerLooks_ToReplay, _FromReplay. */
#define HAIR_POOL_FIRST       (HAIR_THIRD_ICONS + HAIR_VARIANTS - HAIR_SECOND_VARIANTS)
#define HAIR_POOL             20
#define HAIR_REPLAY_FIRST     40000
#define LOOKS_SPRITES_END     (HAIR_POOL_FIRST + 2 * HAIR_POOL * 101)
/* A variant's (hair * HAIR_SKINS + skin) first image, for a team (0, 1), and its icon. */
#define HAIR_IMAGE(t, v)      ((v) < HAIR_FIRST_VARIANTS ? HAIR_SPRITE_FIRST + ((t) * HAIR_FIRST_VARIANTS + (v)) * 101 \
                               : (v) < HAIR_SECOND_VARIANTS \
                               ? HAIR_MORE_FIRST + ((t) * (HAIR_SECOND_VARIANTS - HAIR_FIRST_VARIANTS) + (v) - HAIR_FIRST_VARIANTS) * 101 \
                               : HAIR_THIRD_FIRST + ((t) * (HAIR_VARIANTS - HAIR_SECOND_VARIANTS) + (v) - HAIR_SECOND_VARIANTS) * 101)
#define HAIR_ICON(v)          ((v) < HAIR_SECOND_VARIANTS ? HAIR_ICON_FIRST + (v) : HAIR_THIRD_ICONS + (v) - HAIR_SECOND_VARIANTS)
int32_t HairPool_Variant(int32_t image, int32_t *frame);
uint16_t PlayerLooks_ToReplay(int16_t image);
uint16_t PlayerLooks_FromReplay(uint16_t image);
/* The variant and the frame (0..100) an image of those is, -1 any other. */
static inline int32_t HairImage_Variant(int32_t image, int32_t *frame)
{
    int32_t first, from, n;
    if (image >= HAIR_SPRITE_FIRST && image < HAIR_ICON_FIRST)
        first = HAIR_SPRITE_FIRST, from = 0, n = HAIR_FIRST_VARIANTS;
    else if (image >= HAIR_MORE_FIRST && image < HAIR_THIRD_FIRST)
        first = HAIR_MORE_FIRST, from = HAIR_FIRST_VARIANTS, n = HAIR_SECOND_VARIANTS - HAIR_FIRST_VARIANTS;
    else if (image >= HAIR_THIRD_FIRST && image < HAIR_THIRD_ICONS)
        first = HAIR_THIRD_FIRST, from = HAIR_SECOND_VARIANTS, n = HAIR_VARIANTS - HAIR_SECOND_VARIANTS;
    else
        return HairPool_Variant(image, frame);
    if (frame)
        *frame = (image - first) % 101;
    return from + (image - first) / 101 % n;
}

#ifdef SWOS_SDL_BUILD
#define LOOKS_ICON_FIRST      LOOKS_MENU_ICON_FIRST
#define SPRITE_TABLE_SLOTS    LOOKS_SPRITES_END
#else                                             /* (the Amiga: the six face icons only) */
#define LOOKS_ICON_FIRST      FACE3_SPRITES_END
#define SPRITE_TABLE_SLOTS    (FACE3_SPRITES_END + LOOKS_VARIANTS)
#endif

/* ---- Marco's shaved heads (src/player_looks_art.c, scripts/gen_shaved_art.py) ---- */
#define LOOKS_ART_HEADS  83
#define LOOKS_ART_FRAMES 101
typedef struct {
    int8_t ry, rx, h, w;
    int8_t cells[8][12];                    /* raw colour, -1 keep; 13 the skull tone */
} LooksArtHead;
extern const LooksArtHead g_looksArtLight[LOOKS_ART_HEADS], g_looksArtDark[LOOKS_ART_HEADS];
extern const uint8_t g_looksArtFrames[LOOKS_ART_FRAMES][3];
extern const uint8_t g_looksArtIcons[2][8][16];

#endif
