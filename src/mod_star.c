/*
 * mod_star.c -- Star Players (SuperSWOS, bin/mods/starplayers): a gold star over the world's ten best players when they
 * have the ball. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * Who: the ten highest overalls (a player's price index, the squad screen's OVR) of every club in the world, and whoever
 * equals the tenth. Asked again at each kick-off, never a list of names: in a career that lives a player who fades drops
 * out and the next one is in. Outside a career, the world's files.
 *
 * Drawing only: nothing here is seen by the match, and it draws no random numbers.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "world_edit.h"
#include "mods.h"
#include "game_types.h"
#include "play_match_menu.h"
#include "world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "starplayers"

extern uint16_t _gameType, _currentGameTick;
extern Sprite  **_team1SpritesTable, **_team2SpritesTable;
extern TeamGame *_topTeamPtr, *_bottomTeamPtr;
extern TeamGame _topTeamInGame, _bottomTeamInGame;
extern TeamGeneralInfo _topTeamData, _bottomTeamData;
extern Sprite _team1CurPlayerNumSprite, _team2CurPlayerNumSprite;
extern const PlayerFile *LongBench_Man(const TeamGame *tg, const PlayerInfo *pi);
extern int32_t Career_ForEachClub(int32_t (*each)(const TeamFileEx *club, void *ctx), void *ctx);
extern int32_t LivingCareer_EachPlayer(int32_t floor, void (*each)(const PlayerFile *, const char *, void *), void *ctx);
extern void    LivingCareer_EachFilePlayer(int32_t floor, void (*each)(const PlayerFile *, const char *, void *), void *ctx);

enum { TOP = 10, MANY = 4096, STARS = 32 };
typedef struct { char name[23], club[17]; uint8_t price, pos, nat; } Star;

/* ---- who ---- */

typedef struct { Star *all; int32_t n, floor; } Gather;
static Star    s_star[STARS];
static int32_t s_stars;

static void gather(const PlayerFile *p, const char *club, void *ctx)
{
    Gather *g = (Gather *)ctx;
    const uint8_t pos = (uint8_t)((p->positionAndFace & PF_POSITION_MASK) >> 5);
    if (g->n == MANY)
        return;
    for (int32_t i = 0; i < g->n; i++)          /* (lent out, he is in two squads) */
        if (g->all[i].pos == pos && g->all[i].nat == (uint8_t)p->nationality && strncmp(g->all[i].name, (const char *)p->playerName, 23) == 0)
            return;
    Star *s = &g->all[g->n++];
    memset(s, 0, sizeof *s);
    memcpy(s->name, p->playerName, sizeof s->name);
    memcpy(s->club, club, 16);
    s->price = (uint8_t)p->price;
    s->pos = pos;
    s->nat = (uint8_t)p->nationality;
}

/* Another man of a star's name (RONALDO): his club, where the name is not the star's. (A national team's is the star.) */
static struct { char name[23], club[17]; } s_other[64];
static int32_t s_others;
static void namesakes(const PlayerFile *p, const char *club, void *ctx)
{
    (void)ctx;
    for (int32_t i = 0; i < s_stars; i++)
        if (s_star[i].name[0] == (char)p->playerName[0] && strncmp(s_star[i].name, (const char *)p->playerName, 23) == 0 &&
            (s_star[i].pos != (uint8_t)((p->positionAndFace & PF_POSITION_MASK) >> 5) || s_star[i].nat != (uint8_t)p->nationality ||
             s_star[i].price != (uint8_t)p->price) && strncmp(s_star[i].club, club, 16) != 0 && s_others < 64) {
            memset(&s_other[s_others], 0, sizeof s_other[0]);
            memcpy(s_other[s_others].name, s_star[i].name, 23);
            memcpy(s_other[s_others++].club, club, 16);
        }
}

typedef struct { int32_t floor; void (*each)(const PlayerFile *, const char *, void *); void *ctx; } ClubWalk;
static int32_t club_walk(const TeamFileEx *t, void *ctx)
{
    const ClubWalk *w = (const ClubWalk *)ctx;
    for (int32_t i = 0; i < 16; i++)
        if (t->players[i].playerName[0] && (uint8_t)t->players[i].playerName[0] != 0xFF && (uint8_t)t->players[i].price >= w->floor)
            w->each(&t->players[i], (const char *)t->team.teamName, w->ctx);
    return 0;
}

/* The files' players, read once and kept: a world is 1,500 clubs and half a second's reading, and it was read twice, a
 * second into a friendly (1.2 test 9: the match stood still). */
typedef struct { PlayerFile p; char club[17]; } Kept;
static Kept    *s_kept;
static int32_t  s_keptN, s_keptRoom;
static char     s_keptWorld[16];
static uint32_t s_keptKey;                      /* (EDIT WORLD's changes) */
static void keep(const PlayerFile *p, const char *club, void *ctx)
{
    (void)ctx;
    if (s_keptN == s_keptRoom) {
        Kept *more = (Kept *)realloc(s_kept, (size_t)(s_keptRoom + 8192) * sizeof *more);
        if (!more)
            return;
        s_kept = more;
        s_keptRoom += 8192;
    }
    Kept *k = &s_kept[s_keptN++];
    k->p = *p;
    memcpy(k->club, club, 16);
    k->club[16] = 0;
}
static void each_filed(int32_t floor, void (*each)(const PlayerFile *, const char *, void *), void *ctx)
{
    if (!s_keptN || strcmp(s_keptWorld, World_Tag()) != 0 || s_keptKey != WorldEdit_Key()) {
        const uint32_t from = ModApi_Ticks();
        s_keptN = 0;
        LivingCareer_EachFilePlayer(0, keep, NULL);
        snprintf(s_keptWorld, sizeof s_keptWorld, "%s", World_Tag());
        s_keptKey = WorldEdit_Key();
        fprintf(stderr, "[stars] %d players read (%u ms)\n", (int)s_keptN, (unsigned)(ModApi_Ticks() - from));
    }
    for (int32_t i = 0; i < s_keptN; i++)
        if ((uint8_t)s_kept[i].p.price >= floor)
            each(&s_kept[i].p, s_kept[i].club, ctx);
}

static void each_player(int32_t floor, void (*each)(const PlayerFile *, const char *, void *), void *ctx)
{
    if (_gameType != GAME_TYPE_CAREER)
        each_filed(floor, each, ctx);
    else if (!LivingCareer_EachPlayer(floor, each, ctx)) {
        ClubWalk w = { floor, each, ctx };
        Career_ForEachClub(club_walk, &w);
    }
}

static int star_cmp(const void *a, const void *b)
{
    const Star *x = (const Star *)a, *y = (const Star *)b;
    return x->price != y->price ? (int)y->price - (int)x->price : strncmp(x->name, y->name, sizeof x->name);
}

static void stars_find(void)
{
    static char world[16];                      /* the files' (they do not change): read once */
    static Star filed[STARS];
    static int32_t files;
    const int32_t career = _gameType == GAME_TYPE_CAREER;
    static uint32_t key;                        /* (EDIT WORLD's changes) */
    if (!career && files && strcmp(world, World_Tag()) == 0 && key == WorldEdit_Key()) {
        memcpy(s_star, filed, sizeof s_star);
        s_stars = files;
        return;
    }
    Gather g = { (Star *)malloc(MANY * sizeof(Star)), 0, 0 };
    s_stars = 0;
    if (!g.all)
        return;
    for (int32_t floor = 38; floor >= 0; floor -= 19) {
        g.n = 0;
        each_player(floor, gather, &g);
        if (g.n >= TOP)
            break;
    }
    qsort(g.all, (size_t)g.n, sizeof(Star), star_cmp);
    while (s_stars < g.n && s_stars < STARS && (s_stars < TOP || g.all[s_stars].price == g.all[TOP - 1].price)) {
        s_star[s_stars] = g.all[s_stars];
        s_stars++;
    }
    free(g.all);
    s_others = 0;
    each_player(0, namesakes, NULL);
    if (!career) {
        snprintf(world, sizeof world, "%s", World_Tag());
        key = WorldEdit_Key();
        memcpy(filed, s_star, sizeof filed);
        files = s_stars;
    } else
        files = 0;                              /* (s_other is the career's now) */
}

/* The career's news (living_career.c stars_scan). */
int32_t StarPlayers_Names(char (*name)[23], int32_t max)
{
    int32_t n = 0;
    memset(name, 0, (size_t)max * 23);
    stars_find();
    for (; n < s_stars && n < max; n++)
        memcpy(name[n], s_star[n].name, 23);
    return n;
}

/* ---- the match ---- */

static uint8_t s_is[2][11];             /* [team 1, team 2][his place on the pitch] */
static int16_t s_whose[2][11];          /* whose it was found for (his place in the club's file, and 1): a substitute takes the place, not the star */
static int32_t s_known;
static const Sprite *s_holder;          /* on the ball last */
static uint16_t s_heldAt;
static struct { int16_t x, y; } s_at[4];
static int32_t s_ats;

static void match_start(void)
{
    s_known = 0;
    s_holder = NULL;
    s_ats = 0;
    if (_gameType != GAME_TYPE_CAREER)
        stars_find();                           /* (the files read before the match is shown, not a second into it) */
}

static int32_t star_of(const TeamGame *t, const PlayerFile *p)
{
    if (getenv("SWOS_STAR_TEST"))
        return 1;
    for (int32_t i = 0; i < s_others; i++)
        if (strncmp(s_other[i].name, (const char *)p->playerName, 22) == 0 && strncmp(s_other[i].club, (const char *)t->teamName, 16) == 0)
            return 0;
    for (int32_t i = 0; i < s_stars; i++)
        if (strncmp(s_star[i].name, (const char *)p->playerName, 22) == 0)
            return 1;
    return 0;
}

static void teams_read(void)
{
    stars_find();
    fprintf(stderr, "[stars] %d (from %d):", (int)s_stars, s_stars ? s_star[s_stars - 1].price : 0);
    for (int32_t i = 0; i < s_stars; i++)
        fprintf(stderr, " %.23s %d;", s_star[i].name, s_star[i].price);
    fputc('\n', stderr);
    if (getenv("SWOS_STAR_TEST"))
        for (int32_t i = 0; i < 256; i++) {
            uint8_t r, g, b;
            ModApi_PaletteColour((uint8_t)i, &r, &g, &b);
            if (r > 180 && g > 110 && b < 90)
                fprintf(stderr, "[stars] colour %d: %d %d %d\n", (int)i, r, g, b);
        }
    memset(s_whose, 0, sizeof s_whose);
    memset(s_is, 0, sizeof s_is);
    s_known = 1;
}

/* Who is in each place now: the substitutes and the places swapped from the bench come with their own numbers in the club's file. */
static void places_read(void)
{
    for (int32_t t = 0; t < 2; t++) {
        const TeamGame *g = t ? &_bottomTeamInGame : &_topTeamInGame;    /* (_topTeamPtr is the team as it kicked off) */
        for (int32_t i = 0; i < 11; i++) {
            const PlayerInfo *p = &g->players[i];
            if (s_whose[t][i] == p->playerIndex + 1)
                continue;
            const PlayerFile *man = LongBench_Man(g, p);
            s_whose[t][i] = (int16_t)(p->playerIndex + 1);
            s_is[t][i] = (uint8_t)(man && star_of(g, man));
            if (s_is[t][i] && !getenv("SWOS_STAR_TEST"))
                fprintf(stderr, "[stars] in this match: %.22s (%.17s), place %d\n", (const char *)man->playerName, (const char *)g->teamName, (int)i + 1);
        }
    }
}

static void sprites_begin(void)
{
    s_ats = 0;
    if (!ModApi_InMatch() || !_topTeamPtr || !_bottomTeamPtr)
        return;
    if (!s_known)
        teams_read();
    places_read();
    const TeamGeneralInfo *const team[2] = { &_topTeamData, &_bottomTeamData };
    for (int32_t t = 0; t < 2; t++)
        if (team[t]->playerHasBall && team[t]->controlledPlayer) {
            s_holder = team[t]->controlledPlayer;
            s_heldAt = _currentGameTick;
        }
}

/* A player just drawn, his top left at x, y. */
static void player_drawn(const Sprite *sprite, const SpriteGraphics *gfx, int16_t x, int16_t y)
{
    int32_t t = -1, idx = -1;
    if (!s_known || !sprite || !gfx || !_team1SpritesTable || !_team2SpritesTable || s_ats == 4)
        return;
    if (strcmp(ModApi_Setting(SLUG, "show", "on the ball"), "always") != 0 &&
        (sprite != s_holder || (uint16_t)(_currentGameTick - s_heldAt) > 30))   /* (he knocks it on and runs: still his) */
        return;
    for (int32_t i = 0; i < 11 && t < 0; i++) {
        if (_team1SpritesTable[i] == sprite) { t = 0; idx = i; }
        else if (_team2SpritesTable[i] == sprite) { t = 1; idx = i; }
    }
    if (t < 0 || !s_is[t][idx])
        return;
    /* (a player's own man has his shirt number over him: the star goes over that) */
    const Sprite *num = _topTeamData.controlledPlayer == sprite ? &_team1CurPlayerNumSprite :
                        _bottomTeamData.controlledPlayer == sprite ? &_team2CurPlayerNumSprite : NULL;
    const int32_t foot = y + gfx->centerY;
    const int32_t top = num && num->imageIndex >= 0 ? foot - 27 : y - 2;
    s_at[s_ats].x = (int16_t)(x + gfx->centerX);
    s_at[s_ats++].y = (int16_t)(top < y - 2 ? top : y - 2);
}

static int32_t colour_near(int32_t r, int32_t g, int32_t b)
{
    int32_t best = 0, d = 1 << 30;
    for (int32_t i = 0; i < 240; i++) {         /* (240..: the kits') */
        uint8_t pr, pg, pb;
        ModApi_PaletteColour((uint8_t)i, &pr, &pg, &pb);
        const int32_t e = 3 * (pr - r) * (pr - r) + 4 * (pg - g) * (pg - g) + 2 * (pb - b) * (pb - b);
        if (e < d && i != 8 && i != 0) {        /* (0 clear, 8 the shadows') */
            d = e;
            best = i;
        }
    }
    return best;
}

static void stars_drawn(void)
{
    static const char kStar[9][10] = { "....#....", "...#*#...", "####*####", "#*******#", ".#*****#.", "..#***#..", ".#**#**#.", ".#*#.#*#.", ".##...##." };
    int32_t stride, w, h;
    if (!s_ats || !ModApi_InMatch())
        return;
    uint8_t *fb = ModApi_Frame(&stride);
    if (!fb)
        return;
    ModApi_ScreenSize(&w, &h);
    const uint8_t gold = (uint8_t)colour_near(255, 210, 0), dark = (uint8_t)colour_near(0, 0, 0);
    for (int32_t k = 0; k < s_ats; k++)
        for (int32_t y = 0; y < 9; y++)
            for (int32_t x = 0; x < 9; x++) {
                const int32_t px = s_at[k].x - 4 + x, py = s_at[k].y - 9 + y;
                if (kStar[y][x] != '.' && px >= 0 && py >= 0 && px < w && py < h)
                    fb[py * stride + px] = kStar[y][x] == '*' ? gold : dark;
            }
    s_ats = 0;
}

const ModDef ModDef_starplayers = {
    .slug = SLUG,
    .matchStart = match_start,
    .spritesBegin = sprites_begin,
    .playerDrawn = player_drawn,
    .spritesEnd = stars_drawn,
};

#endif /* SWOS_SDL_BUILD */
