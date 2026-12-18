#ifndef INTERNATIONALS_H
#define INTERNATIONALS_H
/* internationals.c -- SuperSWOS's international football for World 2026-27, with the living career on: the ranking,
 * the qualifying of every confederation, the European Championship, the World Cup and the continental cups, played
 * every season whoever the manager works for. A national coach plays his own part of it in the game's competitions.
 * With the living career off, or in another world, none of it runs and the game's own cycle stands. */
#include <stdint.h>

enum { NATIONS = 211 };
typedef struct { const char *name; uint8_t file, conf; int32_t points; } NationFirst;
extern const NationFirst kNationFirst[NATIONS];

struct ModJsonWriter;
int32_t Nations_On(void);                   /* 1: this season is its own */
void    Nations_CareerNew(uint32_t seed);
void    Nations_Reset(void);
void    Nations_SeasonStart(uint16_t coach);    /* (coach: a national coach's team, 0xFFFF none) */
int32_t Nations_PickList(void);             /* the coach's competitions this season, filled; 0: not ours */
void    Nations_Refill(void);               /* a loaded career: the same competitions' records again */
void    Nations_Result(uint8_t comp, uint16_t team1, uint16_t team2, int32_t goals1, int32_t goals2, int32_t won, int32_t tie);
int32_t Nations_LeagueEnded(void);          /* the coach's group is over: 1 when his play-off is in slot 4 */
int32_t Nations_Outcome(uint16_t *worldCupIn, uint16_t *worldCupOut, uint16_t *euroIn, uint16_t *euroOut);
void    Nations_Step(void);                 /* the main screen: the other groups played up to now */
int32_t Nations_Memo(char *title, char *text, int32_t cap);     /* 1: something to tell the coach */
void    Nations_SeasonOver(void);
int32_t Nations_Save(char *hex, int32_t cap);   /* the bytes written; hex NULL: how many it needs */
void    Nations_Load(const char *hex, int32_t n, uint32_t seed);

/* The pages (bin/mods/livingcareer/data_json/menus/livingcareer/nationsMenu.json) */
int32_t Nations_HasPages(void);             /* (this world has them, whenever the career began) */
void    Nations_PageOpen(void);
void    Nations_PageTab(int32_t tab);
void    Nations_PageTurn(int32_t by);
int32_t Nations_PageMore(int32_t by);
int32_t Nations_PageNow(void);
void    Nations_PageDraw(int32_t x, int32_t y);

/* living_career.c: a news line; a national team's strength (the mean of its 16's OVERALL x 5) and name */
void    LivingCareer_Say(int32_t good, const char *text);
int32_t LivingCareer_Nation(uint16_t team, char name[18]);
int32_t LivingCareer_FindNation(int32_t file, const char *name);    /* its ordinal, -1 none */
/* world_playoff.c: a national coach's play-off of four (two semi-finals, a final) into slot 4 */
void    WorldPlayoff_BuildNations(const uint16_t team[4]);
#endif
