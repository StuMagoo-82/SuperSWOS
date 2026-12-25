/* back_button.h -- Back Button (bin/mods/backbutton): a pad's second button (Circle, B), ESC or BACKSPACE goes back in the
 * menus, and the pad's or BACKSPACE on the bench. In a match being played the button is fire, as ever.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS. SDL. */
#ifndef BACK_BUTTON_H
#define BACK_BUTTON_H
#include <stdint.h>

#ifdef SWOS_SDL_BUILD
int32_t InputSDL_BackInMenu(void);              /* a menu frame, after its controls: 1 back was pressed */
int32_t InputSDL_BackOnBench(int32_t player);   /* a match frame, the bench open: 1 that player pressed it */
void    MenuMouse_Back(void);                   /* the screen's way back (menu_mouse.c), before its entry is asked */
#else
#define InputSDL_BackInMenu() 0
#define InputSDL_BackOnBench(player) 0
#define MenuMouse_Back() ((void)0)
#endif
#endif
