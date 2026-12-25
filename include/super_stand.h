/* super_stand.h -- the home team's name on the strip between the stand's rows (src/super_stand.c, a part of SuperSWOS
 * Pitches). SDL. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS. */
#ifndef SUPER_STAND_H
#define SUPER_STAND_H
#include <stdint.h>

enum { STAND_TEXT = 48 };
typedef struct { char text[STAND_TEXT]; uint8_t band[3], ink[3], star[3]; } StandSign;   /* text "": none */

/* The two colours of a side's kit as a sign: the darker the band, the lighter the letters, white where they are too alike. */
void    SuperStand_Colours(StandSign *s, const uint8_t shirt[3], const uint8_t other[3]);
/* Made for the pitch as it is loaded now; 0 when it has no such strip (the training pitch, another's stadium). */
int32_t SuperStand_Make(const StandSign *s);
/* The pitch's palette entry `index` at a place in the world: 1 and its colour where the sign is. */
int32_t SuperStand_At(uint8_t index, int32_t x, int32_t y, uint8_t rgb[3]);
/* The world's rows it has, *from to *to (not in); 0 none. */
int32_t SuperStand_Rows(int32_t *from, int32_t *to);
#endif
