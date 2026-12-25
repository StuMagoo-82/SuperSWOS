/*
 * player_skin.h -- the right face for real players whom a world's data, or our own stars to be, draw wrong
 * (src/player_skin.c; SuperSWOS). Drawing only: no record and no save is changed.
 */
#ifndef PLAYER_SKIN_H
#define PLAYER_SKIN_H

#include "swos_types.h"

struct PlayerFile;

/* A player's face as he is drawn (0 light, 1 light and fair, 2 dark, 3 dark and blond). */
uint16_t PlayerSkin_Face(const struct PlayerFile *pf);

#endif
