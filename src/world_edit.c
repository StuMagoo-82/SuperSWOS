/*
 * world_edit.c -- EDIT WORLD (SuperSWOS, bin/mods/editworld; include/world_edit.h). Copyright (C) 2026 Stu Magoo Games;
 * GPL-3.0-or-later, as OpenSWOS.
 *
 * What the player changed, a world at a time: a team's name, coach and two kits, a player's name, skin and hair. Kept as
 * differences from the world's files -- in the save folder's mods/editworld/<world>.txt, and in a career's save the ones it
 * began with -- never a whole team, so a world that is brought up to date keeps its new skills under the player's names.
 *
 * One line a team or player, its fields between '|':
 *   T|file|ordinal|its name in the file|name|coach|first kit|second kit        ("-": as it was; a kit: five bytes, hex, and
 *                                                                              four more, its shorts' and socks' designs)
 *   P|place|nation|position|his name in the file|name|looks                    (the T line's; looks: face, byte 25, hex)
 */
#include "icons.h"
#include "world_edit.h"

#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "mod_hooks.h"
#include "custom_team.h"
#include "kit_parts.h"
#include "kit_patterns.h"
#include "menu_system.h"
#include "mjson.h"
#include "player_hair.h"
#include "player_looks.h"
#include "squad_extras.h"
#include "team_packs.h"
#include "teamdb.h"
#include "world.h"
#include "world_packs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "editworld"
enum { CAREER = 4, KIT = 5, NATIONAL_FIRST = 80, NATIONAL_LAST = 85, NAME = 21, TEAM_NAME = 16, COACH = 22, FACE_ROW = 23, NAME_ROW = 39 };

typedef struct { uint8_t place, nat, pos, renamed, looks, face, byte25; char was[24], name[24]; } WePlayer;
typedef struct { uint8_t file, ordinal, kits, renamed, coached; uint8_t kit[2][KIT]; KitParts parts[2]; char was[18], name[18], coach[24]; int32_t n; WePlayer *p; } WeTeam;
typedef struct { WeTeam *t; int32_t n; uint32_t key; } WeSet;

static WeSet    s_live, s_career;       /* the world's now; those the career in memory began with */
static int32_t  s_hasCareer, s_suspended, s_seen;
static char     s_liveOf[24];           /* the world s_live is of */
static uint32_t s_keys;

extern uint16_t    _gameType, _selTeamNumber, _teamsLoaded, _numSelectedTeams;
extern TeamFileEx  _selectedTeams[];
extern MenuEntry   _menuEntries[];
extern int32_t     Mods_IsOn(const char *id);
extern int         DataJson_LoadTeamFileForCountry(int countryNum, unsigned char *buf, int maxTeams);
extern int32_t     DataJson_LoadTeamExtras(int32_t file, int32_t ordinal, PlayerFile *out, int32_t max);
extern uint16_t    PlayerSkin_Face(const struct PlayerFile *pf);

/* ---- the set, and its text ---- */

static void set_free(WeSet *s)
{
    for (int32_t i = 0; i < s->n; i++)
        free(s->t[i].p);
    free(s->t);
    memset(s, 0, sizeof *s);
}

static WeTeam *team_add(WeSet *s)
{
    WeTeam *t = (WeTeam *)realloc(s->t, (size_t)(s->n + 1) * sizeof *t);
    if (!t)
        return NULL;
    s->t = t;
    memset(&t[s->n], 0, sizeof *t);
    return &t[s->n++];
}

static WePlayer *player_add(WeTeam *t)
{
    WePlayer *p = (WePlayer *)realloc(t->p, (size_t)(t->n + 1) * sizeof *p);
    if (!p)
        return NULL;
    t->p = p;
    memset(&p[t->n], 0, sizeof *p);
    return &p[t->n++];
}

typedef struct { char *s; size_t n, cap; } Text;

static void put(Text *t, const char *s)
{
    const size_t n = strlen(s);
    if (t->n + n + 1 > t->cap) {
        const size_t cap = (t->n + n + 1) * 2 + 1024;
        char *b = (char *)realloc(t->s, cap);
        if (!b)
            return;
        t->s = b;
        t->cap = cap;
    }
    memcpy(t->s + t->n, s, n + 1);
    t->n += n;
}

/* A name as a field: nothing in it that a line, or a JSON string, has a use for. */
static void put_name(Text *t, const char *name)
{
    for (; *name; name++) {
        const uint8_t c = (uint8_t)*name;
        char one[8];
        snprintf(one, sizeof one, c < 32 || c > 126 || strchr("|;%\"\\", c) ? "%%%02X" : "%c", c);
        put(t, one);
    }
}

static void put_line(Text *t, const char *head, const char *was, int32_t renamed, const char *name)
{
    put(t, head);
    put_name(t, was);
    put(t, "|");
    if (renamed)
        put_name(t, name);
    else
        put(t, "-");
    put(t, "|");
}

static char *set_text(const WeSet *s)   /* (malloc'd) */
{
    Text t = { 0 };
    char w[64];
    put(&t, "");
    for (int32_t i = 0; i < s->n; i++) {
        const WeTeam *e = &s->t[i];
        snprintf(w, sizeof w, "T|%d|%d|", e->file, e->ordinal);
        put_line(&t, w, e->was, e->renamed, e->name);
        if (e->coached)
            put_name(&t, e->coach[0] ? e->coach : " ");
        else
            put(&t, "-");
        for (int32_t k = 0; k < 2; k++) {
            const uint8_t *b = e->kit[k];
            snprintf(w, sizeof w, e->kits >> k & 1 ? "|%02x%02x%02x%02x%02x" : "|-", b[0], b[1], b[2], b[3], b[4]);
            put(&t, w);
            const KitParts *d = &e->parts[k];
            if ((e->kits >> k & 1) && KitParts_Any(d)) {
                snprintf(w, sizeof w, "%02x%02x%02x%02x", d->shorts, d->shorts2, d->socks, d->socks2);
                put(&t, w);
            }
        }
        put(&t, ";");
        for (int32_t k = 0; k < e->n; k++) {
            const WePlayer *p = &e->p[k];
            snprintf(w, sizeof w, "P|%d|%d|%d|", p->place, p->nat, p->pos);
            put_line(&t, w, p->was, p->renamed, p->name);
            snprintf(w, sizeof w, p->looks ? "%02x%02x;" : "-;", p->face, p->byte25);
            put(&t, w);
        }
    }
    return t.s;
}

static void get_name(const char *f, char *out, size_t cap)
{
    size_t n = 0;
    for (; *f && n + 1 < cap; f++) {
        unsigned v = (uint8_t)*f;
        if (*f == '%' && f[1] && f[2] && sscanf(f + 1, "%2x", &v) == 1)
            f += 2;
        out[n++] = (char)v;
    }
    out[n] = 0;
}

static void set_read(WeSet *s, const char *text, size_t len)
{
    WeTeam *team = NULL;
    set_free(s);
    for (size_t at = 0; at < len;) {
        char line[400], *f[9], *p = line;
        size_t n = 0;
        int32_t fields = 0;
        for (; at < len && text[at] != ';' && text[at] != '\n'; at++)
            if (n + 1 < sizeof line && text[at] != '\r')
                line[n++] = text[at];
        at++;
        line[n] = 0;
        while (p && fields < 9) {
            f[fields++] = p;
            if ((p = strchr(p, '|')) != NULL)
                *p++ = 0;
        }
        if (fields == 8 && !strcmp(f[0], "T")) {
            const int32_t file = atoi(f[1]), ordinal = atoi(f[2]);
            team = file >= 0 && file < 256 && ordinal >= 0 && ordinal < 256 ? team_add(s) : NULL;
            if (!team)
                continue;
            team->file = (uint8_t)file;
            team->ordinal = (uint8_t)ordinal;
            get_name(f[3], team->was, TEAM_NAME + 1);
            get_name(f[4], team->name, TEAM_NAME + 1);
            get_name(f[5], team->coach, COACH + 1);
            team->renamed = strcmp(f[4], "-") != 0 && team->name[0];
            team->coached = strcmp(f[5], "-") != 0;
            for (int32_t k = 0; k < 2; k++) {
                unsigned b[KIT];
                if (sscanf(f[6 + k], "%2x%2x%2x%2x%2x", &b[0], &b[1], &b[2], &b[3], &b[4]) != KIT)
                    continue;
                for (int32_t i = 0; i < KIT; i++)
                    team->kit[k][i] = (uint8_t)b[i];
                team->kits |= (uint8_t)(1 << k);
                if (strlen(f[6 + k]) >= 18 && sscanf(f[6 + k] + 10, "%2x%2x%2x%2x", &b[0], &b[1], &b[2], &b[3]) == 4) {
                    team->parts[k] = (KitParts){ (uint8_t)b[0], (uint8_t)b[1], (uint8_t)b[2], (uint8_t)b[3] };
                    KitParts_Tidy(&team->parts[k]);
                }
            }
        } else if (fields == 7 && !strcmp(f[0], "P") && team) {
            WePlayer *q = player_add(team);
            unsigned face, look;
            if (!q)
                continue;
            q->place = (uint8_t)atoi(f[1]);
            q->nat = (uint8_t)atoi(f[2]);
            q->pos = (uint8_t)atoi(f[3]);
            get_name(f[4], q->was, NAME + 2);
            get_name(f[5], q->name, NAME + 1);
            q->renamed = strcmp(f[5], "-") != 0 && q->name[0];
            if (sscanf(f[6], "%2x%2x", &face, &look) == 2) {
                q->looks = 1;
                q->face = (uint8_t)(face & 3);
                q->byte25 = (uint8_t)look;
            }
        }
    }
    s->key = ++s_keys;
}

/* ---- which edits count ---- */

static void world_name(char *out, size_t cap)
{
    const int32_t season = TeamDb_SeasonYear();     /* (another season's teams, a mod's: edits of their own) */
    if (season)
        snprintf(out, cap, "%s-%d", World_Tag(), (int)season);
    else
        snprintf(out, cap, "%s", World_Tag());
}

static const WeSet *live(void)
{
    char of[24], name[40];
    world_name(of, sizeof of);
    if (strcmp(of, s_liveOf) != 0) {
        uint32_t len = 0;
        snprintf(s_liveOf, sizeof s_liveOf, "%s", of);
        snprintf(name, sizeof name, "%s.txt", of);
        char *t = (char *)ModApi_LoadFile(SLUG, name, &len);
        s_seen = t != NULL;             /* (kept from the first time the world was opened here) */
        set_read(&s_live, t ? t : "", t ? len : 0);
        free(t);
        if (s_live.n)
            fprintf(stderr, "[world edit] %s: %d teams edited\n", of, (int)s_live.n);
    }
    return &s_live;
}

static void live_save(void)
{
    char name[40];
    char *t = set_text(&s_live);
    if (!t)
        return;
    for (char *c = t; *c; c++)
        if (*c == ';')
            *c = '\n';
    snprintf(name, sizeof name, "%s.txt", s_liveOf);
    if (ModApi_SaveFile(SLUG, name, t[0] ? t : "\n", t[0] ? (uint32_t)strlen(t) : 1) != 0)
        ModApi_ShowError("EDIT WORLD COULD NOT SAVE YOUR CHANGES.");
    s_seen = 1;
    free(t);
}

static const WeSet *active(void)
{
    if (s_suspended || !Mods_IsOn(SLUG))
        return NULL;
    const WeSet *s = _gameType == CAREER && s_hasCareer ? &s_career : live();
    return s->n ? s : NULL;
}

uint32_t WorldEdit_Key(void)
{
    const WeSet *s = active();
    return s ? s->key : 0;
}

void WorldEdit_Suspend(int32_t on) { s_suspended += on ? 1 : -1; }
void WorldEdit_NewGame(void) { s_hasCareer = 0; }

/* ---- laid over the files' ---- */

static const WeTeam *team_of(const WeSet *s, int32_t file, int32_t ordinal)
{
    for (int32_t i = 0; s && i < s->n; i++)
        if (s->t[i].file == file && s->t[i].ordinal == ordinal)
            return &s->t[i];
    return NULL;
}

static int32_t is_national(int32_t file) { return file >= NATIONAL_FIRST && file <= NATIONAL_LAST; }
static int32_t position(const PlayerFile *p) { return (p->positionAndFace & PF_POSITION_MASK) >> 5; }

static int32_t is_he(const WePlayer *e, const PlayerFile *p)
{
    return e->nat == (uint8_t)p->nationality && strncmp(e->was, (const char *)p->playerName, 22) == 0;
}

static void player_wears(const WePlayer *e, PlayerFile *p)
{
    if (e->renamed) {
        memset(p->playerName, 0, 22);
        memcpy(p->playerName, e->name, strlen(e->name));
    }
    if (e->looks && PlayerLooks_Room(p))
        p->playerName[22] = (int8_t)e->byte25;
    if (e->looks)
        p->positionAndFace = (uint8_t)((p->positionAndFace & (uint8_t)~PF_FACE_MASK) | (uint8_t)(e->face << PF_FACE_SHIFT));
}

static void player_edit(const WeSet *s, const WeTeam *t, int32_t file, PlayerFile *p)
{
    if (!s || !p->playerName[0])
        return;
    for (int32_t i = 0; t && i < t->n; i++)
        if (is_he(&t->p[i], p) && t->p[i].pos == position(p)) {
            player_wears(&t->p[i], p);
            return;
        }
    if (!is_national(file))
        return;
    for (int32_t k = 0; k < s->n; k++)      /* (his country's record of a man edited at his club) */
        for (int32_t i = 0; !is_national(s->t[k].file) && i < s->t[k].n; i++)
            if (is_he(&s->t[k].p[i], p) && !s->t[k].p[i].pos == !position(p)) {
                player_wears(&s->t[k].p[i], p);
                return;
            }
}

static void kits_put(const WeTeam *e, TeamFile *t)
{
    if (e->kits & 1)
        memcpy(&t->prShirtType, e->kit[0], KIT);
    if (e->kits & 2)
        memcpy(&t->secShirtType, e->kit[1], KIT);
}

/* A kit's shorts and socks (kit_parts.c), by its team's name. */
int32_t WorldEdit_Parts(const char *name, const uint8_t key[5], KitParts *out)
{
    const WeSet *s = active();
    for (int32_t i = 0; s && i < s->n; i++) {
        const WeTeam *e = &s->t[i];
        if (!e->kits || strcmp(e->renamed ? e->name : e->was, name) != 0)
            continue;
        for (int32_t k = 0; k < 2; k++) {
            uint8_t its[KIT_KEY];
            const uint8_t *b = e->kit[k];
            KitParts_Key(b[0], b[1], b[2], b[3], b[4], its);
            if ((e->kits >> k & 1) && memcmp(its, key, KIT_KEY) == 0) {
                *out = e->parts[k];
                return 1;
            }
        }
    }
    return 0;
}

void WorldEdit_Teams(TeamFileEx *t, int32_t n)
{
    const WeSet *s = active();
    for (int32_t i = 0; s && i < n; i++) {
        const int32_t file = t[i].team.countryNumber;
        const WeTeam *e = team_of(s, file, t[i].team.teamOrdinal);
        if (e) {
            if (e->renamed) {
                NewKits_Renamed(&t[i].team, e->name);
                memset(t[i].team.teamName, 0, sizeof t[i].team.teamName);
                memcpy(t[i].team.teamName, e->name, strlen(e->name));
            }
            if (e->coached) {
                memset(t[i].team.coachName, 0, sizeof t[i].team.coachName);
                memcpy(t[i].team.coachName, e->coach, strlen(e->coach));
            }
            kits_put(e, &t[i].team);
        }
        for (int32_t k = 0; (e || is_national(file)) && k < 16; k++)
            player_edit(s, e, file, &t[i].players[k]);
    }
}

void WorldEdit_Extras(int32_t file, int32_t ordinal, PlayerFile *p, int32_t n)
{
    const WeSet *s = active();
    const WeTeam *e = team_of(s, file, ordinal);
    for (int32_t i = 0; e && i < n; i++)
        player_edit(s, e, file, &p[i]);
}

void WorldEdit_Player(int32_t file, int32_t ordinal, PlayerFile *p)
{
    const WeSet *s = active();
    if (s)
        player_edit(s, team_of(s, file, ordinal), file, p);
}

void WorldEdit_TeamName(int32_t file, int32_t ordinal, int8_t name[17])
{
    const WeTeam *e = team_of(active(), file, ordinal);
    if (e && e->renamed) {
        memset(name, 0, 17);
        memcpy(name, e->name, strlen(e->name));
    }
}

const char *WorldEdit_RealName(uint16_t team, const char *name)
{
    const WeTeam *e = team_of(active(), team >> 8, team & 255);
    return e && e->renamed ? e->was : name;
}

/* ---- a career keeps those it began with ---- */

static void career_new(void)
{
    char *t = Mods_IsOn(SLUG) ? set_text(live()) : NULL;
    set_read(&s_career, t ? t : "", t ? strlen(t) : 0);
    s_career.key = s_career.n ? s_live.key : 0;     /* (the same edits: nothing read has changed) */
    s_hasCareer = 1;
    free(t);
}

static void career_save(ModJsonWriter *out)
{
    char *t = s_hasCareer && s_career.n ? set_text(&s_career) : NULL;
    if (!t)
        return;
    ModJson_Printf(out, "\"edits\":\"");
    for (size_t at = 0, n = strlen(t); at < n; at += 200)
        ModJson_Printf(out, "%.200s", t + at);
    ModJson_Printf(out, "\"");
    free(t);
}

static void career_load(const char *json, int32_t len)
{
    const char *t = NULL;
    int n = 0;
    if (json && mjson_find(json, len, "$.edits", &t, &n) == MJSON_TOK_STRING && n > 2)
        set_read(&s_career, t + 1, (size_t)n - 2);
    else
        set_free(&s_career);
    s_hasCareer = 1;
    if (!s_career.n)
        return;
    /* The save was dressed again in the new shirts of our own list (NewKits_Dress): the edited kits over those, and the
     * manager's own over them all. */
    extern TeamFileEx  _careerTeam;
    extern uint8_t     _tmdFileBuffer[], _careerFileBuffer[];
    extern TeamFileEx *Career_ParkedTeams(uint16_t *count);
    extern void        Uniform_OwnApply(void);
    uint16_t parked = 0;
    TeamFileEx *p = Career_ParkedTeams(&parked);
    TeamFileEx *const of[4] = { &_careerTeam, _selectedTeams, (TeamFileEx *)_tmdFileBuffer, p };
    const int32_t many[4] = { 1, _numSelectedTeams, *(const uint16_t *)_careerFileBuffer, p ? parked : 0 };
    for (int32_t k = 0; k < 4; k++)
        for (int32_t i = 0; i < many[k]; i++) {
            const WeTeam *e = team_of(&s_career, of[k][i].team.countryNumber, of[k][i].team.teamOrdinal);
            if (e)
                kits_put(e, &of[k][i].team);
        }
    Uniform_OwnApply();
    fprintf(stderr, "[world edit] the career's own: %d teams\n", (int)s_career.n);
}

static const char *world_shown(void);

/* ---- the editor: the game's EDIT TEAM screen on a team of the world ---- */

static struct {
    int32_t    on, page, extras;        /* page 1: the players from the 17th on */
    TeamFileEx team, orig, was;         /* being edited; the file's; as it was when opened */
    PlayerFile more[16], origMore[16], wasMore[16];     /* the other page's, the file's, as opened */
} s_ed;

static int32_t s_choosing;
int32_t WorldEdit_Editing(void) { return s_ed.on; }
int32_t WorldEdit_Choosing(void) { return s_choosing; }

static void more_swap(void)             /* the page shown and the one kept change places */
{
    PlayerFile t[16];
    memcpy(t, _selectedTeams[0].players, sizeof t);
    memcpy(_selectedTeams[0].players, s_ed.more, sizeof t);
    memcpy(s_ed.more, t, sizeof t);
    s_ed.page ^= 1;
}

static void shown_again(void)
{
    extern void InitEditTeamsMenu(void);
    InitEditTeamsMenu();
    DrawMenu();
}

static void put_back(const TeamFileEx *team, const PlayerFile *more)
{
    const int32_t page = s_ed.page;
    if (page)
        more_swap();
    _selectedTeams[0] = *team;
    memcpy(s_ed.more, more, sizeof s_ed.more);
    if (page)
        more_swap();
    shown_again();
}

static void on_restore(MenuEntry *e)
{
    KitParts own[2];
    (void)e;
    KitParts_Default(&s_ed.orig.team, 0, &own[0]);
    KitParts_Default(&s_ed.orig.team, 1, &own[1]);
    KitParts_EditSet(own);
    put_back(&s_ed.orig, s_ed.origMore);
}
static void on_more(MenuEntry *e)
{
    more_swap();
    shown_again();
    (void)e;
}
void WorldEdit_Undo(void) { KitParts_EditUndo(); put_back(&s_ed.was, s_ed.wasMore); }
void WorldEdit_BeforeOK(void)
{
    if (s_ed.page)
        more_swap();
}

void WorldEdit_LayOut(void)
{
    extern uint8_t _currentMenu[];
    Menu *menu = (Menu *)_currentMenu;
    static int32_t at;
    MenuEntry *restore = &_menuEntries[20], *more;
    if (!s_ed.on)
        return;
    if (restore->onSelect != (MenuEntryFn)on_restore) {     /* (a fresh menu) */
        restore->onSelect = (MenuEntryFn)on_restore;
        restore->fg = (uintptr_t)"RESTORE";
        restore->x = (uint16_t)(restore->x - 10);
        restore->dwWidth = 52;
        at = menu->numEntries;
        more = &_menuEntries[at];
        *more = _menuEntries[22];
        more->ordinal = (uint16_t)at;
        more->onSelect = (MenuEntryFn)on_more;
        more->bgColor = 13;
        more->x = restore->x;
        more->y = (uint16_t)(restore->y + 17);
        more->dwWidth = (uint16_t)(_menuEntries[22].x + _menuEntries[22].dwWidth - restore->x);
        more->dwHeight = 13;
        more->leftEntry = 3;
        more->rightEntry = 21;
        more->upEntry = 20;
        more->downEntry = -1;
        MenuEntry *which = &_menuEntries[at + 1];           /* the world, over the kits */
        *which = _menuEntries[4];
        which->ordinal = (uint16_t)(at + 1);
        which->y = (uint16_t)(_menuEntries[0].y + 2);
        which->fg = (uintptr_t)world_shown();
        static const char *const kHint[2] = { "KIT COLOURS: HOLD FIRE AND", "PRESS A DIRECTION, OR CLICK" };
        for (int32_t i = 0; i < 2; i++) {
            MenuEntry *hint = &_menuEntries[at + 2 + i];
            *hint = _menuEntries[2];
            hint->ordinal = (uint16_t)(at + 2 + i);
            hint->y = (uint16_t)(restore->y + 18 + i * 8);
            hint->fg = (uintptr_t)kHint[i];
        }
        menu->numEntries += 4;
    }
    more = &_menuEntries[at];
    more->fg = (uintptr_t)(s_ed.page ? "FIRST 16 PLAYERS" : "MORE PLAYERS");
    more->isInvisible = !s_ed.extras;
    if (s_ed.extras)
        restore->downEntry = _menuEntries[21].downEntry = _menuEntries[22].downEntry = _menuEntries[3].downEntry = (int8_t)at;
    restore->isInvisible = 0;
    for (int32_t i = 0; i < 16; i++) {      /* (a page that is not full) */
        const int32_t none = !_selectedTeams[0].players[i].playerName[0];
        const int32_t skin = _menuEntries[FACE_ROW + i].leftEntry;
        _menuEntries[FACE_ROW + i].isInvisible = _menuEntries[NAME_ROW + i].isInvisible = (uint16_t)none;
        if (skin > 0 && skin < menu->numEntries)
            _menuEntries[skin].isInvisible = (uint16_t)none;
        const int32_t hair = _menuEntries[FACE_ROW + i].rightEntry;     /* (his hair's colour; with ours off, his name) */
        if (hair > 0 && hair < menu->numEntries)
            _menuEntries[hair].isInvisible = (uint16_t)none;
    }
}

/* ---- what was changed ---- */

/* A player with the looks he is drawn with written into his record: they stay his under another name. */
static void looks_keep(PlayerFile *p, int32_t n)
{
    for (int32_t i = 0; i < n; i++)
        if (p[i].playerName[0])
            PlayerHair_Keep(&p[i], &p[i]);
}

static void name_tidy(int8_t *name, int32_t size)       /* (nothing after its end) */
{
    int32_t n = 0;
    while (n < size && name[n])
        n++;
    while (n > 0 && name[n - 1] == ' ')
        n--;
    memset(name + n, 0, (size_t)(size - n));
}

static void players_differ(WeTeam *t, PlayerFile *now, const PlayerFile *real, const PlayerFile *kept, int32_t first)
{
    for (int32_t i = 0; i < 16; i++) {
        if (!real[i].playerName[0])
            continue;
        name_tidy(now[i].playerName, 22);
        if (!now[i].playerName[0])                      /* (a player with no name is nobody: his own) */
            memcpy(now[i].playerName, real[i].playerName, 22);
        const int32_t renamed = strncmp((const char *)now[i].playerName, (const char *)real[i].playerName, 22) != 0;
        PlayerFile p = now[i];
        if (renamed && PlayerLooks_Room(&p) && !PlayerLooks_Room(&kept[i]) && !PlayerHair_ByHand(&p))
            PlayerHair_Keep(&real[i], &p);              /* (a name of 22 letters had no room for his looks) */
        const int32_t looks = ((p.positionAndFace ^ kept[i].positionAndFace) & PF_FACE_MASK) ||
                              (PlayerLooks_Room(&p) && p.playerName[22] != kept[i].playerName[22]);
        if (!renamed && !looks)
            continue;
        if (is_national(t->file) && !strncmp((const char *)p.playerName, (const char *)kept[i].playerName, 22) && !looks)
            continue;                                   /* (as he is at his club: that is kept there) */
        WePlayer *e = player_add(t);
        if (!e)
            return;
        e->place = (uint8_t)(first + i);
        e->nat = (uint8_t)real[i].nationality;
        e->pos = (uint8_t)position(&real[i]);
        snprintf(e->was, sizeof e->was, "%.22s", (const char *)real[i].playerName);
        e->renamed = (uint8_t)renamed;
        if (renamed)
            snprintf(e->name, sizeof e->name, "%.21s", (const char *)p.playerName);
        e->looks = 1;
        e->face = (uint8_t)((p.positionAndFace & PF_FACE_MASK) >> PF_FACE_SHIFT);
        e->byte25 = PlayerLooks_Room(&p) ? (uint8_t)p.playerName[22] : 0;
    }
}

static void keep_changes(const TeamFileEx *real, const PlayerFile *realMore)
{
    const TeamFile *now = &s_ed.team.team, *orig = &real->team;
    WeTeam t;
    memset(&t, 0, sizeof t);
    t.file = orig->countryNumber;
    t.ordinal = orig->teamOrdinal;
    name_tidy(s_ed.team.team.teamName, TEAM_NAME);
    name_tidy(s_ed.team.team.coachName, COACH);
    snprintf(t.was, sizeof t.was, "%.16s", (const char *)orig->teamName);
    snprintf(t.name, sizeof t.name, "%.16s", (const char *)now->teamName);
    snprintf(t.coach, sizeof t.coach, "%.22s", (const char *)now->coachName);
    t.renamed = t.name[0] && strcmp(t.name, t.was) != 0;
    t.coached = strncmp(t.coach, (const char *)orig->coachName, COACH) != 0;
    memcpy(t.kit[0], &now->prShirtType, KIT);
    memcpy(t.kit[1], &now->secShirtType, KIT);
    t.kits = (uint8_t)((memcmp(t.kit[0], &orig->prShirtType, KIT) != 0) | (memcmp(t.kit[1], &orig->secShirtType, KIT) != 0) << 1);
    for (int32_t k = 0; k < 2; k++) {
        KitParts_Of(now, k, &t.parts[k]);
        KitParts own;
        KitParts_Default(orig, k, &own);
        if (memcmp(&own, &t.parts[k], sizeof own) != 0)
            t.kits |= (uint8_t)(1 << k);
    }
    KitParts_Forget(now);               /* (these are the world's: a career begun before has its own) */
    players_differ(&t, s_ed.team.players, real->players, s_ed.orig.players, 0);
    players_differ(&t, s_ed.more, realMore, s_ed.origMore, 16);

    live();
    char *before = set_text(&s_live), *after;
    const WeTeam *was = team_of(&s_live, t.file, t.ordinal);
    if (was) {
        const int32_t at = (int32_t)(was - s_live.t);
        free(s_live.t[at].p);
        memmove(&s_live.t[at], &s_live.t[at + 1], (size_t)(s_live.n - at - 1) * sizeof t);
        s_live.n--;
    }
    if (t.renamed || t.coached || t.kits || t.n) {
        WeTeam *e = team_add(&s_live);
        if (e)
            *e = t;
    } else
        free(t.p);
    after = set_text(&s_live);
    if (before && after && strcmp(before, after) != 0) {
        s_live.key = ++s_keys;
        live_save();
        fprintf(stderr, "[world edit] %s: name %d, coach %d, kits %d, %d players\n", t.was, t.renamed, t.coached, t.kits, (int)t.n);
    }
    free(before);
    free(after);
}

/* The team as its file has it. */
static int32_t file_team(int32_t file, int32_t ordinal, TeamFileEx *out)
{
    uint8_t *buf = (uint8_t *)malloc(2 + 256 * sizeof(TeamFileEx));
    int32_t found = 0;
    const int32_t n = buf ? DataJson_LoadTeamFileForCountry(file, buf, 256) : 0;
    const TeamFileEx *t = (const TeamFileEx *)(buf + 2);
    for (int32_t i = 0; i < n && !found; i++)
        if (t[i].team.countryNumber == file && t[i].team.teamOrdinal == ordinal) {
            *out = t[i];
            found = 1;
        }
    free(buf);
    return found;
}

static void on_team(TeamFileEx *team)
{
    extern void EditTeamsCallback(TeamFileEx *team);
    static const char *const ok[] = { "OK" };
    const int32_t file = team->team.countryNumber, ordinal = team->team.teamOrdinal;
    static TeamFileEx real;
    static PlayerFile realMore[16];
    memset(&s_ed.more, 0, sizeof s_ed.more);
    memset(realMore, 0, sizeof realMore);
    WorldEdit_Suspend(1);
    const int32_t there = file != 100 && !WorldPacks_Path(file) && !TeamPacks_File(file) && file_team(file, ordinal, &real);
    s_ed.extras = there ? DataJson_LoadTeamExtras(file, ordinal, realMore, SQX_MAX) : 0;
    WorldEdit_Suspend(0);
    if (!there) {
        ModApi_ShowDialog("EDIT WORLD", "THIS TEAM IS NOT ONE OF THIS WORLD'S OWN.", ok, 1, 0);
        return;
    }
    s_ed.orig = real;
    memcpy(s_ed.origMore, realMore, sizeof realMore);
    looks_keep(s_ed.orig.players, 16);
    looks_keep(s_ed.origMore, s_ed.extras);
    for (int32_t i = 0; is_national(file) && i < 16; i++) {
        PlayerFile p = real.players[i];                 /* (a man edited at his club: put back, he is as he is there) */
        player_edit(live(), NULL, file, &p);
        if (memcmp(&p, &real.players[i], sizeof p) != 0) {
            looks_keep(&p, 1);
            s_ed.orig.players[i] = p;
        }
    }
    s_ed.team = real;
    memcpy(s_ed.more, realMore, sizeof realMore);
    WorldEdit_Teams(&s_ed.team, 1);
    WorldEdit_Extras(file, ordinal, s_ed.more, s_ed.extras);
    looks_keep(s_ed.team.players, 16);
    looks_keep(s_ed.more, s_ed.extras);
    if (!strncmp((const char *)s_ed.team.team.teamName, (const char *)real.team.teamName, TEAM_NAME)) {
        /* (a country under today's name, teams.c: as the list shows it) */
        memcpy(s_ed.team.team.teamName, team->team.teamName, sizeof team->team.teamName);
        memcpy(s_ed.orig.team.teamName, team->team.teamName, sizeof team->team.teamName);
        memcpy(real.team.teamName, team->team.teamName, sizeof team->team.teamName);
    }
    s_ed.was = s_ed.team;
    memcpy(s_ed.wasMore, s_ed.more, sizeof s_ed.more);
    s_ed.page = 0;
    s_ed.on = 1;
    EditTeamsCallback(&s_ed.team);          /* (OK writes the team back) */
    s_ed.on = 0;
    keep_changes(&real, realMore);
    /* the list it was chosen from */
    memcpy(team->team.teamName, s_ed.team.team.teamName, sizeof team->team.teamName);
    memcpy(team->team.coachName, s_ed.team.team.coachName, sizeof team->team.coachName);
    memcpy(&team->team.prShirtType, &s_ed.team.team.prShirtType, 2 * KIT);
}

static const char *world_shown(void)
{
    const WorldId w = World_Current();
    static char t[40];
    if (TeamDb_SeasonYear())
        snprintf(t, sizeof t, "SEASON %d-%02d", (int)TeamDb_SeasonYear(), (int)((TeamDb_SeasonYear() + 1) % 100));
    else if (World_Icons())
        snprintf(t, sizeof t, "ICONS");
    else
        snprintf(t, sizeof t, "%s", w == WORLD_2627 ? "WORLD 2026-27" : w == WORLD_8485 ? "EUROPE 1984-85" : "WORLD 1996-97");
    return t;
}

void WorldEdit_Menu(void)
{
    extern void SaveSelectedTeams(void), RestoreSelectedTeams(void), CommonMenuExit(void);
    extern void ChooseTeamsDialog(uint16_t showClub, uint16_t showNational, uint16_t showOrigCustom, uint8_t *title, void *onSelect);
    static const char *const go[] = { "CONTINUE", "BACK" };
    static char title[64];
    char text[600];
    const uint16_t type = _gameType, sel = _selTeamNumber;
    _gameType = 0;                          /* (a contest in memory waits, as for a friendly) */
    live();
    if (!s_seen) {                          /* the first time in this world */
        snprintf(text, sizeof text, "%s||TEAMS: NAMES, COACHES, HOME AND AWAY KITS.|PLAYERS: NAMES, SKIN AND HAIR.||"
                 "SKILLS AND POSITIONS STAY THE SAME.|YOUR CHANGES ARE IN EVERY NEW GAME YOU START.|"
                 "CAREERS YOU HAVE ALREADY STARTED ARE NOT CHANGED.|RESTORE PUTS A TEAM BACK AS IT WAS.", world_shown());
        if (ModApi_ShowDialog("EDIT WORLD", text, go, 2, 0) != 0) {
            _gameType = type;
            CommonMenuExit();
            return;
        }
        live_save();
    }
    SaveSelectedTeams();
    _selTeamNumber = 0xFFFF;
    _numSelectedTeams = 0;
    snprintf(title, sizeof title, "EDIT %s", world_shown());
    s_choosing = 1;
    ChooseTeamsDialog(1, 1, 0, (uint8_t *)title, (void *)on_team);
    s_choosing = 0;
    _selTeamNumber = sel;
    _gameType = type;
    RestoreSelectedTeams();
    _teamsLoaded = 0;                       /* (read again, with what was changed) */
    CommonMenuExit();
}

const ModDef ModDef_editworld = {
    .slug = SLUG,
    .careerNew = career_new,
    .careerSave = career_save,
    .careerLoad = career_load,
};

#else
typedef int world_edit_is_empty;
#endif
