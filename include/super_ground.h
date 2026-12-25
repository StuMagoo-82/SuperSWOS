/* super_ground.h -- SuperSWOS Pitches' ground (src/super_ground.c): the picture alone, no game in it.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS. */
#ifndef SUPER_GROUND_H
#define SUPER_GROUND_H
#include <stdint.h>

enum { GROUND_W = 672, GROUND_H = 880 };        /* the whole map: 42 x 55 cells of 16 */
/* the game's seven, in its order, and the frosty one a frozen pitch is where it never snows */
enum { GROUND_WINTER, GROUND_MUDDY, GROUND_WET, GROUND_SOFT, GROUND_NORMAL, GROUND_DRY, GROUND_HARD, GROUND_FROSTY, GROUNDS };
/* what a pixel of the game's pitch is, the lines' soft edges and the goals' shadows included */
enum { TONE_NONE, TONE_LIGHT, TONE_MID, TONE_DARK, TONE_BRIGHT, TONE_LINE, TONE_LINE2, TONE_SHADE, TONE_SHADE2, TONE_SHADE3, TONES };

typedef struct { uint8_t r, g, b, a; } GroundPx;
extern GroundPx g_groundCover[GROUND_H][GROUND_W];      /* what lies on the grass there, and how thick */

/* A club's pitch through its season: how worn, how much has been sown again, the winter's colour (each 0..1), how it is mown,
 * and whose it is (its bad places). `on` 0: the ground alone, as new. */
typedef struct { int32_t on; float wear, grow, cold; int32_t cut; uint32_t club; } GroundSeason;
enum { CUT_BANDS, CUT_CHECKS, CUT_RINGS, CUT_STRIPES };
void SuperGround_Season(const GroundSeason *season);    /* what the next SuperGround_Make makes */

void SuperGround_Make(int32_t ground, uint32_t seed, int32_t boards);  /* boards: 0 the training pitch, none round it */
void SuperGround_Colour(int32_t ground, int32_t tone, int32_t x, int32_t y, uint8_t rgb[3]);
#endif
