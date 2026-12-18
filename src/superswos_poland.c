/*
 * superswos_poland.c -- Poland's 1 Liga and 2 Liga: include/superswos_poland.h. By Stu Magoo Games, GPL-3.0-or-later.
 *
 * Three divisions of eighteen. Two go up from each of the lower ones and a third by single-match play-offs of the 3rd to the
 * 6th, the better placed at home; three come down from the upper two. Nobody leaves the 2 Liga: there is no league below it
 * here. Legia's and Slask's second teams may not go up. The Polish Cup is for 32: the Ekstraklasa, the 1 Liga's first ten and
 * the 2 Liga's first four. The clubs: bin/data_json/superswos/poland.json (tools/superswos/poland.py).
 */
#include "superswos_poland.h"

#if defined(SWOS_SDL_BUILD) && SWOS_WORLDS
#include "game_types.h"
#include "mods.h"
#include "swos_io.h"
#include "world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { POLAND = 28, TOP = 18, CLUBS = 54, DIVISIONS = 3, LEGIA = 5, SLASK = 16, LEGIA_II = 49, SLASK_II = 52, CUP = 32, WORLD_LISTS = 64, WORLD_CUPS = 128 };

extern void    *_competitionsTable[];
extern uint16_t _teamsCountryNumbers[256];
extern void     World_SyncSecondFiles(void);

static int32_t s_on;
static CompetitionLeague s_league, s_leagueWas;
static CompetitionCup    s_cupWas;
static int32_t s_kept;                      /* (s_leagueWas and s_cupWas are the world's) */

static const char kFile[] = "data_json/superswos/poland.json";

int32_t SuperPoland_On(void) { return s_on && World_Current() == WORLD_2627; }

static char *slurp(int32_t *len)
{
    char found[1024];
    FILE *f = fopen(swos_data_path(kFile, found, (uint32_t)sizeof found), "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = n > 0 ? (char *)malloc((size_t)n + 1) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b) {
        b[n] = 0;
        *len = (int32_t)n;
    }
    return b;
}

static CompetitionLeague *league(void)
{
    Competition **t = (Competition **)_competitionsTable[POLAND];
    return t && t[0] && (intptr_t)t[0] != -1 && (intptr_t)t[0] != -2 && (uint8_t)t[0]->compId == POLAND_LEAGUE_ID ? (CompetitionLeague *)t[0] : NULL;
}

static const WorldCup *cup_in(const WorldCup *all, int32_t count)
{
    for (int32_t i = 0; i < count; i++)
        if (all[i].country == POLAND && all[i].slot == 1)
            return &all[i];
    return NULL;
}

int32_t SuperPoland_Wanted(void)
{
    static int32_t file = -1;
    if (World_Current() != WORLD_2627 || !Mods_IsOn("livingcareer"))
        return 0;
    if (file < 0) {
        int32_t n = 0;
        char *b = slurp(&n);
        file = b != NULL;
        free(b);
    }
    /* (a world whose Poland has more clubs of its own needs none of ours) */
    return file && (s_on || _teamsCountryNumbers[POLAND + 1] - _teamsCountryNumbers[POLAND] == TOP);
}

void SuperPoland_Set(int32_t on)
{
    CompetitionLeague *l = league();
    int32_t count = 0;
    on = on != 0;
    if (World_Current() != WORLD_2627 || !l || on == s_on)
        return;
    const WorldCup *all = World_Cups(&count), *w = cup_in(all, count);
    CompetitionCup *c = w ? (CompetitionCup *)w->record : NULL;
    if (!c)
        return;
    if (!s_kept) {
        s_leagueWas = *l;
        s_cupWas = *c;
        s_kept = 1;
    }
    *l = s_leagueWas;
    *c = s_cupWas;
    if (on) {
        static const Division k[DIVISIONS] = { { 18, 0, 0, 3, 0, 0 }, { 18, 3, 0, 3, 0, 0 }, { 18, 3, 0, 0, 0, 0 } };
        static char one[] = "1 LIGA", two[] = "2 LIGA";
        l->header.divisionsCount = DIVISIONS;
        memcpy(l->divisions, k, sizeof k);
        l->name[2] = l->name[3] = one;
        l->name[4] = l->name[5] = two;
        c->header.teams = CUP;                          /* (five rounds, named as Portugal's of 32) */
        c->header.roundStringBase = 6;
        for (int32_t i = 0; i < 5; i++)
            c->roundRuleFlags[i] = s_cupWas.roundRuleFlags[0];
        for (int32_t i = 0; i < CUP; i++) {             /* (the first season's: the lists' own order, big against small) */
            const int32_t at = i & 1 ? CUP - 1 - i / 2 : i / 2;
            c->teamSeedList[i].countryNumber = POLAND;
            c->teamSeedList[i].teamOrdinal = (uint8_t)(at < 28 ? at : 36 + at - 28);
        }
    }
    const int32_t more = on ? CLUBS - TOP : TOP - CLUBS;
    for (int32_t i = POLAND + 1; i < 256; i++)
        _teamsCountryNumbers[i] = (uint16_t)(_teamsCountryNumbers[i] + more);
    s_on = on;
    WorldCups_Relist();
    World_SyncSecondFiles();
    fprintf(stderr, "[poland] %s\n", on ? "1 Liga and 2 Liga in: 54 clubs" : "the Ekstraklasa alone: 18 clubs");
}

/* ---- the world's tables ------------------------------------------------------------------------- */

const LeaguePlayoffs *SuperPoland_Playoffs(const LeaguePlayoffs *all, int32_t *count)
{
    static const uint8_t kUp[] = { 0, 2, 2 }, kDown[] = { 3, 3, 0 };
    /* (src/rules/sr_check.c reads it: kind 1, four clubs, two rounds, up to division, from division, 0; each club's division
     * and place; a round's ties, legs, host, level, 0, 0 and its ties' clubs, 80h + n a tie's winner. Host 1: the better placed) */
#define PLAYOFF(to, from) 1, 4, 2, to, from, 0,  0, from, 3, 0,  0, from, 4, 0,  0, from, 5, 0,  0, from, 6, 0, \
                          2, 1, 0, 1, 0, 0,  0, 3, 1, 2,  1, 1, 1, 1, 0, 0,  0x80, 0x81
    static const uint8_t kSpec[] = { PLAYOFF(0, 1), PLAYOFF(1, 2), 0 };
    static const uint8_t kSeconds[][2] = { { LEGIA_II, LEGIA }, { SLASK_II, SLASK } };
    static const char *const kNames[][2] = { { "1 LIGA PLAY-OFFS", "1 LIGA PLAY-OFF" }, { "2 LIGA PLAY-OFFS", "2 LIGA PLAY-OFF" } };
    static const uint8_t kThen[] = { 0, 0 };
    static const uint8_t kRounds[][12] = { { 7, 8, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 }, { 7, 8, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 } };
    static const char *const kRecords[] = { "1 LIGA PLAY-OFFS", "2 LIGA PLAY-OFFS" };
    static const LeagueWinLine kWinners[] = { { 1, "1 LIGA", "L2E01" }, { 1, "1 LIGA PLAY-OFFS", "K00" }, { 2, "2 LIGA", "L2E02" }, { 2, "2 LIGA PLAY-OFFS", "K01" } };
    static const LeaguePlayoffs kPoland = { POLAND, DIVISIONS, kUp, kDown, 0, 0, 0, 0, kSpec, 2, kSeconds, 2, 0, kNames, 2, kThen, kRounds, kRecords, 0, kWinners, 4 };
    static LeaguePlayoffs s_all[WORLD_LISTS];
    static const LeaguePlayoffs *s_of;
    if (!SuperPoland_On() || *count >= WORLD_LISTS)
        return all;
    if (s_of != all) {
        memcpy(s_all, all, (size_t)*count * sizeof *all);
        s_all[*count] = kPoland;
        s_of = all;
    }
    ++*count;
    return s_all;
}

const WorldCup *SuperPoland_Cups(const WorldCup *all, int32_t count)
{
    static const uint16_t kFlips[] = { 0, 0, 0, 0 };
    static const uint8_t kQuota[][3] = { { 0, 18, 0 }, { 1, 10, 0 }, { 2, 4, 0 } };
    static const uint8_t kOrder[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    static WorldCup s_all[WORLD_CUPS];
    static const WorldCup *s_of;
    if (!SuperPoland_On() || count > WORLD_CUPS)
        return all;
    if (s_of != all) {
        memcpy(s_all, all, (size_t)count * sizeof *all);
        WorldCup *c = (WorldCup *)cup_in(s_all, count);
        if (c) {
            c->n = CUP;
            c->ties = CUP / 2;
            c->rounds = 5;
            c->flips = kFlips;
            c->groups = 3;
            c->quota = kQuota;
            c->order1 = kOrder;
        }
        s_of = all;
    }
    return s_all;
}

const LeagueGroups *SuperPoland_CupClubs(uint16_t country, const LeagueGroups *otherwise)
{
    static LeagueGroupClub s_club[CLUBS];
    static const LeagueGroups s_poland = { POLAND, 0, 0, CLUBS, s_club };
    if (country != POLAND || !SuperPoland_On())
        return otherwise;
    for (int32_t i = 0; i < CLUBS; i++)
        s_club[i] = (LeagueGroupClub){ (uint16_t)i, (uint8_t)(i / TOP), { LEAGUE_GROUPS_NO_AREA, LEAGUE_GROUPS_NO_AREA } };
    return &s_poland;
}

/* ---- the clubs ---------------------------------------------------------------------------------- */

char *SuperPoland_Teams(int32_t country, char *text, int32_t *len)
{
    if (country != POLAND || !text || !SuperPoland_On())
        return text;
    int32_t n = 0;
    char *ours = slurp(&n), *from = ours ? strstr(ours, "\"teams\":[") : NULL, *to = ours ? strrchr(ours, ']') : NULL;
    char *end = strrchr(text, ']');                     /* (both files end with their teams) */
    if (!from || !to || !end) {
        free(ours);
        return text;
    }
    from += 9;
    const size_t head = (size_t)(end - text), add = (size_t)(to - from);
    char *both = (char *)malloc(head + add + 8);
    if (!both) {
        free(ours);
        return text;
    }
    memcpy(both, text, head);
    both[head] = ',';
    memcpy(both + head + 1, from, add);
    memcpy(both + head + 1 + add, "]}", 3);
    *len = (int32_t)(head + 1 + add + 2);
    free(ours);
    free(text);
    return both;
}
#else
int32_t SuperPoland_On(void) { return 0; }
int32_t SuperPoland_Wanted(void) { return 0; }
void    SuperPoland_Set(int32_t on) { (void)on; }
const LeaguePlayoffs *SuperPoland_Playoffs(const LeaguePlayoffs *all, int32_t *count) { (void)count; return all; }
const WorldCup       *SuperPoland_Cups(const WorldCup *all, int32_t count) { (void)count; return all; }
const LeagueGroups   *SuperPoland_CupClubs(uint16_t country, const LeagueGroups *otherwise) { (void)country; return otherwise; }
char   *SuperPoland_Teams(int32_t country, char *text, int32_t *len) { (void)country; (void)len; return text; }
#endif
