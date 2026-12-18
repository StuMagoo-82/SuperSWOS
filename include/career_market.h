#ifndef CAREER_MARKET_H
#define CAREER_MARKET_H
/* career_market.c -- SuperSWOS's rules for the manager's own transfers, with the living career on: when he may buy
 * (transfer windows), no season's quota, and a squad that never falls under 16 or without a goalkeeper. With it off
 * every one of these answers as the game always did. */
#include <stdint.h>

int32_t CareerMarket_Week(void);            /* the calendar's key now: the month (January 0) times 8 and an eighth of
                                             * it a step; 96 more in the season's second year */
int32_t TransferWindow_On(void);            /* windows apply: a club career in World 2026-27 */
int32_t TransferWindow_Open(void);          /* 1: he may buy (always where none apply) */
const char *TransferWindow_Status(void);    /* "TRANSFER WINDOW OPEN - CLOSES IN 5 WEEKS" */
int32_t TransferWindow_Between(int32_t from, int32_t to, const char *what[3]);  /* opens, closes: how many */
void    TransferWindow_ClosedMemo(void);    /* said: closed, and when it opens */
void    CareerMarket_Memo(char *line1, char *line2);    /* a memo of two lines; "%b" his club */

int32_t CareerMarket_Free(void);            /* no quota: room in the career's player pool is the one limit */
uint16_t CareerMarket_Room(void);
/* Would this deal leave 16 players, one a goalkeeper? Out: his own places; in: `from`'s. -1 none. */
int32_t CareerMarket_SquadLeft(int32_t outA, int32_t outB, uint16_t from, int32_t inA, int32_t inB);
void    CareerMarket_SquadMemo(void);
#endif
