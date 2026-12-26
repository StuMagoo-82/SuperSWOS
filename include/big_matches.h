/* big_matches.h -- Big Matches (src/mod_bigmatches.c, bin/mods/bigmatches): the screen before a match and the cup won.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS. */
#ifndef BIG_MATCHES_H
#define BIG_MATCHES_H

#include <stdint.h>
#include "game_types.h"

#ifdef SWOS_SDL_BUILD
int32_t BigMatches_Final(void);         /* the match is a cup's only final */
int32_t BigMatches_WonNow(void);        /* at the final whistle: the side (0 the top team, 1 the bottom) that has just won a
                                         * cup final, the title or promotion, one a player's; -1 none */
int32_t BigMatches_LineUps(void);       /* the line-ups screen made ready (menus.c): 1 it is drawn here */
int32_t BigMatches_Hold(int32_t frames);        /* how long it stays */
int32_t BigMatches_Skip(void);          /* 1: a press, on to the match */
void    BigMatches_Over(void);
void    BigMatches_Result(const TeamFileEx *a, const TeamFileEx *b, uint16_t ga, uint16_t gb);  /* a career's, played or not */
void    BigMatches_CupDecided(const TeamFileEx *a, const TeamFileEx *b, int32_t played, uint16_t winner);
void    BigMatches_Hub(void);           /* a career's match day is over, its other results in */
#else
#define BigMatches_LineUps() 0
#define BigMatches_Hold(n) (n)
#define BigMatches_Skip() 0
#define BigMatches_Over() ((void)0)
#define BigMatches_Result(a, b, x, y) ((void)0)
#define BigMatches_CupDecided(a, b, p, w) ((void)0)
#define BigMatches_Hub() ((void)0)
#endif

#endif
