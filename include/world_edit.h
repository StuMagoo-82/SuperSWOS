/*
 * world_edit.h -- SuperSWOS's EDIT WORLD (src/world_edit.c): the player's own names, kits and looks for the world's teams.
 * Skills, positions, values and who plays where are never touched. SDL only, offline.
 *
 * The edits are kept a world at a time and laid over a team as it is read from its file, so every new game has them. A
 * career keeps the edits it began with in its own save: editing the world later changes no career that has begun.
 */
#ifndef WORLD_EDIT_H
#define WORLD_EDIT_H

#include "game_types.h"
#include "kit_art.h"

#ifdef SWOS_SDL_BUILD
/* Teams as read from a file, and a club's players from the 17th on: the edits that count now laid over them. */
void     WorldEdit_Teams(TeamFileEx *teams, int32_t n);
void     WorldEdit_Extras(int32_t file, int32_t ordinal, PlayerFile *players, int32_t n);
/* Between the two, files are read as they are (the living career finds ages and more by the real names). */
void     WorldEdit_Suspend(int32_t on);
/* One player of a club (or a national team) anywhere, by the name he has in the file; and the club's name. */
void     WorldEdit_Player(int32_t file, int32_t ordinal, PlayerFile *player);
void     WorldEdit_TeamName(int32_t file, int32_t ordinal, int8_t name[17]);
/* The name a team has in its file, for what is found by it (derbies). */
const char *WorldEdit_RealName(uint16_t team, const char *name);
/* What teams read now would look like: another number whenever that changes. 0: no edits. */
uint32_t WorldEdit_Key(void);
/* Another game begins (InitCareerVariables): no career's own edits. */
void     WorldEdit_NewGame(void);

/* The main menu's button, and the team editor while it edits the world (edit_tactics.c). */
void     WorldEdit_Menu(void);
int32_t  WorldEdit_Editing(void);
int32_t  WorldEdit_Choosing(void);      /* a team for it: this world's own only */
void     WorldEdit_LayOut(void);
void     WorldEdit_Undo(void);
void     WorldEdit_BeforeOK(void);
#else
#define WorldEdit_RealName(team, name) (name)
#define WorldEdit_NewGame() ((void)0)
#define WorldEdit_Editing() 0
#endif
struct KitParts;
int32_t WorldEdit_Parts(const char *name, const uint8_t key[5], struct KitParts *out);     /* (kit_parts.c) 1: there */
#endif
