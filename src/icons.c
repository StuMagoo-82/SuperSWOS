/*
 * icons.c -- SuperSWOS's ICONS (include/icons.h), by Stu Magoo Games. GPL-3.0-or-later.
 */
#include "icons.h"

#if defined(SWOS_SDL_BUILD)
#include "menu_dialog.h"
#include "menu_look.h"
#include "menu_system.h"
#include "mod_api.h"
#include "mods.h"
#include "platform_sdl.h"
#include "world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* "ICN1", clubs (4); a club: file, ordinal, name (17), division, men (2), then its men: name (23), nation, position and
 * face, the skills (4), price, the best he becomes, age. The first sixteen stand in the places its tactics have. */
enum { CLUB = 22, MAN = 32, CLUBS = 2048 };
typedef struct {
    const uint8_t *at;
    int32_t        first;
} Club;
static uint8_t *s_data;
static Club     s_club[CLUBS];
static int32_t  s_clubs, s_men, s_tried;
static const uint8_t **s_man;
static int16_t  s_of[256][256];         /* a file's club: its place in s_club + 1 */

static int32_t men_of(const uint8_t *c) { return c[20] | c[21] << 8; }

static int32_t load(void)
{
    char path[1200];
    uint32_t len = 0;
    if (s_tried)
        return s_clubs > 0;
    s_tried = 1;
    const char *dir = ModApi_ModDir("superswos");
    if (!dir)
        return 0;
    snprintf(path, sizeof path, "%s/icons/icons.bin", dir);
    s_data = (uint8_t *)ModApi_ReadFile(path, &len);
    if (!s_data || len < 8 || memcmp(s_data, "ICN1", 4) != 0) {
        fprintf(stderr, "[icons] no %s\n", path);
        return 0;
    }
    const int32_t n = s_data[4] | s_data[5] << 8;
    s_man = (const uint8_t **)malloc((len / MAN + 1) * sizeof *s_man);
    const uint8_t *p = s_data + 8, *end = s_data + len;
    for (int32_t i = 0; s_man && i < n && i < CLUBS && end - p >= CLUB; i++) {
        const int32_t men = men_of(p);
        if (men < 16 || end - p < CLUB + men * MAN)
            break;
        s_club[i].at = p;
        s_club[i].first = s_men;
        s_of[p[0]][p[1]] = (int16_t)(i + 1);
        p += CLUB;
        for (int32_t k = 0; k < men; k++, p += MAN)
            s_man[s_men++] = p;
        s_clubs++;
    }
    fprintf(stderr, "[icons] %d teams, %d men\n", (int)s_clubs, (int)s_men);
    return s_clubs > 0;
}

int32_t Icons_There(void) { return load(); }
int32_t Icons_All(void) { return load() ? s_men : 0; }

static void man(PlayerFile *p, const uint8_t *m)
{
    memset(p, 0, sizeof *p);
    memcpy(p->playerName, m, 22);
    p->nationality = (int8_t)m[23];
    p->positionAndFace = (uint8_t)m[24];
    p->passing = (int8_t)m[25];
    p->velocityHeading = (int8_t)m[26];
    p->tacklingControl = (int8_t)m[27];
    p->speedFinishing = (int8_t)m[28];
    p->price = (int8_t)m[29];
}

int32_t Icons_Man(int32_t at, IconMan *m)
{
    if (!load() || at < 0 || at >= s_men || !s_man[at][0])
        return 0;
    man(&m->p, s_man[at]);
    m->pot = s_man[at][30];
    m->age = s_man[at][31];
    return 1;
}

int32_t Icons_ClubOf(int32_t at, int32_t *file, int32_t *ordinal)
{
    int32_t lo = 0, hi = s_clubs - 1;
    if (!load() || at < 0 || at >= s_men)
        return 0;
    while (lo < hi) {
        const int32_t mid = (lo + hi + 1) / 2;
        if (s_club[mid].first <= at) lo = mid; else hi = mid - 1;
    }
    *file = s_club[lo].at[0];
    *ordinal = s_club[lo].at[1];
    return 1;
}

int32_t Icons_Men(int32_t file, int32_t ordinal, int32_t *first, int32_t *starters)
{
    if (!load() || file < 0 || file > 255 || ordinal < 0 || ordinal > 255 || !s_of[file][ordinal])
        return 0;
    const Club *c = &s_club[s_of[file][ordinal] - 1];
    *first = c->first;
    *starters = 16;
    return men_of(c->at);
}

void Icons_Teams(TeamFileEx *t, int32_t n)
{
    if (!World_Icons() || !load())
        return;
    for (int32_t i = 0; i < n; i++) {
        const int32_t file = t[i].team.countryNumber, ordinal = t[i].team.teamOrdinal;
        const int32_t k = s_of[file & 255][ordinal & 255];
        if (!k || strncmp((const char *)t[i].team.teamName, (const char *)s_club[k - 1].at + 2, 16) != 0)
            continue;                   /* (another file's: its own men) */
        const Club *c = &s_club[k - 1];
        t[i].team.league = (int8_t)c->at[19];
        for (int32_t j = 0; j < 16; j++) {
            PlayerFile *p = &t[i].players[t[i].team.playerNumbers[j] & 15];
            const int8_t shirt = p->shirtNumber;
            if (!s_man[c->first + j][0])        /* (a small nation: 96/97's man there) */
                continue;
            man(p, s_man[c->first + j]);
            p->shirtNumber = shirt;
        }
    }
}

/* ---- its button ---- */

static void chosen(void)
{
    extern int32_t World_Choose(int32_t want, const char *title, const char *why);
    extern void CommonMenuExit(void);
    if (World_Icons())
        World_Choose(WORLD_9697, "ICONS", "Leave ICONS? The game restarts in 1996-97.|Your ICONS careers are kept: come back here for them.");
    else if (!Icons_There()) {
        static const char *const ok[] = { "OK" };
        MenuDialog_Show("ICONS", "The ICONS squads are missing: install SuperSWOS again.", ok, 1, 0);
    } else
        World_Choose(WORLD_ICONS, "ICONS", "The greatest players of all time, at the clubs they made their names with.|"
                     "Every club has its best ever squad, and its other heroes come up through the youth team.|"
                     "ICONS has saves of its own. The game restarts to play it.");
    CommonMenuExit();
}

void Icons_MenuRow(void)
{
    enum { ROW = 9 };                   /* (SEASON's) */
    extern MenuEntry _menuEntries[];
    extern int32_t g_originalMainMenu;
    if (!Mods_IsOn("superswos") || g_originalMainMenu)
        return;
    _menuEntries[ROW].fg = (uintptr_t)(World_Icons() ? "LEAVE ICONS" : "ICONS");
    _menuEntries[ROW].onSelect = (MenuEntryFn)(void (*)(void))chosen;
    MenuLook_Gold(&_menuEntries[ROW]);
}
#endif
