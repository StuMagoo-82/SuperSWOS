/* super_pitches.h -- what SuperSWOS Pitches (src/mod_superpitches.c) tells the other mods. SDL.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS. */
#ifndef SUPER_PITCHES_H
#define SUPER_PITCHES_H
#include <stdint.h>

/* The ground being played on as it looks (super_ground.h GROUND_*), -1 the game's own pitches. */
int32_t SuperPitches_Ground(void);
/* Whether it snows there: the country the first team plays for. */
int32_t SuperPitches_SnowCountry(void);
/* The match being played, or the one a replay watched afterwards is of: a number from its teams and its pitch. */
uint32_t SuperMatch_Key(void);
/* What it had, kept for its replays (the last 64 matches): its weather (mod_superweather.c), and whether it snows there. */
void     SuperMatch_Keep(int32_t weather);
int32_t  SuperMatch_Kept(int32_t *weather, int32_t *snows);     /* 1 when it is known */
/* The colour of the pitch's palette entry `index` at a place in the world; 0 when it is not the ground's. */
int32_t SuperPitches_At(uint8_t index, int32_t x, int32_t y, uint8_t rgb[3]);
/* The orange ball's colour at a pixel of a frame, where the frame shows `index`; 0 when it is not the ball. */
int32_t SuperPitches_BallAt(const uint8_t *frame, int32_t x, int32_t y, uint8_t index, uint8_t rgb[3]);
#endif
