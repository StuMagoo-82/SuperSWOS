/*
 * living_career.c -- LIVING CAREER, the mod "livingcareer" (bin/mods/livingcareer): World 2026-27
 * careers whose players age, grow, fade and retire. By Stu Magoo Games, GPL-3.0-or-later. The ages
 * are OpenSWOS Career+'s (benefactorr), matched by tools/livingcareer/make_ages.py.
 *
 * THE WORLD. Every club's squad -- its 16 and its players 17.. -- is copied from the world's files
 * when a career starts (or an older save without our section is loaded) into s_club[], each player
 * with an age and a potential, and from then on that copy IS the team files: the engine asks for it
 * wherever it reads one (living_career.h), before its own changes (a pool's identities, the career's
 * transfers: _careerForeignMarketPlayers) go on top. It is saved in the career's "mods" section.
 *
 * A SEASON (LivingCareer_SeasonOver, once, before the next one is set up): the season's transfers
 * are taken into the copy and their list emptied; everyone is a year older; the retired are
 * replaced by youngsters in the same place; a computer club's better squad players move into its 16
 * and its line-up follows; national squads drop the retired and take up better players of the
 * nation; every live copy of a club (its goals kept) and the manager's squad are brought up to date.
 *
 * ABILITY. An outfield player's price index IS the sum of his seven skills (low 3 bits of each
 * nibble; bit 3 marks his best two), a goalkeeper's is his price alone: one step of growth is one
 * skill point and one step of price. Nothing here uses the game's random numbers.
 *
 * Who he is: a player is looked up by name, nationality and position, so a move the engine makes
 * during a season needs no tracking here.
 */
#include "icons.h"
#include "menu_look.h"
#include "living_career.h"
#include "season_extra.h"
#include "world_edit.h"
#include "mod_api.h"
#include "tv_graphics.h"

#if defined(SWOS_SDL_BUILD) && SWOS_WORLDS

#include "bteam.h"
#include "world_finance.h"
#include "career_market.h"
#include "career_params.h"
#include "cpu_repl.h"
#include "diy_competition.h"
#include "endian_helpers.h"
#include "menu_system.h"
#include "mjson.h"
#include "internationals.h"
#include "miniz_swos.h"
#include "teamdb.h"
#include "mods.h"
#include "squad_extras.h"
#include "team_pool.h"
#include "world.h"
#include "world_europe.h"

#include "job_offers.h"
#include "teams.h"

#include <SDL.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SLUG     "livingcareer"
#define PF_OFF   76                     /* a player's record in GetPlayer's view of him */
#define SQUAD    (16 + SQX_MAX)
#define OWN      32
#define FILES    (LC_POOL_FILE + TEAM_POOL_FILES)
#define NATIONAL_FIRST 80
#define NATIONAL_LAST  85
#define GAME_TYPE_CAREER 4
#define WAS       5                     /* a player as he was last season: his price, his 4 skill bytes */
#define WAS_KNOWN 0x80                  /* (was[0]; without it nobody knows) */
#define HIST      8                     /* the manager's: the seasons before, remembered */

extern uint16_t _gameType, _selTeamNumber, _isNationalSelector, _careerNumPlayers;
extern uint16_t _numForeignMarketPlayers2, _pendingForeignPlayerCount, _numSelectedTeams;
extern uint16_t _careerFileBuffer, _teamsLoaded, _currentTeamNumber, _currentSeasonShowing;
extern uint8_t  _tmdFileBuffer[], _currentTeam[], _currentMatchPlayers[];
extern uint8_t  _lastLoadedExtNumber;
extern MarketPlayer _careerForeignMarketPlayers[];
extern TeamFileEx _careerTeam;
extern uint16_t _youreSacked, _retired, _teamNoOfferAccepted, _numNewJobOffers, _numJobOffers, _jobOffersFromRetired;
extern uint16_t _lastNationalityCall, _seasonReview, _exitMenu;
extern uint32_t _teamFundsAccepted;
extern uint8_t  _seasonInformationsArray[];
extern uint16_t _currentSeasonNumber, _gamesPlayed, _numWins, _trophySprites[];
extern void     ManagementRecordInit(void);
extern void    *_countriesTable[];
extern int32_t  Career_PeekTeam(uint16_t teamId, TeamFileEx *out);
extern int32_t  Career_ForEachClub(int32_t (*each)(const TeamFileEx *club, void *ctx), void *ctx);
extern int16_t  IsTeamCodeOkForNationalSelector(uint16_t code);
extern uint32_t CalculateStartingBalance(uint16_t teamId);
extern TeamFileEx *Career_ParkedTeams(uint16_t *count);
extern int32_t Career_WriteOwnPlayer(uint16_t slot, const PlayerFile *player);
extern void    Career_RemovePlayerFromTeamInternal(uint16_t teamNumber, uint16_t playerOrd);
extern void    Career_RemoveInternationalPlayersByMask(uint32_t removeMask);
extern int     DataJson_LoadTeamFileForCountry(int countryNum, unsigned char *buf, int maxTeams);
extern int     DataJson_LoadWorldTeamFile(const char *name, unsigned char *buf, int maxTeams);
extern int32_t DataJson_LoadFileExtras(int32_t file, const char *pool, PlayerFile *out, uint8_t *counts,
                                       int32_t maxTeams, int32_t perClub);

typedef struct {
    PlayerFile p;
    uint8_t    age, pot;                /* (age 0: nobody here) */
    uint8_t    bought;                  /* the manager's: not one of his club's own squad players */
    uint8_t    was[WAS];                /* last season's price | WAS_KNOWN, and his skills (was_get) */
    uint8_t    since;                   /* the year (s_year) he came by a transfer; 0 none */
} LcPlayer;

typedef struct {
    uint16_t file;                      /* its number, or LC_POOL_FILE + a pool's place */
    uint8_t  ordinal;
    uint8_t  n;                         /* 16 + its players 17.. */
    uint8_t  level, levelX;             /* what it was: the mean price of its 16, of its 17.. */
    uint8_t  order[16];                 /* its line-up (TeamFile.playerNumbers) */
    int8_t   name[17];
    uint8_t  size;                      /* how many it had at first */
    uint8_t  dirty, locked;             /* (the market's, while it runs) */
    int32_t  money;                     /* thousands */
    LcPlayer pl[SQUAD];
} LcClub;

typedef struct {
    int8_t   name[23];
    uint8_t  nat, pos;                  /* (with his name, who he is: two may share one) */
    uint8_t  up;                        /* the season up to which he, promoted from the youth team, is not sold; 0 */
    uint8_t  age, pot;
    uint16_t starts, subs;              /* this season's */
    uint16_t fit;                       /* the matches he was here and could have played */
    uint8_t  was[WAS];
    uint8_t  hist[HIST];                /* his price each season before this one, the last first; 0 none */
} LcOwn;

static LcClub  *s_club;
static int32_t  s_clubs, s_cap;
static int32_t *s_at;                   /* [file * 256 + ordinal]: its place in s_club + 1 */
static LcOwn    s_own[OWN];
static uint16_t s_matches;              /* the career club's, this season */
static uint32_t s_seed, s_rng;
static uint32_t s_generation = 1;
static int32_t  s_ready;
static uint8_t  s_year = 1;             /* the career's years, from 1 */

/* the summer's news (LivingCareer's careerBeforeContinue) */
static char     s_news[1400];
static char     s_youthNews[1000];      /* the youth team's, on a page of its own */
static int32_t  s_hasNews;
static void     news_show(void);
static void     loans_match(void);
static LcClub  *edit_begin(void);
static void     edit_end(LcClub *was);
static void     say_ok(const char *title, const char *text);
static const char *money(char *out, size_t cap, int32_t thousands);
static int32_t price_limit(int32_t k);
extern int64_t Money_Period(int64_t v);
extern void    Money_Short(int64_t v, char *out, uint32_t cap);
static uint16_t s_newsTeam;             /* whose: not told at another club */

/* ---- small things ------------------------------------------------------------------------ */

/* The worlds it knows: 2026-27, Europe 1984-85, and 96/97 itself (CLASSIC CAREER; not another season's teams laid over
 * it). The two old ones have sixteen men a club, transfers open all year and the money of their time. */
static int32_t europe84(void) { return World_Current() == WORLD_8485; }
static int32_t classic_world(void) { return (World_Current() == WORLD_9697 && !TeamDb_SeasonYear()) || europe84(); }

/* A file of teams that is no country of this world: custom teams, team packs. 1984-85 is Europe's thirty-two countries
 * (99 is East Germany) and the national teams; the game would read 96/97's clubs for the others. */
static int32_t no_country(int32_t file)
{
    extern const uint8_t *WorldData8485_ContinentCountries(uint8_t region);
    if (!europe84() || file >= 186 || (file >= 80 && file <= 85))
        return file >= 99 && file < 186;
    const uint8_t *c = WorldData8485_ContinentCountries(80);
    for (; c && *c != 255; c++)
        if (*c == file)
            return 0;
    return 1;
}
static int32_t world_known(void) { return World_Current() == WORLD_2627 || classic_world(); }

int32_t LivingCareer_On(void) { return s_ready && _gameType == GAME_TYPE_CAREER && Mods_IsOn(SLUG) && world_known(); }

/* The UEFA Cup's final over two legs, home and away, as it was till 1997: 96/97's cup and 1984-85's had the one match.
 * At the start, the tables laid (frontend.c). Not with a mod's European cups or a team database's season in 96/97's
 * place. A career keeps the cups it was started with till its next season end. */
extern CompetitionLeaguePhase *World_LeaguePhaseCups(const uint8_t (**places)[4], int32_t *count);
void LivingCareer_PeriodCups(void)
{
    enum { ONE_MATCH = 20, TWO_LEGS = -108 };       /* (roundRuleFlags: what the cup's other rounds have) */
    const uint8_t (*places)[4];
    int32_t n = 0;
    CompetitionCup *cup = NULL;
    if (!Mods_IsOn(SLUG))
        return;
    if (europe84()) {
        const WorldEuropeKO *ko = World_EuropeKnockouts();
        cup = ko ? ko->cup[2] : NULL;
    } else if (classic_world() && !World_LeaguePhaseCups(&places, &n)) {
        extern CompetitionCup _uefaCup;
        cup = &_uefaCup;
    }
    for (int32_t i = cup ? 5 : 0; i > 0; i--)
        if (cup->roundRuleFlags[i]) {               /* (its last round) */
            if (cup->roundRuleFlags[i] == ONE_MATCH && cup->roundRuleFlags[i - 1] == TWO_LEGS) {
                cup->roundRuleFlags[i] = TWO_LEGS;
                fprintf(stderr, "[living] the UEFA Cup's final is over two legs\n");
            }
            return;
        }
}

static int32_t on(void)
{
    return s_ready && _gameType == GAME_TYPE_CAREER && Mods_IsOn(SLUG) && world_known();
}

/* A classic career that lives: 96/97 or 1984-85 with its players' ages, squads past 16, one move a season. */
int32_t LivingCareer_Classic(void) { return on() && classic_world(); }

uint32_t LivingCareer_Generation(void) { return (on() ? s_generation : 0) + WorldEdit_Key() * 0x100000u; }   /* (the edited world's too) */

static void changed(void)
{
    if (++s_generation == 0)
        s_generation = 1;
    _teamsLoaded = 0;
}

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ x >> 16;
}
static uint32_t rnd(uint32_t n)         /* 0 .. n - 1 */
{
    s_rng += 0x9e3779b9u;
    return n ? (uint32_t)((uint64_t)mix(s_rng) * n >> 32) : 0;
}
/* a number from a bell curve around 0, about two thirds of them within +-sd (in tenths) */
static int32_t bell(int32_t sdTenths)
{
    int32_t s = 0;
    for (int32_t i = 0; i < 6; i++)
        s += (int32_t)rnd(2001) - 1000;
    return s * sdTenths / 14140;        /* (six uniforms: sd 1414) */
}
static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

static int32_t here(const PlayerFile *p) { return p->playerName[0] && (uint8_t)p->playerName[0] != 0xFF; }
static int32_t position(const PlayerFile *p) { return (p->positionAndFace & PF_POSITION_MASK) >> 5; }
static int32_t role(int32_t pos) { return pos == 0 ? 0 : pos <= 3 ? 1 : pos <= 6 ? 2 : 3; }
static int32_t same_name(const int8_t *a, const int8_t *b) { return strncmp((const char *)a, (const char *)b, 23) == 0; }
/* The same man: his name, his nation, his position (none of them ever changes; two of a name differ somewhere). */
static int32_t same_man(const PlayerFile *a, const PlayerFile *b)
{
    return same_name(a->playerName, b->playerName) && a->nationality == b->nationality &&
           ((a->positionAndFace ^ b->positionAndFace) & PF_POSITION_MASK) == 0;
}
static int32_t is_national(int32_t file) { return file >= NATIONAL_FIRST && file <= NATIONAL_LAST; }

static uint32_t fnv(uint32_t h, const uint8_t *b, int32_t n)
{
    for (int32_t i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}
static uint32_t name_hash(const PlayerFile *p);
static int32_t  position(const PlayerFile *p);
static uint32_t man_hash(const PlayerFile *p) { return mix(name_hash(p) ^ 0x4d414eu ^ (uint32_t)(position(p) + 1) << 24); }
static uint32_t name_hash(const PlayerFile *p)
{
    const uint8_t t[2] = { 0, (uint8_t)p->nationality };
    return fnv(fnv(2166136261u, (const uint8_t *)p->playerName, (int32_t)strnlen((const char *)p->playerName, 23)), t, 2);
}

/* ---- skills ------------------------------------------------------------------------------ */

static void skills_get(const PlayerFile *p, uint8_t s[7])
{
    s[0] = (uint8_t)p->passing & 15;
    s[1] = (uint8_t)p->velocityHeading >> 4;  s[2] = (uint8_t)p->velocityHeading & 15;
    s[3] = (uint8_t)p->tacklingControl >> 4;  s[4] = (uint8_t)p->tacklingControl & 15;
    s[5] = (uint8_t)p->speedFinishing >> 4;   s[6] = (uint8_t)p->speedFinishing & 15;
}
static void skills_set(PlayerFile *p, const uint8_t s[7])
{
    p->passing = (int8_t)s[0];
    p->velocityHeading = (int8_t)(s[1] << 4 | s[2]);
    p->tacklingControl = (int8_t)(s[3] << 4 | s[4]);
    p->speedFinishing = (int8_t)(s[5] << 4 | s[6]);
}

static void was_set(uint8_t was[WAS], const PlayerFile *p)
{
    was[0] = (uint8_t)((uint8_t)p->price | WAS_KNOWN);
    was[1] = (uint8_t)p->passing;
    was[2] = (uint8_t)p->velocityHeading;
    was[3] = (uint8_t)p->tacklingControl;
    was[4] = (uint8_t)p->speedFinishing;
}

/* `by` steps better or worse: a skill point and a step of price each. */
static void ability_change(PlayerFile *p, int32_t by)
{
    if (position(p) == 0) {
        p->price = (int8_t)clamp((uint8_t)p->price + by, 1, 49);
        return;
    }
    uint8_t s[7];
    skills_get(p, s);
    for (; by; by += by > 0 ? -1 : 1) {
        uint32_t w[7], all = 0;
        for (int32_t k = 0; k < 7; k++) {
            const uint32_t v = s[k] & 7;
            if (by > 0)                 /* (what he is good at, mostly) */
                w[k] = v >= 7 ? 0 : 2 + 2 * v + (s[k] & 8 ? 6 : 0);
            else                        /* (his legs first) */
                w[k] = v == 0 ? 0 : k == 5 ? 12 : 2 + v;
            all += w[k];
        }
        if (!all)
            break;
        uint32_t r = rnd(all);
        int32_t k = 0;
        while (r >= w[k])
            r -= w[k++];
        s[k] = (uint8_t)(by > 0 ? s[k] + 1 : s[k] - 1);
    }
    skills_set(p, s);
    int32_t sum = 0;
    for (int32_t k = 0; k < 7; k++)
        sum += s[k] & 7;
    p->price = (int8_t)sum;
}

/* ---- ages, potential ---------------------------------------------------------------------- */

static uint8_t *s_ages;                 /* ages2627.bin: "LCA1", count, { hash, age } by hash; ages9697.bin: "LCA2",
                                         * { hash, age, the best he becomes or 0 } */
static uint32_t s_agesN, s_agesOne;
static int32_t  s_agesOf = -1;          /* the world they are of */

static void ages_read(void)
{
    char path[1024];
    uint32_t len = 0;
    const char *dir = ModApi_ModDir(SLUG);
    if (s_agesOf != (int32_t)World_Current()) {
        free(s_ages);
        s_ages = NULL;
        s_agesOf = (int32_t)World_Current();
    }
    if (s_ages || !dir)
        return;
    snprintf(path, sizeof path, "%s/%s", dir, europe84() ? "ages8485.bin" : World_Icons() ? "agesicons.bin" : classic_world() ? "ages9697.bin" : "ages2627.bin");
    s_ages = (uint8_t *)ModApi_ReadFile(path, &len);
    if (!s_ages || len < 8 || (memcmp(s_ages, "LCA1", 4) != 0 && memcmp(s_ages, "LCA2", 4) != 0)) {
        fprintf(stderr, "[living] no %s: ages are guessed\n", path);
        free(s_ages);
        s_ages = NULL;
        return;
    }
    memcpy(&s_agesN, s_ages + 4, 4);
    s_agesOne = s_ages[3] == '2' ? 6 : 5;
    if (s_agesN > (len - 8) / s_agesOne)
        s_agesN = (len - 8) / s_agesOne;
}

static int32_t age_row(const PlayerFile *p, uint8_t pos, uint8_t price, int32_t *best)
{
    const uint8_t t[4] = { 0, (uint8_t)p->nationality, pos, price };
    const uint32_t h = fnv(fnv(2166136261u, (const uint8_t *)p->playerName,
                               (int32_t)strnlen((const char *)p->playerName, 23)), t, 4);
    uint32_t lo = 0, hi = s_ages ? s_agesN : 0;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        uint32_t v;
        const uint8_t *r = s_ages + 8 + mid * s_agesOne;
        memcpy(&v, r, 4);
        if (v == h) {
            *best = s_agesOne == 6 ? r[5] : 0;
            return r[4];
        }
        if (v < h) lo = mid + 1; else hi = mid;
    }
    return 0;
}

/* As he is in the world's data; else by name and nation alone (make_ages.py's rows of position and
 * price 255), for data that has been brought up to date since: a new price or place, the same man. */
static int32_t age_known(const PlayerFile *p, int32_t *best)
{
    const int32_t age = age_row(p, (uint8_t)position(p), (uint8_t)p->price, best);
    return age || classic_world() ? age : age_row(p, 255, 255, best);
}

static uint8_t age_guess(const PlayerFile *p)      /* (the same player, the same guess) */
{
    const uint32_t h = mix(name_hash(p));
    return (uint8_t)(19 + (h % 8 + (h >> 8) % 8));  /* 19 .. 33, most 24 .. 28 */
}

/* A goalkeeper's years come later. */
static int32_t body_age(int32_t age, int32_t pos) { return pos == 0 ? age - 4 : age; }

/* What a player of this age and price, already here when the career starts, may become. */
static uint8_t potential_first(const PlayerFile *p, int32_t age)
{
    const int32_t price = (uint8_t)p->price, left = 25 - body_age(age, position(p));
    if (left <= 0)
        return (uint8_t)price;
    int32_t pot = price + left * 8 / 10 + bell(left * 8);
    if (price >= 34)                    /* (already one of the best: less to come) */
        pot = price + (pot - price) / 2;
    if (classic_world() && price >= 18)     /* (who became a star is known: ages9697.bin, ages8485.bin) */
        pot = price + (pot - price) * (price >= 26 ? (europe84() ? 10 : 30) : europe84() ? 25 : 50) / 100;
    else if (classic_world())               /* (1984-85 has more young men of a good level to begin with) */
        pot = price + (pot - price) * (europe84() ? 45 : 70) / 100;
    if (classic_world() && pot > 35)
        pot = price > 35 ? price : 35;
    return (uint8_t)clamp(pot, price, 48 > price ? 48 : price);
}

/* A real star to be: this career's luck with him (the same for his club's and his nation's copy). Half get all of it,
 * most of the others nearly; one in five falls well short. */
static uint8_t star_best(const PlayerFile *p, int32_t best)
{
    const int32_t price = (uint8_t)p->price;
    const uint32_t h = mix(name_hash(p) ^ s_seed ^ 0x53544152u), k = h % 100;
    best -= k < 50 ? 0 : k < 80 ? 1 + (int32_t)((h >> 8) % 3) : 5 + (int32_t)((h >> 8) % 6);
    return (uint8_t)(best > price ? best : price);
}

/* ---- the copy of the world ---------------------------------------------------------------- */

static LcClub *club_at(int32_t file, int32_t ordinal)
{
    if (!s_at || file < 0 || file >= FILES || ordinal < 0 || ordinal > 255)
        return NULL;
    const int32_t i = s_at[file * 256 + ordinal];
    return i ? &s_club[i - 1] : NULL;
}

/* The club playing in a team id's place: a pooled country's may hold another's identity. */
static LcClub *club_of(uint16_t team)
{
    const uint8_t file = (uint8_t)(team >> 8), ordinal = (uint8_t)team;
    const uint8_t country = World_FileCountry(file);
    const TeamPoolState *st = TeamPool_State(country);
    if (st && st->init) {
        const uint16_t slot = World_Slot(file, ordinal);
        const uint16_t id = slot < TEAM_POOL_SLOTS && st->map[slot] ? (uint16_t)(st->map[slot] - 1) : slot;
        if (id >= TEAM_POOL_SLOTS) {
            int32_t n = 0;
            const TeamPool *tp = World_TeamPools(&n);
            for (int32_t i = 0; i < n; i++)
                if (tp[i].country == country)
                    return club_at(LC_POOL_FILE + i, id - TEAM_POOL_SLOTS);
            return NULL;
        }
        if (id != slot)
            return club_at(id >= 256 ? World_SecondFile(country) : country, id & 255);
    }
    return club_at(file, ordinal);
}

static void world_free(void)
{
    s_ready = 0;
    s_clubs = 0;
    if (s_at)
        memset(s_at, 0, FILES * 256 * sizeof *s_at);
}

static LcClub *club_add(int32_t file, int32_t ordinal)
{
    if (!s_at)
        s_at = (int32_t *)calloc(FILES * 256, sizeof *s_at);
    if (s_clubs == s_cap) {
        const int32_t cap = s_cap ? s_cap * 2 : 3072;
        LcClub *c = (LcClub *)realloc(s_club, (size_t)cap * sizeof *c);
        if (!c)
            return NULL;
        s_club = c;
        s_cap = cap;
    }
    if (!s_at)
        return NULL;
    LcClub *c = &s_club[s_clubs++];
    memset(c, 0, sizeof *c);
    c->file = (uint16_t)file;
    c->ordinal = (uint8_t)ordinal;
    s_at[file * 256 + ordinal] = s_clubs;
    return c;
}

static void player_clean(PlayerFile *p)  /* (a season's marks off him) */
{
    memset(p->goalStats, 0, sizeof p->goalStats);
    p->cardsInjuries = 0;
    p->cachedMatchValue = 0;
    p->form = 0;
    p->positionAndFace &= (uint8_t)~(PF_INFORM | PF_LOAN | PF_TRIALIST);
}

static void player_first(LcPlayer *l, const PlayerFile *p)
{
    memset(l, 0, sizeof *l);
    l->p = *p;
    if (!here(p))
        return;
    int32_t best = 0;
    const int32_t known = age_known(p, &best);
    l->age = (uint8_t)(known ? known : age_guess(p));
    l->pot = best ? star_best(p, best) : potential_first(p, l->age);
}

static int32_t level_of(const LcClub *c, int32_t from, int32_t to)
{
    int32_t sum = 0, n = 0;
    for (int32_t i = from; i < to; i++)
        if (here(&c->pl[i].p))
            sum += (uint8_t)c->pl[i].p.price, n++;
    return n ? (sum + n / 2) / n : 0;
}

static void markets_first(void);
static void classic_squads(void);
static void shirt_free(LcClub *c, int32_t at);
static int32_t signed_now(const PlayerFile *p);

/* Every club as the world's files have it. */
static void base_begin(void), base_end(void), base_club(int32_t file, const TeamFileEx *t);
static int32_t world_as_filed(void)
{
    uint8_t    *buf = (uint8_t *)malloc(2 + 256 * sizeof(TeamFileEx));
    PlayerFile *ex = (PlayerFile *)malloc(256 * SQX_MAX * sizeof *ex);
    uint8_t     counts[256];
    int32_t     pools = 0;
    const TeamPool *tp = World_TeamPools(&pools);
    const uint32_t t0 = SDL_GetTicks();
    world_free();
    ages_read();
    base_begin();
    for (int32_t file = 0; buf && ex && file < LC_POOL_FILE + pools; file++) {
        const char *pool = file >= LC_POOL_FILE ? tp[file - LC_POOL_FILE].json : NULL;
        if (no_country(file) || (file >= 200 && !pool))   /* (custom teams, team packs) */
            continue;
        const int32_t n = pool ? DataJson_LoadWorldTeamFile(pool, buf, 256) : DataJson_LoadTeamFileForCountry(file, buf, 256);
        if (n <= 0)
            continue;
        if (DataJson_LoadFileExtras(file, pool, ex, counts, 256, SQX_MAX) < 0)
            memset(counts, 0, sizeof counts);
        const TeamFileEx *t = (const TeamFileEx *)(buf + 2);
        for (int32_t i = 0; i < n; i++) {
            LcClub *c = club_add(file, i);
            if (!c)
                break;
            base_club(file, &t[i]);
            c->n = c->size = (uint8_t)(16 + counts[i]);
            memcpy(c->name, t[i].team.teamName, 16);
            for (int32_t k = 0; k < 16; k++) {
                c->order[k] = t[i].team.playerNumbers[k] & 15;
                player_first(&c->pl[k], &t[i].players[k]);
            }
            for (int32_t k = 0; k < counts[i]; k++)
                player_first(&c->pl[16 + k], &ex[i * SQX_MAX + k]);
            c->level = (uint8_t)level_of(c, 0, 16);
            c->levelX = (uint8_t)level_of(c, 16, c->n);
        }
    }
    base_end();
    if (classic_world())
        classic_squads();
    markets_first();
    free(buf);
    free(ex);
    fprintf(stderr, "[living] %d clubs read from the world's files (%u ms)\n", (int)s_clubs,
            (unsigned)(SDL_GetTicks() - t0));
    return s_clubs > 0;
}

/* The same with the player's edits (EDIT WORLD), laid over it once ages and the rest have been found by the real names. */
static int32_t world_first(void)
{
    WorldEdit_Suspend(1);
    const int32_t ready = world_as_filed();
    WorldEdit_Suspend(0);
    for (int32_t i = 0; WorldEdit_Key() && i < s_clubs; i++) {
        LcClub *c = &s_club[i];
        if (c->file >= LC_POOL_FILE)
            continue;
        WorldEdit_TeamName(c->file, c->ordinal, c->name);
        for (int32_t k = 0; k < c->n; k++)
            WorldEdit_Player(c->file, c->ordinal, &c->pl[k].p);
    }
    return ready;
}

/* ---- finding a player --------------------------------------------------------------------- */

#define HASHES 262144u
static int32_t *s_head, *s_next;        /* by name_hash: club * SQUAD + place + 1 */
static int32_t *s_nat[256], s_natN[256];   /* a nation's players in clubs */
static int32_t *s_natAll;

#define PL(id) (&s_club[(id) / SQUAD].pl[(id) % SQUAD])

/* Names made since the index was: they are in no club of it yet, and two youngsters of one intake drew the same
 * (two ENZO TCHAOUNAs at Boulogne; SuperSWOS beta 17). A bit a name, by its hash: a false one only means
 * another draw. */
static LcPlayer *find(const PlayerFile *p);
static uint8_t s_made[1 << 13];
static uint8_t s_iconIn[1 << 17];       /* (ICONS: who is in the world, wherever he has moved to since the index was made) */
static uint32_t icon_bit(const PlayerFile *p) { return mix(name_hash(p) ^ 0x49434fu) & ((sizeof s_iconIn << 3) - 1); }
/* He bears the name of a man of ICONS' lists, of whatever nation: nobody made up is given one. */
static uint32_t name_alone(const PlayerFile *p) { return fnv(2166136261u, (const uint8_t *)p->playerName, (int32_t)strnlen((const char *)p->playerName, 23)); }
static int hash_order(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}
static int32_t icon_name(const PlayerFile *p)
{
    static uint32_t *all;
    static int32_t n;
    if (!all && (all = (uint32_t *)malloc(((size_t)Icons_All() + 1) * sizeof *all)) != NULL) {
        for (int32_t id = 0; id < Icons_All(); id++) {
            IconMan m;
            if (Icons_Man(id, &m))
                all[n++] = name_alone(&m.p);
        }
        qsort(all, (size_t)n, sizeof *all, hash_order);
    }
    const uint32_t h = name_alone(p);
    return n && bsearch(&h, all, (size_t)n, sizeof h, hash_order) != NULL;
}
static int32_t name_taken(const PlayerFile *p)
{
    const uint32_t h = name_hash(p) & ((sizeof s_made << 3) - 1);
    return (World_Icons() && icon_name(p)) || find(p) != NULL || (s_made[h >> 3] >> (h & 7) & 1);
}
static void name_took(const PlayerFile *p)
{
    const uint32_t h = name_hash(p) & ((sizeof s_made << 3) - 1);
    s_made[h >> 3] |= (uint8_t)(1 << (h & 7));
    if (World_Icons())
        s_iconIn[icon_bit(p) >> 3] |= (uint8_t)(1 << (icon_bit(p) & 7));
}

static int32_t index_make(void)
{
    memset(s_made, 0, sizeof s_made);
    memset(s_iconIn, 0, sizeof s_iconIn);
    const int32_t all = s_clubs * SQUAD;
    s_head = (int32_t *)calloc(HASHES, sizeof *s_head);
    s_next = (int32_t *)calloc((size_t)all + 1, sizeof *s_next);
    s_natAll = (int32_t *)malloc(((size_t)all + 1) * sizeof *s_natAll);
    if (!s_head || !s_next || !s_natAll)
        return 0;
    memset(s_natN, 0, sizeof s_natN);
    for (int32_t pass = 0; pass < 2; pass++) {
        if (pass) {
            int32_t at = 0;
            for (int32_t k = 0; k < 256; k++) {
                s_nat[k] = s_natAll + at;
                at += s_natN[k];
                s_natN[k] = 0;
            }
        }
        for (int32_t c = 0; c < s_clubs; c++) {
            if (is_national(s_club[c].file))
                continue;
            for (int32_t i = 0; i < s_club[c].n; i++) {
                const PlayerFile *p = &s_club[c].pl[i].p;
                const uint8_t nat = (uint8_t)p->nationality;
                if (!here(p))
                    continue;
                if (pass && World_Icons())
                    s_iconIn[icon_bit(p) >> 3] |= (uint8_t)(1 << (icon_bit(p) & 7));
                if (pass) {
                    const int32_t id = c * SQUAD + i;
                    const uint32_t h = name_hash(p) & (HASHES - 1);
                    s_next[id] = s_head[h];
                    s_head[h] = id + 1;
                    s_nat[nat][s_natN[nat]] = id;
                }
                s_natN[nat]++;
            }
        }
    }
    if (_gameType == GAME_TYPE_CAREER)              /* (the managed club's own, as it is now) */
        for (int32_t i = 0; i < 16; i++) {
            const PlayerFile *p = &_careerTeam.players[i];
            if (here(p))
                name_took(p);
        }
    return 1;
}

static void index_free(void)
{
    free(s_head); free(s_next); free(s_natAll);
    s_head = s_next = s_natAll = NULL;
}

/* Him in a club: his name and nation, his position, the price nearest. NULL: nowhere. */
static LcPlayer *find(const PlayerFile *p)
{
    LcPlayer *best = NULL;
    int32_t bestD = 0;
    for (int32_t id = s_head ? s_head[name_hash(p) & (HASHES - 1)] : 0; id; id = s_next[id - 1]) {
        LcPlayer *l = PL(id - 1);
        if (l->p.nationality != p->nationality || !same_name(l->p.playerName, p->playerName))
            continue;
        const int32_t d = abs((uint8_t)l->p.price - (uint8_t)p->price) + (position(&l->p) != position(p) ? 100 : 0);
        if (!best || d < bestD)
            best = l, bestD = d;
    }
    return best;
}

/* ---- a year ------------------------------------------------------------------------------- */

/* How much of a season he played, 0 .. 100: `starts` and `subs` of the club's s_matches, of which he was there
 * and fit for `fit`. Four starts in five are a whole season, a substitute's game is worth a little under half. The
 * matches he could not play in (hurt, suspended, not here yet) count half: they help and harm nobody. */
static int32_t played(int32_t starts, int32_t subs, int32_t fit, int32_t season)
{
    const int32_t all = season && s_matches < 12 ? 12 : s_matches, missed = all - (fit < all ? fit : all);
    return all ? clamp((starts * 100 + subs * 45 + missed * 40) * 10 / (all * 8), 0, 100) : 50;
}

/* play: 0 never .. 100 always. `ours`: a season in the manager's care, where games are what makes a player: without
 * them he hardly grows, and until 23 what he might have become goes too, a part of it every such year, for good. (The
 * other clubs' men and the youth team's lads, who have their own matches: as `play` says, no more.) */
static int32_t s_held;                  /* (the last one grown lost some of it) */
static void grow_years(LcPlayer *l, int32_t play, int32_t ours)
{
    const int32_t pos = position(&l->p);
    was_set(l->was, &l->p);
    l->age++;
    const int32_t age = body_age(l->age, pos), price = (uint8_t)l->p.price, room = (int32_t)l->pot - price;
    int32_t by100 = 0;                  /* hundredths of a step */
    if (age <= 27) {
        if (room > 0) {
            const int32_t rate = age <= 19 ? 30 : age <= 22 ? 34 : 38;
            by100 = room * rate * (ours ? 4 + play * 121 / 100 : 25 + play) / 100;     /* (training alone: a quarter; ours next to none) */
            by100 = clamp(by100 * (70 + (int32_t)rnd(61)) / 100, 0, 600);
        }
        if (rnd(100) < 6)               /* (a late surprise, or one who was never that good) */
            l->pot = (uint8_t)clamp(l->pot + (rnd(2) ? 2 : -2), price > 4 ? price - 2 : 2, 48);
    } else if (age <= 30) {
        if (rnd(100) < 24)
            by100 = rnd(2) ? 100 : -100;
    } else {
        by100 = -((age - 30) * 48 + 6) * (50 + (int32_t)rnd(101)) / 100;
    }
    if (price >= 47 && by100 > 0)
        by100 = 0;
    const int32_t by = by100 >= 0 ? (by100 + (int32_t)rnd(100)) / 100 : -((-by100 + (int32_t)rnd(100)) / 100);
    if (by)
        ability_change(&l->p, by);
    if (age > 27)
        l->pot = (uint8_t)l->p.price;
    s_held = 0;
    if (ours && l->age <= 23 && play < 40 && l->pot > l->p.price) {
        const int32_t lost100 = ((int32_t)l->pot - (uint8_t)l->p.price) * 20 * (40 - play) / 40;
        s_held = (lost100 + (int32_t)rnd(100)) / 100;
        l->pot = (uint8_t)(l->pot - s_held);
    }
}
static void grow_old(LcPlayer *l, int32_t play) { grow_years(l, play, 0); }

/* SWOS_LIVING_TEST_GROW=1: what lads of 17 and overall 10 become, by their games (the mean of 20000 each). */
static void test_grow(void)
{
    static const uint8_t pots[] = { 20, 30, 40 }, starts_[] = { 40, 32, 20, 10, 4, 0 };
    if (!getenv("SWOS_LIVING_TEST_GROW"))
        return;
    const uint32_t kept = s_rng;
    const uint16_t was = s_matches;
    s_matches = 40;
    for (int32_t a = 0; a < 3; a++)
        for (int32_t b = 0; b < 8; b++) {       /* (6: none till 21, then all; 7: the youth team till 19, then all) */
            int32_t sum[12] = { 0 };
            for (int32_t k = 0; k < 20000; k++) {
                LcPlayer l;
                memset(&l, 0, sizeof l);
                l.p.positionAndFace = (uint8_t)(7 << 5);
                const uint8_t sk[7] = { 1, 8 + 3, 1, 0, 1, 2, 8 + 2 };
                skills_set(&l.p, sk);
                l.p.price = 10; l.age = 17; l.pot = pots[a];
                for (int32_t y = 0; y < 11; y++) {
                    sum[y] += (uint8_t)l.p.price;
                    if (b == 7 && l.age < 19) { grow_old(&l, 50); continue; }
                    grow_years(&l, played(b == 6 ? (l.age < 21 ? 0 : 40) : b == 7 ? 40 : starts_[b], 0, 40, 1), 1);
                }
            }
            fprintf(stderr, "[living] test: ceiling %d, %s%d of 40: at 19 %.1f, 21 %.1f, 23 %.1f, 25 %.1f, 27 %.1f\n", pots[a],
                    b == 6 ? "none to 21 then " : b == 7 ? "youth to 19 then " : "starts ", b > 5 ? 40 : starts_[b],
                    sum[2] / 20000., sum[4] / 20000., sum[6] / 20000., sum[8] / 20000., sum[10] / 20000.);
        }
    s_matches = was;
    s_rng = kept;
}

static int32_t retires(const LcPlayer *l, int32_t play)
{
    static const uint8_t k[] = { 4, 9, 18, 32, 50, 70, 85, 95 };     /* 33 .. 40 */
    const int32_t age = body_age(l->age, position(&l->p)) + (position(&l->p) == 0 ? 1 : 0);
    if (age < 33)
        return 0;
    int32_t pct = k[age > 40 ? 7 : age - 33];
    if (play >= 80 && age < 38)
        pct = pct * 2 / 3;
    if ((uint8_t)l->p.price <= 6)       /* (no club for him) */
        pct += 15;
    return (int32_t)rnd(100) < pct;
}

/* A computer club's man who drops out of the game before his time: from 27 on the lists thin out
 * every year, the ones who are not good enough first. */
static int32_t drops_out(const LcPlayer *l, int32_t level)
{
    const int32_t age = body_age(l->age, position(&l->p)), above = (uint8_t)l->p.price - level;
    if (age < 26 || (uint8_t)l->p.price >= 34)
        return 0;
    const int32_t per1000 = (age < 29 ? 70 : 95) * (above <= -3 ? 18 : above < 2 ? 11 : above < 6 ? 5 : 1) / 10;
    return (int32_t)rnd(1000) < per1000;
}

/* ---- the world as its files have it: whom the new ones are like, for as long as a career lasts -------------
 *
 * Every club's sixteen as the world began: their names, for the new players' (each generation from the real ones, not
 * from the last one's), and what was where -- the best players by nation and by position, and how a position's men stand
 * to their club's level (a goalkeeper below it, an attacker above). Read at a career's start and at a load; not saved. */
typedef struct { uint8_t nat, price; char name[23]; } LcBase;
enum { BASE_HASHES = 1 << 17, GEM = 36 };
static LcBase  *s_base;
static int32_t  s_baseN, s_baseCap, s_baseAt[257];      /* by nation, once base_end has sorted them */
static uint8_t *s_baseName;                             /* the full names, a bit by hash */
static int32_t  s_basePos[8], s_basePosN[8], s_baseGems[256], s_baseGood[256], s_baseGemN, s_baseGoodN, s_basePosGems[8];

static void base_begin(void)
{
    s_baseN = s_baseGemN = s_baseGoodN = 0;
    memset(s_basePos, 0, sizeof s_basePos);
    memset(s_basePosN, 0, sizeof s_basePosN);
    memset(s_baseGems, 0, sizeof s_baseGems);
    memset(s_baseGood, 0, sizeof s_baseGood);
    memset(s_basePosGems, 0, sizeof s_basePosGems);
    memset(s_baseAt, 0, sizeof s_baseAt);
}

static void base_club(int32_t file, const TeamFileEx *t)
{
    int32_t level = 0, n = 0;
    if (is_national(file))
        return;
    if (s_baseN + 16 > s_baseCap) {
        LcBase *b = (LcBase *)realloc(s_base, (size_t)(s_baseCap + 8192) * sizeof *b);
        if (!b)
            return;
        s_base = b;
        s_baseCap += 8192;
    }
    for (int32_t i = 0; i < 16; i++)
        if (here(&t->players[i]))
            level += (uint8_t)t->players[i].price, n++;
    if (!n)
        return;
    level = level / n;
    for (int32_t i = 0; i < 16; i++) {
        const PlayerFile *p = &t->players[i];
        const int32_t price = (uint8_t)p->price, pos = position(p), nat = (uint8_t)p->nationality;
        if (!here(p))
            continue;
        LcBase *b = &s_base[s_baseN++];
        b->nat = (uint8_t)nat;
        b->price = (uint8_t)price;
        snprintf(b->name, sizeof b->name, "%.22s", (const char *)p->playerName);
        if (level >= 16)
            s_basePos[pos] += (price - level) * 10, s_basePosN[pos]++;
        if (price >= GEM)
            s_baseGems[nat]++, s_baseGemN++, s_basePosGems[pos]++;
        if (price >= 28)
            s_baseGood[nat]++, s_baseGoodN++;
    }
}

static int base_order(const void *a, const void *b)     /* (a nation's: its best first) */
{
    const LcBase *x = (const LcBase *)a, *y = (const LcBase *)b;
    return x->nat != y->nat ? (int)x->nat - (int)y->nat : x->price != y->price ? (int)y->price - (int)x->price : strcmp(x->name, y->name);
}

static uint32_t base_hash(const char *n) { return fnv(2166136261u, (const uint8_t *)n, (int32_t)strlen(n)) & (BASE_HASHES - 1); }

static void base_end(void)
{
    if (!s_baseName)
        s_baseName = (uint8_t *)malloc(BASE_HASHES / 8);
    if (s_baseName)
        memset(s_baseName, 0, BASE_HASHES / 8);
    if (s_baseN)
        qsort(s_base, (size_t)s_baseN, sizeof *s_base, base_order);
    for (int32_t i = 0, nat = 0; nat <= 256; nat++) {
        while (i < s_baseN && s_base[i].nat < nat)
            i++;
        s_baseAt[nat] = i;
    }
    for (int32_t i = 0; i < s_baseN && s_baseName; i++) {
        const uint32_t h = base_hash(s_base[i].name);
        s_baseName[h >> 3] |= (uint8_t)(1 << (h & 7));
    }
    for (int32_t k = 0; k < 8; k++)
        s_basePos[k] = s_basePosN[k] ? s_basePos[k] / s_basePosN[k] : 0;        /* (tenths) */
}

/* A name out of the world's own: 1 made. */
static int32_t name_base(PlayerFile *p)
{
    const int32_t nat = (uint8_t)p->nationality, first = s_baseAt[nat], n = s_baseAt[nat + 1] - first;
    for (int32_t go = 0; n >= 6 && go < 80; go++) {
        const char *an = s_base[first + (int32_t)rnd((uint32_t)n)].name, *bn = s_base[first + (int32_t)rnd((uint32_t)n)].name;
        const char *sp = strchr(an, ' '), *sur = strchr(bn, ' ');
        char out[48];
        if (!sp || !sur || an == bn || sp - an < 2 || strlen(sur) < 4)
            continue;
        const int32_t len = snprintf(out, sizeof out, "%.*s%s", (int)(sp - an), an, sur);
        const uint32_t h = len <= 22 ? base_hash(out) : 0;
        if (len > 22 || (s_baseName && (s_baseName[h >> 3] >> (h & 7) & 1)))    /* (a real one's: not again) */
            continue;
        memset(p->playerName, 0, sizeof p->playerName);
        memcpy(p->playerName, out, (size_t)len);
        if (!name_taken(p)) {
            name_took(p);
            return 1;
        }
    }
    return 0;
}

/* A new name: one man's first name, another's surname, both of the nation. */
static void name_make(PlayerFile *p)
{
    if (s_natN[(uint8_t)p->nationality] > 0) {          /* (a face of his nation's) */
        const uint8_t his = (uint8_t)p->nationality;
        const PlayerFile *f = &PL(s_nat[his][rnd((uint32_t)s_natN[his])])->p;
        if ((uint8_t)f->nationality == his)
            p->positionAndFace = (uint8_t)((p->positionAndFace & ~PF_FACE_MASK) | (f->positionAndFace & PF_FACE_MASK));
    }
    {
        char kept[sizeof p->playerName];
        memcpy(kept, p->playerName, sizeof kept);
        if (name_base(p))
            return;
        memcpy(p->playerName, kept, sizeof kept);
    }
    const uint8_t nat = (uint8_t)p->nationality;
    const int32_t n = s_natN[nat];
    char out[48] = "";
    for (int32_t go = 0; n > 1 && go < 60; go++) {
        const PlayerFile *a = &PL(s_nat[nat][rnd((uint32_t)n)])->p, *b = &PL(s_nat[nat][rnd((uint32_t)n)])->p;
        const char *an = (const char *)a->playerName, *bn = (const char *)b->playerName;
        const char *sp = strchr(an, ' '), *sur = strchr(bn, ' ');
        if ((uint8_t)a->nationality != nat || (uint8_t)b->nationality != nat)   /* (his place in the list is another's now) */
            continue;
        if (!sp || !sur || a == b || sp - an < 2 || strlen(sur) < 4)
            continue;
        const int32_t len = snprintf(out, sizeof out, "%.*s%s", (int)(sp - an), an, sur);
        if (len <= 22) {
            p->positionAndFace = (uint8_t)((p->positionAndFace & ~PF_FACE_MASK) | (b->positionAndFace & PF_FACE_MASK));
            memset(p->playerName, 0, sizeof p->playerName);
            memcpy(p->playerName, out, (size_t)len);
            if (!name_taken(p)) {
                name_took(p);
                return;
            }
        }
        out[0] = 0;
    }
    /* (a nation with too few names here: his father's, as it were) */
    char old[24];
    snprintf(old, sizeof old, "%.22s", (const char *)p->playerName);
    const char *sur = strrchr(old, ' ');
    const char first = (char)('A' + rnd(20));
    for (int32_t k = 0; k < 26; k++) {          /* (another initial while his is taken) */
        memset(p->playerName, 0, sizeof p->playerName);
        snprintf((char *)p->playerName, sizeof p->playerName, "%c. %.19s", (char)('A' + (first - 'A' + k) % 26),
                 sur && sur[1] ? sur + 1 : old);
        if (!name_taken(p))
            break;
    }
    name_took(p);
}

/* ---- ICONS: the men of a club's own list (icons.h) ----
 *
 * Its youngsters are men who made their names there. Everybody is in a career once: the great sixteen from its start, the
 * others when their year comes -- each has one, the best third and the rest spread over twenty, drawn anew for every career
 * -- and nobody comes again. Made-up lads fill what is left. Who has come, and when, is in the save. */
enum { ICON_SPAN = 20, ICON_LADS = 45 };       /* (years; in a hundred of a manager's lads) */
static uint8_t *s_came;                 /* a man: the year he came, 0 not yet */
static int32_t  s_cameN;

static void icons_none(void)
{
    s_cameN = World_Icons() ? Icons_All() : 0;
    free(s_came);
    s_came = s_cameN ? (uint8_t *)calloc((size_t)s_cameN, 1) : NULL;
}

static uint32_t icon_luck(int32_t id, uint32_t of) { return mix(s_seed ^ (uint32_t)id * 2654435761u ^ of * 40503u); }

/* The youths of a club's list (first .. first + n - 1, its sixteen before them): the rating its best third have. */
static int32_t icon_third(int32_t first, int32_t n, int32_t starters)
{
    int32_t many[64] = { 0 }, left = (n - starters + 2) / 3, v = 63;
    IconMan m;
    for (int32_t i = starters; i < n; i++)
        if (Icons_Man(first + i, &m))
            many[(uint8_t)m.p.price & 63]++;
    for (; v > 0 && left > many[v]; v--)
        left -= many[v];
    return v;
}

/* May he come this year? 3: it is his time, one of the best. 2: one of the others. 0: no. */
static int32_t icon_due(int32_t id, const IconMan *m, int32_t first, int32_t n, int32_t starters, int32_t third)
{
    const int32_t best = (uint8_t)m->p.price >= third;
    int32_t before = 0, all = 0;                        /* (his turn among them) */
    if (s_came[id] || id < first + starters)
        return 0;
    const uint32_t his = icon_luck(id, 0);
    for (int32_t i = starters; i < n; i++) {
        IconMan o;
        if (!Icons_Man(first + i, &o) || ((uint8_t)o.p.price >= third) != best)
            continue;
        all++;
        before += icon_luck(first + i, 0) < his;
    }
    /* (of the others a fifth may come at once: a new manager's youth team, the clubs' first reserves) */
    const int32_t now = best ? 0 : all / 5;
    return before < now || s_year >= 1 + (before - now) * ICON_SPAN / (all - now) ? (best ? 3 : 2) : 0;
}

static int32_t icon_here(const PlayerFile *p);          /* (somewhere in the world, or in the manager's hands) */

/* What he will be: this career's luck with him, kinder than star_best's -- these are who they are. Three in five get all of
 * it, one in eight falls well short. (An age given: a wonderkid, who has it all to come.) */
static int32_t icon_best(const IconMan *m)
{
    const uint32_t h = mix(name_hash(&m->p) ^ s_seed ^ (uint32_t)s_year * 7001u ^ 0x49434eu), k = h % 100;
    return m->age ? m->pot : clamp(m->pot - (k < 60 ? 0 : k < 87 ? 1 + (int32_t)((h >> 8) % 2) : 3 + (int32_t)((h >> 8) % 5)), 1, 48);
}

/* One for club `c` and position `pos` (`any`: or for another) into `out`: his place in the list, -1 none. */
static int32_t icon_pick(const LcClub *c, int32_t pos, int32_t any, IconMan *out)
{
    int32_t first = 0, starters = 0, best = -1, all = 0;
    const int32_t n = s_came && !is_national(c->file) ? Icons_Men(c->file, c->ordinal, &first, &starters) : 0;
    const int32_t third = icon_third(first, n, starters);
    for (int32_t i = 0; i < n; i++) {
        IconMan m;
        const int32_t id = first + i;
        if (!Icons_Man(id, &m))
            continue;
        const int32_t his = position(&m.p), other = his != pos;
        if ((other && (!any || his == 0 || pos == 0)) || icon_here(&m.p))
            continue;
        const int32_t due = icon_due(id, &m, first, n, starters, third);
        if (!due)
            continue;
        const int32_t w = (due == 3 ? 4 : 1) * (other ? 1 : 3);     /* (whose time it is soon comes) */
        all += w;
        if ((int32_t)rnd((uint32_t)all) < w) {
            best = id;
            *out = m;
        }
    }
    if (best >= 0)
        s_came[best] = s_year;
    return best;
}

static const IconMan *s_iconThis;       /* (youngster_made's man, when he is chosen already) */

/* A youngster (16 .. `oldest`) in `l`'s place: his position, the club's level (what it was, half what it is). */
static void youngster_made(LcClub *c, int32_t place, int32_t oldest, int32_t asAge, int32_t asPot)
{
    LcPlayer *l = &c->pl[place], *like = l;
    const int32_t pos = position(&l->p);
    const int32_t first = place < 16, was = first ? c->level : c->levelX ? c->levelX : c->level;
    const int32_t is = first ? level_of(c, 0, 16) : level_of(c, 16, c->n);
    const int32_t level = (was * 3 + is + 2) / 4;
    /* whom he plays like: a club-mate of the position, the one leaving among them */
    for (int32_t i = 0, seen = 0; i < c->n; i++)
        if (here(&c->pl[i].p) && position(&c->pl[i].p) == pos && rnd((uint32_t)++seen) == 0)
            like = &c->pl[i];
    PlayerFile p = l->p;
    IconMan icon;
    LcPlayer his;
    if (World_Icons())                  /* (a man gone this summer is not back the same one) */
        name_took(&p);
    if (s_iconThis)
        icon = *s_iconThis;
    /* (the manager's own lads, and the clubs' first reserves: icons among ordinary ones, so that they last, and nobody knows
     * how many a summer brings) */
    const int32_t mixed = asAge || (c->file << 8 | c->ordinal) == _selTeamNumber;
    const int32_t real = s_iconThis || (World_Icons() && (!mixed || rnd(100) < ICON_LADS) && icon_pick(c, pos, place >= 16 || asAge, &icon) >= 0);
    if (real) {                         /* (himself, as he will be) */
        memset(&his, 0, sizeof his);
        his.p = icon.p;
        his.p.shirtNumber = p.shirtNumber;
        p = his.p;
        like = &his;
    }
    player_clean(&p);
    if (!real && rnd(100) < 75) {                /* (the club's own country's, mostly) */
        uint8_t nat[SQUAD], best = (uint8_t)p.nationality;
        int32_t n = 0, most = 0;
        for (int32_t i = 0; i < c->n; i++)
            if (here(&c->pl[i].p))
                nat[n++] = (uint8_t)c->pl[i].p.nationality;
        for (int32_t i = 0; i < n; i++) {
            int32_t k = 0;
            for (int32_t j = 0; j < n; j++)
                k += nat[j] == nat[i];
            if (k > most)
                most = k, best = nat[i];
        }
        p.nationality = (int8_t)best;
    }
    const int32_t age = real && icon.age ? icon.age : asAge ? asAge : 16 + (int32_t)rnd((uint32_t)(oldest - 15));
    /* (no more than good: who will be one of the best is talent_year's) */
    const int32_t pot = real ? icon_best(&icon) : asAge ? asPot : clamp(level + (s_basePos[pos] * (level < 20 ? level : 20) / 20 + (s_basePos[pos] < 0 ? -5 : 5)) / 10 + (europe84() ? -3 : classic_world() ? -2 : 0) + bell(54), 3, GEM - 1);
    const int32_t early = real && pot >= GEM && age >= 17 && rnd(100) < 22;     /* (a great one, ready as a teenager) */
    const int32_t price = early ? clamp(pot * (74 + (age - 17) * 4 + (int32_t)rnd(10)) / 100, 1, pot) : clamp(pot * (42 + (age - 16) * 6 + (int32_t)rnd(14)) / 100, 1, pot);
    uint8_t s[7], t[7];
    skills_get(&like->p, s);
    const int32_t sum = (uint8_t)like->p.price ? (uint8_t)like->p.price : 1;
    if (position(&p) != 0) {
        int32_t have = 0;
        for (int32_t k = 0; k < 7; k++) {
            t[k] = (uint8_t)clamp(((s[k] & 7) * price * 2 + sum) / (2 * sum), 0, 7);
            have += t[k];
            t[k] |= s[k] & 8;
        }
        skills_set(&p, t);
        p.price = (int8_t)have;
        ability_change(&p, price - have);
    } else {
        p.price = (int8_t)price;
    }
    if (real)
        name_took(&p);
    else
        name_make(&p);
    l->p = p;
    l->age = (uint8_t)age;
    l->pot = (uint8_t)pot;
    l->bought = 0;
    l->since = 0;
    memset(l->was, 0, sizeof l->was);
}

static void youngster(LcClub *c, int32_t place, int32_t oldest) { youngster_made(c, place, oldest, 0, 0); }
static void youngster_as(LcClub *c, int32_t place, int32_t age, int32_t pot);

/* ICONS: the summer's great ones, at their own clubs. The big clubs have few places a year for a youngster, and theirs
 * were the best: without this the world's stars were half as many after ten seasons. */
#define ICON_YEARS 9                    /* (the years a star is one) */
static int32_t icons_year(const LcClub *mine)       /* (how many stars short of a year's it leaves) */
{
    int32_t want = s_baseGemN / ICON_YEARS, made = 0;
    for (int32_t c = 0; c < s_clubs; c++)               /* (those who have come already) */
        for (int32_t i = 0; i < s_club[c].n && !is_national(s_club[c].file); i++) {
            const LcPlayer *l = &s_club[c].pl[i];
            int32_t old = l->bought | l->since;
            for (int32_t k = 0; k < WAS; k++)
                old |= l->was[k];
            want -= here(&l->p) && !old && l->age <= 21 && l->pot >= GEM;
        }
    for (int32_t go = 0; s_came && made < want && go < 400 * want; go++) {
        const int32_t id = (int32_t)rnd((uint32_t)s_cameN);
        int32_t file = 0, ordinal = 0;
        IconMan m;
        int32_t first = 0, starters = 0;
        if (!Icons_Man(id, &m) || (uint8_t)m.p.price < GEM || icon_here(&m.p) || !Icons_ClubOf(id, &file, &ordinal) || is_national(file))
            continue;
        const int32_t n = Icons_Men(file, ordinal, &first, &starters);
        if (icon_due(id, &m, first, n, starters, icon_third(first, n, starters)) < 2)
            continue;
        LcClub *c = club_at(file, ordinal);
        if (!c || c == mine || c->n <= 16)
            continue;
        int32_t at = 16;                                /* (the least promising reserve's place) */
        for (int32_t k = 17; k < c->n; k++)
            if (c->pl[k].pot < c->pl[at].pot)
                at = k;
        if (c->pl[at].pot >= (uint8_t)m.p.price)
            continue;
        s_iconThis = &m;
        youngster_as(c, at, 17 + (int32_t)rnd(3), 0);
        s_iconThis = NULL;
        s_came[id] = s_year;
        c->dirty = 1;
        made++;
    }
    fprintf(stderr, "[living] icons: %d great ones come up besides\n", (int)made);
    return want > made ? want - made : 0;
}

/* The summer's great talents, among the youngsters the clubs have just brought up: as many of each nation, and in the
 * places, as the world's best players were when it began (a fifth of them by its good players, so that a smaller nation
 * has its man now and then), wherever the nation's youngsters are -- the bigger clubs come for them. A few are ready as
 * teenagers. */
#define GEM_YEARS 13                    /* so many years' talents are as many as there were stars (they last about as long) */
static void talent_year(const LcClub *mine)
{
    int32_t *list = (int32_t *)malloc((size_t)s_clubs * SQUAD * sizeof *list + 4), at[257] = { 0 }, most = 1, made = 0, early = 0;
    int32_t of[8] = { 0 };              /* a place's chance: its share of the best by its share of the youngsters */
    /* (ICONS: its own great ones first; where a year has too few, the best of the made-up lads -- none quite an icon) */
    const int32_t icons = World_Icons(), few = icons ? icons_year(mine) : 0;
    if (!list || !s_baseGemN || !s_baseGoodN || (icons && !few)) {
        free(list);
        return;
    }
    for (int32_t pass = 0; pass < 2; pass++) {          /* by nation */
        for (int32_t c = 0; c < s_clubs; c++)
            for (int32_t i = 0; i < s_club[c].n && &s_club[c] != mine && !is_national(s_club[c].file); i++) {
                const LcPlayer *l = &s_club[c].pl[i];
                int32_t old = 0;
                for (int32_t k = 0; k < WAS; k++)
                    old |= l->was[k];
                if (!here(&l->p) || old || l->bought || l->since || l->age > 21 || l->age < 16 || (icons && icon_name(&l->p)))
                    continue;
                const int32_t nat = (uint8_t)l->p.nationality;
                if (pass)
                    list[at[nat]++] = c * SQUAD + i;
                else
                    at[nat + 1]++, of[position(&l->p)]++;
            }
        if (!pass)
            for (int32_t k = 0; k < 256; k++)
                at[k + 1] += at[k];
    }
    for (int32_t k = 0; k < 8; k++) {
        of[k] = of[k] ? (s_basePosGems[k] * 4 + 1) * 1000 / of[k] : 0;
        most = of[k] > most ? of[k] : most;
    }
    for (int32_t nat = 0; nat < 256; nat++) {           /* (at[nat]: its end now; the one before's: its beginning) */
        const int32_t from = nat ? at[nat - 1] : 0, n = at[nat] - from;
        const int32_t gems = s_baseGems[nat] * 800 + (int32_t)((int64_t)s_baseGemN * 200 * s_baseGood[nat] / s_baseGoodN);
        const int32_t per1000 = icons ? (int32_t)((int64_t)gems * few / s_baseGemN) : gems / GEM_YEARS;
        int32_t want = per1000 / 1000 + ((int32_t)rnd(1000) < per1000 % 1000);
        for (int32_t go = 0; n > 0 && want > 0 && go < 400; go++) {
            const int32_t id = list[from + (int32_t)rnd((uint32_t)n)];
            LcPlayer *l = PL(id);
            const int32_t pos = position(&l->p);
            if (l->pot >= GEM || (int32_t)rnd((uint32_t)most) >= of[pos] || (int32_t)rnd(45) >= s_club[id / SQUAD].level + 8)
                continue;
            const int32_t like = s_baseGems[nat] && rnd(100) < 80 ? s_base[s_baseAt[nat] + (int32_t)rnd((uint32_t)s_baseGems[nat])].price
                                                                  : GEM + (int32_t)rnd(5);
            l->pot = (uint8_t)clamp(like + (int32_t)rnd(3), GEM, icons ? 43 : 48);
            int32_t now = l->pot * (46 + (l->age - 16) * 6 + (int32_t)rnd(12)) / 100;
            if (l->age >= 17 && rnd(100) < 22)
                now = l->pot * (74 + (l->age - 17) * 4 + (int32_t)rnd(10)) / 100, early++;
            if (now > (uint8_t)l->p.price)
                ability_change(&l->p, now - (uint8_t)l->p.price);
            s_club[id / SQUAD].dirty = 1;
            want--;
            made++;
        }
    }
    free(list);
    fprintf(stderr, "[living] %d great talents come up, %d of them ready early\n", (int)made, (int)early);
}

/* 96/97's own file has some men at two clubs. Here the one too many is somebody else from a career's start: a made-up
 * player of the position, at his club's level. (The files stay as they are: a friendly still has both.) */
static void classic_doubles(void)
{
    static const struct { const char *club, *name; uint8_t nation, price; } kTwice[] = {
        { "FLAMENGO", "BEBETO", 70, 48 },       /* (he stays at Deportivo La Coruna; Vitoria's is another Bebeto) */
        { "MODENA", "ENRICO CHIESA", 18, 27 },          /* (Parma) */
        { "ASCOLI", "OLIVER BIERHOFF", 13, 33 },        /* (Udinese) */
        { "ATLETICO JUNIOR", "CARLOS VALDERRAMA", 72, 19 },     /* (Tampa Bay) */
        { "CSKA MOSCOW", "VLADISLAV RADIMOV", 29, 19 }, /* (Zaragoza) */
        { "LIERSE", "KJETIL REKDAL", 25, 28 },          /* (Rennes) */
        { "RIVER PLATE", "RAMON MEDINA BELLO", 68, 20 },        /* (Yokohama's is the good one) */
        { "BAYER LEVERKUSEN", "ZE ELIAS", 70, 27 },     /* (Corinthians' is the good one) */
    };
    for (int32_t i = 0; i < s_clubs && !europe84(); i++)
        for (uint32_t d = 0; d < sizeof kTwice / sizeof kTwice[0]; d++) {
            LcClub *c = &s_club[i];
            if (strcmp((const char *)c->name, kTwice[d].club) != 0)
                continue;
            for (int32_t k = 0; k < c->n; k++) {
                const PlayerFile *p = &c->pl[k].p;
                if ((uint8_t)p->nationality != kTwice[d].nation || (uint8_t)p->price != kTwice[d].price ||
                    strncmp((const char *)p->playerName, kTwice[d].name, 23) != 0)
                    continue;
                youngster_as(c, k, 23, clamp(c->level + 3, 3, GEM - 1));
                fprintf(stderr, "[living] %s's second %s: %.22s instead\n", kTwice[d].club, kTwice[d].name, (const char *)c->pl[k].p.playerName);
            }
            c->level = (uint8_t)level_of(c, 0, 16);
        }
}

/* 96/97's clubs have 16 men each: five youngsters more, so that injuries, loans and those who retire leave a team.
 * The first places go to the real ones of 1996 the game has not got (stars9697.txt: file|club|name|nation|position|
 * age|the best he becomes): their names, what they may become; the rest they earn. */
#define CLASSIC_LADS 5
static void icons_doubles(void)
{
    /* ICONS: the clubs that keep 96/97's men have some who are in it already, or are at two of them: somebody else. */
    uint32_t *seen = (uint32_t *)malloc((size_t)s_clubs * 16 * sizeof *seen + 4);
    int32_t n = 0, made = 0;
    for (int32_t i = 0; seen && i < s_clubs; i++) {
        LcClub *c = &s_club[i];
        int32_t first, starters;
        if (is_national(c->file) || Icons_Men(c->file, c->ordinal, &first, &starters))
            continue;
        for (int32_t k = 0; k < c->n && k < 16; k++) {
            const uint32_t h = name_hash(&c->pl[k].p);
            int32_t twice = icon_name(&c->pl[k].p);
            for (int32_t j = 0; j < n && !twice; j++)
                twice = seen[j] == h;
            if (twice) {
                youngster_as(c, k, 23, clamp(c->level + 3, 3, GEM - 1));
                made++;
            } else
                seen[n++] = h;
        }
    }
    free(seen);
    fprintf(stderr, "[living] icons: %d men were at two clubs, somebody else instead\n", (int)made);
}

static LcPlayer *lad_like(LcClub *c, int32_t pos, int32_t age, int32_t pot)
{
    int32_t like = -1, seen = 0;
    if (c->n >= SQUAD)
        return NULL;
    for (int32_t i = 0; i < 16; i++)
        if (here(&c->pl[i].p) && (position(&c->pl[i].p) == pos || (like < 0 && role(position(&c->pl[i].p)) == role(pos)))) {
            if (like < 0 || position(&c->pl[like].p) != pos)
                like = i, seen = 1;
            else if (rnd((uint32_t)++seen) == 0)
                like = i;
        }
    if (like < 0)
        return NULL;
    const int32_t at = c->n++;
    c->pl[at] = c->pl[like];
    c->pl[at].p.positionAndFace = (uint8_t)((c->pl[at].p.positionAndFace & ~PF_POSITION_MASK) | (pos << 5));
    c->levelX = 0;
    youngster_made(c, at, 0, age, pot);
    shirt_free(c, at);
    c->size = c->n;
    return &c->pl[at];
}

static void classic_squads(void)
{
    static const uint8_t kPos[] = { 1, 2, 3, 3, 4, 5, 6, 6, 7, 7 };
    char path[1024];
    uint32_t len = 0;
    const char *dir = ModApi_ModDir(SLUG);
    int32_t real = 0;
    if (!index_make()) {
        index_free();
        return;
    }
    const int32_t clubs = s_clubs;
    icons_none();
    if (World_Icons())
        icons_doubles();
    else
        classic_doubles();
    if (dir && !World_Icons()) {
        snprintf(path, sizeof path, "%s/%s", dir, europe84() ? "stars8485.txt" : "stars9697.txt");
        char *t = (char *)ModApi_ReadFile(path, &len);
        for (uint32_t at = 0; t && at < len; ) {
            char line[128], club[32], name[32], is[32] = "";
            int file, nat, pos, age, best;
            uint32_t k = 0;
            for (; at < len && t[at] != '\n'; at++)
                if (k + 1 < sizeof line && t[at] != '\r')
                    line[k++] = t[at];
            at++;
            line[k] = 0;
            if (sscanf(line, "%d|%31[^|]|%31[^|]|%d|%d|%d|%d|%31[^|]", &file, club, name, &nat, &pos, &age, &best, is) < 7 || pos < 0 || pos > 7)
                continue;
            /* (the game has him, under a name of its own: he is that one, by his right name -- there were two of him) */
            if (is[0]) {
                int32_t found = 0;
                for (int32_t i = 0; i < clubs; i++)
                    for (int32_t k = 0; k < s_club[i].n; k++) {
                        LcPlayer *l = &s_club[i].pl[k];
                        if (!here(&l->p) || (uint8_t)l->p.nationality != nat || strncmp((const char *)l->p.playerName, is, 23) != 0)
                            continue;
                        memset(l->p.playerName, 0, sizeof l->p.playerName);
                        snprintf((char *)l->p.playerName, sizeof l->p.playerName, "%.22s", name);
                        l->age = (uint8_t)clamp(age, 15, 30);
                        l->pot = star_best(&l->p, clamp(best, 1, 49));
                        found++;
                    }
                if (found) {
                    real++;
                    continue;
                }
            }
            for (int32_t i = 0; i < clubs; i++) {
                if (s_club[i].file != file || strcmp((const char *)s_club[i].name, club) != 0)
                    continue;
                LcPlayer *l = lad_like(&s_club[i], pos, clamp(age, 15, 30), clamp(best, 1, 49));
                if (l) {
                    memset(l->p.playerName, 0, sizeof l->p.playerName);
                    snprintf((char *)l->p.playerName, sizeof l->p.playerName, "%.22s", name);
                    l->p.nationality = (int8_t)nat;
                    l->pot = star_best(&l->p, clamp(best, 1, 49));
                    real++;
                }
                break;
            }
        }
        free(t);
    }
    for (int32_t i = 0; i < clubs; i++) {
        LcClub *c = &s_club[i];
        if (is_national(c->file) || (c->file > 190 && c->file < 200))
            continue;
        for (int32_t k = c->n - 16; k < CLASSIC_LADS; k++) {
            const int32_t pos = k == 0 && rnd(3) == 0 ? 0 : kPos[rnd(sizeof kPos)];
            const int32_t age = 17 + (int32_t)rnd(5);
            lad_like(c, pos, age, clamp(c->level - 2 + bell(40), 3, 36));
        }
        c->levelX = (uint8_t)level_of(c, 16, c->n);
    }
    index_free();
    fprintf(stderr, "[living] classic: %d of %d's youngsters by name\n", (int)real, europe84() ? 1984 : 1996);
}
/* ... of this age and potential (the youth team's) */
static void youngster_as(LcClub *c, int32_t place, int32_t age, int32_t pot) { youngster_made(c, place, age, age, pot); }

/* ---- a computer club ---------------------------------------------------------------------- */

static void swap_players(LcPlayer *a, LcPlayer *b)
{
    const LcPlayer t = *a;
    const int8_t sa = a->p.shirtNumber, sb = b->p.shirtNumber;
    *a = *b;
    *b = t;
    a->p.shirtNumber = sb ? sb : sa;    /* (his own number goes with him: a world's real ones) */
    b->p.shirtNumber = sa;
}

static void line_up(LcClub *c)
{
    for (int32_t i = 0; i < 11; i++)    /* a place's man, or a better one of his position on the bench */
        for (int32_t j = 11; j < 16; j++) {
            const PlayerFile *a = &c->pl[c->order[i]].p, *b = &c->pl[c->order[j]].p;
            if (position(a) == position(b) && (uint8_t)b->price > (uint8_t)a->price) {
                const uint8_t t = c->order[i];
                c->order[i] = c->order[j];
                c->order[j] = t;
            }
        }
}

static int32_t s_retired;               /* (the log's) */

static void club_year(LcClub *c)
{
    uint8_t play[SQUAD];
    for (int32_t i = 0; i < SQUAD; i++)
        play[i] = (uint8_t)(15 + rnd(35));
    for (int32_t i = 0; i < 16; i++)
        play[c->order[i]] = (uint8_t)(i < 11 ? 75 + rnd(26) : 35 + rnd(40));
    for (int32_t i = 0; i < c->n; i++) {
        LcPlayer *l = &c->pl[i];
        if (!here(&l->p) || !l->age)
            continue;
        player_clean(&l->p);
        l->bought = 0;
        grow_old(l, play[i]);
        if (retires(l, play[i]) || drops_out(l, i < 16 ? c->level : c->levelX)) {
            youngster(c, i, 21);
            s_retired++;
        }
    }
    for (int32_t i = 0; i < 16; i++)    /* the squad's best into its 16 */
        for (int32_t j = 16; j < c->n; j++)
            if (here(&c->pl[i].p) && here(&c->pl[j].p) && position(&c->pl[i].p) == position(&c->pl[j].p) &&
                (uint8_t)c->pl[j].p.price >= (uint8_t)c->pl[i].p.price + 2)
                swap_players(&c->pl[i], &c->pl[j]);
    line_up(c);
}

/* ---- the manager's squad -------------------------------------------------------------------- */

static PlayerFile *own_player(int32_t slot)
{
    return (PlayerFile *)((uint8_t *)&_careerTeam + PF_OFF + slot * sizeof(PlayerFile));
}

/* Who is in the manager's place `slot` now (asked when he was last there: nothing to do). */
static LcOwn *own_at(int32_t slot);
/* (Big Matches) a player of ours by his name: how many seasons he had here before this one; -1 nobody. */
int32_t LivingCareer_Seasons(const int8_t *name, int32_t *age)
{
    for (int32_t i = 0; on() && i < OWN; i++) {
        if (!s_own[i].age || strncmp((const char *)s_own[i].name, (const char *)name, 22) != 0)
            continue;
        int32_t n = 0;
        while (n < HIST && s_own[i].hist[n])
            n++;
        *age = s_own[i].age;
        return n;
    }
    return -1;
}
static int32_t own_is(const LcOwn *o, const PlayerFile *p)
{
    return o->age && same_name(o->name, p->playerName) && o->nat == (uint8_t)p->nationality && o->pos == position(p);
}
static void own_name(LcOwn *o, const PlayerFile *p)
{
    memcpy(o->name, p->playerName, sizeof o->name);
    o->nat = (uint8_t)p->nationality;
    o->pos = (uint8_t)position(p);
}
static LcOwn *own_at(int32_t slot)
{
    const PlayerFile *p = own_player(slot);
    LcOwn *o = &s_own[slot];
    if (own_is(o, p))
        return o;
    LcOwn was = { 0 };
    for (int32_t i = 0; i < OWN && !was.age; i++)
        if (i != slot && own_is(&s_own[i], p))
            was = s_own[i];             /* (he changed places) */
    if (!was.age) {
        const LcPlayer *l = NULL;
        if (s_head) {
            l = find(p);
        } else {                        /* (during a season: without the index) */
            for (int32_t c = 0; c < s_clubs && !l; c++)
                for (int32_t i = 0; i < s_club[c].n && !is_national(s_club[c].file); i++)
                    if (same_man(&s_club[c].pl[i].p, p)) {
                        l = &s_club[c].pl[i];
                        break;
                    }
        }
        if (l) {
            was.age = l->age;
            was.pot = l->pot;
            memcpy(was.was, l->was, sizeof was.was);
        } else {                        /* (a trialist or a replacement the game made) */
            const uint32_t h = mix(name_hash(p) ^ s_seed);
            was.age = (uint8_t)(18 + h % 6);
            was.pot = (uint8_t)clamp((uint8_t)p->price + 2 + (int32_t)((h >> 8) % 9), 3, 45);
        }
    }
    own_name(&was, p);
    *o = was;
    return o;
}

/* ---- the news feed (NEWS on the main screen): what happened, with its date, kept with the career ---- */

/* ---- the manager's name in the game (living_jobs, at this file's end) ---- */
typedef struct {
    int32_t rep;                        /* 1 .. 1000, 0: not yet known */
    int32_t level;                      /* as last told */
    int32_t seasons, honours;           /* finished with the mod; trophies in them */
    int32_t rng;                        /* how often asked */
    int32_t done;                       /* the season judged (s_year) */
    int32_t left;                       /* the club left last: it does not ask him back at once */
    int32_t resigned;                   /* this season */
} LcJobs;
static LcJobs s_j;
static void jobs_leaving(void);

enum { FEED_HURT, FEED_BAN, FEED_GOOD, FEED_MOVE, FEED_BOARD, FEED_BOARD_BAD };
enum { FEED = 60, FEED_TEXT = 180 };
typedef struct { uint8_t kind, key, year; char text[FEED_TEXT]; } LcNews;
static LcNews  s_feed[FEED];            /* the oldest first */
static int32_t s_feeds, s_feedNew;      /* how many, how many not seen */

static void feed(int32_t kind, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void feed(int32_t kind, const char *fmt, ...)
{
    va_list ap;
    if (s_feeds == FEED) {
        memmove(s_feed, s_feed + 1, (FEED - 1) * sizeof *s_feed);
        s_feeds--;
    }
    LcNews *n = &s_feed[s_feeds++];
    memset(n, 0, sizeof *n);
    n->kind = (uint8_t)kind;
    n->key = (uint8_t)clamp(CareerMarket_Week(), 0, 255);
    n->year = s_year;
    va_start(ap, fmt);
    vsnprintf(n->text, sizeof n->text, fmt, ap);
    va_end(ap);
    for (char *c = n->text; *c; c++)            /* (a dialog's line ends) */
        if (*c == '|')
            *c = c[1] ? ' ' : 0;
    s_feedNew = s_feedNew < FEED ? s_feedNew + 1 : FEED;
    fprintf(stderr, "[living] news (%d): %s\n", (int)kind, n->text);
}

/* A dialog's text, each line its own news. */
static void feed_lines(int32_t kind, const char *t)
{
    while (*t) {
        const char *e = strchr(t, '|');
        const int32_t n = e ? (int32_t)(e - t) : (int32_t)strlen(t);
        if (n)
            feed(kind, "%.*s", (int)n, t);
        t += n + (e != NULL);
    }
}

static void news_add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void news_add(const char *fmt, ...)
{
    va_list ap;
    const size_t at = strlen(s_news);
    va_start(ap, fmt);
    if (at < sizeof s_news - 1)
        vsnprintf(s_news + at, sizeof s_news - at, fmt, ap);
    va_end(ap);
    s_hasNews = 1;
}

/* The manager's players a year older, and his club's place in the copy made his squad. */
static void own_year(void)
{
    LcClub *c = club_of(_selTeamNumber);
    const int32_t n = clamp(_careerNumPlayers, 0, OWN);
    static const LcOwn nobody;
    int32_t extras = 0;
    LcClub was;
    if (!c || !n)
        return;
    test_grow();
    was = *c;
    c->n = (uint8_t)clamp(n, 16, SQUAD);
    char up[320] = "", down[180] = "", gone[380] = "", held[150] = "";   /* (a page of the dialog together) */
    int32_t kept[OWN] = { 0 };
    for (int32_t i = 0; i < n; i++) {
        const int32_t slot = _currentMatchPlayers[i];
        if (slot >= OWN || kept[slot])
            continue;
        kept[slot] = 1;
        PlayerFile *now = own_player(slot);
        if (!here(now))
            continue;
        LcOwn *o = own_at(slot);
        LcPlayer l = { *now, o->age, o->pot, 1, { 0 } };
        int32_t stays = 1;
        for (int32_t k = 16; k < was.n; k++)            /* one of the club's own squad players still */
            if (same_man(&was.pl[k].p, now))
                l.bought = was.pl[k].bought;
        const int32_t before = (uint8_t)l.p.price, play = played(o->starts, o->subs, o->fit, 1);
        const uint8_t marks = now->positionAndFace & (PF_INFORM | PF_LOAN | PF_TRIALIST);
        const int8_t form = now->form;
        uint8_t goals[4];
        memcpy(goals, now->goalStats, 4);
        grow_years(&l, play, 1);
        const int32_t by = (uint8_t)l.p.price - before;
        if (s_held && strlen(held) + 30 < sizeof held)
            snprintf(held + strlen(held), sizeof held - strlen(held), "%s%s", held[0] ? ", " : "", (const char *)now->playerName);
        if (retires(&l, play)) {
            LcClub tmp = *c;            /* (his place in a squad of the club's, for the youngster's level) */
            char old[24];
            snprintf(old, sizeof old, "%.22s", (const char *)now->playerName);
            tmp.n = was.n;
            memcpy(tmp.pl, was.pl, sizeof tmp.pl);
            tmp.pl[0] = l;
            youngster(&tmp, 0, 19);
            if (strlen(gone) + 76 < sizeof gone)
                snprintf(gone + strlen(gone), sizeof gone - strlen(gone), "%s%s AGE %d, REPLACED BY %s AGE %d", gone[0] ? ". " : "",
                     old, (int)l.age, (const char *)tmp.pl[0].p.playerName, (int)tmp.pl[0].age);
            fprintf(stderr, "[living] %s retires at %d, %s (%d, price %d, potential %d) for him\n", old, (int)l.age,
                    (const char *)tmp.pl[0].p.playerName, (int)tmp.pl[0].age, (int)tmp.pl[0].p.price, (int)tmp.pl[0].pot);
            l = tmp.pl[0];
            stays = 0;
            l.p.shirtNumber = now->shirtNumber;
            l.bought = 0;
        } else {
            char *list = by >= 2 ? up : down;
            const size_t cap = by >= 2 ? sizeof up : sizeof down;
            if ((by >= 2 || by <= -2) && strlen(list) + 40 < cap)
                snprintf(list + strlen(list), cap - strlen(list), "%s%s AGE %d %+d", list[0] ? ", " : "",
                         (const char *)now->playerName, (int)l.age, (int)by);
            l.p.positionAndFace |= marks;       /* (the game's to change: his loan, his form) */
            l.p.form = form;
            memcpy(l.p.goalStats, goals, 4);
        }
        Career_WriteOwnPlayer((uint16_t)slot, &l.p);
        memcpy(o->name, l.p.playerName, sizeof o->name);
        o->age = l.age;
        o->pot = l.pot;
        o->starts = o->subs = o->fit = 0;
        memcpy(o->was, l.was, sizeof o->was);
        memmove(o->hist + 1, o->hist, HIST - 1);
        o->hist[0] = (uint8_t)before;
        if (!stays)
            memset(o->hist, 0, sizeof o->hist);
        player_clean(&l.p);
        if (slot < 16)
            c->pl[slot] = l;
        else if (extras < SQX_MAX) {
            c->pl[16 + extras++] = l;
        }
    }
    c->n = (uint8_t)(16 + extras);
    for (int32_t k = 0; k < 16; k++)    /* (a place of the 16 empty: whoever was there in the copy, a year older) */
        if (!kept[k])
            grow_old(&c->pl[k], 40);
    for (int32_t slot = 0; slot < OWN; slot++)
        if (!kept[slot])
            s_own[slot] = nobody;
    if (gone[0]) news_add("RETIRED: %s.|", gone);
    if (up[0])   news_add("IMPROVED: %s.|", up);
    if (down[0]) news_add("FADING: %s.|", down);
    if (held[0]) news_add("HELD BACK BY TOO FEW GAMES: %s.|", held);
}

/* ---- the national teams ---------------------------------------------------------------------- */

static void nation_year(LcClub *c)
{
    uint8_t nat = 0;
    int32_t most = 0;
    for (int32_t i = 0; i < 16; i++) {
        int32_t k = 0;
        for (int32_t j = 0; j < 16; j++)
            k += c->pl[j].p.nationality == c->pl[i].p.nationality;
        if (here(&c->pl[i].p) && k > most)
            most = k, nat = (uint8_t)c->pl[i].p.nationality;
    }
    for (int32_t i = 0; i < 16; i++) {
        LcPlayer *l = &c->pl[i];
        if (!here(&l->p))
            continue;
        const LcPlayer *club = find(&l->p);
        const int8_t shirt = l->p.shirtNumber;
        int32_t over = 0;
        if (club) {
            *l = *club;
            l->p.shirtNumber = shirt;
        } else {
            grow_old(l, 60);
            over = retires(l, 60);
        }
        /* the best of his position not in the squad */
        const LcPlayer *best = NULL;
        for (int32_t k = 0; k < s_natN[nat]; k++) {
            const LcPlayer *t = PL(s_nat[nat][k]);
            if (position(&t->p) != position(&l->p) || (uint8_t)t->p.nationality != nat ||
                (best && (uint8_t)t->p.price <= (uint8_t)best->p.price))
                continue;
            int32_t in = 0;
            for (int32_t j = 0; j < 16 && !in; j++)
                in = same_name(c->pl[j].p.playerName, t->p.playerName);
            if (!in)
                best = t;
        }
        /* (not in a club any more: gone, where the nation has others near him) */
        const int32_t ahead = best ? (uint8_t)best->p.price - (uint8_t)l->p.price : -99;
        if (best && (ahead >= 2 || over || (!club && ahead >= -6))) {
            *l = *best;
            l->p.shirtNumber = shirt;
        } else if (over) {
            youngster(c, i, 21);
            l->p.shirtNumber = shirt;
            ability_change(&l->p, 4);
        }
        player_clean(&l->p);
    }
    line_up(c);
}

/* The manager's national squad: each man as his club has him now; the retired leave it. */
static void own_nation(void)
{
    uint32_t leave = 0;
    for (int32_t i = 0; i < 20; i++) {
        PlayerFile *p = own_player(i);
        if (!here(p))
            continue;
        const LcPlayer *l = find(p);
        if (!l) {                       /* (a home-based one: picked again, he or another) */
            leave |= 1u << i;
            news_add("%s%s", s_hasNews ? ", " : "RETIRED FROM YOUR SQUAD: ", (const char *)p->playerName);
            continue;
        }
        p->price = l->p.price;
        p->passing = l->p.passing;
        p->velocityHeading = l->p.velocityHeading;
        p->tacklingControl = l->p.tacklingControl;
        p->speedFinishing = l->p.speedFinishing;
    }
    if (leave)
        Career_RemoveInternationalPlayersByMask(leave);
}

/* ---- the youth team ----------------------------------------------------------------------------------
 *
 * The managed club's lads of 16 to 18. A few more come every summer; they grow there (slower than
 * one who plays in the first team); the summer they turn 19 the ones not taken up leave. What a lad
 * may become has little to do with his club's size now and then: a small club finds its gem too.
 * The player sees the coach's guess of it, which gets better with the years. Its random numbers are
 * its own (the world's stay what they were). */

enum { YOUTH = 14, YOUTH_FIRST = 10, SOLD = 24, SQUAD_FULL = 30 };

typedef struct {
    PlayerFile p;
    uint8_t    age, pot;
    uint8_t    was[WAS];
    uint8_t    hist[3];
} LcYouth;
typedef struct {
    uint16_t team;
    LcPlayer l;
} LcSold;

static LcYouth  s_youth[YOUTH];
static int32_t  s_youthN;
static uint16_t s_youthTeam = 0xFFFF;   /* whose they are */
static LcSold   s_sold[SOLD];           /* (before beta 27 lads were sold: into their clubs' squads next summer) */
static int32_t  s_soldN;
static int8_t   s_upName[23];           /* the last one promoted (the squad list's green) */

extern int32_t  _newBalance, _playerSales;
extern uint16_t _avgTeamValueBases[];
extern void     Career_CommitNewBalanceAndResetFinanceTotals(void);
extern void     ClampNewBalanceAndUpdateClubStatus(void);
extern void     ClearOverdraftStateIfRecovered(void);
extern void     TrainingMatch_SaveSelectedPlayerId(uint16_t value);
extern void     SetBenchPlayersNumbers(TeamFileEx *team);
extern void     SquadNumbers_Free(uint16_t slot);
extern void     Career_UpdatePlayerWeeklyWageCache(uint16_t slot);
extern TeamFileEx *GetTeamPointer(uint16_t team);
extern int8_t   _avgTeamValues[];

/* The managed club's first team: its 16's mean price. */
static int32_t own_level(void)
{
    int32_t sum = 0, n = 0;
    for (int32_t i = 0; i < 16 && i < _careerNumPlayers; i++)
        if (_currentMatchPlayers[i] < OWN && here(own_player(_currentMatchPlayers[i])))
            sum += (uint8_t)own_player(_currentMatchPlayers[i])->price, n++;
    return n ? (sum + n / 2) / n : 10;
}

/* What the coach thinks he may become: near the truth, nearer every year. */
static int32_t youth_guess(const PlayerFile *p, int32_t age, int32_t pot)
{
    const int32_t off = age <= 16 ? 5 : age == 17 ? 3 : 1;
    return clamp(pot + (int32_t)(mix(name_hash(p) ^ s_seed) % (uint32_t)(2 * off + 1)) - off, (uint8_t)p->price, 48);
}

/* What he would fetch, in thousands: what he is, and some of what he is thought to become -- more of
 * a gem's. */
static int32_t youth_worth(const PlayerFile *p, int32_t age, int32_t pot)
{
    const int32_t now = (uint8_t)p->price, guess = youth_guess(p, age, pot);
    const int32_t like = now + (guess - now) / 4 + (guess > 28 ? (guess - 28) / 2 : 0);
    return _avgTeamValueBases[clamp(_avgTeamValues[clamp(like, 0, 49)], 1, 80)];
}

static void money_in(int32_t thousands)
{
    Career_CommitNewBalanceAndResetFinanceTotals();
    _newBalance += thousands * 1000;
    _playerSales += thousands * 1000;
    ClampNewBalanceAndUpdateClubStatus();
    ClearOverdraftStateIfRecovered();
}

static void youth_drop(int32_t i)
{
    for (; i + 1 < s_youthN; i++)
        s_youth[i] = s_youth[i + 1];
    s_youthN--;
}

static void move_log(const PlayerFile *p, int32_t age, const char *from, const char *to, int32_t fromC, int32_t toC, int32_t fee);
static uint8_t country_of(const LcClub *c);

/* `n` new lads of `youngest` .. `oldest` (the index made). Returns how many came. */
static int32_t youth_come(int32_t n, int32_t youngest, int32_t oldest)
{
    /* a goalkeeper now and then, the rest over the field */
    static const uint8_t kPos[] = { 0, 1, 2, 3, 3, 3, 4, 5, 6, 6, 6, 7, 7, 7 };
    const LcClub *c = club_of(_selTeamNumber);
    int32_t came = 0;
    if (!c)
        return 0;
    LcClub *tmp = (LcClub *)malloc(sizeof *tmp);
    for (int32_t go = 0; tmp && came < n && s_youthN < YOUTH && go < 60; go++) {
        *tmp = *c;
        const int32_t pos = kPos[rnd(sizeof kPos)];
        int32_t place = -1, seen = 0;
        for (int32_t i = 0; i < tmp->n; i++)
            if (here(&tmp->pl[i].p) && position(&tmp->pl[i].p) == pos && rnd((uint32_t)++seen) == 0)
                place = i;
        if (place < 0)
            continue;
        const int32_t age = youngest + (int32_t)rnd((uint32_t)(oldest - youngest + 1));
        const int32_t level = (c->level + own_level() + 1) / 2;
        int32_t pot = (level > 15 ? level - 3 : level * 8 / 10) + bell(55);
        if (rnd(100) < 8) {             /* the gem, any club's */
            const int32_t gem = 27 + (int32_t)rnd(16);
            pot = gem > pot ? gem : pot;
        }
        youngster_as(tmp, place, age, clamp(pot, 3, 46));
        const LcPlayer *l = &tmp->pl[place];
        int32_t twice = 0;
        for (int32_t i = 0; i < s_youthN; i++)
            twice |= same_name(s_youth[i].p.playerName, l->p.playerName);
        if (twice)
            continue;
        LcYouth *y = &s_youth[s_youthN++];
        memset(y, 0, sizeof *y);
        y->p = l->p;
        y->p.shirtNumber = 0;
        y->age = l->age;
        y->pot = l->pot;
        came++;
    }
    free(tmp);
    return came;
}

static void youth_rng(uint32_t *kept)
{
    *kept = s_rng;
    s_rng = mix(s_seed ^ 0x59u ^ (uint32_t)_currentSeasonShowing * 104729u ^ (uint32_t)_selTeamNumber << 12);
}

/* The managed club's youth team is there: a new club's, or an older save's, is made. */
static int32_t youth_ready(void)
{
    if (!on() || _isNationalSelector || !club_of(_selTeamNumber))
        return 0;
    if (s_youthTeam == _selTeamNumber)
        return 1;
    uint32_t kept;
    const int32_t made = !s_head;
    if (made && !index_make()) {
        index_free();
        return 0;
    }
    youth_rng(&kept);
    s_youthN = 0;
    s_youthTeam = _selTeamNumber;
    youth_come(YOUTH_FIRST, 16, 18);
    s_rng = kept;
    if (made)
        index_free();
    fprintf(stderr, "[living] youth team of %04x: %d lads\n", (unsigned)_selTeamNumber, (int)s_youthN);
    return 1;
}

static void list_add(char *list, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void list_add(char *list, size_t cap, const char *fmt, ...)
{
    va_list ap;
    size_t at = strlen(list);
    if (at + 64 > cap)                  /* (a name whole or not at all) */
        return;
    if (at)
        at += (size_t)snprintf(list + at, cap - at, ", ");
    va_start(ap, fmt);
    vsnprintf(list + at, cap - at, fmt, ap);
    va_end(ap);
}

/* ---- the Iron Curtain (Europe 1984-85; the mod's setting "iron_curtain", off unless asked for) ----
 *
 * Until the summer of 1989 the clubs behind it sign nobody from the other side, and their own men may go there from 30
 * on. A Yugoslav goes abroad from 28 on, as his country's rule was. Nobody crosses it on loan. Read every time: the
 * manager may switch it in the middle of a career. */
enum { CURTAIN_AGE = 30, YUGOSLAV_AGE = 28, CURTAIN_FALLS = 6 };   /* (the career's sixth season: 1989-90) */
static int32_t curtain_up(void) { return europe84() && s_year < CURTAIN_FALLS && ModApi_SettingInt(SLUG, "iron_curtain", 0); }

static int32_t behind(int32_t country)  /* Albania, Bulgaria, Czechoslovakia, Hungary, Poland, Romania, the USSR, the GDR */
{
    return country == 0 || country == 3 || country == 6 || country == 16 || country == 28 || country == 30 || country == 31 || country == 99;
}

/* A man of `age` from a club of one country to one of another (age 0: on loan): 0 he may; else who forbids it. */
enum { CURTAIN_OUT = 1, CURTAIN_IN, CURTAIN_YUGOSLAV };
static int32_t curtain(int32_t from, int32_t to, int32_t age)
{
    const int32_t f = behind(from), t = behind(to);
    if (from == to || (f == t && from != 41) || !curtain_up())
        return 0;
    return t && !f ? CURTAIN_IN : f && age < CURTAIN_AGE ? CURTAIN_OUT : from == 41 && age < YUGOSLAV_AGE ? CURTAIN_YUGOSLAV : 0;
}

static void news_youth(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void news_youth(const char *fmt, ...)
{
    va_list ap;
    const size_t at = strlen(s_youthNews);
    va_start(ap, fmt);
    if (at < sizeof s_youthNews - 1)
        vsnprintf(s_youthNews + at, sizeof s_youthNews - at, fmt, ap);
    va_end(ap);
    s_hasNews = 1;
}

/* A year in the youth team (the season over, before the new one; the index made). */
static void youth_year(void)
{
    char in[400] = "", out[400] = "", last[400] = "";
    uint32_t kept;
    if (s_youthTeam != _selTeamNumber) {
        if (youth_ready())
            news_youth("YOUR YOUTH TEAM HAS %d LADS: SEE THEM FROM THE SQUAD SCREEN.|", (int)s_youthN);
        return;
    }
    youth_rng(&kept);
    for (int32_t i = 0; i < s_youthN; ) {
        LcYouth *y = &s_youth[i];
        LcPlayer l = { y->p, y->age, y->pot, 0, { 0 } };
        memmove(y->hist + 1, y->hist, sizeof y->hist - 1);
        y->hist[0] = (uint8_t)l.p.price;
        grow_old(&l, 50);
        y->p = l.p;
        y->age = l.age;
        y->pot = l.pot;
        memcpy(y->was, l.was, WAS);
        if (y->age >= 19) {             /* too old: gone */
            list_add(out, sizeof out, "%s", (const char *)y->p.playerName);
            youth_drop(i);
            continue;
        }
        if (y->age == 18)
            list_add(last, sizeof last, "%s", (const char *)y->p.playerName);
        i++;
    }
    const int32_t from = s_youthN;
    youth_come(4 + (int32_t)rnd(2), 16, 16);
    char icons[300] = "";
    for (int32_t i = from; i < s_youthN; i++) {
        const int32_t icon = World_Icons() && icon_name(&s_youth[i].p);
        list_add(icon ? icons : in, icon ? sizeof icons : sizeof in, "%s", (const char *)s_youth[i].p.playerName);
    }
    s_rng = kept;
    if (icons[0]) news_youth("%s IN YOUR YOUTH TEAM: %s!|", strchr(icons, ',') ? "NEW ICONS" : "A NEW ICON", icons);
    if (in[0])   news_youth("%s IN THE YOUTH TEAM: %s.|", icons[0] ? "ALSO NEW" : "NEW", in);
    if (out[0])  news_youth("LEFT THE YOUTH TEAM AT 19: %s.|", out);
    if (last[0]) news_youth("IN THEIR LAST YOUTH SEASON: %s. PROMOTE THEM OR THEY LEAVE NEXT SUMMER.|", last);
}

/* The lads sold last season join their new clubs' squads. */
static void youth_moves(void)
{
    for (int32_t k = 0; k < s_soldN; k++) {
        LcClub *c = s_sold[k].team == _selTeamNumber ? NULL : club_of(s_sold[k].team);
        if (!c)
            continue;
        int32_t at = -1;
        for (int32_t same = 1; same >= 0 && at < 0; same--)
            for (int32_t i = 16; i < c->n; i++)
                if ((!same || position(&c->pl[i].p) == position(&s_sold[k].l.p)) &&
                    (at < 0 || (uint8_t)c->pl[i].p.price < (uint8_t)c->pl[at].p.price))
                    at = i;
        if (at < 0 && c->n < SQUAD)
            at = c->n++;
        if (at >= 0)
            c->pl[at] = s_sold[k].l;
    }
    s_soldN = 0;
}

/* A player into the manager's squad (as a B-team call-up gets there, bteam.c). 1 when he is. */
static int32_t s_joined;                /* (his place) */
static int32_t squad_join(const LcPlayer *l, const uint8_t hist[HIST], int32_t starts, int32_t subs, int32_t fit)
{
    if (_careerNumPlayers >= SQUAD_FULL)
        return 0;
    uint16_t slot = 0;
    for (int32_t k = 0; k < _careerNumPlayers; k++)     /* the lowest slot not in the squad order */
        if (_currentMatchPlayers[k] == (uint8_t)slot)
            slot++, k = -1;
    if (slot >= OWN)
        return 0;
    TrainingMatch_SaveSelectedPlayerId(slot);
    PlayerFile p = l->p;
    player_clean(&p);
    *own_player(slot) = p;
    /* the first reserve, the squad screen's row 17: there to be seen, and nobody off the bench for him */
    const uint16_t at = _careerNumPlayers < 16 ? _careerNumPlayers : 16;
    for (uint16_t k = _careerNumPlayers; k > at; k--)
        _currentMatchPlayers[k] = _currentMatchPlayers[k - 1];
    _currentMatchPlayers[at] = (uint8_t)slot;
    SetBenchPlayersNumbers(&_careerTeam);
    _careerNumPlayers++;
    int32_t taken = p.shirtNumber == 0;
    for (int32_t k = 0; k < _careerNumPlayers; k++)
        taken |= _currentMatchPlayers[k] != slot && _currentMatchPlayers[k] < OWN &&
                 own_player(_currentMatchPlayers[k])->shirtNumber == p.shirtNumber;
    if (taken)
        SquadNumbers_Free(slot);
    Career_UpdatePlayerWeeklyWageCache(slot);
    _careerTeam.team.playerValuesDirty = TEAM_VALUES_DIRTY;
    LcOwn *o = &s_own[slot];
    memset(o, 0, sizeof *o);
    own_name(o, &p);
    s_joined = slot;
    o->age = l->age;
    o->pot = l->pot;
    o->starts = (uint16_t)starts;
    o->subs = (uint16_t)subs;
    o->fit = (uint16_t)fit;
    memcpy(o->was, l->was, WAS);
    memcpy(o->hist, hist, HIST);
    return 1;
}

/* Up from the youth team: he is not sold in his first season here, or in the next one when half of this is gone. */
static uint8_t first_season(void) { return (uint8_t)(s_year + (s_matches >= 20)); }
static int32_t too_new(int32_t slot) { return own_at(slot)->up >= s_year; }

/* Lad `i` into the first team squad. 1 when he is. */
static int32_t youth_up(int32_t i)
{
    if (i < 0 || i >= s_youthN)
        return 0;
    const LcYouth y = s_youth[i];
    LcPlayer l = { y.p, y.age, y.pot, 0, { 0 }, 0 };
    uint8_t hist[HIST] = { 0 };
    l.p.shirtNumber = 0;
    memcpy(l.was, y.was, WAS);
    memcpy(hist, y.hist, sizeof y.hist);
    if (!squad_join(&l, hist, 0, 0, 0))
        return 0;
    s_own[s_joined].up = first_season();
    memcpy(s_upName, y.p.playerName, sizeof s_upName);
    youth_drop(i);
    fprintf(stderr, "[living] %s up from the youth team\n", (const char *)y.p.playerName);
    return 1;
}

/* ---- the world's transfer market ----------------------------------------------------------------------
 *
 * Every club of the world, in one market. A club looks at the weakest man of its eleven and for
 * somebody better in his position -- at home more often than abroad, but anywhere -- that it can pay
 * for and who would come; a club also takes a youngster of a smaller club who may become good enough.
 * Whoever comes takes the place of the squad's weakest in that position, who is sold on (into the
 * selling club's gap, or to a club he is good enough for) or leaves the game. A man just signed
 * is not for sale again before the next summer. In the summer before the season a lot of it, then
 * every week a window is open. The manager's own club takes no part: its players get bids
 * (LivingCareer_Bids), from any country.
 *
 * Money: a club's `money`, in thousands; a part of its squad's worth every summer, the fees in and out. */

enum { MOVES = 240, MOVES_HOME = 120, FREE = 2048 };

typedef struct {
    int8_t   name[23];
    char     from[17], to[17];
    int32_t  fee;                       /* thousands */
    uint8_t  age, now, pos, home;       /* home: a club of the manager's country in it */
    uint8_t  fromC, toC;                /* the clubs' countries */
    uint16_t when;                      /* the order they happened in */
} LcMove;

static LcMove   s_move[MOVES];          /* the season's: the biggest, and the manager's country's */
static int32_t  s_moves;
enum { RECORDS = 80 };
static LcMove   s_record[RECORDS];      /* the career's dearest, `home` the season (s_year) */
static int32_t  s_records;
static uint16_t s_moveN;
static int32_t  s_weeksDue;             /* weeks of an open window not yet played out */
static uint16_t s_weekN;
static int32_t  s_movedAll, s_movedAbroad;      /* (the log's) */
static int32_t  s_byCountry[256], s_byCountryN[256];
static int32_t *s_clubList;             /* the clubs by country */
static struct { LcPlayer l; int32_t from; } *s_free;
static int32_t  s_freeN;

static uint8_t country_of(const LcClub *c)
{
    int32_t n = 0;
    const TeamPool *tp = World_TeamPools(&n);
    if (c->file >= LC_POOL_FILE)
        return c->file - LC_POOL_FILE < n ? tp[c->file - LC_POOL_FILE].country : 0;
    return World_FileCountry((uint8_t)c->file);
}

/* The team id a club plays under now, 0xFFFF: none (a pool's club no contest holds). */
static uint16_t id_of(const LcClub *c)
{
    if (c->file < LC_POOL_FILE) {
        const uint16_t id = (uint16_t)(c->file << 8 | c->ordinal);
        if (club_of(id) == c)
            return id;
    }
    const uint8_t country = country_of(c);
    const TeamPoolState *st = TeamPool_State(country);
    if (st && st->init)
        for (int32_t slot = 0; slot < TEAM_POOL_SLOTS; slot++)
            if (st->map[slot]) {
                const uint16_t id = (uint16_t)((slot >= 256 ? World_SecondFile(country) : country) << 8 | (slot & 255));
                if (club_of(id) == c)
                    return id;
            }
    return 0xFFFF;
}

/* In thousands: what he is, some of what he may become, less from 30 on. */
static int32_t worth(const LcPlayer *l)
{
    static const uint8_t old[] = { 85, 70, 55, 40, 28, 18, 12 };     /* 30 .. */
    const int32_t price = (uint8_t)l->p.price, age = body_age(l->age, position(&l->p));
    int32_t like = price;
    if (age <= 24 && l->pot > price)
        like += (l->pot - price) / 4 + (l->pot > 28 && price < 36 ? (l->pot - 28) / 3 : 0);
    int32_t v = _avgTeamValueBases[clamp(_avgTeamValues[clamp(like, 0, 49)], 1, 80)];
    if (position(&l->p) == 0)           /* (a goalkeeper costs less, and stays longer) */
        v = v * 65 / 100;
    return age < 30 ? v : clamp(v * old[age > 36 ? 6 : age - 30] / 100, 5, 30000);
}

static int32_t squad_worth(const LcClub *c)
{
    int32_t sum = 0;
    for (int32_t i = 0; i < 16; i++)
        if (here(&c->pl[i].p))
            sum += worth(&c->pl[i]);
    return sum;
}

static int32_t eleven(const LcClub *c)
{
    int32_t sum = 0;
    for (int32_t i = 0; i < 11; i++)
        sum += (uint8_t)c->pl[c->order[i]].p.price;
    return (sum + 5) / 11;
}

static int32_t starts(const LcClub *c, int32_t i)
{
    for (int32_t k = 0; k < 11; k++)
        if (c->order[k] == i)
            return 1;
    return 0;
}

/* 1996's and 1984's stars to be are at their own clubs for the first season of a classic career (the manager may ask for them). */
static int32_t stays(const LcPlayer *l)
{
    return classic_world() && s_year == 1 && l->pot >= 32 && l->pot - (uint8_t)l->p.price >= 2;
}

/* How good a man of the eleven still is: his price, an old one's a little less. */
static int32_t still(const LcPlayer *l)
{
    const int32_t age = body_age(l->age, position(&l->p));
    return (uint8_t)l->p.price - (age > 30 ? (age - 30) : 0);
}

/* The manager's own (his squad, whoever is on loan to him too): bought a moment ago, he is still at his old club in the copy. */
static int32_t own_now(const PlayerFile *p)
{
    for (int32_t k = 0; !_isNationalSelector && k < _careerNumPlayers && k < OWN; k++) {
        const int32_t slot = _currentMatchPlayers[k];
        if (slot < OWN && here(own_player(slot)) && own_player(slot)->nationality == p->nationality &&
            position(own_player(slot)) == position(p) && same_name(own_player(slot)->playerName, p->playerName))
            return 1;
    }
    return 0;
}

static int32_t lists_make(void)
{
    memset(s_byCountryN, 0, sizeof s_byCountryN);
    free(s_clubList);
    s_clubList = (int32_t *)malloc(((size_t)s_clubs + 1) * sizeof *s_clubList);
    if (!s_free)
        s_free = malloc(FREE * sizeof *s_free);
    s_freeN = 0;
    if (!s_clubList || !s_free)
        return 0;
    /* (out of the market: a pool's clubs and the second files', which the world has twice, and a B
     * team with a man called up) */
    for (int32_t i = 0; i < s_clubs; i++)
        s_club[i].locked = s_club[i].file >= LC_POOL_FILE || (s_club[i].file > 190 && s_club[i].file < 200);
    for (int32_t k = 0; k < g_bteam.n; k++)
        if (club_of(g_bteam.call[k].team))
            club_of(g_bteam.call[k].team)->locked = 1;
    int32_t at = 0;
    for (int32_t pass = 0; pass < 2; pass++) {
        if (pass)
            for (int32_t k = 0; k < 256; k++) {
                s_byCountry[k] = at;
                at += s_byCountryN[k];
                s_byCountryN[k] = 0;
            }
        for (int32_t i = 0; i < s_clubs; i++) {
            if (is_national(s_club[i].file))
                continue;
            const uint8_t c = country_of(&s_club[i]);
            if (pass)
                s_clubList[s_byCountry[c] + s_byCountryN[c]] = i;
            s_byCountryN[c]++;
        }
    }
    return 1;
}

/* The part of the world a country's clubs deal in, mostly: 0 Europe, 1 South America, 2 North and Central
 * America, 3 Africa, 4 Asia, 5 Oceania (the world's files' numbers). */
static int32_t region_of(int32_t country)
{
    static const uint8_t k[][2] = {
        { 43, 1 }, { 45, 1 }, { 46, 1 }, { 48, 1 }, { 49, 1 }, { 50, 1 }, { 64, 1 }, { 65, 1 }, { 71, 1 }, { 77, 1 },
        { 51, 2 }, { 56, 2 }, { 58, 2 }, { 60, 2 }, { 66, 2 }, { 68, 2 }, { 70, 2 }, { 73, 2 }, { 95, 2 }, { 189, 2 },
        { 42, 3 }, { 59, 3 }, { 69, 3 }, { 79, 3 }, { 91, 3 }, { 97, 3 }, { 186, 3 },
        { 55, 4 }, { 57, 4 }, { 67, 4 }, { 74, 4 }, { 75, 4 }, { 87, 4 }, { 89, 4 }, { 96, 4 }, { 98, 4 }, { 187, 4 },
        { 44, 5 }, { 62, 5 }, { 188, 5 },
    };
    for (uint32_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (k[i][0] == country)
            return k[i][1];
    return 0;
}
#define REGION(r) (-2 - (r))            /* any_club's: one of that part of the world */

/* Where a club of `country` looks abroad: its own part of the world, now and then anywhere. */
static int32_t abroad(int32_t country) { return rnd(100) < 82 ? REGION(region_of(country)) : -1; }

/* Any club (-1), or one of the country, or of a REGION; not the manager's, not a locked one. */
static LcClub *any_club(int32_t country, const LcClub *mine)
{
    for (int32_t go = 0; go < 60; go++) {
        LcClub *c = country >= 0 ? (s_byCountryN[country] ? &s_club[s_clubList[s_byCountry[country] +
                                                                       rnd((uint32_t)s_byCountryN[country])]] : NULL)
                                 : &s_club[rnd((uint32_t)s_clubs)];
        if (!c)
            return NULL;
        if (c != mine && !is_national(c->file) && !c->locked &&
            (country >= -1 || region_of(country_of(c)) == -2 - country))
            return c;
    }
    return NULL;
}

static int32_t snap(int32_t v)          /* (to the game's own prices) */
{
    int32_t best = 5;
    for (int32_t i = 1; i <= 80; i++)
        if (abs((int32_t)_avgTeamValueBases[i] - v) < abs(best - v))
            best = _avgTeamValueBases[i];
    return best;
}

static void move_set(LcMove *m, const PlayerFile *p, int32_t age, const char *from, const char *to, int32_t fromC, int32_t toC, int32_t fee);

/* The dearest transfers of the career so far (kept from beta 27 on). */
static void record_add(const LcMove *m)
{
    int32_t at = s_records;
    if (m->fee <= 0)
        return;
    if (s_records == RECORDS) {
        at = 0;
        for (int32_t i = 1; i < RECORDS; i++)
            if (s_record[i].fee < s_record[at].fee || (s_record[i].fee == s_record[at].fee && s_record[i].home > s_record[at].home))
                at = i;
        if (s_record[at].fee >= m->fee)
            return;
    } else
        s_records++;
    s_record[at] = *m;
    s_record[at].home = s_year;
}

static void move_log(const PlayerFile *p, int32_t age, const char *from, const char *to, int32_t fromC, int32_t toC, int32_t fee)
{
    const int32_t home = fromC == World_FileCountry((uint8_t)(_selTeamNumber >> 8)) ||
                         toC == World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    int32_t at = -1, n = 0;
    if (getenv("SWOS_LIVING_MOVES"))    /* (a test: every one of them) */
        fprintf(stderr, "[move] %d|%d|%d|%d|%d|%.22s|%.16s|%.16s\n", (int)s_year, (int)fromC, (int)toC, (int)age, (int)fee, (const char *)p->playerName, from, to);
    s_moveN++;
    {
        LcMove one;
        move_set(&one, p, age, from, to, fromC, toC, fee);
        record_add(&one);
    }
    for (int32_t i = 0; i < s_moves; i++)
        if (s_move[i].home == home) {
            n++;
            if (at < 0 || s_move[i].fee < s_move[at].fee)
                at = i;
        }
    if (n < MOVES_HOME)
        at = s_moves++;
    else if (s_move[at].fee >= fee)
        return;
    LcMove *m = &s_move[at];
    move_set(m, p, age, from, to, fromC, toC, fee);
    m->home = (uint8_t)home;
}

static void move_set(LcMove *m, const PlayerFile *p, int32_t age, const char *from, const char *to, int32_t fromC, int32_t toC, int32_t fee)
{
    memset(m, 0, sizeof *m);
    memcpy(m->name, p->playerName, 22);
    snprintf(m->from, sizeof m->from, "%.16s", from);
    snprintf(m->to, sizeof m->to, "%.16s", to);
    m->fee = fee > 100 ? snap(fee) : fee;
    m->age = (uint8_t)age;
    m->now = (uint8_t)p->price;
    m->pos = (uint8_t)position(p);
    m->fromC = (uint8_t)fromC;
    m->toC = (uint8_t)toC;
    m->when = s_moveN;
}

/* His number, or the lowest free one, at his new club. */
static void shirt_free(LcClub *c, int32_t at)
{
    uint8_t used[100] = { 0 };
    for (int32_t i = 0; i < c->n; i++)
        if (i != at && here(&c->pl[i].p))
            used[(uint8_t)c->pl[i].p.shirtNumber % 100] = 1;
    const int32_t has = (uint8_t)c->pl[at].p.shirtNumber, keeper = position(&c->pl[at].p) == 0;
    if (has > 0 && has < 100 && !used[has] && (has != 1 || keeper))
        return;
    for (int32_t n = keeper ? 1 : 2; n < 100; n++)
        if (!used[n]) {
            c->pl[at].p.shirtNumber = (int8_t)n;
            return;
        }
}

/* The squad's best into its 16, and the line-up. */
static void squad_sort(LcClub *c)
{
    for (int32_t i = 0; i < 16; i++)
        for (int32_t j = 16; j < c->n; j++)
            if (here(&c->pl[i].p) && here(&c->pl[j].p) && position(&c->pl[i].p) == position(&c->pl[j].p) &&
                (uint8_t)c->pl[j].p.price >= (uint8_t)c->pl[i].p.price + 2)
                swap_players(&c->pl[i], &c->pl[j]);
    line_up(c);
}

static void place_gone(LcClub *c, int32_t at)           /* (a place 17..) */
{
    c->n--;
    if (at != c->n)
        c->pl[at] = c->pl[c->n];
    memset(&c->pl[c->n], 0, sizeof c->pl[0]);
}

/* The squad's weakest in this position, but nobody just signed; -1 none. `room`: a youngster with a
 * future is not the one to go. */
static int32_t weakest(const LcClub *c, int32_t pos)
{
    int32_t at = -1, low = 0;
    for (int32_t i = 0; i < c->n; i++) {
        const LcPlayer *l = &c->pl[i];
        if (!here(&l->p) || position(&l->p) != pos || l->since == s_year || stays(l))
            continue;
        const int32_t v = still(l) * 2 + (l->age <= 22 ? l->pot - (uint8_t)l->p.price : 0);
        if (at < 0 || v < low)
            at = i, low = v;
    }
    return at;
}

/* Player `i` of `s` to `b` for `fee`. */
static void deal(LcClub *b, LcClub *s, int32_t i, int32_t fee)
{
    LcPlayer a = s->pl[i], w;
    const int32_t pos = position(&a.p);
    if (World_Icons())                  /* (on the move, he is still somewhere: no lad comes up who is him) */
        name_took(&a.p);
    int32_t out = b->n < b->size && b->n < SQUAD ? -1 : weakest(b, pos), at;
    memset(&w, 0, sizeof w);
    a.since = s_year;
    a.bought = 1;
    player_clean(&a.p);
    if (out < 0 && b->n >= SQUAD) {                     /* (nobody of his position to go: the worst reserve) */
        out = 16;
        for (int32_t k = 17; k < b->n; k++)
            if ((uint8_t)b->pl[k].p.price < (uint8_t)b->pl[out].p.price)
                out = k;
    }
    if (out < 0) {
        at = b->n++;
    } else {
        w = b->pl[out];
        player_clean(&w.p);
        at = out;
        if (World_Icons())
            name_took(&w.p);
    }
    b->pl[at] = a;
    shirt_free(b, at);

    /* the seller's gap */
    const int32_t fits = here(&w.p) && position(&w.p) == pos && (uint8_t)w.p.price + 5 >= s->level && rnd(100) < 35 &&
                         !curtain(country_of(b), country_of(s), w.age);
    int32_t gap = i;
    if (i < 16) {
        int32_t j = -1;
        for (int32_t k = 16; k < s->n; k++)
            if (here(&s->pl[k].p) && position(&s->pl[k].p) == pos &&
                (j < 0 || (uint8_t)s->pl[k].p.price > (uint8_t)s->pl[j].p.price))
                j = k;
        for (int32_t k = 16; k < s->n && j < 0 && pos; k++)
            if (here(&s->pl[k].p) && role(position(&s->pl[k].p)) == role(pos))
                j = k;
        if (j >= 0) {
            s->pl[i] = s->pl[j];
            gap = j;
        }
    }
    if (fits) {
        w.since = s_year;
        s->pl[gap] = w;
        shirt_free(s, gap);
        move_log(&w.p, w.age, b->name, s->name, country_of(b), country_of(s), worth(&w) / 2);
        s_movedAll++;
        memset(&w, 0, sizeof w);
    } else if (gap >= 16) {
        place_gone(s, gap);
    } else {
        youngster(s, gap, 20);
    }
    if (here(&w.p) && s_freeN < FREE) {
        s_free[s_freeN].l = w;
        s_free[s_freeN++].from = (int32_t)(b - s_club);
    }
    b->money -= fee;
    s->money += fee;
    b->dirty = s->dirty = 1;
    squad_sort(b);
    squad_sort(s);
    move_log(&a.p, a.age, s->name, b->name, country_of(s), country_of(b), fee);
    s_movedAll++;
    s_movedAbroad += country_of(s) != country_of(b);
}

/* What `s` asks for its player. */
static int32_t asks(const LcClub *s, int32_t i)
{
    const int32_t v = worth(&s->pl[i]), poor = s->money < squad_worth(s) / 25;
    return clamp(v * ((starts(s, i) ? 125 : i < 16 ? 100 : 80) - (poor ? 20 : 0) + (int32_t)rnd(21)) / 100, 5, 40000);
}

/* Whom his club is too small for, the best and those who may be: the big clubs' scouts know them all. */
static int32_t *s_out, s_outN;
static void outgrown_make(const LcClub *mine)
{
    s_outN = 0;
    if (!s_out)
        s_out = (int32_t *)malloc(FREE * sizeof *s_out);
    for (int32_t c = 0; c < s_clubs && s_out; c++)
        for (int32_t i = 0; i < s_club[c].n && s_outN < FREE && &s_club[c] != mine && !s_club[c].locked && !is_national(s_club[c].file); i++) {
            const LcPlayer *l = &s_club[c].pl[i];
            const int32_t now = (uint8_t)l->p.price;
            if (here(&l->p) && now >= 30 && now >= s_club[c].level + 7 && l->age <= 31)
                for (int32_t k = now >= 40 ? 4 : now >= GEM ? 2 : 1; k > 0 && s_outN < FREE; k--)
                    s_out[s_outN++] = c;
        }
}

/* Club `b` looks for one man. */
static int32_t buys(LcClub *b, const LcClub *mine)
{
    const int32_t level = eleven(b), country = country_of(b);
    const int32_t talent = level >= 14 && rnd(100) < 22;
    int32_t pos, low;
    if (talent) {
        static const uint8_t k[] = { 1, 2, 3, 3, 4, 5, 6, 6, 7, 7 };
        pos = k[rnd(sizeof k)];
        low = 0;
    } else {                            /* the weakest place of the eleven */
        int32_t at = 0, worst = 1000;
        for (int32_t k = 0; k < 11; k++) {
            const int32_t v = still(&b->pl[b->order[k]]) * 2 + (int32_t)rnd(4);
            if (v < worst)
                worst = v, at = b->order[k];
        }
        pos = position(&b->pl[at].p);
        low = still(&b->pl[at]);
        if (pos == 0 && rnd(100) < 50)
            return 0;
        if (low > level)                /* (nobody to improve on) */
            return 0;
    }
    const int32_t purse = b->money;
    LcClub *from = NULL;
    int32_t who = -1, price = 0, best = -100000;
    const int32_t homeOnly = (int32_t)rnd(100) < (level >= 26 ? 40 : level >= 16 ? 60 : 82);
    for (int32_t go = 0; go < 70; go++) {
        LcClub *s = level >= 26 && go >= 35 && s_outN ? &s_club[s_out[rnd((uint32_t)s_outN)]] : any_club(homeOnly ? country : abroad(country), mine);
        if (!s || s == b || s->n < 17 || s->level > b->level + 7)
            continue;
        const int32_t sells = country_of(s);
        if (curtain(sells, country, 99))        /* (nobody of theirs) */
            continue;
        for (int32_t i = 0; i < s->n; i++) {
            const LcPlayer *l = &s->pl[i];
            const int32_t now = (uint8_t)l->p.price;
            if (!here(&l->p) || position(&l->p) != pos || l->since == s_year || stays(l) || curtain(sells, country, l->age))
                continue;
            int32_t good;
            if (talent) {
                const int32_t guess = youth_guess(&l->p, l->age < 18 ? 17 : 18, l->pot);
                if (now > level + 5)
                    continue;
                if (l->age > 21 || guess < level + 3 || s->level >= b->level)
                    continue;
                good = guess * 8 + now * 4;
            } else {
                if (now < low + 2 || now > level + (level >= 33 ? 14 : 5) || l->age > 32)
                    continue;
                good = now * 12 + (l->age <= 24 ? (l->pot - now) * 2 : 0) - (l->age > 28 ? (l->age - 28) * 10 : 0);
            }
            /* would he come? to a better club, or to play */
            const int32_t first = starts(s, i);
            if (b->level < s->level - (first ? 1 : 7))
                continue;
            if (pos == 0) {             /* (a keeper only where there is another) */
                int32_t k = 0;
                for (int32_t j = 0; j < s->n; j++)
                    k += here(&s->pl[j].p) && position(&s->pl[j].p) == 0;
                if (k < 2)
                    continue;
            }
            const int32_t fee = asks(s, i);
            if (fee > purse)
                continue;
            good -= fee * 60 / (purse + 1);
            good += (int32_t)rnd(16);
            if (good > best)
                best = good, from = s, who = i, price = fee;
        }
    }
    if (!from)
        return 0;
    deal(b, from, who, price);
    return 1;
}

/* The men let go find clubs they are good enough for, at home first; the rest stop. */
static void free_placed(const LcClub *mine)
{
    for (int32_t k = 0; k < s_freeN; k++) {
        LcPlayer *w = &s_free[k].l;
        const LcClub *was = &s_club[s_free[k].from];
        const int32_t pos = position(&w->p), v = (uint8_t)w->p.price;
        for (int32_t go = 0; go < 120; go++) {
            LcClub *c = any_club(go < 80 ? country_of(was) : abroad(country_of(was)), mine);
            if (!c || c == was || c->level > v + 4 || c->level < v - 9 || curtain(country_of(was), country_of(c), w->age))
                continue;
            const int32_t fee = worth(w) / 2;
            int32_t at = -1;
            if (c->n < c->size && c->n < SQUAD) {
                at = c->n++;
            } else {
                const int32_t low = weakest(c, pos);
                if (low >= 16 && (uint8_t)c->pl[low].p.price + 1 < v)
                    at = low;
            }
            if (at < 0 || fee > c->money)  {
                if (at == c->n - 1 && !here(&c->pl[at].p))
                    c->n--;
                continue;
            }
            w->since = s_year;
            w->bought = 1;
            c->pl[at] = *w;
            shirt_free(c, at);
            c->money -= fee;
            s_club[s_free[k].from].money += fee;
            c->dirty = 1;
            squad_sort(c);
            move_log(&w->p, w->age, was->name, c->name, country_of(was), country_of(c), fee);
            s_movedAll++;
            break;
        }
    }
    s_freeN = 0;
}

/* Each club looks for somebody, `chance` in 1000. */
static void market(int32_t chance)
{
    const LcClub *mine = _isNationalSelector ? NULL : club_of(_selTeamNumber);
    if (!lists_make())
        return;
    const int32_t first = (int32_t)rnd((uint32_t)s_clubs);
    outgrown_make(mine);
    for (int32_t i = 0; i < s_clubs; i++) {
        LcClub *c = &s_club[(first + i) % s_clubs];
        if (c != mine && !is_national(c->file) && !c->locked && (int32_t)rnd(1000) < chance)
            buys(c, mine);
    }
    free_placed(mine);
}

static void money_first(LcClub *c) { c->money = squad_worth(c) * (12 + (int32_t)rnd(14)) / 100; }

/* The summer's: income for everybody, and the clubs' gaps filled. */
static void money_year(void)
{
    for (int32_t i = 0; i < s_clubs; i++) {
        LcClub *c = &s_club[i];
        if (is_national(c->file))
            continue;
        const int32_t all = squad_worth(c);
        c->money = clamp(c->money + all * (8 + (int32_t)rnd(9)) / 100, 0, all * 60 / 100 + 50);
        /* (fewer than it had: its own youngsters) */
        while (c->n < c->size - 3 && c->n < SQUAD && c->n >= 16) {
            const int32_t at = c->n++;
            c->pl[at] = c->pl[1 + rnd(15)];
            youngster(c, at, 19);
        }
    }
}

static void markets_first(void)
{
    const uint32_t kept = s_rng;
    s_rng = mix(s_seed ^ 0x4d4fu);
    for (int32_t i = 0; i < s_clubs; i++)
        money_first(&s_club[i]);
    s_rng = kept;
}

/* ---- loans --------------------------------------------------------------------------------------------
 *
 * One of the manager's players, or a youth team lad, at another club till January or the season's end. He is
 * in that club's squad (its copy here, so in its matches) and its line-up picks him or not; the record
 * below is the true one, so nothing that happens to the copy can lose him. The games he gets
 * count towards his growth as the manager's own do. Who comes back to a full squad waits for a place.
 * The world is only touched at the main screen (loans_step) and in the summer (loans_year). */

enum { LOANS = 8, LOAN_GOES = 0, LOAN_THERE, LOAN_BACK, LOAN_HOME };

typedef struct {
    LcPlayer l;
    uint8_t  hist[HIST];
    uint16_t owner;                     /* the manager's club */
    uint16_t file;                      /* where he is: club_at(file, ordinal) */
    uint8_t  ordinal;
    uint8_t  youth, summer;             /* a youth team lad; till the summer, else January */
    uint8_t  up;                        /* (LcOwn's) */
    uint8_t  state, shut, told;         /* LOAN_*; a closed window seen since; told that he waits */
    uint16_t starts, subs, fit;
} LcLoan;

static LcLoan  s_loan[LOANS];
static int32_t s_loans;

static void loan_drop(int32_t i)
{
    for (; i + 1 < s_loans; i++)
        s_loan[i] = s_loan[i + 1];
    s_loans--;
}

static int32_t place_of(const LcClub *c, const PlayerFile *p)
{
    for (int32_t i = 0; c && i < c->n; i++)
        if (same_name(c->pl[i].p.playerName, p->playerName) && c->pl[i].p.nationality == p->nationality)
            return i;
    return -1;
}

static const char *loan_club(const LcLoan *x)
{
    const LcClub *c = club_at(x->file, x->ordinal);
    return c ? (const char *)c->name : "A CLUB";
}

/* Into the loan club's squad. 0: no room there any more. */
static int32_t loan_put(LcLoan *x)
{
    LcClub *c = club_at(x->file, x->ordinal);
    if (!c || c->n >= SQUAD)
        return 0;
    LcPlayer l = x->l;
    l.since = s_year;                   /* (nobody buys him there, nobody lets him go) */
    l.bought = 1;
    player_clean(&l.p);
    const int32_t at = c->n++;
    c->pl[at] = l;
    shirt_free(c, at);
    c->dirty = 1;
    squad_sort(c);
    return 1;
}

/* Back into the manager's squad. */
static int32_t loan_joins(const LcLoan *x)
{
    if (!squad_join(&x->l, x->hist, x->starts, x->subs, x->fit))
        return 0;
    s_own[s_joined].up = x->up;
    return 1;
}

/* Out of it, the gap filled from its reserves (the index made). */
static void loan_take(const LcLoan *x)
{
    LcClub *c = club_at(x->file, x->ordinal);
    const int32_t at = place_of(c, &x->l.p);
    if (at < 0)
        return;
    const int32_t pos = position(&c->pl[at].p);
    int32_t gap = at;
    if (at < 16) {
        int32_t j = -1;
        for (int32_t k = 16; k < c->n; k++)
            if (here(&c->pl[k].p) && position(&c->pl[k].p) == pos &&
                (j < 0 || (uint8_t)c->pl[k].p.price > (uint8_t)c->pl[j].p.price))
                j = k;
        for (int32_t k = 16; k < c->n && j < 0 && pos; k++)
            if (here(&c->pl[k].p) && role(position(&c->pl[k].p)) == role(pos))
                j = k;
        if (j >= 0) {
            c->pl[at] = c->pl[j];
            gap = j;
        }
    }
    if (gap >= 16)
        place_gone(c, gap);
    else
        youngster(c, gap, 20);
    c->dirty = 1;
    line_up(c);
}

/* A player back in a club of his. */
static void club_gets(LcClub *c, const LcPlayer *l)
{
    if (!c || place_of(c, &l->p) >= 0)
        return;
    int32_t at = 16;
    if (c->n < SQUAD)
        at = c->n++;
    else
        for (int32_t k = 17; k < c->n; k++)
            if ((uint8_t)c->pl[k].p.price < (uint8_t)c->pl[at].p.price)
                at = k;
    c->pl[at] = *l;
    player_clean(&c->pl[at].p);
    c->pl[at].since = s_year;
    shirt_free(c, at);
    c->dirty = 1;
    squad_sort(c);
}

/* The manager has left his club: the player is that club's again. */
static void loan_to_owner(const LcLoan *x) { club_gets(club_of(x->owner), &x->l); }

/* The manager's club played: who was in his loan club's team? (as likely as its line-up has him) */
static void loans_match(void)
{
    const uint32_t kept = s_rng;
    for (int32_t i = 0; i < s_loans; i++) {
        LcLoan *x = &s_loan[i];
        const LcClub *c = x->state == LOAN_THERE ? club_at(x->file, x->ordinal) : NULL;
        const int32_t at = place_of(c, &x->l.p);
        if (at < 0)
            continue;
        x->fit++;
        s_rng = mix(name_hash(&x->l.p) ^ s_seed ^ (uint32_t)s_year * 7561u ^ (uint32_t)s_matches * 49157u);
        if (starts(c, at))
            rnd(100) < 88 ? x->starts++ : x->subs++;
        else if (rnd(100) < (at < 16 ? 50 : 25))
            x->subs++;
    }
    s_rng = kept;
}

/* The season over: they all come back, a year older (before the clubs' own year). */
static void loans_year(int32_t nation)
{
    for (int32_t i = 0; i < s_loans; ) {
        LcLoan *x = &s_loan[i];
        if (x->state == LOAN_THERE || x->state == LOAN_BACK)
            loan_take(x);
        if (nation || x->owner != _selTeamNumber) {
            loan_to_owner(x);
            loan_drop(i);
            continue;
        }
        const int32_t before = (uint8_t)x->l.p.price, was = x->state, play = played(x->starts, x->subs, x->fit, 1);
        memmove(x->hist + 1, x->hist, HIST - 1);
        x->hist[0] = (uint8_t)before;
        grow_years(&x->l, play, 1);
        x->l.since = 0;
        if (retires(&x->l, play)) {
            news_add("RETIRED: %s AGE %d.|", (const char *)x->l.p.playerName, (int)x->l.age);
            loan_drop(i);
            continue;
        }
        if (was == LOAN_THERE || was == LOAN_BACK)
            news_add("BACK FROM LOAN: %s AGE %d %+d, %d STARTS AND %d AS SUB FOR %s.|", (const char *)x->l.p.playerName,
                     (int)x->l.age, (int)((uint8_t)x->l.p.price - before), (int)x->starts, (int)x->subs, loan_club(x));
        fprintf(stderr, "[living] loan over: %s %d %+d, %d starts %d subs of %d at %s\n", (const char *)x->l.p.playerName,
                (int)x->l.age, (int)((uint8_t)x->l.p.price - before), (int)x->starts, (int)x->subs, (int)s_matches, loan_club(x));
        x->starts = x->subs = x->fit = 0;       /* (a new season's) */
        x->state = LOAN_HOME;
        i++;
    }
}

/* ---- players borrowed from bigger clubs ----
 *
 * An LcLoan the other way round: file/ordinal his own club, `owner` the manager's that has him. In the squad
 * he carries the game's LOAN mark (PF_LOAN: not sold, not listed); LivingCareer_Borrowed keeps him from what the
 * game does to its own loan-marked fillers. His club's copy is without him meanwhile. */

enum { BORROWS = 4 };
static LcLoan  s_borrow[BORROWS];
static int32_t s_borrows;

static void borrow_drop(int32_t i)
{
    for (; i + 1 < s_borrows; i++)
        s_borrow[i] = s_borrow[i + 1];
    s_borrows--;
}

int32_t LivingCareer_Borrowed(const PlayerFile *p)
{
    if (!s_borrows || !(p->positionAndFace & PF_LOAN) || !on())
        return 0;
    for (int32_t i = 0; i < s_borrows; i++)
        if (same_man(&s_borrow[i].l.p, p))
            return 1;
    return 0;
}

static int32_t borrow_slot(const LcLoan *x)             /* his place in the manager's squad; -1 */
{
    for (int32_t i = 0; i < _careerNumPlayers; i++) {
        const int32_t s = _currentMatchPlayers[i];
        if (s < OWN && (own_player(s)->positionAndFace & PF_LOAN) && same_man(own_player(s), &x->l.p))
            return s;
    }
    return -1;
}

/* Out of the manager's squad, the record as he is now, his games in it. */
static void borrow_leaves(LcLoan *x)
{
    extern void RemovePlayerFromTeam(uint16_t playerOrd);
    static const LcOwn nobody;
    const int32_t slot = borrow_slot(x);
    if (slot < 0)
        return;
    const LcOwn *o = own_at(slot);
    x->l.p = *own_player(slot);
    player_clean(&x->l.p);
    x->starts = o->starts;
    x->subs = o->subs;
    x->fit = o->fit;
    RemovePlayerFromTeam((uint16_t)slot);
    s_own[slot] = nobody;
}

/* Why this player of theirs cannot be had; NULL he can (lists_make() done). */
static const char *borrow_bar(const LcClub *c, int32_t i, int32_t us)
{
    if (!c || is_national(c->file) || c->locked || i < 0 || i >= c->n || !here(&c->pl[i].p))
        return "THEY DO NOT LEND PLAYERS.";
    if (curtain(country_of(c), World_FileCountry((uint8_t)(_selTeamNumber >> 8)), 0))
        return "NO LOANS ACROSS THE IRON CURTAIN.";
    const LcPlayer *l = &c->pl[i];
    const int32_t now = (uint8_t)l->p.price, pos = position(&l->p);
    for (int32_t k = 0; k < s_loans; k++)
        if (same_man(&s_loan[k].l.p, &l->p))
            return "HE IS YOURS, ON LOAN THERE.";
    if (c->level < us + 2)
        return "THEY ARE NOT A BIGGER CLUB THAN YOURS.|ONLY BIGGER CLUBS LEND YOU PLAYERS.";
    if (starts(c, i))
        return "HE PLAYS IN THEIR TEAM. THEY WANT TO KEEP HIM.";
    if (now > us + (l->age <= 21 ? 6 : l->age <= 25 ? 5 : 3))       /* (a youngster drops down for games, not a veteran) */
        return "HE THINKS HE IS TOO GOOD FOR YOUR CLUB.";
    if (l->since == s_year)
        return "THEY HAVE ONLY JUST SIGNED HIM.";
    if (i < 16 && l->age > 23)
        return "HE IS ON THEIR BENCH. THEY WANT TO KEEP HIM.";
    int32_t keepers = 0;
    for (int32_t k = 0; k < c->n; k++)
        keepers += position(&c->pl[k].p) == 0;
    if (c->n <= 17 || (pos == 0 && keepers < 3))
        return "THEY HAVE TOO FEW PLAYERS TO LET HIM GO.";
    return NULL;
}

/* The season over: they go (their games grow them as anyone's); back in their clubs once those have had their year. */
static void borrows_year(int32_t nation)
{
    for (int32_t i = 0; i < s_borrows; i++) {
        LcLoan *x = &s_borrow[i];
        if (x->state == LOAN_GOES)      /* (never left them) */
            continue;
        if (!nation)
            borrow_leaves(x);
        const int32_t before = (uint8_t)x->l.p.price;
        grow_years(&x->l, played(x->starts, x->subs, x->fit, 1), 1);
        news_add("BACK AT %s: %s AGE %d %+d, %d STARTS AND %d AS SUB FOR YOU.|", loan_club(x), (const char *)x->l.p.playerName,
                 (int)x->l.age, (int)((uint8_t)x->l.p.price - before), (int)x->starts, (int)x->subs);
        fprintf(stderr, "[living] borrowed: %s %d %+d back at %s, %d starts %d subs of %d\n", (const char *)x->l.p.playerName,
                (int)x->l.age, (int)((uint8_t)x->l.p.price - before), loan_club(x), (int)x->starts, (int)x->subs, (int)s_matches);
    }
}

static void borrows_home(void)
{
    for (int32_t i = 0; i < s_borrows; i++)
        if (s_borrow[i].state != LOAN_GOES)
            club_gets(club_at(s_borrow[i].file, s_borrow[i].ordinal), &s_borrow[i].l);
    s_borrows = 0;
}

typedef struct { uint16_t team, file; uint8_t ordinal, first, level; } LcLoanOffer;

/* Clubs that would take him, the best first: where he plays before where he sits. */
static int32_t loan_offers(const LcPlayer *l, LcLoanOffer o[3])
{
    const uint32_t kept = s_rng;
    const LcClub *mine = club_of(_selTeamNumber);
    const int32_t us = own_level(), most = us > 14 ? us - 2 : us + 2;       /* (a smaller club, not a rival) */
    const int32_t pos = position(&l->p), now = (uint8_t)l->p.price, home = World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    int32_t n = 0;
    if (!lists_make())
        return 0;
    s_rng = mix(name_hash(&l->p) ^ s_seed ^ 0x4c4fu ^ (uint32_t)s_year * 15485863u ^ (uint32_t)s_weekN * 32452843u);
    for (int32_t go = 0; go < 900 && n < 3; go++) {
        const LcClub *c = any_club(go < 500 ? home : REGION(region_of(home)), mine);
        if (!c || c->n > SQUAD - 3 || c->level > most || c->level > now + 3 || (go < 700 && c->level < now - 9) || curtain(home, country_of(c), 0))
            continue;
        int32_t low = 1000, full = 0;
        for (int32_t k = 0; k < 11; k++)
            if (position(&c->pl[c->order[k]].p) == pos && (uint8_t)c->pl[c->order[k]].p.price < low)
                low = (uint8_t)c->pl[c->order[k]].p.price;
        for (int32_t i = 0; i < s_loans; i++)
            full += s_loan[i].file == c->file && s_loan[i].ordinal == c->ordinal;
        const int32_t first = low < 1000 && now >= low + 2;
        if (full >= 2 || (!first && (go < 250 || now < low - 3)))
            continue;
        const uint16_t id = id_of(c);
        int32_t twice = id == 0xFFFF;
        for (int32_t i = 0; i < n; i++)
            twice |= o[i].team == id;
        if (twice)
            continue;
        const LcLoanOffer new = { id, c->file, c->ordinal, (uint8_t)first, c->level };
        int32_t k = n++;
        for (; k > 0 && (o[k - 1].first < first || (o[k - 1].first == first && o[k - 1].level < c->level)); k--)
            o[k] = o[k - 1];
        o[k] = new;
    }
    s_rng = kept;
    return n;
}

static LcLoan *loan_new(const LcPlayer *l, const uint8_t *hist, int32_t nHist, const LcLoanOffer *o, int32_t youth, int32_t summer)
{
    LcLoan *x = &s_loan[s_loans++];
    memset(x, 0, sizeof *x);
    x->l = *l;
    memcpy(x->hist, hist, (size_t)nHist);
    x->owner = _selTeamNumber;
    x->file = o->file;
    x->ordinal = o->ordinal;
    x->youth = (uint8_t)youth;
    x->summer = (uint8_t)summer;
    const LcClub *c = club_at(o->file, o->ordinal);
    move_log(&l->p, l->age, (const char *)_careerTeam.team.teamName, loan_club(x), World_FileCountry((uint8_t)(_selTeamNumber >> 8)),
             c ? country_of(c) : 0, -1);
    feed(FEED_MOVE, "%.22s GOES TO %s ON LOAN.", (const char *)l->p.playerName, loan_club(x));
    fprintf(stderr, "[living] loan: %.22s (%d, price %d) to %s%s\n", (const char *)l->p.playerName, (int)l->age,
            (int)(uint8_t)l->p.price, loan_club(x), summer ? "" : " till January");
    return x;
}

/* ---- the club's money ------------------------------------------------------------------------------------
 *
 * The game's own sums pay every top division of the world the same TV money, give the wages back with a tenth
 * on top and let the running costs follow the squad. Here (on from a career's start, or the next summer of one
 * begun before 0.8):
 *   - a club has a size: the year's wages (as the game counts them, unraised) it can live with. The crowds, the
 *     sponsors and the running costs follow it; it moves slowly, towards the clubs that usually finish where this
 *     one does (econ_summer);
 *   - the wages cost ECON_WAGES % of the game's: about half of what a club of its size takes;
 *   - the TV money is the league's (kTv), most by the week, the rest by the place in the table; who goes down
 *     has some of the old money for two years;
 *   - the sponsors make up what a club of that size and league needs to break even when the manager takes over.
 *     From there it is his.
 * A career is started level; what a squad costs above the club's size has to be won, sold or grown.
 * In debt: the board warns twice, bans signings, accepts offers for players, warns a last time and
 * sacks, with a transfer window always in between (econ_week). Who comes after finds the club with money put in. */

#define ECON_WAGES 220
#define ECON_GATE  50
#define ECON_ALL(w) ((w) / 10 * 44)                    /* what a club of this size takes in a year */

enum { E_WARN = 1, E_LAST, E_BAN, E_SELL, E_FINAL, E_SACK };
static const uint8_t kStage[] = { 0, 2, 12, 22, 34, 52, 66 };    /* weeks (money weeks, ~72 a year) in debt */

typedef struct {
    int32_t on, team, w0, com, fix, tv, para, para2, gate, gates, red, openN, told, wait, mark, bank, first, grew, level, inst;
} LcEcon;
static LcEcon  s_e;
static int32_t s_sellDue;
static char    s_board[700];            /* the board's words for the next main screen */

extern int32_t  _competitionBonuses, _startingBalance, _sensisoftPlcSponsorship, _totalTeamValue, _weeklyRunningCosts, _weeklyPlayerWages, _seasonGateReceiptsAccum;
extern uint16_t _wageScalingDivisor, _currentDivisionIndex, _expectedLeagueRankIndex, _youreSacked, _seasonWeeksDeducted;
extern CompetitionSlotBuffer _primaryCompetitionBuf;
extern uint16_t GetTeamValueBase(uint16_t avgPrice);
extern uint16_t GetAveragePlayerPrice(TeamFileEx *team);
extern uint16_t FindTeamInDIY(uint16_t teamNumber, DIYCompetition *comp);
static void econ_summer(void);
static int32_t s_uefaIn;                /* UEFA's money this season */
enum { SHORTS = 40 };
static uint32_t s_short[SHORTS];        /* the player search's shortlist: names */
enum { STARS = 32 };
static char    s_star[STARS][23];
static int32_t s_stars;                 /* (the world's top ten last told: stars_scan) */
static int32_t s_shorts;
static int32_t s_findStale = 1;         /* the search is to be made again */
/* (three tenths of it go on travel, bonuses and more staff) */
void LivingCareer_UefaIn(int32_t euros)
{
    extern int32_t _generalRunningCosts;
    if (!LivingCareer_Econ())
        return;
    s_uefaIn += euros;
    _newBalance -= euros / 10 * 3;
    _generalRunningCosts += euros / 10 * 3;
}

/* ---- the season over -------------------------------------------------------------------------- */

/* The season's transfers (the engine's list, oldest first) into the copy; the list is empty then. */
static void transfers_in(void)
{
    const int32_t n = _numForeignMarketPlayers2;
    for (int32_t k = 0; k < n; k++) {
        int32_t sold = 0;
        const MarketPlayer *m = &_careerForeignMarketPlayers[k];
        const uint8_t *id = (const uint8_t *)&m->teamId;
        LcClub *c = club_of((uint16_t)(id[0] << 8 | id[1]));
        const int32_t at = (uint8_t)m->playerOrdinal;
        if (!c || at >= c->n || !here(&m->player))
            continue;
        /* (a manager who left: the game writes his squad's 16 back into the club, in its own order -- they are all here since
         * the season's end, and half of them were there twice) */
        int32_t there = 0;
        for (int32_t i = 0; i < c->n; i++)
            there |= i != at && same_man(&c->pl[i].p, &m->player);
        if (there)
            continue;
        LcPlayer l = { m->player, 0, 0, 0, { 0 } };
        for (int32_t i = 0; i < OWN && !l.age; i++)     /* yours, sold */
            if (own_is(&s_own[i], &m->player))
                l.age = s_own[i].age, l.pot = s_own[i].pot, l.since = s_year, sold = 1, memcpy(l.was, s_own[i].was, WAS);
        const LcPlayer *t = l.age ? NULL : find(&m->player);
        if (t) {
            l.age = t->age;
            l.pot = t->pot;
            memcpy(l.was, t->was, WAS);
        } else if (!l.age) {                            /* a replacement the game made */
            l.age = (uint8_t)(19 + rnd(6));
            l.pot = (uint8_t)clamp((uint8_t)l.p.price + 1 + (int32_t)rnd(6), 2, 45);
        }
        l.pot = (uint8_t)(l.pot < (uint8_t)l.p.price ? (uint8_t)l.p.price : l.pot);
        LcPlayer old = c->pl[at];
        c->pl[at] = l;
        c->dirty = 1;
        if (!sold || !here(&old.p) || same_name(old.p.playerName, l.p.playerName))
            continue;
        /* (whom yours pushed out of the 16 is a reserve now) */
        player_clean(&old.p);
        int32_t low = -1;
        for (int32_t i = 16; i < c->n; i++)
            if (position(&c->pl[i].p) == position(&old.p) && (uint8_t)c->pl[i].p.price < (uint8_t)old.p.price)
                low = i;
        if (low < 0 && c->n < SQUAD)
            low = c->n++;
        if (low >= 0)
            c->pl[low] = old;
    }
    if (n)
        memset(_careerForeignMarketPlayers, 0, (size_t)n * sizeof *_careerForeignMarketPlayers);
    _numForeignMarketPlayers2 = 0;
    _pendingForeignPlayerCount = 0;
}

/* Players 17.. who left their clubs: their places go to youngsters. */
static void squads_filled(void)
{
    for (int32_t k = 0; k < g_sqx.n; k++) {
        const SqxLeft *e = &g_sqx.left[k];
        LcClub *c = e->team == _selTeamNumber ? NULL : club_at(e->team >> 8, e->team & 255);
        for (int32_t i = 16; c && i < c->n; i++)
            if (same_name(c->pl[i].p.playerName, e->name))
                youngster(c, i, 21);
    }
    g_sqx.n = g_sqx.ring = 0;
    g_cpuRepl.n = 0;
    SquadExtras_Changed();
}

/* The engine's copies of clubs: the players as they are now, a man still there with his goals. */
static void refresh(TeamFileEx *t, int32_t n, int32_t mid)
{
    for (int32_t i = 0; i < n; i++) {
        const uint16_t team = PACK_BE_U16(t[i].team.countryNumber, t[i].team.teamOrdinal);
        LcClub *c = team == _selTeamNumber ? NULL : club_of(team);
        if (!c || (mid && !c->dirty))
            continue;
        for (int32_t k = 0; k < 16; k++) {
            PlayerFile p = c->pl[k].p;
            for (int32_t j = 0; j < 16; j++)
                if (same_man(&t[i].players[j], &p)) {
                    memcpy(p.goalStats, t[i].players[j].goalStats, 4);
                    if (mid) {          /* (during a season: his cards, his injury, his form too) */
                        p.cardsInjuries = t[i].players[j].cardsInjuries;
                        p.form = t[i].players[j].form;
                        p.positionAndFace |= t[i].players[j].positionAndFace & PF_INFORM;
                    }
                    break;
                }
            t[i].team.playerNumbers[k] = c->order[k];
            /* (written after all 16 are read: below) */
            c->pl[k].p = p;
        }
        for (int32_t k = 0; k < 16; k++) {
            t[i].players[k] = c->pl[k].p;
            player_clean(&c->pl[k].p);
        }
        t[i].team.playerValuesDirty = TEAM_VALUES_DIRTY;
    }
}

static void live_refresh(int32_t mid)
{
    uint16_t parked = 0;
    TeamFileEx *p = Career_ParkedTeams(&parked);
    refresh(_selectedTeams, _numSelectedTeams, mid);
    refresh((TeamFileEx *)_tmdFileBuffer, _careerFileBuffer, mid);
    refresh(p, parked, mid);
    if ((_currentTeamNumber >> 8) < 200 && _currentTeamNumber != _selTeamNumber)
        refresh((TeamFileEx *)_currentTeam, 1, mid);
}

/* ---- the market's weeks, and bids for the manager's players --------------------------------------------- */

/* A change to the world during a season (the main screen up, nothing of a match in hand): the copy as it was,
 * the index made and the game's own transfers taken in; NULL: not now. */
static LcClub *edit_begin(void)
{
    LcClub *was = (LcClub *)malloc((size_t)s_clubs * sizeof *was);
    if (!was || !index_make()) {
        index_free();
        free(was);
        return NULL;
    }
    memcpy(was, s_club, (size_t)s_clubs * sizeof *was);
    for (int32_t i = 0; i < s_clubs; i++)
        s_club[i].dirty = 0;
    transfers_in();
    youth_moves();
    squads_filled();
    return was;
}

static void edit_end(LcClub *was)
{
    extern uint16_t _poolplyrLoaded;
    index_free();
    /* whoever moved leaves the game's lists: they say club and place */
    for (int32_t i = 0; i < s_clubs; i++) {
        uint16_t id = 0xFFFF;
        for (int32_t k = 0; s_club[i].dirty && k < SQUAD; k++)
            if (!same_name(was[i].pl[k].p.playerName, s_club[i].pl[k].p.playerName)) {
                if (id == 0xFFFF && (id = id_of(&s_club[i])) == 0xFFFF)
                    break;
                if (id != _selTeamNumber)
                    Career_RemovePlayerFromTeamInternal(id, (uint16_t)k);
            }
    }
    free(was);
    live_refresh(1);
    changed();
    _poolplyrLoaded = 0;                /* (the foreign list's players read again) */
    SquadExtras_Changed();
}

/* The game's own transfers since (the manager's buys and sales): into the copy at the main screen, not only at the next
 * week of the market or the summer. The search, the loans and the stars read the copy: who had signed for him was still
 * at his old club there, and whom he had sold nowhere. */
static void world_step(void)
{
    if (!_numForeignMarketPlayers2 && !g_sqx.n)
        return;
    const uint32_t kept = s_rng;
    const int32_t n = _numForeignMarketPlayers2, left = g_sqx.n;
    s_rng = mix(s_seed ^ 0x5753u ^ (uint32_t)_currentSeasonShowing * 15485863u ^ (uint32_t)(s_weekN + 1) * 32452843u ^ (uint32_t)s_matches * 7919u);
    LcClub *was = edit_begin();
    if (was) {
        edit_end(was);
        fprintf(stderr, "[living] the season's transfers taken in: %d, %d of players 17..\n", (int)n, (int)left);
    }
    s_rng = kept;
}

/* A week of the market. */
static void market_week(void)
{
    const uint32_t kept = s_rng, t0 = SDL_GetTicks();
    s_rng = mix(s_seed ^ 0x4d41u ^ (uint32_t)_currentSeasonShowing * 15485863u ^ (uint32_t)(s_weekN + 1) * 32452843u);
    LcClub *was = edit_begin();
    if (was) {
        s_weekN++;
        const int32_t before = s_movedAll;
        market(60);
        edit_end(was);
        fprintf(stderr, "[living] market week %d: %d moves (%u ms)\n", (int)s_weekN, (int)(s_movedAll - before),
                (unsigned)(SDL_GetTicks() - t0));
    }
    s_rng = kept;
}



/* A club somewhere that would have the manager's player, and what it would pay; 0xFFFF none. */
static uint16_t bidder(const LcPlayer *l, int32_t listed, int32_t *fee)
{
    const LcClub *mine = club_of(_selTeamNumber);
    const int32_t pos = position(&l->p), now = (uint8_t)l->p.price, own = own_level();
    const int32_t home = World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    const int32_t where = rnd(100) < 30 ? home : abroad(home);
    const int32_t guess = youth_guess(&l->p, l->age < 18 ? 17 : 18, l->pot);
    uint16_t best = 0xFFFF;
    int32_t found = 0, high = 0;
    for (int32_t go = 0; go < 300 && found < 4; go++) {     /* (the biggest of the first four) */
        const LcClub *c = any_club(where, mine);
        if (!c || c->level > now + 7 || c->level < own - (listed ? 9 : 3) || curtain(home, country_of(c), l->age))
            continue;
        int32_t low = 1000;             /* their man in his position */
        for (int32_t k = 0; k < 11; k++)
            if (position(&c->pl[c->order[k]].p) == pos && still(&c->pl[c->order[k]]) < low)
                low = still(&c->pl[c->order[k]]);
        const int32_t better = low < 1000 && still(l) >= low + 1, talent = l->age <= 21 && guess >= c->level + 3 && c->level >= own;
        const int32_t cover = listed && now >= c->level - 3;
        if (!better && !talent && !cover)
            continue;
        const int32_t pct = (listed ? 75 : 95) + (talent ? 15 : 0) + (int32_t)rnd(36);
        const int32_t pay = worth(l) * pct / 100;
        if (pay > c->money || pay < 5)
            continue;
        const uint16_t id = id_of(c);
        if (id == 0xFFFF)
            continue;
        if (!found++ || c->level > high) {
            best = id;
            high = c->level;
            *fee = snap(pay);
        }
    }
    return best;
}

int32_t LivingCareer_Bids(void)
{
    extern uint16_t _numOffers;
    extern uint8_t  _transferOfferTable[];
    extern int16_t  FindPlayerOnTransferMarket(uint16_t playerId), IsOfferTeamPlayerPairUnique(uint16_t teamId, uint16_t playerIdx);
    extern uint16_t IsPlayerInjured(PlayerFile *playerFile, int16_t mode);
    if (!on() || _isNationalSelector)
        return 0;
    const uint32_t kept = s_rng;
    s_rng = mix(s_seed ^ 0x4249u ^ (uint32_t)_currentSeasonShowing * 15485863u ^ (uint32_t)s_weekN * 49979687u ^ s_matches);
    if (!lists_make()) {
        s_rng = kept;
        return 0;
    }
    int32_t keepers = 0;
    for (int32_t i = 0; i < _careerNumPlayers; i++)
        keepers += _currentMatchPlayers[i] < OWN && position(own_player(_currentMatchPlayers[i])) == 0;
    const int32_t first = (int32_t)rnd(_careerNumPlayers ? _careerNumPlayers : 1);
    for (int32_t i = 0; i < _careerNumPlayers && _numOffers < 5 && _careerNumPlayers > 16; i++) {
        const int32_t slot = _currentMatchPlayers[(first + i) % _careerNumPlayers];
        const PlayerFile *p = slot < OWN ? own_player(slot) : NULL;
        if (!p || !here(p) || (p->positionAndFace & PF_LOAN) || (uint8_t)p->form == PLAYER_FORM_TRIALIST ||
            (position(p) == 0 && keepers < 2) || signed_now(p) || too_new(slot) || IsPlayerInjured((PlayerFile *)((uint8_t *)p - PF_OFF), -1))
            continue;
        const LcOwn *o = own_at(slot);
        LcPlayer l = { *p, o->age, o->pot, 0, { 0 }, 0 };
        const int32_t listed = FindPlayerOnTransferMarket((uint16_t)slot) == 0;
        if ((int32_t)rnd(1000) >= (listed ? 420 : 22 + ((uint8_t)p->price >= 30 ? 12 : 0) + (o->age <= 21 && o->pot >= 32 ? 18 : 0)))
            continue;
        int32_t fee = 0;
        const uint16_t id = bidder(&l, listed, &fee);
        if (id == 0xFFFF || !IsOfferTeamPlayerPairUnique(id, (uint16_t)slot))
            continue;
        TransferOfferEntry *e = &((TransferOfferEntry *)_transferOfferTable)[_numOffers];
        memset(e, 0, sizeof *e);
        e->teamOffering = id;
        e->primaryPlayerOrdinal = (int8_t)slot;
        e->secondPlayerOrdinal = e->swapPlayerOrdinal = e->extraPlayerOrdinal = -1;
        e->offerAmount = (uint16_t)fee;
        if (rnd(100) < 55) {            /* (they may go higher, once or twice) */
            const int32_t up = snap(fee * (108 + (int32_t)rnd(13)) / 100);
            e->negotiationStep1Amount = (int16_t)(up > fee ? up : 0);
            const int32_t up2 = snap(up * (106 + (int32_t)rnd(10)) / 100);
            if (up > fee && up2 > up && rnd(2))
                e->negotiationStep2Amount = (int16_t)up2;
        }
        e->lifespan = (uint8_t)(2 + rnd(4));
        _numOffers++;
        {
            char mm[24];
            const LcClub *from = club_of(id);
            feed(FEED_MOVE, "%s OFFER %s FOR %.22s.", from ? (const char *)from->name : "A CLUB", money(mm, sizeof mm, fee), (const char *)p->playerName);
        }
        fprintf(stderr, "[living] bid: %04x (country %d) %dK for %.22s (%d, price %d)%s\n", (unsigned)id,
                (int)World_FileCountry((uint8_t)(id >> 8)), (int)fee, (const char *)p->playerName, (int)o->age,
                (int)(uint8_t)p->price, listed ? " listed" : "");
    }
    s_rng = kept;
    return 1;
}

void LivingCareer_Week(void)
{
    if (on() && !_isNationalSelector)
        s_weeksDue++;
}

/* A computer club's player the market list should leave alone: just signed, or one of its eleven (mostly). */
int32_t LivingCareer_NotForSale(uint16_t team, uint16_t slot, uint16_t roll)
{
    const LcClub *c = on() ? club_of(team) : NULL;
    if (!c || slot >= c->n)
        return 0;
    return c->pl[slot].since == s_year || (starts(c, slot) && (roll & 3) != 0);
}

/* One move a season (a classic career: its transfers are open all year). Whoever signed for the manager this season, by
 * name; the others' `since` says it. */
static uint32_t s_signed[OWN];
static int32_t  s_signeds;

static int32_t signed_now(const PlayerFile *p)
{
    if (LivingCareer_Classic())
        for (int32_t i = 0; i < s_signeds; i++)
            if (s_signed[i] == man_hash(p) || s_signed[i] == name_hash(p))
                return 1;
    return 0;
}

/* The manager's lad in his first season out of the youth team: 1, and he is told. */
static int32_t new_here(uint16_t slot)
{
    if (!on() || _isNationalSelector || slot >= OWN || !here(own_player(slot)) || !too_new(slot))
        return 0;
    if (!Mods_IsRig()) {
        char t[200];
        snprintf(t, sizeof t, "%.22s HAS JUST COME UP FROM THE YOUTH TEAM.|HE CANNOT BE SOLD IN HIS FIRST SEASON,|BUT YOU CAN LOAN HIM OUT.",
                 (const char *)own_player(slot)->playerName);
        say_ok("TRANSFERS", t);
    }
    return 1;
}

int32_t LivingCareer_MovedAlready(uint16_t team, uint16_t slot)
{
    if (team == _selTeamNumber && new_here(slot))
        return 1;
    if (!LivingCareer_Classic() || _isNationalSelector)
        return 0;
    const LcClub *c = club_of(team);
    const int32_t own = team == _selTeamNumber;
    if (own ? slot >= OWN || !here(own_player(slot)) || !signed_now(own_player(slot)) : !c || slot >= c->n || c->pl[slot].since != s_year)
        return 0;
    const PlayerFile *p = own ? own_player(slot) : &c->pl[slot].p;
    if (!Mods_IsRig()) {
        char t[160];
        snprintf(t, sizeof t, "%.22s HAS ALREADY MOVED THIS SEASON.|A PLAYER CAN CHANGE CLUBS ONCE A SEASON.", (const char *)p->playerName);
        say_ok("TRANSFERS", t);
    }
    return 1;
}

/* The manager's deal with `team`: its player `slot` to him, or (`own`) his player there. 1 (and he is told): the Iron
 * Curtain forbids it. */
int32_t LivingCareer_Barred(uint16_t team, uint16_t slot, int32_t own)
{
    if (own && new_here(slot))
        return 1;
    if (!on() || _isNationalSelector || !curtain_up())
        return 0;
    const LcClub *c = club_of(team);
    if (!c || (own ? slot >= OWN || !here(own_player(slot)) : slot >= c->n))
        return 0;
    const int32_t us = World_FileCountry((uint8_t)(_selTeamNumber >> 8)), them = country_of(c);
    const PlayerFile *p = own ? own_player(slot) : &c->pl[slot].p;
    const int32_t why = curtain(own ? us : them, own ? them : us, own ? own_at(slot)->age : c->pl[slot].age);
    if (why) {
        char t[200];
        if (why == CURTAIN_IN)
            snprintf(t, sizeof t, "CLUBS BEHIND THE IRON CURTAIN|CANNOT SIGN PLAYERS FROM THE WEST.");
        else
            snprintf(t, sizeof t, "%.22s IS NOT ALLOWED TO LEAVE.|%s PLAYERS CAN GO %s AT %d.", (const char *)p->playerName,
                     why == CURTAIN_OUT ? "EASTERN" : "YUGOSLAV", why == CURTAIN_OUT ? "WEST" : "ABROAD",
                     why == CURTAIN_OUT ? CURTAIN_AGE : YUGOSLAV_AGE);
        fprintf(stderr, "[living] iron curtain: %.22s stays (%d)\n", (const char *)p->playerName, (int)why);
        say_ok("THE IRON CURTAIN", t);
    }
    return why != 0;
}

static void short_off(const PlayerFile *p);
static void player_moved(const ModPlayerMove *m)
{
    extern OfferOrdinals _offerOrdinals;
    if (!on() || _isNationalSelector)
        return;
    const int32_t sold = m->fromTeam == _selTeamNumber;
    const int32_t own = sold ? m->fromSlot : m->toSlot, theirs = sold ? m->toSlot : m->fromSlot;
    const LcClub *c = club_of(sold ? m->toTeam : m->fromTeam);
    if (!c || own >= OWN || !here(own_player(own)))
        return;
    if (!sold && s_signeds < OWN)
        s_signed[s_signeds++] = man_hash(own_player(own));
    if (!sold)
        short_off(own_player(own));
    s_findStale = 1;
    const int32_t fee = (sold ? own : theirs) == (int32_t)_offerOrdinals.offerPrimaryPlayerOrdinal ? (int32_t)_offerOrdinals.offerAmount : 0;
    const int32_t me = World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    const char *us = (const char *)_careerTeam.team.teamName;
    move_log(own_player(own), own_at(own)->age, sold ? us : (const char *)c->name, sold ? (const char *)c->name : us,
             sold ? me : country_of(c), sold ? country_of(c) : me, fee);
    char mm[24];
    if (fee > 0)
        feed(FEED_MOVE, sold ? "%.22s HAS LEFT FOR %s FOR %s." : "%.22s HAS JOINED FROM %s FOR %s.", (const char *)own_player(own)->playerName,
             (const char *)c->name, money(mm, sizeof mm, fee));
    else
        feed(FEED_MOVE, sold ? "%.22s HAS LEFT FOR %s." : "%.22s HAS JOINED FROM %s.", (const char *)own_player(own)->playerName, (const char *)c->name);
}

static void log_world(const char *when)
{
    if (getenv("SWOS_LIVING_DUMP")) {   /* (a test: the whole world, a file a year) */
        char path[512];
        snprintf(path, sizeof path, "%s/y%02d.txt", getenv("SWOS_LIVING_DUMP"), (int)s_year);
        FILE *f = fopen(path, "w");
        for (int32_t c = 0; f && c < s_clubs; c++)
            for (int32_t i = 0; i < s_club[c].n && !is_national(s_club[c].file); i++) {
                const LcPlayer *l = &s_club[c].pl[i];
                uint8_t k[7];
                skills_get(&l->p, k);
                if (here(&l->p))
                    fprintf(f, "%d|%d|%.16s|%d|%d|%.22s|%d|%d|%d|%d|%d|%d%d%d%d%d%d%d\n", (int)s_club[c].file, (int)s_club[c].ordinal, (const char *)s_club[c].name,
                            (int)s_club[c].level, (int)i, (const char *)l->p.playerName, (int)(uint8_t)l->p.nationality, (int)position(&l->p), (int)l->age,
                            (int)(uint8_t)l->p.price, (int)l->pot, k[0] & 7, k[1] & 7, k[2] & 7, k[3] & 7, k[4] & 7, k[5] & 7, k[6] & 7);
            }
        if (f)
            fclose(f);
    }
    int32_t n = 0, sum = 0, star = 0, kid = 0, wonder = 0, ages = 0, young = 0;
    for (int32_t c = 0; c < s_clubs; c++)
        for (int32_t i = 0; i < s_club[c].n && !is_national(s_club[c].file); i++) {
            const LcPlayer *l = &s_club[c].pl[i];
            if (!here(&l->p))
                continue;
            const int32_t pr = (uint8_t)l->p.price;
            n++; sum += pr; ages += l->age;
            star += pr >= 36; kid += l->age <= 18; wonder += l->age <= 18 && pr >= 30; young += l->age <= 21 && pr >= 36;
        }
    if (n)
        fprintf(stderr, "[living] %s: %d players, mean price %d.%02d, mean age %d.%d, stars (36+) %d, of 21 or less %d; "
                "18 or less %d, of them 30+ %d\n", when, (int)n, (int)(sum / n), (int)(sum * 100LL / n % 100),
                (int)(ages / n), (int)(ages * 10LL / n % 10), (int)star, (int)young, (int)kid, (int)wonder);
}

extern int32_t g_saveProving;
static int32_t s_wasYear, s_winWas;     /* (the news's: what it saw last) */
void LivingCareer_Reset(void)
{
    world_free();
    memset(s_own, 0, sizeof s_own);
    s_matches = 0;
    s_news[0] = s_youthNews[0] = 0;
    s_hasNews = 0;
    s_youthN = s_soldN = 0;
    s_youthTeam = 0xFFFF;
    s_upName[0] = 0;
    s_loans = s_borrows = 0;
    s_year = 1;
    s_moves = s_records = 0;
    s_moveN = s_weekN = 0;
    s_weeksDue = 0;
    /* (a career saved without the mod has none of these, and the last one's are not its) */
    memset(&s_e, 0, sizeof s_e);
    memset(&s_j, 0, sizeof s_j);
    s_board[0] = 0;
    s_uefaIn = s_sellDue = s_shorts = s_signeds = s_stars = 0;
    s_feeds = s_feedNew = 0;
    s_newsTeam = 0xFFFF;
    if (!g_saveProving)                 /* (a save read back at once: the same career, which has seen its news) */
        s_wasYear = s_winWas = -1;
    changed();
}

void LivingCareer_SeasonOver(void)
{
    if (!on() || !index_make()) {
        index_free();
        return;
    }
    const uint32_t t0 = SDL_GetTicks();
    jobs_leaving();
    Nations_SeasonOver();
    s_rng = mix(s_seed ^ (uint32_t)_currentSeasonShowing * 7919u);
    s_news[0] = s_youthNews[0] = 0;
    s_hasNews = 0;
    s_retired = 0;
    const int32_t curtainWas = curtain_up();
    s_year = (uint8_t)(s_year < 250 ? s_year + 1 : 250);
    if (curtainWas && !curtain_up())
        feed(FEED_MOVE, "THE IRON CURTAIN IS FALLING: PLAYERS FROM THE EAST CAN SIGN FOR ANY CLUB.");
    s_moves = 0;
    s_moveN = 0;
    s_weekN = 0;
    s_signeds = 0;
    const int32_t nation = _isNationalSelector != 0;
    for (int32_t i = 0; !nation && i < _careerNumPlayers && i < OWN; i++)
        if (_currentMatchPlayers[i] < OWN && here(own_player(_currentMatchPlayers[i])))
            own_at(_currentMatchPlayers[i]);            /* (before anything moves) */
    econ_summer();
    transfers_in();
    youth_moves();
    squads_filled();
    LcClub *mine = nation ? NULL : club_of(_selTeamNumber);
    s_newsTeam = _selTeamNumber;
    borrows_year(nation);
    loans_year(nation);
    if (!nation) {
        own_year();
        youth_year();
    }
    for (int32_t i = 0; i < s_clubs; i++)
        if (&s_club[i] != mine && !is_national(s_club[i].file))
            club_year(&s_club[i]);
    talent_year(mine);
    borrows_home();
    index_free();
    if (index_make()) {                 /* the summer's market */
        s_movedAll = s_movedAbroad = 0;
        money_year();
        market(nation ? 900 : 700);
        market(nation ? 900 : 500);
        fprintf(stderr, "[living] the summer's market: %d moves, %d of them abroad\n", (int)s_movedAll, (int)s_movedAbroad);
    }
    index_free();
    if (index_make()) {
        for (int32_t i = 0; i < s_clubs; i++)
            if (is_national(s_club[i].file))
                nation_year(&s_club[i]);
        if (nation)
            own_nation();
    }
    index_free();
    live_refresh(0);
    s_matches = 0;
    s_weeksDue = 0;
    changed();
    char when[48];
    snprintf(when, sizeof when, "season %d over, %d retired", (int)_currentSeasonShowing + 1, (int)s_retired);
    log_world(when);
    fprintf(stderr, "[living] a year in %u ms\n", (unsigned)(SDL_GetTicks() - t0));
}

void LivingCareer_Appearance(uint16_t slot, int32_t kind)
{
    if (!on() || _isNationalSelector || slot >= OWN)
        return;
    if (slot == _currentMatchPlayers[0])
        s_matches++, loans_match();
    LcOwn *o = own_at(slot);
    const uint8_t ci = own_player(slot)->cardsInjuries;
    if (kind || (ci >> 5 < 2 && !(ci & 3)))     /* (hurt or suspended: no fault of his, nor the manager's) */
        o->fit++;
    if (!kind)
        return;
    if (kind == 2) o->starts++; else o->subs++;
}

/* ---- the engine's reads ------------------------------------------------------------------------ */

void LivingCareer_TeamFile(int32_t file, uint8_t *buf)
{
    if (!on())
        return;
    const int32_t n = *(const uint16_t *)buf;
    TeamFileEx *t = (TeamFileEx *)(buf + 2);
    for (int32_t i = 0; i < n && i < 256; i++) {
        const LcClub *c = club_at(file, i);
        if (!c)
            continue;
        for (int32_t k = 0; k < 16; k++) {
            t[i].players[k] = c->pl[k].p;
            t[i].team.playerNumbers[k] = c->order[k];
        }
        t[i].team.playerValuesDirty = TEAM_VALUES_DIRTY;
    }
}

int32_t LivingCareer_Extras(uint16_t team, PlayerFile *players, int8_t *wage, int32_t n)
{
    const LcClub *c = on() ? club_at(team >> 8, team & 255) : NULL;
    if (!c)
        return n;
    const int32_t now = c->n - 16;
    for (int32_t i = 0; i < now && i < SQX_MAX; i++) {
        const LcPlayer *l = &c->pl[16 + i];
        if (wage)                       /* (his file's wage is for the player he was) */
            wage[i] = l->bought ? -2 : i < n && same_name(players[i].playerName, l->p.playerName) &&
                      players[i].price == l->p.price ? wage[i] : -1;
        players[i] = l->p;
    }
    return now;
}

void LivingCareer_MarketPool(PoolPlayer *pool, int32_t count)
{
    if (!on())
        return;
    for (int32_t i = 0; i < count; i++) {
        const uint8_t *id = (const uint8_t *)&pool[i].teamId;
        const LcClub *c = club_of((uint16_t)(id[0] << 8 | id[1]));
        const int32_t at = (uint8_t)pool[i].playerOrdinal;
        if (c && at < c->n && here(&c->pl[at].p))
            pool[i].player = c->pl[at].p;
    }
}

/* ---- the mod: a career starts, is saved, is loaded ---------------------------------------------- */

static int32_t s_wasYear, s_winWas;
static int32_t s_signeds;
static uint32_t s_signed[OWN];
static int32_t s_early;                 /* the world is made already (LivingCareer_ClassicStart) */
static void career_new(void)
{
    if (s_early) {
        s_early = 0;
        return;
    }
    if (!world_known() || (classic_world() && !ModApi_SettingInt(SLUG, "classic", 1)))
        return;                         /* (the classic career as it always was) */
    memset(s_own, 0, sizeof s_own);
    s_matches = 0;
    s_youthN = s_soldN = 0;
    s_youthTeam = 0xFFFF;
    s_upName[0] = 0;
    s_loans = s_borrows = 0;
    s_year = 1;
    s_moves = s_records = 0;
    s_moveN = s_weekN = 0;
    s_weeksDue = 0;
    s_seed = Mods_IsRig() ? 20262027u : mix((uint32_t)time(NULL) ^ (uint32_t)SDL_GetPerformanceCounter());
    if (getenv("SWOS_LIVING_SEED"))
        s_seed = (uint32_t)strtoul(getenv("SWOS_LIVING_SEED"), NULL, 0);
    s_rng = s_seed;
    s_ready = world_first();
    changed();
    memset(&s_e, 0, sizeof s_e);
    memset(&s_j, 0, sizeof s_j);
    s_e.on = 1;
    s_e.team = 0xFFFF;
    s_board[0] = 0;
    s_uefaIn = s_sellDue = s_shorts = s_signeds = s_stars = 0;
    s_feeds = s_feedNew = 0;
    s_wasYear = s_winWas = -1;
    if (s_ready) {
        Nations_CareerNew(s_seed);
        log_world("the career starts");
    }
}

#define PL_BYTES (41 + WAS + 1)         /* a player in the save: 41 of them in version 1 (0.1), 46 in 2 */
#define CLUB_BYTES (22 + 17 + 1 + 4)    /* a club before its players: 22 till version 2 */
static const char k64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

#define YOUTH_BYTES (38 + 2 + WAS + 3)
#define SOLD_BYTES  (2 + 38 + 2 + WAS)
static int32_t hex_put(char *out, int32_t at, const void *from, int32_t n)
{
    for (int32_t i = 0; i < n; i++, at += 2)
        snprintf(out + at, 3, "%02x", ((const uint8_t *)from)[i]);
    return at;
}
static void hex_get(const char **from, void *to, int32_t n)
{
    for (int32_t i = 0; i < n; i++, *from += 2) {
        unsigned v = 0;
        sscanf(*from, "%2x", &v);
        ((uint8_t *)to)[i] = (uint8_t)v;
    }
}

static void youth_load(const char *json, int32_t len)
{
    const char *t;
    int n;
    double team = 0xFFFF;
    mjson_get_number(json, len, "$.youth_team", &team);
    if (team < 0 || team >= 0xFFFF)     /* (before 0.3: made when it is looked at) */
        return;
    s_youthTeam = (uint16_t)team;
    if (mjson_find(json, len, "$.youth", &t, &n) == MJSON_TOK_STRING)
        for (t++, n -= 2; n >= YOUTH_BYTES * 2 && s_youthN < YOUTH; n -= YOUTH_BYTES * 2) {
            LcYouth *y = &s_youth[s_youthN++];
            hex_get(&t, &y->p, 38); hex_get(&t, &y->age, 1); hex_get(&t, &y->pot, 1);
            hex_get(&t, y->was, WAS); hex_get(&t, y->hist, 3);
            y->p.playerName[22] = 0;
        }
    if (mjson_find(json, len, "$.sold", &t, &n) == MJSON_TOK_STRING)
        for (t++, n -= 2; n >= SOLD_BYTES * 2 && s_soldN < SOLD; n -= SOLD_BYTES * 2) {
            LcSold *d = &s_sold[s_soldN++];
            uint8_t id[2];
            memset(d, 0, sizeof *d);
            hex_get(&t, id, 2); hex_get(&t, &d->l.p, 38); hex_get(&t, &d->l.age, 1); hex_get(&t, &d->l.pot, 1);
            hex_get(&t, d->l.was, WAS);
            d->team = (uint16_t)(id[0] << 8 | id[1]);
            d->l.p.playerName[22] = 0;
        }
}

static void news_load(const char *json, int32_t len)
{
    const char *t;
    int n;
    double team = 0xFFFF;
    mjson_get_number(json, len, "$.news_team", &team);
    s_newsTeam = (uint16_t)team;
    if (mjson_find(json, len, "$.news", &t, &n) == MJSON_TOK_STRING && n > 2 && (n - 2) / 2 < (int)sizeof s_news) {
        t++;
        hex_get(&t, s_news, (n - 2) / 2);
        s_news[(n - 2) / 2] = 0;
    }
    if (mjson_find(json, len, "$.youth_news", &t, &n) == MJSON_TOK_STRING && n > 2 && (n - 2) / 2 < (int)sizeof s_youthNews) {
        t++;
        hex_get(&t, s_youthNews, (n - 2) / 2);
        s_youthNews[(n - 2) / 2] = 0;
    }
}

#define LOAN_BYTES (38 + 2 + WAS + HIST + 12)
static int32_t icon_here(const PlayerFile *p)
{
    if (s_iconIn[icon_bit(p) >> 3] >> (icon_bit(p) & 7) & 1)
        return 1;
    for (int32_t i = 0; i < s_youthN; i++)
        if (same_name(s_youth[i].p.playerName, p->playerName))
            return 1;
    for (int32_t i = 0; i < s_soldN; i++)
        if (same_name(s_sold[i].l.p.playerName, p->playerName))
            return 1;
    for (int32_t i = 0; i < s_loans + s_borrows; i++)
        if (same_name((i < s_loans ? &s_loan[i] : &s_borrow[i - s_loans])->l.p.playerName, p->playerName))
            return 1;
    for (int32_t i = 0; _gameType == GAME_TYPE_CAREER && i < OWN && i < _careerNumPlayers; i++)
        if (same_name(own_player(i)->playerName, p->playerName))
            return 1;
    return 0;
}

/* The game's own new men (a trialist, transfer_market.c): is the name in ICONS' lists, or anybody's in the world? */
int32_t LivingCareer_IconsHaveName(const char *name)
{
    PlayerFile p;
    if (!World_Icons())
        return 0;
    memset(&p, 0, sizeof p);
    snprintf((char *)p.playerName, sizeof p.playerName, "%.22s", name);
    if (icon_name(&p))
        return 1;
    for (int32_t i = 0; on() && i < s_clubs; i++)
        for (int32_t k = 0; k < s_club[i].n; k++)
            if (same_name(s_club[i].pl[k].p.playerName, p.playerName))
                return 1;
    for (int32_t i = 0; on() && i < s_youthN; i++)
        if (same_name(s_youth[i].p.playerName, p.playerName))
            return 1;
    return 0;
}

static void icons_load(const char *json, int32_t len)
{
    const char *t;
    int n;
    icons_none();
    if (!s_came || mjson_find(json, len, "$.icons", &t, &n) != MJSON_TOK_STRING || n <= 2)
        return;
    double year = 1;
    mjson_get_number(json, len, "$.year", &year);
    const int32_t bytes = (n - 2) / 2;
    uint8_t *z = (uint8_t *)malloc((size_t)bytes);
    mz_ulong got = (mz_ulong)s_cameN;
    if (!z)
        return;
    t++;
    hex_get(&t, z, bytes);
    if (bytes == s_cameN / 8 + 1)                       /* (1.2 test 1: a bit a man, no year) */
        for (int32_t i = 0; i < s_cameN; i++)
            s_came[i] = (z[i >> 3] >> (i & 7) & 1) ? (uint8_t)clamp((int32_t)year, 1, 250) : 0;
    else if (mz_uncompress(s_came, &got, z, (mz_ulong)bytes) != MZ_OK || got != (mz_ulong)s_cameN)
        memset(s_came, 0, (size_t)s_cameN);
    free(z);
}

static void loans_load(const char *json, int32_t len, const char *key, LcLoan *list, int32_t most, int32_t *count)
{
    const char *t;
    int n;
    if (mjson_find(json, len, key, &t, &n) != MJSON_TOK_STRING)
        return;
    for (t++, n -= 2; n >= LOAN_BYTES * 2 && *count < most; n -= LOAN_BYTES * 2) {
        LcLoan *x = &list[(*count)++];
        uint8_t v[12];
        memset(x, 0, sizeof *x);
        hex_get(&t, &x->l.p, 38); hex_get(&t, &x->l.age, 1); hex_get(&t, &x->l.pot, 1);
        hex_get(&t, x->l.was, WAS); hex_get(&t, x->hist, HIST); hex_get(&t, v, 12);
        x->l.p.playerName[22] = 0;
        x->l.bought = list == s_loan;
        x->owner = (uint16_t)(v[0] << 8 | v[1]);
        x->file = (uint16_t)(v[2] << 8 | v[3]);
        x->ordinal = v[4]; x->youth = v[5]; x->summer = v[6]; x->state = v[7]; x->shut = v[8]; x->told = v[9];
        x->starts = v[10]; x->subs = v[11];
    }
}

#define MOVE_BYTES (23 + 17 + 17 + 11)
static int32_t moves_read(const char *json, int32_t len, const char *key, LcMove *list, int32_t most)
{
    const char *t;
    int n;
    int32_t count = 0;
    if (mjson_find(json, len, key, &t, &n) != MJSON_TOK_STRING)
        return -1;
    for (t++, n -= 2; n >= MOVE_BYTES * 2 && count < most; n -= MOVE_BYTES * 2) {
        LcMove *m = &list[count++];
        uint8_t v[11];
        hex_get(&t, m->name, 23); hex_get(&t, m->from, 17); hex_get(&t, m->to, 17); hex_get(&t, v, 11);
        m->name[22] = 0;
        m->from[16] = m->to[16] = 0;
        m->fee = v[0] << 16 | v[1] << 8 | v[2];
        if (m->fee == 0xFFFFFF)
            m->fee = -1;                /* (a loan) */
        m->age = v[3]; m->now = v[4]; m->pos = v[5]; m->home = v[6]; m->fromC = v[7]; m->toC = v[8];
        m->when = (uint16_t)(v[9] << 8 | v[10]);
    }
    return count;
}
static void moves_load(const char *json, int32_t len)
{
    const int32_t n = moves_read(json, len, "$.moves", s_move, MOVES), all = moves_read(json, len, "$.moves_all", s_record, RECORDS);
    s_moves = n > 0 ? n : 0;
    for (int32_t i = 0; i < s_moves; i++)
        if (s_move[i].when > s_moveN)
            s_moveN = s_move[i].when;
    s_records = all > 0 ? all : 0;
    for (int32_t i = 0; all < 0 && i < s_moves; i++)    /* (an older save: from this season on) */
        record_add(&s_move[i]);
}
static void moves_write(ModJsonWriter *out, const char *key, const LcMove *list, int32_t n)
{
    ModJson_Printf(out, ",\"%s\":\"", key);
    for (int32_t i = 0; i < n; i++) {
        char one_[2 * MOVE_BYTES + 1];
        const LcMove *m = &list[i];
        const uint8_t tail[MOVE_BYTES - 57] = { (uint8_t)((uint32_t)m->fee >> 16), (uint8_t)((uint32_t)m->fee >> 8),
            (uint8_t)m->fee, m->age, m->now, m->pos, m->home, m->fromC, m->toC, (uint8_t)(m->when >> 8), (uint8_t)m->when };
        int32_t at = hex_put(one_, 0, m->name, 23);
        at = hex_put(one_, at, m->from, 17);
        at = hex_put(one_, at, m->to, 17);
        hex_put(one_, at, tail, (int32_t)sizeof tail);
        ModJson_Printf(out, "%s", one_);
    }
    ModJson_Printf(out, "\"");
}

/* The world as its files have it (base_club), for a loaded career; `names`: the clubs' names too. */
static void files_read(int32_t names)
{
    WorldEdit_Suspend(1);
    base_begin();
    uint8_t *buf = (uint8_t *)malloc(2 + 256 * sizeof(TeamFileEx));
    int32_t pools = 0;
    const TeamPool *tp = World_TeamPools(&pools);
    for (int32_t file = 0; buf && file < LC_POOL_FILE + pools; file++) {
        const char *pool = file >= LC_POOL_FILE ? tp[file - LC_POOL_FILE].json : NULL;
        if (no_country(file) || (file >= 200 && !pool))
            continue;
        const int32_t n = pool ? DataJson_LoadWorldTeamFile(pool, buf, 256) : DataJson_LoadTeamFileForCountry(file, buf, 256);
        for (int32_t i = 0; i < n; i++) {
            LcClub *c = club_at(file, i);
            if (c && names)
                memcpy(c->name, ((const TeamFileEx *)(buf + 2))[i].team.teamName, 16);
            base_club(file, &((const TeamFileEx *)(buf + 2))[i]);
        }
    }
    free(buf);
    base_end();
    WorldEdit_Suspend(0);
}

/* Who the entry of a place is about, as his name will be read again: a save clears what is behind its end, all but his looks
 * (jb_player). Somebody who has left the place: by the name he had, and nobody has it when it is read. */
static uint32_t own_hash(int32_t i)
{
    int8_t n[23];
    memcpy(n, own_is(&s_own[i], own_player(i)) ? own_player(i)->playerName : s_own[i].name, sizeof n);
    for (int32_t k = 0, end = 0; k < 22; k++) {
        end |= !n[k];
        n[k] = end ? 0 : n[k];
    }
    if (n[21])
        n[22] = 0;
    else if (!((uint8_t)n[22] & 0x80))  /* (not chosen by hand: the Mod's three bits) */
        n[22] &= 7;
    return fnv(2166136261u, (const uint8_t *)n, 23);
}

static void career_save(ModJsonWriter *out)
{
    if (!on())
        return;
    /* a club: file (2), ordinal, n, level, levelX, its line-up (16), then n players of PL_BYTES */
    const size_t one = CLUB_BYTES + SQUAD * PL_BYTES;
    uint8_t *raw = (uint8_t *)malloc((size_t)s_clubs * one), *w = raw;
    if (!raw)
        return;
    for (int32_t i = 0; i < s_clubs; i++) {
        const LcClub *c = &s_club[i];
        *w++ = (uint8_t)(c->file >> 8); *w++ = (uint8_t)c->file;
        *w++ = c->ordinal; *w++ = c->n; *w++ = c->level; *w++ = c->levelX;
        memcpy(w, c->order, 16); w += 16;
        memcpy(w, c->name, 17); w += 17;
        *w++ = c->size;
        for (int32_t k = 24; k >= 0; k -= 8)
            *w++ = (uint8_t)((uint32_t)c->money >> k);
        for (int32_t k = 0; k < c->n; k++) {
            memcpy(w, &c->pl[k].p, 38); w += 38;
            *w++ = c->pl[k].age; *w++ = c->pl[k].pot; *w++ = c->pl[k].bought;
            memcpy(w, c->pl[k].was, WAS); w += WAS;
            *w++ = c->pl[k].since;
        }
    }
    mz_ulong len = mz_compressBound((mz_ulong)(w - raw));
    uint8_t *z = (uint8_t *)malloc(len);
    char *text = z ? (char *)malloc((len + 2) / 3 * 4 + 4) : NULL;
    if (text && mz_compress2(z, &len, raw, (mz_ulong)(w - raw), 4) == MZ_OK) {
        char *t = text;
        for (mz_ulong i = 0; i < len; i += 3) {
            const uint32_t v = (uint32_t)z[i] << 16 | (i + 1 < len ? (uint32_t)z[i + 1] << 8 : 0) | (i + 2 < len ? z[i + 2] : 0);
            *t++ = k64[v >> 18]; *t++ = k64[v >> 12 & 63];
            *t++ = i + 1 < len ? k64[v >> 6 & 63] : '='; *t++ = i + 2 < len ? k64[v & 63] : '=';
        }
        *t = 0;
        ModJson_Printf(out, "\"year\":%u,\"week\":%u,\"version\":3,\"seed\":%u,\"matches\":%u,\"clubs\":%d,\"size\":%u,\"own\":[", (unsigned)s_year, (unsigned)s_weekN, (unsigned)s_seed,
                       (unsigned)s_matches, (int)s_clubs, (unsigned)(w - raw));
        for (int32_t i = 0, any = 0; i < OWN; i++)
            if (s_own[i].age) {
                const uint8_t *a = s_own[i].was, *h = s_own[i].hist;
                /* (0.1 wrote the first six) */
                ModJson_Printf(out, "%s[%d,%d,%d,%d,%d,%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", any ? "," : "", (int)i, (int)s_own[i].age, (int)s_own[i].pot,
                               (int)s_own[i].starts, (int)s_own[i].subs,
                               (unsigned)own_hash(i), a[0], a[1], a[2], a[3], a[4],
                               h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7], (int)s_own[i].fit);
                any = 1;
            }
        ModJson_Printf(out, "]");
        mz_ulong cameLen = s_came ? mz_compressBound((mz_ulong)s_cameN) : 0;
        uint8_t *cameZ = cameLen ? (uint8_t *)malloc(cameLen) : NULL;
        if (cameZ && mz_compress2(cameZ, &cameLen, s_came, (mz_ulong)s_cameN, 6) == MZ_OK) {
            char *t = (char *)malloc((size_t)cameLen * 2 + 1);
            if (t) {
                hex_put(t, 0, cameZ, (int32_t)cameLen);
                ModJson_Printf(out, ",\"icons\":\"%s\"", t);
            }
            free(t);
        }
        free(cameZ);
        ModJson_Printf(out, ",\"promoted\":[0");       /* (places, 100 on the loans', and LcOwn's `up`) */
        for (int32_t i = 0; i < OWN + s_loans; i++) {
            const int32_t up = i < OWN ? (s_own[i].age ? s_own[i].up : 0) : s_loan[i - OWN].up;
            if (up >= s_year)
                ModJson_Printf(out, ",%d,%d", (int)(i < OWN ? i : 100 + i - OWN), (int)up);
        }
        char hex[YOUTH * YOUTH_BYTES * 2 + 1], hex2[SOLD * SOLD_BYTES * 2 + 1];
        int32_t n = 0, n2 = 0;
        hex[0] = hex2[0] = 0;
        for (int32_t i = 0; i < s_youthN; i++) {
            const LcYouth *y = &s_youth[i];
            n = hex_put(hex, n, &y->p, 38); n = hex_put(hex, n, &y->age, 1); n = hex_put(hex, n, &y->pot, 1);
            n = hex_put(hex, n, y->was, WAS); n = hex_put(hex, n, y->hist, 3);
        }
        for (int32_t i = 0; i < s_soldN; i++) {
            const LcSold *d = &s_sold[i];
            const uint8_t id[2] = { (uint8_t)(d->team >> 8), (uint8_t)d->team };
            n2 = hex_put(hex2, n2, id, 2); n2 = hex_put(hex2, n2, &d->l.p, 38); n2 = hex_put(hex2, n2, &d->l.age, 1);
            n2 = hex_put(hex2, n2, &d->l.pot, 1); n2 = hex_put(hex2, n2, d->l.was, WAS);
        }
        ModJson_Printf(out, "],\"youth_team\":%u,\"youth\":\"%s\",\"sold\":\"%s\"", (unsigned)s_youthTeam, hex, hex2);
        static char news[2 * sizeof s_news + 1], young[2 * sizeof s_youthNews + 1];
        news[0] = young[0] = 0;
        hex_put(news, 0, s_news, (int32_t)strlen(s_news));
        hex_put(young, 0, s_youthNews, (int32_t)strlen(s_youthNews));
        ModJson_Printf(out, ",\"news_team\":%u,\"news\":\"%s\",\"youth_news\":\"%s\"", (unsigned)s_newsTeam, news, young);
        for (int32_t way = 0; way < 2; way++) {
        ModJson_Printf(out, way ? "\",\"borrowed\":\"" : ",\"loans\":\"");
        for (int32_t i = 0; i < (way ? s_borrows : s_loans); i++) {
            const LcLoan *x = way ? &s_borrow[i] : &s_loan[i];
            char h[2 * LOAN_BYTES + 1];
            const uint8_t tail[LOAN_BYTES - 38 - 2 - WAS - HIST] = { (uint8_t)(x->owner >> 8), (uint8_t)x->owner, (uint8_t)(x->file >> 8),
                (uint8_t)x->file, x->ordinal, x->youth, x->summer, x->state, x->shut, x->told, (uint8_t)x->starts, (uint8_t)x->subs };
            int32_t at = hex_put(h, 0, &x->l.p, 38);
            at = hex_put(h, at, &x->l.age, 1); at = hex_put(h, at, &x->l.pot, 1);
            at = hex_put(h, at, x->l.was, WAS); at = hex_put(h, at, x->hist, HIST);
            hex_put(h, at, tail, (int32_t)sizeof tail);
            ModJson_Printf(out, "%s", h);
        }
        }
        ModJson_Printf(out, "\"");
        ModJson_Printf(out, ",\"fit\":[");             /* (the loans', then the borrowed ones') */
        for (int32_t i = 0; i < s_loans + s_borrows; i++)
            ModJson_Printf(out, "%s%d", i ? "," : "", (int)(i < s_loans ? s_loan[i].fit : s_borrow[i - s_loans].fit));
        ModJson_Printf(out, "],\"econ\":[");
        for (uint32_t i = 0; i < sizeof s_e / sizeof(int32_t); i++)
            ModJson_Printf(out, "%s%d", i ? "," : "", (int)((const int32_t *)&s_e)[i]);
        ModJson_Printf(out, "],\"jobs\":[");
        for (uint32_t i = 0; i < sizeof s_j / sizeof(int32_t); i++)
            ModJson_Printf(out, "%s%d", i ? "," : "", (int)((const int32_t *)&s_j)[i]);
        ModJson_Printf(out, "],\"weeks_due\":%d,\"uefa_in\":%d,\"shortlist\":[", (int)s_weeksDue, (int)s_uefaIn);
        for (int32_t i = 0; i < s_shorts; i++)
            ModJson_Printf(out, "%s%u", i ? "," : "", (unsigned)s_short[i]);
        ModJson_Printf(out, "]");
        if (s_signeds) {
            char all[8 * OWN + 1];
            hex_put(all, 0, s_signed, s_signeds * 4);
            ModJson_Printf(out, ",\"signed\":\"%s\"", all);
        }
        if (s_stars) {
            char all[2 * sizeof s_star + 1];
            hex_put(all, 0, s_star, s_stars * 23);
            ModJson_Printf(out, ",\"stars\":\"%s\"", all);
        }
        ModJson_Printf(out, ",\"feed_new\":%d,\"feed\":\"", (int)s_feedNew);
        for (int32_t i = 0; i < s_feeds; i++) {
            char one_[2 * sizeof(LcNews) + 1];
            hex_put(one_, 0, &s_feed[i], (int32_t)sizeof(LcNews));
            ModJson_Printf(out, "%s", one_);
        }
        ModJson_Printf(out, "\"");
        moves_write(out, "moves", s_move, s_moves);
        moves_write(out, "moves_all", s_record, s_records);
        ModJson_Printf(out, ",\"world\":\"%s\"", text);
        const int32_t nat = Nations_Save(NULL, 0);
        char *natHex = nat ? (char *)malloc(2 * (size_t)nat + 1) : NULL;
        if (natHex) {
            Nations_Save(natHex, 2 * nat + 1);
            ModJson_Printf(out, ",\"nations\":\"");
            for (int32_t i = 0; i < 2 * nat; i += 100)
                ModJson_Printf(out, "%.100s", natHex + i);
            ModJson_Printf(out, "\"");
            free(natHex);
        }
    }
    free(text); free(z); free(raw);
}

static int32_t world_read(const char *b64, int32_t n, uint32_t size, int32_t clubs, int32_t one, int32_t head)
{
    uint8_t back[256], *z = (uint8_t *)malloc((size_t)n / 4 * 3 + 3), *raw = (uint8_t *)malloc((size_t)size + 1);
    size_t zn = 0;
    int32_t ok = 0;
    memset(back, 0, sizeof back);
    for (int32_t i = 0; i < 64; i++)
        back[(uint8_t)k64[i]] = (uint8_t)i;
    for (int32_t i = 0; z && i + 3 < n; i += 4) {
        const uint32_t v = (uint32_t)back[(uint8_t)b64[i]] << 18 | (uint32_t)back[(uint8_t)b64[i + 1]] << 12 |
                           (uint32_t)back[(uint8_t)b64[i + 2]] << 6 | back[(uint8_t)b64[i + 3]];
        z[zn++] = (uint8_t)(v >> 16);
        if (b64[i + 2] != '=') z[zn++] = (uint8_t)(v >> 8);
        if (b64[i + 3] != '=') z[zn++] = (uint8_t)v;
    }
    mz_ulong got = size;
    if (z && raw && mz_uncompress(raw, &got, z, (mz_ulong)zn) == MZ_OK && got == size) {
        const uint8_t *r = raw, *end = raw + size;
        ok = 1;
        for (int32_t i = 0; i < clubs && ok; i++) {
            const int32_t file = end - r >= head ? r[0] << 8 | r[1] : FILES, pn = file < FILES ? r[3] : 0;
            LcClub *c = file < FILES && pn >= 16 && pn <= SQUAD && end - r >= head + pn * one && !club_at(file, r[2])
                        ? club_add(file, r[2]) : NULL;
            if (!c) {
                ok = 0;
                break;
            }
            c->n = (uint8_t)pn; c->level = r[4]; c->levelX = r[5];
            for (int32_t k = 0; k < 16; k++)
                c->order[k] = r[6 + k] & 15;
            c->size = c->n;
            if (head == CLUB_BYTES) {
                memcpy(c->name, r + 22, 16);
                c->size = r[39];
                c->money = (int32_t)((uint32_t)r[40] << 24 | (uint32_t)r[41] << 16 | (uint32_t)r[42] << 8 | r[43]);
            }
            r += head;
            for (int32_t k = 0; k < pn; k++, r += one) {
                memcpy(&c->pl[k].p, r, 38);
                c->pl[k].p.playerName[22] = 0;
                c->pl[k].age = r[38]; c->pl[k].pot = r[39]; c->pl[k].bought = r[40];
                if (one >= 41 + WAS)
                    memcpy(c->pl[k].was, r + 41, WAS);
                if (one == PL_BYTES)
                    c->pl[k].since = r[41 + WAS];
            }
        }
    }
    free(z);
    free(raw);
    return ok;
}

void LivingCareer_ClassicStart(void)
{
    s_early = 0;
    if (!classic_world() || !Mods_IsOn(SLUG))
        return;
    career_new();
    s_early = 1;
    SquadExtras_Changed();
}

static void career_load(const char *json, int32_t len)
{
    LivingCareer_Reset();
    if (!world_known())
        return;
    double seed = 0, matches = 0, clubs = 0, size = 0, version = 1;
    const char *t, *own;
    int tn, on_;
    if (json)
        mjson_get_number(json, len, "$.version", &version);
    if (json && mjson_get_number(json, len, "$.clubs", &clubs) && mjson_get_number(json, len, "$.size", &size) &&
        clubs > 0 && clubs < 65536 && size > 0 && size < 1e8 &&
        mjson_find(json, len, "$.world", &t, &tn) == MJSON_TOK_STRING && tn > 2 &&
        world_read(t + 1, tn - 2, (uint32_t)size, (int32_t)clubs, version >= 3 ? PL_BYTES : version >= 2 ? 41 + WAS : 41,
                   version >= 3 ? CLUB_BYTES : 22)) {
        mjson_get_number(json, len, "$.seed", &seed);
        mjson_get_number(json, len, "$.matches", &matches);
        s_seed = (uint32_t)seed;
        s_matches = (uint16_t)matches;
        if (mjson_find(json, len, "$.own", &own, &on_) == MJSON_TOK_ARRAY)
            for (const char *p = own + 1, *e = own + on_; p && p < e;) {
                int slot, age, pot, st, sb;
                unsigned h, v[WAS + HIST] = { 0 }, fit = s_matches;     /* (a save before 0.9E has none: he was there) */
                if (sscanf(p, "[%d,%d,%d,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]", &slot, &age, &pot, &st, &sb, &h,
                           &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12], &fit) >= 6 && slot >= 0 && slot < OWN &&
                    !_isNationalSelector && fnv(2166136261u, (const uint8_t *)own_player(slot)->playerName, 23) == h) {
                    own_name(&s_own[slot], own_player(slot));
                    s_own[slot].age = (uint8_t)age; s_own[slot].pot = (uint8_t)pot;
                    s_own[slot].starts = (uint16_t)st; s_own[slot].subs = (uint16_t)sb;
                    s_own[slot].fit = (uint16_t)fit;
                    for (int32_t i = 0; i < WAS + HIST; i++)
                        *(i < WAS ? &s_own[slot].was[i] : &s_own[slot].hist[i - WAS]) = (uint8_t)v[i];
                }
                p = strchr(p, ']');
                if (p) p += 2;
            }
        youth_load(json, len);
        icons_load(json, len);
        news_load(json, len);
        memset(&s_e, 0, sizeof s_e);    /* (a save before 0.8 has none: from its next summer) */
        s_board[0] = 0;
        s_sellDue = 0;
        for (uint32_t i = 0; i < sizeof s_e / sizeof(int32_t); i++) {
            char key[24];
            double v = 0;
            snprintf(key, sizeof key, "$.econ[%u]", (unsigned)i);
            if (mjson_get_number(json, len, key, &v))
                ((int32_t *)&s_e)[i] = (int32_t)v;
        }
        for (uint32_t i = 0; i < sizeof s_j / sizeof(int32_t); i++) {       /* (before beta 15 none: jobs_ready) */
            char key[24];
            double v = 0;
            snprintf(key, sizeof key, "$.jobs[%u]", (unsigned)i);
            if (mjson_get_number(json, len, key, &v))
                ((int32_t *)&s_j)[i] = (int32_t)v;
        }
        {
            double v = 0;
            mjson_get_number(json, len, "$.uefa_in", &v);
            s_uefaIn = (int32_t)v;
            for (s_shorts = 0; s_shorts < SHORTS; s_shorts++) {
                char key[24];
                snprintf(key, sizeof key, "$.shortlist[%d]", (int)s_shorts);
                if (!mjson_get_number(json, len, key, &v))
                    break;
                s_short[s_shorts] = (uint32_t)v;
            }
        }
        s_feeds = s_feedNew = s_signeds = s_stars = 0;
        if (!g_saveProving)
            s_wasYear = s_winWas = -1;
        {
            const char *t;
            int n;
            double v = 0;
            if (mjson_find(json, len, "$.signed", &t, &n) == MJSON_TOK_STRING)
                for (t++, n -= 2; n >= 8 && s_signeds < OWN; n -= 8)
                    hex_get(&t, &s_signed[s_signeds++], 4);
            if (mjson_find(json, len, "$.stars", &t, &n) == MJSON_TOK_STRING)
                for (t++, n -= 2; n >= 46 && s_stars < STARS; n -= 46)
                    hex_get(&t, s_star[s_stars++], 23);
            if (mjson_find(json, len, "$.feed", &t, &n) == MJSON_TOK_STRING)
                for (t++, n -= 2; n >= (int)(2 * sizeof(LcNews)) && s_feeds < FEED; n -= (int)(2 * sizeof(LcNews))) {
                    hex_get(&t, &s_feed[s_feeds], (int32_t)sizeof(LcNews));
                    s_feed[s_feeds++].text[FEED_TEXT - 1] = 0;
                }
            if (mjson_get_number(json, len, "$.feed_new", &v))
                s_feedNew = clamp((int32_t)v, 0, s_feeds);
        }
        loans_load(json, len, "$.loans", s_loan, LOANS, &s_loans);
        loans_load(json, len, "$.borrowed", s_borrow, BORROWS, &s_borrows);
        for (int32_t i = 1; i < 2 * (OWN + LOANS); i += 2) {
            char key[24], key2[24];
            double at = -1, up = 0;
            snprintf(key, sizeof key, "$.promoted[%d]", (int)i);
            snprintf(key2, sizeof key2, "$.promoted[%d]", (int)i + 1);
            if (!mjson_get_number(json, len, key, &at) || !mjson_get_number(json, len, key2, &up))
                break;
            if (at >= 0 && at < OWN)
                s_own[(int32_t)at].up = (uint8_t)up;
            else if (at >= 100 && at < 100 + s_loans)
                s_loan[(int32_t)at - 100].up = (uint8_t)up;
        }
        for (int32_t i = 0; i < s_loans + s_borrows; i++) {
            char key[24];
            double v = s_matches;
            snprintf(key, sizeof key, "$.fit[%d]", (int)i);
            mjson_get_number(json, len, key, &v);
            *(i < s_loans ? &s_loan[i].fit : &s_borrow[i - s_loans].fit) = (uint16_t)v;
        }
        if (version >= 3) {
            double v = 1;
            if (mjson_get_number(json, len, "$.year", &v))
                s_year = (uint8_t)v;
            if (mjson_get_number(json, len, "$.week", &v))
                s_weekN = (uint16_t)v;
            /* The weeks of the market still to be played. (A save before it had them: an autosave is read back to prove it,
             * and lost the week each time, so its clubs had bought nobody. In the worlds with no windows, as many as the
             * matches he has played.) */
            if (mjson_get_number(json, len, "$.weeks_due", &v))
                s_weeksDue = clamp((int32_t)v, 0, 60);
            else if (classic_world() && !_isNationalSelector)
                s_weeksDue = clamp((int32_t)s_matches - (int32_t)s_weekN, 0, 40);
            moves_load(json, len);
            files_read(0);
        } else {                        /* (a save from before the market) */
            files_read(1);
            markets_first();
        }
        s_ready = 1;
        if (mjson_find(json, len, "$.nations", &t, &tn) == MJSON_TOK_STRING && tn > 2)
            Nations_Load(t + 1, tn - 2, s_seed);
        else
            Nations_Load(NULL, 0, s_seed);
        if (_isNationalSelector)
            Nations_Refill();
        fprintf(stderr, "[living] %d clubs loaded\n", (int)s_clubs);
    } else if (!json && classic_world()) {
        return;                         /* (a classic career without it: as it was) */
    } else {
        if (json)
            fprintf(stderr, "[living] the save's section cannot be read: the world's files instead\n");
        s_seed = mix((uint32_t)time(NULL));
        s_ready = world_first();        /* (a career from before the mod: it lives from now on) */
    }
    changed();
}

static void news_show(void)
{
    static const char *const ok[] = { "CONTINUE" };
    if (s_news[0])
        ModApi_ShowDialog("SQUAD NEWS", s_news, ok, 1, 0);
    if (s_youthNews[0])
        ModApi_ShowDialog("YOUTH TEAM NEWS", s_youthNews, ok, 1, 0);
}

static void before_continue(void)
{
    if (!s_hasNews || !on())
        return;
    s_hasNews = 0;
    if (s_newsTeam != _selTeamNumber) { /* (he has left them) */
        s_news[0] = s_youthNews[0] = 0;
        return;
    }
    fprintf(stderr, "[living] news: %s %s\n", s_news, s_youthNews);
    if (!Mods_IsRig())
        news_show();
}

/* ---- ages on the screens, and a player's card ------------------------------------------------------
 *
 * THE CARD: on a squad screen (a career's own, a club's, a nation's) a click on a player's head, or
 * LEFT on his row (on your own squad LEFT lights his shirt number first: LEFT again), shows him: his
 * skills, white, one that went up last summer green, one that went down red; your own players also
 * their seasons, their games and what the coach thinks of them. Display only. */

extern MenuEntry _menuEntries[];
extern uint8_t   _currentMenu[];
extern int16_t   _menuControlsDirection, _menuControlsDirection2;
extern volatile uint16_t _fire, _shortFire;
extern uint8_t   _pl1Fire, _left;
extern void SquadAfterDrawCommon(void *entry);
extern void FillRectangle(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
extern void FormatPlayerValueOrStatusText(uint8_t *base, uint8_t *dst);
extern void DrawMenu(void);
extern void SetExitMenuFlag(void);
extern int _menu_draw_x_offset;
extern uint16_t _menuPalette[256];
extern void WriteCopperPalette(uint16_t *palette);

enum { ROW_FIRST = 28, ROWS = 17, HEAD_W = 13 };        /* (squadMenu's rows; its heads' column) */
enum { WHITE = 2, GREEN = 250 /* (lent: the menus' own 14 is dark) */, RED = 10, YELLOW = 15, DIM = 1 };

typedef struct {
    PlayerFile p;
    uint16_t   team;
    uint8_t    slot, own;
} LcRow;

static LcRow   s_row[ROWS];             /* the squad on the screen, as last drawn */
static LcRow   s_card[OWN + ROWS];      /* the players the card goes through */
static int32_t s_cards, s_shown, s_ask = -1;
static int32_t s_cardSlot;              /* whose card is up */

/* The manager's own player in this place. */
static int32_t is_own(uint16_t team, int32_t slot, const PlayerFile *p)
{
    return team == _selTeamNumber && !_isNationalSelector && slot < OWN && same_man(own_player(slot), p);
}

/* Anybody's else record in the copy of the world: at his club, else anywhere. */
static const LcPlayer *seek(uint16_t team, const PlayerFile *p)
{
    const LcClub *c = team != 0xFFFF ? club_of(team) : NULL;
    for (int32_t i = 0; c && i < c->n; i++)
        if (same_man(&c->pl[i].p, p))
            return &c->pl[i];
    for (int32_t i = 0; c && i < c->n; i++)
        if (same_name(c->pl[i].p.playerName, p->playerName))
            return &c->pl[i];
    for (int32_t k = 0; k < s_clubs; k++)               /* (a list that does not say whose he is) */
        for (int32_t i = 0; i < s_club[k].n; i++)
            if (same_man(&s_club[k].pl[i].p, p))
                return &s_club[k].pl[i];
    return NULL;
}

/* "NAME 23", the name cut to what the cell has room for: whole words first, then letters. */
static void name_and_age(char *out, size_t cap, const char *name, int32_t age, int32_t width)
{
    char n[32];
    snprintf(n, sizeof n, "%.28s", name);
    snprintf(out, cap, "%s %d", n, (int)age);
    if (width <= 0 || ModApi_TextWidth(out, 1) <= width)
        return;
    char *sp = strchr(n, ' ');
    if (sp && sp - n > 1 && n[1] != '.') {              /* CAMERON CARTER-VICKERS: C. CARTER-VICKERS */
        n[1] = '.';
        memmove(n + 2, sp, strlen(sp) + 1);
        snprintf(out, cap, "%s %d", n, (int)age);
    }
    for (size_t len = strlen(n); len > 4 && ModApi_TextWidth(out, 1) > width; ) {
        n[--len] = 0;
        snprintf(out, cap, "%s. %d", n, (int)age);
    }
}

/* A name of at most `width`: TRENT ALEXANDER-ARNOLD, T. ALEXANDER-ARNOLD. */
static void name_fit(char *out, size_t cap, const PlayerFile *p, int32_t width)
{
    snprintf(out, cap, "%.22s", (const char *)p->playerName);
    if (ModApi_TextWidth(out, 1) <= width)
        return;
    char *sp = strchr(out, ' ');
    if (sp && sp - out > 1 && out[1] != '.') {
        out[1] = '.';
        memmove(out + 2, sp, strlen(sp) + 1);
    }
    for (size_t len = strlen(out); len > 4 && ModApi_TextWidth(out, 1) > width; )
        out[--len] = 0;
}

/* (the squad screen's columns: LivingCareer_SquadMenuInit) */
enum { SQ_NAME_W = 104, SQ_AGE = 138, SQ_NAT = 192, SQ_APPS = 220, SQ_GOALS = 248, SQ_VALUE = 257, SQ_OVR = 300, SQ_END = 308 };
static int32_t s_sqWide;                /* a club's squad: all of its columns are ours (LivingCareer_SquadMenuInit) */

/* A national team's man on the screens where the original has stars (InitPlayerValueDisplayStruct): his overall. NULL: the stars. */
const char *LivingCareer_Overall(const PlayerFile *p)
{
    static char text[32][8];
    static int32_t next;
    if (!on() || !here(p))
        return NULL;
    char *t = text[next++ & 31];
    snprintf(t, sizeof text[0], "%d", (int)(uint8_t)p->price);
    return t;
}

static void row_drawn(const ModPlayerRow *row)
{
    static char text[64][40];
    static int32_t next;
    const int32_t squad = row->screen == MODROWS_SQUAD, kept = squad && row->row >= 0 && row->row < ROWS;
    if (kept)
        s_row[row->row].p.playerName[0] = 0;
    if (!on() || !row->player || !here(row->player) || row->screen == MODROWS_PLAY_MATCH)
        return;
    const int32_t own = is_own(row->team, row->slot, row->player);
    const LcPlayer *l = own ? NULL : seek(row->team, row->player);
    const int32_t age = own ? own_at(row->slot)->age : l ? l->age : 0;
    if (kept)
        s_row[row->row] = (LcRow){ *row->player, row->team, row->slot, (uint8_t)own };
    if (squad && !s_sqWide && !ModApi_SquadGoalsView()) {
        /* (a national squad's: the overall, not the stars: squad_drawn; and of his goals, the original's four numbers with one
         * heading, the last under the stars, only their sum) */
        _menuEntries[57].isInvisible = 1;
        if (!_menuEntries[63].isInvisible) {
            _menuEntries[55].isInvisible = _menuEntries[59].isInvisible = _menuEntries[60].isInvisible = 1;
            _menuEntries[61].isInvisible = _menuEntries[62].isInvisible = 1;
            _menuEntries[63].x = _menuEntries[13].x + _menuEntries[13].dwWidth / 2 - _menuEntries[63].dwWidth / 2;
        }
    }
    if (!age)
        return;
    char *t = text[next++ & 63];
    const int32_t cell = squad ? 48 : row->firstCell + 3;
    const char *shown = squad ? (const char *)row->player->playerName : (const char *)(uintptr_t)_menuEntries[cell].fg;
    int32_t x = 0, x2 = 0;
    ModApi_MenuEntryRect(cell, &x, NULL, NULL, NULL);
    ModApi_MenuEntryRect(squad ? 49 : cell + 1, &x2, NULL, NULL, NULL);
    if (squad)                                  /* (his age has a column of its own: squad_drawn) */
        name_fit(t, sizeof text[0], row->player, SQ_NAME_W - 4);
    else
        name_and_age(t, sizeof text[0], shown, age, x2 > x ? x2 - x - 2 : 0);
    ModApi_MenuText(cell, t);
}

/* The squad row whose head is at x, y; -1 none. */
static int32_t row_of(const MenuEntry *e)
{
    const int32_t r = e ? (int32_t)e->ordinal - ROW_FIRST : -1;
    return r >= 0 && r < ROWS && !e->isInvisible && (uintptr_t)e->afterDrawCb == (uintptr_t)SquadAfterDrawCommon &&
           here(&s_row[r].p) ? r : -1;
}

int32_t LivingCareer_Click(int32_t x, int32_t y)
{
    if (!on() || x < 0 || x >= HEAD_W)
        return 0;
    for (int32_t i = 0; i < ROWS; i++) {
        const MenuEntry *e = &_menuEntries[ROW_FIRST + i];
        if (ROW_FIRST + i < ((const Menu *)_currentMenu)->numEntries && row_of(e) == i && y >= e->y && y < e->y + e->dwHeight) {
            s_ask = i;
            return 1;
        }
    }
    return 0;
}

void LivingCareer_AskCard(int32_t row) { if (on()) s_ask = row; }

/* (a test, SWOS_LIVING_TEST_SELL: three players listed, every bid taken, at the main screen) */
static void test_sell(const Menu *menu)
{
    extern void ContestMenuInit(void), Career_AcceptOffer_SellPlayer(void), AddPlayerToTransferMarket(uint16_t playerId);
    extern int16_t FindPlayerOnTransferMarket(uint16_t playerId);
    extern uint16_t _numOffers, _numPlayersOnTransferMarket;
    extern uint8_t _transferOfferTable[];
    extern OfferOrdinals _offerOrdinals;
    static int32_t on_ = -1;
    if (on_ < 0)
        on_ = getenv("SWOS_LIVING_TEST_SELL") != NULL;
    if (!on_ || _isNationalSelector || (uintptr_t)menu->onInit != (uintptr_t)ContestMenuInit)
        return;
    for (int32_t i = 17; i < _careerNumPlayers && _numPlayersOnTransferMarket < 3; i++)
        if (FindPlayerOnTransferMarket(_currentMatchPlayers[i]) != 0)
            AddPlayerToTransferMarket(_currentMatchPlayers[i]);
    while (_numOffers) {
        const TransferOfferEntry e = *(const TransferOfferEntry *)_transferOfferTable;
        char name[24];
        snprintf(name, sizeof name, "%.22s", (const char *)own_player((uint8_t)e.primaryPlayerOrdinal)->playerName);
        _offerOrdinals.teamOffering = e.teamOffering;
        _offerOrdinals.offerAmount = e.offerAmount;
        _offerOrdinals.offerPrimaryPlayerOrdinal = (uint16_t)e.primaryPlayerOrdinal;
        _offerOrdinals.numExtraPlayersWanted = _offerOrdinals.offerSwapPlayerOrdinal = _offerOrdinals.offerExtraPlayerOrdinal = -1;
        const int32_t bank = _newBalance, n = _careerNumPlayers;
        Career_AcceptOffer_SellPlayer();
        const TeamFileEx *t = GetTeamPointer(e.teamOffering);
        int32_t in = 0;
        for (int32_t k = 0; k < 16; k++)
            in |= !strncmp((const char *)t->players[k].playerName, name, 22);
        fprintf(stderr, "[living] test: %s sold to %.16s for %dK: bank %+d, squad %d -> %d, there %d\n", name, (const char *)t->team.teamName,
                (int)e.offerAmount, (int)(_newBalance - bank), (int)n, (int)_careerNumPlayers, (int)in);
    }
}

/* The loans' turn at the main screen: who goes goes, who is due comes home. 1: something was shown. */
static int32_t loans_step(void)
{
    char t[700] = "";
    int32_t due = 0;
    if ((!s_loans && !s_borrows) || _isNationalSelector)
        return 0;
    const int32_t windows = TransferWindow_On(), open = !windows || TransferWindow_Open();
    for (int32_t i = 0; i < s_loans; i++) {
        LcLoan *x = &s_loan[i];
        if (windows && !open)
            x->shut = 1;
        if (x->state == LOAN_THERE && !x->summer && x->shut && open)
            x->state = LOAN_BACK;       /* (January) */
        due |= x->state == LOAN_GOES || x->state == LOAN_BACK || x->owner != _selTeamNumber;
    }
    for (int32_t i = 0; i < s_borrows; i++) {
        LcLoan *x = &s_borrow[i];
        if (windows && !open)
            x->shut = 1;
        if (x->state == LOAN_THERE && ((!x->summer && x->shut && open) || x->owner != _selTeamNumber || borrow_slot(x) < 0)) {
            borrow_leaves(x);           /* (January; or the game has let him go) */
            x->state = LOAN_BACK;
            if (strlen(t) + 110 < sizeof t)
                snprintf(t + strlen(t), sizeof t - strlen(t), "%s GOES BACK TO %s: %d STARTS, %d AS SUB FOR YOU.|",
                         (const char *)x->l.p.playerName, loan_club(x), (int)x->starts, (int)x->subs);
        }
        due |= x->state != LOAN_THERE;
    }
    if (due) {
        LcClub *was = edit_begin();
        if (!was)
            return 0;
        for (int32_t i = 0; i < s_loans; ) {
            LcLoan *x = &s_loan[i];
            if (x->owner != _selTeamNumber) {
                if (x->state == LOAN_THERE || x->state == LOAN_BACK)
                    loan_take(x);
                loan_to_owner(x);
                loan_drop(i);
                continue;
            }
            if (x->state == LOAN_GOES)
                x->state = loan_put(x) ? LOAN_THERE : LOAN_HOME;
            else if (x->state == LOAN_BACK) {
                loan_take(x);
                x->state = LOAN_HOME;
                if (strlen(t) + 110 < sizeof t)
                    snprintf(t + strlen(t), sizeof t - strlen(t), "%s IS BACK FROM %s: %d STARTS, %d AS SUB.|",
                             (const char *)x->l.p.playerName, loan_club(x), (int)x->starts, (int)x->subs);
            }
            i++;
        }
        for (int32_t i = 0; i < s_borrows; i++) {
            LcLoan *x = &s_borrow[i];
            if (x->state == LOAN_GOES) {
                loan_take(x);
                x->state = LOAN_THERE;
            } else if (x->state == LOAN_BACK) {
                club_gets(club_at(x->file, x->ordinal), &x->l);
                borrow_drop(i--);
            }
        }
        edit_end(was);
    }
    for (int32_t i = 0; i < s_loans; ) {
        LcLoan *x = &s_loan[i];
        int32_t twice = 0;
        if (x->state != LOAN_HOME) {
            i++;
            continue;
        }
        for (int32_t k = 0; k < _careerNumPlayers; k++)     /* (bought back meanwhile) */
            twice |= _currentMatchPlayers[k] < OWN && same_man(own_player(_currentMatchPlayers[k]), &x->l.p);
        if (!twice && x->youth && x->l.age <= 18 && s_youthTeam == _selTeamNumber && s_youthN < YOUTH) {
            LcYouth *y = &s_youth[s_youthN++];
            memset(y, 0, sizeof *y);
            y->p = x->l.p;
            y->age = x->l.age;
            y->pot = x->l.pot;
            memcpy(y->was, x->l.was, WAS);
            memcpy(y->hist, x->hist, sizeof y->hist);
        } else if (!twice && !loan_joins(x)) {
            if (!x->told && strlen(t) + 110 < sizeof t)
                snprintf(t + strlen(t), sizeof t - strlen(t), "NO ROOM FOR %s: YOUR SQUAD HAS 30. HE WAITS ON THE LOANS SCREEN.|",
                         (const char *)x->l.p.playerName);
            x->told = 1;
            i++;
            continue;
        }
        fprintf(stderr, "[living] loan: %s home, squad %d\n", (const char *)x->l.p.playerName, (int)_careerNumPlayers);
        loan_drop(i);
    }
    if (!t[0])
        return 0;
    feed_lines(FEED_MOVE, t);
    fprintf(stderr, "[living] loans: %s\n", t);
    if (Mods_IsRig())
        return 0;
    say_ok("LOANS", t);
    return 1;
}

static const char *country_name(int32_t c);
/* A season's TV money of a club of the middle of its top division, in thousands at the game's 1/20 of the real
 * euros; the second, third and fourth levels. Orders of size from the published deals, not exact sums. */
static const struct { const char *name; int16_t tv[4]; } kTv[] = {
    { "ENGLAND", { 5500, 600, 110, 70 } }, { "SPAIN", { 3300, 300, 10, 2 } }, { "GERMANY", { 3300, 600, 60, 2 } },
    { "ITALY", { 2700, 200, 15, 2 } },     { "FRANCE", { 1100, 120, 10, 2 } }, { "TURKIYE", { 400, 30, 5, 2 } },
    { "PORTUGAL", { 450, 35, 5, 2 } },     { "NETHERLANDS", { 350, 20, 2, 1 } }, { "BELGIUM", { 300, 20, 2, 1 } },
    { "BRAZIL", { 700, 80, 10, 2 } },      { "MEXICO", { 500, 30, 5, 2 } },     { "USA", { 350, 10, 2, 1 } },
    { "SAUDI ARABIA", { 500, 20, 2, 1 } }, { "ARGENTINA", { 180, 15, 5, 2 } },  { "JAPAN", { 180, 40, 10, 2 } },
    { "RUSSIA", { 150, 15, 2, 1 } },       { "SCOTLAND", { 150, 15, 6, 4 } },   { "AUSTRIA", { 150, 15, 2, 1 } },
    { "SWITZERLAND", { 130, 12, 2, 1 } },  { "DENMARK", { 200, 20, 2, 1 } },    { "NORWAY", { 150, 20, 2, 1 } },
    { "SWEDEN", { 150, 25, 2, 1 } },       { "GREECE", { 200, 10, 2, 1 } },     { "POLAND", { 180, 25, 3, 1 } },
    { "CZECHIA", { 60, 5, 1, 1 } },        { "ROMANIA", { 80, 5, 1, 1 } },      { "UKRAINE", { 30, 3, 1, 1 } },
    { "CROATIA", { 40, 3, 1, 1 } },        { "SERBIA", { 30, 3, 1, 1 } },       { "ISRAEL", { 70, 8, 1, 1 } },
    { "CYPRUS", { 50, 4, 1, 1 } },         { "HUNGARY", { 90, 10, 1, 1 } },     { "AUSTRALIA", { 80, 5, 1, 1 } },
    { "CHINA", { 80, 8, 2, 1 } },          { "SOUTH KOREA", { 50, 8, 2, 1 } },  { "COLOMBIA", { 60, 10, 2, 1 } },
    { "CHILE", { 90, 15, 2, 1 } },         { "URUGUAY", { 40, 4, 1, 1 } },      { "QATAR", { 80, 4, 1, 1 } },
    { "SOUTH AFRICA", { 80, 15, 1, 1 } },  { "EGYPT", { 40, 4, 1, 1 } },        { "U. A. E.", { 80, 4, 1, 1 } },
};

int32_t LivingCareer_Econ(void) { return s_e.on && !_isNationalSelector && on(); }

int32_t LivingCareer_EconWagePct(void) { return LivingCareer_Econ() ? ECON_WAGES : 100; }

int32_t LivingCareer_EconGatePct(void) { return LivingCareer_Econ() ? ECON_GATE : 100; }

int32_t LivingCareer_SponsorCap(void) { return LivingCareer_Econ() && s_e.w0 ? ECON_ALL(s_e.w0) / 12 : INT32_MAX; }

/* 1996: television is a small part of what a club takes, the gates and the sponsors are the rest. Of a middling top
 * division club's year; in thousands of the game's money, as kTv. */
static const struct { const char *name; int16_t tv[4]; } kTv96[] = {
    { "ENGLAND", { 1100, 60, 25, 20 } }, { "ITALY", { 2000, 250, 10, 2 } }, { "SPAIN", { 1300, 100, 5, 2 } },
    { "GERMANY", { 900, 120, 5, 2 } },   { "FRANCE", { 900, 90, 5, 2 } },   { "HOLLAND", { 200, 10, 2, 1 } },
    { "PORTUGAL", { 200, 15, 2, 1 } },   { "SCOTLAND", { 100, 15, 6, 4 } }, { "BELGIUM", { 100, 10, 2, 1 } },
    { "TURKEY", { 150, 10, 2, 1 } },     { "GREECE", { 100, 5, 2, 1 } },    { "BRAZIL", { 250, 30, 5, 2 } },
    { "ARGENTINA", { 250, 20, 5, 2 } },  { "JAPAN", { 250, 10, 2, 1 } },    { "MEXICO", { 200, 10, 2, 1 } },
    { "AUSTRIA", { 50, 5, 1, 1 } },      { "SWITZERLAND", { 40, 4, 1, 1 } }, { "DENMARK", { 50, 5, 1, 1 } },
    { "NORWAY", { 40, 4, 1, 1 } },       { "SWEDEN", { 50, 5, 1, 1 } },
};

/* 1984: hardly any of it outside Italy; the gate is what a club lives on. */
static const struct { const char *name; int16_t tv[4]; } kTv84[] = {
    { "ENGLAND", { 120, 70, 25, 20 } },  { "ITALY", { 900, 250, 10, 2 } },     { "SPAIN", { 250, 40, 5, 2 } },
    { "WEST GERMANY", { 250, 50, 5, 2 } }, { "FRANCE", { 120, 20, 5, 2 } },   { "HOLLAND", { 60, 8, 2, 1 } },
    { "PORTUGAL", { 40, 5, 2, 1 } },     { "SCOTLAND", { 60, 20, 8, 5 } },     { "BELGIUM", { 50, 8, 2, 1 } },
    { "SOVIET UNION", { 40, 10, 2, 1 } }, { "YUGOSLAVIA", { 30, 5, 2, 1 } },  { "EAST GERMANY", { 30, 5, 2, 1 } },
};

static int32_t tv_money(int32_t country, int32_t level)        /* a middling club's season, in euros */
{
    const char *n = country_name(country);
    level = clamp(level, 0, 3);
    if (europe84()) {
        for (uint32_t i = 0; i < sizeof kTv84 / sizeof kTv84[0]; i++)
            if (!strcmp(kTv84[i].name, n))
                return kTv84[i].tv[level] * 1000;
        return level ? 1000 : 10000;
    }
    if (classic_world()) {
        for (uint32_t i = 0; i < sizeof kTv96 / sizeof kTv96[0]; i++)
            if (!strcmp(kTv96[i].name, n))
                return kTv96[i].tv[level] * 1000;
        return level ? 1000 : 5000;
    }
    for (uint32_t i = 0; i < sizeof kTv / sizeof kTv[0]; i++)
        if (!strcmp(kTv[i].name, n))
            return kTv[i].tv[level] * 1000;
    return level ? 1000 : 10000;
}

static int32_t wage_year(const PlayerFile *p)                  /* as the game counts them, in euros */
{
    return _avgTeamValueBases[clamp(_avgTeamValues[clamp((uint8_t)p->price, 0, 49)], 0, 80)] * 125;
}

static int32_t club_wages(const LcClub *c)
{
    int32_t sum = 0;
    for (int32_t i = 0; c && i < c->n; i++)
        if (here(&c->pl[i].p))
            sum += i < 16 ? wage_year(&c->pl[i].p) : wage_year(&c->pl[i].p) / 3 * 2;
    return sum;
}

/* How the club of table place `rank` of `n` lives, against the middling one: 85 .. 115 %. */
static int32_t place_pct(int32_t rank, int32_t n) { return n > 1 ? 30 * (n - 1 - clamp(rank, 0, n - 1)) / (n - 1) : 15; }

/* What the league pays at a season's start, and the trophies in the board's money: the game pays the same to
 * whoever wins them, here no more than a part of what the club takes in a year. */
int32_t LivingCareer_LeagueMoney(int32_t euros)
{
    return LivingCareer_Econ() && s_e.w0 ? clamp(euros, 0, ECON_ALL(s_e.w0) / 12) / 1000 * 1000 : euros;
}

int32_t LivingCareer_BoardMoney(int32_t base, int32_t all)
{
    return LivingCareer_Econ() && s_e.w0 ? base + clamp(all - base, 0, ECON_ALL(s_e.w0) / 8) / 1000 * 1000 : all;
}

static int32_t league_money(void)       /* (career_status.c's sums) */
{
    const int32_t b = (int8_t)_primaryCompetitionBuf.tourn.header.trophyBonusValue;
    return LivingCareer_LeagueMoney(b * (_currentDivisionIndex == 0 ? 2 * 0x84D0 : _currentDivisionIndex == 1 ? 0x7E61 : _currentDivisionIndex == 2 ? 16667 : 11112));
}

static int32_t board_money(void) { return (int32_t)GetTeamValueBase(GetAveragePlayerPrice(&_careerTeam)) * 1000; }

static int32_t year_wages(void)         /* the squad's, unraised */
{
    return (int32_t)((int64_t)_weeklyPlayerWages * _wageScalingDivisor * 100 / ECON_WAGES);
}

static void board_says(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void board_says(const char *fmt, ...)
{
    const size_t at = strlen(s_board);
    va_list a;
    va_start(a, fmt);
    if (at + 200 < sizeof s_board)
        vsnprintf(s_board + at, sizeof s_board - at, fmt, a);
    va_end(a);
    if (at + 200 < sizeof s_board) {
        feed(_newBalance < 0 ? FEED_BOARD_BAD : FEED_BOARD, "%s", s_board + at);
        fprintf(stderr, "[living] board: %s\n", s_board + at);
    }
}

/* The club he has left: its bank is its own again; ruined, new owners keep it going. */
static void econ_left(void)
{
    LcClub *c = club_of((uint16_t)s_e.team);
    char m[24];
    if (!c)
        return;
    const int32_t all = squad_worth(c), least = clamp(all * 12 / 100, 50, 20000);
    if (s_e.bank < 0) {
        c->money = least;
        board_says("NEWS FROM %s: NEW OWNERS HAVE PAID THE DEBTS AND PUT %s INTO THE CLUB TO KEEP IT GOING.|",
                   (const char *)c->name, money(m, sizeof m, least));
    } else
        c->money = clamp(s_e.bank / 1000, 0, all * 60 / 100 + 50);
    fprintf(stderr, "[living] left %s with %d in the bank: %dK now\n", (const char *)c->name, (int)s_e.bank, (int)c->money);
}

/* A season's money set up (InitializeCareerSeasonFinancials' end: the wages and the fixtures known). */
void LivingCareer_SeasonMoney(void)
{
    if (!on() || !s_e.on)
        return;
    if (s_e.team != 0xFFFF && (s_e.team != _selTeamNumber || _isNationalSelector)) {
        econ_left();
        const int32_t was = s_e.on;
        memset(&s_e, 0, sizeof s_e);
        s_e.on = was;
        s_e.team = 0xFFFF;
    }
    if (_isNationalSelector || !_wageScalingDivisor)
        return;
    const int32_t charges = _wageScalingDivisor, n = _primaryCompetitionBuf.tourn.header.numTeams, level = WorldFinance_Level();
    const int32_t avg = tv_money(World_FileCountry((uint8_t)(_selTeamNumber >> 8)), level);
    if (s_e.team != _selTeamNumber) {   /* taken over: level */
        s_e.team = _selTeamNumber;
        s_e.w0 = s_e.first = clamp(year_wages(), 20000, 20000000);
        s_e.fix = s_e.w0 * 2;
        const int32_t tv = avg / 100 * (85 + place_pct(_expectedLeagueRankIndex, n));
        s_e.gates = s_e.w0 / 10 * (level ? 20 : 16);
        if (World_Icons()) {            /* (its squads cost more than their gates bring, and a gate has a ceiling: more from the sponsors) */
            const int32_t homes = n > 12 ? n - 1 : n > 1 ? 2 * (n - 1) : 15, full = 0xFFFF * 16 / 100 * ECON_GATE;
            s_e.gates = s_e.w0 / 10 * (level ? 15 : 13);
            if (s_e.gates > full / 100 * 95 * homes)
                s_e.gates = full / 100 * 95 * homes;
        }
        s_e.inst = league_money() + board_money();      /* (paid in summer; his first season's by the week) */
        s_e.com = ECON_ALL(s_e.w0) - tv - s_e.gates - s_e.inst;
        const int32_t least = s_e.w0 / 4;
        if (s_e.com < least) {          /* (a league whose TV pays for it all: its clubs spend it) */
            s_e.fix += least - s_e.com;
            s_e.com = least;
        }
    } else if (level > s_e.level && avg < s_e.tv) {     /* down: some of the old money, two years */
        s_e.para = s_e.tv / 100 * 45;
        s_e.para2 = s_e.tv / 100 * 20;
        s_e.inst = 0;
    } else {
        if (level < s_e.level && avg > s_e.tv)      /* up: the new league costs, too */
            s_e.fix += (avg - s_e.tv) / 100 * 45;
        s_e.para = level > 0 ? s_e.para2 : 0;
        s_e.para2 = 0;
        s_e.inst = 0;
    }
    s_e.level = level;
    s_e.tv = avg;
    _totalTeamValue = s_e.w0;
    _weeklyRunningCosts = s_e.fix / charges;
    fprintf(stderr, "[living] money: size %d, wages %d (normal %d), sponsors %d, tv %d + %d, running %d, league %d, board %d, bank %d (paid %d + %d + %d)\n",
            (int)s_e.w0, (int)(year_wages() / 100 * ECON_WAGES), (int)(s_e.w0 / 100 * ECON_WAGES), (int)s_e.com, (int)s_e.tv, (int)s_e.para,
            (int)s_e.fix, (int)league_money(), (int)board_money(), (int)_newBalance, (int)_competitionBonuses, (int)_startingBalance, (int)_sensisoftPlcSponsorship);
}

/* The season over (before anybody is older): the place money, and the club's size after it. */
static void econ_summer(void)
{
    if (!s_e.on) {                      /* a career from before: from the new season */
        memset(&s_e, 0, sizeof s_e);
        s_e.on = 1;
        s_e.team = 0xFFFF;
        if (!_isNationalSelector)
            board_says("FROM THIS SEASON YOUR CLUB LIVES BY REAL MONEY: TV MONEY DEPENDS ON YOUR LEAGUE, AND WAGES COUNT."
                       "|SEE CLUB BUSINESS, THEN BUDGET.|");
        return;
    }
    if (_isNationalSelector || s_e.team != _selTeamNumber)
        return;
    const int32_t n = _primaryCompetitionBuf.tourn.header.numTeams, league = _primaryCompetitionBuf.tourn.header.competitionType == 0;
    int32_t rank = league && n > 1 ? FindTeamInDIY(_selTeamNumber, (DIYCompetition *)&_primaryCompetitionBuf) : _expectedLeagueRankIndex;
    rank = clamp(rank, 0, n > 1 ? n - 1 : 0);
    const int32_t merit = s_e.tv / 100 * place_pct(rank, n) / 1000 * 1000;
    char m[24];
    s_e.gate = _seasonGateReceiptsAccum;
    s_e.gates = (s_e.gates + s_e.gate) / 2;
    _newBalance += merit;
    g_ffp.inc += merit;
    if (merit >= 10000)
        news_add("LEAGUE PLACE %d: %s OF TV MONEY.|", (int)rank + 1, money(m, sizeof m, merit / 1000));
    /* the clubs of the division by their wages: the one that usually finishes here */
    int32_t w[40], k = 0, mine = 0;
    for (int32_t i = 0; i < _careerNumPlayers; i++)
        if (_currentMatchPlayers[i] < OWN && here(own_player(_currentMatchPlayers[i])))
            mine += i < 16 ? wage_year(own_player(_currentMatchPlayers[i])) : wage_year(own_player(_currentMatchPlayers[i])) / 3 * 2;
    const int32_t now = year_wages(), cal = mine ? clamp((int32_t)((int64_t)now * 100 / mine), 60, 160) : 100;
    for (int32_t i = 0; league && i < n && i < 40; i++) {
        const uint16_t id = BE_READ_U16(&((DIYCompetitionEx *)&_primaryCompetitionBuf)->matchData.league.leagueTeamIds[i]);
        const int32_t v = id == _selTeamNumber ? s_e.w0 : club_wages(club_of(id)) / 100 * cal;
        int32_t j = k++;
        for (; j > 0 && w[j - 1] < v; j--)
            w[j] = w[j - 1];
        w[j] = v;
    }
    int32_t by = 0;
    if (k > rank) {
        const int32_t goal = rank ? w[rank] : w[0] / 100 * 115;
        by = clamp((int32_t)((int64_t)(goal - s_e.w0) * 25 / s_e.w0), -8, 14);
    }
    by += clamp((int32_t)((int64_t)s_uefaIn * 25 / ECON_ALL(s_e.w0)), 0, 6);
    s_uefaIn = 0;
    s_e.grew = by;
    s_e.w0 = clamp(s_e.w0 / 100 * (100 + by), 20000, 20000000);
    s_e.com = s_e.com / 100 * (100 + by);
    s_e.fix = s_e.fix / 100 * (100 + by);
    if (s_e.fix > s_e.w0 * 2)
        s_e.fix -= (s_e.fix - s_e.w0 * 2) / 4;
    s_e.gates = s_e.gates / 100 * (100 + by);
    if (by >= 3 || by <= -3)
        news_add("%s: CROWDS AND SPONSORS %+d PER CENT.|", by > 0 ? "THE CLUB IS GROWING" : "THE CLUB IS SHRINKING", (int)by);
    s_e.bank = _newBalance;
    fprintf(stderr, "[living] money: place %d of %d, %d for it, gates %d, size %+d%% -> %d, bank %d\n", (int)rank + 1, (int)n, (int)merit,
            (int)s_e.gate, (int)by, (int)s_e.w0, (int)_newBalance);
}

int32_t LivingCareer_SigningBan(void) { return LivingCareer_Econ() && s_e.told >= E_BAN && _newBalance < 0; }

/* The season as it goes: the bank at its end without the summer's payments, a year's income, the wages' part of it. */
static int32_t forecast(int32_t bank, int32_t *income, int32_t *pct)
{
    const int32_t charges = _wageScalingDivisor ? _wageScalingDivisor : 1, n = _primaryCompetitionBuf.tourn.header.numTeams;
    const int32_t left = clamp(charges - _seasonWeeksDeducted, 0, charges), wages = _weeklyPlayerWages * charges;
    const int32_t week = s_e.tv / 100 * 85 + s_e.para, merit = s_e.tv / 100 * place_pct(_expectedLeagueRankIndex, n);
    *income = week + merit + s_e.com + s_e.gates + (s_e.inst ? s_e.inst : league_money() + board_money());
    *pct = *income > 0 ? (int32_t)((int64_t)wages * 100 / *income) : 0;
    return bank + (int32_t)((int64_t)(week + s_e.inst + s_e.com + s_e.gates - wages - s_e.fix) * left / charges) + merit;
}

/* Four times a season, out of debt: what the chairman thinks of the money. */
static void chairman(int32_t bank)
{
    int32_t in, pct;
    char m[24];
    if (_seasonWeeksDeducted != 12 && _seasonWeeksDeducted != 30 && _seasonWeeksDeducted != 48 && _seasonWeeksDeducted != 64)
        return;
    if (getenv("SWOS_LIVING_TEST_MOOD"))        /* (a test: so many per cent of the year's income less in the bank) */
        bank -= ECON_ALL(s_e.w0) / 100 * atoi(getenv("SWOS_LIVING_TEST_MOOD"));
    const int32_t end = forecast(bank, &in, &pct);
    const uint32_t say = mix(s_seed ^ (uint32_t)s_year * 7919u ^ (uint32_t)_seasonWeeksDeducted) % 3;
    if (end < 0 && end > -in / 20)
        feed(FEED_BOARD_BAD, "THE CHAIRMAN IS A LITTLE WORRIED: WE MAY END THE SEASON IN DEBT.");
    else if (end < 0)
        feed(FEED_BOARD_BAD, "THE CHAIRMAN IS WORRIED: AS THINGS ARE WE WILL BE %s IN DEBT BY THE SUMMER.", money(m, sizeof m, -end / 1000));
    else if (pct > 65)
        feed(FEED_BOARD_BAD, "THE CHAIRMAN IS A LITTLE WORRIED: THE WAGES TAKE %d PER CENT OF OUR INCOME.", (int)pct);
    else if (end < bank && end < in / 16)
        feed(FEED_BOARD_BAD, "THE CHAIRMAN IS A LITTLE WORRIED: THERE WILL BE NEXT TO NOTHING LEFT BY THE SUMMER.");
    else if (end > in / 2)
        feed(FEED_BOARD, say ? "THE CHAIRMAN IS DELIGHTED: THE CLUB HAS GOOD MONEY IN THE BANK." : "THE CHAIRMAN SAYS THERE IS MONEY FOR THE RIGHT PLAYER.");
    else
        feed(FEED_BOARD, say == 0 ? "THE CHAIRMAN IS HAPPY WITH THE FINANCES." : say == 1 ? "THE CHAIRMAN SAYS THE BOOKS ARE IN ORDER."
                                                                                  : "THE CHAIRMAN IS PLEASED WITH HOW THE CLUB IS RUN.");
}

/* A money week: what comes in by it. The wages and the running costs have gone. */
int32_t LivingCareer_MoneyWeek(void)
{
    if (!_wageScalingDivisor || s_e.team != _selTeamNumber)
        return 0;
    const int32_t in = (s_e.tv / 100 * 85 + s_e.para + s_e.inst + s_e.com) / _wageScalingDivisor, bank = _newBalance + in;
    s_e.bank = bank;
    if (_youreSacked)
        return in;
    if (getenv("SWOS_LIVING_TEST_DEBT") && s_year == 1 && _seasonWeeksDeducted == 10)      /* (a test: so many per cent of the year's income gone) */
        _newBalance -= ECON_ALL(s_e.w0) / 100 * atoi(getenv("SWOS_LIVING_TEST_DEBT"));
    if (bank >= 0) {
        s_e.red = s_e.red > 3 ? s_e.red - 3 : 0;
        chairman(bank);
        if (s_e.told >= E_BAN)
            board_says("WE ARE OUT OF DEBT. YOU MAY SIGN PLAYERS AGAIN. WELL DONE.|");
        int32_t st = 0;
        while (st < E_FINAL && s_e.red >= kStage[st + 1])
            st++;
        s_e.told = s_e.told >= E_BAN ? (st < E_LAST ? st : E_LAST) : s_e.told < st ? s_e.told : st;
        s_e.openN = 0;
        s_sellDue = 0;
        return in;
    }
    if (!s_e.red)
        s_e.mark = bank;
    const int32_t small = -bank < ECON_ALL(s_e.w0) / 33, open = !TransferWindow_On() || TransferWindow_Open();
    if (s_e.red < kStage[E_LAST] || !small)     /* (a few pounds short: two warnings, no more) */
        s_e.red = s_e.red < 250 ? s_e.red + 1 : 250;
    if (s_e.told >= E_BAN && open)
        s_e.openN++;
    if (s_e.red % 12 == 0) {            /* (much less than it was: more time) */
        if (bank > s_e.mark / 100 * 80 && s_e.red > kStage[E_FINAL])
            s_e.red -= 12;
        s_e.mark = bank;
    }
    int32_t st = 0;
    while (st < E_FINAL && s_e.red >= kStage[st + 1])
        st++;
    if (st > s_e.told) {
        char m[24];
        money(m, sizeof m, -bank / 1000);
        s_e.told = s_e.told + 1;        /* (one step at a time) */
        switch (s_e.told) {
        case E_WARN:  board_says("WE ARE IN DEBT BY %s. PLEASE PUT IT RIGHT: SELL A PLAYER OR CUT THE WAGES.|SEE CLUB BUSINESS, THEN BUDGET.|", m); break;
        case E_LAST:  board_says("WE STILL OWE %s. IF NOTHING CHANGES IN THE NEXT WEEKS WE WILL STOP ALL SIGNINGS.|", m); break;
        case E_BAN:   board_says("WE OWE %s. NO MORE SIGNINGS OR LOANS IN UNTIL THE DEBT IS GONE.|THE NEXT STEP: THE BOARD ITSELF WILL ACCEPT OFFERS FOR YOUR PLAYERS.|", m); break;
        case E_SELL:  board_says("WE OWE %s. ANY FAIR OFFER FOR A PLAYER WILL BE ACCEPTED UNTIL THE BALANCE IS SORTED.|YOU STILL HAVE A LITTLE TIME TO CHOOSE WHO GOES.|", m);
                      s_e.wait = 5; break;
        case E_FINAL: board_says("WE OWE %s. THIS IS THE LAST WARNING: CLEAR THE DEBT OR LOSE YOUR JOB.|", m); break;
        }
    }
    if (s_e.told >= E_SELL && open && --s_e.wait <= 0) {
        s_e.wait = 3;
        s_sellDue = 1;
    }
    return in;
}

/* After a match: 1 when the board has had enough. */
int32_t LivingCareer_SackedForMoney(void)
{
    if (s_e.told < E_FINAL || _newBalance >= 0 || s_e.red < kStage[E_SACK] || s_e.openN < 14 || _youreSacked)
        return 0;
    fprintf(stderr, "[living] sacked: %d in the bank, %d weeks in debt, %d of them with the window open\n", (int)_newBalance, (int)s_e.red, (int)s_e.openN);
    return 1;
}

/* The board takes an offer: the smallest that clears the debt, else the biggest. */
static void board_sells(void)
{
    extern void RemovePlayerFromTeam(uint16_t playerOrd);
    static const LcOwn nobody;
    const uint32_t kept = s_rng;
    const int32_t debt = -_newBalance / 1000;
    int32_t slot = -1, fee = 0, keepers = 0;
    uint16_t to = 0xFFFF;
    if (debt <= 0 || _careerNumPlayers <= 17 || !lists_make())
        return;
    s_rng = mix(s_seed ^ 0x5345u ^ (uint32_t)s_year * 15485863u ^ (uint32_t)s_e.red * 32452843u);
    for (int32_t i = 0; i < _careerNumPlayers; i++)
        keepers += _currentMatchPlayers[i] < OWN && position(own_player(_currentMatchPlayers[i])) == 0;
    for (int32_t i = 0; i < _careerNumPlayers; i++) {
        const int32_t s = _currentMatchPlayers[i];
        const PlayerFile *p = s < OWN ? own_player(s) : NULL;
        if (!p || !here(p) || (p->positionAndFace & PF_LOAN) || (uint8_t)p->form == PLAYER_FORM_TRIALIST || (position(p) == 0 && keepers < 3) || signed_now(p) || too_new(s))
            continue;
        const LcPlayer l = { *p, own_at(s)->age, own_at(s)->pot, 0, { 0 }, 0 };
        int32_t f = 0;
        const uint16_t id = bidder(&l, 1, &f);
        if (id != 0xFFFF && (slot < 0 || (f >= debt ? fee < debt || f < fee : f > fee)))
            slot = s, fee = f, to = id;
    }
    s_rng = kept;
    if (slot < 0)
        return;
    LcPlayer l = { *own_player(slot), own_at(slot)->age, own_at(slot)->pot, 1, { 0 }, s_year };
    memcpy(l.was, own_at(slot)->was, WAS);
    RemovePlayerFromTeam((uint16_t)slot);
    s_own[slot] = nobody;
    LcClub *was = edit_begin(), *c = club_of(to);
    if (was) {
        club_gets(c, &l);
        if (c)
            c->money -= fee < c->money ? fee : c->money;
        edit_end(was);
    }
    money_in(fee);
    char m[24];
    move_log(&l.p, l.age, (const char *)_careerTeam.team.teamName, c ? (const char *)c->name : "", World_FileCountry((uint8_t)(_selTeamNumber >> 8)),
             c ? country_of(c) : 0, fee);
    board_says("THE BOARD HAS ACCEPTED AN OFFER OF %s FROM %s FOR %s.|", money(m, sizeof m, fee), c ? (const char *)c->name : "A CLUB",
               (const char *)l.p.playerName);
}

/* The main screen: the board's turn. 1: it spoke. */
static int32_t econ_step(void)
{
    if (s_sellDue && LivingCareer_Econ() && !_youreSacked)
        board_sells();
    s_sellDue = 0;
    if (!s_board[0])
        return 0;
    char t[700];
    memcpy(t, s_board, sizeof t);
    s_board[0] = 0;
    if (Mods_IsRig() && !getenv("SWOS_LIVING_BOARD"))
        return 0;
    say_ok("THE BOARD", t);
    return 1;
}

static const char *loan_bar(int32_t slot);
static LcLoan *loan_squad(int32_t slot, const LcLoanOffer *o, int32_t summer);
static LcLoan *loan_lad(int32_t i, const LcLoanOffer *o, int32_t up);
static void borrow_list(void);
static int32_t borrow_take(LcClub *c, int32_t i, int32_t summer);
static LcRow s_can[14];
static int32_t s_cans;
/* (a test, SWOS_LIVING_TEST_LOAN: two reserves and a lad out on loan whenever a window is open) */
static void test_loan(void)
{
    static int32_t on_ = -1;
    LcLoanOffer o[3];
    if (on_ < 0)
        on_ = getenv("SWOS_LIVING_TEST_LOAN") ? atoi(getenv("SWOS_LIVING_TEST_LOAN")) : 0;
    static int32_t in = -1;             /* (SWOS_LIVING_TEST_BORROW: so many borrowed) */
    if (in < 0)
        in = getenv("SWOS_LIVING_TEST_BORROW") ? atoi(getenv("SWOS_LIVING_TEST_BORROW")) : 0;
    if (_isNationalSelector || (TransferWindow_On() && !TransferWindow_Open()))
        return;
    if (s_borrows < in && _careerNumPlayers < SQUAD_FULL) {
        borrow_list();
        for (int32_t i = 0; i < s_cans && s_borrows < in; i++) {
            LcClub *c = club_of(s_can[i].team);
            if (!borrow_take(c, place_of(c, &s_can[i].p), s_matches >= 14 || (i & 1)))
                break;
            for (int32_t k = 10; k > 0; k--)    /* (and in the team) */
                if (position(own_player(_currentMatchPlayers[k])) == position(&s_can[i].p) && _careerNumPlayers > 16) {
                    const uint8_t him = _currentMatchPlayers[16];
                    _currentMatchPlayers[16] = _currentMatchPlayers[k];
                    _currentMatchPlayers[k] = him;
                    break;
                }
        }
    }
    if (!on_)
        return;
    for (int32_t i = _careerNumPlayers - 1; i > 11 && s_loans < on_; i--) {
        const int32_t slot = _currentMatchPlayers[i];
        if (loan_bar(slot) || own_at(slot)->age > 23)
            continue;
        LcPlayer l = { *own_player(slot), own_at(slot)->age, own_at(slot)->pot, 1, { 0 }, 0 };
        if (loan_offers(&l, o))
            loan_squad(slot, o, s_matches >= 14 || (i & 1));
    }
    if (s_loans == on_ && youth_ready() && s_youthN && s_youth[0].age >= 17) {
        LcPlayer l = { s_youth[0].p, s_youth[0].age, s_youth[0].pot, 1, { 0 }, 0 };
        if (loan_offers(&l, o))
            loan_lad(0, o, s_youth[0].age >= 18);
    }
}

static void news_scan(void);
static void news_button(void);
static void nations_open(void);
/* (the national coach's news: his group is over) */
static int32_t nations_step(void)
{
    char title[40], text[400];
    Nations_Step();
    if (!Nations_Memo(title, text, (int32_t)sizeof text) || Mods_IsRig())
        return 0;
    say_ok(title, text);
    return 1;
}

static int32_t jobs_test(void);
int32_t LivingCareer_MenuFrame(void)
{
    extern void ContestMenuInit(void);
    const Menu *menu = (const Menu *)_currentMenu;
    int32_t r = s_ask;
    s_ask = -1;
    if (!on())
        return 0;
    if ((uintptr_t)menu->onInit == (uintptr_t)ContestMenuInit) {
        if (jobs_test())
            return 1;
        test_loan();
        if (econ_step() || nations_step())
            return 1;
        if (loans_step())               /* (before the market: the clubs as they were when he was asked for) */
            return 1;
        for (; s_weeksDue > 0; s_weeksDue--)
            market_week();
        world_step();
        static int32_t moveTest;
        if (!moveTest && s_weekN >= 8 && getenv("SWOS_LIVING_TEST_MOVED")) {    /* (a test: the rule of one move a season) */
            int32_t moved = 0, told = 0, others = 0;
            moveTest = 1;
            for (int32_t i = 0; i < s_clubs; i++) {
                const uint16_t id = id_of(&s_club[i]);
                for (int32_t k = 0; id != 0xFFFF && id != _selTeamNumber && k < s_club[i].n; k++) {
                    const int32_t no = LivingCareer_MovedAlready(id, (uint16_t)k);
                    moved += s_club[i].pl[k].since == s_year;
                    told += no && s_club[i].pl[k].since == s_year;
                    others += no && s_club[i].pl[k].since != s_year;
                }
            }
            const int32_t was = LivingCareer_MovedAlready(_selTeamNumber, _currentMatchPlayers[0]);
            s_signed[s_signeds++] = name_hash(own_player(_currentMatchPlayers[0]));
            fprintf(stderr, "[living] test: %d moved, %d refused, %d wrongly; own %d then %d\n", (int)moved, (int)told, (int)others,
                    (int)was, (int)LivingCareer_MovedAlready(_selTeamNumber, _currentMatchPlayers[0]));
        }
        {
            static int32_t shown = -1;
            news_scan();
            if (shown != s_feedNew) {
                shown = s_feedNew;
                news_button();
                DrawMenu();
            }
        }
    }
    test_sell(menu);
    if (r < 0 && _menuControlsDirection == 6)           /* LEFT, where the shirt number does not take it */
        r = menu->selectedEntry && menu->selectedEntry->leftEntry < 0 ? row_of(menu->selectedEntry) : -1;
    if (r < 0 || r >= ROWS || row_of(&_menuEntries[ROW_FIRST + r]) != r)
        return 0;
    s_cards = s_shown = 0;
    if (s_row[r].own) {                                 /* the whole squad, the ones off the screen too */
        for (int32_t i = 0; i < _careerNumPlayers && i < OWN; i++) {
            const int32_t slot = _currentMatchPlayers[i];
            if (slot >= OWN || !here(own_player(slot)))
                continue;
            if (slot == s_row[r].slot)
                s_shown = s_cards;
            s_card[s_cards++] = (LcRow){ *own_player(slot), _selTeamNumber, (uint8_t)slot, 1 };
        }
    } else {
        for (int32_t i = 0; i < ROWS; i++)
            if (row_of(&_menuEntries[ROW_FIRST + i]) == i) {
                if (i == r)
                    s_shown = s_cards;
                s_card[s_cards++] = s_row[i];
            }
    }
    _fire = _shortFire = _pl1Fire = _left = 0;
    _menuControlsDirection = _menuControlsDirection2 = -1;
    if (s_cards) {
        const uint16_t lent = _menuPalette[GREEN];
        _menuPalette[GREEN] = 0x3F3;
        WriteCopperPalette(_menuPalette);
        ModApi_ShowMenu(SLUG "/cardMenu");
        _menuPalette[GREEN] = lent;
        WriteCopperPalette(_menuPalette);
    }
    _fire = _shortFire = _pl1Fire = _left = 0;
    _menuControlsDirection = _menuControlsDirection2 = -1;
    return 1;
}

extern uint8_t _nationalTeamNationality;
static int32_t nat_slot(uint16_t team, const PlayerFile *p);
static int32_t short_at(const PlayerFile *p);
static int32_t value_of(const PlayerFile *p);
static int32_t nat_pick(uint16_t team, const PlayerFile *p);
static void card_init_menu(void)
{
    static char name[32];
    const int32_t own = s_card[s_shown].own, theirs = own && LivingCareer_Borrowed(own_player(s_card[s_shown].slot));
    const PlayerFile *him = &s_card[s_shown].p;
    const int32_t nat = _isNationalSelector && here(him) && (uint8_t)him->nationality == _nationalTeamNationality &&
                        (s_card[s_shown].team == 0xFFFF || !is_national(s_card[s_shown].team >> 8));
    const int32_t button = own || nat || (!_isNationalSelector && !is_national(s_card[s_shown].team >> 8));
    ModApi_MenuVisible(4, button);
    ModApi_MenuText(4, nat ? nat_slot(s_card[s_shown].team, him) >= 0 ? "DROP HIM" : "CALL UP" : theirs ? "SEND HIM BACK" : own ? "LOAN OUT" : "BORROW HIM");
    const int32_t club = button && !own && !nat;        /* (another club's: BID, BORROW, SHORTLIST side by side) */
    const int32_t mid = _menuEntries[3].x + _menuEntries[3].dwWidth / 2;
    _menuEntries[4].dwWidth = club ? 96 : 120;
    _menuEntries[4].x = (uint16_t)(club ? mid - 48 : mid - 60);
    _menuEntries[5].x = (uint16_t)(mid - 48 - 100);
    _menuEntries[6].x = (uint16_t)(mid - 48 + 100);
    ModApi_MenuVisible(5, club);
    ModApi_MenuVisible(6, club);
    ModApi_MenuText(6, short_at(him) >= 0 ? "OFF SHORTLIST" : "SHORTLIST");
    ModApi_MenuColour(6, short_at(him) >= 0 ? 5 : 13);
    ModApi_MenuNav4(4, club ? 5 : -1, club ? 6 : -1, -1, s_cards < 2 ? 3 : 2);
    const int32_t cur = ModApi_MenuCurrentEntry();
    if ((!button && cur == 4) || (!club && (cur == 5 || cur == 6)))
        ModApi_MenuSelect(s_cards < 2 ? 3 : 2);
    s_cardSlot = s_card[s_shown].slot;
    snprintf(name, sizeof name, "%.22s", (const char *)s_card[s_shown].p.playerName);
    ModApi_MenuText(0, name);
    if (s_cards < 2) {
        ModApi_MenuVisible(1, 0);
        ModApi_MenuVisible(2, 0);
        ModApi_MenuNav(3, button ? 4 : -1, -1);
        ModApi_MenuSelect(3);
    }
}
static void card_turn(int32_t by)
{
    s_shown = (s_shown + by + s_cards) % s_cards;
    card_init_menu();
    DrawMenu();
}
static void card_prev(void) { card_turn(-1); }
static void card_next(void) { card_turn(1); }

static int32_t s_cx, s_top;              /* the card's middle and top, as its header stands */

static void centred(int32_t y, int32_t colour, const char *t)
{
    ModApi_DrawText(s_cx - ModApi_TextWidth(t, 1) / 2, y, colour, t, 1);
}

/* What the coach makes of him: never the number. */
static const char *coach(int32_t age, int32_t price, int32_t pot)
{
    const int32_t room = pot - price;
    if (age > 30) return "HIS BEST YEARS ARE BEHIND HIM";
    if (age > 27) return "IN HIS PRIME";
    if (pot >= 38 && room >= 5) return "HE COULD BE A STAR - PLAY HIM";
    if (room >= 11) return "LOTS MORE TO COME IF HE PLAYS";
    if (room >= 5) return "HE SHOULD IMPROVE WITH GAMES";
    if (room >= 2) return "A LITTLE MORE TO COME";
    return "ABOUT AS GOOD AS HE WILL GET";
}

/* A youngster with something to become who hardly plays (after a few matches). He loses some of it in the summer. */
static int32_t stale(const LcOwn *o, const PlayerFile *p)
{
    return o->age && o->age <= 22 && o->fit >= 8 && (int32_t)o->pot - (uint8_t)p->price >= 4 &&
           played(o->starts, o->subs, o->fit, 0) < 35;
}

static const char *nation_name(int32_t c);
static uint32_t s_place;                /* (TV Menus) his position's colour */

/* A number, white, or green / red with the change beside it, and a bar of `most`. */
static void card_line(int32_t y, const char *label, int32_t now, int32_t was, int32_t most, int32_t best)
{
    char t[16];
    const int32_t by = was >= 0 ? now - was : 0, colour = by > 0 ? GREEN : by < 0 ? RED : WHITE;
    if (MenuLook_On()) {
        const int32_t x = s_cx + 14, w = 102;
        if (most > 7) {                 /* the overall: one bar of gold, what he has gained or lost at its end */
            const int32_t a = w * (by > 0 ? was : now) / most, b = w * (by > 0 ? now : by < 0 ? was : now) / most;
            MenuLook_Fill(x, y, a, 7, 0x866A28, LOOK_GOLD, 0);
            MenuLook_Fill(x + a, y, b - a, 7, by > 0 ? LOOK_UP : LOOK_DOWN, by > 0 ? LOOK_UP : LOOK_DOWN, 0);
            MenuLook_Fill(x + b, y, w - b, 7, LOOK_DARK, LOOK_DARK, 0);
        } else
            for (int32_t i = 0; i < most; i++) {
                const uint32_t c = i < now ? (by > 0 && i >= was ? LOOK_UP : s_place) : by < 0 && i < was ? LOOK_DOWN : LOOK_DARK;
                MenuLook_Fill(x + i * w / most, y, w / most, 7, c, c, 1);
            }
    }
    ModApi_DrawText(s_cx - 118, y, best ? YELLOW : WHITE, label, 1);
    snprintf(t, sizeof t, "%d", (int)now);
    ModApi_DrawText(s_cx - 18 - ModApi_TextWidth(t, 1), y, colour, t, 1);
    if (by) {
        snprintf(t, sizeof t, "%s%d", by > 0 ? "+" : "-", abs((int)by));
        ModApi_DrawText(s_cx - 10, y, colour, t, 1);
    }
    if (MenuLook_On())
        return;
    const int32_t wide = 98 / most;
    for (int32_t i = 0; i < most; i++) {
        const int32_t c = i < now ? (by > 0 && i >= was ? GREEN : WHITE) : by < 0 && i < was ? RED : 9;
        FillRectangle((uint16_t)(s_cx + 16 + i * wide), (uint16_t)y, (uint16_t)(wide > 2 ? wide - 2 : wide), 6, (uint16_t)c);
    }
}

/* Him under the header: `o` a player of the manager's (NULL: not), `l` another's; `line` his second
 * line; `coachSays` NULL: nothing. */
static void player_draw(const PlayerFile *pl, const LcOwn *o, const LcPlayer *l, const char *line, const char *coachSays)
{
    static const char *const kSkill[7] = { "PASSING", "SHOOTING", "HEADING", "TACKLING", "CONTROL", "SPEED", "FINISHING" };
    static const char *const kPos[8] = { "GOALKEEPER", "RIGHT BACK", "LEFT BACK", "DEFENDER", "RIGHT WING", "LEFT WING",
                                         "MIDFIELDER", "ATTACKER" };
    const uint8_t *was = o ? o->was : l ? l->was : NULL;
    const int32_t known = was && (was[0] & WAS_KNOWN), pos = position(pl), price = (uint8_t)pl->price;
    const int32_t age = o ? o->age : l ? l->age : 0;
    char t[96], nat[4] = "";
    int32_t hx = 0, hw = 0;
    ModApi_MenuEntryRect(0, &hx, &s_top, &hw, NULL);
    s_cx = hx + hw / 2;
    ModApi_NationalityCode((uint8_t)pl->nationality, nat);
    int32_t n = 0;
    if (age)
        n = snprintf(t, sizeof t, "AGE %d - ", (int)age);
    n += snprintf(t + n, sizeof t - (size_t)n, "%s - %s", kPos[pos & 7], nat);
    if (pl->shirtNumber)
        snprintf(t + n, sizeof t - (size_t)n, " - SHIRT %d", (int)(uint8_t)pl->shirtNumber);
    int32_t y = s_top + 47;
    s_place = MenuLook_Place(pl);
    if (MenuLook_On()) {                /* his position on its colour, the rest beside it */
        const char *from = nation_name((uint8_t)pl->nationality);
        if (!from[0])                   /* (no national team of his here: the three letters) */
            from = nat;
        const int32_t pw = ModApi_TextWidth(kPos[pos & 7], 1) + 14;
        n = age ? snprintf(t, sizeof t, "AGE %d   ", (int)age) : 0;
        n += snprintf(t + n, sizeof t - (size_t)n, "%s", from);
        if (pl->shirtNumber)
            snprintf(t + n, sizeof t - (size_t)n, "   SHIRT %d", (int)(uint8_t)pl->shirtNumber);
        const int32_t x = s_cx - (pw + 6 + ModApi_TextWidth(t, 1)) / 2;
        MenuLook_Fill(x, s_top + 18, pw, 12, s_place, s_place, 1);
        ModApi_DrawText(x + 7, s_top + 21, WHITE, kPos[pos & 7], 1);
        ModApi_DrawText(x + pw + 6, s_top + 21, WHITE, t, 1);
        if (line)
            centred(s_top + 33, YELLOW, line);
        MenuLook_Fill(s_cx - 122, y - 4, 244, 1, LOOK_GOLD, LOOK_GOLD, 0);
        for (int32_t k = 0; k < 7 && pos; k++)
            MenuLook_Strip(s_cx - 122, y - 3 + k * 11, 244, 11, k, 0);
        MenuLook_Strip(s_cx - 122, pos ? y - 3 + 77 : y - 3, 244, pos ? 58 : 135, 1, 0);
    } else {
    centred(s_top + 21, WHITE, t);
    if (line)
        centred(s_top + 31, WHITE, line);
    FillRectangle((uint16_t)(s_cx - 122), (uint16_t)(y - 3), 238, 136, 0);    /* (dark behind the numbers) */
    }
    if (pos != 0) {
        uint8_t s[7], w[7];
        PlayerFile before = *pl;
        if (known) {
            before.passing = (int8_t)was[1];
            before.velocityHeading = (int8_t)was[2];
            before.tacklingControl = (int8_t)was[3];
            before.speedFinishing = (int8_t)was[4];
        }
        skills_get(pl, s);
        skills_get(&before, w);
        for (int32_t k = 0; k < 7; k++, y += 11)
            card_line(y, kSkill[k], s[k] & 7, w[k] & 7, 7, s[k] & 8);
        y += 4;
    } else {
        y += 22;
    }
    card_line(y, pos ? "OVERALL" : "GOALKEEPING", price, known ? was[0] & 127 : -1, 49, 0);
    y += 17;
    if (o && o->hist[0]) {
        n = snprintf(t, sizeof t, "OVERALL BY SEASON:");
        for (int32_t i = HIST - 1; i >= 0; i--)
            if (o->hist[i])
                n += snprintf(t + n, sizeof t - (size_t)n, " %d,", (int)o->hist[i]);
        snprintf(t + n, sizeof t - (size_t)n, " %d", price);
        centred(y, WHITE, t);
        y += 12;
    }
    if (coachSays) {
        snprintf(t, sizeof t, "COACH: %s", coachSays);
        centred(y, YELLOW, t);
        y += 12;
    }
    if (y < s_top + 168)
        centred(y, WHITE, known ? "GREEN UP, RED DOWN SINCE LAST SEASON" : "CHANGES WILL SHOW AFTER THE SUMMER");
}

static const LcPlayer *local_like(const PlayerFile *p);
static void card_draw(void)
{
    const LcRow *c = &s_card[s_shown];
    const LcOwn *o = c->own ? own_at(c->slot) : NULL;
    char value[40] = "", t[96];
    if (!o) {
        const LcClub *his = club_of(c->team);
        const LcPlayer *l = _isNationalSelector && c->team == 0xFFFF ? local_like(&c->p) : seek(c->team, &c->p);
        char line[64], m[24];
        if (his && !_isNationalSelector)
            snprintf(line, sizeof line, "%s - VALUE %s", (const char *)his->name, money(m, sizeof m, value_of(&c->p)));
        else
            snprintf(line, sizeof line, "%s", his ? (const char *)his->name : "");
        player_draw(&c->p, NULL, l, line[0] ? line : NULL, NULL);
        return;
    }
    FormatPlayerValueOrStatusText((uint8_t *)own_player(c->slot) - PF_OFF, (uint8_t *)value);
    snprintf(t, sizeof t, "%s%s - THIS SEASON %d STARTS, %d AS SUB", strpbrk(value, "0123456789") ? "VALUE " : "", value,
             (int)o->starts, (int)o->subs);
    player_draw(&c->p, o, NULL, t, !o->age ? NULL : stale(o, &c->p) ? "HE NEEDS GAMES OR HE WILL FALL BEHIND"
                                           : coach(body_age(o->age, position(&c->p)), (uint8_t)c->p.price, o->pot));
}

/* ---- the youth team's screens ----------------------------------------------------------------------- */

#define SQ_YOUTH 65                     /* squadMenu's YOUTH TEAM button */
#define SQ_ALL   66                     /* ... and FULL SQUAD */

static int32_t s_lad;                   /* whose card is up */

/* "£250K", "£1.2M": the game's currency, from a value it wrote itself. */
static const char *money(char *out, size_t cap, int32_t thousands)
{
    struct { uint8_t head[PF_OFF]; PlayerFile p; } one;
    char t[40] = "";
    memset(&one, 0, sizeof one);
    one.p.price = 10;
    FormatPlayerValueOrStatusText((uint8_t *)&one, (uint8_t *)t);
    t[strcspn(t, "0123456789")] = 0;
    const int64_t was = (int64_t)thousands * 1000, now = Money_Period(was);
    if (now != was) {                   /* (Period Prices: the world's own time's money) */
        char n[16];
        Money_Short(now, n, sizeof n);
        snprintf(out, cap, "%s%s", t, n);
    } else if (thousands >= 1000)
        snprintf(out, cap, "%s%d.%dM", t, (int)(thousands / 1000), (int)(thousands % 1000 / 100));
    else
        snprintf(out, cap, "%s%dK", t, (int)thousands);
    return out;
}

/* A lad worth watching: better than the first team, or good for the whole game (GOOD_ANYWHERE) however strong the club is. */
enum { GOOD_ANYWHERE = 33 };
static int32_t promising(int32_t guess, int32_t level) { return guess >= level + 2 || guess >= GOOD_ANYWHERE; }
static const char *youth_word(int32_t guess, int32_t level)
{
    if (guess >= 40 || guess >= level + 10) return "STAR";
    if (promising(guess, level)) return "PROSPECT";
    if (guess >= level - 4)  return "USEFUL";
    return "UNLIKELY";
}
static const char *youth_coach(const LcYouth *y, int32_t level)
{
    const int32_t guess = youth_guess(&y->p, y->age, y->pot);
    if ((uint8_t)y->p.price >= level) return "GOOD ENOUGH FOR THE FIRST TEAM NOW";
    if (guess >= 40 || guess >= level + 10) return "HE COULD BE A STAR";
    if (guess >= level + 2)  return "A REAL PROSPECT FOR THE FIRST TEAM";
    if (promising(guess, level)) return "A REAL PROSPECT";
    if (guess >= level - 4)  return "HE MAY BE USEFUL ONE DAY";
    return "I DOUBT HE WILL MAKE IT HERE";
}

static void say_ok(const char *title, const char *text)
{
    static const char *const ok[] = { "OK" };
    ModApi_ShowDialog(title, text, ok, 1, 0);
}

static void lad_init(void)
{
    static char name[32];
    if (s_lad >= s_youthN) {
        SetExitMenuFlag();
        return;
    }
    snprintf(name, sizeof name, "%.22s", (const char *)s_youth[s_lad].p.playerName);
    ModApi_MenuText(0, name);
}
static void lad_turn(int32_t by)
{
    s_lad = (s_lad + by + s_youthN) % s_youthN;
    lad_init();
    DrawMenu();
}
static void lad_prev(void) { lad_turn(-1); }
static void lad_next(void) { lad_turn(1); }

/* The squad is full: one of the three weakest reserves makes way. 1 when one did. */
static int32_t make_room(const char *who)
{
    extern void RemovePlayerFromTeam(uint16_t playerOrd);
    int32_t slot[3], n = 0;
    static char name[3][28];
    const char *b[4];
    char t[400];
    for (int32_t i = 16; i < _careerNumPlayers; i++) {
        const int32_t s = _currentMatchPlayers[i];
        if (s >= OWN || !here(own_player(s)) || (own_player(s)->positionAndFace & PF_LOAN))
            continue;
        int32_t k = n < 3 ? n++ : 3;
        for (; k > 0 && (uint8_t)own_player(slot[k - 1])->price > (uint8_t)own_player(s)->price; k--)
            if (k < 3)
                slot[k] = slot[k - 1];
        if (k < 3)
            slot[k] = s;
    }
    if (!n) {
        say_ok("SQUAD FULL", "YOUR SQUAD HAS 30 PLAYERS. SELL ONE FIRST.");
        return 0;
    }
    size_t at = (size_t)snprintf(t, sizeof t, "30 PLAYERS ARE THE MOST. WHO LEAVES TO MAKE ROOM FOR %s?|", who);
    for (int32_t i = 0; i < n; i++) {
        snprintf(name[i], sizeof name[i], "%.22s", (const char *)own_player(slot[i])->playerName);
        at += (size_t)snprintf(t + at, sizeof t - at, "%s: AGE %d, OVERALL %d|", name[i], (int)own_at(slot[i])->age,
                               (int)(uint8_t)own_player(slot[i])->price);
        b[i] = name[i];
    }
    b[n] = "NOBODY";
    const int32_t k = ModApi_ShowDialog("SQUAD FULL", t, b, n + 1, n);
    if (k < 0 || k >= n)
        return 0;
    fprintf(stderr, "[living] %s released for a youth team player\n", name[k]);
    RemovePlayerFromTeam((uint16_t)slot[k]);
    return 1;
}

static void lad_up(void)
{
    char t[260], name[24];
    snprintf(name, sizeof name, "%.22s", (const char *)s_youth[s_lad].p.playerName);
    if (_careerNumPlayers >= SQUAD_FULL && !make_room(name))
        return;
    if (!youth_up(s_lad))
        return;
    snprintf(t, sizeof t, "%s JOINS THE FIRST TEAM SQUAD.|HE IS YOUR FIRST RESERVE: THE LAST ROW OF THE SQUAD SCREEN.|SWAP HIM INTO THE TEAM: GAMES WILL HELP HIM IMPROVE FASTER.", name);
    feed(FEED_GOOD, "%s IS PROMOTED FROM THE YOUTH TEAM.", name);
    say_ok("PROMOTED", t);
    SetExitMenuFlag();
}

static void lad_out(void)
{
    static const char *const ask[] = { "RELEASE HIM", "KEEP HIM" };
    char t[120];
    snprintf(t, sizeof t, "LET %s GO FOR NOTHING?", (const char *)s_youth[s_lad].p.playerName);
    if (ModApi_ShowDialog("RELEASE", t, ask, 2, 1) != 0)
        return;
    youth_drop(s_lad);
    SetExitMenuFlag();
}

static void lad_draw(void)
{
    if (s_lad >= s_youthN)
        return;
    const LcYouth *y = &s_youth[s_lad];
    LcOwn o;
    char t[48], m[24], line[80];
    memset(&o, 0, sizeof o);
    o.age = y->age;
    o.pot = y->pot;
    memcpy(o.was, y->was, WAS);
    memcpy(o.hist, y->hist, sizeof y->hist);
    snprintf(line, sizeof line, "WORTH ABOUT %s%s", money(m, sizeof m, youth_worth(&y->p, y->age, y->pot)),
             y->age >= 18 ? " - LAST YOUTH SEASON" : "");
    snprintf(t, sizeof t, "%s", youth_coach(y, own_level()));
    player_draw(&y->p, &o, NULL, line, t);
}

/* TV Menus: a list's name in his position's colour; `marked` (the orange, the green) outlined. */
static void look(int32_t entry, const PlayerFile *p, int32_t dim, int32_t marked)
{
    MenuLook_Player(&_menuEntries[entry], p, (dim ? LOOK_BENCH : 0) | (marked ? LOOK_PICKED : 0));
}

/* the list */
enum { Y_ROW = 1, Y_EXIT = 1 + YOUTH, Y_STEP = 11 };

static void youth_init(void)
{
    static char t[YOUTH][32];
    for (int32_t i = 0; i < YOUTH; i++) {
        ModApi_MenuVisible(Y_ROW + i, i < s_youthN);
        if (i >= s_youthN)
            continue;
        snprintf(t[i], sizeof t[i], "%.22s", (const char *)s_youth[i].p.playerName);
        ModApi_MenuText(Y_ROW + i, t[i]);
        ModApi_MenuColour(Y_ROW + i, s_youth[i].age >= 18 ? 11 : 13);
        look(Y_ROW + i, &s_youth[i].p, 0, 0);
        ModApi_MenuNav(Y_ROW + i, i ? Y_ROW + i - 1 : -1, i + 1 < s_youthN ? Y_ROW + i + 1 : Y_EXIT);
    }
    if (ModApi_MenuCurrentEntry() >= Y_ROW + s_youthN && ModApi_MenuCurrentEntry() < Y_EXIT)
        ModApi_MenuSelect(s_youthN ? Y_ROW + s_youthN - 1 : Y_EXIT);       /* (he was the last) */
    ModApi_MenuNav(Y_EXIT, s_youthN ? Y_ROW + s_youthN - 1 : -1, -1);
}

static void youth_draw(void)
{
    extern void FormTopSkillsString(uint8_t *dst, PlayerFile *playerFile);
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    static const int16_t kX[] = { 126, 146, 170, 190, 214, 250 };
    static const char *const kHead[] = { "POS", "", "AGE", "NOW", "WORTH", "COACH" };
    const int32_t level = own_level();
    int32_t x = 0, y = 0;
    ModApi_MenuEntryRect(Y_ROW, &x, &y, NULL, NULL);
    y += 2;
    for (int32_t k = 0; k < 6; k++)
        ModApi_DrawText(x + kX[k], y - 12, WHITE, kHead[k], 1);
    for (int32_t i = 0; i < s_youthN; i++) {
        const LcYouth *l = &s_youth[i];
        struct { uint8_t head[PF_OFF]; PlayerFile p; } one;
        char t[32] = "";
        memset(&one, 0, sizeof one);
        one.p = l->p;
        const int32_t ry = y + i * Y_STEP, now = (uint8_t)l->p.price, guess = youth_guess(&l->p, l->age, l->pot);
        const int32_t before = l->was[0] & WAS_KNOWN ? l->was[0] & 127 : now;
        ModApi_DrawText(x + kX[0], ry, WHITE, kPos[position(&l->p)], 1);
        if (position(&l->p)) {
            FormTopSkillsString((uint8_t *)t, (PlayerFile *)&one);
            ModApi_DrawText(x + kX[1], ry, YELLOW, t, 1);
        }
        snprintf(t, sizeof t, "%d", (int)l->age);
        if (l->age >= 18 && MenuLook_On())
            MenuLook_Fill(x + kX[2] - 3, ry - 2, 17, 10, 0xC02634, 0xC02634, 0);     /* (red: gold is for the stars) */
        ModApi_DrawText(x + kX[2], ry, WHITE, t, 1);
        snprintf(t, sizeof t, "%d", now);
        ModApi_DrawText(x + kX[3], ry, now > before ? GREEN : now < before ? RED : WHITE, t, 1);
        ModApi_DrawText(x + kX[4], ry, WHITE, money(t, sizeof t, youth_worth(&l->p, l->age, l->pot)), 1);
        ModApi_DrawText(x + kX[5], ry, promising(guess, level) ? YELLOW : WHITE, youth_word(guess, level), 1);
    }
    char t[96];
    snprintf(t, sizeof t, "FIRST TEAM AVERAGE %d - %s: LAST YOUTH SEASON", (int)level, MenuLook_On() ? "RED AGE" : "DARK BLUE");
    ModApi_DrawText(x + 152 - ModApi_TextWidth(t, 1) / 2, y + YOUTH * Y_STEP + 1, WHITE, t, 1);
}

static void youth_pick(void)
{
    const int32_t i = ModApi_MenuCurrentEntry() - Y_ROW;
    if (i < 0 || i >= s_youthN)
        return;
    s_lad = i;
    ModApi_ShowMenu(SLUG "/ladMenu");
}

/* ---- the full squad: everybody on one page ------------------------------------------------------------
 * The squad screen shows one reserve at a time. Here are all 30; one picked shows his card, and a
 * reserve looked at last is the one in the squad screen's reserve row afterwards. */
enum { A_ROW = 1, A_ROWS = 30, A_EXIT = 31, A_STEP = 11, A_NAME_W = 99 };

static int32_t own_list(int32_t slotShown)              /* the squad in its order into s_card */
{
    s_cards = s_shown = 0;
    for (int32_t i = 0; i < _careerNumPlayers && i < A_ROWS; i++) {
        const int32_t slot = _currentMatchPlayers[i];
        if (slot >= OWN || !here(own_player(slot)))
            continue;
        if (slot == slotShown)
            s_shown = s_cards;
        s_card[s_cards++] = (LcRow){ *own_player(slot), _selTeamNumber, (uint8_t)slot, 1 };
    }
    return s_cards;
}

static void all_init(void)
{
    static char t[A_ROWS][36];
    own_list(-1);
    for (int32_t i = 0; i < A_ROWS; i++) {
        ModApi_MenuVisible(A_ROW + i, i < s_cards);
        if (i >= s_cards)
            continue;
        const LcRow *c = &s_card[i];
        _menuEntries[A_ROW + i].dwWidth = A_NAME_W;
        name_fit(t[i], sizeof t[i], &c->p, A_NAME_W - 4);
        ModApi_MenuText(A_ROW + i, t[i]);
        ModApi_MenuColour(A_ROW + i, LivingCareer_Borrowed(&c->p) ? 5 : s_upName[0] && same_name(s_upName, c->p.playerName) ? 14 : i < 11 ? 13 : i < 16 ? 11 : 7);
        look(A_ROW + i, &c->p, i >= 11, LivingCareer_Borrowed(&c->p) || (s_upName[0] && same_name(s_upName, c->p.playerName)));
        const int32_t col = i / 15, up = i % 15 ? i - 1 : -1, down = i % 15 < 14 && i + 1 < s_cards ? i + 1 : -1;
        const int32_t side = col ? i - 15 : i + 15 < s_cards ? i + 15 : s_cards > 15 ? s_cards - 1 : -1;
        ModApi_MenuNav4(A_ROW + i, col ? A_ROW + side : -1, !col && side >= 0 ? A_ROW + side : -1,
                        up < 0 ? -1 : A_ROW + up, down < 0 ? A_EXIT : A_ROW + down);
    }
    if (ModApi_MenuCurrentEntry() >= A_ROW + s_cards && ModApi_MenuCurrentEntry() < A_EXIT)
        ModApi_MenuSelect(A_ROW + s_cards - 1);
    ModApi_MenuNav(A_EXIT, s_cards ? A_ROW + (s_cards < 15 ? s_cards - 1 : 14) : -1, -1);
}

static void all_draw(void)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    int32_t y = 0;
    for (int32_t i = 0; i < s_cards; i++) {
        int32_t x = 0, w = 0;
        char t[16];
        ModApi_MenuEntryRect(A_ROW + i, &x, &y, &w, NULL);
        const PlayerFile *p = &s_card[i].p;
        const LcOwn *o = own_at(s_card[i].slot);
        const int32_t now = (uint8_t)p->price, before = o->was[0] & WAS_KNOWN ? o->was[0] & 127 : now;
        snprintf(t, sizeof t, "%d", (int)o->age);
        ModApi_DrawText(x + w + 9 - ModApi_TextWidth(t, 1) / 2, y + 2, WHITE, t, 1);
        ModApi_DrawText(x + w + 21, y + 2, WHITE, kPos[position(p)], 1);
        snprintf(t, sizeof t, "%d", (int)now);
        ModApi_DrawText(x + w + 48 - ModApi_TextWidth(t, 1), y + 2, now > before ? GREEN : now < before ? RED : WHITE, t, 1);
    }
    const char *t = s_borrows && s_upName[0] ? "BLUE: TEAM, BENCH - GREY: RESERVES - GREEN: PROMOTED - ORANGE: LOAN"
                    : s_borrows  ? "BLUE: TEAM AND BENCH - GREY: RESERVES - ORANGE: ON LOAN"
                    : s_upName[0] ? "BLUE: TEAM AND BENCH - GREY: RESERVES - GREEN: PROMOTED"
                                  : "BLUE: TEAM AND BENCH - GREY: RESERVES";
    if (MenuLook_On())
        t = s_borrows && s_upName[0] ? "DARKER: BENCH AND RESERVES - OUTLINED: PROMOTED OR ON LOAN"
            : s_borrows  ? "DARKER: BENCH AND RESERVES - OUTLINED: ON LOAN"
            : s_upName[0] ? "DARKER: BENCH AND RESERVES - OUTLINED: PROMOTED" : "DARKER: BENCH AND RESERVES";
    int32_t left = 0;
    ModApi_MenuEntryRect(A_ROW, &left, &y, NULL, NULL);
    ModApi_DrawText(left + 152 - ModApi_TextWidth(t, 1) / 2, y + 15 * A_STEP + 2, WHITE, t, 1);
}

static void all_pick(void)
{
    const int32_t i = ModApi_MenuCurrentEntry() - A_ROW;
    if (i < 0 || i >= s_cards)
        return;
    s_shown = i;
    s_cardSlot = s_card[i].slot;
    ModApi_ShowMenu(SLUG "/cardMenu");
    /* (the reserves turned till he is the first of them) */
    const int32_t slot = s_cardSlot, n = _careerNumPlayers;
    int32_t at = 16;
    while (at < n && _currentMatchPlayers[at] != slot)
        at++;
    if (at >= n)
        return;
    uint8_t was[OWN];
    memcpy(was, _currentMatchPlayers, sizeof was);
    for (int32_t k = 16; k < n; k++)
        _currentMatchPlayers[k] = was[16 + (k - 16 + at - 16) % (n - 16)];
    all_init();
    ModApi_MenuSelect(A_ROW + 16);
    DrawMenu();
}

static uint16_t green_lent(void)
{
    const uint16_t lent = _menuPalette[GREEN];
    _menuPalette[GREEN] = 0x3F3;
    WriteCopperPalette(_menuPalette);
    return lent;
}
static void green_back(uint16_t lent)
{
    _menuPalette[GREEN] = lent;
    WriteCopperPalette(_menuPalette);
}

__attribute__((used, externally_visible))
void LivingCareerYouthButton(void)
{
    if (!youth_ready())
        return;
    if (getenv("SWOS_LIVING_NEWS"))     /* (a test: the summer's news again) */
        news_show();
    const uint16_t lent = green_lent();
    ModApi_ShowMenu(SLUG "/youthMenu");
    green_back(lent);
}

__attribute__((used, externally_visible))
void LivingCareerSquadButton(void)
{
    if (!on() || _isNationalSelector)
        return;
    const uint16_t lent = green_lent();
    ModApi_ShowMenu(SLUG "/squadList");
    green_back(lent);
}

/* The squad's columns (menu x): NAME | AGE | POS and skills | NAT | APPS | GOALS | value | OVR. The name's bar is cut short for
 * his age; a club's other columns move with it, to make room for the matches played and the overall (squad_drawn). A national
 * team's squad has its own columns: only the name's and the age's change there. (SQ_*: by row_drawn) */
int32_t LivingCareer_SquadEnd(int32_t end) { return s_sqWide && on() ? _menuEntries[46].x + SQ_END : end; }      /* (where a row's strip ends) */
void LivingCareer_SquadMenuInit(void)
{
    extern uintptr_t _squadTeamFilePtr;
    extern uint16_t  _isSquadViewMode;
    if (((const Menu *)_currentMenu)->numEntries <= SQ_ALL)
        return;
    const TeamFile *club = (const TeamFile *)_squadTeamFilePtr;
    const uint16_t left = _menuEntries[46].x;           /* (a row's first cell) */
    s_sqWide = 0;
    if (on() && club) {
        _menuEntries[48].dwWidth = SQ_NAME_W;
        _menuEntries[53].x = left + 26 + SQ_NAME_W - 9;        /* (the hurt man's cross, at his bar's end) */
        s_sqWide = !(club->countryNumber >= 0x50 && club->countryNumber <= 0x55) && !(_isNationalSelector && _squadTeamFilePtr == (uintptr_t)&_careerTeam);
    }
    if (s_sqWide) {
        _menuEntries[49].x = left + 147;
        _menuEntries[50].x = left + 170;
        _menuEntries[51].x = left + 161;
        _menuEntries[52].x = left + 168;
        _menuEntries[54].x = left + SQ_NAT - 15;
        _menuEntries[14].x = left + SQ_NAT - 30;
        _menuEntries[55].x = left + SQ_GOALS - 15;
        _menuEntries[13].x = left + SQ_GOALS - 30;
        _menuEntries[13].fg = (uintptr_t)"GLS";
        _menuEntries[57].x = left + SQ_VALUE;
    }
    if (on() && _isNationalSelector && !_isSquadViewMode && _squadTeamFilePtr == (uintptr_t)&_careerTeam && _careerNumPlayers > 16)
        _menuEntries[24].isInvisible = _menuEntries[25].isInvisible = 1;    /* (OWN GOALS: as below) */
    const int32_t shown = on() && !_isNationalSelector && !_isSquadViewMode &&
                          _squadTeamFilePtr == (uintptr_t)&_careerTeam && club_of(_selTeamNumber) != NULL;
    _menuEntries[SQ_YOUTH].isInvisible = _menuEntries[SQ_ALL].isInvisible = !shown;
    if (!shown)
        return;
    _menuEntries[SQ_YOUTH].fg = (uintptr_t)"YOUTH TEAM";
    _menuEntries[SQ_ALL].fg = (uintptr_t)"FULL SQUAD";
    _menuEntries[9].leftEntry = SQ_YOUTH;               /* (from EXIT) */
    if (!_menuEntries[64].isInvisible)                  /* (the B TEAM button above it) */
        _menuEntries[64].downEntry = SQ_YOUTH;
    if (_careerNumPlayers > 16)                         /* (OWN GOALS is written where the seventeenth man is) */
        _menuEntries[24].isInvisible = _menuEntries[25].isInvisible = 1;
}

static const char *country_name(int32_t c);
/* ---- the loans' screens ---------------------------------------------------------------------------------- */

static int32_t loan_shut(void)          /* 1, and said: no loans now */
{
    if (TransferWindow_On() && !TransferWindow_Open()) {
        say_ok("LOANS", "THE TRANSFER WINDOW IS CLOSED.");
        return 1;
    }
    return 0;
}

/* Asks for a club, and for how long. 1: he goes (*pick, *summer). */
static int32_t loan_ask(const LcPlayer *l, int32_t youth, LcLoanOffer *pick, int32_t *summer)
{
    LcLoanOffer o[3];
    static char club[3][32];
    const char *b[4];
    char t[420];
    if (loan_shut())
        return 0;
    if (s_loans >= LOANS) {
        say_ok("LOANS", "YOU HAVE 8 PLAYERS ON LOAN. THAT IS THE MOST.");
        return 0;
    }
    const int32_t n = loan_offers(l, o);
    if (!n) {
        snprintf(t, sizeof t, "NO CLUB WOULD TAKE %s ON LOAN NOW.", (const char *)l->p.playerName);
        say_ok("LOANS", t);
        return 0;
    }
    size_t at = (size_t)snprintf(t, sizeof t, "CLUBS THAT WANT %s ON LOAN:|", (const char *)l->p.playerName);
    for (int32_t i = 0; i < n; i++) {
        const LcClub *c = club_at(o[i].file, o[i].ordinal);
        snprintf(club[i], sizeof club[i], "%.19s", c ? (const char *)c->name : "A CLUB");
        at += (size_t)snprintf(t + at, sizeof t - at, "%s, %.14s: %s|", club[i], c ? country_name(country_of(c)) : "",
                               o[i].first ? "HE WILL START" : "FROM THE BENCH");
        b[i] = club[i];
    }
    b[n] = "KEEP HIM";
    const int32_t k = ModApi_ShowDialog("LOAN OUT", t, b, n + 1, n);
    if (k < 0 || k >= n)
        return 0;
    *pick = o[k];
    *summer = 1;
    if (!youth && TransferWindow_On() && s_matches < 14) {
        static const char *const how[] = { "ALL SEASON", "TILL JANUARY", "KEEP HIM" };
        snprintf(t, sizeof t, "HOW LONG IS %s TO STAY AT %s?", (const char *)l->p.playerName, club[k]);
        const int32_t h = ModApi_ShowDialog("LOAN OUT", t, how, 3, 2);
        if (h < 0 || h > 1)
            return 0;
        *summer = h == 0;
    }
    return 1;
}

static void loan_said(const LcLoan *x)
{
    char t[200];
    snprintf(t, sizeof t, "%s JOINS %s ON LOAN%s.|FOLLOW HIM ON THE LOANS SCREEN.", (const char *)x->l.p.playerName, loan_club(x),
             x->summer ? " FOR THE SEASON" : " TILL JANUARY");
    say_ok("LOAN OUT", t);
}

/* Why the manager's player in this slot cannot go; NULL he can. */
static const char *loan_bar(int32_t slot)
{
    const PlayerFile *p = own_player(slot);
    int32_t keepers = 0;
    for (int32_t i = 0; i < _careerNumPlayers; i++)
        keepers += _currentMatchPlayers[i] < OWN && position(own_player(_currentMatchPlayers[i])) == 0;
    if ((p->positionAndFace & PF_LOAN) || (uint8_t)p->form == PLAYER_FORM_TRIALIST)
        return "HE IS NOT YOURS TO LOAN OUT.";
    if (_careerNumPlayers <= 17)
        return "YOUR SQUAD IS TOO SMALL TO LET HIM GO.";
    if (position(p) == 0 && keepers < 3)
        return "YOU NEED TWO GOALKEEPERS HERE.";
    return NULL;
}

static LcLoan *loan_squad(int32_t slot, const LcLoanOffer *o, int32_t summer)
{
    extern void RemovePlayerFromTeam(uint16_t playerOrd);
    const LcOwn *was = own_at(slot);
    LcPlayer l = { *own_player(slot), was->age, was->pot, 1, { 0 }, 0 };
    memcpy(l.was, was->was, WAS);
    LcLoan *x = loan_new(&l, was->hist, HIST, o, 0, summer);
    x->starts = was->starts;            /* (his games here count on) */
    x->subs = was->subs;
    x->fit = was->fit;
    x->up = was->up;
    RemovePlayerFromTeam((uint16_t)slot);
    static const LcOwn nobody;
    s_own[slot] = nobody;
    return x;
}

/* (`up`: promoted first: he comes back to the first team) */
static LcLoan *loan_lad(int32_t i, const LcLoanOffer *o, int32_t up)
{
    const LcYouth y = s_youth[i];
    LcPlayer l = { y.p, y.age, y.pot, 1, { 0 }, 0 };
    memcpy(l.was, y.was, WAS);
    LcLoan *x = loan_new(&l, y.hist, (int32_t)sizeof y.hist, o, !up, 1);
    x->up = up ? first_season() : 0;
    youth_drop(i);
    return x;
}

static int32_t borrow_ask(uint16_t team, const PlayerFile *p);
static int32_t borrow_back(int32_t i);
static void card_loan(void)
{
    if (s_shown >= s_cards)
        return;
    if (_isNationalSelector) {
        if (nat_pick(s_card[s_shown].team, &s_card[s_shown].p))
            SetExitMenuFlag();
        return;
    }
    if (!s_card[s_shown].own) {
        if (borrow_ask(s_card[s_shown].team, &s_card[s_shown].p))
            SetExitMenuFlag();
        return;
    }
    const int32_t slot = s_card[s_shown].slot;
    if (LivingCareer_Borrowed(own_player(slot))) {
        for (int32_t i = 0; i < s_borrows; i++)
            if (borrow_slot(&s_borrow[i]) == slot) {
                if (borrow_back(i))
                    SetExitMenuFlag();
                return;
            }
        return;
    }
    LcLoanOffer o;
    int32_t summer;
    const char *bar = loan_bar(slot);
    if (bar) {
        say_ok("LOANS", bar);
        return;
    }
    const LcOwn *own = own_at(slot);
    LcPlayer l = { *own_player(slot), own->age, own->pot, 1, { 0 }, 0 };
    if (!loan_ask(&l, 0, &o, &summer))
        return;
    loan_said(loan_squad(slot, &o, summer));
    SetExitMenuFlag();
}

static void lad_loan(void)
{
    LcLoanOffer o;
    int32_t summer;
    if (s_lad >= s_youthN)
        return;
    LcPlayer l = { s_youth[s_lad].p, s_youth[s_lad].age, s_youth[s_lad].pot, 1, { 0 }, 0 };
    const int32_t last = l.age >= 18;
    if (last) {
        static const char *const k[] = { "PROMOTE AND LOAN", "KEEP HIM" };
        char t[260];
        snprintf(t, sizeof t, "THE LAST YOUTH SEASON OF %s.|PROMOTE HIM AND LOAN HIM OUT: AFTER THE LOAN|HE IS IN YOUR FIRST TEAM SQUAD.", (const char *)l.p.playerName);
        if (ModApi_ShowDialog("LAST YOUTH SEASON", t, k, 2, 0) != 0)
            return;
    }
    if (!loan_ask(&l, 1, &o, &summer))
        return;
    if (s_lad >= s_youthN || !same_man(&l.p, &s_youth[s_lad].p))
        return;
    loan_said(loan_lad(s_lad, &o, last));
    SetExitMenuFlag();
}

enum { N_ROW = 1, N_EXIT = 1 + LOANS, N_VIEW, N_BORROW };
static int32_t s_loansIn;               /* shown: the players borrowed, not those out */

static void loans_init(void)
{
    static char t[LOANS][32];
    const LcLoan *l = s_loansIn ? s_borrow : s_loan;
    const int32_t n = s_loansIn ? s_borrows : s_loans;
    for (int32_t i = 0; i < LOANS; i++) {
        ModApi_MenuVisible(N_ROW + i, i < n);
        if (i >= n)
            continue;
        snprintf(t[i], sizeof t[i], "%.22s", (const char *)l[i].l.p.playerName);
        ModApi_MenuText(N_ROW + i, t[i]);
        ModApi_MenuColour(N_ROW + i, l[i].state == LOAN_HOME ? 10 : l[i].youth ? 11 : 13);
        look(N_ROW + i, &l[i].l.p, l[i].state == LOAN_HOME, 0);
        ModApi_MenuNav(N_ROW + i, i ? N_ROW + i - 1 : -1, i + 1 < n ? N_ROW + i + 1 : N_BORROW);
    }
    ModApi_MenuText(N_VIEW, s_loansIn ? "SHOWING: PLAYERS IN" : "SHOWING: PLAYERS OUT");
    const int32_t cur = ModApi_MenuCurrentEntry(), last = n ? N_ROW + n - 1 : -1;
    if (cur >= N_ROW + n && cur < N_EXIT)
        ModApi_MenuSelect(n ? last : N_BORROW);
    ModApi_MenuNav(N_EXIT, last, -1);
    ModApi_MenuNav(N_VIEW, last, -1);
    ModApi_MenuNav(N_BORROW, last, -1);
}

static void loans_draw(void)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    int32_t x = 0, y = 0;
    ModApi_MenuEntryRect(N_ROW, &x, &y, NULL, NULL);
    const LcLoan *all = s_loansIn ? s_borrow : s_loan;
    const int32_t n = s_loansIn ? s_borrows : s_loans;
    if (!n && s_loansIn) {
        static const char *const k[] = { "NOBODY IS HERE ON LOAN.", "PRESS BORROW A PLAYER TO SEE WHO BIGGER CLUBS WOULD LEND,",
                                         "OR CLICK A PLAYER IN ANY BIGGER CLUB'S SQUAD." };
        for (int32_t i = 0; i < 3; i++)
            ModApi_DrawText(x + 152 - ModApi_TextWidth(k[i], 1) / 2, y + 40 + i * 12, WHITE, k[i], 1);
        return;
    }
    if (!n) {
        static const char *const k[] = { "NONE OF YOUR PLAYERS IS OUT ON LOAN.", "CLICK ONE OF YOUR PLAYERS, IN FULL SQUAD OR YOUTH TEAM,",
                                         "AND CHOOSE LOAN OUT TO GET HIM GAMES AT A SMALLER CLUB." };
        for (int32_t i = 0; i < 3; i++)
            ModApi_DrawText(x + 152 - ModApi_TextWidth(k[i], 1) / 2, y + 40 + i * 12, WHITE, k[i], 1);
        return;
    }
    for (int32_t i = 0; i < n; i++) {
        const LcLoan *l = &all[i];
        const int32_t slot = s_loansIn ? borrow_slot(l) : -1;
        const LcOwn *o = slot >= 0 ? own_at(slot) : NULL;
        const int32_t ry = y + i * 21;
        char t[120];
        snprintf(t, sizeof t, "AGE %d", (int)l->l.age);
        ModApi_DrawText(x + 132, ry + 2, WHITE, t, 1);
        ModApi_DrawText(x + 176, ry + 2, WHITE, kPos[position(&l->l.p)], 1);
        snprintf(t, sizeof t, "OVERALL %d", (int)(uint8_t)l->l.p.price);
        ModApi_DrawText(x + 200, ry + 2, WHITE, t, 1);
        if (l->state == LOAN_HOME)
            snprintf(t, sizeof t, "BACK, BUT NO ROOM IN YOUR SQUAD: CLICK HIM");
        else if (l->state == LOAN_BACK)
            snprintf(t, sizeof t, "%s %s", s_loansIn ? "ON HIS WAY BACK TO" : "ON HIS WAY BACK FROM", loan_club(l));
        else
            snprintf(t, sizeof t, "%s%s TILL %s - %d STARTS, %d AS SUB", s_loansIn ? "FROM " : "", loan_club(l),
                     l->summer ? "THE SUMMER" : "JANUARY", (int)(o ? o->starts : l->starts), (int)(o ? o->subs : l->subs));
        ModApi_DrawText(x + 8, ry + 11, l->state == LOAN_HOME ? YELLOW : GREEN, t, 1);
    }
}

static int32_t borrow_back(int32_t i);
static void loans_ask(void)
{
    const int32_t i = ModApi_MenuCurrentEntry() - N_ROW;
    if (s_loansIn) {
        borrow_back(i);
        return;
    }
    if (i < 0 || i >= s_loans)
        return;
    LcLoan *x = &s_loan[i];
    const char *who = (const char *)x->l.p.playerName;
    char t[200], name[24];
    snprintf(name, sizeof name, "%.22s", who);
    if (x->state == LOAN_HOME) {
        static const char *const k[] = { "MAKE ROOM FOR HIM", "RELEASE HIM", "LEAVE IT" };
        snprintf(t, sizeof t, "%s IS BACK, BUT YOUR SQUAD HAS 30 PLAYERS.", name);
        const int32_t a = ModApi_ShowDialog("LOANS", t, k, 3, 2);
        if (a == 1)
            loan_drop(i);
        else if (a == 0 && (_careerNumPlayers < SQUAD_FULL || make_room(name)) &&
                 loan_joins(x))
            loan_drop(i);
        return;
    }
    if (x->state == LOAN_BACK || loan_shut())
        return;
    static const char *const k[] = { "CALL HIM BACK", "LEAVE HIM THERE" };
    snprintf(t, sizeof t, "CALL %s BACK FROM %s?", name, loan_club(x));
    if (ModApi_ShowDialog("LOANS", t, k, 2, 1) != 0)
        return;
    x->state = x->state == LOAN_GOES ? LOAN_HOME : LOAN_BACK;      /* (the main screen does it) */
    snprintf(t, sizeof t, "%s WILL BE BACK WHEN YOU LEAVE THIS SCREEN.", name);
    say_ok("LOANS", t);
}

/* ---- borrowing: the list, the deal ---- */

static int32_t borrow_open(void)        /* 1: no borrowing now, and said */
{
    if (LivingCareer_SigningBan()) {
        say_ok("LOANS", "THE CLUB IS IN DEBT: THE BOARD ALLOWS NO SIGNINGS OR LOANS IN.");
        return 1;
    }
    if (loan_shut())
        return 1;
    if (s_borrows >= BORROWS) {
        say_ok("LOANS", "YOU HAVE 4 PLAYERS FROM OTHER CLUBS. THAT IS THE MOST.");
        return 1;
    }
    return 0;
}

static int32_t borrow_take(LcClub *c, int32_t i, int32_t summer)
{
    static const uint8_t none[HIST];
    const LcPlayer l = c->pl[i];
    if (!squad_join(&l, none, 0, 0, 0))
        return 0;
    short_off(&l.p);
    LcLoan *x = &s_borrow[s_borrows++];
    memset(x, 0, sizeof *x);
    x->l = l;
    x->owner = _selTeamNumber;
    x->file = c->file;
    x->ordinal = c->ordinal;
    x->summer = (uint8_t)summer;
    for (int32_t k = 0; k < _careerNumPlayers; k++) {
        const int32_t s = _currentMatchPlayers[k];
        if (s < OWN && same_man(own_player(s), &l.p))
            own_player(s)->positionAndFace |= PF_LOAN;
    }
    move_log(&l.p, l.age, (const char *)c->name, (const char *)_careerTeam.team.teamName, country_of(c),
             World_FileCountry((uint8_t)(_selTeamNumber >> 8)), -1);
    feed(FEED_MOVE, "%.22s HAS JOINED ON LOAN FROM %s.", (const char *)l.p.playerName, (const char *)c->name);
    fprintf(stderr, "[living] borrowed: %.22s (%d, price %d) from %s%s\n", (const char *)l.p.playerName, (int)l.age,
            (int)(uint8_t)l.p.price, (const char *)c->name, summer ? "" : " till January");
    return 1;
}

/* Asks for a club's player. 1: he is in the squad. */
static int32_t borrow_ask(uint16_t team, const PlayerFile *p)
{
    LcClub *c = club_of(team);
    const int32_t i = place_of(c, p);
    char t[260], name[24];
    snprintf(name, sizeof name, "%.22s", (const char *)p->playerName);
    if (borrow_open() || !lists_make())
        return 0;
    const char *bar = borrow_bar(c, i, own_level());
    for (int32_t k = 0; k < _careerNumPlayers && !bar; k++)
        if (_currentMatchPlayers[k] < OWN && same_man(own_player(_currentMatchPlayers[k]), p))
            bar = "YOU HAVE HIM ALREADY.";
    if (bar) {
        snprintf(t, sizeof t, "YOU CANNOT BORROW %s.|%s", name, bar);
        say_ok("LOANS", t);
        return 0;
    }
    int32_t h;
    snprintf(t, sizeof t, "%s WILL LEND YOU %s.|THERE IS NO FEE, BUT YOU PAY HIS WAGES.", (const char *)c->name, name);
    if (TransferWindow_On() && s_matches < 14) {
        static const char *const k[] = { "ALL SEASON", "TILL JANUARY", "NO THANKS" };
        h = ModApi_ShowDialog("BORROW", t, k, 3, 2);
        if (h < 0 || h > 1)
            return 0;
    } else {
        static const char *const k[] = { "TILL THE SUMMER", "NO THANKS" };
        h = ModApi_ShowDialog("BORROW", t, k, 2, 1);
        if (h != 0)
            return 0;
    }
    if (_careerNumPlayers >= SQUAD_FULL && !make_room(name))
        return 0;
    if (!borrow_take(c, i, h == 0))
        return 0;
    snprintf(t, sizeof t, "%s JOINS YOU ON LOAN.|HE IS YOUR FIRST RESERVE: SWAP HIM INTO THE TEAM.", name);
    say_ok("BORROW", t);
    return 1;
}

static int32_t borrow_back(int32_t i)   /* asks; 1: he goes back */
{
    static const char *const k[] = { "SEND HIM BACK", "KEEP HIM" };
    char t[200];
    if (i < 0 || i >= s_borrows || s_borrow[i].state == LOAN_BACK || loan_shut())
        return 0;
    snprintf(t, sizeof t, "SEND %.22s BACK TO %s?", (const char *)s_borrow[i].l.p.playerName, loan_club(&s_borrow[i]));
    if (ModApi_ShowDialog("LOANS", t, k, 2, 1) != 0)
        return 0;
    if (s_borrow[i].state == LOAN_GOES) {       /* (they still have him) */
        borrow_leaves(&s_borrow[i]);
        borrow_drop(i);
        return 1;
    }
    borrow_leaves(&s_borrow[i]);
    s_borrow[i].state = LOAN_BACK;
    return 1;
}

enum { W_ROW = 1, W_ROWS = 14, W_SHOW = 15, W_EXIT = 16, W_STEP = 11 };
static int32_t s_canShow, s_canMade;

/* Whom they would lend: a choice of them, another every week, from the manager's country mostly. */
static void borrow_list(void)
{
    const uint32_t kept = s_rng;
    const int32_t us = own_level(), home = World_FileCountry((uint8_t)(_selTeamNumber >> 8)), region = region_of(home);
    const LcClub *mine = club_of(_selTeamNumber);
    int32_t seen[2] = { 0 }, n[2] = { 0 };
    static LcRow r[2][W_ROWS];
    s_cans = 0;
    if (!lists_make())
        return;
    s_rng = mix(s_seed ^ 0x424fu ^ (uint32_t)s_year * 15485863u ^ (uint32_t)s_weekN * 32452843u ^ (uint32_t)s_canShow * 7919u);
    for (int32_t q = 0; q < s_clubs; q++) {
        LcClub *c = &s_club[q];
        if (c == mine || is_national(c->file) || c->locked || c->level < us + 2)
            continue;
        const int32_t country = country_of(c), far = country != home;
        if (far && region_of(country) != region)
            continue;
        uint16_t id = 0xFFFF;
        for (int32_t i = 0; i < c->n; i++) {
            const int32_t pos = position(&c->pl[i].p), now = (uint8_t)c->pl[i].p.price;
            const int32_t kind = pos == 0 ? 1 : pos <= 3 ? 2 : pos <= 6 ? 3 : 4;
            if ((s_canShow && kind != s_canShow) || now < us - 1 || borrow_bar(c, i, us) || own_now(&c->pl[i].p))
                continue;
            if (id == 0xFFFF && (id = id_of(c)) == 0xFFFF)
                break;
            const int32_t at = n[far] < W_ROWS ? n[far]++ : (int32_t)rnd((uint32_t)seen[far] + 1);
            seen[far]++;
            if (at < W_ROWS)
                r[far][at] = (LcRow){ c->pl[i].p, id, (uint8_t)i, 0 };
        }
    }
    s_rng = kept;
    const int32_t away = clamp(W_ROWS - n[0], 4, W_ROWS);
    for (int32_t f = 0; f < 2; f++)
        for (int32_t i = 0; i < n[f] && i < (f ? away : n[1] < 4 ? W_ROWS - n[1] : W_ROWS - 4) && s_cans < W_ROWS; i++) {
            int32_t k = s_cans++;
            for (; k > 0 && (uint8_t)s_can[k - 1].p.price < (uint8_t)r[f][i].p.price; k--)
                s_can[k] = s_can[k - 1];
            s_can[k] = r[f][i];
        }
}

static void borrow_init(void)
{
    static const char *const show[] = { "SHOWING: EVERYONE", "SHOWING: GOALKEEPERS", "SHOWING: DEFENDERS", "SHOWING: MIDFIELD", "SHOWING: ATTACKERS" };
    static char t[W_ROWS][28];
    if (!s_canMade)
        borrow_list();
    s_canMade = 1;
    for (int32_t i = 0; i < W_ROWS; i++) {
        ModApi_MenuVisible(W_ROW + i, i < s_cans);
        if (i >= s_cans)
            continue;
        name_fit(t[i], sizeof t[i], &s_can[i].p, 119);
        ModApi_MenuText(W_ROW + i, t[i]);
        look(W_ROW + i, &s_can[i].p, 0, 0);
        ModApi_MenuNav(W_ROW + i, i ? W_ROW + i - 1 : -1, i + 1 < s_cans ? W_ROW + i + 1 : W_SHOW);
    }
    ModApi_MenuText(W_SHOW, show[s_canShow]);
    ModApi_MenuNav(W_SHOW, s_cans ? W_ROW + s_cans - 1 : -1, W_EXIT);
    const int32_t cur = ModApi_MenuCurrentEntry();
    if (cur >= W_ROW + s_cans && cur < W_SHOW)
        ModApi_MenuSelect(W_SHOW);
}

static void borrow_draw(void)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    int32_t x = 0, y = 0;
    char t[64];
    ModApi_MenuEntryRect(W_ROW, &x, &y, NULL, NULL);
    const int32_t home = World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    if (!s_cans) {
        const char *k = "NO BIGGER CLUB HAS ANYONE FOR YOU NOW.";
        ModApi_DrawText(x + 152 - ModApi_TextWidth(k, 1) / 2, y + 40, WHITE, k, 1);
        return;
    }
    ModApi_DrawText(x + 128, y - 9, WHITE, "POS", 1);
    ModApi_DrawText(x + 148, y - 9, WHITE, "AGE", 1);
    ModApi_DrawText(x + 170, y - 9, WHITE, "NOW", 1);
    ModApi_DrawText(x + 194, y - 9, WHITE, "CLUB", 1);
    for (int32_t i = 0; i < s_cans; i++) {
        const int32_t ry = y + i * W_STEP + 2;
        const LcClub *c = club_of(s_can[i].team);
        const LcPlayer *l = seek(s_can[i].team, &s_can[i].p);
        ModApi_DrawText(x + 128, ry, WHITE, kPos[position(&s_can[i].p)], 1);
        snprintf(t, sizeof t, "%d", l ? (int)l->age : 0);
        ModApi_DrawText(x + 148, ry, WHITE, t, 1);
        snprintf(t, sizeof t, "%d", (int)(uint8_t)s_can[i].p.price);
        ModApi_DrawText(x + 170, ry, YELLOW, t, 1);
        if (c)
            ModApi_DrawText(x + 194, ry, country_of(c) == home ? WHITE : GREEN, (const char *)c->name, 1);
    }
}

static void borrow_show(void)
{
    s_canShow = (s_canShow + 1) % 5;
    s_canMade = 0;
    borrow_init();
    DrawMenu();
}

static void borrow_pick(void)
{
    const int32_t i = ModApi_MenuCurrentEntry() - W_ROW;
    if (i < 0 || i >= s_cans)
        return;
    memcpy(s_card, s_can, (size_t)s_cans * sizeof s_can[0]);
    s_cards = s_cans;
    s_shown = i;
    const int32_t had = s_borrows;
    ModApi_ShowMenu(SLUG "/cardMenu");
    if (s_borrows != had)               /* (he is here: shown in LOANS) */
        s_loansIn = 1;
    if (s_borrows != had)
        SetExitMenuFlag();
}

static void loans_pick(void)
{
    loans_ask();
    loans_init();                       /* (who has gone is off the list) */
    DrawMenu();
}

static void loans_borrow(void)
{
    if (borrow_open())
        return;
    s_canMade = 0;
    ModApi_ShowMenu(SLUG "/borrowMenu");
}

static void loans_view(void)
{
    s_loansIn = !s_loansIn;
    loans_init();
    DrawMenu();
}

/* ---- BUDGET (from CLUB BUSINESS) ---- */

static int32_t s_budgetRow;             /* (TV Menus: every other one lighter) */
static int32_t s_budgetKind;            /* what the row is, 0: by its figure */
static void budget_row(int32_t *y, const char *what, int32_t euros, int32_t colour)
{
    char m[24], t[32];
    int32_t x = 0;
    ModApi_MenuEntryRect(0, &x, NULL, NULL, NULL);
    MenuLook_Money(x - 18, *y - 2, 276, 10, x + 160, s_budgetRow++, s_budgetKind ? s_budgetKind : MONEY_ROW(euros));
    if (MenuLook_On())
        colour = WHITE;
    ModApi_DrawText(x - 14, *y, WHITE, what, 1);
    const int32_t k = (euros < 0 ? -euros : euros) / 1000;
    snprintf(t, sizeof t, "%s%s", euros < 0 ? "-" : "", money(m, sizeof m, k));
    ModApi_DrawText(x + 254 - ModApi_TextWidth(t, 1), *y, colour, t, 1);
    *y += 10;
}

static void budget_draw(void)
{
    int32_t x = 0, y = 0, w = 0;
    char t[96];
    ModApi_MenuEntryRect(0, &x, &y, &w, NULL);
    y += 22;
    const int32_t mid = x + w / 2;
    if (!LivingCareer_Econ() || s_e.team != _selTeamNumber) {
        const char *k = _isNationalSelector ? "A NATIONAL TEAM HAS NO BUDGET." : "THE BUDGET STARTS WITH THE NEXT SEASON.";
        ModApi_DrawText(mid - ModApi_TextWidth(k, 1) / 2, y + 50, WHITE, k, 1);
        return;
    }
    const int32_t charges = _wageScalingDivisor ? _wageScalingDivisor : 1, n = _primaryCompetitionBuf.tourn.header.numTeams;
    const int32_t left = clamp(charges - _seasonWeeksDeducted, 0, charges);
    const int32_t week = s_e.tv / 100 * 85 + s_e.para, wages = _weeklyPlayerWages * charges, merit = s_e.tv / 100 * place_pct(_expectedLeagueRankIndex, n);
    const int32_t summer = s_e.inst ? s_e.inst : league_money() + board_money();
    const int32_t in = week + merit + s_e.com + s_e.gates + summer, out = wages + s_e.fix;
    s_budgetRow = 0;
    ModApi_DrawText(x - 14, y, YELLOW, "A WHOLE SEASON, AS THINGS ARE:", 1);
    y += 12;
    budget_row(&y, "TV MONEY", week + merit, GREEN);
    budget_row(&y, "SPONSORS AND SHIRTS", s_e.com, GREEN);
    budget_row(&y, "CROWDS - ABOUT", s_e.gates, GREEN);
    budget_row(&y, s_e.inst ? "LEAGUE AND BOARD" : "LEAGUE AND BOARD, IN SUMMER", summer, GREEN);
    budget_row(&y, "WAGES", -wages, RED);
    budget_row(&y, "RUNNING COSTS", -s_e.fix, RED);
    y += 2;
    s_budgetKind = in >= out ? MONEY_TOTAL : MONEY_LOSS;
    budget_row(&y, in >= out ? "LEFT OVER" : "SHORT", in - out, in >= out ? GREEN : RED);
    y += 4;
    const int32_t end = _newBalance + (int32_t)((int64_t)(week + s_e.inst + s_e.com + s_e.gates - wages - s_e.fix) * left / charges) + merit;
    s_budgetKind = _newBalance < 0 ? MONEY_LOSS : MONEY_HELD;
    budget_row(&y, "IN THE BANK NOW", _newBalance, _newBalance < 0 ? RED : WHITE);
    y += MenuLook_On() ? 2 : 0;                 /* (its gold line) */
    s_budgetKind = end < 0 ? MONEY_DEBT : MONEY_NEW;
    budget_row(&y, "AT THE SEASON'S END - ABOUT", end, end < 0 ? RED : WHITE);
    s_budgetKind = 0;
    y += 4;
    const int32_t pct = in ? (int32_t)((int64_t)wages * 100 / in) : 0;
    snprintf(t, sizeof t, "WAGES ARE %d PER CENT OF THE INCOME. ABOUT 50 IS HEALTHY.", (int)pct);
    ModApi_DrawText(mid - ModApi_TextWidth(t, 1) / 2, y, pct > 60 ? RED : WHITE, t, 1);
    y += 11;
    const char *k = LivingCareer_SigningBan() ? (s_e.told >= E_SELL ? "NO SIGNINGS, AND THE BOARD ACCEPTS OFFERS FOR YOUR PLAYERS."
                                                                   : "NO SIGNINGS UNTIL THE DEBT IS GONE.")
                  : _newBalance < 0 ? "THE BOARD WANTS THE DEBT CLEARED."
                  : "CUPS, EUROPE, SALES AND PURCHASES ARE NOT COUNTED HERE.";
    ModApi_DrawText(mid - ModApi_TextWidth(k, 1) / 2, y, _newBalance < 0 ? RED : YELLOW, k, 1);
}

__attribute__((used, externally_visible))
void LivingCareerBudget(void)
{
    const uint16_t lent = green_lent();
    ModApi_ShowMenu(SLUG "/budgetMenu");
    green_back(lent);
    {   /* (back on CLUB BUSINESS, its rows are as the menu's file has them: its figures again) */
        extern void ClubBusinessInit(void);
        ClubBusinessInit();
        DrawMenu();
    }
}

/* CLUB BUSINESS's BUDGET button (entry 25), beside CONTINUE. */
void LivingCareer_BusinessInit(void)
{
    if (((const Menu *)_currentMenu)->numEntries <= 25 || !on() || _isNationalSelector)
        return;
    MenuEntry *b = &_menuEntries[25];
    b->isInvisible = 0;
    b->y = _menuEntries[1].y;
    b->dwHeight = _menuEntries[1].dwHeight;
    b->fg = (uintptr_t)"BUDGET";
    _menuEntries[1].rightEntry = 25;
}

__attribute__((used, externally_visible))
void LivingCareerLoans(void)
{
    const uint16_t lent = green_lent();
    s_loansIn = !s_loans && s_borrows;
    ModApi_ShowMenu(SLUG "/loansMenu");
    green_back(lent);
}

/* ---- WORLD TRANSFERS ----------------------------------------------------------------------------------- */
enum { T_ROWS = 8 };
static int32_t s_tView, s_tPage;        /* this season's: 0 the biggest, 1 the manager's country's, 2 the latest; 3 the biggest of all time */
static const LcMove *t_moves(void) { return s_tView == 3 ? s_record : s_move; }

static int moves_cmp(const void *a, const void *b)
{
    const LcMove *x = &t_moves()[*(const int32_t *)a], *y = &t_moves()[*(const int32_t *)b];
    if (s_tView != 2 && x->fee != y->fee)
        return x->fee > y->fee ? -1 : 1;
    if (s_tView == 3 && x->home != y->home)
        return (int)y->home - (int)x->home;
    return (int)y->when - (int)x->when;
}
static int32_t moves_list(int32_t *list)
{
    int32_t n = 0;
    for (int32_t i = 0; i < (s_tView == 3 ? s_records : s_moves); i++)
        if (s_tView != 1 || s_move[i].home)
            list[n++] = i;
    qsort(list, (size_t)n, sizeof *list, moves_cmp);
    return n;
}

static void world_init(void)
{
    static const char *const k[] = { "THIS SEASON: BIGGEST FEES", "THIS SEASON: MY COUNTRY", "THIS SEASON: LATEST", "ALL TIME: BIGGEST FEES" };
    int32_t list[MOVES];
    const int32_t n = moves_list(list);
    ModApi_MenuText(1, k[s_tView]);
    ModApi_MenuVisible(2, s_tPage > 0);
    ModApi_MenuVisible(3, (s_tPage + 1) * T_ROWS < n);
    const int32_t cur = ModApi_MenuCurrentEntry();
    if ((cur == 2 && s_tPage == 0) || (cur == 3 && (s_tPage + 1) * T_ROWS >= n))
        ModApi_MenuSelect(4);
}
static void world_turn(int32_t by) { s_tPage += by; world_init(); DrawMenu(); }
static void world_prev(void) { if (s_tPage > 0) world_turn(-1); }
static void world_next(void) { world_turn(1); }
static void world_view(void) { s_tView = (s_tView + 1) % 4; s_tPage = 0; world_init(); DrawMenu(); }

static const char *country_name(int32_t c)
{
    extern void *_countriesTable[];
    const uint8_t *e = c >= 0 && (c < 99 || (c == 99 && europe84())) ? (const uint8_t *)_countriesTable[c] : NULL;
    return e ? (const char *)e + 1 : "";
}

static void world_draw(void)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    int32_t list[MOVES], x = 0, y = 0, hx = 0, hw = 0;
    const int32_t n = moves_list(list);
    ModApi_MenuEntryRect(0, &hx, &y, &hw, NULL);
    x = hx + hw / 2 - 152;
    if (!n) {
        const char *t = s_tView == 3 ? "NO TRANSFERS YET." : "NO TRANSFERS YET THIS SEASON.";
        ModApi_DrawText(x + 152 - ModApi_TextWidth(t, 1) / 2, y + 50, WHITE, t, 1);
        return;
    }
    const char *us = (const char *)_careerTeam.team.teamName;
    for (int32_t i = 0; i < T_ROWS && s_tPage * T_ROWS + i < n; i++) {
        const LcMove *m = &t_moves()[list[s_tPage * T_ROWS + i]];
        const int32_t ry = y + 22 + i * 19, ours = !strncmp(m->from, us, 16) || !strncmp(m->to, us, 16);
        char t[96], f[24];
        const int32_t tv = MenuLook_On();
        if (tv) {
            MenuLook_Strip(x, ry - 2, 304, 18, i, 0);
            MenuLook_Fill(x, ry - 2, 132, 9, MenuLook_PlaceOf(m->pos), i & 1 ? LOOK_CHARCOAL : LOOK_LIGHTER, 0);
            if (ours)
                MenuLook_Fill(x - 4, ry - 2, 3, 18, LOOK_GOLD, LOOK_GOLD, 0);
        } else
            FillRectangle((uint16_t)(x), (uint16_t)(ry - 2), 304, 18, 0);
        snprintf(t, sizeof t, "%.22s", (const char *)m->name);
        ModApi_DrawText(x + 3, ry, ours && !tv ? GREEN : WHITE, t, 1);
        snprintf(t, sizeof t, "AGE %d", (int)m->age);
        ModApi_DrawText(x + 136, ry, WHITE, t, 1);
        ModApi_DrawText(x + 174, ry, WHITE, kPos[m->pos & 7], 1);
        snprintf(t, sizeof t, "OVERALL %d", (int)m->now);
        ModApi_DrawText(x + 194, ry, WHITE, t, 1);
        if (s_tView == 3) {             /* (the season) */
            const int32_t y1 = (World_FirstYear() ? World_FirstYear() : 1996) + m->home - 1;
            snprintf(t, sizeof t, "%02d/%02d", (int)(y1 % 100), (int)((y1 + 1) % 100));
            ModApi_DrawText(x + 300 - ModApi_TextWidth(t, 1), ry + 8, WHITE, t, 1);
        }
        const char *fee = m->fee > 0 ? money(f, sizeof f, m->fee) : m->fee < 0 ? "LOAN" : "SWAP";
        ModApi_DrawText(x + 300 - ModApi_TextWidth(fee, 1), ry, YELLOW, fee, 1);
        const char *a = country_name(m->fromC), *b = country_name(m->toC);
        if (m->fromC == m->toC)
            snprintf(t, sizeof t, "%s TO %s (%.14s)", m->from, m->to, a);
        else
            snprintf(t, sizeof t, "%s (%.14s) TO %s (%.14s)", m->from, a, m->to, b);
        if (ModApi_TextWidth(t, 1) > (s_tView == 3 ? 262 : 290))
            snprintf(t, sizeof t, "%s TO %s", m->from, m->to);
        ModApi_DrawText(x + (tv ? 3 : 11), ry + 8, ours ? (tv ? YELLOW : GREEN) : tv ? DIM : 13, t, 1);
    }
}

__attribute__((used, externally_visible))
void LivingCareerWorld(void)
{
    s_tView = s_tPage = 0;
    const uint16_t lent = green_lent();
    ModApi_ShowMenu(SLUG "/worldMenu");
    green_back(lent);
}

/* CAREER's first page: the manager's name and nation as he gave them last time, kept in the settings once he changes the
 * game's own. `keep`: the career starts, what is there is the next one's. */
void LivingCareer_ManagerName(int32_t keep)
{
    extern uint8_t  _managerNameBuffer[], _managerSurnameBuffer[], _plNationality;
    extern uint16_t _mrOrMs;
    static char had[40];
    char now[40];
    if (!Mods_IsOn(SLUG) || Mods_IsRig())
        return;
    if (!keep) {
        const char *k = ModApi_Setting(SLUG, "manager", "");
        int nation = 0, ms = 0;
        char first[9] = "", last[13] = "";
        if (sscanf(k, "%d,%d,%8[^,],%12[^,]", &nation, &ms, first, last) == 4) {
            snprintf((char *)_managerNameBuffer, 9, "%s", first);
            snprintf((char *)_managerSurnameBuffer, 13, "%s", last);
            _plNationality = (uint8_t)nation;
            _mrOrMs = (uint16_t)(ms != 0);
        }
    }
    snprintf(now, sizeof now, "%d,%d,%.8s,%.12s", (int)_plNationality, _mrOrMs != 0, (const char *)_managerNameBuffer, (const char *)_managerSurnameBuffer);
    if (keep && strcmp(now, had) != 0 && _managerNameBuffer[0] && _managerSurnameBuffer[0])
        ModApi_SetSetting(SLUG, "manager", now);
    snprintf(had, sizeof had, "%s", now);
}

/* ---- the career's main screen ---------------------------------------------------------------------------
 *
 * A club career's contestMenu laid out again, its own entries moved (so what the game does with them --
 * blinking, greyed, a finished season's texts -- goes on): the last result, the next match and the one
 * after at the top with the transfer window's state, the buttons under them, the whole calendar on
 * a page of its own (the same menu shown again, only its list). A national coach's screen, a season
 * game's and any with the mod off stay as they were. */
enum { H_FIXTURES = 44, H_SQUAD, H_YOUTH, H_NEWS, H_STATUS, H_WORLD, H_LOANS };

static int32_t s_fixtures;              /* the calendar's page is up */

int32_t LivingCareer_Fixtures(void) { return s_fixtures; }
int32_t LivingCareer_Hub(void)
{
    return on() && !s_fixtures && (_isNationalSelector || club_of(_selTeamNumber) != NULL);
}

__attribute__((used, externally_visible))
void LivingCareerFixtures(void)
{
    extern uint8_t _contestMenu[];
    s_fixtures = 1;
    ShowMenu(_contestMenu);
    s_fixtures = 0;
}

/* Above a row of the calendar's page: lines for a transfer window that opens or closes between it and the row before
 * (their days' keys). The pixels taken. */
int32_t LivingCareer_FixtureMarks(int32_t before, int32_t day, int32_t y, int32_t bottom)
{
    const char *what[3];
    const int32_t n = s_fixtures && on() ? TransferWindow_Between(before, day, what) : 0;
    const MenuEntry *list = &_menuEntries[18];
    for (int32_t i = 0; i < n && y + i * 9 + 8 <= bottom; i++) {
        const int32_t w = ModApi_TextWidth(what[i], 1), x = list->x + (int32_t)(list->dwWidth - w) / 2;
        ModApi_DrawText(x, y + i * 9 + 1, what[i][16] == 'O' ? GREEN : RED, what[i], 1);
    }
    return n * 9;
}

static void fixtures_exit(MenuEntry *entry)
{
    (void)entry;
    s_fixtures = 0;                     /* (before the main screen is laid out again) */
    SetExitMenuFlag();
}

/* ---- who is hurt, who is banned ----
 *
 * cardsInjuries: bits 5-7 an injury -- 1 a knock (he can play), 2 .. 5 one less after every match, 6 a long one (an
 * eighth a match that it turns into a short one), 7 the season; bits 0-1 a ban in the league and the cups of the
 * country, bits 2-4 the same abroad, where 4 is a booking towards one. Each is counted down by its own matches. */

static int32_t hurt_of(const PlayerFile *p) { return p->cardsInjuries >> 5; }
static int32_t ban_of(const PlayerFile *p) { const int32_t c = p->cardsInjuries & 3; return c == 2 ? 2 : c ? 1 : 0; }
static int32_t abroad_ban_of(const PlayerFile *p) { const int32_t c = (p->cardsInjuries & 0x1C) >> 2; return c >= 2 ? c - 1 : 0; }

static const char *matches(int32_t n)
{
    static char t[4][16];
    static int32_t k;
    k = (k + 1) & 3;
    snprintf(t[k], sizeof t[k], n == 1 ? "1 MATCH" : "%d MATCHES", (int)n);
    return t[k];
}

/* Where the second kind of ban counts: Europe, or another continent's cups. */
static const char *abroad_name(void)
{
    const uint8_t c = World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    for (const uint8_t *p = World_ContinentCountries(80); p && *p != 0xFF; p++)
        if (*p == c)
            return "EUROPE";
    return "FOREIGN CUPS";
}

static const char *hurt_text(int32_t h)
{
    return h >= 7 ? "THE REST OF THE SEASON" : h == 6 ? "ABOUT 10 MATCHES" : matches(h - 1);
}

static uint32_t s_wasWho[OWN];
static uint8_t  s_wasCi[OWN];
static int32_t  s_wasYear, s_wasTeam = -1, s_winWas;        /* (set -1 by career_new, career_load) */

/* Who came into the world's top ten and who dropped out of it (the Star Players mod; SuperSWOS beta 19). Kept with the
 * career: "stars". None kept yet: as it is, untold. */
static int32_t star_among(const char (*list)[23], int32_t n, const char *name)
{
    for (int32_t i = 0; i < n; i++)
        if (strncmp(list[i], name, 23) == 0)
            return 1;
    return 0;
}

static void stars_tell(int32_t gone, const char *who, int32_t many)
{
    if (gone)
        feed(FEED_MOVE, "%s %s NO LONGER AMONG THE WORLD'S TOP TEN PLAYERS.", who, many == 1 ? "IS" : "ARE");
    else
        feed(FEED_MOVE, "NOW AMONG THE WORLD'S TOP TEN PLAYERS: %s.", who);
}

static void stars_scan(void)
{
    extern int32_t StarPlayers_Names(char (*name)[23], int32_t max);
    char now[STARS][23], who[120];
    if (!Mods_IsOn("starplayers")) {
        s_stars = 0;                    /* (switched on again: not months of news at once) */
        return;
    }
    const int32_t n = StarPlayers_Names(now, STARS);
    if (!n)
        return;
    for (int32_t gone = 1; gone >= 0; gone--) {             /* (who left first, then who came; as many lines as they need) */
        const char (*list)[23] = gone ? s_star : now;
        int32_t many = 0;
        who[0] = 0;
        for (int32_t i = 0; i < (gone ? s_stars : s_stars ? n : 0); i++) {
            if (star_among(gone ? now : s_star, gone ? n : s_stars, list[i]))
                continue;
            if (strlen(who) + 26 >= sizeof who) {
                stars_tell(gone, who, many);
                many = 0;
                who[0] = 0;
            }
            snprintf(who + strlen(who), sizeof who - strlen(who), "%s%.22s", who[0] ? ", " : "", list[i]);
            many++;
        }
        if (many)
            stars_tell(gone, who, many);
    }
    memcpy(s_star, now, sizeof s_star);
    s_stars = n;
}

/* At the main screen: what has changed since the last time there. */
static int32_t s_wasMatches;
static void news_scan(void)
{
    stars_scan();
    if (_isNationalSelector)
        return;
    const int32_t quiet = s_wasYear != s_year || s_wasTeam != _selTeamNumber;      /* (a summer, a load, another club: as it is) */
    if (!quiet && s_wasMatches < s_matches && (s_matches == 13 || s_matches == 26)) {    /* (twice a season, in time to lend him out) */
        char who[110] = "";
        int32_t n = 0;
        for (int32_t i = 0; i < _careerNumPlayers; i++) {
            const int32_t s = _currentMatchPlayers[i];
            if (s < OWN && here(own_player(s)) && !(own_player(s)->positionAndFace & PF_LOAN) && stale(own_at(s), own_player(s)) &&
                strlen(who) + 26 < sizeof who && ++n)
                snprintf(who + strlen(who), sizeof who - strlen(who), "%s%.22s", who[0] ? ", " : "", (const char *)own_player(s)->playerName);
        }
        if (n)
            feed(FEED_BAN, "COACH: %s NEED%s GAMES OR %s WILL FALL BEHIND.", who, n == 1 ? "S" : "", n == 1 ? "HE" : "THEY");
    }
    {   /* (the spring: who leaves the youth team in the summer, told once) */
        const int32_t m = CareerMarket_Week() % 96 / 8;
        int32_t told = 0;
        char who[110] = "";
        for (int32_t i = 0; i < s_feeds; i++)
            told |= s_feed[i].year == s_year && strncmp(s_feed[i].text, "LAST CHANCE", 11) == 0;
        for (int32_t i = 0; i < s_youthN && s_youthTeam == _selTeamNumber && !told && s_matches >= 15 && m >= 2 && m <= 4; i++)
            if (s_youth[i].age >= 18 && strlen(who) + 26 < sizeof who)
                snprintf(who + strlen(who), sizeof who - strlen(who), "%s%.22s", who[0] ? ", " : "", (const char *)s_youth[i].p.playerName);
        if (who[0])
            feed(FEED_BAN, "LAST CHANCE TO PROMOTE FROM THE YOUTH TEAM: %s.", who);
    }
    s_wasMatches = s_matches;
    uint8_t seen[OWN] = { 0 };
    for (int32_t i = 0; i < _careerNumPlayers; i++) {
        const int32_t s = _currentMatchPlayers[i];
        if (s >= OWN || !here(own_player(s)))
            continue;
        const PlayerFile *p = own_player(s);
        PlayerFile b = *p;
        const uint32_t who = name_hash(p);
        const char *n = (const char *)p->playerName;
        seen[s] = 1;
        b.cardsInjuries = s_wasCi[s];
        if (!quiet && s_wasWho[s] == who && s_wasCi[s] != p->cardsInjuries) {
            const int32_t h = hurt_of(p), hb = hurt_of(&b), d = ban_of(p), db = ban_of(&b), e = abroad_ban_of(p), eb = abroad_ban_of(&b);
            if (h >= 2 && h > hb)
                feed(FEED_HURT, h >= 7 ? "%.22s IS BADLY INJURED: HE IS OUT FOR %s." : "%.22s IS INJURED: OUT FOR %s.", n, hurt_text(h));
            else if (hb == 6 && h >= 2 && h < 6)
                feed(FEED_GOOD, "%.22s IS RECOVERING: BACK IN %s.", n, hurt_text(h));
            else if (hb >= 2 && h < 2)
                feed(FEED_GOOD, "%.22s IS FIT AGAIN.", n);
            if (d > db)
                feed(FEED_BAN, "%.22s IS SUSPENDED FOR %s IN THE LEAGUE AND CUPS.", n, matches(d));
            else if (db && !d)
                feed(FEED_GOOD, "%.22s IS BACK FROM SUSPENSION.", n);
            if (e > eb)
                feed(FEED_BAN, "%.22s IS SUSPENDED FOR %s IN %s.", n, matches(e), abroad_name());
            else if (eb && !e)
                feed(FEED_GOOD, "%.22s CAN PLAY IN %s AGAIN.", n, abroad_name());
        }
        s_wasWho[s] = who;
        s_wasCi[s] = p->cardsInjuries;
    }
    for (int32_t s = 0; s < OWN; s++)
        if (!seen[s])
            s_wasWho[s] = 0;
    if (TransferWindow_On()) {
        const int32_t open = TransferWindow_Open() != 0;
        if (s_winWas >= 0 && !quiet && s_winWas != open)
            feed(open ? FEED_GOOD : FEED_MOVE, open ? "THE TRANSFER WINDOW IS OPEN." : "THE TRANSFER WINDOW HAS CLOSED.");
        s_winWas = open;
    }
    s_wasYear = s_year;
    s_wasTeam = _selTeamNumber;
}

/* ---- the screen: LATEST, TEAM NEWS, THE BOARD, the summer's report ---- */

enum { X_TAB = 1, X_PREV = 5, X_NEXT, X_EXIT, X_LINES = 18 };
static int32_t s_tab, s_tabAt, s_tabMore, s_tabNew;

static void news_date(char *t, size_t cap, const LcNews *n)
{
    static const char *const kMonth[12] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
    static const uint8_t kDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const int32_t k = n->key % 96, m = k / 8;
    snprintf(t, cap, "%d %s", (int)(1 + (k % 8) * kDays[m] / 8), kMonth[m]);
}

/* `text` from x, at most w wide; the lines it took (draw 0: only counted). */
static int32_t wrapped(int32_t x, int32_t y, int32_t w, int32_t colour, const char *text, int32_t draw)
{
    char line[FEED_TEXT];
    int32_t lines = 0;
    while (*text) {
        size_t fit = 0, at = 0;
        while (text[at]) {                      /* word by word */
            size_t e = at;
            while (text[e] && text[e] != ' ')
                e++;
            snprintf(line, sizeof line, "%.*s", (int)e, text);
            if (fit && ModApi_TextWidth(line, 1) > w)
                break;
            fit = e;
            at = e + (text[e] == ' ');
            if (!text[e])
                break;
        }
        snprintf(line, sizeof line, "%.*s", (int)fit, text);
        if (draw)
            ModApi_DrawText(x, y + lines * 9, colour, line, 1);
        lines++;
        text += fit;
        while (*text == ' ')
            text++;
    }
    return lines;
}

static int32_t news_colour(int32_t kind)
{
    return kind == FEED_HURT || kind == FEED_BOARD_BAD ? RED : kind == FEED_BAN ? YELLOW : kind == FEED_GOOD ? GREEN : WHITE;
}

/* (TV Menus) the colour of a story: an offer, somebody coming or going, the board .. */
static uint32_t news_strip(const LcNews *n)
{
    switch (n->kind) {
    case FEED_HURT: case FEED_BOARD_BAD: return LOOK_DOWN;
    case FEED_BAN: return 0xE87828;
    case FEED_GOOD: return LOOK_UP;
    case FEED_BOARD: return LOOK_GREY;
    default: return strstr(n->text, " OFFER") ? LOOK_GOLD : LOOK_BLUE;
    }
}

/* The feed from the newest, those of the tab. */
static void feed_draw(int32_t x, int32_t y, int32_t lines, int32_t board)
{
    int32_t skip = s_tabAt, used = 0;
    const int32_t tv = MenuLook_On(), room = lines * 9;
    s_tabMore = 0;
    for (int32_t i = s_feeds - 1; i >= 0; i--) {
        const LcNews *n = &s_feed[i];
        char d[16];
        if (board && n->kind < FEED_BOARD)
            continue;
        if (skip > 0) {
            skip--;
            continue;
        }
        const int32_t need = wrapped(0, 0, tv ? 256 : 262, 0, n->text, 0);
        if (tv) {                       /* a row each, with its colour at the edge */
            const int32_t h = need * 9 + 4;
            if (used + h > room)
                break;
            news_date(d, sizeof d, n);
            MenuLook_Strip(x - 4, y + used - 3, 312, h - 1, s_tabMore, 0);
            MenuLook_Fill(x - 4, y + used - 3, 3, h - 1, news_strip(n), news_strip(n), 0);
            ModApi_DrawText(x + 3, y + used, i >= s_feeds - s_tabNew ? YELLOW : DIM, d, 1);
            wrapped(x + 46, y + used, 256, news_colour(n->kind), n->text, 1);
            used += h;
            s_tabMore++;
            continue;
        }
        if (used + need > lines)
            break;
        news_date(d, sizeof d, n);
        ModApi_DrawText(x, y + used * 9, i >= s_feeds - s_tabNew ? YELLOW : WHITE, d, 1);
        wrapped(x + 40, y + used * 9, 262, news_colour(n->kind), n->text, 1);
        used += need;
        s_tabMore++;
    }
    if (!used) {
        const char *k = board ? "THE CHAIRMAN HAS SAID NOTHING YET." : "NO NEWS YET. PLAY A FEW MATCHES.";
        ModApi_DrawText(x + 152 - ModApi_TextWidth(k, 1) / 2, y + 40, WHITE, k, 1);
    }
}

static void team_news_draw(int32_t x, int32_t y)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    int32_t n = 0, at = 0;
    for (int32_t pass = 0; pass < 3; pass++)            /* out; a knock; a booking away from a ban in Europe */
        for (int32_t i = 0; i < _careerNumPlayers; i++) {
            const int32_t s = _currentMatchPlayers[i];
            const PlayerFile *p = s < OWN ? own_player(s) : NULL;
            char t[96] = "", name[28];
            if (!p || !here(p))
                continue;
            const int32_t h = hurt_of(p), d = ban_of(p), e = abroad_ban_of(p), out = h >= 2 || d || e;
            int32_t colour = WHITE;
            if (pass == 0 && out) {
                size_t k = 0;
                if (h >= 2)
                    k += (size_t)snprintf(t + k, sizeof t - k, "INJURED, OUT FOR %s", h >= 7 ? "THE SEASON" : hurt_text(h));
                if (d)
                    k += (size_t)snprintf(t + k, sizeof t - k, "%sBANNED, %s", k ? " - " : "", matches(d));
                if (e)
                    snprintf(t + k, sizeof t - k, "%sBANNED IN %s, %s", k ? " - " : "", abroad_name(), matches(e));
                colour = h >= 2 ? RED : YELLOW;
            } else if (pass == 1 && !out && h == 1)
                snprintf(t, sizeof t, "HAS A KNOCK, BUT CAN PLAY");
            else if (pass == 2 && !out && h != 1 && (p->cardsInjuries & 0x1C) == 4)
                snprintf(t, sizeof t, "1 BOOKING FROM A BAN IN %s", abroad_name());
            if (!t[0] || at++ < s_tabAt || n >= 14)
                continue;
            name_fit(name, sizeof name, p, 100);
            MenuLook_Strip(x - 4, y + n * 12 - 3, 312, 11, n, 0);
            MenuLook_PlayerStrip(x - 4, y + n * 12 - 3, 118, 11, p, out ? LOOK_BENCH : 0);
            ModApi_DrawText(x, y + n * 12, WHITE, name, 1);
            ModApi_DrawText(x + 104, y + n * 12, WHITE, kPos[position(p)], 1);
            ModApi_DrawText(x + 120, y + n * 12, colour, t, 1);
            n++;
        }
    s_tabMore = n;
    if (!n)
        ModApi_DrawText(x + 152 - ModApi_TextWidth("EVERYBODY IS FIT AND FREE TO PLAY.", 1) / 2, y + 40, GREEN, "EVERYBODY IS FIT AND FREE TO PLAY.", 1);
    s_tabMore = at > s_tabAt + n ? n : 0;
}

static int32_t feed_count(int32_t board)
{
    int32_t n = 0;
    for (int32_t i = 0; i < s_feeds; i++)
        n += !board || s_feed[i].kind >= FEED_BOARD;
    return n;
}

static void newspage_init(void)
{
    for (int32_t i = 0; i < 4; i++)
        ModApi_MenuColour(X_TAB + i, i == s_tab ? 14 : 8);
    ModApi_MenuVisible(X_PREV, s_tabAt > 0);
    ModApi_MenuVisible(8, Nations_HasPages());          /* (NATIONS) */
}

static void newspage_draw(void)
{
    int32_t x = 0, y = 0;
    char t[120], m[24];
    ModApi_MenuEntryRect(X_TAB, &x, &y, NULL, NULL);
    y += 22;
    if (s_tab == 1)
        team_news_draw(x, y);
    else if (s_tab == 2) {
        const int32_t bad = _newBalance < 0;
        snprintf(t, sizeof t, "IN THE BANK: %s%s", bad ? "-" : "", money(m, sizeof m, (bad ? -_newBalance : _newBalance) / 1000));
        ModApi_DrawText(x, y, bad ? RED : GREEN, t, 1);
        const char *k = !LivingCareer_SigningBan() ? "YOU MAY SIGN PLAYERS." : s_e.told >= E_SELL ? "NO SIGNINGS. OFFERS ARE ACCEPTED."
                                                                                                  : "NO SIGNINGS OR LOANS IN.";
        ModApi_DrawText(x + 304 - ModApi_TextWidth(k, 1), y, LivingCareer_SigningBan() ? RED : WHITE, k, 1);
        feed_draw(x, y + 14, X_LINES - 2, 1);
    } else
        feed_draw(x, y, X_LINES, 0);
    const int32_t more = s_tab == 1 ? s_tabMore > 0 : s_tabAt + s_tabMore < feed_count(s_tab == 2);
    if (_menuEntries[X_NEXT].isInvisible == more) {
        ModApi_MenuVisible(X_NEXT, more);
        if (!more && ModApi_MenuCurrentEntry() == X_NEXT)
            ModApi_MenuSelect(s_tabAt > 0 ? X_PREV : X_EXIT);
        DrawMenu();
    }
}

static int32_t s_tabFrom[16], s_tabDepth;       /* (a page back starts where it did) */

static void news_tab(void)
{
    const int32_t k = ModApi_MenuCurrentEntry() - X_TAB;
    if (k == 3) {
        if (s_news[0] || s_youthNews[0])
            news_show();
        else
            say_ok("SUMMER REPORT", "AFTER EACH SUMMER THE REPORT ON YOUR SQUAD AND YOUTH TEAM IS KEPT HERE.");
        return;
    }
    s_tab = k;
    s_tabAt = s_tabDepth = 0;
    newspage_init();
    DrawMenu();
}

static void news_next(void)
{
    if (s_tabDepth < 15)
        s_tabFrom[s_tabDepth++] = s_tabAt;
    s_tabAt += s_tab == 1 ? 14 : s_tabMore;
    newspage_init();
    DrawMenu();
}

static void news_prev(void)
{
    s_tabAt = s_tabDepth ? s_tabFrom[--s_tabDepth] : 0;
    newspage_init();
    if (!s_tabAt)
        ModApi_MenuSelect(X_EXIT);
    DrawMenu();
}

__attribute__((used, externally_visible))
void LivingCareerNews(void)
{
    const uint16_t lent = green_lent();
    news_scan();
    s_tab = s_tabAt = s_tabDepth = 0;
    s_tabNew = s_feedNew;
    s_feedNew = 0;
    ModApi_ShowMenu(SLUG "/newsMenu");
    green_back(lent);
}

/* The main screen's line: who misses the coming matches. */
static int32_t who_is_out(uintptr_t *text)
{
    static char t[96];
    const PlayerFile *one = NULL;
    int32_t hurt = 0, ban = 0;
    for (int32_t i = 0; i < _careerNumPlayers; i++) {
        const int32_t s = _currentMatchPlayers[i];
        const PlayerFile *p = s < OWN ? own_player(s) : NULL;
        if (!p || !here(p))
            continue;
        const int32_t h = hurt_of(p) >= 2, b = !h && (ban_of(p) || abroad_ban_of(p));
        hurt += h;
        ban += b;
        if (h || b)
            one = p;
    }
    if (!one)
        return 0;
    if (hurt + ban == 1)
        snprintf(t, sizeof t, "%.22s IS %s", (const char *)one->playerName, hurt ? "INJURED" : "SUSPENDED");
    else if (!hurt || !ban)
        snprintf(t, sizeof t, "%d PLAYERS %s: SEE NEWS", (int)(hurt + ban), hurt ? "INJURED" : "SUSPENDED");
    else
        snprintf(t, sizeof t, "%d INJURED, %d SUSPENDED: SEE NEWS", (int)hurt, (int)ban);
    *text = (uintptr_t)t;
    return 1;
}

/* NEWS on the main screen: how many are new. */
static void news_button(void)
{
    static char t[24];
    if (((const Menu *)_currentMenu)->numEntries <= H_LOANS || !LivingCareer_Hub())
        return;
    if (s_feedNew)
        snprintf(t, sizeof t, "NEWS (%d)", (int)s_feedNew);
    else
        snprintf(t, sizeof t, "NEWS");
    _menuEntries[H_NEWS].fg = (uintptr_t)t;
    _menuEntries[H_NEWS].bgColor = (uint16_t)((_menuEntries[H_NEWS].bgColor & 0xFFF0) | (s_feedNew ? 5 : 13));
}


static int32_t who_is_out(uintptr_t *text);
static void status_draw(MenuEntry *e)
{
    const int32_t open = TransferWindow_Open();
    if (LivingCareer_Econ() && _newBalance < 0 && s_e.told) {
        e->fg = (uintptr_t)(s_e.told >= E_FINAL ? "IN DEBT: THE BOARD'S LAST WARNING" : s_e.told >= E_SELL ? "IN DEBT: THE BOARD IS SELLING PLAYERS"
                            : s_e.told >= E_BAN ? "IN DEBT: NO SIGNINGS" : "THE CLUB IS IN DEBT");
        e->stringFlags = (uint16_t)((e->stringFlags & 0xFFF0) | 10);
        return;
    }
    if (s_feedNew && who_is_out(&e->fg)) {      /* (till NEWS is read) */
        e->stringFlags = (uint16_t)((e->stringFlags & 0xFFF0) | 15);
        return;
    }
    e->fg = (uintptr_t)(!TransferWindow_On() || _isNationalSelector ? "" : TransferWindow_Status());
    e->stringFlags = (uint16_t)((e->stringFlags & 0xFFF0) | (open ? 14 : 10));
}

static void hub_put(int32_t i, int32_t col, int32_t row, int32_t colour)
{
    MenuEntry *e = &_menuEntries[i];
    e->x = (uint16_t)(_menuEntries[0].x + col * 102);
    e->y = (uint16_t)(_menuEntries[0].y + 84 + row * 22);
    e->dwWidth = 100;
    e->dwHeight = 19;
    e->isInvisible = 0;
    if (colour >= 0)
        e->bgColor = (uint16_t)((e->bgColor & 0xFFF0) | colour);
}

extern uint8_t _nationalTeamFileId;
extern void ContestMenuOnReturn(void);
/* ---- PLAYER POOL: a national team manager's ---------------------------------------------------------------
 *
 * Everybody in the world with the nation's nationality, from the mod's copy of the clubs, and the squad of 20
 * (two goalkeepers' places, 18 others: the game's) changed from there. The call-up itself is the game's own
 * (ModApi_CallUpPlayer's way), so its injured and its locks hold. */

enum { Q_ROW = 1, Q_ROWS = 14, Q_SHOW = 15, Q_SORT, Q_PREV, Q_NEXT, Q_AUTO, Q_EXIT, Q_STEP = 11, POOL = 3000 };
typedef struct { int16_t club; uint8_t at; } LcPoolRef;
static LcPoolRef s_pool[POOL];
static int32_t   s_poolN, s_poolAt, s_poolShow, s_poolSort;
enum { LOCALS = 24 };
static LcPlayer  s_local[LOCALS];       /* a small nation's home-based players (club -1): nobody is left without a squad */
static int32_t   s_locals;

extern uint8_t  _nationalTeamNationality;
extern uint16_t _careerUnavailablePlayerList[];
extern uint8_t  _careerUnavailablePlayerLookupTable[], _careerUnavailablePlayerNames[];
extern uint16_t IsTournamentAllowingSquadChangesIfNotCareer(void);
extern void     Career_AddInternationalPlayerPicked(uint16_t team, uint16_t slot);

static int32_t nat_slot(uint16_t team, const PlayerFile *p)     /* his place in the national squad; -1 (two may share a name) */
{
    const uint16_t *look = (const uint16_t *)_careerUnavailablePlayerLookupTable;
    for (int32_t i = 0; i < 20; i++)
        if (look[2 * i] == team && here(own_player(i)) && same_name(own_player(i)->playerName, p->playerName) &&
            own_player(i)->nationality == p->nationality && position(own_player(i)) == position(p))
            return i;
    return -1;
}

/* The game's number of a club's player, by his name (its own copy of the club says where he is); -1. */
static int32_t nat_place(uint16_t team, const PlayerFile *p)
{
    const TeamFileEx *t = team == 0xFFFF ? NULL : GetTeamPointer(team);
    for (int32_t exact = 1; exact >= 0; exact--) {      /* (him, or else whoever has his name) */
        for (int32_t i = 0; t && i < 16; i++)
            if (exact ? same_man(&t->players[i], p) : same_name(t->players[i].playerName, p->playerName))
                return i;
        for (int32_t i = 0; t && i < SQX_MAX; i++) {
            uint16_t at = 0;
            const PlayerFile *x = SquadExtras_BenchPlayer(team, i, &at);
            if (!x)
                break;
            if (exact ? same_man(x, p) : same_name(x->playerName, p->playerName))
                return at;
        }
    }
    return -1;
}

static int32_t nat_injured(uint16_t team, int32_t place)        /* (hurt on international duty) */
{
    const TeamFileEx *t = GetTeamPointer(team);
    for (int32_t i = 0; t && i < 4; i++)
        if (_careerUnavailablePlayerList[2 * i] == t->team.globalTeamNumber && _careerUnavailablePlayerList[2 * i + 1] == place)
            return 1;
    return 0;
}

/* Till 1.1 a club's players 17 on were called up as whatever lay past its sixteen: a place with nobody in it, or somebody
 * else's player. Each is made the man he was to be, or his place is free again. */
static void nat_repair(void)
{
    const uint16_t *look = (const uint16_t *)_careerUnavailablePlayerLookupTable;
    int32_t n = 0;
    for (int32_t i = 0; i < 20; i++) {
        PlayerFile *p = own_player(i);
        const uint16_t team = look[2 * i], at = look[2 * i + 1];
        if (team != 0xFFFF && at >= 16) {
            const PlayerFile *b = SquadExtras_BenchRecord(team, at);
            const int32_t right = b && here(b) && (uint8_t)b->nationality == _nationalTeamNationality;
            const int32_t is = here(p) && (uint8_t)p->nationality == _nationalTeamNationality;
            if (!is) {
                const int32_t there = right ? nat_slot(team, b) : -1;
                if (right && there < 0 && (position(b) == 0) == (i == 0 || i == 11)) {
                    const uint8_t shirt = (uint8_t)p->shirtNumber;
                    *p = *b;
                    p->shirtNumber = shirt;
                    memset(p->goalStats, 0, sizeof p->goalStats);
                } else
                    Career_RemoveInternationalPlayersByMask(1u << i);
                fprintf(stderr, "[living] national squad: place %d put right\n", (int)i);
            }
        } else if (team != 0xFFFF && !here(p))
            Career_RemoveInternationalPlayersByMask(1u << i);
        if (!here(own_player(i)) && (position(own_player(i)) == 0) != (i == 0 || i == 11))     /* (a free place says whose it is) */
            own_player(i)->positionAndFace = (uint8_t)((own_player(i)->positionAndFace & 0x1F) | (i == 0 || i == 11 ? 0 : 0x60));
        n += here(own_player(i)) != 0;
    }
    if (_careerNumPlayers != n)
        fprintf(stderr, "[living] national squad: %d players, not %d\n", (int)n, (int)_careerNumPlayers);
    _careerNumPlayers = (uint16_t)n;
}

/* The squad's clubs again: players move during a season. */
static void nat_clubs(void)
{
    uint16_t *look = (uint16_t *)_careerUnavailablePlayerLookupTable;
    for (int32_t i = 0; i < 20; i++) {
        const PlayerFile *p = own_player(i);
        if (!here(p) || look[2 * i] == 0xFFFF)
            continue;
        if ( place_of(club_of(look[2 * i]), p) >= 0 && nat_place(look[2 * i], p) >= 0) {
            look[2 * i + 1] = (uint16_t)nat_place(look[2 * i], p);
            continue;
        }
        for (int32_t k = 0; k < s_clubs; k++) {
            const LcClub *c = &s_club[k];
            const int32_t at = is_national(c->file) || c->locked ? -1 : place_of(c, p);
            if (at < 0)
                continue;
            const uint16_t id = id_of(c);
            const int32_t place = id == 0xFFFF ? -1 : nat_place(id, p);
            if (place < 0)
                continue;
            if (look[2 * i] != id) {
                char n[17] = "";
                snprintf(n, sizeof n, "%.16s", (const char *)c->name);
                memcpy(_careerUnavailablePlayerNames + i * 17, n, sizeof n);
            }
            look[2 * i] = id;
            look[2 * i + 1] = (uint16_t)place;
            break;
        }
    }
}

static int32_t pool_kind(int32_t pos) { return pos == 0 ? 1 : pos <= 3 ? 2 : pos <= 6 && pos != 7 ? 3 : 4; }

static const LcPlayer *ref_player(const LcPoolRef *r) { return r->club < 0 ? &s_local[r->at] : &s_club[r->club].pl[r->at]; }

static uint16_t ref_team(const LcPoolRef *r) { return r->club < 0 ? 0xFFFF : id_of(&s_club[r->club]); }

static const LcPlayer *local_like(const PlayerFile *p)
{
    for (int32_t i = 0; i < s_locals; i++)
        if (same_name(s_local[i].p.playerName, p->playerName))
            return &s_local[i];
    return NULL;
}

static const LcPlayer *pool_player(int32_t i) { return ref_player(&s_pool[i]); }

/* Too few in the clubs for a squad and a choice: the nation's own team's men of no club, then more like them. The
 * same ones all season. */
static void locals_make(int32_t keepers, int32_t others)
{
    const LcClub *team = NULL;
    s_locals = 0;
    if (keepers >= 3 && others >= 22)
        return;
    for (int32_t k = 0; k < s_clubs && !team; k++)
        if (is_national(s_club[k].file) && here(&s_club[k].pl[0].p) && (uint8_t)s_club[k].pl[0].p.nationality == _nationalTeamNationality &&
            (uint8_t)s_club[k].pl[1].p.nationality == _nationalTeamNationality)
            team = &s_club[k];
    if (!team || !index_make()) {       /* (the names are made from the nation's) */
        index_free();
        return;
    }
    const uint32_t kept = s_rng;
    s_rng = mix(s_seed ^ 0x4e41u ^ (uint32_t)_nationalTeamNationality * 7561u ^ (uint32_t)s_year * 15485863u);
    int32_t most = 0;
    for (int32_t i = 0; i < 16; i++)
        most += (uint8_t)team->pl[i].p.price;
    most = most / 16 + 5;               /* (nobody much better than the rest plays for no club) */
    for (int32_t go = 0; go < 160 && s_locals < LOCALS && (keepers < 3 || others < 22); go++) {
        LcPlayer l = team->pl[go % 16];
        const int32_t keeper = position(&l.p) == 0;
        if (!here(&l.p) || (keeper ? keepers >= 3 : others >= 22))
            continue;
        int32_t known = go >= 16;       /* (himself the first time round, if no club has him) */
        for (int32_t k = 0; k < s_clubs && !known; k++)
            known = !is_national(s_club[k].file) && place_of(&s_club[k], &l.p) >= 0;
        player_clean(&l.p);
        if (known) {
            name_make(&l.p);
            ability_change(&l.p, -(int32_t)rnd(4));
            l.age = (uint8_t)(18 + rnd(14));
        }
        if (local_like(&l.p))
            continue;
        if ((uint8_t)l.p.price > most)
            ability_change(&l.p, most - (uint8_t)l.p.price);
        s_local[s_locals++] = l;
        keeper ? keepers++ : others++;
    }
    index_free();
    s_rng = kept;
}

static int32_t pool_before(const LcPoolRef *a, const LcPoolRef *b)
{
    const LcPlayer *x = ref_player(a), *y = ref_player(b);
    if (s_poolSort && x->age != y->age)
        return x->age < y->age ? -1 : 1;
    if (x->p.price != y->p.price)
        return (uint8_t)x->p.price > (uint8_t)y->p.price ? -1 : 1;
    if (x->age != y->age)
        return x->age < y->age ? -1 : 1;
    return a->club != b->club ? a->club - b->club : a->at - b->at;
}

static int pool_cmp(const void *a, const void *b) { return pool_before((const LcPoolRef *)a, (const LcPoolRef *)b); }

static int32_t pool_shows(const LcPoolRef *r)
{
    const LcPlayer *l = ref_player(r);
    return !((s_poolShow >= 1 && s_poolShow <= 4 && pool_kind(position(&l->p)) != s_poolShow) || (s_poolShow == 5 && l->age > 21) ||
             (s_poolShow == 6 && nat_slot(ref_team(r), &l->p) < 0));
}

static void pool_make(void)
{
    int32_t keepers = 0, others = 0;
    s_poolN = 0;
    if (!lists_make())
        return;
    for (int32_t k = 0; k < s_clubs; k++) {
        const LcClub *c = &s_club[k];
        if (is_national(c->file) || c->locked)
            continue;
        for (int32_t i = 0; i < c->n; i++) {
            const LcPlayer *l = &c->pl[i];
            if (!here(&l->p) || (uint8_t)l->p.nationality != _nationalTeamNationality)
                continue;
            position(&l->p) == 0 ? keepers++ : others++;
            const LcPoolRef r = { (int16_t)k, (uint8_t)i };
            if (s_poolN < POOL && pool_shows(&r))
                s_pool[s_poolN++] = r;
        }
    }
    locals_make(keepers, others);
    for (int32_t i = 0; i < s_locals; i++) {
        const LcPoolRef r = { -1, (uint8_t)i };
        if (s_poolN < POOL && pool_shows(&r))
            s_pool[s_poolN++] = r;
    }
    qsort(s_pool, (size_t)s_poolN, sizeof s_pool[0], pool_cmp);
    if (s_poolAt >= s_poolN)
        s_poolAt = s_poolN ? (s_poolN - 1) / Q_ROWS * Q_ROWS : 0;
}

static int32_t nat_locked(void)         /* 1, and said: no changes now */
{
    if (!IsTournamentAllowingSquadChangesIfNotCareer())
        return 0;
    say_ok("NATIONAL SQUAD", "THE SQUAD CANNOT BE CHANGED DURING THE TOURNAMENT.");
    return 1;
}

/* In; 1 when he is (a place for his kind free, or nothing happens). */
static int32_t nat_add(uint16_t team, const PlayerFile *p)
{
    const uint16_t had = _careerNumPlayers;
    if (team == 0xFFFF) {
        extern void Career_AddInternationalPlayerRecord(TeamFileEx *of);
        static TeamFileEx of;
        if (nat_slot(team, p) >= 0)
            return 0;
        memset(&of, 0, sizeof of);
        memcpy(of.team.teamName, "HOME-BASED", 11);
        of.players[0] = *p;
        Career_AddInternationalPlayerRecord(&of);
        return _careerNumPlayers > had;
    }
    const int32_t place = nat_place(team, p);
    if (place < 0 || nat_injured(team, place) || nat_slot(team, p) >= 0)
        return 0;
    Career_AddInternationalPlayerPicked(team, (uint16_t)place);
    fprintf(stderr, "[living] called up: %.22s of %04x place %d: %d, squad %d\n", (const char *)p->playerName, (unsigned)team, (int)place,
            (int)(_careerNumPlayers > had), (int)_careerNumPlayers);
    return _careerNumPlayers > had;
}

/* Places free for a goalkeeper, for the others. */
static int32_t nat_free(int32_t keeper)
{
    int32_t n = keeper ? 2 : 18;
    for (int32_t i = 0; i < 20; i++)
        if (here(own_player(i)))
            n -= (position(own_player(i)) == 0) == keeper;
    return n;
}

/* CALL UP, or DROP HIM. 1: the squad has changed. */
static int32_t nat_pick(uint16_t team, const PlayerFile *p)
{
    char t[420], name[24];
    const int32_t slot = nat_slot(team, p), keeper = position(p) == 0;
    snprintf(name, sizeof name, "%.22s", (const char *)p->playerName);
    if (nat_locked())
        return 0;
    if (slot >= 0) {
        static const char *const k[] = { "DROP HIM", "KEEP HIM" };
        snprintf(t, sizeof t, "LEAVE %s OUT?|YOU NEED 20 PLAYERS TO PLAY A MATCH.", name);
        if (ModApi_ShowDialog("NATIONAL SQUAD", t, k, 2, 1) != 0)
            return 0;
        Career_RemoveInternationalPlayersByMask(1u << slot);
        return 1;
    }
    const int32_t place = team == 0xFFFF ? 0 : nat_place(team, p);
    if (place < 0 || (team != 0xFFFF && nat_injured(team, place))) {
        snprintf(t, sizeof t, place < 0 ? "%s CANNOT BE CALLED UP NOW." : "%s IS INJURED.", name);
        say_ok("NATIONAL SQUAD", t);
        return 0;
    }
    int32_t out = -1;
    if (nat_free(keeper) <= 0) {        /* who makes way: the weakest, of his own position first */
        int32_t cand[3], n = 0;
        static char who[3][28];
        const char *b[4];
        for (int32_t i = 0; i < 20; i++) {
            const PlayerFile *o = own_player(i);
            if (!here(o) || (position(o) == 0) != keeper)
                continue;
            const int32_t v = (uint8_t)o->price * 2 - (pool_kind(position(o)) == pool_kind(position(p)) ? 13 : 0);
            int32_t k = n < 3 ? n++ : 3;
            for (; k > 0; k--) {
                const PlayerFile *q = own_player(cand[k - 1]);
                if ((uint8_t)q->price * 2 - (pool_kind(position(q)) == pool_kind(position(p)) ? 13 : 0) <= v)
                    break;
                if (k < 3)
                    cand[k] = cand[k - 1];
            }
            if (k < 3)
                cand[k] = i;
        }
        size_t at = (size_t)snprintf(t, sizeof t, "THE SQUAD IS FULL. WHO MAKES WAY FOR %s, OVERALL %d?|", name, (int)(uint8_t)p->price);
        static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
        for (int32_t i = 0; i < n; i++) {
            const PlayerFile *o = own_player(cand[i]);
            snprintf(who[i], sizeof who[i], "%.22s", (const char *)o->playerName);
            at += (size_t)snprintf(t + at, sizeof t - at, "%s: %s, OVERALL %d|", who[i], kPos[position(o)], (int)(uint8_t)o->price);
            b[i] = who[i];
        }
        b[n] = "NOBODY";
        const int32_t k = ModApi_ShowDialog("CALL UP", t, b, n + 1, n);
        if (k < 0 || k >= n)
            return 0;
        out = cand[k];
    }
    if (out >= 0)
        Career_RemoveInternationalPlayersByMask(1u << out);
    if (nat_add(team, p))
        return 1;
    snprintf(t, sizeof t, "%s CANNOT BE CALLED UP NOW.", name);
    say_ok("NATIONAL SQUAD", t);
    return out >= 0;
}

/* The best twenty, the first eleven's places in the order a line-up has them. */
static int32_t nat_auto(void)
{
    static const uint8_t kWant[20] = { 0, 1, 3, 3, 2, 4, 6, 6, 5, 7, 7, 0, 1, 2, 3, 3, 4, 5, 6, 7 };
    uint32_t all = 0;
    const int32_t show = s_poolShow, sort = s_poolSort;
    s_poolShow = s_poolSort = 0;
    pool_make();
    for (int32_t i = 0; i < 20; i++)
        if (here(own_player(i)))
            all |= 1u << i;
    Career_RemoveInternationalPlayersByMask(all);
    for (int32_t pass = 0; pass < 3; pass++)        /* (his position; his part of the field; anybody) */
        for (int32_t w = 0; w < 20; w++) {
            const int32_t keeper = kWant[w] == 0;
            if (pass ? (_careerNumPlayers >= 20 || nat_free(keeper) <= 0) : 0)
                continue;
            for (int32_t i = 0; i < s_poolN; i++) {
                const LcPlayer *l = pool_player(i);
                const int32_t pos = position(&l->p);
                if ((pos == 0) != keeper || (pass == 0 && pos != kWant[w]) || (pass == 1 && pool_kind(pos) != pool_kind(kWant[w])) ||
                    nat_slot(ref_team(&s_pool[i]), &l->p) >= 0)
                    continue;
                if (nat_add(ref_team(&s_pool[i]), &l->p))
                    break;
            }
        }
    s_poolShow = show;
    s_poolSort = sort;
    pool_make();
    fprintf(stderr, "[living] national squad picked: %d of 20\n", (int)_careerNumPlayers);
    return _careerNumPlayers;
}

static void pool_init(void)
{
    static const char *const show[] = { "SHOWING: EVERYONE", "SHOWING: GOALKEEPERS", "SHOWING: DEFENDERS", "SHOWING: MIDFIELD", "SHOWING: ATTACKERS",
                                        "SHOWING: 21 AND UNDER", "SHOWING: MY SQUAD" };
    static char t[Q_ROWS][28], title[64];
    pool_make();
    const int32_t n = clamp(s_poolN - s_poolAt, 0, Q_ROWS);
    snprintf(title, sizeof title, "PLAYER POOL - %d OF 20 PICKED", (int)_careerNumPlayers);
    ModApi_MenuText(0, title);
    for (int32_t i = 0; i < Q_ROWS; i++) {
        ModApi_MenuVisible(Q_ROW + i, i < n);
        if (i >= n)
            continue;
        const LcPlayer *l = pool_player(s_poolAt + i);
        name_fit(t[i], sizeof t[i], &l->p, 119);
        ModApi_MenuText(Q_ROW + i, t[i]);
        ModApi_MenuColour(Q_ROW + i, nat_slot(ref_team(&s_pool[s_poolAt + i]), &l->p) >= 0 ? 5 : 13);
        look(Q_ROW + i, &l->p, 0, _menuEntries[Q_ROW + i].bgColor == 5);
        ModApi_MenuNav(Q_ROW + i, i ? Q_ROW + i - 1 : -1, i + 1 < n ? Q_ROW + i + 1 : Q_SHOW);
    }
    const int32_t last = n ? Q_ROW + n - 1 : -1;
    ModApi_MenuText(Q_SHOW, show[s_poolShow]);
    ModApi_MenuText(Q_SORT, s_poolSort ? "ORDER: YOUNGEST FIRST" : "ORDER: BEST FIRST");
    ModApi_MenuNav(Q_SHOW, last, Q_PREV);
    ModApi_MenuNav(Q_SORT, last, Q_AUTO);
    ModApi_MenuVisible(Q_PREV, s_poolAt > 0);
    ModApi_MenuVisible(Q_NEXT, s_poolAt + Q_ROWS < s_poolN);
    const int32_t cur = ModApi_MenuCurrentEntry();
    if ((cur >= Q_ROW + n && cur < Q_SHOW) || (cur == Q_PREV && s_poolAt == 0) || (cur == Q_NEXT && s_poolAt + Q_ROWS >= s_poolN))
        ModApi_MenuSelect(cur == Q_PREV && n == Q_ROWS && s_poolAt + Q_ROWS < s_poolN ? Q_NEXT : cur == Q_NEXT && s_poolAt > 0 ? Q_PREV : Q_SHOW);
}

static void pool_draw(void)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    int32_t x = 0, y = 0, kind[5] = { 0 }, sum = 0, n = 0;
    char t[96];
    ModApi_MenuEntryRect(Q_ROW, &x, &y, NULL, NULL);
    ModApi_DrawText(x + 128, y - 9, WHITE, "POS", 1);
    ModApi_DrawText(x + 148, y - 9, WHITE, "AGE", 1);
    ModApi_DrawText(x + 170, y - 9, WHITE, "NOW", 1);
    ModApi_DrawText(x + 194, y - 9, WHITE, "CLUB", 1);
    snprintf(t, sizeof t, "%d PLAYERS", (int)s_poolN);
    ModApi_DrawText(x + 2, y - 9, YELLOW, t, 1);
    const int32_t home = World_FileCountry(_nationalTeamFileId);
    for (int32_t i = 0; i < Q_ROWS && s_poolAt + i < s_poolN; i++) {
        const LcPoolRef *r = &s_pool[s_poolAt + i];
        const LcClub *c = r->club < 0 ? NULL : &s_club[r->club];
        const LcPlayer *l = ref_player(r);
        const int32_t ry = y + i * Q_STEP + 2;
        ModApi_DrawText(x + 128, ry, WHITE, kPos[position(&l->p)], 1);
        snprintf(t, sizeof t, "%d", (int)l->age);
        ModApi_DrawText(x + 148, ry, WHITE, t, 1);
        snprintf(t, sizeof t, "%d", (int)(uint8_t)l->p.price);
        ModApi_DrawText(x + 170, ry, YELLOW, t, 1);
        ModApi_DrawText(x + 194, ry, !c || country_of(c) == home ? WHITE : GREEN, c ? (const char *)c->name : "HOME-BASED", 1);
    }
    for (int32_t i = 0; i < 20; i++)
        if (here(own_player(i)))
            kind[pool_kind(position(own_player(i)))]++, sum += (uint8_t)own_player(i)->price, n++;
    snprintf(t, sizeof t, "%s: YOUR SQUAD - %d G, %d D, %d M, %d A - AVERAGE %d", MenuLook_On() ? "OUTLINED" : "ORANGE", (int)kind[1], (int)kind[2], (int)kind[3], (int)kind[4],
             (int)(n ? (sum + n / 2) / n : 0));
    ModApi_DrawText(x + 152 - ModApi_TextWidth(t, 1) / 2, y + Q_ROWS * Q_STEP + 1, WHITE, t, 1);
}

static void pool_again(void) { pool_init(); DrawMenu(); }
static void pool_show(void) { s_poolShow = (s_poolShow + 1) % 7; s_poolAt = 0; pool_again(); }
static void pool_sort(void) { s_poolSort = !s_poolSort; s_poolAt = 0; pool_again(); }
static void pool_prev(void) { s_poolAt = s_poolAt > Q_ROWS ? s_poolAt - Q_ROWS : 0; pool_again(); }
static void pool_next(void) { if (s_poolAt + Q_ROWS < s_poolN) s_poolAt += Q_ROWS; pool_again(); }

static void pool_pick(void)
{
    const int32_t i = ModApi_MenuCurrentEntry() - Q_ROW;
    if (i < 0 || s_poolAt + i >= s_poolN)
        return;
    s_cards = 0;
    for (int32_t k = 0; k < Q_ROWS && s_poolAt + k < s_poolN; k++) {
        const LcPoolRef *r = &s_pool[s_poolAt + k];
        s_card[s_cards++] = (LcRow){ ref_player(r)->p, ref_team(r), r->at, 0 };
    }
    s_shown = i;
    ModApi_ShowMenu(SLUG "/cardMenu");
    pool_again();
}

static void pool_auto(void)
{
    static const char *const k[] = { "PICK THE BEST 20", "LEAVE MY SQUAD" };
    if (nat_locked())
        return;
    if (_careerNumPlayers && ModApi_ShowDialog("NATIONAL SQUAD", "SHALL THE STAFF PICK A NEW SQUAD FOR YOU?|THE ONE YOU HAVE NOW GOES.", k, 2, 1) != 0)
        return;
    nat_auto();
    pool_again();
}

/* The career's screen opens (menus.c ContestMenuInit): before it says whether there are twenty. */
void LivingCareer_NationRepair(void)
{
    if (on() && _isNationalSelector)
        nat_repair();
}

static void pool_open(void)
{
    if (getenv("SWOS_LIVING_TEST_NATION")) {     /* (a test: another nation's men) */
        _nationalTeamNationality = (uint8_t)atoi(getenv("SWOS_LIVING_TEST_NATION"));
    }
    const uint16_t lent = green_lent();
    if (lists_make()) {
        nat_repair();
        nat_clubs();
    }
    s_poolAt = 0;
    ModApi_ShowMenu(SLUG "/poolMenu");
    green_back(lent);
    ContestMenuOnReturn();
}

/* ---- PLAYER SEARCH (TRANSFER MARKET, beside BUY PLAYER) ----------------------------------------------------
 *
 * Every club's players, by name, position, age, overall, value, where they play, nationality, and whether they
 * could be had; a page's list into the player cards, BID there into the game's own offer screen. A shortlist is
 * kept with the career. */

enum { FN_ROW = 1, FN_ROWS = 10, FN_FILTER = 11, FN_PREV = 21, FN_NEXT, FN_EXIT, FN_CLEAR, FN_SHORT, FN_STEP = 11 };
enum { F_NAME, F_POS, F_AGE, F_NOW, F_PRICE, F_WHO, F_FROM, F_NAT, F_SORT, F_STATS, F_ALL };
enum { ST_PICK = 1, ST_LESS = 8, ST_MORE = 15, ST_CLEAR = 22, ST_DONE };     /* (the SKILLS screen: seven of each) */
enum { WHO_ALL, WHO_RESERVE, WHO_LOAN };
static int32_t s_shortOnly;             /* the shortlist is shown: all of it, whatever the filters */
enum { SORT_BEST, SORT_YOUNG, SORT_CHEAP, SORT_DEAR, SORT_SKILL };     /* (.. + 0 .. 6: the skills) */
enum { FOUND = 70000, PICKS = 260, K_ROW = 1, K_ROWS = 42, K_PREV = 43, K_NEXT, K_EXIT };

static LcPoolRef *s_find;
static int32_t    s_finds, s_findAt;
static int32_t    s_filter[F_ALL];
static char       s_findName[24];
static uint8_t    s_stat[7];                    /* the least of each skill; 0 any */
static uint8_t    s_statWas[7];                 /* (ANY and back: what it was) */

static const char *s_pickText[PICKS];
static int16_t    s_pickVal[PICKS];
static int32_t    s_picks, s_pickAt, s_picking;

static int32_t value_of(const PlayerFile *p)            /* as the game's lists value him, in thousands */
{
    return _avgTeamValueBases[clamp(_avgTeamValues[clamp((uint8_t)p->price, 0, 49)], 0, 91)];
}

static int32_t short_at(const PlayerFile *p)
{
    const uint32_t h = man_hash(p), old = name_hash(p);
    for (int32_t i = 0; i < s_shorts; i++)
        if (s_short[i] == h || s_short[i] == old)
            return i;
    return -1;
}

static void short_off(const PlayerFile *p)      /* (he has signed) */
{
    const int32_t k = short_at(p);
    if (k >= 0)
        s_short[k] = s_short[--s_shorts];
}

static int32_t skill_of(const PlayerFile *p, int32_t k)
{
    uint8_t s[7];
    skills_get(p, s);
    return s[k] & 7;
}

static int32_t stats_set(void)
{
    int32_t n = 0;
    for (int32_t k = 0; k < 7; k++)
        n += s_stat[k] != 0;
    return n;
}

static int32_t find_passes(const LcClub *c, int32_t i, int32_t us, int32_t bank)
{
    static const uint8_t kNow[] = { 0, 10, 15, 20, 25, 30, 35, 40 };
    const LcPlayer *l = &c->pl[i];
    const int32_t pos = position(&l->p), now = (uint8_t)l->p.price, age = l->age;
    switch (s_filter[F_POS]) {
    case 0: break;
    case 9: if (pos < 1 || pos > 3) return 0; break;
    case 10: if (pos < 4 || pos > 6) return 0; break;
    default: if (pos != s_filter[F_POS] - 1) return 0;
    }
    switch (s_filter[F_AGE]) {
    case 1: if (age > 18) return 0; break;
    case 2: if (age > 21) return 0; break;
    case 3: if (age > 23) return 0; break;
    case 4: if (age < 22 || age > 25) return 0; break;
    case 5: if (age < 26 || age > 29) return 0; break;
    case 6: if (age < 30) return 0; break;
    }
    if (s_filter[F_NOW] < 8 ? now < kNow[s_filter[F_NOW]] : s_filter[F_NOW] == 8 ? now <= us : (now < us - 3 || now > us + 3))
        return 0;
    if (s_filter[F_PRICE] && (s_filter[F_PRICE] == 1 ? value_of(&l->p) > bank :
                             Money_Period((int64_t)value_of(&l->p) * 1000) > (int64_t)price_limit(s_filter[F_PRICE]) * 1000))
        return 0;
    if (s_filter[F_NAT] >= 0 && (uint8_t)l->p.nationality != s_filter[F_NAT])
        return 0;
    if (s_filter[F_SORT] >= SORT_SKILL && pos == 0)
        return 0;
    if (stats_set()) {                  /* (a goalkeeper has none) */
        uint8_t s[7];
        if (pos == 0)
            return 0;
        skills_get(&l->p, s);
        for (int32_t k = 0; k < 7; k++)
            if ((s[k] & 7) < s_stat[k])
                return 0;
    }
    if (s_filter[F_WHO] == WHO_RESERVE && starts(c, i))
        return 0;
    if (s_filter[F_WHO] == WHO_LOAN && borrow_bar(c, i, us))
        return 0;
    if (s_findName[0]) {                /* anywhere in the name, the small letters of a name too */
        char n[24];
        int32_t k = 0;
        for (; k < 23 && l->p.playerName[k]; k++)
            n[k] = (char)(l->p.playerName[k] >= 'a' && l->p.playerName[k] <= 'z' ? l->p.playerName[k] - 32 : l->p.playerName[k]);
        n[k] = 0;
        if (!strstr(n, s_findName))
            return 0;
    }
    return 1;
}

static int find_cmp(const void *a, const void *b)
{
    const LcPoolRef *p = (const LcPoolRef *)a, *q = (const LcPoolRef *)b;
    const LcPlayer *x = &s_club[p->club].pl[p->at], *y = &s_club[q->club].pl[q->at];
    const int32_t sort = s_filter[F_SORT], px = (uint8_t)x->p.price, py = (uint8_t)y->p.price;
    if (sort == SORT_YOUNG && x->age != y->age)
        return x->age - y->age;
    if (sort == SORT_CHEAP && px != py)
        return px - py;
    if (sort >= SORT_SKILL) {
        const int32_t sx = skill_of(&x->p, sort - SORT_SKILL), sy = skill_of(&y->p, sort - SORT_SKILL);
        if (sx != sy)
            return sy - sx;
    }
    if (px != py)
        return py - px;
    if (x->age != y->age)
        return x->age - y->age;
    return p->club != q->club ? p->club - q->club : p->at - q->at;
}

static void find_make(void)
{
    const uint32_t t0 = SDL_GetTicks();
    const int32_t us = own_level(), bank = _newBalance > 0 ? _newBalance / 1000 : 0;
    const LcClub *mine = club_of(_selTeamNumber);
    uint8_t seen[SHORTS] = { 0 };
    s_finds = 0;
    s_findStale = 0;
    if (!s_find)
        s_find = (LcPoolRef *)malloc(FOUND * sizeof *s_find);
    if (!s_find || !lists_make())
        return;
    for (int32_t k = 0; k < s_clubs; k++) {
        const LcClub *c = &s_club[k];
        if (c == mine || is_national(c->file))
            continue;
        if (s_shortOnly) {
            for (int32_t i = 0; i < c->n && s_finds < FOUND; i++) {
                const int32_t at = here(&c->pl[i].p) ? short_at(&c->pl[i].p) : -1;
                if (at < 0 || own_now(&c->pl[i].p))
                    continue;
                seen[at] = 1;
                if (!c->locked)
                    s_find[s_finds++] = (LcPoolRef){ (int16_t)k, (uint8_t)i };
            }
            continue;
        }
        if (c->locked || (s_filter[F_FROM] >= 0 && country_of(c) != s_filter[F_FROM]))
            continue;
        for (int32_t i = 0; i < c->n && s_finds < FOUND; i++) {
            if (!here(&c->pl[i].p) || !find_passes(c, i, us, bank) || own_now(&c->pl[i].p))
                continue;
            int32_t out = 0;            /* (the manager's own, on loan there) */
            for (int32_t j = 0; j < s_loans && !out; j++)
                out = same_man(&s_loan[j].l.p, &c->pl[i].p);
            if (!out)
                s_find[s_finds++] = (LcPoolRef){ (int16_t)k, (uint8_t)i };
        }
    }
    if (s_shortOnly)                    /* (who has signed for us, or stopped playing, is off it) */
        for (int32_t i = s_shorts - 1; i >= 0; i--)
            if (!seen[i]) {
                memmove(s_short + i, s_short + i + 1, (size_t)(s_shorts - 1 - i) * sizeof *s_short);
                s_shorts--;
            }
    qsort(s_find, (size_t)s_finds, sizeof *s_find, find_cmp);
    if (s_findAt >= s_finds)
        s_findAt = s_finds ? (s_finds - 1) / FN_ROWS * FN_ROWS : 0;
    fprintf(stderr, "[living] search: %d found (%u ms)\n", (int)s_finds, (unsigned)(SDL_GetTicks() - t0));
}

/* ---- the filters' choices ---- */

static const char *const kPosText[] = { "ANY POSITION", "GOALKEEPERS", "RIGHT BACKS", "LEFT BACKS", "CENTRE BACKS", "RIGHT WINGERS", "LEFT WINGERS",
                                        "MIDFIELDERS", "ATTACKERS", "ALL DEFENDERS", "ALL MIDFIELD" };
static const char *const kAgeText[] = { "ANY AGE", "18 AND UNDER", "21 AND UNDER", "23 AND UNDER", "22 TO 25", "26 TO 29", "30 AND OVER" };
static const char *const kNowText[] = { "ANY OVERALL", "10 OR MORE", "15 OR MORE", "20 OR MORE", "25 OR MORE", "30 OR MORE", "35 OR MORE", "40 OR MORE",
                                        "BETTER THAN US", "ABOUT OUR LEVEL" };
/* The value filter's limits, in thousands of the money shown: 0, 1 any and the bank; round ones for each time. */
static int32_t price_limit(int32_t k)
{
    static const int32_t kLimit[3][8] = { { 50, 100, 250, 500, 1000, 2000, 5000, 10000 }, { 1000, 2000, 5000, 10000, 20000, 50000, 100000, 150000 },
                                          { 10, 25, 50, 100, 250, 500, 1000, 2000 } };
    const int64_t t = Money_Period(1000);
    return kLimit[t > 1000 ? 1 : t < 1000 ? 2 : 0][clamp(k - 2, 0, 7)];
}
static const char *price_text(int32_t k)
{
    static char text[10][24];
    char n[16];
    if (k < 2)
        return k ? "UP TO OUR BANK" : "ANY VALUE";
    Money_Short((int64_t)price_limit(k) * 1000, n, sizeof n);
    snprintf(text[k], sizeof text[k], "UP TO %s", n);
    return text[k];
}
static const char *const kWhoText[] = { "EVERYBODY", "NOT IN FIRST 11", "WE CAN BORROW" };
static const char *const kSortText[] = { "BEST FIRST", "YOUNGEST FIRST", "CHEAPEST FIRST", "DEAREST FIRST", "BEST PASSING", "BEST SHOOTING",
                                         "BEST HEADING", "BEST TACKLING", "BEST CONTROL", "FASTEST", "BEST FINISHING" };

static const char *nation_name(int32_t nat)             /* by its national team */
{
    for (int32_t k = 0; k < s_clubs; k++)
        if (is_national(s_club[k].file) && here(&s_club[k].pl[0].p) && (uint8_t)s_club[k].pl[0].p.nationality == nat)
            return (const char *)s_club[k].name;
    return "";
}

static void pick_add(const char *text, int32_t val)
{
    if (s_picks < PICKS && text[0]) {
        s_pickText[s_picks] = text;
        s_pickVal[s_picks++] = (int16_t)val;
    }
}

static void pick_sorted(int32_t from)                   /* by name, from there on */
{
    for (int32_t i = from + 1; i < s_picks; i++)
        for (int32_t j = i; j > from && strcmp(s_pickText[j], s_pickText[j - 1]) < 0; j--) {
            const char *t = s_pickText[j];
            const int16_t v = s_pickVal[j];
            s_pickText[j] = s_pickText[j - 1], s_pickVal[j] = s_pickVal[j - 1];
            s_pickText[j - 1] = t, s_pickVal[j - 1] = v;
        }
}

#define PICK_LIST(t) for (int32_t i_ = 0; i_ < (int32_t)(sizeof t / sizeof t[0]); i_++) pick_add(t[i_], i_)

static void pick_make(int32_t f)
{
    s_picks = s_pickAt = 0;
    s_picking = f;
    switch (f) {
    case F_POS:   PICK_LIST(kPosText); break;
    case F_AGE:   PICK_LIST(kAgeText); break;
    case F_NOW:   PICK_LIST(kNowText); break;
    case F_PRICE: for (int32_t i = 0; i < 10; i++) pick_add(price_text(i), i); break;
    case F_WHO:   PICK_LIST(kWhoText); break;
    case F_SORT:  PICK_LIST(kSortText); break;
    case F_FROM: {
        uint8_t seen[256] = { 0 };
        pick_add("ANYWHERE", -1);
        for (int32_t k = 0; k < s_clubs; k++)
            if (!is_national(s_club[k].file) && !s_club[k].locked)
                seen[country_of(&s_club[k])] = 1;
        for (int32_t c = 0; c < 256; c++)
            if (seen[c])
                pick_add(country_name(c), c);
        pick_sorted(1);
        break;
    }
    case F_NAT: {
        static uint8_t seen[256];
        memset(seen, 0, sizeof seen);
        pick_add("ANY NATION", -1);
        for (int32_t k = 0; k < s_clubs; k++)
            for (int32_t i = 0; !is_national(s_club[k].file) && i < s_club[k].n; i++)
                if (here(&s_club[k].pl[i].p))
                    seen[(uint8_t)s_club[k].pl[i].p.nationality] = 1;
        for (int32_t c = 0; c < 256; c++)
            if (seen[c])
                pick_add(nation_name(c), c);
        pick_sorted(1);
        break;
    }
    }
    for (int32_t i = 0; i < s_picks; i++)
        if (s_pickVal[i] == s_filter[f])
            s_pickAt = i / K_ROWS * K_ROWS;
}

static void pick_init(void)
{
    static const char *const title[] = { "NAME", "POSITION", "AGE", "OVERALL", "VALUE", "WHO", "PLAYS IN", "NATION", "ORDER" };
    const int32_t n = clamp(s_picks - s_pickAt, 0, K_ROWS), cols = s_picks > K_ROWS ? 3 : (n + 13) / 14;
    const int32_t x0 = _menuEntries[K_ROW].x;
    static int32_t base = -1;
    if (base < 0)
        base = x0;
    int32_t now = -1;
    ModApi_MenuText(0, title[s_picking]);
    for (int32_t i = 0; i < K_ROWS; i++) {
        const int32_t e = K_ROW + i, col = i / 14, row = i % 14;
        ModApi_MenuVisible(e, i < n);
        if (i >= n)
            continue;
        _menuEntries[e].x = (uint16_t)(base + (3 - cols) * 51 + col * 102);
        ModApi_MenuText(e, s_pickText[s_pickAt + i]);
        const int32_t is = s_pickVal[s_pickAt + i] == s_filter[s_picking];
        ModApi_MenuColour(e, is ? 14 : 13);
        if (is)
            now = e;
        ModApi_MenuNav4(e, col ? e - 14 : -1, i + 14 < n ? e + 14 : (col + 1) * 14 < n ? K_ROW + n - 1 : -1, row ? e - 1 : -1,
                        row < 13 && i + 1 < n ? e + 1 : K_EXIT);
    }
    ModApi_MenuVisible(K_PREV, s_pickAt > 0);
    ModApi_MenuVisible(K_NEXT, s_pickAt + K_ROWS < s_picks);
    ModApi_MenuNav4(K_EXIT, K_PREV, K_NEXT, K_ROW + (n < 14 ? n - 1 : 13), -1);
    ModApi_MenuSelect(now >= 0 ? now : K_ROW);
}

static void pick_take(void)
{
    const int32_t i = s_pickAt + ModApi_MenuCurrentEntry() - K_ROW;
    if (i < 0 || i >= s_picks)
        return;
    s_filter[s_picking] = s_pickVal[i];
    s_findAt = 0;
    s_findStale = 1;
    SetExitMenuFlag();
}

static void pick_prev(void) { s_pickAt = s_pickAt > K_ROWS ? s_pickAt - K_ROWS : 0; pick_init(); DrawMenu(); }
static void pick_next(void) { if (s_pickAt + K_ROWS < s_picks) s_pickAt += K_ROWS; pick_init(); DrawMenu(); }

/* ---- the screen ---- */

static void find_clear(void)
{
    memset(s_filter, 0, sizeof s_filter);
    s_filter[F_FROM] = s_filter[F_NAT] = -1;
    s_findName[0] = 0;
    memset(s_stat, 0, sizeof s_stat);
    s_findAt = 0;
    s_findStale = 1;
}

static const char *const kSk[7] = { "PAS", "SHO", "HEA", "TAC", "CON", "SPD", "FIN" };

static const char *stats_text(void)     /* SKILLS: HEA 6+ SPD 5+ */
{
    static char t[48];
    const int32_t n = stats_set();
    if (!n)
        return "ANY SKILLS";
    if (n > 4) {
        snprintf(t, sizeof t, "SKILLS: %d CHOSEN", (int)n);
        return t;
    }
    size_t at = 0;
    for (int32_t k = 0; k < 7; k++)
        if (s_stat[k])
            at += (size_t)snprintf(t + at, sizeof t - at, "%s%s %d+", at ? "  " : "", kSk[k], (int)s_stat[k]);
    return t;
}

static void find_init(void)
{
    static char t[F_ALL][48], row[FN_ROWS][28];
    const char *v[F_ALL] = { s_findName[0] ? s_findName : "ANY", kPosText[s_filter[F_POS]], kAgeText[s_filter[F_AGE]], kNowText[s_filter[F_NOW]],
                             price_text(s_filter[F_PRICE]), kWhoText[s_filter[F_WHO]],
                             s_filter[F_FROM] < 0 ? "ANYWHERE" : country_name(s_filter[F_FROM]),
                             s_filter[F_NAT] < 0 ? "ANY NATION" : nation_name(s_filter[F_NAT]), kSortText[s_filter[F_SORT]], stats_text() };
    static const char *const head[F_ALL] = { "NAME: ", "", "", "", "", "SHOW: ", "PLAYS: ", "FROM: ", "", "" };
    if (s_findStale)
        find_make();
    for (int32_t f = 0; f < F_ALL; f++) {
        const int32_t set = f == F_NAME ? s_findName[0] != 0 : f == F_FROM || f == F_NAT ? s_filter[f] >= 0 : f == F_STATS ? stats_set() != 0 : s_filter[f] != 0;
        snprintf(t[f], sizeof t[f], "%s%s", (f == F_FROM || f == F_NAT) && !set ? "" : head[f], v[f]);
        ModApi_MenuText(FN_FILTER + f, t[f]);
        ModApi_MenuColour(FN_FILTER + f, set ? 14 : 8);
        ModApi_MenuVisible(FN_FILTER + f, !s_shortOnly);
    }
    static char list[28];
    snprintf(list, sizeof list, "SHORTLIST (%d)", (int)s_shorts);
    ModApi_MenuText(0, s_shortOnly ? "YOUR SHORTLIST" : "PLAYER SEARCH");
    ModApi_MenuText(FN_SHORT, s_shortOnly ? "BACK TO SEARCH" : list);
    ModApi_MenuColour(FN_SHORT, s_shortOnly ? 13 : 5);
    ModApi_MenuVisible(FN_CLEAR, !s_shortOnly);
    const int32_t n = clamp(s_finds - s_findAt, 0, FN_ROWS), bank = _newBalance > 0 ? _newBalance / 1000 : 0;
    for (int32_t i = 0; i < FN_ROWS; i++) {
        ModApi_MenuVisible(FN_ROW + i, i < n);
        if (i >= n)
            continue;
        const LcPoolRef *r = &s_find[s_findAt + i];
        const PlayerFile *p = &s_club[r->club].pl[r->at].p;
        name_fit(row[i], sizeof row[i], p, 108);
        ModApi_MenuText(FN_ROW + i, row[i]);
        ModApi_MenuColour(FN_ROW + i, short_at(p) >= 0 ? 5 : value_of(p) > bank ? 7 : 13);
        look(FN_ROW + i, p, value_of(p) > bank, short_at(p) >= 0);
        ModApi_MenuNav(FN_ROW + i, i ? FN_ROW + i - 1 : s_shortOnly ? FN_SHORT : FN_FILTER + F_SORT, i + 1 < n ? FN_ROW + i + 1 : FN_EXIT);
    }
    ModApi_MenuNav4(FN_FILTER + F_SORT, -1, FN_FILTER + F_STATS, FN_FILTER + F_FROM, n ? FN_ROW : FN_EXIT);
    ModApi_MenuNav4(FN_FILTER + F_STATS, FN_FILTER + F_SORT, -1, FN_FILTER + F_NAT, n ? FN_ROW : FN_EXIT);
    ModApi_MenuVisible(FN_PREV, s_findAt > 0);
    ModApi_MenuVisible(FN_NEXT, s_findAt + FN_ROWS < s_finds);
    const int32_t up = n ? FN_ROW + n - 1 : s_shortOnly ? FN_SHORT : FN_FILTER + F_SORT;
    ModApi_MenuNav4(FN_SHORT, -1, -1, -1, !s_shortOnly ? FN_FILTER + F_POS : n ? FN_ROW : FN_EXIT);
    for (int32_t f = 0; f < 2; f++)
        ModApi_MenuNav4(FN_FILTER + f, f ? FN_FILTER : -1, f ? -1 : FN_FILTER + 1, FN_SHORT, FN_FILTER + f + 2);
    ModApi_MenuNav4(FN_PREV, -1, s_findAt + FN_ROWS < s_finds ? FN_NEXT : FN_CLEAR, up, -1);
    ModApi_MenuNav4(FN_NEXT, FN_PREV, FN_CLEAR, up, -1);
    ModApi_MenuNav4(FN_CLEAR, s_findAt + FN_ROWS < s_finds ? FN_NEXT : FN_PREV, FN_EXIT, up, -1);
    ModApi_MenuNav4(FN_EXIT, !s_shortOnly ? FN_CLEAR : s_findAt + FN_ROWS < s_finds ? FN_NEXT : s_findAt > 0 ? FN_PREV : -1, -1, up, -1);
    if (s_shortOnly) {
        ModApi_MenuNav4(FN_PREV, -1, s_findAt + FN_ROWS < s_finds ? FN_NEXT : FN_EXIT, up, -1);
        ModApi_MenuNav4(FN_NEXT, s_findAt > 0 ? FN_PREV : -1, FN_EXIT, up, -1);
    }
    const int32_t cur = ModApi_MenuCurrentEntry();
    if (cur >= FN_ROW + n && cur < FN_ROW + FN_ROWS)
        ModApi_MenuSelect(n ? FN_ROW + n - 1 : s_shortOnly ? FN_SHORT : FN_FILTER);
    else if (cur == FN_NEXT && s_findAt + FN_ROWS >= s_finds)
        ModApi_MenuSelect(s_findAt > 0 ? FN_PREV : FN_EXIT);
    else if (cur == FN_PREV && s_findAt == 0)
        ModApi_MenuSelect(s_finds > FN_ROWS ? FN_NEXT : FN_EXIT);
}

static void find_draw(void)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    int32_t x = 0, y = 0;
    char t[64], m[24];
    ModApi_MenuEntryRect(FN_ROW, &x, &y, NULL, NULL);
    int32_t skill = s_filter[F_SORT] - SORT_SKILL;
    for (int32_t k = 0; k < 7 && skill < 0; k++)        /* (the first one asked for) */
        if (s_stat[k])
            skill = k;
    const int32_t home = World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    if (s_shortOnly)
        snprintf(t, sizeof t, "%d %s", (int)s_finds, s_finds == 1 ? "PLAYER" : "PLAYERS");
    else
        snprintf(t, sizeof t, "%d FOUND", (int)s_finds);
    ModApi_DrawText(x + 2, y - 9, YELLOW, t, 1);
    if (s_finds) {
        ModApi_DrawText(x + 116, y - 9, WHITE, "POS", 1);
        ModApi_DrawText(x + 138, y - 9, WHITE, "AGE", 1);
        ModApi_DrawText(x + 159, y - 9, WHITE, "NOW", 1);
        if (skill >= 0)
            ModApi_DrawText(x + 180, y - 9, WHITE, kSk[skill], 1);
        ModApi_DrawText(x + 200, y - 9, WHITE, "VALUE", 1);
        ModApi_DrawText(x + 231, y - 9, WHITE, " CLUB", 1);
    } else {
        const char *k = s_shortOnly ? "YOUR SHORTLIST IS EMPTY: ADD PLAYERS FROM THEIR CARDS." : "NOBODY LIKE THAT. TRY FEWER FILTERS.";
        ModApi_DrawText(x + 152 - ModApi_TextWidth(k, 1) / 2, y + 40, WHITE, k, 1);
    }
    for (int32_t i = 0; i < FN_ROWS && s_findAt + i < s_finds; i++) {
        const LcPoolRef *r = &s_find[s_findAt + i];
        const LcClub *c = &s_club[r->club];
        const LcPlayer *l = &c->pl[r->at];
        const int32_t ry = y + i * FN_STEP + 2;
        ModApi_DrawText(x + 116, ry, WHITE, kPos[position(&l->p)], 1);
        snprintf(t, sizeof t, "%d", (int)l->age);
        ModApi_DrawText(x + 138, ry, WHITE, t, 1);
        snprintf(t, sizeof t, "%d", (int)(uint8_t)l->p.price);
        ModApi_DrawText(x + 159, ry, YELLOW, t, 1);
        if (skill >= 0) {
            snprintf(t, sizeof t, "%d", (int)skill_of(&l->p, skill));
            ModApi_DrawText(x + 184, ry, YELLOW, t, 1);
        }
        ModApi_DrawText(x + 200, ry, WHITE, money(m, sizeof m, value_of(&l->p)), 1);
        snprintf(t, sizeof t, "%.16s", (const char *)c->name);
        for (size_t len = strlen(t); len > 3 && ModApi_TextWidth(t, 1) > 76; )
            t[--len] = 0;
        ModApi_DrawText(x + 231, ry, country_of(c) == home ? WHITE : GREEN, t, 1);
    }
}

static void find_again(void) { find_init(); DrawMenu(); }
static void find_prev(void) { s_findAt = s_findAt > FN_ROWS ? s_findAt - FN_ROWS : 0; find_again(); }
static void find_next(void) { if (s_findAt + FN_ROWS < s_finds) s_findAt += FN_ROWS; find_again(); }

static void find_filter(void)
{
    const int32_t f = ModApi_MenuCurrentEntry() - FN_FILTER;
    if (f < 0 || f >= F_ALL)
        return;
    if (f == F_STATS)
        ModApi_ShowMenu(SLUG "/statsMenu");
    else if (f == F_NAME) {
        static char typed[24];
        snprintf(typed, sizeof typed, "%s", s_findName);
        if (ModApi_MenuInputText(FN_FILTER, typed, 16)) {
            int32_t k = 0;
            for (int32_t i = 0; typed[i]; i++)
                s_findName[k++] = (char)(typed[i] >= 'a' && typed[i] <= 'z' ? typed[i] - 32 : typed[i]);
            while (k > 0 && s_findName[k - 1] == ' ')
                k--;
            s_findName[k] = 0;
            s_findAt = 0;
            s_findStale = 1;
        }
    } else {
        pick_make(f);
        ModApi_ShowMenu(SLUG "/pickMenu");
    }
    find_again();
}

static void find_shorts(void)
{
    s_shortOnly = !s_shortOnly;
    s_findAt = 0;
    s_findStale = 1;
    find_again();
}

static void find_clear_all(void) { find_clear(); find_again(); }

/* ---- SKILLS: the least of each ---- */

static void stats_init(void)
{
    static char t[7][16];
    for (int32_t k = 0; k < 7; k++) {
        if (s_stat[k])
            snprintf(t[k], sizeof t[k], "AT LEAST %d", (int)s_stat[k]);
        else
            snprintf(t[k], sizeof t[k], "ANY");
        ModApi_MenuText(ST_PICK + k, t[k]);
        ModApi_MenuColour(ST_PICK + k, s_stat[k] ? 14 : 8);
    }
}

static void stats_draw(void)
{
    static const char *const kName[7] = { "PASSING", "SHOOTING", "HEADING", "TACKLING", "CONTROL", "SPEED", "FINISHING" };
    char t[64];
    int32_t x = 0, y = 0;
    if (s_findStale)
        find_make();
    for (int32_t k = 0; k < 7; k++) {
        ModApi_MenuEntryRect(ST_PICK + k, &x, &y, NULL, NULL);
        ModApi_DrawText(x - 72, y + 4, s_stat[k] ? YELLOW : WHITE, kName[k], 1);
    }
    snprintf(t, sizeof t, "%d %s", (int)s_finds, s_finds == 1 ? "PLAYER" : "PLAYERS");
    const int32_t mid = _menuEntries[0].x + _menuEntries[0].dwWidth / 2;
    ModApi_DrawText(mid - ModApi_TextWidth(t, 1) / 2, y + 22, YELLOW, t, 1);
    const char *k = stats_set() ? "GOALKEEPERS HAVE NO SKILLS, SO THEY ARE LEFT OUT." : "CLICK ANY TO SET THE LEAST YOU WANT, 1 TO 7.";
    ModApi_DrawText(mid - ModApi_TextWidth(k, 1) / 2, y + 34, WHITE, k, 1);
}

static void stats_changed(void)
{
    s_findAt = 0;
    s_findStale = 1;
    stats_init();
    DrawMenu();
}

static void stats_pick(void)            /* ANY, AT LEAST */
{
    const int32_t k = ModApi_MenuCurrentEntry() - ST_PICK;
    if (k < 0 || k > 6)
        return;
    if (s_stat[k])
        s_statWas[k] = s_stat[k], s_stat[k] = 0;
    else
        s_stat[k] = s_statWas[k] ? s_statWas[k] : 4;
    stats_changed();
}

static void stats_less(void)
{
    const int32_t k = ModApi_MenuCurrentEntry() - ST_LESS;
    if (k < 0 || k > 6 || !s_stat[k])
        return;
    s_stat[k]--;
    stats_changed();
}

static void stats_more(void)
{
    const int32_t k = ModApi_MenuCurrentEntry() - ST_MORE;
    if (k < 0 || k > 6 || s_stat[k] >= 7)
        return;
    s_stat[k]++;
    stats_changed();
}

static void stats_clear(void) { memset(s_stat, 0, sizeof s_stat); stats_changed(); }

static void find_pick(void)
{
    const int32_t i = ModApi_MenuCurrentEntry() - FN_ROW;
    if (i < 0 || s_findAt + i >= s_finds)
        return;
    s_cards = 0;
    for (int32_t k = 0; k < FN_ROWS && s_findAt + k < s_finds; k++) {
        const LcPoolRef *r = &s_find[s_findAt + k];
        s_card[s_cards++] = (LcRow){ s_club[r->club].pl[r->at].p, id_of(&s_club[r->club]), r->at, 0 };
    }
    s_shown = i;
    ModApi_ShowMenu(SLUG "/cardMenu");
    if (s_shortOnly)
        s_findStale = 1;
    find_again();
}

static void search_open(void)
{
    const uint16_t lent = green_lent();
    static int32_t first = 1;
    if (first)
        find_clear();
    first = 0;
    s_shortOnly = 0;
    s_findAt = 0;
    s_findStale = 1;                    /* (the world moves on) */
    ModApi_ShowMenu(SLUG "/searchMenu");
    green_back(lent);
}

int32_t LivingCareer_SearchOn(void) { return on() && !_isNationalSelector; }

/* ---- the card's BID and SHORTLIST ---- */

static void card_bid(void)
{
    extern int32_t  Career_MayBuy(void);
    extern void     ShowPlayerOfferMenuForPlayer(uint16_t teamNumber, uint16_t playerOrdinal);
    extern uint16_t _transferCompleted;
    if (s_shown >= s_cards || s_card[s_shown].own || _isNationalSelector)
        return;
    const LcRow row = s_card[s_shown];
    for (int32_t i = 0; i < s_loans; i++)
        if (same_man(&s_loan[i].l.p, &row.p)) {
            say_ok("TRANSFERS", "HE IS YOURS, ON LOAN THERE.");
            return;
        }
    /* (borrowed a moment ago, his club has him in its list till the main screen: bought too, he was in the squad twice) */
    for (int32_t k = 0; k < _careerNumPlayers; k++)
        if (_currentMatchPlayers[k] < OWN && same_man(own_player(_currentMatchPlayers[k]), &row.p)) {
            say_ok("TRANSFERS", LivingCareer_Borrowed(own_player(_currentMatchPlayers[k])) ? "HE IS WITH YOU ALREADY, ON LOAN." : "YOU HAVE HIM ALREADY.");
            return;
        }
    const int32_t place = nat_place(row.team, &row.p);
    if (place < 0) {
        say_ok("TRANSFERS", "HIS CLUB IS NOT SELLING HIM NOW.");
        return;
    }
    if (!Career_MayBuy())
        return;
    fprintf(stderr, "[living] bid for %.22s of %04x place %d\n", (const char *)row.p.playerName, (unsigned)row.team, (int)place);
    ShowPlayerOfferMenuForPlayer(row.team, (uint16_t)place);
    if (_transferCompleted) {
        short_off(&row.p);
        s_findStale = 1;
        char t[120];
        snprintf(t, sizeof t, "%.22s HAS SIGNED FOR YOU.", (const char *)row.p.playerName);
        say_ok("TRANSFERS", t);
        SetExitMenuFlag();
    }
}

static void card_short(void)
{
    if (s_shown >= s_cards || s_card[s_shown].own)
        return;
    const int32_t k = short_at(&s_card[s_shown].p);
    if (k >= 0)
        s_short[k] = s_short[--s_shorts];
    else if (s_shorts < SHORTS)
        s_short[s_shorts++] = man_hash(&s_card[s_shown].p);
    else {
        say_ok("SHORTLIST", "40 PLAYERS ARE THE MOST.");
        return;
    }
    card_init_menu();
    DrawMenu();
}

static void nations_open(void);
/* The main screen's buttons. */
typedef struct { int8_t i, col, row, colour, left, right, up, down; } HubButton;
static void hub_lay(const HubButton *k, int32_t n)
{
    for (; n > 0; n--, k++) {
        hub_put(k->i, k->col, k->row, k->colour);
        ModApi_MenuNav4(k->i, k->left, k->right, k->up, k->down);
    }
}

/* A national team manager's: the same three columns, with PLAYER POOL and NATIONS (where the world has them). */
static void hub_national(void)
{
    static const HubButton with[] = {
        { 7, 0, 0, -1, -1, 10, 0, 8 },       { 10, 1, 0, -1, 7, H_FIXTURES, -1, 4 },     { H_FIXTURES, 2, 0, 5, 10, -1, -1, H_LOANS },
        { 8, 0, 1, 14, -1, 4, 7, H_WORLD },  { 4, 1, 1, -1, 8, H_LOANS, 10, 12 },        { H_LOANS, 2, 1, 14, 4, -1, H_FIXTURES, H_NEWS },
        { H_WORLD, 0, 2, 8, -1, 12, 8, 11 }, { 12, 1, 2, 4, H_WORLD, H_NEWS, 4, 5 },     { H_NEWS, 2, 2, 13, 12, -1, H_LOANS, 9 },
        { 11, 0, 3, 5, -1, 5, H_WORLD, -1 }, { 5, 1, 3, -1, 11, 9, 12, -1 },             { 9, 2, 3, 10, 5, -1, H_NEWS, -1 },
    }, without[] = {
        { 7, 0, 0, -1, -1, 10, 0, 8 },       { 10, 1, 0, -1, 7, H_FIXTURES, -1, 4 },     { H_FIXTURES, 2, 0, 5, 10, -1, -1, H_LOANS },
        { 8, 0, 1, 14, -1, 4, 7, 11 },       { 4, 1, 1, -1, 8, H_LOANS, 10, 12 },        { H_LOANS, 2, 1, 14, 4, -1, H_FIXTURES, H_NEWS },
        { 11, 0, 2, 5, -1, 12, 8, 5 },       { 12, 1, 2, 4, 11, H_NEWS, 4, 5 },          { H_NEWS, 2, 2, 13, 12, -1, H_LOANS, 9 },
        { 5, 0, 3, -1, -1, 9, 11, -1 },      { 9, 2, 3, 10, 5, -1, H_NEWS, -1 },
    };
    _menuEntries[H_LOANS].fg = (uintptr_t)"PLAYER POOL";
    _menuEntries[H_LOANS].onSelect = pool_open;
    if (Nations_On()) {
        _menuEntries[H_WORLD].fg = (uintptr_t)"NATIONS";
        _menuEntries[H_WORLD].onSelect = nations_open;
        hub_lay(with, (int32_t)(sizeof with / sizeof with[0]));
    } else
        hub_lay(without, (int32_t)(sizeof without / sizeof without[0]));
}

static void name_button(int32_t below);
void LivingCareer_HubInit(void)
{
    extern uint16_t _gameListY, _contestEntryHeight;
    if (((const Menu *)_currentMenu)->numEntries <= H_LOANS)
        return;
    MenuEntry *list = &_menuEntries[18];
    const int32_t top = _menuEntries[0].y;
    if (s_fixtures) {
        for (int32_t i = 4; i <= 15; i++)
            _menuEntries[i].isInvisible = i != 9;
        list->dwHeight = 152;
        _menuEntries[17].y = (uint16_t)(list->y + 154);
        _menuEntries[9].y = (uint16_t)(list->y + 168);
        _menuEntries[9].onSelect = fixtures_exit;
        ModApi_MenuNav4(16, -1, 9, -1, 17);
        ModApi_MenuNav4(17, -1, 9, 16, 9);
        ModApi_MenuNav4(9, 17, -1, 17, -1);
        _contestEntryHeight = (uint16_t)(list->dwHeight - 4);
        ModApi_MenuSelect(17);
        return;
    }
    if (on())
        name_button(7);
    if (!LivingCareer_Hub())
        return;
    list->y = (uint16_t)(top + 28);
    list->dwHeight = 52;
    _gameListY = (uint16_t)(list->y + 2);
    _contestEntryHeight = (uint16_t)(list->dwHeight - 2);
    _menuEntries[16].isInvisible = _menuEntries[17].isInvisible = 1;
    static const HubButton k[] = {
        { 7, 0, 0, -1, -1, 10, 0, 8 },           { 10, 1, 0, -1, 7, H_FIXTURES, -1, H_SQUAD },
        { H_FIXTURES, 2, 0, 5, 10, -1, -1, H_YOUTH },
        { 8, 0, 1, 14, -1, H_SQUAD, 7, 4 },       { H_SQUAD, 1, 1, 14, 8, H_YOUTH, 10, H_WORLD },
        { H_YOUTH, 2, 1, 14, H_SQUAD, -1, H_FIXTURES, H_NEWS },
        { 4, 0, 2, -1, -1, H_WORLD, 8, 11 },      { H_WORLD, 1, 2, 8, 4, H_NEWS, H_SQUAD, 12 },
        { H_NEWS, 2, 2, 13, H_WORLD, -1, H_YOUTH, 6 },
        { 11, 0, 3, 5, -1, 12, 4, 5 },            { 12, 1, 3, 4, 11, 6, H_WORLD, H_LOANS },
        { 6, 2, 3, 8, 12, -1, H_NEWS, 9 },
        { 5, 0, 4, -1, -1, H_LOANS, 11, 9 },      { H_LOANS, 1, 4, 11, 5, 9, 12, -1 },
        { 9, 2, 4, 10, H_LOANS, -1, 6, -1 },
    };
    _menuEntries[H_FIXTURES].fg = (uintptr_t)"FIXTURES";
    if (_isNationalSelector)
        hub_national();
    else {
        hub_lay(k, (int32_t)(sizeof k / sizeof k[0]));
        _menuEntries[H_SQUAD].fg = (uintptr_t)"FULL SQUAD";
        _menuEntries[H_YOUTH].fg = (uintptr_t)"YOUTH TEAM";
        _menuEntries[H_WORLD].fg = (uintptr_t)"WORLD TRANSFERS";
        _menuEntries[H_LOANS].fg = (uintptr_t)"LOANS";
    }
    news_button();
    MenuEntry *st = &_menuEntries[H_STATUS];
    st->x = list->x;
    st->y = (uint16_t)(top + 18);
    st->dwWidth = list->dwWidth;
    st->dwHeight = 8;
    st->bgColor = list->bgColor;
    st->background = list->background;
    st->onSelect = 0;
    st->beforeDraw = status_draw;
    st->isInvisible = 0;
}

/* ---- INTERNATIONALS (internationals.c): the ranking, the qualifying groups, the finals, the winners ---- */

static void nations_init(void)
{
    for (int32_t i = 0; i < 4; i++)
        ModApi_MenuColour(X_TAB + i, i == Nations_PageNow() ? 14 : 8);
    ModApi_MenuVisible(X_PREV, Nations_PageMore(-1));
    ModApi_MenuVisible(X_NEXT, Nations_PageMore(1));
    if (_menuEntries[ModApi_MenuCurrentEntry()].isInvisible)
        ModApi_MenuSelect(X_EXIT);
}

static void nations_draw(void)
{
    int32_t x = 0, y = 0;
    ModApi_MenuEntryRect(X_TAB, &x, &y, NULL, NULL);
    Nations_PageDraw(x, y + 18);
}

static void nations_turn(int32_t by) { Nations_PageTurn(by); nations_init(); DrawMenu(); }
static void nations_prev(void) { nations_turn(-1); }
static void nations_next(void) { nations_turn(1); }
static void nations_tab(void) { Nations_PageTab(ModApi_MenuCurrentEntry() - X_TAB); nations_init(); DrawMenu(); }

static void nations_open(void)
{
    const uint16_t lent = green_lent();
    Nations_PageOpen();
    ModApi_ShowMenu(SLUG "/nationsMenu");
    green_back(lent);
}

void LivingCareer_Say(int32_t good, const char *text) { feed(good ? FEED_GOOD : FEED_MOVE, "%s", text); }

int32_t LivingCareer_Nation(uint16_t team, char name[18])
{
    const LcClub *c = club_at(team >> 8, team & 255);
    if (!c)
        return 0;
    if (name)
        snprintf(name, 18, "%.17s", (const char *)c->name);
    int32_t sum = 0, n = 0;
    for (int32_t i = 0; i < 16; i++)
        if (here(&c->pl[i].p))
            sum += (uint8_t)c->pl[i].p.price, n++;
    return n ? clamp((sum * 5 + n / 2) / n, 1, 255) : 1;
}

int32_t LivingCareer_FindNation(int32_t file, const char *name)
{
    for (int32_t o = 0; o < 64; o++) {
        const LcClub *c = club_at(file, o);
        if (c && !strncmp((const char *)c->name, name, 17) && strlen(name) <= 17)
            return o;
    }
    return -1;
}


/* ---- THE MANAGER'S NAME, AND WHO WANTS HIM ---------------------------------------------------------------
 *
 * Every club has a standing, 0 .. 1000, by the place of its eleven among the world's clubs (the first few far above
 * the rest, whatever the world). The manager has a reputation on the same scale. It starts at his first club's
 * standing; a season moves it (trophies by what they are worth, his place in the league against the one expected),
 * the higher it is the less; the sack, or leaving a club in debt or going down, costs him. Offers come from clubs
 * near his reputation: now and then in a good season, at a season's end, and -- sacked, or having resigned -- always
 * at least one. He takes a job at a season's end, as ever. Its own random numbers, from the career's seed. */

enum { R_LEVELS = 6, REP_LEGEND = 870 };
static const int16_t kRepFrom[R_LEVELS] = { 0, 150, 330, 520, 700, REP_LEGEND };
static const char *const kRepName[R_LEVELS] = { "UNKNOWN", "PROMISING", "RESPECTED", "TOP CLASS", "WORLD CLASS", "LEGEND" };

typedef struct { int32_t club, eleven, standing; uint16_t id; uint8_t country, b; } LcSeat;
static LcSeat *s_seat;                  /* the clubs a manager may have, the best first */
static int32_t s_seats;

static int32_t rep_level(int32_t rep)
{
    int32_t l = 0;
    while (l + 1 < R_LEVELS && rep >= kRepFrom[l + 1])
        l++;
    return l;
}

static int seat_cmp(const void *a, const void *b)
{
    const LcSeat *x = (const LcSeat *)a, *y = (const LcSeat *)b;
    return x->eleven != y->eleven ? (x->eleven < y->eleven ? 1 : -1) : x->club - y->club;
}

/* Finer than a whole price: the sum of its eleven's. */
static int32_t eleven_sum(const LcClub *c)
{
    int32_t sum = 0;
    for (int32_t i = 0; i < 11; i++)
        sum += (uint8_t)c->pl[c->order[i]].p.price;
    return sum;
}

static int32_t has_league(int32_t file)
{
    extern void *_competitionsTable[];
    void **entry = file >= 0 && file < NATIONAL_FIRST + 120 ? (void **)_competitionsTable[file] : NULL;
    return entry && (intptr_t)entry != -1 && entry[0] && (intptr_t)entry[0] != -1;
}

static void seats_make(void)
{
    free(s_seat);
    s_seat = (LcSeat *)malloc(((size_t)s_clubs + 1) * sizeof *s_seat);
    s_seats = 0;
    for (int32_t i = 0; s_seat && i < s_clubs; i++) {
        const LcClub *c = &s_club[i];
        if (c->file >= NATIONAL_FIRST || no_country(c->file) || !has_league(c->file) || !here(&c->pl[0].p))
            continue;
        const uint16_t id = (uint16_t)(c->file << 8 | c->ordinal);
        if (club_of(id) == c)
            s_seat[s_seats++] = (LcSeat){ i, eleven_sum(c), 0, id, country_of(c), 0 };
    }
    for (int32_t i = 0; i < s_seats; i++) {             /* (nobody leaves a club for a B team) */
        const uint16_t b = BTeam_Of(s_seat[i].id);
        for (int32_t k = 0; b != 0xFFFF && k < s_seats; k++)
            if (s_seat[k].id == b)
                s_seat[k].b = 1;
    }
    if (!s_seats)
        return;
    qsort(s_seat, (size_t)s_seats, sizeof *s_seat, seat_cmp);
    const double all = log(1.0 + s_seats);
    for (int32_t i = 0, first = 0; i < s_seats; i++) {  /* (level elevens: the same standing) */
        if (i && s_seat[i].eleven != s_seat[i - 1].eleven)
            first = i;
        s_seat[i].standing = clamp((int32_t)(1000.0 * (1.0 - log(1.0 + first) / all)), 1, 1000);
    }
}

static void seats_free(void) { free(s_seat); s_seat = NULL; s_seats = 0; }

static const LcSeat *seat_of(uint16_t id)
{
    for (int32_t i = 0; i < s_seats; i++)
        if (s_seat[i].id == id)
            return &s_seat[i];
    return NULL;
}

/* A national team: by its eleven among the national teams, a little below the clubs' scale. */
static int32_t nation_standing(uint16_t id)
{
    const LcClub *me = club_of(id);
    int32_t better = 0, n = 0;
    if (!me)
        return 300;
    for (int32_t i = 0; i < s_clubs; i++)
        if (is_national(s_club[i].file) && here(&s_club[i].pl[0].p)) {
            n++;
            better += eleven_sum(&s_club[i]) > eleven_sum(me);
        }
    return n ? 200 + 650 * (n - better) / n : 300;
}

static int32_t own_standing(void)
{
    const LcSeat *s = _isNationalSelector ? NULL : seat_of(_selTeamNumber);
    return _isNationalSelector ? nation_standing(_selTeamNumber) : s ? s->standing : 250;
}

/* A league's: the mean of its best three clubs. */
static int32_t league_standing(int32_t country)
{
    int32_t sum = 0, n = 0;
    for (int32_t i = 0; i < s_seats && n < 3; i++)
        if (s_seat[i].country == country) {
            sum += s_seat[i].standing;
            n++;
        }
    return n ? sum / n : 0;
}

static int32_t trophies(uint32_t flags)     /* (SeasonInformations.trophyFlags; an invitation tournament is none) */
{
    int32_t n = 0;
    for (int32_t i = 0; i < 9; i++)
        n += (flags >> i) & 1;
    return n;
}

/* His reputation, the first time it is asked for. A career from before beta 15 has its trophies counted. The seats made. */
static void jobs_ready(void)
{
    if (s_j.rep)
        return;
    int32_t past = 0;
    for (int32_t i = 0; i < (int32_t)_currentSeasonShowing && i < 250; i++)
        past += trophies(((const SeasonInformations *)_seasonInformationsArray)[i].trophyFlags);
    int32_t st = own_standing();
    const LcSeat *me = _isNationalSelector ? NULL : seat_of(_selTeamNumber);
    if (me && st >= 200 && st < 345) {                  /* (one of its country's three biggest clubs: a name, in a small league too) */
        int32_t better = 0;
        for (int32_t i = 0; i < s_seats; i++)
            better += s_seat[i].country == me->country && s_seat[i].standing > st;
        st = better < 3 ? 345 : st;
    }
    s_j.rep = clamp(st + past * 25, 20, 560 + clamp(past * 15, 0, 280));
    s_j.level = rep_level(s_j.rep);
    s_j.seasons = _currentSeasonShowing;
    s_j.honours = past;
    s_j.left = 0xFFFF;
    fprintf(stderr, "[living] reputation: %d (%s) at the start, %d trophies before\n", (int)s_j.rep, kRepName[s_j.level], (int)past);
}

static void jobs_open(void)
{
    if (!s_seats)
        seats_make();
    jobs_ready();
}

static const char *rep_word(void) { return kRepName[rep_level(s_j.rep)]; }

static void rep_moves(int32_t by, const char *why)
{
    const int32_t was = s_j.rep;
    if (by > 0)                                         /* (the higher, the harder) */
        by = by * (1150 - s_j.rep) / 1000;
    s_j.rep = clamp(s_j.rep + by, 20, 1000);
    if (s_j.rep >= REP_LEGEND && (s_j.seasons < 10 || s_j.honours < 8))
        s_j.rep = was > REP_LEGEND - 1 ? was : REP_LEGEND - 1;      /* (years of winning, not one good one) */
    const int32_t now = rep_level(s_j.rep);
    fprintf(stderr, "[living] reputation: %d -> %d (%s), %s\n", (int)was, (int)s_j.rep, kRepName[now], why);
    if (now == s_j.level)
        return;
    static const char *const up[R_LEVELS] = { "", "PEOPLE IN THE GAME ARE STARTING TO NOTICE YOU.", "YOU ARE NOW A RESPECTED MANAGER.",
        "YOU ARE NOW SEEN AS A TOP CLASS MANAGER.", "YOU ARE NOW SEEN AS ONE OF THE BEST MANAGERS IN THE WORLD.",
        "YOU ARE A LEGEND OF THE GAME." };
    if (now > s_j.level)
        feed(FEED_GOOD, "%s YOUR REPUTATION: %s.", up[now], kRepName[now]);
    else
        feed(FEED_BOARD_BAD, "YOUR REPUTATION HAS FALLEN TO %s.", kRepName[now]);
    s_j.level = now;
}

static int32_t league_rank(int32_t *n)
{
    *n = _primaryCompetitionBuf.tourn.header.numTeams;
    if (_isNationalSelector || _primaryCompetitionBuf.tourn.header.competitionType != 0 || *n < 2)
        return -1;
    for (int32_t i = 0; i < *n; i++)
        if (BE_READ_U16(&((DIYCompetitionEx *)&_primaryCompetitionBuf)->matchData.league.leagueTeamIds[i]) == _selTeamNumber)
            return FindTeamInDIY(_selTeamNumber, (DIYCompetition *)&_primaryCompetitionBuf);
    return -1;
}

/* (a league's counts: roundComplete up, currentRoundIndex down -- the names are a cup's) */
static int32_t going_down(void)
{
    int32_t n;
    const int32_t at = league_rank(&n), down = _primaryCompetitionBuf.tourn.header.currentRoundIndex;
    return at >= 0 && down > 0 && down < n && at >= n - down && s_matches >= 8;
}

static int32_t in_debt(void) { return LivingCareer_Econ() && _newBalance < 0; }

/* He goes: what he leaves behind. */
static void rep_leaves(int32_t by, const char *why)
{
    if (going_down())
        by -= 40;
    if (in_debt())
        by -= 60;
    if (by)
        rep_moves(by, why);
}

/* A season played to its end. */
static void jobs_judge(void)
{
    const SeasonInformations *si = &((const SeasonInformations *)_seasonInformationsArray)[_currentSeasonShowing];
    if (s_j.done == s_year)
        return;
    s_j.done = s_year;
    s_j.seasons++;
    const uint32_t won = si->trophyFlags;
    const int32_t home = league_standing(World_FileCountry((uint8_t)(_selTeamNumber >> 8))), own = own_standing();
    const int32_t worth_[9] = { 260, 160, 140, 80, 65, 35 + home * 9 / 100, 25, 15 + home * 4 / 100, 10 + home * 2 / 100 };
    int32_t by = 0, n;
    for (int32_t i = 0; i < 9; i++)
        by += (won >> i & 1) ? worth_[i] : 0;
    s_j.honours += trophies(won);
    if (_isNationalSelector) {
        static const int8_t review[5] = { 40, 20, 0, -20, -45 };
        by += _seasonReview < 5 ? review[_seasonReview] : 0;
    } else {
        const int32_t at = league_rank(&n), up = _primaryCompetitionBuf.tourn.header.roundComplete;
        if (at >= 0) {
            by += clamp(((int32_t)_expectedLeagueRankIndex - at) * 100 / (n - 1), -50, 50);
            if (going_down())
                by -= 50;
            else if (_currentDivisionIndex > 0 && at < up)
                by += 30;
        }
    }
    if (!trophies(won) && s_j.rep > 500)
        by -= 8;
    if (s_j.rep > own + 320)                            /* (winning only at home, in a small league) */
        by -= (s_j.rep - own - 320) / 4;
    if (s_j.rep < own - 100 && by > -20)                /* (years at a big club, in its job still) */
        by += 15;
    rep_moves(by, "the season");
}

static uint32_t s_jr;
static int32_t jr(int32_t below)
{
    s_jr = mix(s_jr + 0x9E3779B9u);
    return (int32_t)(s_jr % (uint32_t)below);
}
static void jr_begin(void) { s_jr = mix(s_seed ^ (uint32_t)s_year * 104729u ^ (uint32_t)++s_j.rng * 15485863u); }

static int32_t offers_now(void) { return _numNewJobOffers + _numJobOffers; }

/* His club's great rival: no Rangers man for Celtic, nor the other way (with the mod Derby Days' list). */
static int32_t bitter(const LcSeat *s)
{
    extern int32_t DerbyDays_Great(uint16_t a, const char *nameA, uint16_t b, const char *nameB);
    const LcClub *us = club_of(_selTeamNumber);
    return us && DerbyDays_Great(_selTeamNumber, (const char *)us->name, s->id, (const char *)s_club[s->club].name);
}

/* One club's offer, its standing from lo to hi; 1 when made. */
static int32_t offer_club(int32_t lo, int32_t hi, int32_t want)
{
    const int32_t us = _isNationalSelector ? -1 : World_FileCountry((uint8_t)(_selTeamNumber >> 8));
    const int32_t weigh = us >= 0;
    int32_t sum = 0, pick = -1;
    if (offers_now() >= 5)
        return 0;
    for (int32_t pass = 0; pass < 2; pass++) {
        int32_t at = pass ? jr(sum) : 0;
        for (int32_t i = 0; i < s_seats; i++) {
            const LcSeat *s = &s_seat[i];
            if (s->b || (s->country == us && bitter(s)) || s->standing < lo || s->standing > hi || s->id == _selTeamNumber || s->id == s_j.left ||
                !IsNewJobOffer(s->id) || !IsOldJobOffer(s->id))
                continue;
            /* (home first, then the same part of the world; one near his name before another) */
            const int32_t w = (!weigh ? 4 : s->country == us ? 40 : region_of(s->country) == region_of(us) ? 4 : 1) *
                              (100 - clamp(abs(s->standing - want) / 3, 0, 90));
            if (!pass)
                sum += w;
            else if ((at -= w) < 0) {
                pick = i;
                break;
            }
        }
        if (!sum)
            return 0;
    }
    if (pick < 0)
        return 0;
    const LcSeat *s = &s_seat[pick];
    TeamFileEx t;
    if (!Career_PeekTeam(s->id, &t) || Team_IsOutsideLeague(&t.team)) {
        s_seat[pick].b = 1;                             /* (in no division: not asked again) */
        return offer_club(lo, hi, want);
    }
    AddJobOffer(s->id, CalculateStartingBalance(s->id));
    fprintf(stderr, "[living] job offer: %s (standing %d), his reputation %d\n", (const char *)s_club[s->club].name, (int)s->standing, (int)s_j.rep);
    return 1;
}

/* A nation with the players for a squad in the world's clubs (not a small island's; nor, in 1984, a country to come). */
static int32_t nation_has_players(const LcClub *c)
{
    int32_t keepers = 0, others = 0;
    const uint8_t nat = (uint8_t)c->pl[0].p.nationality;
    const int32_t most = getenv("SWOS_LIVING_TEST_JOBS") ? 300 : 25;    /* (the autopilot looks at the first sixteen of a club alone) */
    for (int32_t i = 0; i < s_clubs && (keepers < 3 || others < most); i++)
        for (int32_t k = 0; !is_national(s_club[i].file) && s_club[i].file < LC_POOL_FILE && k < s_club[i].n; k++)
            if (here(&s_club[i].pl[k].p) && (uint8_t)s_club[i].pl[k].p.nationality == nat)
                position(&s_club[i].pl[k].p) == 0 ? keepers++ : others++;
    return keepers >= 3 && others >= most;
}

/* A nation's: his own a little sooner than another. */
static int32_t offer_nation(void)
{
    uint16_t pick = 0xFFFF;
    int32_t n = 0;
    if (offers_now() >= 5)
        return 0;
    for (int32_t i = 0; i < s_clubs; i++) {
        const LcClub *c = &s_club[i];
        const uint16_t id = (uint16_t)(c->file << 8 | c->ordinal);
        if (!is_national(c->file) || !here(&c->pl[0].p) || id == _selTeamNumber || id == s_j.left ||
            !GetNationalityRecordPtr(id) ||             /* (not one the game lets anybody coach) */
            !IsTeamCodeOkForNationalSelector(c->file) || !IsNewJobOffer(id) || !IsOldJobOffer(id))
            continue;
        const int32_t st = nation_standing(id);
        const int32_t wants = st <= s_j.rep + 20 && st >= s_j.rep - 200, home = id == _lastNationalityCall && s_j.rep >= st - 120 && s_j.rep >= 330;
        if ((!wants && !home) || !nation_has_players(c))
            continue;
        if (home && !jr(3)) {
            pick = id;
            break;
        }
        if (wants && !jr(++n))
            pick = id;
    }
    if (pick == 0xFFFF)
        return 0;
    const int32_t was = offers_now();
    AddJobOffer(pick, 0xFFFFFFFFu);
    return offers_now() > was;
}

static void offers_told(int32_t from)
{
    JobOffers_FillMissingNewOfferTeamNames();
    for (int32_t i = offers_now() - from - 1; i >= 0 && i < _numNewJobOffers; i--) {      /* (the newest first in its list) */
        const JobOffer *o = GetNewJobOfferPtr((uint16_t)i);
        feed(FEED_GOOD, "%.17s WANT YOU AS THEIR MANAGER. SEE JOB OFFERS.", (const char *)o->teamName);
    }
}

static int32_t last_season(void) { return _currentSeasonShowing >= _careerParams.num_seasons - 1; }

/* After a match (Career_MaybeGenerateJobOffer): 1 when offers are made here. */
int32_t LivingCareer_JobsWeek(void)
{
    if (!on() || getenv("SWOS_TEST_NATIONAL_JOB"))
        return 0;
    const int32_t test = getenv("SWOS_LIVING_TEST_OFFER") != NULL;     /* (an offer after every match) */
    if (_youreSacked || _retired || _teamNoOfferAccepted != 0xFFFF || last_season() || _numNewJobOffers || (s_matches < 12 && !test))
        return 1;
    jr_begin();
    if (jr(1000) >= 22 && !test)
        return 1;
    int32_t n;
    const int32_t at = league_rank(&n), from = offers_now();
    if (at >= 0 && at > _expectedLeagueRankIndex + 2 && !test)   /* (not a man in trouble) */
        return 1;
    jobs_open();
    if (jr(6) || !offer_nation())
        offer_club(clamp(s_j.rep - 140, own_standing() - 80, 1000), s_j.rep + 70, s_j.rep + 20);
    offers_told(from);
    seats_free();
    return 1;
}

/* The season is over for him, in the job still (Career_HandleRetirement). */
int32_t LivingCareer_JobsSeason(void)
{
    if (!on() || getenv("SWOS_TEST_NATIONAL_JOB"))
        return 0;
    if (_youreSacked)                   /* (LivingCareer_JobsOut has been) */
        return 1;
    jobs_open();
    jr_begin();
    jobs_judge();
    const char *test = getenv("SWOS_LIVING_TEST_JOBS");     /* ("hop": the golden careers take the first offer every season) */
    const int32_t s_jobsTest = test && !strcmp(test, "hop");
    if (_teamNoOfferAccepted == 0xFFFF && !last_season()) {
        const int32_t from = offers_now(), own = own_standing(), more = s_j.rep > own + 80 ? 25 : 0;
        if (jr(100) < 45 + more || s_jobsTest)
            offer_club(clamp(s_j.rep - 160, own - 80, 1000), s_j.rep + 80, s_j.rep + 20);
        if (jr(100) < 25 + more)
            offer_club(clamp(s_j.rep - 160, own - 80, 1000), s_j.rep + 80, s_j.rep + 20);
        if (jr(100) < 12)
            offer_nation();
        offers_told(from);
        if (s_jobsTest && _numNewJobOffers) {
            const JobOffer o = *GetNewJobOfferPtr(0);
            AcceptJobOffer();
            _exitMenu = 0;
            _teamNoOfferAccepted = o.teamNo;
            _teamFundsAccepted = o.amountOffered;
        }
    }
    seats_free();
    return 1;
}

/* Sacked, or he has resigned (Career_PostMatchUpdate): 1 when his offers are made here -- always one at least. */
int32_t LivingCareer_JobsOut(void)
{
    if (!on() || getenv("SWOS_TEST_NATIONAL_JOB"))
        return 0;
    jobs_open();
    jr_begin();
    if (s_j.resigned)
        rep_leaves(_retired ? 0 : -15, "resigned");
    else
        rep_moves(-30 - s_j.rep / 10, "sacked");
    s_j.done = s_year;
    s_j.left = _selTeamNumber;
    if (!last_season()) {
        const int32_t from = offers_now(), most = from + 2 + jr(2) + (s_j.rep >= 520);
        for (int32_t i = 0; i < 8 && offers_now() < most; i++)
            offer_club(s_j.rep - 130 - 60 * i, s_j.rep + (s_j.rep < 150 ? 70 : 20), s_j.rep - 30 - 40 * i);
        if (s_j.rep >= 330 && jr(100) < 20)
            offer_nation();
        for (int32_t w = 100; w <= 1000 && !offers_now(); w += 100)
            offer_club(s_j.rep - 3 * w, s_j.rep + w, s_j.rep);
        offers_told(from);
    }
    seats_free();
    return 1;
}

/* A season's end with a new job taken (LivingCareer_SeasonOver's start, the old club still his). */
static void jobs_leaving(void)
{
    if (_teamNoOfferAccepted != 0xFFFF && !_youreSacked) {
        jobs_open();
        s_j.left = _selTeamNumber;
        rep_leaves(0, "to another club");
        seats_free();
    }
    s_j.resigned = 0;
}

/* ---- on the screens ---- */

static const char *division_name(const TeamFile *t)
{
    extern void *_competitionsTable[];
    const int32_t country = World_FileCountry(t->countryNumber), div = t->league;
    if (!has_league(country) || div < 0 || div >= LEAGUE_MAX_DIVISIONS)
        return NULL;
    const Competition *c = *(const Competition **)_competitionsTable[country];
    if (c->type != 0)
        return NULL;
    const char *n = ((const CompetitionLeague *)c)->name[2 * div];
    return n && (intptr_t)n != -1 && n[0] ? n : NULL;
}

static const char *nth(char *out, size_t cap, int32_t n)
{
    snprintf(out, cap, "%d%s", (int)n, n % 100 >= 11 && n % 100 <= 13 ? "TH" : n % 10 == 1 ? "ST" : n % 10 == 2 ? "ND" : n % 10 == 3 ? "RD" : "TH");
    return out;
}

typedef struct { int32_t country, league, mine, better, n; uint16_t id; } SeatRank;
static int32_t rank_visit(const TeamFileEx *t, void *ctx)
{
    SeatRank *r = (SeatRank *)ctx;
    if (World_FileCountry(t->team.countryNumber) != r->country || t->team.league != r->league)
        return 0;
    const uint16_t id = (uint16_t)(t->team.countryNumber << 8 | t->team.teamOrdinal);
    const LcClub *c = club_of(id);
    r->n++;
    if (c && id != r->id && eleven_sum(c) > r->mine)
        r->better++;
    return 0;
}

static int32_t offer_kept(void) { extern int16_t _jobOfferOrdinal; return _jobOfferOrdinal < 0; }

/* The letter's lines (GotJobOfferFinish has laid it out): the club's division and place, its money, its best men. */
void LivingCareer_OfferPage(uint16_t team, int32_t funds, int32_t taken)
{
    static char line[4][96];
    const LcClub *c = club_of(team);
    TeamFileEx t;
    if (!on() || !c || taken || !Career_PeekTeam(team, &t))
        return;
    jobs_open();
    memset(line, 0, sizeof line);
    if (funds != -1) {
        char place[16], m[24];
        const char *div = division_name(&t.team);
        if (!div)
            div = t.team.league == 0 ? "TOP DIVISION" : t.team.league == 1 ? "SECOND DIVISION" : t.team.league == 2 ? "THIRD DIVISION" : "LOWER DIVISION";
        const int32_t country = World_FileCountry(t.team.countryNumber);
        int32_t at = -1, n = _primaryCompetitionBuf.tourn.header.numTeams;
        if (!_isNationalSelector && _primaryCompetitionBuf.tourn.header.competitionType == 0)
            for (int32_t i = 0; i < n; i++)
                if (BE_READ_U16(&((DIYCompetitionEx *)&_primaryCompetitionBuf)->matchData.league.leagueTeamIds[i]) == team)
                    at = FindTeamInDIY(team, (DIYCompetition *)&_primaryCompetitionBuf);
        if (at >= 0)
            snprintf(line[0], sizeof line[0], "%s, %s: %s OF %d", country_name(country), div, nth(place, sizeof place, at + 1), (int)n);
        else {
            SeatRank r = { country, t.team.league, eleven_sum(c), 0, 0, team };
            Career_ForEachClub(rank_visit, &r);
            snprintf(line[0], sizeof line[0], r.n > 1 ? "%s, %s: %s%sBEST SQUAD OF %d" : "%s, %s", country_name(country), div,
                     r.better ? nth(place, sizeof place, r.better + 1) : "", r.better ? " " : "", (int)r.n);
        }
        snprintf(line[1], sizeof line[1], "MONEY TO SPEND: %s", money(m, sizeof m, funds / 1000));
    } else
        snprintf(line[0], sizeof line[0], "YOU WOULD LEAVE YOUR CLUB AND PICK THE NATIONAL SQUAD");
    int32_t best[3] = { -1, -1, -1 };
    for (int32_t i = 0; i < c->n; i++) {
        if (!here(&c->pl[i].p))
            continue;
        int32_t k = 3;
        for (; k > 0 && (best[k - 1] < 0 || (uint8_t)c->pl[best[k - 1]].p.price < (uint8_t)c->pl[i].p.price); k--)
            if (k < 3)
                best[k] = best[k - 1];
        if (k < 3)
            best[k] = i;
    }
    for (int32_t k = 0; k < 3; k++)
        if (best[k] >= 0) {
            const char *full = (const char *)c->pl[best[k]].p.playerName, *last = strrchr(full, ' ');
            const size_t at = strlen(line[2]);
            snprintf(line[2] + at, sizeof line[2] - at, "%s%.14s %d", k ? ", " : "BEST: ", last && last[1] ? last + 1 : full, (int)(uint8_t)c->pl[best[k]].p.price);
        }
    if (!_jobOffersFromRetired)
        snprintf(line[3], sizeof line[3], "%s", offer_kept() ? "YOU CAN ACCEPT WHEN THE SEASON IS OVER" :
                 "PRESS CONSIDER TO KEEP IT TILL THE SEASON IS OVER");
    else if (!_youreSacked && (in_debt() || going_down()))
        snprintf(line[3], sizeof line[3], "LEAVING YOUR CLUB %s WILL HURT YOUR NAME", in_debt() ? "IN DEBT" : "LIKE THIS");
    else
        snprintf(line[3], sizeof line[3], "YOUR REPUTATION: %s", rep_word());
    for (int32_t i = 0; i < 4; i++) {
        _menuEntries[4 + i].fg = (uintptr_t)line[i];
        _menuEntries[4 + i].y = (uint16_t)(_menuEntries[3].y + 18 + i * 12);
    }
    seats_free();
}

/* JOB OFFERS: his reputation under the rows. */
void LivingCareer_OffersPage(void)
{
    static char t[48];
    if (!on() || ((const Menu *)_currentMenu)->numEntries <= 18)
        return;
    jobs_open();
    seats_free();
    snprintf(t, sizeof t, "YOUR REPUTATION: %s", rep_word());
    _menuEntries[18].fg = (uintptr_t)t;
    _menuEntries[18].y = (uint16_t)(_menuEntries[12].y - 16);
    _menuEntries[18].isInvisible = 0;
}

static int32_t s_byName;                /* the record opened by his name: RESIGN on it */
static int32_t s_resign;

/* MANAGEMENT RECORD: his reputation; by his name, RESIGN. */
void LivingCareer_RecordPage(void)
{
    static char t[48];
    if (!on() || ((const Menu *)_currentMenu)->numEntries <= 24)
        return;
    jobs_open();
    seats_free();
    snprintf(t, sizeof t, "REPUTATION: %s", rep_word());
    _menuEntries[24].fg = (uintptr_t)t;
    _menuEntries[24].isInvisible = 0;
    static char won[32];
    if (_gamesPlayed) {                                 /* (how many of them won) */
        snprintf(won, sizeof won, "CAREER TOTAL: %d%% WON", (int)(((int32_t)_numWins * 100 + _gamesPlayed / 2) / _gamesPlayed));
        _menuEntries[15].fg = (uintptr_t)won;
    }
    if (((const Menu *)_currentMenu)->numEntries > 25) {
        _menuEntries[25].y = _menuEntries[3].y;
        _menuEntries[25].fg = (uintptr_t)"HONOURS";
        _menuEntries[25].isInvisible = 0;
        ModApi_MenuNav4(3, -1, 25, 2, -1);
    }
    if (s_byName && !_youreSacked && _teamNoOfferAccepted == 0xFFFF && !last_season()) {
        _menuEntries[23].isInvisible = 0;
        _menuEntries[23].fg = (uintptr_t)"RESIGN";
        ModApi_MenuNav4(3, 23, 25, 2, -1);
        ModApi_MenuNav4(23, -1, 3, 2, -1);
    }
}

__attribute__((used, externally_visible))
void LivingCareerResign(void)
{
    static const char *const b[] = { "STAY", "RESIGN" };
    char t[400];
    const int32_t debt = in_debt(), down = going_down();
    snprintf(t, sizeof t, "ARE YOU SURE YOU WANT TO LEAVE?|%s%s%sCLUBS THAT RATE YOU WILL MAKE THEIR OFFERS.|",
             _retired ? "" : "YOUR SEASON ENDS HERE. YOU START AT YOUR NEW CLUB NEXT SEASON.|",
             debt ? "THE CLUB IS IN DEBT: IT WILL HURT YOUR REPUTATION.|" : "",
             down ? "THE CLUB IS IN THE RELEGATION PLACES: IT WILL HURT YOUR REPUTATION.|" : "");
    if (ModApi_ShowDialog("RESIGN", t, b, 2, 0) != 1)
        return;
    s_resign = 1;
    SetExitMenuFlag();
}

/* ---- HONOURS (MANAGEMENT RECORD's button): what every season's record remembers, added up -- the trophies, the
 * clubs, the records. Only read, never kept: it is there for a career begun before it too. ---- */

enum { HON_KINDS = 48, HON_CLUBS = 40, HON_ICONS = 8, HON_PREV = 1, HON_NEXT, HON_EXIT, HON_ICON, HON_TOP = 30, HON_END = 202 };
typedef struct { char name[SEASON_EXTRA_NAME]; int8_t order, sprite; uint8_t country, n; uint64_t in; } HonTrophy;   /* (country: a home one's; in: its seasons' bits) */
typedef struct { uint16_t id; char name[18]; int16_t from, to, games, wins, trophies; } HonClub;
static HonTrophy s_hon[HON_KINDS];
static HonClub s_honClub[HON_CLUBS];
static int32_t s_hons, s_honClubs, s_honPage, s_honPages, s_honBest, s_honBestN, s_honWins, s_honScorer, s_honAbroad;

static const SeasonInformations *season_at(int32_t i) { return &((const SeasonInformations *)_seasonInformationsArray)[i]; }
static int32_t seasons_shown(void) { return _currentSeasonShowing < CAREER_MAX_SEASONS ? _currentSeasonShowing + 1 : CAREER_MAX_SEASONS; }

/* A season's line (0 the league, 1 .. 3 the cups, then the extra ones) won: its trophy's picture (_trophySprites),
 * -1 not won. The league's while it is still played reads as its place: the flags say when it is won. */
static int32_t line_won(const SeasonInformations *s, int32_t i, const char **name, int32_t *order)
{
    extern int32_t SuperCup_RecordKind(const char *line);
    extern int32_t WorldPlayoff_IsTitleLine(uint8_t country, const char *line);
    extern int32_t Career_IsTourName(const uint8_t *name);
    const uint8_t *const line[4] = { s->leagueStrPtr, s->strPtr1, s->strPtr2, s->strPtr3 };
    const int8_t code[4] = { s->comp1Result, s->comp2Result, s->comp3Result, s->comp4Result };
    const SeasonExtraLine *x = i < 4 ? NULL : SeasonExtra_Get(SeasonExtra_Index(s), i - 4);
    const char *ln = i < 4 ? (const char *)line[i] : x ? x->name : NULL;
    const uint32_t f = s->trophyFlags;
    if (!ln || !ln[0] || (i < 4 ? code[i] : x->code) != 1 || !strncmp(ln, "FRIENDL", 7) || !strncmp(ln, "INVITATION", 10) ||
        Career_IsTourName((const uint8_t *)ln))
        return -1;
    *name = ln;
    if (i == 0) {
        for (int32_t b = 0; b < 7; b++)
            if (f >> b & 1 && (b < 2 || b > 4)) {       /* (a national team's finals; a league, the top one or a lower) */
                *order = b < 2 ? b : b == 5 ? 2 : 10;
                return b;
            }
        return -1;
    }
    const int32_t super = SuperCup_RecordKind(ln);
    if (super) {
        *order = super == 1 ? 9 : 8;
        return super == 1 ? 8 : 1;
    }
    if (WorldPlayoff_IsTitleLine(World_FileCountry((uint8_t)(s->clubNo >> 8)), ln)) {
        *order = 2;
        return 5;
    }
    if (i == 1 || i == 2) {
        *order = 5 + i;
        return 6 + i;
    }
    for (int32_t b = 2; b < 5; b++)
        if (f >> b & 1) {
            *order = 1 + b;
            return b;
        }
    *order = 5;
    return 4;
}

static void honours_read(void)
{
    const int32_t n = seasons_shown();
    int32_t bestWins = -1, goals = 0, mostWins = 0;
    s_hons = s_honClubs = s_honBestN = s_honAbroad = 0;
    s_honBest = s_honWins = s_honScorer = -1;
    for (int32_t i = 0; i < n; i++) {
        const SeasonInformations *s = season_at(i);
        int32_t won = 0, order = 0;
        if (!s->clubName[0])
            continue;
        for (int32_t k = 0; k < 4 + SEASON_EXTRA_LINES; k++) {
            const char *name = NULL;
            const int32_t sprite = line_won(s, k, &name, &order);
            int32_t at = 0;
            if (sprite < 0)
                continue;
            won++;
            const uint8_t country = sprite >= 5 ? World_FileCountry((uint8_t)(s->clubNo >> 8)) : 0;   /* (many a country's cup is just CUP) */
            while (at < s_hons && (s_hon[at].country != country || strncmp(s_hon[at].name, name, sizeof s_hon[at].name - 1)))
                at++;
            if (at == HON_KINDS)
                continue;
            HonTrophy *h = &s_hon[at];
            if (at == s_hons) {
                memset(h, 0, sizeof *h);
                snprintf(h->name, sizeof h->name, "%s", name);
                h->order = (int8_t)order;
                h->sprite = (int8_t)sprite;
                h->country = country;
                for (int32_t k2 = 0; k2 < s_hons; k2++)
                    s_honAbroad |= country && s_hon[k2].country && s_hon[k2].country != country;
                s_hons++;
            }
            h->n++;
            h->in |= 1ull << i;
        }
        HonClub *c = s_honClubs ? &s_honClub[s_honClubs - 1] : NULL;
        if (!c || c->id != s->clubNo) {
            if (s_honClubs == HON_CLUBS)
                continue;
            c = &s_honClub[s_honClubs++];
            memset(c, 0, sizeof *c);
            c->id = s->clubNo;
            c->from = (int16_t)i;
            snprintf(c->name, sizeof c->name, "%.17s", (const char *)s->clubName);
        }
        c->to = (int16_t)i;
        c->games = (int16_t)(c->games + s->totalGames);
        c->wins = (int16_t)(c->wins + s->totalWins);
        c->trophies = (int16_t)(c->trophies + won);
        if (won && (won > s_honBestN || (won == s_honBestN && s->totalWins > bestWins))) {
            s_honBest = i;
            s_honBestN = won;
            bestWins = s->totalWins;
        }
        if (s->totalWins > mostWins) {
            s_honWins = i;
            mostWins = s->totalWins;
        }
        if (s->bestScorerName[0] && s->bestScorerNumGoals > goals) {
            s_honScorer = i;
            goals = s->bestScorerNumGoals;
        }
    }
    for (int32_t i = 1; i < s_hons; i++)                /* (the greatest first; of a kind, the one won more) */
        for (int32_t k = i; k > 0 && (s_hon[k].order < s_hon[k - 1].order || (s_hon[k].order == s_hon[k - 1].order && s_hon[k].n > s_hon[k - 1].n)); k--) {
            const HonTrophy h = s_hon[k];
            s_hon[k] = s_hon[k - 1];
            s_hon[k - 1] = h;
        }
}

static void season_word(int32_t i, char out[8])
{
    const int32_t y = World_FirstYear() + i;
    snprintf(out, 8, "%02d/%02d", (int)(y % 100), (int)((y + 1) % 100));
}

/* The page, line by line. `draw` 0: only where the trophies' pictures stand and how many pages there are. */
static int32_t s_honAt, s_honY, s_honIcons, s_honX0, s_honY0;      /* (X0, Y0: where the menu's own 0, 0 is) */
static int32_t honours_room(int32_t high)               /* the next lines' top, -1 on another page */
{
    if (s_honY + high > HON_END) {
        s_honAt++;
        s_honY = HON_TOP;
    }
    const int32_t y = s_honY;
    s_honY += high;
    return s_honAt == s_honPage ? y : -1;
}

static void hon_text(int32_t x, int32_t y, int32_t colour, const char *t) { ModApi_DrawText(s_honX0 + x, s_honY0 + y, colour, t, 1); }
static void hon_right(int32_t x, int32_t y, int32_t colour, const char *t) { hon_text(x - ModApi_TextWidth(t, 1), y, colour, t); }

static void honours_lay(int32_t draw)
{
    enum { ACROSS = 8 };
    char t[96], a[8], b[8];
    int32_t y;
    s_honAt = s_honIcons = 0;
    s_honY = HON_TOP;
    y = honours_room(s_hons ? 11 : 20);
    if (draw && y >= 0) {
        hon_text(0, y, YELLOW, "TROPHIES");
        if (!s_hons)
            hon_text(0, y + 9, WHITE, "NONE YET");
    }
    for (int32_t i = 0; i < s_hons; i++) {
        const HonTrophy *h = &s_hon[i];
        y = honours_room(10 + 8 * ((h->n + ACROSS - 1) / ACROSS) + 3);
        if (y < 0)
            continue;
        if (!draw) {
            if (s_honIcons < HON_ICONS) {
                MenuEntry *e = &_menuEntries[HON_ICON + s_honIcons++];
                e->fgWord = _trophySprites[h->sprite];
                e->y = (uint16_t)(s_honY0 + y + 1);
                e->isInvisible = 0;
            }
            continue;
        }
        const char *land = h->country && s_honAbroad ? (const char *)_countriesTable[h->country] : NULL;
        snprintf(t, sizeof t, "%.31s (%.24s)", h->name, land ? land + 1 : "");
        if (!land || ModApi_TextWidth(t, 1) > 250)
            snprintf(t, sizeof t, "%.31s", h->name);
        hon_text(26, y, WHITE, t);
        snprintf(t, sizeof t, "X%d", h->n);
        hon_right(304, y, YELLOW, t);
        int32_t k = 0;
        for (int32_t s = 0; s < CAREER_MAX_SEASONS; s++)
            if (h->in >> s & 1) {
                season_word(s, a);
                hon_text(26 + k % ACROSS * 34, y + 9 + k / ACROSS * 8, 13, a);
                k++;
            }
    }
    y = honours_room(6);
    y = honours_room(19);
    if (draw && y >= 0) {
        hon_text(0, y, YELLOW, "CLUBS");
        hon_text(120, y, YELLOW, "SEASONS");
        hon_right(240, y, YELLOW, "TROPHIES");
        hon_right(304, y, YELLOW, "WON");
    }
    s_honY -= 8;
    for (int32_t i = 0; i < s_honClubs; i++) {
        const HonClub *c = &s_honClub[i];
        y = honours_room(8);
        if (!draw || y < 0)
            continue;
        season_word(c->from, a);
        season_word(c->to, b);
        hon_text(0, y, i == s_honClubs - 1 ? GREEN : WHITE, c->name);
        snprintf(t, sizeof t, c->from == c->to ? "%s" : "%s - %s", a, b);
        hon_text(120, y, WHITE, t);
        snprintf(t, sizeof t, c->trophies ? "%d" : "-", c->trophies);
        hon_right(240, y, WHITE, t);
        snprintf(t, sizeof t, c->games ? "%d%%" : "-", c->games ? (c->wins * 100 + c->games / 2) / c->games : 0);
        hon_right(304, y, WHITE, t);
    }
    y = honours_room(6);
    y = honours_room(37);
    if (draw && y >= 0) {
        hon_text(0, y, YELLOW, "RECORDS");
        static const char *const kWhat[3] = { "BEST SEASON", "MOST WINS", "TOP SCORER" };
        const int32_t in[3] = { s_honBest, s_honWins, s_honScorer };
        for (int32_t i = 0; i < 3; i++) {
            hon_text(0, y + 11 + i * 8, WHITE, kWhat[i]);
            if (in[i] < 0) {
                hon_text(120, y + 11 + i * 8, WHITE, "-");
                continue;
            }
            const SeasonInformations *s = season_at(in[i]);
            season_word(in[i], a);
            if (i == 0)
                snprintf(t, sizeof t, "%d TROPH%s", (int)s_honBestN, s_honBestN == 1 ? "Y" : "IES");
            else if (i == 1)
                snprintf(t, sizeof t, "%d OF %d", s->totalWins, s->totalGames);
            else
                snprintf(t, sizeof t, "%.22s %d", !strcmp((const char *)s->bestScorerName, "SEVERAL") ? "SEVERAL PLAYERS" : (const char *)s->bestScorerName,
                         s->bestScorerNumGoals);
            hon_text(120, y + 11 + i * 8, WHITE, t);
            hon_right(304, y + 11 + i * 8, 13, a);
        }
    }
    s_honPages = s_honAt + 1;
}

static void honours_init(void)
{
    ModApi_MenuEntryRect(HON_PREV, &s_honX0, &s_honY0, NULL, NULL);
    s_honY0 -= 206;                                     /* (PREVIOUS: at 0, 206 of the page) */
    for (int32_t i = 0; i < HON_ICONS; i++)
        _menuEntries[HON_ICON + i].isInvisible = 1;
    honours_lay(0);
    ModApi_MenuVisible(HON_PREV, s_honPage > 0);
    ModApi_MenuVisible(HON_NEXT, s_honPage + 1 < s_honPages);
    if (_menuEntries[ModApi_MenuCurrentEntry()].isInvisible)
        ModApi_MenuSelect(HON_EXIT);
}

static void honours_draw(void)
{
    char t[80];
    const int32_t l = rep_level(s_j.rep);
    if (l + 1 < R_LEVELS)
        snprintf(t, sizeof t, "REPUTATION: %s, %d%% OF THE WAY TO %s", kRepName[l],
                 (int)((s_j.rep - kRepFrom[l]) * 100 / (kRepFrom[l + 1] - kRepFrom[l])), kRepName[l + 1]);
    else
        snprintf(t, sizeof t, "REPUTATION: %s", kRepName[l]);
    hon_text(152 - ModApi_TextWidth(t, 1) / 2, 18, WHITE, t);
    honours_lay(1);
}

static void honours_turn(int32_t by)
{
    s_honPage = clamp(s_honPage + by, 0, s_honPages - 1);
    honours_init();
    DrawMenu();
}
static void honours_prev(void) { honours_turn(-1); }
static void honours_next(void) { honours_turn(1); }

__attribute__((used, externally_visible))
void LivingCareerHonours(void)
{
    const uint16_t season = _currentSeasonNumber;
    honours_read();
    s_honPage = 0;
    const uint16_t lent = green_lent();
    ModApi_ShowMenu(SLUG "/honoursMenu");
    green_back(lent);
    ManagementRecordInit();                             /* (the record behind it, made anew) */
    _currentSeasonNumber = season;
    DrawMenu();
}

/* He goes: the rest as for a sacked man, but for what is said of it. */
static void resign_now(void)
{
    extern void Career_PostMatchUpdate(void);
    SeasonInformations *si = &((SeasonInformations *)_seasonInformationsArray)[_currentSeasonShowing];
    fprintf(stderr, "[living] he resigns\n");
    s_j.resigned = 1;
    _youreSacked = 1;
    if (_retired)
        LivingCareer_JobsOut();
    else
        Career_PostMatchUpdate();
    si->managerStatus = 1;
}

/* SWOS_LIVING_TEST_JOBS=<n>: the golden careers' manager resigns after n matches, every season. */
static int32_t jobs_test(void)
{
    extern uint8_t _contestMenu[];
    static int32_t n = -1;
    if (n < 0)
        n = getenv("SWOS_LIVING_TEST_JOBS") ? atoi(getenv("SWOS_LIVING_TEST_JOBS")) : 0;
    if (!n || s_matches < n || _youreSacked || _retired || last_season())
        return 0;
    resign_now();
    ActivateMenu(_contestMenu);
    return 1;
}

static void name_open(void)
{
    extern void ManagementRecordMenu(void);
    extern uint8_t _contestMenu[];
    s_byName = 1;
    s_resign = 0;
    ManagementRecordMenu();
    s_byName = 0;
    if (s_resign) {
        s_resign = 0;
        resign_now();
        ActivateMenu(_contestMenu);
    }
}

/* His name, top left of the main screen and of the one at a season's end: a button. */
static void name_button(int32_t below)
{
    MenuEntry *e = &_menuEntries[0];
    e->onSelect = name_open;
    e->controlMask = _menuEntries[below].controlMask;
    ModApi_MenuColour(0, 8);
    ModApi_MenuNav4(0, -1, -1, -1, below);
    _menuEntries[below].upEntry = 0;
}

void LivingCareer_CareerOverPage(void)
{
    if (on())
        name_button(4);
}

static const ModHandler kHandlers[] = {
    { "honoursInit", honours_init }, { "honoursDraw", honours_draw }, { "honoursPrev", honours_prev }, { "honoursNext", honours_next },
    { "nationsInit", nations_init }, { "nationsDraw", nations_draw }, { "nationsPrev", nations_prev },
    { "nationsNext", nations_next }, { "nationsTab", nations_tab }, { "nationsOpen", nations_open },
    { "cardInit", card_init_menu }, { "cardDraw", card_draw }, { "cardPrev", card_prev }, { "cardNext", card_next },
    { "cardLoan", card_loan }, { "budgetDraw", budget_draw }, { "newsInit", newspage_init }, { "newsDraw", newspage_draw }, { "newsTab", news_tab },
    { "newsPrev", news_prev }, { "newsNext", news_next },
    { "searchInit", find_init }, { "searchDraw", find_draw }, { "searchPick", find_pick }, { "searchFilter", find_filter },
    { "searchClear", find_clear_all }, { "searchShorts", find_shorts }, { "statsInit", stats_init }, { "statsDraw", stats_draw }, { "statsPick", stats_pick },
    { "statsLess", stats_less }, { "statsMore", stats_more }, { "statsClear", stats_clear },
    { "searchPrev", find_prev }, { "searchNext", find_next }, { "pickInit", pick_init }, { "pickTake", pick_take },
    { "pickPrev", pick_prev }, { "pickNext", pick_next }, { "cardBid", card_bid }, { "cardShort", card_short },
    { "poolInit", pool_init }, { "poolDraw", pool_draw }, { "poolShow", pool_show }, { "poolSort", pool_sort }, { "poolPrev", pool_prev },
    { "poolNext", pool_next }, { "poolPick", pool_pick }, { "poolAuto", pool_auto }, { "ladLoan", lad_loan }, { "loansInit", loans_init }, { "loansDraw", loans_draw }, { "loansPick", loans_pick },
    { "loansView", loans_view }, { "loansBorrow", loans_borrow }, { "borrowInit", borrow_init }, { "borrowDraw", borrow_draw },
    { "borrowPick", borrow_pick }, { "borrowShow", borrow_show },
    { "worldInit", world_init }, { "worldDraw", world_draw }, { "worldPrev", world_prev }, { "worldNext", world_next },
    { "worldView", world_view },
    { "allInit", all_init }, { "allDraw", all_draw }, { "allPick", all_pick },
    { "youthInit", youth_init }, { "youthDraw", youth_draw }, { "youthPick", youth_pick },
    { "ladInit", lad_init }, { "ladDraw", lad_draw }, { "ladPrev", lad_prev }, { "ladNext", lad_next },
    { "ladUp", lad_up }, { "ladOut", lad_out },
};
static void card_init(void)
{
    ModApi_RegisterHandlers(SLUG, kHandlers, (int32_t)(sizeof kHandlers / sizeof kHandlers[0]));
    ModApi_AddEntry(MODPOINT_TRANSFER_MARKET, SLUG, "player search", search_open);
}

/* ---- a computer team's injured man is replaced (the ai_injury_subs tweak, bench_subs.c), and it is said ---- */

enum { SUBS_SAID = 6, SUB_SHOWN = 3500 };
static char     s_subText[SUBS_SAID][2][64];    /* (one after the other: two men may go off at once) */
static int32_t  s_subN;
static uint32_t s_subAt;                        /* the first's time on the picture; 0: not yet */

void LivingCareer_AiSub(const char *team, const char *on, const char *off)
{
    if (s_subN == SUBS_SAID)
        return;
    snprintf(s_subText[s_subN][0], sizeof s_subText[0][0], "%.17s SUBSTITUTION", team);
    snprintf(s_subText[s_subN][1], sizeof s_subText[0][1], "%.15s ON FOR THE INJURED %.15s", on, off);
    s_subN++;
}

static void subs_set(void)
{
    s_subN = 0;
    s_subAt = 0;
    ModApi_SetTweak(SLUG, "ai_injury_subs", ModApi_SettingInt(SLUG, "ai_subs", 1));
}

static void subs_drawn(void)
{
    int32_t w, h;
    if (!s_subN || ModApi_InReplay())
        return;
    const uint32_t now = ModApi_Ticks() | 1u;
    if (!s_subAt)
        s_subAt = now;
    if (now - s_subAt > SUB_SHOWN) {
        memmove(s_subText, s_subText + 1, sizeof s_subText - sizeof s_subText[0]);
        s_subN--;
        s_subAt = s_subN ? now : 0;
        if (!s_subN)
            return;
    }
    if (TvGraphics_Notice(s_subText[0][0], s_subText[0][1]))
        return;
    ModApi_ScreenSize(&w, &h);
    for (int32_t i = 0; i < 2; i++)
        ModApi_DrawText((w - ModApi_TextWidth(s_subText[0][i], 1)) / 2, 34 + i * 9, WHITE, s_subText[0][i], 1);
}

/* Every club's players of overall `floor` and more, for the Star Players mod (src/mod_star.c; SuperSWOS beta 19): the
 * career's as they are now, the manager's own among them. 0 when the career does not live (its caller asks the game). */
int32_t LivingCareer_EachPlayer(int32_t floor, void (*each)(const PlayerFile *p, const char *club, void *ctx), void *ctx)
{
    if (!on())
        return 0;
    for (int32_t c = 0; c < s_clubs; c++) {
        const LcClub *k = &s_club[c];
        const int32_t own = !_isNationalSelector && k == club_of(_selTeamNumber);
        if (is_national(k->file))
            continue;
        for (int32_t i = 0; i < (own ? (int32_t)_careerNumPlayers : (int32_t)k->n); i++) {
            const int32_t slot = own ? _currentMatchPlayers[i] : i;
            if (own && slot >= OWN)
                continue;
            const PlayerFile *p = own ? own_player(slot) : &k->pl[i].p;
            if (here(p) && (uint8_t)p->price >= floor && (own || !own_now(p)))
                each(p, (const char *)k->name, ctx);
        }
    }
    return 1;
}

/* The same as the world's files have them: a match outside a career. */
void LivingCareer_EachFilePlayer(int32_t floor, void (*each)(const PlayerFile *p, const char *club, void *ctx), void *ctx)
{
    uint8_t    *buf = (uint8_t *)malloc(2 + 256 * sizeof(TeamFileEx));
    PlayerFile *ex = (PlayerFile *)malloc(256 * SQX_MAX * sizeof *ex);
    uint8_t     counts[256];
    for (int32_t file = 0; buf && ex && file < 200; file++) {
        if (no_country(file) || is_national(file))
            continue;
        const int32_t n = DataJson_LoadTeamFileForCountry(file, buf, 256);
        if (n <= 0)
            continue;
        if (DataJson_LoadFileExtras(file, NULL, ex, counts, 256, SQX_MAX) < 0)
            memset(counts, 0, sizeof counts);
        const TeamFileEx *t = (const TeamFileEx *)(buf + 2);
        for (int32_t i = 0; i < n; i++)
            for (int32_t k = 0; k < 16 + counts[i]; k++) {
                const PlayerFile *p = k < 16 ? &t[i].players[k] : &ex[i * SQX_MAX + k - 16];
                if (here(p) && (uint8_t)p->price >= floor)
                    each(p, (const char *)t[i].team.teamName, ctx);
            }
    }
    free(buf);
    free(ex);
}

/* A squad screen: each man's overall (his price index, as on his card), between his nation and his goals. */
static void squad_drawn(void)
{
    extern void SquadInit(void);
    if ((uintptr_t)((const Menu *)_currentMenu)->onInit != (uintptr_t)SquadInit)
        return;
    const int32_t left = _menuEntries[46].x, all = s_sqWide && !ModApi_SquadGoalsView() && !_menuEntries[14].isInvisible,
                  nation = !s_sqWide && !ModApi_SquadGoalsView(), y0 = _menuEntries[14].y;
    int32_t ages = 0, ours = 0;
#define MIDDLE(at_, y_, text_) ModApi_DrawText(left + (at_) - ModApi_TextWidth(text_, 1) / 2, y_, WHITE, text_, 1)
    for (int32_t i = 0; i < ROWS; i++) {
        if (row_of(&_menuEntries[ROW_FIRST + i]) != i)
            continue;
        const int32_t y = _menuEntries[ROW_FIRST + i].y + 1;
        const LcRow *r = &s_row[i];
        const LcPlayer *l = r->own ? NULL : seek(r->team, &r->p);
        const LcOwn *o = r->own ? own_at(r->slot) : NULL;
        const int32_t age = o ? o->age : l ? l->age : 0;
        char t[24];
        if (age) {
            snprintf(t, sizeof t, "%d", (int)age);
            MIDDLE(SQ_AGE, y, t);
            ages = 1;
        }
        if (!all && !nation)
            continue;
        snprintf(t, sizeof t, "%d", (int)(uint8_t)r->p.price);
        MIDDLE(SQ_OVR, y, t);
        if (!all)
            continue;
        if (o) {                                /* (starts, and from the bench) */
            ours = 1;
            snprintf(t, sizeof t, o->subs ? "%d (%d)" : "%d", (int)o->starts, (int)o->subs);
            MIDDLE(SQ_APPS, y, t);
        }
    }
    if (ages)
        MIDDLE(SQ_AGE, y0, "AGE");
    if (all || nation)
        MIDDLE(SQ_OVR, y0, "OVR");
    if (ours)
        MIDDLE(SQ_APPS, y0, "APPS");
#undef MIDDLE
}

/* PLAY MATCH hidden: why, where the button was (SuperSWOS beta 17). */
static void why_drawn(void)
{
    extern void PlayMatchMenuInit(void);
    extern const char *PlayMatch_WhyNot(void);
    const char *why;
    if ((uintptr_t)((const Menu *)_currentMenu)->onInit != (uintptr_t)PlayMatchMenuInit || !(why = PlayMatch_WhyNot()))
        return;
    int32_t x = 0, y = 0, w = 0, h = 0;
    ModApi_MenuEntryRect(9, &x, &y, &w, &h);
    if (w <= 0)
        return;
    char a[40], b[40];
    const char *bar = strchr(why, '|');
    snprintf(a, sizeof a, "%.*s", bar ? (int)(bar - why) : (int)strlen(why), why);
    snprintf(b, sizeof b, "%s", bar ? bar + 1 : "");
    const int32_t mid = x + w / 2;
    ModApi_DrawText(mid - ModApi_TextWidth(a, 1) / 2, y + h / 2 - 6, 15, a, 1);
    ModApi_DrawText(mid - ModApi_TextWidth(b, 1) / 2, y + h / 2 + 1, 15, b, 1);
}

/* A season's end: how to be through it at once. */
static void season_end_drawn(void)
{
    extern uint16_t _seasonUpdateInProgress;
    extern int32_t SeasonEnd_Skipping(void);
    static const char t[] = "PRESS FIRE OR SPACE TO SKIP";
    if (on()) {
        squad_drawn();
        why_drawn();
    }
    if (on() && _seasonUpdateInProgress && !SeasonEnd_Skipping())
        ModApi_DrawText((304 - ModApi_TextWidth(t, 1)) / 2, 4, 15, t, 1);
}

static void mod_init(void)
{
    card_init();
    subs_set();
}

const ModDef ModDef_livingcareer = {
    .slug = SLUG,
    .matchStart = subs_set,
    .matchDrawn = subs_drawn,
    .menuDrawn = season_end_drawn,
    .careerNew = career_new,
    .careerBeforeContinue = before_continue,
    .careerSave = career_save,
    .careerLoad = career_load,
    .playerRowDrawn = row_drawn,
    .playerMoved = player_moved,
    .init = mod_init,
};

#else
int32_t LivingCareer_Borrowed(const PlayerFile *p) { (void)p; return 0; }
const ModDef ModDef_livingcareer = { .slug = "livingcareer" };
__attribute__((used, externally_visible)) void LivingCareerYouthButton(void) {}
__attribute__((used, externally_visible)) void LivingCareerResign(void) {}
__attribute__((used, externally_visible)) void LivingCareerHonours(void) {}
__attribute__((used, externally_visible)) void LivingCareerSquadButton(void) {}
__attribute__((used, externally_visible)) void LivingCareerFixtures(void) {}
__attribute__((used, externally_visible)) void LivingCareerNews(void) {}
__attribute__((used, externally_visible)) void LivingCareerWorld(void) {}
__attribute__((used, externally_visible)) void LivingCareerLoans(void) {}
__attribute__((used, externally_visible)) void LivingCareerBudget(void) {}
#endif
