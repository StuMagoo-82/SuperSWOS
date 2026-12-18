/*
 * internationals.c -- SuperSWOS's international football for World 2026-27 (include/internationals.h).
 * By Stu Magoo Games, GPL-3.0-or-later.
 *
 * THE RANKING is FIFA's: its points of 25 November 2026 to start with, moved after every match by its published formula,
 * P + I x (W - We) with We = 1 / (10^(-d / 600) + 1). A national team's strength is its points, and a little more or
 * less as its squad gets better or worse than it was when the career began.
 *
 * THE CYCLE, from 2026/27:
 *   first  Europe: 12 groups for the European Championship; elsewhere the continental cups
 *   second the European Championship; the Copa America, the Africa Cup; Asia's and North America's first round for the
 *          World Cup
 *   third  the World Cup's qualifying, every confederation
 *   fourth the World Cup, 48 teams
 * The places are FIFA's for 2030 (decided 16 December 2026): UEFA 16, CAF 9, AFC 8, CONMEBOL 6, CONCACAF 6, OFC 1, the
 * hosts among them; 8 teams play off for the last 2.
 *
 * A NATIONAL COACH's group is one of the game's qualifying groups, played as a league; the finals are the game's
 * tournaments with today's numbers of teams; his play-off is a knockout of four in slot 4. Everybody else's matches are
 * decided here. The game's leagues want an even number of teams, so his group is never one of five.
 */
#include "internationals.h"

#if defined(SWOS_SDL_BUILD)
#include "career_market.h"
#include "comp_identity.h"
#include "competition_data.h"
#include "endian_helpers.h"
#include "game_types.h"
#include "living_career.h"
#include "mod_api.h"
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint16_t _currentSeasonShowing, _selTeamNumber;
extern void    *_careerCupPickList[];
extern Competition *_worldCupQualifyingGroupsTable[8], *_ecQualifyingGroupsTable[8];
extern DIYCompetitionEx _diyCompetitionStart;

enum { UEFA, CAF, CONMEBOL, CONCACAF, AFC, OFC, CONFS };
enum { EURO, WORLD, FINALS };
enum { K_EURO = 1, K_FIRST, K_WORLD };                      /* what a stage of groups is for */
enum { GROUPS = 12, SIZE = 10, NOBODY = 255, FIRST_YEAR = 2026, HONOURS = 90 };
enum { S_NONE, S_PLAYING, S_PLAYOFF, S_IN, S_NEXT, S_OUT, S_HOST };   /* the coach's season */
enum { P, W, D, L, GF, GA };

typedef struct {
    uint8_t conf, kind, groups, done;       /* (done: the rounds the other groups have played) */
    uint8_t n[GROUPS], t[GROUPS][SIZE], r[GROUPS][SIZE][6];
} Stage;

typedef struct { uint16_t year; uint8_t what, won, lost, pad; } Honour;     /* (what: a finals, or 2 + a confederation) */

typedef struct {
    uint32_t version, rng;
    int32_t  points[NATIONS], before[NATIONS];      /* hundredths; (before: a year ago) */
    uint8_t  level[NATIONS];                        /* the squad when the career began */
    int16_t  season;
    uint8_t  skip, stages;                          /* (skip: a season begun before any of this) */
    Stage    stage[CONFS];
    uint8_t  in[FINALS][48], ins[FINALS];           /* who is in the next finals */
    uint8_t  next[CONFS][24], nexts[CONFS];         /* ... the World Cup qualifying's second round */
    uint8_t  host[FINALS][6], hosts[FINALS];
    uint16_t hostYear[FINALS];
    uint8_t  coach, coachStage, coachGroup, state, decided, told;
    uint8_t  path[4], pathFor;                      /* the coach's play-off; the finals it is for */
    uint8_t  cup[24], cups, cupConf;                /* the continental cup he plays in */
    uint8_t  beat[NATIONS];                         /* (the last team each beat in a knockout) */
    Honour   honour[HONOURS];
    uint8_t  honours, pad;
} Nat;

static Nat      s_n;
static uint16_t s_team[NATIONS];            /* the world's team of each; 0xFFFF none */
static int32_t  s_ready;

static const char *const kConf[CONFS] = { "UEFA", "CAF", "CONMEBOL", "CONCACAF", "AFC", "OFC" };
static const uint8_t kPlaces[CONFS] = { 16, 9, 6, 6, 8, 1 }, kOff[CONFS] = { 1, 2, 2, 1, 1, 1 };
static const char *const kCup[CONFS] = { "", "AFRICA CUP OF NATIONS", "COPA AMERICA", "GOLD CUP", "ASIAN CUP", "OCEANIA CUP" };

/* ---- small things -------------------------------------------------------------------------- */

static uint32_t rnd(uint32_t below)
{
    s_n.rng = s_n.rng * 1664525u + 1013904223u;
    return (uint32_t)(((uint64_t)s_n.rng * below) >> 32);
}

static int32_t index_of(uint16_t team)
{
    for (int32_t i = 0; i < NATIONS; i++)
        if (s_team[i] == team)
            return i;
    return NOBODY;
}

static int32_t has(const uint8_t *list, int32_t n, int32_t who)
{
    for (int32_t i = 0; i < n; i++)
        if (list[i] == who)
            return 1;
    return 0;
}

static const char *name_of(int32_t i)
{
    static char name[4][18];
    static int32_t k;
    k = (k + 1) & 3;
    if (i >= NATIONS)
        return "";
    if (s_team[i] == 0xFFFF || !LivingCareer_Nation(s_team[i], name[k]))
        snprintf(name[k], sizeof name[k], "%s", kNationFirst[i].name);
    return name[k];
}

static int32_t conf_of(int32_t i) { return kNationFirst[i].conf; }
static int32_t year_of(int32_t season) { return FIRST_YEAR + season; }
static int32_t phase(void) { return s_n.season & 3; }

int32_t Nations_On(void)
{
    return s_ready && !s_n.skip && LivingCareer_On() && World_Current() == WORLD_2627;
}

int32_t Nations_HasPages(void) { return s_ready && LivingCareer_On() && World_Current() == WORLD_2627; }

static void teams_find(void)
{
    for (int32_t i = 0; i < NATIONS; i++) {
        const int32_t o = LivingCareer_FindNation(kNationFirst[i].file, kNationFirst[i].name);
        s_team[i] = o < 0 ? 0xFFFF : (uint16_t)(kNationFirst[i].file << 8 | o);
        if (o < 0)
            fprintf(stderr, "[nations] %s is not in this world\n", kNationFirst[i].name);
    }
}

/* ---- strength, a match, the ranking --------------------------------------------------------- */

static double strength(int32_t i)
{
    const int32_t now = s_team[i] == 0xFFFF ? 0 : LivingCareer_Nation(s_team[i], NULL);
    double by = now && s_n.level[i] ? (now - s_n.level[i]) * 4.0 : 0;       /* (a whole point of OVERALL: 20) */
    by = by > 120 ? 120 : by < -120 ? -120 : by;
    return s_n.points[i] / 100.0 + by;
}
static double s_str[NATIONS];
static void strengths(void)
{
    for (int32_t i = 0; i < NATIONS; i++)
        s_str[i] = strength(i);
}

/* A result counts: won 1 a, 0 b, 2 a draw; tie 1 on penalties. A final tournament's knockout costs the loser nothing. */
static void moves(int32_t a, int32_t b, int32_t won, int32_t pens, int32_t weight, int32_t knockout)
{
    const double we = 1.0 / (pow(10.0, -(s_n.points[a] - s_n.points[b]) / 100.0 / 600.0) + 1.0);
    const double wa = won == 2 ? 0.5 : pens ? (won ? 0.75 : 0.5) : won, wb = won == 2 ? 0.5 : pens ? (won ? 0.5 : 0.75) : 1 - won;
    double da = weight * (wa - we), db = weight * (wb - (1.0 - we));
    if (knockout) {
        da = da < 0 ? 0 : da;
        db = db < 0 ? 0 : db;
    }
    s_n.points[a] += (int32_t)lround(da * 100);
    s_n.points[b] += (int32_t)lround(db * 100);
}

static int32_t goals(double mean)
{
    const double stop = exp(-mean);
    double p = 1;
    int32_t k = 0;
    while (k < 9 && (p *= (rnd(1000000) + 1) / 1000001.0) > stop)
        k++;
    return k;
}

static void score(int32_t a, int32_t b, int32_t home, int32_t *ga, int32_t *gb)
{
    const double d = (s_str[a] - s_str[b] + home) / 1100.0;
    *ga = goals(1.3 * pow(10.0, d));
    *gb = goals(1.3 * pow(10.0, -d));
}

/* A tie: who goes through. */
static int32_t knockout(int32_t a, int32_t b, int32_t home, int32_t weight, int32_t finals)
{
    int32_t ga, gb, pens = 0, won;
    score(a, b, home, &ga, &gb);
    if (ga == gb) {                                     /* (extra time, then penalties) */
        const double d = (s_str[a] - s_str[b] + home) / 600.0, we = 1.0 / (pow(10.0, -d) + 1.0);
        won = rnd(1000) < 500 + (we - 0.5) * 600;
        pens = rnd(2);
    } else
        won = ga > gb;
    moves(a, b, won, pens, weight, finals);
    s_n.beat[won ? a : b] = (uint8_t)(won ? b : a);
    return won ? a : b;
}

/* ---- lists ---------------------------------------------------------------------------------- */

static void sort_by(uint8_t *list, int32_t n, const double *by)         /* (the most first) */
{
    for (int32_t i = 1; i < n; i++) {
        const uint8_t x = list[i];
        int32_t k = i;
        for (; k > 0 && by[list[k - 1]] < by[x]; k--)
            list[k] = list[k - 1];
        list[k] = x;
    }
}

static double s_pts[NATIONS];
static void ranked(uint8_t *list, int32_t n)
{
    for (int32_t i = 0; i < NATIONS; i++)
        s_pts[i] = s_n.points[i];
    sort_by(list, n, s_pts);
}

static void shuffle(uint8_t *list, int32_t n)
{
    for (int32_t i = n - 1; i > 0; i--) {
        const int32_t k = (int32_t)rnd((uint32_t)i + 1);
        const uint8_t x = list[i];
        list[i] = list[k];
        list[k] = x;
    }
}

/* A confederation's teams, the best ranked first. Russia is out (FIFA's ban), unless it is the coach's. */
static int32_t members(int32_t conf, uint8_t *list)
{
    int32_t n = 0;
    for (int32_t i = 0; i < NATIONS; i++)
        if (conf_of(i) == conf && s_team[i] != 0xFFFF && (strcmp(kNationFirst[i].name, "RUSSIA") || i == s_n.coach))
            list[n++] = (uint8_t)i;
    ranked(list, n);
    return n;
}

static void leave_out(uint8_t *list, int32_t *n, const uint8_t *who, int32_t whos)
{
    int32_t k = 0;
    for (int32_t i = 0; i < *n; i++)
        if (!has(who, whos, list[i]))
            list[k++] = list[i];
    *n = k;
}

/* The first `n` of a list after a preliminary round: the last `ties` places are won in ties against those below. */
static int32_t prelims(uint8_t *list, int32_t all, int32_t n)
{
    const int32_t low = all - n < n ? all - n : n;      /* (so many ties) */
    for (int32_t k = 0; k < low; k++) {
        const int32_t a = n - low + k, b = n + low - 1 - k;
        const int32_t mine = list[a] == s_n.coach ? a : list[b] == s_n.coach ? b : -1;
        const int32_t w = mine >= 0 ? list[mine] : knockout(list[a], list[b], 80, 25, 0);     /* (the coach's side comes through) */
        if (w != list[a]) {
            list[b] = list[a];
            list[a] = (uint8_t)w;
        }
    }
    for (int32_t i = n; i < all; i++)                   /* (further down still: in for the last) */
        if (list[i] == s_n.coach)
            list[n - 1] = s_n.coach;
    ranked(list, n);
    return n < all ? n : all;
}

/* ---- the groups ------------------------------------------------------------------------------ */

/* Drawn from pots by the ranking, the hosts apart. The coach's group has an even number, and is one of the eight the
 * game has a name for. */
static void draw(int32_t conf, int32_t kind, const uint8_t *from, int32_t n, int32_t groups, const uint8_t *apart, int32_t aparts)
{
    Stage *s = &s_n.stage[s_n.stages++];
    uint8_t list[60];
    memset(s, 0, sizeof *s);
    s->conf = (uint8_t)conf;
    s->kind = (uint8_t)kind;
    s->groups = (uint8_t)groups;
    memcpy(list, from, (size_t)n);
    const int32_t full = n / groups, over = n % groups, his = has(list, n, s_n.coach);
    const int32_t g0 = groups > 1 ? (int32_t)rnd((uint32_t)(groups < 8 ? groups : 8)) : 0;      /* (his) */
    for (int32_t pot = 0; pot < full; pot++) {
        uint8_t *p = list + pot * groups;
        for (int32_t go = 0; go < 200; go++) {
            int32_t bad = 0;
            shuffle(p, groups);
            for (int32_t g = 0; g < groups; g++) {
                if (p[g] == s_n.coach && g != g0) {     /* (into his group) */
                    const uint8_t x = p[g0];
                    p[g0] = p[g];
                    p[g] = x;
                }
            }
            for (int32_t g = 0; g < groups; g++)
                for (int32_t k = 0; k < s->n[g]; k++)
                    bad |= has(apart, aparts, p[g]) && has(apart, aparts, s->t[g][k]);
            if (!bad || go == 199)
                break;
        }
        for (int32_t g = 0; g < groups; g++)
            s->t[g][s->n[g]++] = p[g];
    }
    if (over) {
        uint8_t *p = list + full * groups, to[GROUPS];
        const int32_t mine = has(p, over, s_n.coach), in = his && (full & 1);       /* (his group wants one more, or none) */
        int32_t k = 0;
        if (mine && !in) {                              /* (he is of the last pot: he changes places with his group's last) */
            uint8_t *last = &s->t[g0][s->n[g0] - 1];
            for (int32_t i = 0; i < over; i++)
                if (p[i] == s_n.coach) {
                    p[i] = *last;
                    *last = s_n.coach;
                }
        }
        for (int32_t g = 0; g < groups; g++)
            if (!his || g != g0)
                to[k++] = (uint8_t)g;
        shuffle(to, k);
        if (in) {
            to[k] = to[0];
            to[0] = (uint8_t)g0;
            for (int32_t i = 0; mine && i < over; i++)
                if (p[i] == s_n.coach) {
                    p[i] = p[0];
                    p[0] = s_n.coach;
                }
        }
        for (int32_t i = 0; i < over; i++) {
            const int32_t g = to[i];
            s->t[g][s->n[g]++] = p[i];
        }
    }
    if (his) {
        s_n.coachStage = s_n.stages;
        s_n.coachGroup = (uint8_t)g0;
        s_n.state = S_PLAYING;
    }
}

static int32_t s_group;                     /* (the group being sorted) */
static const Stage *s_of;
static double place_value(int32_t g, int32_t k, const Stage *s)     /* points, goal difference, goals: a match */
{
    const uint8_t *r = s->r[g][k];
    const double p = r[P] ? r[P] : 1;
    return (3 * r[W] + r[D]) / p * 10000 + (r[GF] - r[GA]) / p * 100 + r[GF] / p + s_n.points[s->t[g][k]] * 1e-7;
}
static int place_cmp(const void *a, const void *b)
{
    const double x = place_value(s_group, *(const uint8_t *)a, s_of), y = place_value(s_group, *(const uint8_t *)b, s_of);
    return x > y ? -1 : x < y;
}
static void table(const Stage *s, int32_t g, uint8_t order[SIZE])
{
    for (int32_t i = 0; i < s->n[g]; i++)
        order[i] = (uint8_t)i;
    s_group = g;
    s_of = s;
    qsort(order, s->n[g], 1, place_cmp);
}

static void row_add(uint8_t *r, int32_t f, int32_t a)
{
    r[P]++;
    r[f > a ? W : f < a ? L : D]++;
    r[GF] = (uint8_t)(r[GF] + f);
    r[GA] = (uint8_t)(r[GA] + a);
}

static int32_t rounds_of(const Stage *s, int32_t g) { return 2 * (s->n[g] - !(s->n[g] & 1)); }

/* One round of a group: everybody meets everybody, then again the other way round. */
static void round_play(Stage *s, int32_t g, int32_t round)
{
    const int32_t n = s->n[g], m = n + (n & 1), half = round / (m - 1), r = round % (m - 1);
    if (n < 2)
        return;
    for (int32_t i = 0; i < m / 2; i++) {
        int32_t a = i ? (r + i) % (m - 1) : m - 1, b = (r + m - 1 - i) % (m - 1), x, y;
        if (a >= n || b >= n)
            continue;
        if (((i ? i : r) + half) & 1) {
            const int32_t t = a;
            a = b;
            b = t;
        }
        score(s->t[g][a], s->t[g][b], 80, &x, &y);
        row_add(s->r[g][a], x, y);
        row_add(s->r[g][b], y, x);
        moves(s->t[g][a], s->t[g][b], x > y ? 1 : x < y ? 0 : 2, 0, 25, 0);
    }
}

static int32_t coachs(const Stage *s, int32_t g)
{
    return s_n.coachStage && s == &s_n.stage[s_n.coachStage - 1] && g == s_n.coachGroup;
}

static void play_to(int32_t eighths)                    /* (of the season's qualifying, in 64ths) */
{
    strengths();
    for (int32_t i = 0; i < s_n.stages; i++) {
        Stage *s = &s_n.stage[i];
        int32_t most = 0;
        for (int32_t g = 0; g < s->groups; g++)
            most = rounds_of(s, g) > most ? rounds_of(s, g) : most;
        const int32_t to = most * eighths / 64;
        for (; s->done < to; s->done++)
            for (int32_t g = 0; g < s->groups; g++)
                if (!coachs(s, g) && s->done < rounds_of(s, g))
                    round_play(s, g, s->done);
    }
}

/* ---- the draws of a season -------------------------------------------------------------------- */

static int32_t by_name(const char *name)
{
    for (int32_t i = 0; i < NATIONS; i++)
        if (!strcmp(kNationFirst[i].name, name))
            return i;
    return NOBODY;
}

static void hosts_set(int32_t f, int32_t year)
{
    static const struct { uint16_t year; uint8_t f; const char *who[6]; } k[] = {
        { 2028, EURO, { "ENGLAND", "SCOTLAND", "WALES", "REPUBLIC IRELAND" } },
        { 2032, EURO, { "ITALY", "TURKEY" } },
        { 2030, WORLD, { "SPAIN", "PORTUGAL", "MOROCCO", "ARGENTINA", "URUGUAY", "PARAGUAY" } },
        { 2034, WORLD, { "SAUDI ARABIA" } },
    };
    if (s_n.hostYear[f] == year)
        return;
    const uint8_t last = s_n.hosts[f] ? s_n.host[f][0] : NOBODY;
    s_n.hostYear[f] = (uint16_t)year;
    s_n.hosts[f] = 0;
    for (uint32_t i = 0; i < sizeof k / sizeof k[0]; i++)
        for (int32_t j = 0; k[i].f == f && k[i].year == year && j < 6 && k[i].who[j]; j++)
            s_n.host[f][s_n.hosts[f]++] = (uint8_t)by_name(k[i].who[j]);
    if (!s_n.hosts[f]) {                                /* (not given yet: one of the best, not the same part of the world again) */
        uint8_t list[NATIONS];
        int32_t n = 0;
        for (int32_t i = 0; i < NATIONS; i++)
            if (s_team[i] != 0xFFFF && strcmp(kNationFirst[i].name, "RUSSIA") && i != last &&
                (f == EURO ? conf_of(i) == UEFA : last == NOBODY || conf_of(i) != conf_of(last)))
                list[n++] = (uint8_t)i;
        ranked(list, n);
        s_n.host[f][s_n.hosts[f]++] = list[rnd(f == EURO ? 16 : 30)];
    }
}

static int32_t cup_year(int32_t conf)
{
    const int32_t k = phase();
    switch (conf) {
    case CAF:      return s_n.season == 0 || k == 1;    /* (2027, 2028, then every fourth) */
    case CONMEBOL: return k == 1;
    case CONCACAF: return k == 0 || k == 2;
    case AFC:      return k == 0;
    case OFC:      return k == 1;
    default:       return 0;
    }
}
static const uint8_t kCupTeams[CONFS] = { 0, 24, 16, 16, 24, 8 };

/* A continental cup's teams: the best ranked, with a surprise or two among the last. */
static int32_t cup_teams(int32_t conf, uint8_t *out)
{
    uint8_t list[60];
    double by[NATIONS];
    int32_t n = members(conf, list);
    for (int32_t i = 0; i < NATIONS; i++)
        by[i] = s_n.points[i] / 100.0 + (double)rnd(160);
    sort_by(list, n, by);
    if (conf == CONMEBOL) {                             /* (and six from the north) */
        uint8_t north[60];
        const int32_t k = members(CONCACAF, north);
        for (int32_t i = 0; i < 6 && i < k; i++)
            list[n++] = north[i];
    }
    n = n < kCupTeams[conf] ? n : kCupTeams[conf];
    memcpy(out, list, (size_t)n);
    return n;
}

/* (a list that should be there and is not -- a career from before all this: by the ranking) */
static void finals_ensure(int32_t f)
{
    if (s_n.ins[f])
        return;
    uint8_t list[60];
    hosts_set(f, year_of(s_n.season) + 1);
    for (int32_t c = 0; c < CONFS; c++) {
        int32_t n = members(c, list), places = f == EURO ? (c == UEFA ? 24 : 0) : kPlaces[c] + (c == CAF || c == CONMEBOL);
        for (int32_t i = 0; i < s_n.hosts[f] && places; i++)
            if (conf_of(s_n.host[f][i]) == c)
                s_n.in[f][s_n.ins[f]++] = s_n.host[f][i], places--;
        leave_out(list, &n, s_n.in[f], s_n.ins[f]);
        for (int32_t i = 0; i < places && i < n; i++)
            s_n.in[f][s_n.ins[f]++] = list[i];
    }
}

/* The draw of a finals: pots by the ranking with the hosts in the first, and (a World Cup's) no two of a confederation in
   a group but UEFA's, which may be two. The list itself becomes the groups, four after four. */
static void finals_groups(uint8_t *list, int32_t n, const uint8_t *hosts, int32_t hostsN)
{
    uint8_t pots[48], got[48];
    const int32_t groups = n / 4;
    int32_t k = 0, all[CONFS] = { 0 };
    for (int32_t i = 0; i < hostsN; i++)
        if (has(list, n, hosts[i]))
            pots[k++] = hosts[i];
    ranked(list, n);
    for (int32_t i = 0; i < n; i++) {
        if (!has(pots, k, list[i]))
            pots[k++] = list[i];
        all[conf_of(list[i])]++;
    }
    const int32_t apart = all[conf_of(list[0])] < n;    /* (of more than one confederation) */
    for (int32_t tries = 0; tries < 3000; tries++) {
        int32_t good = 1;
        for (int32_t pot = 0; pot < 4; pot++) {
            uint8_t *p = pots + pot * groups;
            shuffle(p, groups);
            for (int32_t g = 0; g < groups; g++) {
                int32_t j = g, same = 1;
                for (; j < groups && same; j++) {       /* (the first of those left that may go there) */
                    same = 0;
                    for (int32_t q = 0; q < pot; q++)
                        same += conf_of(got[4 * g + q]) == conf_of(p[j]);
                    same = apart && same >= (all[conf_of(p[j])] > groups ? 2 : 1);
                    if (!same)
                        break;
                }
                if (j == groups)
                    j = g, good = 0;
                const uint8_t t = p[g];
                p[g] = p[j];
                p[j] = t;
                got[4 * g + pot] = p[g];
            }
        }
        if (good)
            break;
    }
    memcpy(list, got, (size_t)n);
}

void Nations_SeasonStart(uint16_t coach)
{
    if (!s_ready || !LivingCareer_On() || World_Current() != WORLD_2627 || s_n.season == (int16_t)_currentSeasonShowing)
        return;
    uint8_t list[60];
    int32_t n;
    s_n.season = (int16_t)_currentSeasonShowing;
    s_n.skip = s_n.stages = 0;
    s_n.coach = (uint8_t)(coach == 0xFFFF ? NOBODY : index_of(coach));
    s_n.coachStage = s_n.state = s_n.decided = s_n.told = s_n.pathFor = s_n.cups = 0;
    strengths();
    const int32_t k = phase(), next = year_of(s_n.season) + 1;
    if (k == 0) {
        hosts_set(EURO, next + 1);
        n = members(UEFA, list);
        s_n.ins[EURO] = 0;
        draw(UEFA, K_EURO, list, n, 12, s_n.host[EURO], s_n.hosts[EURO]);
    } else if (k == 1) {
        finals_ensure(EURO);
        finals_groups(s_n.in[EURO], 24, s_n.host[EURO], s_n.hosts[EURO]);
        hosts_set(WORLD, next + 2);
        n = members(AFC, list);
        leave_out(list, &n, s_n.host[WORLD], s_n.hosts[WORLD]);
        n = prelims(list, n, 36);
        draw(AFC, K_FIRST, list, n, 9, NULL, 0);
        n = members(CONCACAF, list);
        leave_out(list, &n, s_n.host[WORLD], s_n.hosts[WORLD]);
        n = prelims(list, n, 24);
        draw(CONCACAF, K_FIRST, list, n, 6, NULL, 0);
        s_n.nexts[AFC] = s_n.nexts[CONCACAF] = 0;
    } else if (k == 2) {
        static const uint8_t kGroups[CONFS] = { 12, 9, 1, 3, 3, 1 };
        hosts_set(WORLD, next + 1);
        s_n.ins[WORLD] = 0;
        for (int32_t c = 0; c < CONFS; c++) {
            n = members(c, list);
            if (c != CONMEBOL)                          /* (its league is everybody's: the hosts play in it all the same) */
                leave_out(list, &n, s_n.host[WORLD], s_n.hosts[WORLD]);
            if (c == AFC || c == CONCACAF) {
                const int32_t want = c == AFC ? 18 : 12;
                if (s_n.nexts[c] == want)
                    memcpy(list, s_n.next[c], (size_t)(n = want)), ranked(list, n);
                else
                    n = n < want ? n : want;
            } else if (c == OFC)
                n = prelims(list, n, 6);
            if (c == CONMEBOL && s_n.coach != NOBODY && has(s_n.host[WORLD], s_n.hosts[WORLD], s_n.coach)) {
                const uint8_t keep = s_n.coach;         /* (a host's coach has no qualifying to play) */
                s_n.coach = NOBODY;
                draw(c, K_WORLD, list, n, kGroups[c], NULL, 0);
                s_n.coach = keep;
            } else
                draw(c, K_WORLD, list, n, kGroups[c], NULL, 0);
        }
        if (s_n.coach != NOBODY && has(s_n.host[WORLD], s_n.hosts[WORLD], s_n.coach))
            s_n.state = S_HOST;
    } else {
        finals_ensure(WORLD);
        finals_groups(s_n.in[WORLD], 48, s_n.host[WORLD], s_n.hosts[WORLD]);
    }
    if (s_n.coach != NOBODY && conf_of(s_n.coach) != UEFA && cup_year(conf_of(s_n.coach))) {
        s_n.cupConf = (uint8_t)conf_of(s_n.coach);
        s_n.cups = (uint8_t)cup_teams(s_n.cupConf, s_n.cup);
        if (!has(s_n.cup, s_n.cups, s_n.coach))
            s_n.cups = 0;                               /* (not one of them: it is played without him) */
        else if (s_n.cupConf != OFC)
            finals_groups(s_n.cup, s_n.cups, NULL, 0);
    }
    fprintf(stderr, "[nations] %d/%02d: %d stages, coach %s\n", year_of(s_n.season), (year_of(s_n.season) + 1) % 100, s_n.stages,
            s_n.coach == NOBODY ? "none" : name_of(s_n.coach));
}

/* ---- the game's competitions ------------------------------------------------------------------- */

static void record(uint8_t *copy, const uint8_t *list, int32_t n, int32_t stages, const int8_t (*round)[3])
{
    CompetitionTournament *c = (CompetitionTournament *)copy;
    c->header.roundStringBase = (int8_t)stages;
    c->header.comp.seedReorderFlag = 1;                 /* (the list is the groups: finals_groups) */
    for (int32_t i = 0; i < 6; i++) {
        static const int8_t none[3] = { 1, 1, 1 };
        const int8_t *r = i < stages ? round[i] : none;
        c->header.rounds[i].teamCount = r[0];
        c->header.rounds[i].groupCount = r[1];
        c->header.rounds[i].teamGroupCount = r[2];
        c->roundRuleFlags[i] = (int8_t)(i && i < stages ? 20 : 0);
    }
    uint8_t *seed = (uint8_t *)c->teamSeedList;
    for (int32_t i = 0; i < n; i++)
        BE_WRITE_U16(seed + 2 * i, s_team[list[i]]);
}

static const int8_t kWorldCup[6][3] = { { 48, 12, 4 }, { 32, 0, 32 }, { 16, 0, 16 }, { 8, 0, 8 }, { 4, 0, 4 }, { 2, 0, 2 } };
static const int8_t k24[5][3] = { { 24, 6, 4 }, { 16, 0, 16 }, { 8, 0, 8 }, { 4, 0, 4 }, { 2, 0, 2 } };
static const int8_t k16[4][3] = { { 16, 4, 4 }, { 8, 0, 8 }, { 4, 0, 4 }, { 2, 0, 2 } };

static uint8_t *group_record(void)
{
    const Stage *s = &s_n.stage[s_n.coachStage - 1];
    const int32_t g = s_n.coachGroup;
    uint8_t *copy = (uint8_t *)(s->kind == K_EURO ? _ecQualifyingGroupsTable : _worldCupQualifyingGroupsTable)[g];
    CompetitionLeague *l = (CompetitionLeague *)copy;
    uint8_t *slot = copy + 7 + copy[7] + 2 * (sizeof(char *) - sizeof(uint32_t));
    l->header.comp.teamNumber = (int8_t)(s->conf == UEFA ? 80 : _selTeamNumber >> 8);
    l->header.pointsForWin = 3;
    l->divisions[0].teams = (int8_t)s->n[g];
    l->divisions[0].promoted = (int8_t)(s->conf == UEFA || s->conf == CAF || s->conf == OFC ? 1 : s->conf == CONMEBOL ? 6 : 2);
    for (int32_t i = 0; i < s->n[g]; i++)
        BE_WRITE_U16(slot + 2 * i, s_team[s->t[g][i]]);
    return copy;
}

static uint8_t *cup_record(int32_t conf)
{
    switch (conf) {
    case CAF:      return (uint8_t *)&_africanNationsCupCopy;
    case AFC:      return (uint8_t *)&_asianCupCopy;
    case CONMEBOL: return (uint8_t *)&_copaAmericaCopy;
    case CONCACAF: return (uint8_t *)&_northAmericanCupCopy;
    default:       return (uint8_t *)&_oceaniaCupCopy;
    }
}

static void cup_fill(void)
{
    uint8_t *c = cup_record(s_n.cupConf);
    if (s_n.cupConf == OFC) {                           /* (a league: eight of them, once) */
        CompetitionLeague *l = (CompetitionLeague *)c;
        uint8_t *slot = (uint8_t *)((CompetitionCup *)c)->teamSeedList;
        c[7] = 21;                                      /* (the list in the record, as a qualifying group's) */
        l->divisions[0].teams = (int8_t)s_n.cups;
        for (int32_t i = 0; i < s_n.cups; i++)
            BE_WRITE_U16(slot + 2 * i, s_team[s_n.cup[i]]);
    } else if (s_n.cups == 24)
        record(c, s_n.cup, 24, 5, k24);
    else
        record(c, s_n.cup, s_n.cups, 4, k16);
}

int32_t Nations_PickList(void)
{
    if (!Nations_On() || s_n.coach == NOBODY)
        return 0;
    void *c[6];
    int32_t n = 0;
    const int32_t k = phase();
    if (s_n.coachStage)
        c[n++] = group_record();
    const int32_t f = k == 1 && conf_of(s_n.coach) == UEFA ? EURO : k == 3 ? WORLD : -1;
    int32_t in = 1;
    if (f == WORLD)
        record((uint8_t *)&_worldCup2Copy, s_n.in[WORLD], 48, 6, kWorldCup);
    else if (f == EURO)
        record((uint8_t *)&_europeanChampionships2Copy, s_n.in[EURO], 24, 5, k24);
    if (f >= 0) {                                       /* (the finals are there to be watched when he is not in them) */
        c[n++] = f == WORLD ? (void *)&_worldCup2Copy : (void *)&_europeanChampionships2Copy;
        in = has(s_n.in[f], s_n.ins[f], s_n.coach);
    }
    if (s_n.cups) {
        cup_fill();
        c[n++] = cup_record(s_n.cupConf);
    }
    if (!n || !in || (n == 1 && s_n.coachStage && s_n.stage[s_n.coachStage - 1].n[s_n.coachGroup] <= 4))
        c[n++] = (void *)&_invitationTournamentCopy;
    c[n++] = (void *)&_friendlyCopy;
    n = n > 3 ? 3 : n;
    _careerCupPickList[0] = c[0];
    _careerCupPickList[1] = (void *)-2;
    _careerCupPickList[2] = n > 1 ? c[1] : (void *)-1;
    _careerCupPickList[3] = n > 2 ? c[2] : (void *)-1;
    _careerCupPickList[4] = (void *)-1;
    return 1;
}

void Nations_Refill(void) { Nations_PickList(); }

static int32_t weight_of(uint8_t comp)
{
    return comp == COMPID_worldCup2 ? 50 : comp == COMPID_europeanChampionships2 || (comp >= COMPID_copaAmerica && comp <= COMPID_oceaniaCup) ? 35
         : comp == COMPID_friendly || comp == COMPID_tour || comp == COMPID_invitationTournament ? 10 : 25;
}

/* A match of the coach's competitions. won: 1 the first, 0 the second, 2 a draw; tie: a knockout, 2 on penalties. */
void Nations_Result(uint8_t comp, uint16_t team1, uint16_t team2, int32_t goals1, int32_t goals2, int32_t won, int32_t tie)
{
    if (!Nations_On() || s_n.coach == NOBODY || team1 >> 8 < 80 || team1 >> 8 > 85 || team2 >> 8 < 80 || team2 >> 8 > 85)
        return;
    const int32_t a = index_of(team1), b = index_of(team2);
    if (a == NOBODY || b == NOBODY || a == b)
        return;
    moves(a, b, won, tie == 2, weight_of(comp), tie && weight_of(comp) >= 35);
    if (tie && won != 2)
        s_n.beat[won ? a : b] = (uint8_t)(won ? b : a);
    if (s_n.coachStage && !s_n.decided && (comp_is_wc_qualifier(comp) || comp_is_ec_qualifier(comp))) {
        Stage *s = &s_n.stage[s_n.coachStage - 1];
        const int32_t g = s_n.coachGroup;
        for (int32_t i = 0; i < s->n[g]; i++) {
            if (s->t[g][i] == a)
                row_add(s->r[g][i], goals1, goals2);
            if (s->t[g][i] == b)
                row_add(s->r[g][i], goals2, goals1);
        }
    }
}

/* ---- who goes through ------------------------------------------------------------------------- */

typedef struct { uint8_t who, place; double by; } Rec;
static int rec_cmp(const void *a, const void *b)
{
    const Rec *x = (const Rec *)a, *y = (const Rec *)b;
    return x->place != y->place ? x->place - y->place : x->by > y->by ? -1 : x->by < y->by;
}
/* Every team of a stage: the winners best first, then the seconds, and so on. */
static int32_t order_of(const Stage *s, uint8_t *out)
{
    Rec r[60];
    int32_t n = 0;
    for (int32_t g = 0; g < s->groups; g++) {
        uint8_t o[SIZE];
        table(s, g, o);
        for (int32_t i = 0; i < s->n[g] && n < 60; i++)
            r[n++] = (Rec){ s->t[g][o[i]], (uint8_t)i, place_value(g, o[i], s) };
    }
    qsort(r, (size_t)n, sizeof *r, rec_cmp);
    for (int32_t i = 0; i < n; i++)
        out[i] = r[i].who;
    return n;
}

static void goes_in(int32_t f, int32_t who) { if (s_n.ins[f] < 48 && !has(s_n.in[f], s_n.ins[f], who)) s_n.in[f][s_n.ins[f]++] = (uint8_t)who; }

/* Paths of four -- the first at home to the fourth, the second to the third, the final at the better's -- one place
 * each. The coach's is left for him to play. `lost`: the finals' losers. */
static void paths(int32_t f, const uint8_t *list, int32_t n, uint8_t *lost, int32_t *losts)
{
    const int32_t ps = n / 4;
    for (int32_t p = 0; p < ps; p++) {
        const uint8_t t[4] = { list[p], list[2 * ps - 1 - p], list[2 * ps + p], list[4 * ps - 1 - p] };
        if (s_n.coach != NOBODY && has(t, 4, s_n.coach)) {
            const uint8_t o[4] = { t[0], t[3], t[1], t[2] };
            memcpy(s_n.path, o, 4);
            s_n.pathFor = (uint8_t)(f + 1);
            s_n.state = S_PLAYOFF;
            continue;
        }
        const int32_t a = knockout(t[0], t[3], 80, 25, 0), b = knockout(t[1], t[2], 80, 25, 0);
        const int32_t home = has(t, 2, a) || !has(t, 2, b) ? 80 : -80, w = knockout(a, b, home, 25, 0);
        goes_in(f, w);
        if (lost)
            lost[(*losts)++] = (uint8_t)(w == a ? b : a);
    }
}

static int32_t s_home = NOBODY;             /* the manager's country, for the news */
static void home_find(void)
{
    extern uint8_t _nationalTeams[];
    extern uint16_t _numNationalTeams;
    s_home = s_n.coach;
    for (int32_t i = 0; s_home == NOBODY && i < _numNationalTeams; i++) {
        const NationalTeamRecord *r = (const NationalTeamRecord *)_nationalTeams + i;
        if (r->teamFileId == World_FileCountry((uint8_t)(_selTeamNumber >> 8)))
            s_home = index_of((uint16_t)(r->countryNumber << 8 | r->teamOrdinal));
    }
}

static void tell_finals(int32_t f)
{
    char t[180], title[24];
    home_find();
    snprintf(title, sizeof title, f == EURO ? "EURO %d" : "THE %d WORLD CUP", year_of(s_n.season) + 2);
    if (s_home != NOBODY && s_home != s_n.coach && (f == WORLD || conf_of(s_home) == UEFA)) {
        const int32_t in = has(s_n.in[f], s_n.ins[f], s_home);
        snprintf(t, sizeof t, "%s %s %s.", name_of(s_home), in ? "ARE IN" : "HAVE MISSED OUT ON", title);
        LivingCareer_Say(in, t);
    }
    snprintf(t, sizeof t, "QUALIFYING IS OVER: THE TEAMS FOR %s ARE KNOWN.", title);
    LivingCareer_Say(0, t);
}

/* (SWOS_NATIONS_TRACE=1: the tables and the fields) */
static void trace(const char *what, const uint8_t *list, int32_t n)
{
    if (!getenv("SWOS_NATIONS_TRACE"))
        return;
    fprintf(stderr, "[nations]   %s (%d):", what, (int)n);
    for (int32_t i = 0; i < n; i++)
        fprintf(stderr, " %s,", name_of(list[i]));
    fprintf(stderr, "\n");
}
static void trace_groups(const Stage *s)
{
    for (int32_t g = 0; getenv("SWOS_NATIONS_TRACE") && g < s->groups; g++) {
        uint8_t o[SIZE];
        table(s, g, o);
        fprintf(stderr, "[nations]   %s kind %d group %d%s:", kConf[s->conf], s->kind, (int)g + 1, coachs(s, g) ? " (HIS)" : "");
        for (int32_t i = 0; i < s->n[g]; i++) {
            const uint8_t *r = s->r[g][o[i]];
            fprintf(stderr, " %s %d/%d (%d-%d)", name_of(s->t[g][o[i]]), 3 * r[W] + r[D], r[P], r[GF], r[GA]);
        }
        fprintf(stderr, "\n");
    }
}

static void decide(void)
{
    if (s_n.decided)
        return;
    s_n.decided = 1;
    if (!s_n.stages)
        return;
    play_to(64);
    uint8_t o[60], off[8];
    int32_t offs = 0;
    const int32_t k = phase();
    for (int32_t i = 0; i < s_n.stages; i++) {
        const Stage *s = &s_n.stage[i];
        int32_t n = order_of(s, o);
        trace_groups(s);
        if (s->kind == K_EURO) {
            uint8_t host[6], left[60];
            int32_t hosts = 0, l = 0;
            for (int32_t j = 0; j < 20; j++)
                goes_in(EURO, o[j]);
            memcpy(host, s_n.host[EURO], sizeof host);
            ranked(host, s_n.hosts[EURO]);
            for (int32_t j = 0; j < s_n.hosts[EURO] && hosts < 2; j++)
                if (!has(s_n.in[EURO], s_n.ins[EURO], host[j]))
                    goes_in(EURO, host[j]), hosts++;
            const int32_t want = 4 * (24 - s_n.ins[EURO]);
            for (int32_t j = 20; j < 24; j++)           /* (the other seconds, then the best ranked of the rest) */
                if (!has(s_n.in[EURO], s_n.ins[EURO], o[j]))
                    left[l++] = o[j];
            int32_t m = 0;
            for (int32_t j = 24; j < n; j++)
                o[m++] = o[j];
            leave_out(o, &m, s_n.in[EURO], s_n.ins[EURO]);
            ranked(o, m);
            for (int32_t j = 0; j < m && l < want; j++)
                left[l++] = o[j];
            ranked(left, l);
            paths(EURO, left, want, NULL, NULL);
        } else if (s->kind == K_FIRST) {
            const int32_t want = s->conf == AFC ? 18 : 12;
            memcpy(s_n.next[s->conf], o, (size_t)want);
            s_n.nexts[s->conf] = (uint8_t)want;
        } else {
            int32_t places = kPlaces[s->conf];
            for (int32_t j = 0; j < s_n.hosts[WORLD]; j++)
                if (conf_of(s_n.host[WORLD][j]) == s->conf)
                    goes_in(WORLD, s_n.host[WORLD][j]), places--;
            leave_out(o, &n, s_n.in[WORLD], s_n.ins[WORLD]);
            if (s->conf == UEFA) {
                uint8_t lost[4], left[60];
                int32_t losts = 0, l = 0, m = 0;
                for (int32_t j = 0; j < 12; j++)
                    goes_in(WORLD, o[j]);
                const int32_t want = 4 * (places - 12);
                for (int32_t j = 12; j < 24 && l < want; j++)
                    left[l++] = o[j];
                for (int32_t j = 24; j < n; j++)
                    o[m++] = o[j];
                ranked(o, m);
                for (int32_t j = 0; j < m && l < want; j++)
                    left[l++] = o[j];
                ranked(left, l);
                paths(WORLD, left, want, lost, &losts);
                ranked(lost, losts);
                off[offs++] = losts ? lost[0] : o[0];
            } else {
                for (int32_t j = 0; j < places; j++)
                    goes_in(WORLD, o[j]);
                for (int32_t j = 0; j < kOff[s->conf]; j++)
                    off[offs++] = o[places + j];
            }
        }
    }
    if (k == 2) {
        ranked(off, offs);
        trace("the play-offs of the confederations", off, offs);
        paths(WORLD, off, 8, NULL, NULL);
    }
    if (s_n.coachStage && s_n.state == S_PLAYING) {
        const int32_t c = conf_of(s_n.coach), first = s_n.stage[s_n.coachStage - 1].kind == K_FIRST, f = k == 0 ? EURO : WORLD;
        s_n.state = first ? (has(s_n.next[c], s_n.nexts[c], s_n.coach) ? S_NEXT : S_OUT)
                          : has(s_n.in[f], s_n.ins[f], s_n.coach) ? S_IN : S_OUT;
    }
    if ((k == 0 || k == 2) && s_n.state != S_PLAYOFF)
        tell_finals(k == 0 ? EURO : WORLD);
    trace("Euro", s_n.in[EURO], s_n.ins[EURO]);
    trace("World Cup", s_n.in[WORLD], s_n.ins[WORLD]);
    fprintf(stderr, "[nations] decided: euro %d, world cup %d, coach's state %d\n", s_n.ins[EURO], s_n.ins[WORLD], s_n.state);
}

static void path_over(int32_t who)
{
    if (s_n.state != S_PLAYOFF)
        return;
    goes_in(s_n.pathFor - 1, who);
    s_n.state = who == s_n.coach ? S_IN : S_OUT;
    tell_finals(s_n.pathFor - 1);
    fprintf(stderr, "[nations] the coach's play-off: %s through\n", name_of(who));
}

int32_t Nations_LeagueEnded(void)
{
    if (!Nations_On() || !s_n.coachStage)
        return 0;
    const uint8_t comp = (uint8_t)_diyCompetitionStart.base.field_2E;
    if (!comp_is_wc_qualifier(comp) && !comp_is_ec_qualifier(comp))
        return 0;
    decide();
    if (s_n.state == S_PLAYOFF && !s_n.told) {
        uint16_t t[4];
        for (int32_t i = 0; i < 4; i++)
            t[i] = s_team[s_n.path[i]];
        WorldPlayoff_BuildNations(t);
        s_n.told = 1;
    }
    return s_n.state == S_PLAYOFF;
}

int32_t Nations_Outcome(uint16_t *wcIn, uint16_t *wcOut, uint16_t *ecIn, uint16_t *ecOut)
{
    extern uint16_t WorldPlayoff_NationsWinner(void);
    if (!Nations_On() || s_n.coach == NOBODY)
        return 0;
    if (s_n.state == S_PLAYOFF && WorldPlayoff_NationsWinner())
        path_over(index_of(WorldPlayoff_NationsWinner()));
    const int32_t euro = s_n.coachStage && s_n.stage[s_n.coachStage - 1].kind == K_EURO;
    const uint16_t in = s_n.state == S_IN || s_n.state == S_NEXT || s_n.state == S_HOST, out = s_n.state == S_OUT;
    *wcIn = euro ? 0 : in;
    *wcOut = euro ? 0 : out;
    *ecIn = euro ? in : 0;
    *ecOut = euro ? out : 0;
    return 1;
}

/* ---- the calendar ------------------------------------------------------------------------------- */

void Nations_Step(void)
{
    if (!Nations_On() || !s_n.stages || s_n.decided)
        return;
    const int32_t now = CareerMarket_Week() - 64;       /* (September to April) */
    const int32_t to = now < 0 ? 0 : now > 64 ? 64 : now;
    play_to(to);
    if (to == 64 && !s_n.coachStage)
        decide();
}

int32_t Nations_Memo(char *title, char *text, int32_t cap)
{
    static uint8_t said[2] = { 0xFF, 0xFF };            /* (the season and state told) */
    uint16_t x;
    if (!Nations_Outcome(&x, &x, &x, &x) || !s_n.coachStage || !s_n.decided || s_n.state < S_PLAYOFF)
        return 0;
    if (said[0] == (uint8_t)s_n.season && said[1] == s_n.state)
        return 0;
    if (s_n.told == (uint8_t)(16 + s_n.state))
        return 0;
    said[0] = (uint8_t)s_n.season;
    said[1] = s_n.state;
    if (s_n.state != S_PLAYOFF)
        s_n.told = (uint8_t)(16 + s_n.state);
    const int32_t euro = s_n.stage[s_n.coachStage - 1].kind == K_EURO;
    char what[32];
    snprintf(what, sizeof what, euro ? "EURO %d" : "THE %d WORLD CUP", year_of(s_n.season) + (s_n.stage[s_n.coachStage - 1].kind == K_FIRST ? 3 : 2));
    snprintf(title, 32, "%s", name_of(s_n.coach));
    if (s_n.state == S_IN)
        snprintf(text, (size_t)cap, "YOU HAVE QUALIFIED FOR %s!||THE NATION IS PROUD OF YOU.", what);
    else if (s_n.state == S_NEXT)
        snprintf(text, (size_t)cap, "YOU ARE THROUGH TO THE NEXT ROUND|OF QUALIFYING FOR %s.", what);
    else if (s_n.state == S_PLAYOFF)
        snprintf(text, (size_t)cap, "A PLAY-OFF FOR %s!||%s V %s|%s V %s||THE TWO WINNERS PLAY FOR ONE PLACE.", what,
                 name_of(s_n.path[0]), name_of(s_n.path[1]), name_of(s_n.path[2]), name_of(s_n.path[3]));
    else
        snprintf(text, (size_t)cap, "YOU HAVE NOT QUALIFIED FOR %s.", what);
    return 1;
}

/* ---- the summer ---------------------------------------------------------------------------------- */

static void honour_add(int32_t what, int32_t won, int32_t lost)
{
    static const char *const kFinals[2] = { "EURO", "THE WORLD CUP" };
    char t[180], cup[40];
    if (won == NOBODY)
        return;
    if (s_n.honours == HONOURS) {
        memmove(s_n.honour, s_n.honour + 1, (HONOURS - 1) * sizeof *s_n.honour);
        s_n.honours--;
    }
    s_n.honour[s_n.honours++] = (Honour){ (uint16_t)(year_of(s_n.season) + 1), (uint8_t)what, (uint8_t)won, (uint8_t)lost, 0 };
    if (what == EURO)
        snprintf(cup, sizeof cup, "EURO %d", year_of(s_n.season) + 1);
    else
        snprintf(cup, sizeof cup, "THE %s", what == WORLD ? kFinals[1] + 4 : kCup[what - 2]);
    if (lost < NATIONS)
        snprintf(t, sizeof t, "%s WIN %s, BEATING %s IN THE FINAL.", name_of(won), cup, name_of(lost));
    else
        snprintf(t, sizeof t, "%s WIN %s.", name_of(won), cup);
    LivingCareer_Say(won == s_home, t);
}

/* A finals tournament nobody here played in: groups of four, the best thirds to fill the bracket, knockouts. */
static void tournament(int32_t what, const uint8_t *list, int32_t n)
{
    static Stage s;
    uint8_t drawn[48], o[60];
    const int32_t groups = n / 4, weight = what == WORLD ? 50 : 35;
    memcpy(drawn, list, (size_t)n);
    if (what >= FINALS)                                 /* (the Euro's and the World Cup's were drawn in the summer) */
        finals_groups(drawn, n, NULL, 0);
    memset(&s, 0, sizeof s);
    s.groups = (uint8_t)groups;
    for (int32_t i = 0; i < n; i++)
        s.t[i / 4][s.n[i / 4]++] = drawn[i];
    for (int32_t g = 0; g < groups; g++)
        for (int32_t a = 0; a < 4; a++)
            for (int32_t b = a + 1; b < 4; b++) {
                int32_t x, y;
                score(s.t[g][a], s.t[g][b], 0, &x, &y);
                row_add(s.r[g][a], x, y);
                row_add(s.r[g][b], y, x);
                moves(s.t[g][a], s.t[g][b], x > y ? 1 : x < y ? 0 : 2, 0, weight, 0);
            }
    order_of(&s, o);
    int32_t left = 1;
    while (left * 2 <= n * 3 / 4)
        left *= 2;
    while (left > 1) {                                  /* (the best against the last, and so on in) */
        uint8_t next[32];
        for (int32_t i = 0; i < left / 2; i++)
            next[i] = (uint8_t)knockout(o[i], o[left - 1 - i], 0, left <= 8 && what == WORLD ? 60 : weight, 1);
        left /= 2;
        memcpy(o, next, (size_t)left);
    }
    honour_add(what, o[0], s_n.beat[o[0]]);
}

/* The winner of one the game played: its own record says. */
static int32_t played_winner(uint8_t comp)
{
    extern CompetitionSlotBuffer _primaryCompetitionBuf, _competitionContextBuf, _tertiaryCompetitionContextBuf;
    CompetitionSlotBuffer *const slot[3] = { &_primaryCompetitionBuf, &_competitionContextBuf, &_tertiaryCompetitionContextBuf };
    for (int32_t i = 0; i < 3; i++)
        if (((const DIYCompetition *)slot[i])->field_2E == comp)
            return index_of(slot[i]->tourn.header.winnerTeam);
    return NOBODY;
}

void Nations_SeasonOver(void)
{
    if (!s_ready || !LivingCareer_On() || World_Current() != WORLD_2627 || s_n.season != (int16_t)_currentSeasonShowing)
        return;
    uint16_t x;
    const int32_t skip = s_n.skip;
    home_find();
    Nations_Outcome(&x, &x, &x, &x);
    strengths();
    if (!skip)
        decide();
    if (s_n.state == S_PLAYOFF) {                       /* (never played) */
        const uint8_t *t = s_n.path;
        path_over(knockout(knockout(t[0], t[1], 80, 25, 0), knockout(t[2], t[3], 80, 25, 0), 0, 25, 0));
    }
    memcpy(s_n.before, s_n.points, sizeof s_n.before);
    const int32_t k = phase(), f = k == 1 ? EURO : k == 3 ? WORLD : -1;
    if (f >= 0) {
        finals_ensure(f);
        const int32_t w = !skip && s_n.coach != NOBODY && (f == WORLD || conf_of(s_n.coach) == UEFA)
                              ? played_winner(f == WORLD ? COMPID_worldCup2 : COMPID_europeanChampionships2) : NOBODY;
        if (w != NOBODY && has(s_n.in[f], s_n.ins[f], w))
            fprintf(stderr, "[nations] the finals were the game's\n"), honour_add(f, w, s_n.beat[w]);
        else
            tournament(f, s_n.in[f], f == WORLD ? 48 : 24);
    }
    for (int32_t c = CAF; c < CONFS; c++) {
        static const uint8_t kId[CONFS] = { 0, COMPID_africanNationsCup, COMPID_copaAmerica, COMPID_northAmericanCup, COMPID_asianCup, COMPID_oceaniaCup };
        uint8_t list[60];
        if (!cup_year(c))
            continue;
        const int32_t his = !skip && s_n.cups && s_n.cupConf == c, w = his ? played_winner(kId[c]) : NOBODY;
        if (w != NOBODY)
            honour_add(2 + c, w, c == OFC ? NOBODY : s_n.beat[w]);
        else {
            const int32_t n = cup_teams(c, list);
            tournament(2 + c, list, n);
        }
    }
    s_n.skip = 0;
}

/* ---- a new career, a save -------------------------------------------------------------------------- */

void Nations_Reset(void) { s_ready = 0; }

void Nations_CareerNew(uint32_t seed)
{
    memset(&s_n, 0, sizeof s_n);
    s_ready = 0;
    if (World_Current() != WORLD_2627)
        return;
    teams_find();
    s_n.version = 1;
    s_n.rng = seed ^ 0x4e415453u;
    s_n.season = -1;
    s_n.coach = NOBODY;
    for (int32_t i = 0; i < NATIONS; i++) {
        s_n.points[i] = s_n.before[i] = kNationFirst[i].points;
        const int32_t v = s_team[i] == 0xFFFF ? 0 : LivingCareer_Nation(s_team[i], NULL);
        s_n.level[i] = (uint8_t)(v > 255 ? 255 : v);
    }
    memset(s_n.beat, NOBODY, sizeof s_n.beat);
    s_n.honour[s_n.honours++] = (Honour){ 2026, WORLD, (uint8_t)by_name("SPAIN"), (uint8_t)by_name("ARGENTINA"), 0 };
    s_ready = 1;
}

int32_t Nations_Save(char *hex, int32_t cap)
{
    const int32_t n = (int32_t)sizeof s_n;
    if (!s_ready || World_Current() != WORLD_2627)
        return 0;
    if (hex && cap > 2 * n)
        for (int32_t i = 0; i < n; i++)
            snprintf(hex + 2 * i, 3, "%02x", ((const uint8_t *)&s_n)[i]);
    return n;
}

void Nations_Load(const char *hex, int32_t n, uint32_t seed)
{
    Nations_CareerNew(seed);
    if (!s_ready)
        return;
    if (hex && n == 2 * (int32_t)sizeof s_n) {
        for (int32_t i = 0; i < (int32_t)sizeof s_n; i++) {
            unsigned v = 0;
            sscanf(hex + 2 * i, "%2x", &v);
            ((uint8_t *)&s_n)[i] = (uint8_t)v;
        }
        if (s_n.version == 1) {
            fprintf(stderr, "[nations] loaded: season %d\n", s_n.season);
            return;
        }
        Nations_CareerNew(seed);
    }
    s_n.season = (int16_t)_currentSeasonShowing;        /* (a career from before: this season as it was begun) */
    s_n.skip = 1;
}

/* ---- the pages -------------------------------------------------------------------------------------- */

enum { WHITE = 2, GREEN = 250, RED = 10, YELLOW = 15, ROWS = 20 };    /* (living_career.c's) */
static int32_t s_tab, s_page;

static int32_t now_f(void)                  /* the finals next to come */
{
    const int32_t k = phase();
    return k < 2 ? EURO : WORLD;
}

static int32_t pages(void)
{
    int32_t n = 0;
    if (s_tab == 0)
        return (NATIONS + ROWS - 1) / ROWS;
    if (s_tab == 1) {
        for (int32_t i = 0; i < s_n.stages; i++)
            n += (s_n.stage[i].groups + 5) / 6;
        return n ? n : 1;
    }
    return s_tab == 2 ? 1 : (s_n.honours + ROWS - 1) / ROWS;
}

static int32_t colour_of(int32_t who) { return who == s_home ? GREEN : WHITE; }

static void right(int32_t x, int32_t y, int32_t colour, const char *t) { ModApi_DrawText(x - ModApi_TextWidth(t, 1), y, colour, t, 1); }
static void middle(int32_t x, int32_t y, int32_t colour, const char *t) { ModApi_DrawText(x - ModApi_TextWidth(t, 1) / 2, y, colour, t, 1); }

static void list_all(uint8_t *list)
{
    for (int32_t i = 0; i < NATIONS; i++)
        list[i] = (uint8_t)i;
    ranked(list, NATIONS);
}

static void ranking_draw(int32_t x, int32_t y)
{
    uint8_t now[NATIONS], was[NATIONS], place[NATIONS];
    double old[NATIONS];
    char t[24];
    list_all(now);
    for (int32_t i = 0; i < NATIONS; i++)
        old[i] = s_n.before[i], was[i] = (uint8_t)i;
    sort_by(was, NATIONS, old);
    for (int32_t i = 0; i < NATIONS; i++)
        place[was[i]] = (uint8_t)i;
    ModApi_DrawText(x + 40, y, YELLOW, "TEAM", 1);
    right(x + 235, y, YELLOW, "POINTS");
    right(x + 296, y, YELLOW, "IN A YEAR");
    for (int32_t i = 0; i < ROWS && s_page * ROWS + i < NATIONS; i++) {
        const int32_t k = s_page * ROWS + i, who = now[k], ry = y + 9 + i * 8, up = place[who] - k;
        snprintf(t, sizeof t, "%d", (int)k + 1);
        right(x + 30, ry, WHITE, t);
        ModApi_DrawText(x + 40, ry, colour_of(who), name_of(who), 1);
        ModApi_DrawText(x + 145, ry, 13, kConf[conf_of(who)], 1);
        snprintf(t, sizeof t, "%d", (int)(s_n.points[who] + 50) / 100);
        right(x + 235, ry, WHITE, t);
        snprintf(t, sizeof t, "%s%d", up > 0 ? "+" : "", (int)up);
        right(x + 296, ry, up > 0 ? GREEN : up < 0 ? RED : WHITE, up ? t : "-");
    }
}

static void groups_draw(int32_t x, int32_t y)
{
    static const char *const kWhat[4] = { "", "EURO %d QUALIFYING", "%d WORLD CUP, FIRST ROUND", "%d WORLD CUP QUALIFYING" };
    int32_t page = s_page, i = 0;
    char t[64], h[48];
    for (; i < s_n.stages && page >= (s_n.stage[i].groups + 5) / 6; i++)
        page -= (s_n.stage[i].groups + 5) / 6;
    if (i >= s_n.stages) {
        middle(x + 152, y + 50, WHITE, s_n.skip ? "THE GROUPS ARE DRAWN NEXT SEASON." : "NO QUALIFYING THIS SEASON: THE WORLD CUP IS ON.");
        return;
    }
    const Stage *s = &s_n.stage[i];
    snprintf(h, sizeof h, kWhat[s->kind], year_of(s_n.season) + (s->kind == K_FIRST ? 3 : 2));
    snprintf(t, sizeof t, "%s: %s", kConf[s->conf], h);
    middle(x + 152, y, YELLOW, t);
    for (int32_t c = 0; c < 6 && page * 6 + c < s->groups; c++) {
        const int32_t g = page * 6 + c, one = s->groups == 1, gx = one ? x + 76 : x + (c % 2) * 156, gy = y + 10 + c / 2 * 52,
                      line = !one && s->n[g] > 5 ? 7 : 8;
        uint8_t o[SIZE];
        table(s, g, o);
        if (one)
            snprintf(t, sizeof t, "TABLE");
        else
            snprintf(t, sizeof t, "GROUP %d", (int)g + 1);
        ModApi_DrawText(gx, gy, coachs(s, g) ? GREEN : 13, t, 1);
        right(gx + 108, gy, 13, "P");
        right(gx + 128, gy, 13, "GD");
        right(gx + 148, gy, 13, "PTS");
        for (int32_t k = 0; k < s->n[g]; k++) {
            const uint8_t *r = s->r[g][o[k]];
            const int32_t who = s->t[g][o[k]], ry = gy + 8 + k * line;
            ModApi_DrawText(gx, ry, colour_of(who), name_of(who), 1);
            snprintf(t, sizeof t, "%d", r[P]);
            right(gx + 108, ry, WHITE, t);
            snprintf(t, sizeof t, "%d", r[GF] - r[GA]);
            right(gx + 128, ry, WHITE, t);
            snprintf(t, sizeof t, "%d", 3 * r[W] + r[D]);
            right(gx + 148, ry, WHITE, t);
        }
    }
}

static void finals_draw(int32_t x, int32_t y)
{
    const int32_t f = now_f(), most = f == EURO ? 24 : 48, k = phase();
    const int32_t year = year_of(s_n.season) + (f == EURO ? 2 - k : 4 - k);
    uint8_t list[48];
    char t[64];
    snprintf(t, sizeof t, f == EURO ? "EURO %d" : "%d WORLD CUP", (int)year);
    middle(x + 152, y, YELLOW, t);
    if (s_n.hostYear[f] == year) {
        char h[120] = "HOSTS: ";
        for (int32_t i = 0; i < s_n.hosts[f]; i++)
            snprintf(h + strlen(h), sizeof h - strlen(h), "%s%s", i ? ", " : "", name_of(s_n.host[f][i]));
        if (ModApi_TextWidth(h, 1) > 300 && s_n.hosts[f] == 6) {       /* (2030's: on two lines) */
            snprintf(h, sizeof h, "HOSTS: %s, %s, %s", name_of(s_n.host[f][0]), name_of(s_n.host[f][1]), name_of(s_n.host[f][2]));
            middle(x + 152, y + 10, WHITE, h);
            snprintf(h, sizeof h, "AND %s, %s, %s", name_of(s_n.host[f][3]), name_of(s_n.host[f][4]), name_of(s_n.host[f][5]));
            middle(x + 152, y + 18, WHITE, h);
        } else
            middle(x + 152, y + 10, WHITE, h);
    }
    if (!s_n.ins[f]) {
        middle(x + 152, y + 60, WHITE, "THE TEAMS ARE KNOWN WHEN QUALIFYING IS OVER.");
        return;
    }
    if (k & 1) {                                        /* (this season's: the draw) */
        const int32_t across = f == EURO ? 2 : 3, wide = f == EURO ? 156 : 103, high = f == EURO ? 42 : 35;
        for (int32_t g = 0; g < most / 4; g++) {
            const int32_t gx = x + (f == EURO ? 20 : 2) + g % across * wide, gy = y + 27 + g / across * high;
            snprintf(t, sizeof t, "GROUP %c", 'A' + (int)g);
            ModApi_DrawText(gx, gy, has(s_n.in[f] + 4 * g, 4, s_home) ? GREEN : 13, t, 1);
            for (int32_t i = 0; i < 4; i++)
                ModApi_DrawText(gx, gy + 7 + i * 7, colour_of(s_n.in[f][4 * g + i]), name_of(s_n.in[f][4 * g + i]), 1);
        }
        return;
    }
    memcpy(list, s_n.in[f], s_n.ins[f]);
    ranked(list, s_n.ins[f]);
    snprintf(t, sizeof t, "%d OF %d TEAMS", s_n.ins[f], (int)most);
    middle(x + 152, y + 29, 13, t);
    for (int32_t i = 0; i < s_n.ins[f]; i++)
        ModApi_DrawText(x + 6 + i / 16 * 102, y + 40 + i % 16 * 8, colour_of(list[i]), name_of(list[i]), 1);
}

static void winners_draw(int32_t x, int32_t y)
{
    char t[32];
    ModApi_DrawText(x + 148, y, YELLOW, "WINNERS", 1);
    ModApi_DrawText(x + 226, y, YELLOW, "BEATEN FINALISTS", 1);
    for (int32_t i = 0; i < ROWS; i++) {
        const int32_t k = s_n.honours - 1 - s_page * ROWS - i;
        if (k < 0)
            break;
        const Honour *h = &s_n.honour[k];
        snprintf(t, sizeof t, "%d", h->year);
        ModApi_DrawText(x, y + 9 + i * 8, WHITE, t, 1);
        ModApi_DrawText(x + 31, y + 9 + i * 8, h->what < 2 ? YELLOW : 13, h->what == EURO ? "EUROPEAN CHAMP." : h->what == WORLD ? "WORLD CUP" : kCup[h->what - 2], 1);
        ModApi_DrawText(x + 148, y + 9 + i * 8, colour_of(h->won), name_of(h->won), 1);
        if (h->lost < NATIONS)
            ModApi_DrawText(x + 226, y + 9 + i * 8, colour_of(h->lost), name_of(h->lost), 1);
    }
}

void Nations_PageTab(int32_t tab)
{
    s_tab = tab;
    s_page = 0;
    home_find();
    if (tab == 0 && s_n.coach != NOBODY) {              /* (a coach's: where his team is) */
        uint8_t list[NATIONS];
        list_all(list);
        for (int32_t i = 0; i < NATIONS; i++)
            if (list[i] == s_n.coach)
                s_page = i / ROWS;
    }
    if (tab == 1) {                                     /* (his confederation's first) */
        int32_t at = 0;
        for (int32_t i = 0; i < s_n.stages; i++) {
            if (s_home != NOBODY && s_n.stage[i].conf == conf_of(s_home)) {
                s_page = at;
                for (int32_t g = 0; g < s_n.stage[i].groups; g++)
                    if (has(s_n.stage[i].t[g], s_n.stage[i].n[g], s_home))
                        s_page = at + g / 6;
            }
            at += (s_n.stage[i].groups + 5) / 6;
        }
    }
}

void    Nations_PageOpen(void) { Nations_Step(); Nations_PageTab(0); }
int32_t Nations_PageNow(void) { return s_tab; }
int32_t Nations_PageMore(int32_t by) { return s_page + by >= 0 && s_page + by < pages(); }
void    Nations_PageTurn(int32_t by) { if (Nations_PageMore(by)) s_page += by; }

void Nations_PageDraw(int32_t x, int32_t y)
{
    if (!s_ready || World_Current() != WORLD_2627)
        return;
    if (s_n.skip && s_tab)
        middle(x + 152, y + 50, WHITE, "INTERNATIONAL FOOTBALL STARTS NEXT SEASON.");
    else if (s_tab == 0)
        ranking_draw(x, y);
    else if (s_tab == 1)
        groups_draw(x, y);
    else if (s_tab == 2)
        finals_draw(x, y);
    else
        winners_draw(x, y);
}
#endif
