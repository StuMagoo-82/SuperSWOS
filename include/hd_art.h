/*
 * hd_art.h -- the menus' small pictures in HD (SuperSWOS, src/hd_art.c): the kits, the players in them, the tactics' pitch, the
 * arrows and ticks. The game draws them in its own frame as ever and tells of each here; where one still stands at the present,
 * hd_menus.c has it drawn at the window's own pixels in its place. Drawing only.
 */
#ifndef SWOS_HD_ART_H
#define SWOS_HD_ART_H

#include "kit_art.h"

#include <stdint.h>

enum { HDART_SHIRT, HDART_SHORTS, HDART_SOCKS, HDART_DESIGN, HDART_SHORTS_ICON, HDART_SOCKS_ICON, HDART_MAN, HDART_FIGURE, HDART_STARS, HDART_BALL, HDART_NUMBER, HDART_PANEL, HDART_PITCH,
       HDART_UP, HDART_DOWN, HDART_LEFT, HDART_RIGHT, HDART_TICK, HDART_CROSS };
typedef struct {
    int32_t what;
    int32_t x, y, w, h;         /* where the game drew it, as a menu's entry is placed: it is in the middle of this */
    KitLook kit;                /* (a design: its type) */
    int32_t look, skin, view;   /* a man's: LOOK_*, his skin (HAIR_BROWN ..); a figure's: 0 facing us, 1 his back, 2 to the right */
    int32_t value;              /* a number; how many half stars; a panel's colour in the menu's palette */
} HdArt;

/* Before a picture is drawn over another (else all of its box is taken for its own); then, drawn, what it is. */
void    HdArt_Before(int32_t x, int32_t y, int32_t w, int32_t h);
void    HdArt_Drawn(const HdArt *a);
/* A menu's sprite, just drawn: known to this or not. */
void    HdArt_Sprite(int32_t index, int32_t x, int32_t y, int32_t w, int32_t h);
/* The whole menu is drawn again; or what is in this box is. */
void    HdArt_Begin(void);
void    HdArt_Clear(int32_t x, int32_t y, int32_t w, int32_t h);

/* hd_menus.c: which still stand in `frame`, their pixels marked (1 a panel's or a pitch's, 2 another's, 3 another's
 * on one of those: w x h bytes); then drawn: 1 the panels and pitches, 2 the others, 3 all. */
void    HdArt_Look(const uint8_t *frame, int32_t w, int32_t h, uint8_t *mark);
void    HdArt_Show(float light, int32_t which);

#endif
