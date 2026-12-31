/* icons.h -- SuperSWOS's ICONS: the best-ever squads of 1,165 clubs. GPL-3.0-or-later. */
#ifndef ICONS_H
#define ICONS_H

#include "game_types.h"

/* It is 96/97 as far as countries, leagues, cups and rules go (World_Current says so), with squads of its own, its own
 * divisions and its own saves (World_Tag: "icons"). The squads, and the men who come through the youth teams, are ours:
 * bin/mods/superswos/icons/icons.bin (scripts/icons/make_icons.py); a club's kit, manager and tactics are its own file's. */
int32_t World_Icons(void);

#if defined(SWOS_SDL_BUILD)
typedef struct {
    PlayerFile p;                       /* (at his best) */
    uint8_t    pot, age;                /* (age: 0, or the age he comes at) */
} IconMan;

int32_t Icons_There(void);              /* the database can be read */
void    Icons_Teams(TeamFileEx *t, int32_t n);          /* a file's teams get their squads and divisions */
int32_t Icons_Men(int32_t file, int32_t ordinal, int32_t *first, int32_t *starters);  /* how many a club has, and where they begin */
int32_t Icons_Man(int32_t at, IconMan *m);
int32_t Icons_ClubOf(int32_t at, int32_t *file, int32_t *ordinal);
int32_t Icons_All(void);                /* all the men there are */
void    Icons_MenuRow(void);            /* its button, where SEASON was */
#endif
#endif
