/*
 * mod_bigmatches.c -- Big Matches (bin/mods/bigmatches). Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * Before every match: the line-ups screen in TV Menus' style, with each side's flag, place, last five results and top
 * scorer. A big one has the cup and a bar saying what is at stake -- only what is certain from the table or the round.
 * After a final or a title won on the pitch: the team, in the game's own sprites, and its captain with the cup.
 *
 * Only what is seen. The last five results of the clubs met in a career are kept in its save, in this mod's section.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "hd_ground.h"
#include "hd_menus.h"
#include "hd_tv.h"
#include "hd_sprites.h"
#include "big_matches.h"
#include "comp_identity.h"
#include "diy_competition.h"
#include "display.h"
#include "dos_sound.h"
#include "gfx.h"
#include "league_playoffs.h"
#include "menu_look.h"
#include "menu_system.h"
#include "mod_api.h"
#include "player_looks.h"
#include "player_skin.h"
#include "mods.h"
#include "platform_sdl.h"
#include "sfx_ids.h"
#include "text_render.h"
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "bigmatches"
enum { CAREER = 4 };

extern const PlayerFile *LongBench_Man(const TeamGame *tg, const PlayerInfo *pi);
extern DIYCompetitionEx _diyCompetitionStart;
extern TeamGame   _topTeamInGame, _bottomTeamInGame;
extern TeamFile  *_gameTeam1, *_gameTeam2;
extern TeamFileEx _careerTeam;
extern MenuEntry  _menuEntries[];
extern uint16_t   _gameType, _selTeamNumber, _currentSeasonShowing, _isNationalSelector, _hilStarted, _trainingGame;
extern uint16_t   _smallCharsTable[], _bigCharsTable[];
extern uint8_t    _gameName[], _gameRound[];
extern int        _menu_draw_x_offset;
extern uint8_t   *_s_pitchFullPtrs[];
extern uint8_t   *_currentCompetitionPtr, *_secondaryCompetitionPtr, *_tertiaryCompetitionPtr, *_quaternaryCompetitionPtr;
extern int32_t    ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);
extern int32_t    Mods_IsOn(const char *id);
extern int32_t    Mods_IsRig(void);
extern int32_t    NetplayMatch_Enabled(void);
extern int32_t    SuperPitches_At(uint8_t index, int32_t x, int32_t y, uint8_t rgb[3]);
extern int32_t    Night_Now(void);
extern void       AudioSDL_CutsceneSolo(int on);
extern CompetitionSlotBuffer _primaryCompetitionBuf;
extern DIYTournamentState _diyFileBufferCopy;
extern void       Night_Light(int32_t x, int32_t y, uint8_t rgb[3]);
extern const uint8_t *TeamColors_Worn(const TeamGame *team);
extern int32_t    LivingCareer_Seasons(const int8_t *name, int32_t *age);

/* (test: SWOS_TEST_TROPHY=1, a career's match over in seconds and its team champions) */
static int32_t testing(void) { return getenv("SWOS_TEST_TROPHY") != NULL; }
static int32_t on(void) { return Mods_IsOn(SLUG); }
static uint16_t id_of(const TeamFile *t) { return (uint16_t)(t->countryNumber << 8 | (uint8_t)t->teamOrdinal); }

/* ---- drawing, into a picture of the screen's size (R, G, B, A) ---- */

typedef struct { uint8_t r, g, b; } Rgb;
static const Rgb kGold = { 226, 178, 62 }, kDark = { 22, 23, 27 }, kWhite = { 250, 250, 250 }, kGrey = { 165, 168, 178 },
                 kRed = { 178, 34, 44 }, kInk = { 12, 12, 14 }, kBench = { 168, 150, 214 };
static uint8_t *s_px;
static int32_t  s_w, s_h, s_pxSize;

static int32_t begin(void)
{
    ModApi_ScreenSize(&s_w, &s_h);
    if (!s_px || s_pxSize != s_w * s_h) {
        free(s_px);
        s_pxSize = s_w * s_h;
        s_px = (uint8_t *)malloc((size_t)s_pxSize * 4);
    }
    if (s_px)
        memset(s_px, 0, (size_t)s_pxSize * 4);
    return s_px != NULL;
}
static void put(int32_t x, int32_t y, Rgb c)
{
    if (x < 0 || y < 0 || x >= s_w || y >= s_h)
        return;
    uint8_t *p = s_px + ((size_t)y * (size_t)s_w + (size_t)x) * 4;
    p[0] = c.r;
    p[1] = c.g;
    p[2] = c.b;
    p[3] = 255;
}
static Rgb mix(Rgb a, Rgb b, int32_t t)         /* (t of 256 of b) */
{
    return (Rgb){ (uint8_t)(a.r + (b.r - a.r) * t / 256), (uint8_t)(a.g + (b.g - a.g) * t / 256), (uint8_t)(a.b + (b.b - a.b) * t / 256) };
}
static void box(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Rgb c)
{
    for (int32_t y = y0; y < y1; y++)
        for (int32_t x = x0; x < x1; x++)
            put(x, y, c);
}
static void slant(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Rgb c)
{
    for (int32_t y = y0; y < y1; y++)
        box(x0 + (y1 - y) / 2, y, x1 + (y1 - y) / 2, y + 1, c);
}
static void bar(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Rgb c)      /* (a club's, lighter at its top) */
{
    const Rgb a = mix(c, kWhite, 36), b = mix(c, (Rgb){ 0, 0, 0 }, 90);
    for (int32_t y = y0; y < y1; y++)
        box(x0 + (y1 - y) / 2, y, x1 + (y1 - y) / 2, y + 1, mix(a, b, (y - y0) * 5 / (y1 - y0) * 64));
}
static void picture(int32_t x, int32_t y, const uint8_t *px, int32_t w, int32_t h)
{
    for (int32_t j = 0; j < h; j++)
        for (int32_t i = 0; i < w; i++) {
            const uint8_t *p = &px[(j * w + i) * 4];
            if (p[3])
                put(x + i, y + j, (Rgb){ p[0], p[1], p[2] });
        }
}

static int32_t glyph(uint8_t ch, int32_t big)
{
    const CharsTableHeader *t = (const CharsTableHeader *)(big ? _bigCharsTable : _smallCharsTable);
    return ch > ' ' ? ((const uint16_t *)(t + 1))[ch - ' '] + (uint16_t)t->spriteIndexOffset : -1;
}
/* align: -1 from x, 0 round it, 1 up to it. Its width. */
static int32_t text(int32_t x, int32_t y, const char *s, Rgb ink, int32_t big, int32_t align, int32_t draw)
{
    const CharsTableHeader *t = (const CharsTableHeader *)(big ? _bigCharsTable : _smallCharsTable);
    const uint8_t *pix;
    int32_t stride, gw, gh, w = 0;
    for (const char *p = s; *p; p++) {
        gw = 0;
        if (*p == ' ')
            w += t->spaceWidth;
        else if (ModApi_SpritePixels(glyph((uint8_t)*p, big), &pix, &stride, &gw, &gh))
            w += gw + t->charSpacing;
    }
    if (!draw)
        return w;
    x -= align == 0 ? w / 2 : align > 0 ? w : 0;
    const int32_t shadow = ink.r + ink.g + ink.b > 300;
    for (; *s; s++) {
        if (*s == ' ') {
            x += t->spaceWidth;
            continue;
        }
        if (!ModApi_SpritePixels(glyph((uint8_t)*s, big), &pix, &stride, &gw, &gh))
            continue;
        for (int32_t j = 0; j < gh; j++)
            for (int32_t i = 0; i < gw; i++) {
                const uint8_t v = pix[j * stride + i];
                if (v == 8 ? shadow : v)
                    put(x + i, y + j, v == 8 ? kInk : ink);
            }
        x += gw + t->charSpacing;
    }
    return w;
}
static int32_t text_w(const char *s, int32_t big) { return text(0, 0, s, kWhite, big, -1, 0); }

/* Our own cup, gold: rows of half widths, lit from the left. */
static void cup(int32_t cx, int32_t top)
{
    static const int8_t wide[31] = { 17, 17, 16, 16, 16, 15, 15, 15, 14, 14, 13, 13, 12, 11, 10, 9, 7, 5, 3, 2, 2, 2, 3, 4, 3, 2, 2, 3, 5, 8, 10 };
    static const Rgb tone[5] = { { 255, 244, 196 }, { 250, 222, 130 }, { 226, 178, 60 }, { 196, 144, 42 }, { 158, 112, 28 } };
    static const int8_t ear[13] = { 19, 21, 22, 23, 23, 23, 23, 23, 23, 22, 21, 19, 17 };       /* (the handles, row by row) */
    for (int32_t y = 0; y < 13; y++)
        for (int32_t k = 0; k < 2; k++) {
            const int32_t from = y == 0 || y == 12 ? 14 : ear[y] - 1;
            for (int32_t x = from; x <= ear[y]; x++)
                put(k ? cx + x : cx - x, top + 1 + y, tone[k ? 3 : 1]);
        }
    for (int32_t y = 0; y < 31; y++)
        for (int32_t x = -wide[y]; x <= wide[y]; x++) {
            const int32_t u = (x + wide[y]) * 100 / (2 * wide[y] + 1);
            int32_t i = u < 14 ? 1 : u < 27 ? 0 : u < 42 ? 1 : u < 66 ? 2 : u < 86 ? 3 : 4;
            i += y == 2 && i < 4 ? 1 : y == 0 && i ? -1 : 0;
            put(cx + x, top + y, tone[i]);
        }
    box(cx - 11, top + 31, cx + 12, top + 32, (Rgb){ 92, 74, 60 });
    box(cx - 11, top + 32, cx + 12, top + 37, (Rgb){ 58, 46, 40 });
    box(cx - 6, top + 33, cx + 7, top + 35, kGold);
}

static void show(int32_t fade)                  /* the picture over the frame, faded with it (0..255) */
{
    static GfxTexture *tex;
    static uint8_t *out;
    static int32_t tw, th;
    if (!tex || tw != s_w || th != s_h) {
        if (tex)
            Gfx_DestroyTexture(tex);
        free(out);
        tex = Gfx_CreateTexture(s_w, s_h, 0);
        out = (uint8_t *)malloc((size_t)s_w * (size_t)s_h * 4);
        tw = s_w;
        th = s_h;
    }
    if (!tex || !out)
        return;
    for (int32_t i = 0; i < s_w * s_h * 4; i += 4) {
        out[i] = (uint8_t)(s_px[i] * fade / 255);
        out[i + 1] = (uint8_t)(s_px[i + 1] * fade / 255);
        out[i + 2] = (uint8_t)(s_px[i + 2] * fade / 255);
        out[i + 3] = s_px[i + 3];
    }
    Gfx_UpdateTexture(tex, out, s_w * 4);
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    const SDL_FRect dst = { 0, 0, (float)s_w, (float)s_h };
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    Gfx_DrawTexture(tex, NULL, &dst);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

/* ---- the clubs' last five results ---- */

enum { CLUBS = 600 };
typedef struct { uint16_t team, last; } Form;   /* last: two bits a match, the newest lowest: 1 won, 2 drawn, 3 lost */
static Form    s_form[CLUBS];                   /* the club that played last at the end */
static int32_t s_forms;

static uint16_t form_of(uint16_t team)
{
    for (int32_t i = 0; i < s_forms; i++)
        if (s_form[i].team == team)
            return s_form[i].last;
    return 0;
}
static void form_add(uint16_t team, int32_t how)
{
    int32_t i = 0;
    while (i < s_forms && s_form[i].team != team)
        i++;
    Form f = { team, 0 };
    if (i < s_forms)
        f = s_form[i];
    else if (s_forms == CLUBS)
        i = 0;                                  /* (the one that has not played for longest) */
    else
        s_forms++;
    f.last = (uint16_t)((f.last << 2 | how) & 0x3FF);
    memmove(s_form + i, s_form + i + 1, (size_t)(s_forms - 1 - i) * sizeof *s_form);
    s_form[s_forms - 1] = f;
}
void BigMatches_Result(const TeamFileEx *a, const TeamFileEx *b, uint16_t ga, uint16_t gb)
{
    if (_gameType != CAREER || !a || !b || !on())
        return;
    form_add(id_of(&a->team), ga > gb ? 1 : ga < gb ? 3 : 2);
    form_add(id_of(&b->team), gb > ga ? 1 : gb < ga ? 3 : 2);
}

static void career_new(void) { s_forms = 0; }
static void career_save(ModJsonWriter *out)
{
    if (!s_forms)
        return;
    ModJson_Printf(out, "\"last_five\":[");
    for (int32_t i = 0; i < s_forms; i++)
        ModJson_Printf(out, "%s%d,%d", i ? "," : "", (int)s_form[i].team, (int)s_form[i].last);
    ModJson_Printf(out, "]");
}
static void career_load(const char *json, int32_t len)
{
    career_new();
    char *copy = json && len > 0 ? (char *)malloc((size_t)len + 1) : NULL;
    if (!copy)
        return;
    memcpy(copy, json, (size_t)len);
    copy[len] = 0;
    char *p = strstr(copy, "\"last_five\"");
    p = p ? strchr(p, '[') : NULL;
    while (p && *p != ']' && s_forms < CLUBS) {
        char *end;
        const long team = strtol(++p, &end, 10);
        end += strspn(end, " \t\r\n");
        if (end == p || *end != ',')
            break;
        const long last = strtol(end + 1, &p, 10);
        s_form[s_forms++] = (Form){ (uint16_t)team, (uint16_t)(last & 0x3FF) };
        p += strspn(p, " \t\r\n");
        if (*p != ',')
            break;
    }
    free(copy);
}

/* ---- the league: what is certain ---- */

typedef struct { int32_t pts, played; } Row;
typedef struct { Row row[64]; int32_t n, total, win, me; } Table;

/* The league in `c`, seen by `team`. 0: none that can be reckoned (groups, a split, a cup). */
static int32_t table_of(const DIYCompetitionEx *c, uint16_t team, Table *t)
{
    memset(t, 0, sizeof *t);
    t->n = c->base.numTeams;
    t->me = -1;
    if (c->base.competitionType != 0 || c->base.hasGroups || c->base.matchPairsPerRound != 1 || t->n < 3 || t->n > 40 ||
        c->leagueSplit.magic == LEAGUE_SPLIT_MAGIC)
        return 0;
    t->total = c->base.playEachTeam * (t->n - 1);
    t->win = c->pointsForAWin;
    for (int32_t i = 0; i < t->n; i++) {
        t->row[i] = (Row){ c->leagueStandings[i].points, c->leagueStandings[i].gamesPlayed };
        if (t->row[i].played > t->total)
            return 0;
        if (BE_READ_U16(&c->matchData.league.leagueTeamIds[i]) == team)
            t->me = i;
    }
    return t->me >= 0;
}
static int32_t row_of(const DIYCompetitionEx *c, uint16_t team, int32_t n)
{
    for (int32_t i = 0; i < n; i++)
        if (BE_READ_U16(&c->matchData.league.leagueTeamIds[i]) == team)
            return i;
    return -1;
}
/* How many could still be level with, or above, me at the end if I never win a point more. */
static int32_t could_catch(const Table *t)
{
    int32_t k = 0;
    for (int32_t i = 0; i < t->n; i++)
        k += i != t->me && t->row[i].pts + (t->total - t->row[i].played) * t->win >= t->row[t->me].pts;
    return k;
}
/* How many are above me already for good, though I win all there is. */
static int32_t out_of_reach(const Table *t)
{
    const int32_t most = t->row[t->me].pts + (t->total - t->row[t->me].played) * t->win;
    int32_t k = 0;
    for (int32_t i = 0; i < t->n; i++)
        k += i != t->me && t->row[i].pts > most;
    return k;
}
static Table after(const Table *t, int32_t them, int32_t mine, int32_t theirs)
{
    Table u = *t;
    u.row[u.me].pts += mine;
    u.row[u.me].played++;
    if (them >= 0) {
        u.row[them].pts += theirs;
        u.row[them].played++;
    }
    return u;
}

/* What the table alone settles in the career's division: how many go up and down by their place, how many more may go down
 * (-1 not known). 0 nothing known
 * (a world's league whose title is played off). */
static int32_t league_rules(const DIYCompetitionEx *c, int32_t *maybe, int32_t *up, int32_t *down)
{
    extern uint16_t _currentDivisionIndex;
    int32_t n;
    const int32_t country = World_FileCountry((uint8_t)(_selTeamNumber >> 8)), d = _currentDivisionIndex;
    const LeaguePlayoffs *p = World_LeaguePlayoffs(&n);
    /* (a league's four counts, as DesignDIYLeagueUpdatePromotionRelegationText has them: up, play-offs, down, play-offs) */
    *up = d > 0 ? c->base.roundComplete : 0;
    *down = c->base.currentRoundIndex;
    *maybe = c->base.numRounds;
    for (int32_t i = 0; p && i < n; i++) {
        if (p[i].country != country)
            continue;
        if (d >= p[i].divisions)
            return 0;
        const LeagueWinLine *own = NULL;
        for (int32_t k = 0; k < p[i].nwinners; k++)
            if (p[i].winners[k].division == d) {
                if (!own)
                    own = &p[i].winners[k];
                if (p[i].winners[k].title && strstr(p[i].winners[k].title, "CHAMPION"))
                    return 0;
            }
        if (own && own->src[0] != 'L')
            return 0;
        *up = d > 0 ? p[i].promoted[d] : 0;
        *down = p[i].relegated[d];
        *maybe = -1;                            /* (play-outs, by its own rules) */
    }
    return 1;
}

/* ---- what is at stake ---- */

static const uint8_t *comp_now(void)
{
    const uint16_t slot = *(const uint16_t *)&_diyCompetitionStart.base.compSlot;
    const uint8_t *const by[4] = { _currentCompetitionPtr, _secondaryCompetitionPtr, _tertiaryCompetitionPtr, _quaternaryCompetitionPtr };
    return _gameType == CAREER && slot < 4 ? by[slot] : NULL;
}
static int32_t continental(void)
{
    const uint8_t *c = comp_now();
    return c && (comp_id(c) <= COMPID_uefaCup || comp_id(c) == COMPID_copaLibertadores);
}
/* Whose champions its winner is, NULL a cup by its name. */
static const char *champions_of(void)
{
    const uint8_t *c = comp_now();
    const char *name = (const char *)_diyCompetitionStart.base.competitionName;
    if (!c || !continental())
        return NULL;
    if (comp_id(c) == COMPID_copaLibertadores)
        return "SOUTH AMERICA";
    return strstr(name, "CHAMPIONS") ? "EUROPE" : NULL;
}

/* (SuperSWOS Pitches) A cup's final, of one match: a neutral ground. The mod on or off. */
int32_t BigMatches_Final(void)
{
    const DIYCompetitionEx *c = &_diyCompetitionStart;
    const DIYCompetition *all = &_diyFileBufferCopy.header;
    if (_gameType == 0 || c->base.competitionType != 1 || c->base.totalMatchesInRound != 1 || c->matchData.cup.roundFormat == 2 ||
        strncmp((const char *)c->base.competitionName, (const char *)_gameName, 8) != 0 || strstr((const char *)_gameRound, "THIRD"))
        return 0;
    return c->base.hasGroups ? all->roundComplete + 1 == all->totalMatchesInRound : c->base.currentRoundIndex + 1 == c->base.numRounds;
}

enum { NOT_BIG, GOLD, RED };
/* The match about to be played: the bar's words. */
static int32_t stakes(char *out, size_t cap)
{
    const DIYCompetitionEx *c = &_diyCompetitionStart;
    const uint16_t a = _gameTeam1 ? id_of(_gameTeam1) : 0, b = _gameTeam2 ? id_of(_gameTeam2) : 0;
    const int32_t mine = _gameType == CAREER && (a == _selTeamNumber || b == _selTeamNumber);
    char name[40];
    out[0] = 0;
    if (_gameType == 0 || !_gameTeam1 || !_gameTeam2 || _isNationalSelector)
        return NOT_BIG;
    snprintf(name, sizeof name, "%.35s", (const char *)c->base.competitionName);
    if (c->base.competitionType == 1) {
        const int32_t ties = c->base.totalMatchesInRound, two = c->matchData.cup.roundFormat == 2, second = c->matchData.cup.competitionFormat != 0;
        const DIYCompetition *all = &_diyFileBufferCopy.header;
        const int32_t last = c->base.hasGroups ? all->roundComplete + 1 == all->totalMatchesInRound
                                               : c->base.currentRoundIndex + 1 == c->base.numRounds;
        if (strncmp(name, (const char *)_gameName, 8) != 0 || strstr((const char *)_gameRound, "THIRD"))
            return NOT_BIG;
        if (ties == 1 && last) {
            const char *of = champions_of();
            if (two)
                snprintf(out, cap, second ? "THE CUP IS DECIDED TODAY" : "THE FIRST LEG OF THE FINAL");
            else if (mine && of)
                snprintf(out, cap, "WIN AND YOU ARE CHAMPIONS OF %s", of);
            else if (mine)
                snprintf(out, cap, strlen(name) < 24 ? "WIN AND THE %s IS YOURS" : "WIN AND THE CUP IS YOURS", name);
            else
                snprintf(out, cap, "THE WINNERS TAKE THE CUP");
            return GOLD;
        }
        if (!mine)
            return NOT_BIG;
        if (ties == 2 && !last) {
            snprintf(out, cap, two ? second ? "A PLACE IN THE FINAL IS DECIDED TODAY" : "THE FIRST LEG OF THE SEMI-FINAL" : "WIN AND YOU ARE IN THE FINAL");
            return GOLD;
        }
        if (!continental() || last)
            return NOT_BIG;
        if (ties == 4)
            snprintf(out, cap, two ? second ? "A PLACE IN THE SEMI-FINAL IS DECIDED TODAY" : "THE FIRST LEG OF THE QUARTER-FINAL"
                                   : "WIN AND YOU ARE IN THE SEMI-FINAL");
        else if (two && second)
            snprintf(out, cap, "TODAY DECIDES WHO GOES THROUGH");
        return out[0] ? GOLD : NOT_BIG;
    }
    Table t;
    int32_t maybe, up, down;
    if (!mine || !table_of(c, _selTeamNumber, &t) || !league_rules(c, &maybe, &up, &down) || t.row[t.me].played >= t.total)
        return NOT_BIG;
    const int32_t them = row_of(c, a == _selTeamNumber ? b : a, t.n);
    const Table won = after(&t, them, t.win, 0), drew = after(&t, them, 1, 1), lost = after(&t, them, 0, t.win);
    const int32_t safe = t.n - down;            /* (the places that stay up) */
    const int32_t down1 = down > 0 && out_of_reach(&drew) >= safe, down0 = down > 0 && out_of_reach(&lost) >= safe;
    if (out_of_reach(&t) == 0 && could_catch(&t) > 0 && could_catch(&won) == 0)
        snprintf(out, cap, "WIN AND YOU ARE CHAMPIONS");
    else if (up > 0 && could_catch(&t) >= up && could_catch(&won) < up)
        snprintf(out, cap, "WIN AND YOU ARE PROMOTED");
    else if (down > 0 && out_of_reach(&won) < safe && (down1 || down0)) {
        snprintf(out, cap, down1 ? "WIN OR YOU ARE DOWN" : "LOSE AND YOU ARE DOWN");
        return RED;
    } else if (t.row[t.me].played * 3 >= t.total * 2 && out_of_reach(&won) == 0 && out_of_reach(&drew) > 0)
        snprintf(out, cap, "WIN OR THE TITLE IS GONE");
    else if (t.row[t.me].played + 1 == t.total && down > 0 && maybe >= 0 && could_catch(&t) >= safe - maybe && out_of_reach(&t) < safe) {
        snprintf(out, cap, "THE LAST DAY AND NOT YET SAFE");
        return RED;
    }
    return out[0] ? GOLD : NOT_BIG;
}

/* ---- the screen before a match ---- */

enum { ROWS = 16, STEP = 11 };
typedef struct {
    char    name[20], place[24], man[ROWS][24], goals[ROWS][12];
    uint8_t rgb[3], flagged;
    uint8_t flag[20 * 14 * 4];
    uint16_t last;
    int32_t y[ROWS];
} Side;
static struct {
    int32_t up, over, big, mid, wide;           /* up: it is on the screen */
    uint32_t presses, since;
    char title[80], sub[80], bar[64];
    Side side[2];
} s_pre;

static int32_t goals_of(const PlayerFile *p) { return p->goalStats[0] + p->goalStats[1] + p->goalStats[2] + p->goalStats[3]; }

static void side_ready(Side *s, const TeamGame *g, const TeamFile *f, const int32_t names, const int32_t sprites)
{
    int32_t best = 0, at = -1;
    snprintf(s->name, sizeof s->name, "%.17s", (const char *)g->teamName);
    for (int32_t i = 0; i < ROWS; i++) {
        MenuEntry *e = &_menuEntries[names + i];
        s->man[i][0] = 0;
        s->goals[i][0] = 0;
        s->y[i] = i < 11 ? 101 + i * STEP : 228 + (i - 11) * 8;
        if (!e->isInvisible && e->fg && e->fg != 0xFFFFFFFF)
            snprintf(s->man[i], sizeof s->man[i], "%.22s", (const char *)e->fg);
        e->isInvisible = 1;
        if (i < 11) {
            MenuEntry *p = &_menuEntries[sprites + i];
            p->y = (uint16_t)(s->y[i] + 4);
            if (!s->man[i][0])
                p->isInvisible = 1;
        }
        for (int32_t k = 0; f && _gameType == CAREER && s->man[i][0] && k < 16; k++) {
            const PlayerFile *p = &((const TeamFileEx *)f)->players[k];
            if (strncmp((const char *)p->playerName, s->man[i], 22) == 0 && goals_of(p) > best) {
                best = goals_of(p);
                at = i;
            }
        }
    }
    if (at >= 0)
        snprintf(s->goals[at], sizeof s->goals[at], "%d GOAL%s", (int)best, best == 1 ? "" : "S");
    s->flagged = f && MenuLook_FlagOf(f, s->flag);
    s->last = f && _gameType == CAREER ? form_of(id_of(f)) : 0;
    s->place[0] = 0;
    const DIYCompetitionEx *c = &_diyCompetitionStart;
    Table t;
    if (f && _gameType == CAREER && table_of(c, id_of(f), &t) && t.row[t.me].played) {
        const int32_t place = FindTeamInDIY(id_of(f), (DIYCompetition *)&c->base) + 1;
        static const char *const nth[4] = { "TH", "ST", "ND", "RD" };
        if (place > 0 && place <= t.n)
            snprintf(s->place, sizeof s->place, "%d%s - %d %s", (int)place, nth[place % 100 / 10 != 1 && place % 10 < 4 ? place % 10 : 0],
                     (int)t.row[t.me].pts, _screen_width < 400 ? "PTS" : t.row[t.me].pts == 1 ? "POINT" : "POINTS");
    }
}

int32_t BigMatches_LineUps(void)
{
    static const char *const month[12] = { "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER",
                                           "NOVEMBER", "DECEMBER" };
    s_pre.up = 0;
    if (!on() || !ModApi_SettingInt(SLUG, "prematch", 1) || !MenuLook_On() || _hilStarted || _trainingGame || NetplayMatch_Enabled())
        return 0;
    const uint8_t *kit[2] = { TeamColors_Worn(&_topTeamInGame), TeamColors_Worn(&_bottomTeamInGame) };
    uint8_t rgb[2][3];
    if (!kit[0] || !kit[1])
        return 0;
    MenuLook_SideColours(kit[0], kit[1], rgb);
    const TeamFile *file[2] = { _gameTeam1, _gameTeam2 };       /* (whichever of them is on top) */
    if (file[0] && file[1] && strncmp((const char *)file[0]->teamName, (const char *)_topTeamInGame.teamName, 16) != 0) {
        file[0] = _gameTeam2;
        file[1] = _gameTeam1;
    }
    snprintf(s_pre.title, sizeof s_pre.title, "%s%s%s", (const char *)_gameName, _gameRound[0] ? " " : "", (const char *)_gameRound);
    s_pre.sub[0] = 0;
    if (!_menuEntries[60].isInvisible && _menuEntries[60].fg && _menuEntries[60].fg != 0xFFFFFFFF)
        snprintf(s_pre.sub, sizeof s_pre.sub, "%s", (const char *)_menuEntries[60].fg);
    if (_gameType == CAREER) {
        const int32_t phase = _diyCompetitionStart.base.viewRandomPhase, first = World_FirstYear() ? World_FirstYear() : 1996;
        const size_t n = strlen(s_pre.sub);
        if (phase < 192)
            snprintf(s_pre.sub + n, sizeof s_pre.sub - n, "%s%s %d", n ? " - " : "", month[phase % 96 / 8], (int)(first + _currentSeasonShowing + phase / 96));
    }
    s_pre.big = stakes(s_pre.bar, sizeof s_pre.bar);
    for (int32_t i = 0; i < 2; i++)
        memcpy(s_pre.side[i].rgb, rgb[i], 3);
    side_ready(&s_pre.side[0], &_topTeamInGame, file[0], 16, 5);
    side_ready(&s_pre.side[1], &_bottomTeamInGame, file[1], 43, 32);
    s_pre.mid = (_menuEntries[5].x + _menuEntries[32].x + 12) / 2 + _menu_draw_x_offset;
    _menuEntries[0].isInvisible = _menuEntries[1].isInvisible = _menuEntries[2].isInvisible = _menuEntries[3].isInvisible = 1;
    _menuEntries[4].isInvisible = _menuEntries[60].isInvisible = 1;
    s_pre.up = 1;
    s_pre.over = 0;
    s_pre.presses = Platform_PressCount();
    s_pre.since = ModApi_Ticks();
    fprintf(stderr, "[big match] %s, %s v %s: %s\n", s_pre.title, s_pre.side[0].name, s_pre.side[1].name, s_pre.big ? s_pre.bar : s_pre.sub);
    return 1;
}
int32_t BigMatches_Hold(int32_t frames) { return s_pre.up && frames > 0 ? s_pre.big ? 450 : 275 : frames; }
int32_t BigMatches_Skip(void) { return s_pre.up && ModApi_Ticks() - s_pre.since > 700 && Platform_PressCount() != s_pre.presses; }
void BigMatches_Over(void) { s_pre.over = 1; }

static void side_draw(const Side *s, int32_t left)
{
    const int32_t m = s_pre.mid, half = s_w - m < m ? s_w - m : m, wide = half - 14 < 190 ? half - 14 : 190;
    const int32_t x0 = left ? m - wide : m + 26, x1 = left ? m - 26 : m + wide - 10, dir = left ? 1 : -1, edge = left ? x1 - 4 : x0 + 18;
    const Rgb c = { s->rgb[0], s->rgb[1], s->rgb[2] };
    bar(x0, 57, x1, 79, c);
    if (left)
        slant(x0 - 9, 57, x0 - 3, 79, kGold);
    else
        slant(x1 + 3, 57, x1 + 9, 79, kGold);
    const int32_t light = (c.r * 30 + c.g * 59 + c.b * 11) / 100 > 150;
    const int32_t w = text(edge, 64, s->name, light ? kDark : kWhite, 1, dir, 1);
    if (s->flagged && w + 42 < x1 - x0)
        picture(left ? x0 + 16 : x1 - 26, 61, s->flag, 20, 14);
    int32_t n = 0;
    while (n < 5 && (s->last >> (2 * n) & 3))
        n++;
    for (int32_t i = 0; i < n; i++) {           /* (the newest last) */
        static const Rgb k[4] = { { 0, 0, 0 }, { 28, 140, 64 }, { 100, 104, 116 }, { 180, 36, 44 } };
        static const char *const ch[4] = { "", "W", "D", "L" };
        const int32_t how = s->last >> (2 * (n - 1 - i)) & 3, x = (left ? edge - n * 13 + 2 : edge) + i * 13;
        box(x, 84, x + 11, 94, k[how]);
        text(x + 6, 86, ch[how], kWhite, 0, 0, 1);
    }
    text(edge - dir * (n ? n * 13 + 6 : 0), 86, s->place, kGrey, 0, dir, 1);
    for (int32_t i = 0; i < ROWS; i++) {
        const int32_t x = left ? m - 24 : m + 24;
        const int32_t across = text(x, s->y[i], s->man[i], i < 11 ? kWhite : kBench, 0, dir, 1);
        if (s->goals[i][0])
            text(x - dir * (across + 6), s->y[i], s->goals[i], kGold, 0, dir, 1);
    }
}

/* The same in HD (hd_menus.h): the flags as they are, all else at the window's pixels. */
#define FINE(c) ((HdTvRgb){ (c).r, (c).g, (c).b })
static float hd_word(HdTvList *l, float x, float y, float size, const char *s, Rgb c, int32_t align, float most)
{
    const float wide = HdTv_TextWidth(size, s);
    size = wide > most ? size * most / wide : size;
    HdTv_Text(l, x, y, size, s, FINE(c), align);
    return wide > most ? most : wide;
}
static void side_hd(HdTvList *l, const Side *s, int32_t left)
{
    const int32_t m = s_pre.mid, half = s_w - m < m ? s_w - m : m, wide = half - 14 < 190 ? half - 14 : 190;
    const int32_t x0 = left ? m - wide : m + 26, x1 = left ? m - 26 : m + wide - 10, dir = left ? 1 : -1, edge = left ? x1 - 4 : x0 + 18;
    const Rgb c = { s->rgb[0], s->rgb[1], s->rgb[2] };
    HdTv_Shadow(l, (float)x0, 57, (float)x1, 79, 11);
    HdTv_Block(l, (float)x0, 57, (float)x1, 79, 11, FINE(c), FINE(c), 255, HDTV_GLOSS);
    HdTv_Block(l, (float)(left ? x0 - 9 : x1 + 3), 57, (float)(left ? x0 - 3 : x1 + 9), 79, 11, FINE(kGold), FINE(kGold), 255, HDTV_GLOSS);
    const int32_t light = (c.r * 30 + c.g * 59 + c.b * 11) / 100 > 150;
    hd_word(l, (float)edge, 68, 14, s->name, light ? kDark : kWhite, dir, (float)(x1 - x0 - (s->flagged ? 46 : 26)));
    if (s->flagged)
        picture(left ? x0 + 16 : x1 - 26, 61, s->flag, 20, 14);
    int32_t n = 0;
    while (n < 5 && (s->last >> (2 * n) & 3))
        n++;
    for (int32_t i = 0; i < n; i++) {           /* (the newest last) */
        static const HdTvRgb k[4] = { { 0, 0, 0 }, { 28, 140, 64 }, { 100, 104, 116 }, { 180, 36, 44 } };
        static const char *const ch[4] = { "", "W", "D", "L" };
        const int32_t how = s->last >> (2 * (n - 1 - i)) & 3;
        const float x = (float)((left ? edge - n * 13 + 2 : edge) + i * 13);
        HdTv_Block(l, x, 84, x + 11, 94, 0, k[how], k[how], 255, HDTV_GLOSS);
        hd_word(l, x + 5.5f, 89, 9.2f, ch[how], kWhite, 0, 11);
    }
    hd_word(l, (float)(edge - dir * (n ? n * 13 + 6 : 0)), 89, 9.2f, s->place, kGrey, dir, 120);
    for (int32_t i = 0; i < ROWS; i++) {
        const float x = (float)(left ? m - 24 : m + 24), y = (float)s->y[i] + 2.6f;
        const float across = hd_word(l, x, y, i < 11 ? 10.2f : 9.2f, s->man[i], i < 11 ? kWhite : kBench, dir, 130);
        if (s->goals[i][0])
            hd_word(l, x - (float)dir * (across + 6), y, 9.2f, s->goals[i], kGold, dir, 60);
    }
}

/* Our cup, its outline and its light smooth, once. */
static void cup_smooth(int32_t cx, int32_t top, uint8_t white)
{
    enum { K = 8, W = 48, H = 40, N = 3 };
    static const float wide[32] = { 17, 17, 16, 16, 16, 15.4f, 15, 14.7f, 14.3f, 14, 13.4f, 12.8f, 12, 11, 10, 8.6f, 7, 5, 3.2f, 2.3f, 2, 2.2f, 3.2f, 4, 3.2f, 2.2f, 2, 3, 5, 8, 10, 10.6f };
    static const Rgb tone[7] = { { 236, 200, 104 }, { 255, 244, 196 }, { 250, 222, 130 }, { 232, 186, 70 }, { 210, 160, 50 }, { 176, 126, 34 }, { 150, 104, 26 } };
    static GfxTexture *tex;
    if (!tex) {
        uint8_t *px = calloc(W * K * H * K, 4);
        for (int32_t j = 0; px && j < H * K; j++)
            for (int32_t i = 0; i < W * K; i++) {
                float sum[4] = { 0 };
                for (int32_t s = 0; s < N * N; s++) {
                    const float x = ((float)i + ((float)(s % N) + 0.5f) / N) / K - W / 2.0f, y = ((float)j + ((float)(s / N) + 0.5f) / N) / K - 1;
                    Rgb c;
                    const float ex = (fabsf(x) - 13.5f) / 9, ey = (y - 7.5f) / 6.6f, ring = ex * ex + ey * ey;
                    if (y >= 0 && y < 31 && fabsf(x) <= wide[(int32_t)y] + (wide[(int32_t)y + 1] - wide[(int32_t)y]) * (y - floorf(y)) + 0.5f) {
                        const float t = (x / (wide[(int32_t)y] + 0.6f) + 1) / 2 * 5.99f, u = t < 0 ? 0 : t;
                        const int32_t k = u > 5 ? 5 : (int32_t)u;
                        c = mix(tone[k], tone[k + 1], (int32_t)((u - (float)k) * 256) > 256 ? 256 : (int32_t)((u - (float)k) * 256));
                        if (y < 1.2f)
                            c = mix(c, kWhite, 90);
                        else if (y > 2.2f && y < 3.2f)
                            c = mix(c, (Rgb){ 90, 60, 10 }, 90);
                    } else if (y > 31 && y < 37 && fabsf(x) < 11.5f)
                        c = y < 32 ? (Rgb){ 100, 82, 66 } : fabsf(x) < 6.5f && y > 33 && y < 35 ? kGold : mix((Rgb){ 66, 53, 46 }, (Rgb){ 36, 28, 26 }, (int32_t)((y - 32) * 50));
                    else if (fabsf(x) > 13 && ring < 1 && ring > 0.62f)
                        c = x < 0 ? tone[2] : tone[4];
                    else
                        continue;
                    sum[0] += c.r, sum[1] += c.g, sum[2] += c.b, sum[3]++;
                }
                uint8_t *p = px + (j * W * K + i) * 4;
                for (int32_t k = 0; k < 3 && sum[3] > 0; k++)
                    p[k] = (uint8_t)(sum[k] / sum[3]);
                p[3] = (uint8_t)(sum[3] * 255 / (N * N));
            }
        if (px && (tex = Gfx_CreateTexture(W * K, H * K, 1)))
            Gfx_UpdateTexture(tex, px, W * K * 4);
        free(px);
    }
    if (!tex)
        return;
    static const uint8_t kOf[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    GfxVertex v[6];
    for (int32_t i = 0; i < 6; i++) {
        v[i].position.x = (float)(cx - W / 2 + kOf[i][0] * W) + 0.5f;
        v[i].position.y = (float)(top - 1 + kOf[i][1] * H);
        v[i].color = (SDL_Color){ white, white, white, 255 };
        v[i].tex_coord.x = kOf[i][0];
        v[i].tex_coord.y = kOf[i][1];
    }
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    Gfx_Geometry(tex, v, 6, NULL, 0);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

static void pre_hd(uint8_t white)
{
    static HdTvList l;
    const int32_t m = s_pre.mid;
    float w = fminf(HdTv_TextWidth(14, s_pre.title), 300) / 2 + 22;
    w = w < 122 ? 122 : w;
    l.n = 0;
    HdTv_Shadow(&l, (float)m - w, 11, (float)m + w - 9, 30, 9.5f);
    HdTv_Block(&l, (float)m - w, 11, (float)m + w - 9, 30, 9.5f, (HdTvRgb){ 34, 36, 42 }, (HdTvRgb){ 34, 36, 42 }, 255, HDTV_GLOSS);
    HdTv_Block(&l, (float)m - w - 8, 11, (float)m - w - 2, 30, 9.5f, FINE(kGold), FINE(kGold), 255, HDTV_GLOSS);
    HdTv_Block(&l, (float)m + w - 7, 11, (float)m + w - 1, 30, 9.5f, FINE(kGold), FINE(kGold), 255, HDTV_GLOSS);
    hd_word(&l, (float)m, 20.5f, 14, s_pre.title, kGold, 0, 300);
    if (s_pre.big) {
        const HdTvRgb c = s_pre.big == RED ? FINE(kRed) : FINE(kGold);
        float at = fminf(HdTv_TextWidth(11.2f, s_pre.bar), 330) / 2 + 22;
        at = at < 126 ? 126 : at;
        HdTv_Block(&l, (float)m - at, 34, (float)m + at - 8, 50, 8, c, c, 255, HDTV_GLOSS);
        hd_word(&l, (float)m, 42, 11.2f, s_pre.bar, s_pre.big == RED ? kWhite : kDark, 0, 330);
    } else
        hd_word(&l, (float)m, 40.6f, 10.2f, s_pre.sub, kWhite, 0, 300);
    side_hd(&l, &s_pre.side[0], 1);
    side_hd(&l, &s_pre.side[1], 0);
    const int32_t final = s_pre.big && _diyCompetitionStart.base.competitionType == 1;
    if (!final)
        hd_word(&l, (float)m, 67.5f, 11.2f, "V", kWhite, 0, 20);
    HdTv_ShowFaded(&l, (float)white / 255);
    show(white);
    if (final)
        cup_smooth(m, 52, white);
}

static void pre_draw(void)
{
    uint8_t white, g, b;
    if (!s_pre.up)
        return;
    Platform_PaletteRgb(2, &white, &g, &b);
    if (ModApi_InMatch() || (s_pre.over && white < 12) || !begin()) {
        s_pre.up = 0;
        return;
    }
    if (HdMenus_On()) {
        pre_hd(white);
        return;
    }
    const int32_t m = s_pre.mid, big = text_w(s_pre.title, 1) < 300, w = text_w(s_pre.title, big) / 2 + 22, half = w < 122 ? 122 : w;
    slant(m - half, 11, m + half - 9, 30, kDark);
    slant(m - half - 8, 11, m - half - 2, 30, kGold);
    slant(m + half - 7, 11, m + half - 1, 30, kGold);
    text(m, 17, s_pre.title, kGold, big, 0, 1);
    if (s_pre.big) {
        const int32_t wide = text_w(s_pre.bar, 1) / 2 + 22, at = wide < 126 ? 126 : wide;
        slant(m - at, 34, m + at - 8, 50, s_pre.big == RED ? kRed : kGold);
        text(m, 39, s_pre.bar, s_pre.big == RED ? kWhite : kDark, 1, 0, 1);
    } else
        text(m, 38, s_pre.sub, kWhite, 0, 0, 1);
    side_draw(&s_pre.side[0], 1);
    side_draw(&s_pre.side[1], 0);
    if (s_pre.big && _diyCompetitionStart.base.competitionType == 1)
        cup(m, 52);
    else
        text(m, 64, "V", kWhite, 1, 0, 1);
    show(white);
}

/* ---- the cup won ---- */

/* What the picture is made of, kept as the match ends: the pitch round the centre spot, and the team in the shirts it wore. */
enum { CAST_W = 20, CAST_H = 24, POSES = 5, CAST = 17 };
static const int16_t kPose[POSES] = { 27, 28, 29, 3, 33 };      /* (celebrating, three steps; standing; a throw-in's arms over his head) */
typedef struct { uint8_t px[POSES][CAST_W * CAST_H * 4]; int8_t w, h[POSES]; HdPicture hd[POSES]; } Man;
static struct {
    int32_t ready, w, h, cx, cy;
    uint32_t when;
    uint8_t *ground;
    Man man[CAST];
    int32_t men, hd;                            /* hd: the men are HD Sprites' */
    char captain[24], line[64], name[18];
    uint16_t team;
    uint8_t rgb[3], other[3];
} s_won;
static int32_t s_title;                         /* a league match played: is the title won, once the day's other results are in? */

static void man_ready(Man *o, int32_t first, const PlayerFile *pf)
{
    const int32_t set = PlayerLooks_FirstImage(first != 227, pf);     /* (his own hair and skin) */
    for (int32_t k = 0; k < POSES; k++)
        HdSprites_Free(&o->hd[k]);
    memset(o, 0, sizeof *o);
    for (int32_t k = 0; k < POSES; k++) {
        s_won.hd &= HdSprites_MakeImage(&o->hd[k], set + kPose[k], kPose[k] == 33);
        const uint8_t *pix;
        int32_t stride, w, h;
        if (!ModApi_SpritePixels(set + kPose[k], &pix, &stride, &w, &h))
            continue;
        h = h > CAST_H ? CAST_H : h;
        w = w > CAST_W ? CAST_W : w;
        o->h[k] = (int8_t)h;
        for (int32_t y = 0; y < h; y++)
            for (int32_t x = 0; x < w; x++) {
                const uint8_t v = pix[y * stride + x];
                uint8_t *p = &o->px[k][(y * CAST_W + x) * 4];
                if (!v || (kPose[k] == 33 && y < 4 && v <= 3))         /* (the ball he threw) */
                    continue;
                ModApi_PaletteColour(v, &p[0], &p[1], &p[2]);
                p[3] = v == 8 ? 128 : 255;                             /* (8: his shadow) */
            }
    }
}

/* A DIY or preset competition's cup, or a season's: the team kept is a player's -- of two players', the one that won. */
static int32_t players_side(const TeamGame *g)
{
    extern TeamGeneralInfo _topTeamData, _bottomTeamData;
    extern TeamGame *_winningTeamPtr;
    const TeamGeneralInfo *who[2] = { &_topTeamData, &_bottomTeamData };
    int32_t mine = 0, others = 0;
    for (int32_t i = 0; i < 2; i++) {
        const int32_t man = who[i]->playerNumber || who[i]->playerCoachNumber;
        if (who[i]->inGameTeamPtr == g)
            mine = man;
        else
            others = man;
    }
    return mine && (!others || !_winningTeamPtr || _winningTeamPtr == g);
}

static void keep(void)
{
    s_won.ready = 0;
    if (!on() || _gameType == 0 || (_gameType != CAREER && _diyCompetitionStart.base.competitionType != 1) || !ModApi_SettingInt(SLUG, "trophy", 1) || (Mods_IsRig() && !testing()))
        return;
    const TeamGame *g = NULL;
    int32_t first = 0;
    ModMatchTeam t;
    for (int32_t s = 0; s < 2 && !g; s++)
        if (ModApi_MatchTeam(s, &t)) {
            g = strncmp(t.name, (const char *)_topTeamInGame.teamName, 16) == 0 ? &_topTeamInGame : &_bottomTeamInGame;
            first = g == &_topTeamInGame ? 227 : 530;
            if (_gameType == CAREER ? t.team != _selTeamNumber : !players_side(g))
                g = NULL;
        }
    if (!g)
        return;
    s_won.team = t.team;
    snprintf(s_won.name, sizeof s_won.name, "%.17s", t.name);
    int32_t w, h;
    ModApi_ScreenSize(&w, &h);
    free(s_won.ground);
    s_won.ground = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!s_won.ground)
        return;
    s_won.w = w;
    s_won.h = h;
    s_won.cx = 336 - w / 2;
    s_won.cy = 449 - h * 58 / 100;
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            const int32_t wx = s_won.cx + x, wy = s_won.cy + y;
            uint8_t *p = &s_won.ground[(y * w + x) * 4];
            const uint8_t *tile = wx >= 0 && wx < 672 && wy >= 0 && wy < 880 ? _s_pitchFullPtrs[wy / 16 * 42 + wx / 16] : NULL;
            const uint8_t v = tile ? tile[wy % 16 * 16 + wx % 16] : 0;
            if (!SuperPitches_At(v, wx, wy, p))
                ModApi_PaletteColour(v, &p[0], &p[1], &p[2]);
            if (Night_Now())
                Night_Light(wx, wy, p);
            p[3] = 255;
        }
    int32_t best = -1, bestAge = 0, captain = 1;
    s_won.men = 0;
    for (int32_t i = 0; i < 11; i++) {          /* (who has been here longest, of those who finished it) */
        int32_t age = 0;
        const PlayerFile *man = LongBench_Man(g, &g->players[i]);      /* (fullName's order is not the places') */
        const int32_t n = man && _gameType == CAREER ? LivingCareer_Seasons(man->playerName, &age) : 0;
        if (man && _gameType != CAREER)
            age = (uint8_t)man->price;          /* (no years to go by: their best player) */
        if (n > best || (n == best && age > bestAge)) {
            best = n;
            bestAge = age;
            captain = i;
        }
    }
    const PlayerFile *lifts = LongBench_Man(g, &g->players[captain]);
    snprintf(s_won.captain, sizeof s_won.captain, "%.22s", lifts ? (const char *)lifts->playerName : "");
    s_won.hd = HdSprites_On();
    man_ready(&s_won.man[0], first, lifts);
    s_won.men = 1;
    for (int32_t i = 1; i < 16 && s_won.men < CAST; i++)
        if (i != captain) {
            const PlayerFile *man = LongBench_Man(g, &g->players[i]);
            if (man && man->playerName[0])
                man_ready(&s_won.man[s_won.men++], first, man);
        }
    const uint8_t *kit = TeamColors_Worn(g);
    if (kit) {
        uint8_t rgb[2][3];
        MenuLook_SideColours(kit, kit, rgb);
        memcpy(s_won.rgb, rgb[0], 3);
        MenuLook_KitColour(kit[0] ? kit[2] : kit[3], s_won.other);
    }
    s_won.when = ModApi_Ticks();
    s_won.ready = 1;
}

static void match_frame(void)
{
    if (testing() && ModApi_MatchFrames() > 200)
        ModApi_EndMatch();
}
static void match_event(const ModMatchEvent *e)
{
    if (e->kind == MODEVENT_FINAL_WHISTLE)
        keep();
}

static uint32_t s_rnd = 77;
static float rnd(void)
{
    s_rnd = s_rnd * 1664525u + 1013904223u;
    return (float)(s_rnd >> 12) / 1048576.0f;
}

static void man_draw(const Man *o, int32_t k, int32_t x, int32_t y)     /* (his feet's place) */
{
    const int32_t top = y - o->h[k] + 4;
    for (int32_t j = 0; j < o->h[k]; j++)
        for (int32_t i = 0; i < CAST_W; i++) {
            const uint8_t *p = &o->px[k][(j * CAST_W + i) * 4];
            const int32_t sx = x - 6 + i, sy = top + j;
            if (!p[3] || sx < 0 || sy < 0 || sx >= s_w || sy >= s_h)
                continue;
            uint8_t *q = s_px + ((size_t)sy * (size_t)s_w + (size_t)sx) * 4;
            if (p[3] == 255)
                memcpy(q, p, 3);
            else
                for (int32_t c = 0; c < 3; c++)
                    q[c] = (uint8_t)(q[c] * 90 >> 8);
        }
}

/* In HD they are drawn into the picture made bigger (SHARP), where it still shows the grass: its alpha is GRASS there, and what
 * is drawn after them (the paper, the names) is over them. */
enum { SHARP = HD_FINER, GRASS = 1 };
static uint32_t *s_big;
static void hd_draw(const uint8_t *px, int32_t w, int32_t h, int32_t x, int32_t y)     /* (all in the bigger picture's pixels) */
{
    for (int32_t j = 0; j < h; j++)
        for (int32_t i = 0; i < w; i++) {
            const uint8_t *p = px + (j * w + i) * 4;
            const int32_t sx = x + i, sy = y + j;
            if (!p[3] || sx < 0 || sy < 0 || sx >= s_w * SHARP || sy >= s_h * SHARP ||
                s_px[((size_t)(sy / SHARP) * (size_t)s_w + (size_t)(sx / SHARP)) * 4 + 3] != GRASS)
                continue;
            uint8_t *q = (uint8_t *)&s_big[(size_t)sy * (size_t)(s_w * SHARP) + (size_t)sx];
            for (int32_t c = 0; c < 3; c++)
                q[c] = (uint8_t)((q[c] * (255 - p[3]) + p[c] * p[3]) / 255);
        }
}
static void man_hd(const Man *o, int32_t k, int32_t x, int32_t y, float up)      /* (as man_draw; up: pixels of the game's) */
{
    const HdPicture *p = &o->hd[k];
    hd_draw(p->rgba, p->w * SHARP + 2, p->h * SHARP + 2, (x - 6 - HD_ROOM_X) * SHARP - 1, (y - o->h[k] + 4 - HD_ROOM_Y) * SHARP - 1 - (int32_t)(up * SHARP));
}

/* Our cup as it is on the line-ups' screen, 48 x 40 with alpha: his, in HD. */
enum { CUP_W = 48, CUP_H = 40 };
static const uint8_t *cup_hd(void)
{
    static uint8_t px[CUP_W * CUP_H * 4];
    uint8_t *const was = s_px;
    const int32_t w = s_w, h = s_h;
    s_px = px;
    s_w = CUP_W;
    s_h = CUP_H;
    memset(px, 0, sizeof px);
    cup(CUP_W / 2 - 1, 1);
    s_px = was;
    s_w = w;
    s_h = h;
    return px;
}

/* The men of the moment, `t` seconds into it: behind him, himself, in front. */
/* The photographers before them (HD only), their flashes going off from the lift on. */
static void flash_draw(int32_t x, int32_t y, float a)
{
    enum { R = 30 };
    for (int32_t j = -R; j <= R; j++)
        for (int32_t i = -R; i <= R; i++) {
            const int32_t sx = x + i, sy = y + j;
            const float dx = (float)(i < 0 ? -i : i), dy = (float)(j < 0 ? -j : j), d = SDL_sqrtf(dx * dx + dy * dy) / R;
            const float ray = 0.55f * (dx < dy ? 1 - dx / 2.4f - dy / R : 1 - dy / 2.4f - dx / R), glow = d < 1 ? (1 - d) * (1 - d) * 0.8f + (d < 0.22f ? (0.22f - d) * 4 : 0) : 0;
            float k = (ray > glow ? ray : glow) * a;
            if (k <= 0 || sx < 0 || sy < 0 || sx >= s_w * SHARP || sy >= s_h * SHARP)
                continue;
            k = k > 1 ? 1 : k;
            uint8_t *q = (uint8_t *)&s_big[(size_t)sy * (size_t)(s_w * SHARP) + (size_t)sx];
            q[0] = (uint8_t)(q[0] + (255 - q[0]) * k);
            q[1] = (uint8_t)(q[1] + (253 - q[1]) * k);
            q[2] = (uint8_t)(q[2] + (238 - q[2]) * k);
        }
}
static void press_draw(float t)
{
    static const struct { int16_t x, y; uint8_t left; float every, at; } kPress[5] = {
        { -96, 47, 0, 1.15f, 0.10f }, { -62, 53, 0, 0.90f, 0.55f }, { -26, 57, 0, 1.40f, 0.30f }, { 32, 53, 1, 1.05f, 0.75f }, { 68, 48, 1, 0.95f, 0.20f } };
    const int32_t m = s_w / 2, spot = 449 - s_won.cy;
    for (int32_t pass = 0; pass < 2; pass++)
        for (int32_t i = 0; i < 5; i++) {
            const HdPicture *p = HdGround_Press(kPress[i].left);
            const int32_t x = m + kPress[i].x, y = spot + kPress[i].y - 15;
            if (!p)
                continue;
            if (!pass) {
                hd_draw(p->rgba, p->w * SHARP + 2, p->h * SHARP + 2, x * SHARP - 1, y * SHARP - 1);
                continue;
            }
            const float turn = (t - 1.2f) / kPress[i].every + kPress[i].at, u = (turn - (float)(int32_t)turn) * kPress[i].every;
            if (t > 1.2f && u < 0.26f)
                flash_draw((x + (kPress[i].left ? 6 : 11)) * SHARP, y * SHARP + 10, u < 0.04f ? u / 0.04f : 1 - (u - 0.04f) / 0.22f);
        }
}

static void cast_draw(float t, int32_t hd)
{
    const int32_t m = s_w / 2, spot = 449 - s_won.cy, lifted = t > 1.2f;
    for (int32_t row = 0; row < 3; row++) {
        if (row == 1) {
            const int32_t top = spot + 4 - s_won.man[0].h[4] + 4, rise = lifted ? top - 7 + (t < 1.35f ? 4 : 0) : spot - 5;
            if (hd) {
                man_hd(&s_won.man[0], lifted ? 4 : 3, m, spot + 4, 0);
                hd_draw(cup_hd(), CUP_W, CUP_H, (m - 6) * SHARP - 5, (rise + 1) * SHARP);
            } else {
                man_draw(&s_won.man[0], lifted ? 4 : 3, m, spot + 4);
                picture(m - 6, rise, MenuLook_Trophy(), 12, 12);
            }
            continue;
        }
        for (int32_t i = 1; i < s_won.men; i++) {
            if ((i > 8) != (row == 2))
                continue;
            const int32_t k = row ? i - 9 : i - 1, side = k & 1 ? 1 : -1;
            const int32_t x = m + side * ((row ? 17 : 26) + k / 2 * 20) + i * 7 % 5 - 2, y = spot + (row ? 21 : -3) + i * 5 % 7;
            const float beat = t * 7.0f + (float)i * 1.7f;
            const int32_t step = (int32_t)beat, up = lifted && step % 4 == 1, pose = lifted ? (const int8_t[4]){ 0, 1, 0, 2 }[step & 3] : 3;
            if (hd)
                man_hd(&s_won.man[i], pose, x, y, up ? 2.6f * SDL_sinf((beat - (float)step) * 3.14159f) : 0);
            else
                man_draw(&s_won.man[i], pose, x, y - (up ? 2 : 0));
        }
    }
    if (hd)
        press_draw(t);
}

/* The crowd as at a goal: the match's sounds are put back for it, then the menus' music. */
static void cheer(int32_t start)
{
    extern uint16_t _menuMusic;
    extern void ClearAudioActiveFlag(void), LoadSfxResources(void), EnsureSfxLoadedAndStart(void), InitMenuMusic(void), TryPlayMusic(void), PlaySample(uint16_t preset);
    if (start) {
        ClearAudioActiveFlag();                 /* (the menus' music gone at once, under the roar) */
        LoadSfxResources();
        EnsureSfxLoadedAndStart();
        AudioSDL_CutsceneSolo(0);
        DOS_SOUND(DOS_EV_MATCH_START, 0);       /* (the PC's sounds, where those are chosen or the only ones) */
        DOS_SOUND(DOS_EV_GOAL_CROWD, 0);
        if (!DosSound_Live())
            PlaySample(SFX_PRESET_NOT_TRAINING_2);    /* (as PlayGoalReplayBottomSample) */
        return;
    }
    DOS_SOUND(DOS_EV_MATCH_END, 0);
    if (_menuMusic) {
        InitMenuMusic();
        TryPlayMusic();
    }
}

/* The moment itself: ten seconds or so, or until a press. */
static void moment(const char *words, const char *under)
{
    enum { BITS = 1300 };
    static struct { float x, y, to, v, sway, at; uint8_t kind, wide; } bit[BITS];
    const char *no = ModApi_CutsceneBlocked(testing() ? 2 : 1);
    if (!s_won.ready || no || !ModApi_SettingInt(SLUG, "trophy", 1)) {
        fprintf(stderr, "[big match] no trophy moment: %s\n", no ? no : "nothing kept");
        s_won.ready = 0;
        return;
    }
    s_won.ready = 0;
    s_pre.up = 0;
    if (!begin())
        return;
    s_w = s_won.w;
    s_h = s_won.h;
    if (s_pxSize != s_w * s_h) {
        free(s_px);
        s_pxSize = s_w * s_h;
        s_px = (uint8_t *)malloc((size_t)s_pxSize * 4);
        if (!s_px)
            return;
    }
    uint32_t *sharp = (uint32_t *)malloc((size_t)s_pxSize * SHARP * SHARP * 4);
    if (!sharp)
        return;
    fprintf(stderr, "[big match] %s (%s)\n", words, s_won.captain);
    const Rgb club = { s_won.rgb[0], s_won.rgb[1], s_won.rgb[2] };
    const Rgb paper[4] = { mix(club, kWhite, 40), { s_won.other[0], s_won.other[1], s_won.other[2] }, kGold, kWhite };
    const int32_t m = s_w / 2;
    s_big = sharp;
    for (size_t i = 3; i < (size_t)s_pxSize * 4; i += 4)
        s_won.ground[i] = GRASS;
    for (int32_t i = 0; i < BITS; i++) {
        bit[i].x = rnd() * (float)s_w;
        bit[i].to = rnd() * (float)(s_h + 20);
        bit[i].v = 34 + rnd() * 34;
        bit[i].y = 0;
        bit[i].at = 1.3f + rnd() * 6.0f;
        bit[i].sway = rnd() * 6.28f;
        bit[i].kind = (uint8_t)(rnd() * 4);
        bit[i].wide = (uint8_t)(rnd() * 3);
    }
    ModApi_CutsceneBegin();
    ModApi_CutsceneFrameHD(s_px, s_w, s_h, s_w, s_h, 0, 1);     /* (black, while the sounds are fetched) */
    cheer(1);
    const uint32_t from = ModApi_Ticks();
    for (;;) {
        const float t = (float)(ModApi_Ticks() - from) / 1000.0f;
        if (t > 11.0f)
            break;
        memcpy(s_px, s_won.ground, (size_t)s_w * (size_t)s_h * 4);
        if (!s_won.hd)
            cast_draw(t, 0);
        for (int32_t i = 0; i < BITS; i++) {
            const float dt = t - bit[i].at;
            if (dt < 0)
                continue;
            const float fell = dt * bit[i].v, left = bit[i].to - fell;
            if (left < 0)                               /* (down: gone, none lies on the pitch) */
                continue;
            const int32_t x = (int32_t)(bit[i].x + 5.0f * SDL_sinf(dt * 2.4f + bit[i].sway)), y = (int32_t)fell - 2;
            const int32_t turn = (int32_t)(dt * 6.0f + bit[i].sway) & 3;
            const Rgb c = mix(paper[bit[i].kind], (Rgb){ 0, 0, 0 }, turn == 1 ? 70 : 0);
            if (left < 7 && ((x ^ y) & 1))
                continue;
            box(x, y, x + (turn & 1 ? 1 : 2), y + 1 + (bit[i].wide == 2), c);
        }
        if (t > 1.6f && !s_won.hd) {
            const int32_t wide = text_w(words, 1) / 2 + 26, half = wide < 150 ? 150 : wide, y = s_h - 50;
            const int32_t light = (club.r * 30 + club.g * 59 + club.b * 11) / 100 > 150;
            bar(m - half, y, m + half - 11, y + 22, club);
            slant(m - half - 10, y, m - half - 3, y + 22, kGold);
            slant(m + half - 8, y, m + half - 1, y + 22, kGold);
            text(m, y + 7, words, light ? kDark : kWhite, 1, 0, 1);
            char line[120];
            snprintf(line, sizeof line, "CAPTAIN: %s     %s", s_won.captain, under);
            const int32_t w2 = text_w(line, 0) / 2 + 14;
            slant(m - w2, y + 23, m + w2 - 6, y + 35, kDark);
            text(m, y + 26, line, kWhite, 0, 0, 1);
        }
        const float in = t * 2.5f, off = (11.0f - t) * 2.0f, level = in < off ? in : off;
        for (int32_t y = 0; y < s_h * SHARP; y++) {     /* (each pixel made bigger here: shown sharp, as the match is) */
            uint32_t *o = sharp + (size_t)y * (size_t)(s_w * SHARP);
            if (y % SHARP) {
                memcpy(o, o - s_w * SHARP, (size_t)(s_w * SHARP) * 4);
                continue;
            }
            const uint32_t *in = (const uint32_t *)(const void *)s_px + (size_t)(y / SHARP) * (size_t)s_w;
            for (int32_t x = 0; x < s_w; x++)
                for (int32_t k = 0; k < SHARP; k++)
                    *o++ = in[x] | 0xFF000000u;
        }
        if (s_won.hd)
            cast_draw(t, 1);
        if (t > 1.6f && s_won.hd) {             /* (his name and theirs, over all of it) */
            static HdTvList l;
            char line[120];
            const HdTvRgb c = FINE(club), dark = { 34, 36, 42 };
            const int32_t light = (club.r * 30 + club.g * 59 + club.b * 11) / 100 > 150;
            const float in = fminf(1, (t - 1.6f) * 4), y = (float)s_h - 50 + 52 * (1 - in) * (1 - in);
            float half = fminf(HdTv_TextWidth(14, words), 330) / 2 + 26;
            half = half < 150 ? 150 : half;
            l.n = 0;
            HdTv_Block(&l, (float)m - half, y, (float)m + half - 11, y + 22, 11, c, c, 255, HDTV_GLOSS);
            HdTv_Block(&l, (float)m - half - 10, y, (float)m - half - 3, y + 22, 11, FINE(kGold), FINE(kGold), 255, HDTV_GLOSS);
            HdTv_Block(&l, (float)m + half - 8, y, (float)m + half - 1, y + 22, 11, FINE(kGold), FINE(kGold), 255, HDTV_GLOSS);
            HdTv_Text(&l, (float)m, y + 11, HdTv_TextWidth(14, words) > 330 ? 11.2f : 14, words, light ? FINE(kDark) : FINE(kWhite), 0);
            snprintf(line, sizeof line, "CAPTAIN: %s     %s", s_won.captain, under);
            const float w2 = HdTv_TextWidth(9.2f, line) / 2 + 14;
            HdTv_Block(&l, (float)m - w2, y + 23, (float)m + w2 - 6, y + 35, 6, dark, dark, 255, HDTV_GLOSS);
            HdTv_Text(&l, (float)m, y + 29, 9.2f, line, FINE(kWhite), 0);
            HdTv_Paint(&l, sharp, s_w * SHARP, s_h * SHARP, SHARP);
        }
        if (ModApi_CutsceneFrameHD((const uint8_t *)sharp, s_w * SHARP, s_h * SHARP, s_w, s_h, level >= 1 ? 256 : level > 0 ? (int32_t)(level * 256) : 0, 1) && t > 0.8f)
            break;
    }
    cheer(0);
    ModApi_CutsceneEnd();
    free(sharp);
}

static int32_t recent(void) { return s_won.ready && ModApi_Ticks() - s_won.when < 600000; }

void BigMatches_CupDecided(const TeamFileEx *a, const TeamFileEx *b, int32_t played, uint16_t winner)
{
    char words[80], under[64], name[40];
    if (!on() || !played || !recent() || winner != s_won.team)
        return;
    if (_gameType == CAREER && (winner != _selTeamNumber || (a != &_careerTeam && b != &_careerTeam) || _isNationalSelector))
        return;
    const char *of = _gameType == CAREER ? champions_of() : NULL, *us = _gameType == CAREER ? (const char *)_careerTeam.team.teamName : s_won.name;
    snprintf(name, sizeof name, "%.35s", (const char *)_diyCompetitionStart.base.competitionName);
    if (of)
        snprintf(words, sizeof words, "%.17s ARE CHAMPIONS OF %s", us, of);
    else
        snprintf(words, sizeof words, "%.17s WIN THE %s", us, name);
    snprintf(under, sizeof under, "%s", s_won.line);
    moment(words, under);
}

/* The title: mine once nobody can catch me, today's results in or not. */
static int32_t title_won(const DIYCompetitionEx *c)
{
    Table t;
    int32_t maybe, up, down;
    return table_of(c, _selTeamNumber, &t) && league_rules(c, &maybe, &up, &down) && t.row[t.me].played * 2 > t.total &&
           (could_catch(&t) == 0 || (t.row[t.me].played == t.total && s_title == 2 && FindTeamInDIY(_selTeamNumber, (DIYCompetition *)&c->base) == 0));
}
static void title_moment(const DIYCompetitionEx *c)
{
    char words[80], under[64];
    snprintf(words, sizeof words, "%.17s ARE CHAMPIONS", (const char *)_careerTeam.team.teamName);
    snprintf(under, sizeof under, "%.35s", (const char *)c->base.competitionName);
    s_title = 0;
    moment(words, under);
}

/* (Pitch Invasion) Won with this match, whatever the others do: the table is still as it was before it. The mod on or off. */
int32_t BigMatches_WonNow(void)
{
    extern TeamGame *_winningTeamPtr;
    extern TeamGeneralInfo _topTeamData, _bottomTeamData;
    const TeamGeneralInfo *who[2] = { &_topTeamData, &_bottomTeamData };
    if (getenv("SWOS_INVASION_TEST"))
        return _winningTeamPtr ? _winningTeamPtr == &_bottomTeamInGame : -1;
    if (_trainingGame || !_gameTeam1 || !_gameTeam2)
        return -1;
    if (BigMatches_Final()) {
        for (int32_t i = 0; i < 2 && _winningTeamPtr; i++)
            if (who[i]->inGameTeamPtr == _winningTeamPtr && (who[i]->playerNumber || who[i]->playerCoachNumber))
                return _winningTeamPtr == &_bottomTeamInGame;
        return -1;
    }
    const DIYCompetitionEx *c = &_diyCompetitionStart;
    const uint16_t a = id_of(_gameTeam1), b = id_of(_gameTeam2);
    const TeamGame *me = NULL;
    ModMatchTeam m;
    Table t;
    int32_t maybe, up, down;
    if (_gameType != CAREER || _isNationalSelector || (a != _selTeamNumber && b != _selTeamNumber) ||
        *(const uint16_t *)&c->base.compSlot != 0 || !table_of(c, _selTeamNumber, &t) || !league_rules(c, &maybe, &up, &down) ||
        t.row[t.me].played >= t.total)
        return -1;
    for (int32_t s = 0; s < 2 && !me; s++)
        if (ModApi_MatchTeam(s, &m) && m.team == _selTeamNumber)
            me = strncmp(m.name, (const char *)_topTeamInGame.teamName, 16) == 0 ? &_topTeamInGame : &_bottomTeamInGame;
    if (!me || (_winningTeamPtr && _winningTeamPtr != me))
        return -1;
    const Table now = after(&t, row_of(c, a == _selTeamNumber ? b : a, t.n), _winningTeamPtr ? t.win : 1, _winningTeamPtr ? 0 : 1);
    const int32_t before = could_catch(&t), left = could_catch(&now);
    if ((before > 0 && left == 0) || (up > 0 && before >= up && left < up))
        return me == &_bottomTeamInGame;
    return -1;
}

static int32_t s_hadTitle;                      /* (it was won before this match) */
static void career_event(const ModCareerEvent *e)
{
    if (e->kind != MODCAREER_MATCH || !on() || _isNationalSelector || *(const uint16_t *)&_diyCompetitionStart.base.compSlot != 0 || !recent())
        return;
    if (testing()) {
        title_moment(&_diyCompetitionStart);
        return;
    }
    s_title = !s_hadTitle;
    if (s_title && title_won(&_diyCompetitionStart))
        title_moment(&_diyCompetitionStart);
}
void BigMatches_Hub(void)
{
    if (!s_title || !recent() || _isNationalSelector)
        return;
    const DIYCompetitionEx *c = (const DIYCompetitionEx *)&_primaryCompetitionBuf;
    Table t;
    s_title = 0;
    if (table_of(c, _selTeamNumber, &t)) {
        int32_t all = 1;                        /* (the season over: the table's first is the champion) */
        for (int32_t i = 0; i < t.n; i++)
            all &= t.row[i].played == t.total;
        s_title = all ? 2 : 1;
        if (title_won(c)) {
            title_moment(c);
            return;
        }
    }
    s_title = 0;
}

static void match_start(void)
{
    Table t;
    int32_t maybe, up, down;
    s_won.ready = s_title = 0;
    s_hadTitle = _gameType == CAREER && table_of(&_diyCompetitionStart, _selTeamNumber, &t) && league_rules(&_diyCompetitionStart, &maybe, &up, &down) &&
                 could_catch(&t) == 0;
}
static void match_ended(const ModMatchResult *r)
{
    ModMatchTeam a, b;
    s_won.line[0] = 0;
    if (r->quit)
        s_won.ready = 0;
    else if (ModApi_MatchTeam(0, &a) && ModApi_MatchTeam(1, &b))
        snprintf(s_won.line, sizeof s_won.line, "%.17s %d-%d %.17s%s", a.name, (int)r->goals[0], (int)r->goals[1], b.name,
                 r->penaltyGoals[0] != r->penaltyGoals[1] ? " ON PENALTIES" : "");
}

const ModDef ModDef_bigmatches = {
    .slug = SLUG,
    .frameUnder = pre_draw,
    .matchStart = match_start,
    .matchFrame = match_frame,
    .matchEvent = match_event,
    .matchEnded = match_ended,
    .careerNew = career_new,
    .careerSave = career_save,
    .careerLoad = career_load,
    .careerEvent = career_event,
};

#endif /* SWOS_SDL_BUILD */
