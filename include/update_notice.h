/*
 * update_notice.h -- SuperSWOS: "VERSION 1.2 IS OUT" on the main menu (src/update_notice.c), by Stu Magoo Games.
 */
#ifndef UPDATE_NOTICE_H
#define UPDATE_NOTICE_H
#include <stdint.h>

void UpdateNotice_Start(void);          /* asks, once, in the background */
void UpdateNotice_Row(void);            /* the main menu's row for it, shown or not (menus.c CommonMenuExit) */
void UpdateNotice_Frame(void);          /* a menu frame: the answer may have come while the main menu is up */
#endif
