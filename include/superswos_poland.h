#ifndef SUPERSWOS_POLAND_H
#define SUPERSWOS_POLAND_H
/* superswos_poland.h -- Poland's 1 Liga and 2 Liga in World 2026-27 (src/superswos_poland.c). By Stu Magoo Games,
 * GPL-3.0-or-later. A career has them or not from its first day: a club's global number, which a save is full of, depends
 * on how many clubs the countries before it have. So a new career does (the career mode on), and one begun before them, or
 * with the career mode off, plays on with Poland's eighteen. */
#include "league_groups.h"
#include "league_playoffs.h"
#include "world_cups.h"

#define POLAND_LEAGUE_ID 68

int32_t SuperPoland_On(void);
void    SuperPoland_Set(int32_t on);        /* the menus' start, a new career, a loaded one's */
int32_t SuperPoland_Wanted(void);           /* a new career's: the world, the mod and the file are there */
/* the world's tables with Poland's in them (world_baked.c), theirs as they are when it has none */
const LeaguePlayoffs *SuperPoland_Playoffs(const LeaguePlayoffs *all, int32_t *count);
const WorldCup       *SuperPoland_Cups(const WorldCup *all, int32_t count);
const LeagueGroups   *SuperPoland_CupClubs(uint16_t country, const LeagueGroups *otherwise);
/* a country's team file just read: the lower leagues' clubs after its own (text may move) */
char   *SuperPoland_Teams(int32_t country, char *text, int32_t *len);
#endif
