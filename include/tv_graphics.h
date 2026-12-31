/* tv_graphics.h -- TV Graphics (src/mod_tv.c, bin/mods/tvgraphics): the bench's lists in the broadcast's style. bench_subs.c says
 * what is on them, mod_tv.c draws. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later. */
#ifndef TV_GRAPHICS_H
#define TV_GRAPHICS_H

#include <stdint.h>
#include "game_types.h"

enum { TVB_ONE, TVB_SUBSTITUTION, TVB_SWAP, TVB_SQUAD, TVB_FORMATION };

typedef struct {
    const PlayerInfo *p;
    const Sprite     *s;            /* his cards and knock in this match; NULL a substitute's */
    uint8_t           selected, picked, marked, going;     /* going: on his way off */
} TvBenchRow;

typedef struct {
    int32_t           what, x;      /* the list's left edge on the screen */
    const TeamGame   *team;
    TvBenchRow        row[13];
    int32_t           rows;
    const PlayerInfo *on, *off;     /* the substitution's two, as far as they are chosen */
    char              onInfo[48], offInfo[48];
    const char       *name[18];     /* the formations */
    int32_t           left;         /* the substitutions left, -1 not said */
    const PlayerInfo *pair[5][2];   /* those chosen, one after another: on, off */
    int32_t           pairs;
    int32_t           keeper;       /* a keeper has the ball: no substitutions now */
    int32_t           names, at;    /* .. the one the cursor is on; TVB_SWAP: 1 its FORMATION row */
} TvBench;

int32_t TvGraphics_On(void);
void    TvGraphics_Caption(const char *title);              /* over the match, this frame */
/* Two lines of news over the match, this frame, in HD. 0: not in HD, and the caller draws them. */
int32_t TvGraphics_Notice(const char *what, const char *more);
void    TvGraphics_Bench(const TvBench *b);

#endif
