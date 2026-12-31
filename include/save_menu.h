/* save_menu.h -- SuperSWOS's LOAD and SAVE screens (src/save_menu.c), by Stu Magoo Games. GPL-3.0-or-later. */
#ifndef SAVE_MENU_H
#define SAVE_MENU_H

#include <stdint.h>

int32_t SaveMenu_On(void);
/* A save to load: 0 (_selectedFilename, _extension set) or 1. */
int16_t SaveMenu_Load(void);
/* A name to save under, of this kind ('.CAR' ..): 0 or 1. `name` the one it has. */
int16_t SaveMenu_Save(uint32_t ext, const uint8_t *name, const uint8_t *title);
/* A save of another world was chosen and the game started again for it: that world's tag, or NULL (main.c, once). */
const char *SaveMenu_PendingWorld(void);
/* The career club's match is over: an autosave when its main screen is next there. */
void SaveMenu_MatchPlayed(void);
/* The career loaded or saved is this file: an autosave is nobody's name to save under. */
void SaveMenu_Loaded(void);
void SaveMenu_MenuFrame(void);
void SaveMenu_Init(void);

#endif
