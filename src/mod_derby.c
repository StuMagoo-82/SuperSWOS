/*
 * mod_derby.c -- Derby Days (SuperSWOS, bin/mods/derbydays): rivals' matches are an occasion. Copyright (C) 2026
 * Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * Who the rivals are is rivals.txt, for every world; a club beaten by the manager's, or that beat it, in a cup final is
 * one too for three seasons (a grudge). In a derby, a friendly or a career's:
 *
 *   - the supporters light flares: coloured smoke, each end its team's shirt, at the kick-offs, after a goal at the end
 *     of those who scored, and now and then;
 *   - in a big one a flare may come on to the pitch (about one derby in four), beside a goal, after a goal: it burns
 *     out there;
 *   - the crowd is louder and more of it is on its feet;
 *   - its name stands over the kick-off and on the screen before the match, with the record against them; the career's
 *     fixtures say DERBY, its news the result.
 *
 * Atmosphere only: nothing here is seen by the match. What is drawn is drawn over the finished frame, or into the frame
 * after the pitch and before the sprites; its clock is real time and its chances are its own (never Rand()), so a match
 * plays the same with the mod off. The career keeps its records in its own section of the save, and only once there is
 * one; nothing else of the career is changed.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "world_edit.h"
#include "tv_graphics.h"
#include "game_types.h"
#include "gfx.h"
#include "world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "derbydays"

extern TeamFileEx _careerTeam;
extern TeamFileEx *_playMatchTeam1Ptr, *_playMatchTeam2Ptr;
extern uint16_t   _gameType, _selTeamNumber, _currentSeasonShowing, _fansSidesSwapped;
extern uint8_t    _pitchChunkyBuffer[];
extern void       LivingCareer_Say(int32_t good, const char *text);
extern int32_t    LivingCareer_On(void);
extern int32_t    Mods_IsOn(const char *id);
extern int32_t    Mods_IsRig(void);
extern void       AudioSDL_CrowdBoost(int32_t percent);

enum { CAREER = 4, BIG = 2, LOCAL = 1, GRUDGE_YEARS = 3 };

static int32_t mod_on(void) { return Mods_IsOn(SLUG); }
static int32_t setting(const char *key) { return ModApi_SettingInt(SLUG, key, 1); }

/* its own chances */
static uint32_t s_rnd = 0x5bd1e995u;
static int32_t rnd(int32_t n)
{
    s_rnd ^= s_rnd << 13;
    s_rnd ^= s_rnd >> 17;
    s_rnd ^= s_rnd << 5;
    return n > 0 ? (int32_t)(s_rnd % (uint32_t)n) : 0;
}
static float frnd(float from, float to) { return from + (to - from) * (float)rnd(10000) / 10000.0f; }

/* ---- who the rivals are ---- */

typedef struct { char files[12], a[56], b[56], title[28]; uint8_t size; } Rivals;
static Rivals *s_rivals;
static int32_t s_rivalsN;

static void rivals_file(const char *path)
{
    static int32_t cap;
    char *text = (char *)ModApi_ReadFile(path, NULL);
    for (char *p = text; p && *p; p++)  /* (the game's names are capitals; a player's own file may not be) */
        *p = *p >= 'a' && *p <= 'z' ? (char)(*p - 32) : *p;
    for (char *line = text && !strncmp(text, "\xEF\xBB\xBF", 3) ? text + 3 : text; line && *line;) {
        char *end = line + strcspn(line, "\r\n"), *f[5];
        const int32_t more = *end != 0;
        int32_t n = 0;
        *end = 0;
        for (char *p = line; *line != '#' && p && n < 5; n++) {
            f[n] = p;
            if ((p = strchr(p, '|')) != NULL)
                *p++ = 0;
        }
        if (n == 5) {
            if (s_rivalsN == cap) {
                Rivals *bigger = (Rivals *)realloc(s_rivals, (size_t)(cap + 128) * sizeof *bigger);
                if (!bigger)
                    break;
                s_rivals = bigger;
                cap += 128;
            }
            Rivals *r = &s_rivals[s_rivalsN++];
            snprintf(r->files, sizeof r->files, "%s", f[0]);
            snprintf(r->a, sizeof r->a, "%s", f[1]);
            snprintf(r->b, sizeof r->b, "%s", f[2]);
            snprintf(r->title, sizeof r->title, "%s", f[4]);
            r->size = atoi(f[3]) >= BIG ? BIG : LOCAL;
        }
        line = end + more;
    }
    free(text);
}

/* The player's own first (Documents\\SWOS\\SuperSWOS-rivals.txt: an update of the game never writes there), so that a
 * line of his goes before the mod's for the same two clubs. */
static void rivals_read(void)
{
    extern const char *swos_user_dir(void);
    static int32_t read;
    const char *dir = ModApi_ModDir(SLUG);
    char path[1200];
    if (read || !dir)
        return;
    read = 1;
    if (!Mods_IsRig()) {
        snprintf(path, sizeof path, "%s/SuperSWOS-rivals.txt", swos_user_dir());
        rivals_file(path);
        if (s_rivalsN)
            fprintf(stderr, "[derby] %d rivalries of the player's own\n", (int)s_rivalsN);
    }
    snprintf(path, sizeof path, "%s/rivals.txt", dir);
    rivals_file(path);
    fprintf(stderr, "[derby] %d rivalries\n", (int)s_rivalsN);
}

/* `one` is in the list: "4,41" a file, "AJAX/AJAX AMSTERDAM" a name. */
static int32_t in_list(const char *list, char sep, const char *one)
{
    const size_t n = strlen(one);
    for (const char *p = list; n && p; p = strchr(p, sep), p = p ? p + 1 : p)
        if (!strncmp(p, one, n) && (p[n] == sep || !p[n]))
            return 1;
    return 0;
}

/* the career's: the clubs met in a final, and the record against each rival */
typedef struct { uint16_t us, them; int16_t played, won, drawn, lost; } Record;
typedef struct { uint16_t us, them; int16_t until; } Grudge;
enum { RECORDS = 64, GRUDGES = 12 };
static Record  s_record[RECORDS];
static Grudge  s_grudge[GRUDGES];
static int32_t s_records, s_grudges;
static uint16_t s_last;                 /* whom the career team played last */

static int32_t grudge(uint16_t them)
{
    for (int32_t i = 0; i < s_grudges; i++)
        if (s_grudge[i].us == _selTeamNumber && s_grudge[i].them == them && (int16_t)_currentSeasonShowing <= s_grudge[i].until)
            return 1;
    return 0;
}

static const Record *record_of(uint16_t them)
{
    for (int32_t i = 0; i < s_records; i++)
        if (s_record[i].us == _selTeamNumber && s_record[i].them == them)
            return &s_record[i];
    return NULL;
}

static const char kGrudge[] = "GRUDGE MATCH";
/* Two teams (file << 8 | ordinal, and their names): BIG or LOCAL, with its name; 0 no derby. */
static int32_t derby(uint16_t idA, const char *nameA, uint16_t idB, const char *nameB, const char **title)
{
    char a[20], b[20], file[8];
    if (!mod_on())
        return 0;
    rivals_read();
    snprintf(a, sizeof a, "%.17s", WorldEdit_RealName(idA, nameA));     /* (rivals still, whatever EDIT WORLD calls them) */
    snprintf(b, sizeof b, "%.17s", WorldEdit_RealName(idB, nameB));
    const int32_t fa = World_FileCountry((uint8_t)(idA >> 8)), fb = World_FileCountry((uint8_t)(idB >> 8));
    snprintf(file, sizeof file, "%d", (int)fa);
    for (int32_t i = 0; i < s_rivalsN && fa == fb; i++) {
        const Rivals *r = &s_rivals[i];
        if (in_list(r->files, ',', file) && ((in_list(r->a, '/', a) && in_list(r->b, '/', b)) ||
                                             (in_list(r->a, '/', b) && in_list(r->b, '/', a)))) {
            *title = r->title;
            return r->size;
        }
    }
    if (_gameType == CAREER && ((idA == _selTeamNumber && grudge(idB)) || (idB == _selTeamNumber && grudge(idA)))) {
        *title = kGrudge;
        return LOCAL;
    }
    return 0;
}

/* Two clubs of a great rivalry (the living career's job offers). */
int32_t DerbyDays_Great(uint16_t a, const char *nameA, uint16_t b, const char *nameB)
{
    const char *title;
    return derby(a, nameA, b, nameB, &title) == BIG;
}

static uint16_t id_of(const TeamFileEx *t) { return (uint16_t)(t->team.countryNumber << 8 | t->team.teamOrdinal); }
static int32_t derby_teams(const TeamFileEx *a, const TeamFileEx *b, const char **title)
{
    return a && b ? derby(id_of(a), (const char *)a->team.teamName, id_of(b), (const char *)b->team.teamName, title) : 0;
}

/* The career's fixtures (menus.c): DERBY, or GRUDGE, by the opponent's name, in the room there is. Kept till the menu
 * is drawn: the next match's blue bar is painted after its row is made out. */
static struct { int16_t x, y; const char *text; } s_mark[16];
static int32_t s_marks;
void DerbyDays_FixtureMark(const TeamFileEx *a, const TeamFileEx *b, const char *shown, int32_t nameX, int32_t y)
{
    const char *title;
    if (s_marks >= 16 || !derby_teams(a, b, &title))
        return;
    const int32_t again = !strcmp(title, kGrudge);
    const char *const word = again ? "GRUDGE" : "DERBY", *const letter = again ? "G" : "D";
    /* (inside the row, whose right edge is at 330 here: past it the word would stay behind when the list moves. Closer to
     * a long name, or the letter alone, or nothing) */
    enum { EDGE = 327 };
    const int32_t end = nameX + ModApi_TextWidth(shown, 1), w = ModApi_TextWidth(word, 1), one = ModApi_TextWidth(letter, 1);
    const int32_t whole = end + 5 + w <= EDGE;
    if (end + 3 + one > EDGE)
        return;
    s_mark[s_marks].text = whole ? word : letter;
    s_mark[s_marks].x = (int16_t)(!whole ? EDGE - one : end + 15 + w <= EDGE ? end + 15 : EDGE - w);
    s_mark[s_marks++].y = (int16_t)y;
}

static void marks_drawn(void)
{
    for (int32_t i = 0; i < s_marks; i++)
        ModApi_DrawText(s_mark[i].x, s_mark[i].y, 15, s_mark[i].text, 1);
    s_marks = 0;
}

/* The list moves by itself (menus.c ContestMenuScrollUp): the marks of the old rows forgotten, the new ones drawn with them. */
void DerbyDays_FixtureMarks(int32_t draw)
{
    if (draw && mod_on())
        marks_drawn();
    s_marks = 0;
}

/* The career team's match is over, however it was played (career_status.c): its score, and who won it (on penalties
 * too): 1 we did, -1 they, 0 a draw. */
void DerbyDays_Result(const TeamFileEx *them, int32_t ours, int32_t theirs, int32_t won)
{
    const char *title;
    if (_gameType != CAREER || !mod_on() || !them)
        return;
    s_last = id_of(them);
    if (!derby_teams(&_careerTeam, them, &title))
        return;
    Record *r = (Record *)record_of(s_last);
    if (!r) {
        if (s_records == RECORDS) {
            memmove(s_record, s_record + 1, (RECORDS - 1) * sizeof *s_record);
            s_records--;
        }
        r = &s_record[s_records++];
        memset(r, 0, sizeof *r);
        r->us = _selTeamNumber;
        r->them = s_last;
    }
    r->played++;
    r->won = (int16_t)(r->won + (won > 0));
    r->lost = (int16_t)(r->lost + (won < 0));
    r->drawn = (int16_t)(r->drawn + !won);
    if (LivingCareer_On()) {
        char t[170];
        snprintf(t, sizeof t, "%s: %.16s %d, %.16s %d. %s AGAINST THEM: WON %d, DRAWN %d, LOST %d.", title,
                 (const char *)_careerTeam.team.teamName, (int)ours, (const char *)them->team.teamName, (int)theirs,
                 won && ours == theirs ? (won > 0 ? "YOU WON IT ON PENALTIES." : "LOST ON PENALTIES.") :
                 won > 0 ? "BRAGGING RIGHTS ARE YOURS." : won < 0 ? "THE FANS ARE GUTTED." : "HONOURS EVEN.",
                 (int)r->won, (int)r->drawn, (int)r->lost);
        LivingCareer_Say(won > 0, t);
    }
}

static void career_event(const ModCareerEvent *e)
{
    const char *title;
    if (e->kind != MODCAREER_CUP_FINAL || !s_last || grudge(s_last))
        return;
    char name[20] = "";
    ModApi_CareerTeamName(s_last, name, sizeof name);
    if (derby(_selTeamNumber, (const char *)_careerTeam.team.teamName, s_last, name, &title))
        return;                         /* (rivals already) */
    if (s_grudges == GRUDGES) {
        memmove(s_grudge, s_grudge + 1, (GRUDGES - 1) * sizeof *s_grudge);
        s_grudges--;
    }
    s_grudge[s_grudges++] = (Grudge){ _selTeamNumber, s_last, (int16_t)(_currentSeasonShowing + GRUDGE_YEARS) };
    if (LivingCareer_On() && name[0]) {
        char t[120];
        snprintf(t, sizeof t, "AFTER THAT FINAL THERE IS BAD BLOOD WITH %s: THE NEXT MEETINGS ARE GRUDGE MATCHES.", name);
        LivingCareer_Say(0, t);
    }
}

static void career_new(void)
{
    s_records = s_grudges = 0;
    s_last = 0;
}

static void career_save(ModJsonWriter *out)
{
    if (!s_records && !s_grudges)
        return;
    ModJson_Printf(out, "\"records\":[");
    for (int32_t i = 0; i < s_records; i++)
        ModJson_Printf(out, "%s%d,%d,%d,%d,%d,%d", i ? "," : "", (int)s_record[i].us, (int)s_record[i].them, (int)s_record[i].played,
                       (int)s_record[i].won, (int)s_record[i].drawn, (int)s_record[i].lost);
    ModJson_Printf(out, "],\"grudges\":[");
    for (int32_t i = 0; i < s_grudges; i++)
        ModJson_Printf(out, "%s%d,%d,%d", i ? "," : "", (int)s_grudge[i].us, (int)s_grudge[i].them, (int)s_grudge[i].until);
    ModJson_Printf(out, "]");
}

/* A list of numbers in the section: how many were read. */
static int32_t numbers(const char *json, int32_t len, const char *key, int32_t *to, int32_t most)
{
    int32_t n = 0;
    char *text = json && len > 0 ? (char *)malloc((size_t)len + 1) : NULL;
    if (!text)
        return 0;
    memcpy(text, json, (size_t)len);
    text[len] = 0;
    char *p = strstr(text, key);
    p = p ? strchr(p, '[') : NULL;
    while (p && *p != ']' && n < most) {
        char *end;
        p++;
        const long v = strtol(p, &end, 10);
        if (end == p)
            break;
        to[n++] = (int32_t)v;
        p = end + strspn(end, " \t\r\n");
        if (*p != ',')
            break;
    }
    free(text);
    return n;
}

static void career_load(const char *json, int32_t len)
{
    int32_t v[RECORDS * 6];
    career_new();
    int32_t n = numbers(json, len, "\"records\"", v, RECORDS * 6);
    for (int32_t i = 0; i + 6 <= n; i += 6)
        s_record[s_records++] = (Record){ (uint16_t)v[i], (uint16_t)v[i + 1], (int16_t)v[i + 2], (int16_t)v[i + 3], (int16_t)v[i + 4], (int16_t)v[i + 5] };
    n = numbers(json, len, "\"grudges\"", v, GRUDGES * 3);
    for (int32_t i = 0; i + 3 <= n; i += 3)
        s_grudge[s_grudges++] = (Grudge){ (uint16_t)v[i], (uint16_t)v[i + 1], (int16_t)v[i + 2] };
}

/* ---- the match: its flares and their smoke ---- */

enum { FLARES = 40, PUFFS = 1000, WORLD_W = 672 };

typedef struct { uint8_t r, g, b; } Rgb;
typedef struct {
    uint8_t  used, onPitch, side;
    float    x, y, fromX, fromY;        /* where it burns; a thrown one: from where */
    uint32_t at, out;                   /* lit (a thrown one: in the air till at + FLIGHT), burnt out */
    uint32_t next;                      /* its next puff */
} Flare;
typedef struct { float x, y, vx, vy, size, grow; uint32_t born; uint16_t life; uint8_t used, side, shape, alpha; int8_t shade; } Puff;

enum { FLIGHT = 1100 };
static Flare    s_flare[FLARES];
static Puff     s_puff[PUFFS];
static int32_t  s_nextPuff;
static int32_t  s_size;                 /* the match's: BIG, LOCAL, 0 no derby */
static const char *s_title;
int32_t DerbyDays_Size(void) { return setting("crowd") ? s_size : 0; }     /* (Living Crowd) */
static Rgb      s_colour[2];            /* the top team's smoke, the bottom team's */
static int32_t  s_coloursKnown;
static float    s_wind;
static uint32_t s_started, s_nextLone, s_clock;     /* s_clock: ms of the match shown (it stops when the match does) */
static uint32_t s_lastTicks, s_frameSeen;
static int32_t  s_throwAt;              /* the goal after which one is thrown; -1 none, 0 thrown */

static int32_t smoke_level(void)        /* 0 off, 1 light, 2 full */
{
    const char *v = ModApi_Setting(SLUG, "smoke", "full");
    return !strcmp(v, "off") ? 0 : !strcmp(v, "light") ? 1 : 2;
}

/* A team's smoke: the more colourful of its shirt's two colours. */
static Rgb smoke_of(int32_t side)
{
    int32_t type = 0, shirt = 0, second = 0, shorts = 0;
    Rgb c[2] = { { 230, 230, 230 }, { 230, 230, 230 } };
    if (!ModApi_MatchKit(side, &type, &shirt, &second, &shorts))
        return c[0];
    ModApi_PaletteColour((uint8_t)shirt, &c[0].r, &c[0].g, &c[0].b);
    ModApi_PaletteColour((uint8_t)second, &c[1].r, &c[1].g, &c[1].b);
    int32_t vivid[2];
    for (int32_t i = 0; i < 2; i++) {
        const int32_t hi = c[i].r > c[i].g ? (c[i].r > c[i].b ? c[i].r : c[i].b) : (c[i].g > c[i].b ? c[i].g : c[i].b);
        const int32_t lo = c[i].r < c[i].g ? (c[i].r < c[i].b ? c[i].r : c[i].b) : (c[i].g < c[i].b ? c[i].g : c[i].b);
        vivid[i] = hi - lo;
    }
    Rgb k = vivid[1] > vivid[0] + 30 ? c[1] : c[0];
    /* smoke catches the light: paler than the cloth, and never black */
    k.r = (uint8_t)(k.r + (255 - k.r) * 30 / 100);
    k.g = (uint8_t)(k.g + (255 - k.g) * 30 / 100);
    k.b = (uint8_t)(k.b + (255 - k.b) * 30 / 100);
    return k;
}

/* Whose supporters an end has: 0 the top team, 1 the bottom (animated_patterns.c). */
static int32_t side_of_end(int32_t bottomEnd) { return bottomEnd ? (_fansSidesSwapped ? 1 : 0) : (_fansSidesSwapped ? 0 : 1); }

static Flare *flare_new(int32_t side)
{
    for (int32_t i = 0; i < FLARES; i++)
        if (!s_flare[i].used) {
            Flare *f = &s_flare[i];
            memset(f, 0, sizeof *f);
            f->used = 1;
            f->side = (uint8_t)side;
            return f;
        }
    return NULL;
}

/* `n` flares lit among the supporters of an end, within `spread` ms. */
static void light(int32_t bottomEnd, int32_t n, int32_t spread)
{
    for (; n > 0; n--) {
        Flare *f = flare_new(side_of_end(bottomEnd));
        if (!f)
            return;
        f->x = frnd(90, WORLD_W - 90);
        f->y = bottomEnd ? frnd(828, 858) : frnd(24, 54);
        f->at = f->next = s_clock + (uint32_t)rnd(spread > 0 ? spread : 1);
        f->out = f->at + 14000 + (uint32_t)rnd(12000);
    }
}

/* The end the goal was at: where the picture is. (Its supporters, glad or sore, are who throws.) */
static int32_t goal_at_bottom(void)
{
    int16_t cx, cy;
    ModApi_Camera(&cx, &cy);
    return cy > 300;
}

/* One thrown on to the pitch from an end: beside the goal, well clear of it, near the line. */
static void throw_one(int32_t bottomEnd)
{
    Flare *f = flare_new(side_of_end(bottomEnd));
    if (!f)
        return;
    const float off = frnd(140, 215);
    f->onPitch = 1;
    f->x = 336 + (rnd(2) ? off : -off);
    f->y = bottomEnd ? frnd(738, 758) : frnd(140, 160);
    f->fromX = f->x + frnd(-40, 40);
    f->fromY = bottomEnd ? 830 : 50;
    f->at = f->next = s_clock + 500 + (uint32_t)rnd(900);
    f->out = f->at + FLIGHT + 20000 + (uint32_t)rnd(8000);
    fprintf(stderr, "[derby] a flare on to the pitch at %d, %d\n", (int)f->x, (int)f->y);
}

static uint8_t shaded(int32_t c, int32_t by) { c += by; return (uint8_t)(c < 0 ? 0 : c > 255 ? 255 : c); }

/* What has drifted over the pitch: `n` thin wisps about a point, of a side's smoke (2 both). So thin that the ball is
 * as plain through it as without. */
static void haze(float x, float y, int32_t n, int32_t side)
{
    const int32_t level = smoke_level();
    for (; level && n > 0; n--) {
        const float wx = x + frnd(-230, 230), wy = y + frnd(-190, 190), lean = frnd(-0.5f, 0.5f);
        const uint32_t born = s_clock + (uint32_t)rnd(2500);
        for (int32_t k = 0; k < 16; k++) {
            Puff *p = &s_puff[s_nextPuff];
            s_nextPuff = (s_nextPuff + 1) % PUFFS;
            const float along = frnd(-48, 48);
            const int32_t shade = rnd(24) - 12;
            *p = (Puff){ .used = 1, .x = wx + along, .y = wy + along * lean + frnd(-9, 9), .vx = s_wind * frnd(1.0f, 1.5f), .vy = frnd(-2, 2),
                         .size = frnd(16, 30), .grow = 1.5f, .born = born, .life = (uint16_t)(9000 + rnd(6000)), .shape = (uint8_t)rnd(4),
                         .alpha = (uint8_t)(level == 2 ? 29 : 17), .side = (uint8_t)(side == 2 ? n & 1 : side), .shade = (int8_t)shade };
        }
    }
}

static void match_over(void)
{
    s_size = 0;
    s_title = NULL;
    memset(s_flare, 0, sizeof s_flare);
    memset(s_puff, 0, sizeof s_puff);
    AudioSDL_CrowdBoost(100);
}

/* (the teams can be asked for once the match runs: its first frame) */
static int32_t s_pending;
static void match_start(void)
{
    match_over();
    s_pending = 1;
}

static void match_begin(void)
{
    ModMatchTeam a, b;
    s_pending = 0;
    if (!ModApi_MatchTeam(0, &a) || !ModApi_MatchTeam(1, &b))
        return;
    s_size = derby(a.team, a.name, b.team, b.name, &s_title);
    if (getenv("SWOS_DERBY_TEST")) {    /* (a test: every match a big one, its first goal's flare thrown) */
        s_size = BIG;
        s_title = s_title ? s_title : "DERBY TEST";
    }
    if (!s_size)
        return;
    s_rnd ^= (uint32_t)SDL_GetPerformanceCounter() | 1u;
    if (!s_rnd)
        s_rnd = 1;
    s_wind = frnd(3, 10) * (rnd(2) ? 1.0f : -1.0f);
    s_clock = 1;
    s_lastTicks = 0;
    s_coloursKnown = 0;
    s_started = 0;
    s_throwAt = s_size == BIG && (getenv("SWOS_DERBY_TEST") || rnd(3) == 0) ? 1 + (getenv("SWOS_DERBY_TEST") ? 0 : rnd(2)) : -1;
    if (setting("crowd"))
        AudioSDL_CrowdBoost(s_size == BIG ? 165 : 135);
    fprintf(stderr, "[derby] %s: %s v %s (%s)%s\n", s_title, a.name, b.name, s_size == BIG ? "big" : "local", s_throwAt > 0 ? ", a flare to come" : "");
}

static void match_ended(const ModMatchResult *r)
{
    (void)r;
    AudioSDL_CrowdBoost(100);
}

static void match_event(const ModMatchEvent *e)
{
    if (!s_size)
        return;
    const int32_t big = s_size == BIG;
    switch (e->kind) {
    case MODEVENT_GOAL: case MODEVENT_OWN_GOAL: case MODEVENT_PENALTY_GOAL: {
        const int32_t end = side_of_end(1) == e->team;      /* (the end of those who scored) */
        light(end, big ? 5 + rnd(3) : 2, 2500);
        haze(336, end ? 690 : 190, big ? 5 : 2, side_of_end(end));
        if (s_throwAt > 0 && --s_throwAt == 0 && setting("pitch"))
            throw_one(goal_at_bottom());
        break;
    }
    case MODEVENT_SECOND_HALF:
        light(0, big ? 3 : 1, 5000);
        light(1, big ? 3 : 1, 5000);
        break;
    case MODEVENT_FINAL_WHISTLE:
        light(0, big ? 2 : 1, 2000);
        light(1, big ? 2 : 1, 2000);
        break;
    default:
        break;
    }
}

static void puff_add(const Flare *f, int32_t level)
{
    Puff *p = &s_puff[s_nextPuff];
    s_nextPuff = (s_nextPuff + 1) % PUFFS;
    const int32_t bottom = f->y > 450, pitch = f->onPitch;
    p->used = 1;
    p->x = f->x + frnd(-2, 2);
    p->y = f->y + frnd(-2, 1);
    p->vx = s_wind * frnd(0.6f, 1.4f) + frnd(-2, 2);
    p->vy = pitch ? frnd(-9, -4) : bottom ? frnd(-11, -3) : frnd(-2, 8);
    p->size = frnd(3, 5);
    p->grow = pitch ? frnd(3.0f, 5.0f) : frnd(5.0f, 8.5f);
    p->born = s_clock;
    p->life = (uint16_t)(pitch ? 2600 + rnd(1200) : 4600 + rnd(2800));
    /* (thinner on the pitch: the ball and the men are to be seen through it) */
    p->alpha = (uint8_t)((pitch ? 105 : 140) * (level == 2 ? 100 : 55) / 100);
    const int32_t shade = rnd(36) - 18;
    p->shade = (int8_t)shade;
    p->side = f->side;
    p->shape = (uint8_t)rnd(4);
}

/* Where a flare is now: 0 not lit yet. A thrown one flies there, in an arc. */
static int32_t flare_place(const Flare *f, float *x, float *y)
{
    *x = f->x;
    *y = f->y;
    if (!f->used || s_clock < f->at)
        return 0;
    if (f->onPitch && s_clock < f->at + FLIGHT) {
        const float t = (float)(s_clock - f->at) / FLIGHT;
        *x = f->fromX + (f->x - f->fromX) * t;
        *y = f->fromY + (f->y - f->fromY) * t - 46.0f * 4 * t * (1 - t);
    }
    return s_clock < f->out;
}

/* `dt` ms of it: the flares burn, the smoke drifts. */
static void burn(uint32_t dt)
{
    const int32_t level = smoke_level();
    s_clock += dt;
    for (int32_t i = 0; i < FLARES; i++) {
        Flare *f = &s_flare[i];
        float x, y;
        if (f->used && s_clock > f->out + (f->onPitch ? 30000u : 0u))
            f->used = 0;                /* (its mark on the grass goes last) */
        if (!flare_place(f, &x, &y))
            continue;
        for (int32_t k = 0; level && s_clock >= f->next && k < 6; k++) {
            Flare at = *f;
            at.x = x;
            at.y = y;
            puff_add(&at, level);
            f->next += (uint32_t)(f->onPitch ? 150 : 170) + (uint32_t)rnd(60);
        }
    }
    const float s = (float)dt / 1000.0f;
    for (int32_t i = 0; i < PUFFS; i++) {
        Puff *p = &s_puff[i];
        if (!p->used || s_clock < p->born)
            continue;
        if (s_clock - p->born >= p->life) {
            p->used = 0;
            continue;
        }
        p->x += p->vx * s;
        p->y += p->vy * s;
        p->vy *= 1.0f - 0.25f * s;
        p->size += p->grow * s;
    }
}

/* The smoke's clock: real time, held while the match is (a pause, a menu over it). */
static void run_smoke(void)
{
    const uint32_t now = ModApi_Ticks(), frames = ModApi_MatchFrames();
    uint32_t dt = s_lastTicks ? now - s_lastTicks : 0;
    s_lastTicks = now;
    if (dt > 100)
        dt = 100;
    static uint32_t still;
    still = frames == s_frameSeen && !ModApi_InReplay() ? still + dt : 0;
    s_frameSeen = frames;
    if (still > 400 && frames > 0 && s_started)      /* (paused) */
        return;
    const int32_t big = s_size == BIG;
    /* (the picture fades in: the shirts' colours are right once it has -- the brightest seen) */
    if (s_clock < 9000 && ModApi_InMatch())
        for (int32_t i = 0; i < 2; i++) {
            const Rgb k = smoke_of(i);
            if (!s_coloursKnown || k.r + k.g + k.b > s_colour[i].r + s_colour[i].g + s_colour[i].b)
                s_colour[i] = k;
            s_coloursKnown |= i;
        }
    if (!s_started && s_coloursKnown) {
        s_started = s_clock;
        haze(336, 440, big ? 11 : 5, 2);
        for (int32_t e = 0; e < 2; e++) {       /* (some burn already as the teams come out) */
            light(e, big ? 4 : 1, 300);
            light(e, big ? 3 : 1, 7000);
        }
        for (int32_t i = 0; i < 25; i++)
            burn(120);
        s_nextLone = s_clock + 20000;
    }
    if (s_started && s_clock > s_nextLone) {
        light(rnd(2), 1 + (big ? rnd(2) : 0), 3000);
        s_nextLone = s_clock + (uint32_t)(big ? 11000 : 25000) + (uint32_t)rnd(big ? 14000 : 25000);
    }
    burn(dt);
}

/* ---- drawing ---- */

/* Four puffs of 16 x 16 in a row and a flare's light: the edge ragged, the body in three strengths, pixels not blur. */
static GfxTexture *s_tex;
enum { TEX_W = 80, TEX_H = 16 };
static void texture_make(void)
{
    static uint8_t px[TEX_H][TEX_W][4];
    uint32_t h = 0x1234567u;
    for (int32_t y = 0; y < TEX_H; y++)
        for (int32_t x = 0; x < TEX_W; x++) {
            const int32_t k = x / 16;
            h = h * 1664525u + 1013904223u;
            const float dx = (float)(x % 16) - 7.5f, dy = (float)y - 7.5f;
            float d = dx * dx + dy * dy;
            if (k < 4) {                /* (lumps, each shape's its own) */
                const float lx = dx + (k == 0 ? 2.5f : k == 1 ? -2.5f : k == 2 ? 1.5f : -1.0f), ly = dy + (k == 0 ? 2.0f : k == 1 ? 1.5f : k == 2 ? -2.5f : -2.0f);
                const float e = (lx * lx + ly * ly) * 1.7f;
                d = d * 1.15f < e ? d * 1.15f : e;
                d += (float)((h >> 20) % 14);
            }
            const uint8_t a = k == 4 ? (uint8_t)(d < 3 ? 255 : d < 12 ? 150 : d < 30 ? 70 : d < 56 ? 28 : 0)
                                     : (uint8_t)(d < 22 ? 255 : d < 40 ? 190 : d < 62 ? 105 : 0);
            px[y][x][0] = px[y][x][1] = px[y][x][2] = 255;
            px[y][x][3] = a;
        }
    s_tex = Gfx_CreateTexture(TEX_W, TEX_H, 0);
    if (s_tex)
        Gfx_UpdateTexture(s_tex, px, TEX_W * 4);
}

static GfxVertex s_v[(PUFFS + FLARES * 2) * 6];
static int32_t   s_vn;

static void quad(float cx, float cy, float size, int32_t cell, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (s_vn + 6 > (int32_t)(sizeof s_v / sizeof s_v[0]))
        return;
    const float x0 = (float)(int32_t)(cx - size / 2), y0 = (float)(int32_t)(cy - size / 2), w = (float)(int32_t)(size + 0.5f);
    const float u0 = cell * 16.0f / TEX_W, u1 = (cell + 1) * 16.0f / TEX_W;
    const float xy[6][4] = { { x0, y0, u0, 0 }, { x0 + w, y0, u1, 0 }, { x0 + w, y0 + w, u1, 1 }, { x0, y0, u0, 0 }, { x0 + w, y0 + w, u1, 1 }, { x0, y0 + w, u0, 1 } };
    for (int32_t i = 0; i < 6; i++) {
        GfxVertex *v = &s_v[s_vn++];
        v->position.x = xy[i][0];
        v->position.y = xy[i][1];
        v->tex_coord.x = xy[i][2];
        v->tex_coord.y = xy[i][3];
        v->color = (SDL_Color){ r, g, b, a };
    }
}

static void frame_drawn(void)
{
    {   /* (flares over a picture still black: it fades in first; SuperSWOS beta 21) */
        uint8_t r, g, b;
        ModApi_PaletteColour(2, &r, &g, &b);
        if (r < 200)
            return;
    }
    if (s_pending && ModApi_InMatch())
        match_begin();
    if (!s_size)
        return;
    if (ModApi_InMenus()) {             /* (the match is left) */
        match_over();
        return;
    }
    if (!ModApi_InMatch() && !ModApi_InReplay())
        return;
    run_smoke();
    if (!s_tex)
        texture_make();
    if (!s_tex)
        return;
    int16_t cx, cy;
    int w, h;
    ModApi_Camera(&cx, &cy);
    Gfx_SpaceSize(&w, &h);
    s_vn = 0;
    for (int32_t i = 0; i < PUFFS; i++) {
        const Puff *p = &s_puff[i];
        if (!p->used || s_clock < p->born)
            continue;
        const float x = p->x - cx, y = p->y - cy;
        if (x < -20 || y < -20 || x > w + 20 || y > h + 20)
            continue;
        const float t = (float)(s_clock - p->born) / p->life;
        const float k = t < 0.12f ? t / 0.12f : t > 0.45f ? (1 - t) / 0.55f : 1.0f;
        const Rgb c = s_colour[p->side];
        quad(x, y, p->size, p->shape, shaded(c.r, p->shade), shaded(c.g, p->shade), shaded(c.b, p->shade), (uint8_t)(p->alpha * k));
    }
    for (int32_t i = 0; i < FLARES; i++) {              /* their light, over the smoke */
        float x, y;
        if (!flare_place(&s_flare[i], &x, &y))
            continue;
        const int32_t flick = rnd(40);
        quad(x - cx, y - cy, (float)(13 + rnd(5)), 4, 255, (uint8_t)(120 + flick), (uint8_t)(60 + flick), (uint8_t)(165 + flick));
        quad(x - cx, y - cy, (float)(5 + rnd(2)), 4, 255, 250, 225, 255);
    }
    if (s_vn) {
        Gfx_SetBlend(GFX_BLEND_ALPHA);
        Gfx_Geometry(s_tex, s_v, s_vn, NULL, 0);
    }
}

/* On the grass, under the men: the scorch of a flare on the pitch, and the flare. */
static void pitch_drawn(void)
{
    int32_t stride, w, h;
    int16_t cx, cy;
    uint8_t *fb = s_size ? ModApi_Frame(&stride) : NULL;
    if (!fb)
        return;
    ModApi_ScreenSize(&w, &h);
    ModApi_Camera(&cx, &cy);
    for (int32_t i = 0; i < FLARES; i++) {
        const Flare *f = &s_flare[i];
        if (!f->used || !f->onPitch || s_clock < f->at + FLIGHT)
            continue;
        const int32_t x = (int32_t)f->x - cx, y = (int32_t)f->y - cy;
        static const int8_t kAt[11][2] = { { -2, 0 }, { -1, 0 }, { 0, 0 }, { 1, 0 }, { 2, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 }, { 0, -1 }, { 3, 1 }, { -2, 1 } };
        const uint8_t scorch = ModApi_NearestColour(40, 42, 20), stick = ModApi_NearestColour(200, 30, 24);
        for (int32_t k = 0; k < 11; k++) {
            const int32_t px = x + kAt[k][0], py = y + kAt[k][1];
            if (px >= 0 && py >= 0 && px < w && py < h)
                fb[py * stride + px] = k < 3 && s_clock < f->out ? stick : scorch;
        }
    }
}

/* More of the crowd on its feet (drawn only: its tiles are the engine's). A supporter's tile, 1..22, is a pair: the odd
 * seated, the next one standing. */
static const uint8_t *crowd_tile(int32_t cell, const uint8_t *tile)
{
    const int32_t row = cell / 42;
    if (!tile || (row > 3 && row < 51))
        return tile;
    const ptrdiff_t k = (tile - _pitchChunkyBuffer) / 256;
    if (tile < _pitchChunkyBuffer || k < 1 || k > 22 || !(k & 1))
        return tile;
    uint32_t h = (uint32_t)cell * 2654435761u;
    h ^= (s_clock + (h >> 22)) / 420u * 40503u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h % 100 < (s_size == BIG ? 38u : 20u) ? tile + 256 : tile;
}
static ModPitchTileFn pitch_tiles(void) { return s_size && ModApi_InMatch() && setting("crowd") ? crowd_tile : NULL; }

/* Its name over the kick-off. */
static void match_drawn(void)
{
    int32_t w, h;
    if (!s_size || !s_title || !s_started || s_clock > s_started + 10000 || ModApi_InReplay())
        return;
    if (TvGraphics_On()) {
        TvGraphics_Caption(s_title);
        return;
    }
    ModApi_ScreenSize(&w, &h);
    const int32_t x = (w - ModApi_TextWidth(s_title, 0)) / 2;
    ModApi_DrawText(x, 46, 2, s_title, 0);
}

/* The screen before a match: what it is, and the record. */
static void menu_drawn(void)
{
    marks_drawn();
    const char *title;
    if (!ModApi_IsPlayMatchMenu() || !derby_teams(_playMatchTeam1Ptr, _playMatchTeam2Ptr, &title))
        return;
    char t[90];
    const TeamFileEx *them = _playMatchTeam1Ptr == &_careerTeam ? _playMatchTeam2Ptr : _playMatchTeam1Ptr;
    const Record *r = _gameType == CAREER && (_playMatchTeam1Ptr == &_careerTeam || _playMatchTeam2Ptr == &_careerTeam) ? record_of(id_of(them)) : NULL;
    if (r)
        snprintf(t, sizeof t, "%s - WON %d DRAWN %d LOST %d", title, (int)r->won, (int)r->drawn, (int)r->lost);
    else
        snprintf(t, sizeof t, "%s", title);
    ModApi_DrawText((336 - ModApi_TextWidth(t, 1)) / 2, 262, 2, t, 1);
}

const ModDef ModDef_derbydays = {
    .slug = SLUG,
    .frameUnder = frame_drawn,          /* (part of the ground: TV Graphics goes over the smoke) */
    .pitchDrawn = pitch_drawn,
    .pitchTiles = pitch_tiles,
    .matchStart = match_start,
    .matchEvent = match_event,
    .matchEnded = match_ended,
    .matchDrawn = match_drawn,
    .menuDrawn = menu_drawn,
    .careerNew = career_new,
    .careerSave = career_save,
    .careerLoad = career_load,
    .careerEvent = career_event,
};

#endif /* SWOS_SDL_BUILD */
