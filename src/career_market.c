/*
 * career_market.c -- SuperSWOS's rules for the manager's own transfers (include/career_market.h).
 * By Stu Magoo Games, GPL-3.0-or-later.
 *
 * THE WINDOWS need no table of countries: the league's own calendar gives them. A league that starts in the summer or
 * the autumn has one until 1 September and one in January; one that plays a calendar year, one until the end of March
 * and one in July and August. The first stays open at least five weeks into the season, however late that starts.
 */
#include "career_market.h"
#include "living_career.h"
#include "mod_api.h"
#include "career_params.h"
#include "game_types.h"
#include "world.h"

#include <stdio.h>

extern uint16_t _gameType, _isNationalSelector, _selTeamNumber, _careerNumPlayers, _numForeignMarketPlayers2;
extern int8_t   _currentMatchPlayers[];
extern uint8_t *_currentCompetitionPtr;

enum { CAREER = 4, YEAR = 96, MONTH = 8, SQUAD_LEAST = 16, RECORD = 76 };

static int32_t club_career(void) { return LivingCareer_On() && _gameType == CAREER && !_isNationalSelector; }

int32_t CareerMarket_Week(void)
{
    extern uint8_t  _teamSelectionKeyCache[];
    extern uint16_t _teamSelectionKeyCacheOffset;
    return ((const TeamSelectionKeyCacheEntry *)(_teamSelectionKeyCache + _teamSelectionKeyCacheOffset))->sortKey;
}

/* ---- the windows -------------------------------------------------------------------------- */

typedef struct { int32_t shut1, open2, shut2; const char *next1, *next2; } Windows;

static Windows windows(void)
{
    const Competition *league = (const Competition *)_currentCompetitionPtr;
    const int32_t begin = league ? (uint8_t)league->beginMonth % YEAR : 7 * MONTH, late = begin + 10;
    Windows w;
    if (begin >= 5 * MONTH) {                           /* (starts in June or later: plays over the new year) */
        w = (Windows){ 8 * MONTH, YEAR, YEAR + MONTH, "1 JULY", "1 JANUARY" };
    } else {                                            /* (a calendar year) */
        w = (Windows){ 3 * MONTH - 1, 6 * MONTH, 8 * MONTH - 1, "1 JANUARY", "1 JULY" };
    }
    if (w.shut1 < late)
        w.shut1 = late;
    return w;
}

/* (the living career's setting TRANSFER WINDOWS, on as it comes: off, the market is open all year, for everybody) */
int32_t TransferWindow_On(void)
{
    return club_career() && World_Current() == WORLD_2627 &&
           (!LivingCareer_On() || ModApi_SettingInt("livingcareer", "windows", 1));
}

int32_t TransferWindow_Open(void)
{
    if (!TransferWindow_On())
        return 1;
    const Windows w = windows();
    const int32_t now = CareerMarket_Week();
    const int32_t open = now <= w.shut1 || (now >= w.open2 && now <= w.shut2);
    static int32_t said = -1;
    if (open != said)
        fprintf(stderr, "[market] the transfer window is %s (week %d; %d, %d to %d)\n", open ? "open" : "closed", (int)now,
                (int)w.shut1, (int)w.open2, (int)w.shut2);
    said = open;
    return open;
}

/* The main screen's line: how long it stays as it is. An eighth of a month is some 3.8 days. */
const char *TransferWindow_Status(void)
{
    static char t[64];
    const int32_t open = TransferWindow_Open();
    const Windows w = windows();
    const int32_t now = CareerMarket_Week();
    const int32_t to = now <= w.shut1 ? w.shut1 : now < w.open2 ? w.open2 : now <= w.shut2 ? w.shut2 : -1;
    const int32_t weeks = ((to - now) * 38 + 35) / 70;
    const char *what = open ? "TRANSFER WINDOW OPEN - CLOSES" : "TRANSFER WINDOW CLOSED - OPENS";
    if (to < 0)                                         /* (the season's last months) */
        snprintf(t, sizeof t, "%s ON %s", what, w.next1);
    else if (weeks < 1)
        snprintf(t, sizeof t, "%s THIS WEEK", what);
    else
        snprintf(t, sizeof t, "%s IN %d WEEK%s", what, (int)weeks, weeks == 1 ? "" : "S");
    return t;
}

/* The calendar's page: what the window does between two of its days (the keys of their rows), in order. */
int32_t TransferWindow_Between(int32_t from, int32_t to, const char *what[3])
{
    static const char opens[] = "TRANSFER WINDOW OPENS", closes[] = "TRANSFER WINDOW CLOSES";
    const Windows w = windows();
    int32_t n = 0;
    if (!TransferWindow_On())
        return 0;
    if (from <= w.shut1 && to > w.shut1)
        what[n++] = closes;
    if (from < w.open2 && to >= w.open2)
        what[n++] = opens;
    if (from <= w.shut2 && to > w.shut2)
        what[n++] = closes;
    return n;
}

void CareerMarket_Memo(char *line1, char *line2)
{
    extern void *_clubMessagesTable[];
    extern volatile uint16_t _currentMessage;
    extern uintptr_t _plNameForMessage[];
    extern void ShowMenu(uint8_t *packedMenu);
    extern uint8_t _chairmanMemosMenu[];
    extern TeamFileEx _careerTeam;
    void *const was1 = _clubMessagesTable[0], *const was2 = _clubMessagesTable[1];
    const uintptr_t name = _plNameForMessage[0];
    const uint16_t message = _currentMessage;
    _clubMessagesTable[0] = line1;                      /* (message 1's lines, lent for this one memo) */
    _clubMessagesTable[1] = line2;
    _plNameForMessage[0] = (uintptr_t)_careerTeam.team.teamName;
    _currentMessage = 1;
    ShowMenu(_chairmanMemosMenu);
    _clubMessagesTable[0] = was1;
    _clubMessagesTable[1] = was2;
    _plNameForMessage[0] = name;
    _currentMessage = message;
}

void TransferWindow_ClosedMemo(void)
{
    static char shut[] = "THE TRANSFER WINDOW IS CLOSED.", when[48];
    const Windows w = windows();
    snprintf(when, sizeof when, "IT OPENS AGAIN ON %s.", CareerMarket_Week() < w.open2 ? w.next2 : w.next1);
    CareerMarket_Memo(shut, when);
}

/* ---- the squad ---------------------------------------------------------------------------- */

int32_t CareerMarket_Free(void) { return club_career() && (World_Current() == WORLD_2627 || LivingCareer_Classic()); }

uint16_t CareerMarket_Room(void)
{
    const int32_t room = (int32_t)_careerParams.foreign_pool_capacity - (int32_t)_numForeignMarketPlayers2;
    return (uint16_t)(room < 0 ? 0 : room > 999 ? 999 : room);
}

static int32_t keeper(uint16_t team, int32_t place)
{
    extern uint8_t *GetPlayer(uint16_t teamId, uint16_t playerOrd);
    if (place < 0)
        return 0;
    const PlayerFile *p = (const PlayerFile *)(GetPlayer(team, (uint16_t)place) + RECORD);
    return (p->positionAndFace & PF_POSITION_MASK) == 0;
}

int32_t CareerMarket_SquadLeft(int32_t outA, int32_t outB, uint16_t from, int32_t inA, int32_t inB)
{
    if (!CareerMarket_Free())
        return 1;
    int32_t keepers = keeper(from, inA) + keeper(from, inB);
    for (int32_t i = 0; i < _careerNumPlayers; i++) {
        const int32_t place = _currentMatchPlayers[i];
        if (place != outA && place != outB)
            keepers += keeper(_selTeamNumber, place);
    }
    return (int32_t)_careerNumPlayers - (outA >= 0) - (outB >= 0) + (inA >= 0) + (inB >= 0) >= SQUAD_LEAST && keepers > 0;
}

void CareerMarket_SquadMemo(void)
{
    static char need[] = "%b NEED AT LEAST 16 PLAYERS,", one[] = "AND ONE OF THEM A GOALKEEPER.";
    CareerMarket_Memo(need, one);
}
