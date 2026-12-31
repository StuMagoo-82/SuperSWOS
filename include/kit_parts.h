/*
 * kit_parts.h -- the designs of a kit's shorts and socks (SuperSWOS, src/kit_parts.c): shorts with a trim at their foot or a bar
 * down their sides, socks with tops of another colour or hooped, each with a second colour of its own. Seen in HD.
 *
 * The game's record of a team has no room for them, so they are kept beside it, by the team's name and the kit they belong to:
 * a kit whose colours are changed by the game for a match, or that is another club's by now, has none.
 */
#ifndef KIT_PARTS_H
#define KIT_PARTS_H

#include "kit_art.h"

enum { PARTS_PLAIN, SHORTS_TRIM, SHORTS_BARS, SOCKS_TOPS = 1, SOCKS_HOOPS = 2, PARTS_DESIGNS = 3 };
enum { KIT_KEY = 5 };

/* A kit as it is looked for: its type and colours; a plain shirt's second colour is nothing. */
void    KitParts_Key(uint8_t type, uint8_t stripes, uint8_t basic, uint8_t shorts, uint8_t socks, uint8_t key[KIT_KEY]);
int32_t KitParts_Any(const KitParts *p);
/* Every value in its range. */
void    KitParts_Tidy(KitParts *p);
/* A team's first or second kit's; all plain when it has none. */
void    KitParts_Of(const TeamFile *team, int32_t second, KitParts *out);
/* As the world has it, whatever was changed since. */
void    KitParts_Default(const TeamFile *team, int32_t second, KitParts *out);
/* What a side of the match on now wears. */
void    KitParts_Worn(const TeamGame *team, KitParts *out);
/* At kick-off: a side in a kit chosen for this match (NULL: not chosen). */
void    KitParts_Match(int32_t side, const TeamFile *team, const KitLook *look);
/* A team's own while the game runs (a custom team, as it is read), and no longer. */
void    KitParts_Put(const TeamFile *team, int32_t second, const KitParts *p);
void    KitParts_Forget(const TeamFile *team);

/* The team editor: the team in it, and its two kits' as they are changed; put back; kept on OK (1: they were changed). */
void      KitParts_EditBegin(const TeamFile *edited);
KitParts *KitParts_Edit(int32_t second);        /* NULL: no editor */
void      KitParts_EditSet(const KitParts two[2]);
void      KitParts_EditUndo(void);
int32_t   KitParts_EditOK(int32_t file);        /* file: the original's custom teams, kept in a file of ours */
void      KitParts_EditEnd(void);

#endif
