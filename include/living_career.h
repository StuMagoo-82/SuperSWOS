/*
 * living_career.h -- LIVING CAREER (src/living_career.c; the mod "livingcareer"): World 2026-27
 * careers whose players age, grow, fade and retire. The engine's few calls into it; each does
 * nothing while the mod is off, outside a career, or in another world.
 */
#ifndef LIVING_CAREER_H
#define LIVING_CAREER_H

#include "game_types.h"

#if defined(SWOS_SDL_BUILD) && SWOS_WORLDS
/* Changes whenever a team record read before is out of date (a season, a load, leaving a career). */
uint32_t LivingCareer_Generation(void);
/* A team file just read, as shipped: `file` its number, or a world pool's (LC_POOL_FILE + its
 * place in World_TeamPools). Its clubs' squads become the career's. */
#define LC_POOL_FILE 256
void LivingCareer_TeamFile(int32_t file, uint8_t *teamFileBuffer);
/* A club's players 17.. just read (squad_extras.c); wage: "wage_price" (-1 his price, -2 not one
 * of the club's own squad players). How many there are now. */
int32_t LivingCareer_Extras(uint16_t team, PlayerFile *players, int8_t *wage, int32_t n);
/* The foreign market's list just read. */
void LivingCareer_MarketPool(PoolPlayer *pool, int32_t count);
int32_t LivingCareer_On(void);                  /* 1: a career of it is being played */
void LivingCareer_Reset(void);                  /* a new career is being chosen */
void LivingCareer_SeasonOver(void);             /* the season is over: everyone is a year older */
/* The career club's player at `slot` in the match just over: 2 started, 1 came on, 0 neither. */
void LivingCareer_Appearance(uint16_t slot, int32_t kind);
/* A squad screen's player card (docs: living_career.c): a click at x, y of the menu's picture, 1 when
 * on a player's head; the row's card asked for; a menu frame: 1 when a card was shown. */
int32_t LivingCareer_Click(int32_t x, int32_t y);
void LivingCareer_AskCard(int32_t row);
int32_t LivingCareer_MenuFrame(void);
/* The squad screen's YOUTH TEAM button (entry 65): shown on the managed club's own, or not. */
void LivingCareer_SquadMenuInit(void);
int32_t LivingCareer_SquadEnd(int32_t end);     /* where a squad row's strip ends (TV Menus) */
/* The career's main screen: 1 while it is laid out the mod's way; laid out (ContestMenuOnReturn's end). */
int32_t LivingCareer_Hub(void);
/* The transfer market (living_career.c): a week of an open window gone by; bids for the manager's
 * players, 1 when made here (from any country) and not the game's way; 1 for a computer club's player the
 * market lists should not offer (roll: a random number). */
void LivingCareer_Week(void);
int32_t LivingCareer_Bids(void);
int32_t LivingCareer_NotForSale(uint16_t team, uint16_t slot, uint16_t roll);
void LivingCareer_HubInit(void);
/* The club's money (living_career.c): 1 while its rules count; what the game's sums ask of them. */
int32_t LivingCareer_Econ(void);
int32_t LivingCareer_EconWagePct(void);
int32_t LivingCareer_EconGatePct(void);
int32_t LivingCareer_SponsorCap(void);
int32_t LivingCareer_LeagueMoney(int32_t euros);                /* the payments of a season's start */
int32_t LivingCareer_BoardMoney(int32_t base, int32_t all);
void    LivingCareer_SeasonMoney(void);         /* a season's finances set up */
int32_t LivingCareer_MoneyWeek(void);           /* a money week: what comes in */
int32_t LivingCareer_SackedForMoney(void);      /* after a match */
int32_t LivingCareer_SigningBan(void);
void    LivingCareer_UefaIn(int32_t euros);
void    LivingCareer_ClassicStart(void);        /* a new classic career: its world, before the club is taken */
int32_t LivingCareer_Classic(void);             /* 1: a living career in 96/97 */
int32_t LivingCareer_MovedAlready(uint16_t team, uint16_t slot);   /* 1 (and he is told): moved this season */
int32_t LivingCareer_Barred(uint16_t team, uint16_t slot, int32_t own);   /* 1 (and he is told): the Iron Curtain */
int32_t LivingCareer_SearchOn(void);            /* 1: TRANSFER MARKET shows PLAYER SEARCH */
void    LivingCareer_BusinessInit(void);        /* CLUB BUSINESS laid out */
/* Job offers and the manager's reputation (living_career.c, near its end): 1 when the offers were made here, not the
 * game's way -- after a match; a season over; sacked or resigned. Then its lines on the screens. */
int32_t LivingCareer_JobsWeek(void);
int32_t LivingCareer_JobsSeason(void);
int32_t LivingCareer_JobsOut(void);
void    LivingCareer_OfferPage(uint16_t team, int32_t funds, int32_t taken);
void    LivingCareer_OffersPage(void);
void    LivingCareer_RecordPage(void);
void    LivingCareer_CareerOverPage(void);
#else
#define LivingCareer_Econ() 0
#define LivingCareer_EconWagePct() 100
#define LivingCareer_EconGatePct() 100
#define LivingCareer_SponsorCap() INT32_MAX
#define LivingCareer_SeasonMoney() ((void)0)
#define LivingCareer_LeagueMoney(euros) (euros)
#define LivingCareer_BoardMoney(base, all) (all)
#define LivingCareer_MoneyWeek() 0
#define LivingCareer_SackedForMoney() 0
#define LivingCareer_SigningBan() 0
#define LivingCareer_UefaIn(euros) ((void)0)
#define LivingCareer_BusinessInit() ((void)0)
#define LivingCareer_JobsWeek() 0
#define LivingCareer_JobsSeason() 0
#define LivingCareer_JobsOut() 0
#define LivingCareer_OfferPage(team, funds, taken) ((void)0)
#define LivingCareer_OffersPage() ((void)0)
#define LivingCareer_RecordPage() ((void)0)
#define LivingCareer_CareerOverPage() ((void)0)
#define LivingCareer_SearchOn() 0
#define LivingCareer_Classic() 0
#define LivingCareer_ClassicStart() ((void)0)
#define LivingCareer_MovedAlready(team, slot) 0
#define LivingCareer_Barred(team, slot, own) 0
#define LivingCareer_Click(x, y) 0
#define LivingCareer_AskCard(row) ((void)0)
#define LivingCareer_MenuFrame() 0
#define LivingCareer_SquadMenuInit() ((void)0)
#define LivingCareer_SquadEnd(end) (end)
#define LivingCareer_Hub() 0
#define LivingCareer_Week() ((void)0)
#define LivingCareer_Bids() 0
#define LivingCareer_NotForSale(team, slot, roll) 0
#define LivingCareer_HubInit() ((void)0)
#define LivingCareer_Generation() 0u
#define LivingCareer_TeamFile(file, buf) ((void)0)
#define LivingCareer_Extras(team, players, wage, n) (n)
#define LivingCareer_MarketPool(pool, count) ((void)0)
#define LivingCareer_Reset() ((void)0)
#define LivingCareer_SeasonOver() ((void)0)
#define LivingCareer_Appearance(slot, kind) ((void)0)
#endif
/* A player the manager has on loan from another club (PF_LOAN set): no filler to drop, his value his own. */
int32_t LivingCareer_Borrowed(const PlayerFile *p);

#endif
