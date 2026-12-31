/* hd_lineup.h -- HD Sprites on the line-ups' screen (src/hd_lineup.c). SDL only. */
#ifndef HD_LINEUP_H
#define HD_LINEUP_H

void HdLineUp_Files(void);      /* before the screen is drawn: a file's reading goes over it */
void HdLineUp_Begin(void);      /* its entries are ready: the little players hidden */
void HdLineUp_Over(void);       /* its wait is over: up till it has faded */
void HdLineUp_Draw(void);       /* over the picture (mod_hdsprites.c) */

#endif
