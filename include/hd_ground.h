/* hd_ground.h -- HD Sprites' ground (src/hd_ground.c): the photographers, the police, the dugouts and who sits in them, the
 * goals and their nets, the referee and the corner flags. SDL only. */
#ifndef HD_GROUND_H
#define HD_GROUND_H

#include <stdint.h>

#include "hd_sprites.h"

/* The pitch now has the game's ground, and ours is shown for it (and not the game's). */
int32_t        HdGround_On(void);
int32_t        HdGround_Looks(void);                    /* whether this pitch is laid out as the game's are */
const uint8_t *HdGround_Tile(int32_t cell, const uint8_t *tile);    /* a cell without them */

void           HdGround_Keep(int32_t snap);             /* a frame's pitch is drawn: snap of the crowd's 4 */
/* A sprite of the queue about to be drawn: its picture and what to add to its place. NULL: not one of ours. */
const HdPicture *HdGround_Sprite(int32_t image, int32_t *dx, int32_t *dy);
/* A goal's (1091, 1092) turn among the men, at x, y of the frame. */
void           HdGround_GoalKeep(int32_t image, int32_t x, int32_t y);
/* A bench's figure (bench_subs.c): 1 when it is shown in HD. */
int32_t        HdGround_Bench(int32_t image, int32_t x, int32_t y);
void           HdGround_BenchMan(int32_t look, int32_t skin, int32_t shirtType);    /* the next one's hair and skin, -1 as the sprite; his shirt */

/* Shown: what is behind the crowd (the bottom end's), then the rest. */
typedef struct { const uint8_t *shown, *hud; int32_t snap, cx, cy, w, h, night, linear; float qx, qy, fade; } HdView;
void           HdGround_Draw(const HdView *v, int32_t behind);
void           HdGround_DrawGoal(const HdView *v);      /* the goal's sprite */
void           HdGround_Paste(uint32_t *argb, int32_t pitch, const HdView *v, int32_t goal);
void           HdGround_Match(void);
void           HdGround_Shot(void);                     /* (each match frame: the photographers' flashes) */
void           HdGround_Flash(int32_t end, int32_t flashes);        /* 0 the top end, 1 the bottom */
/* The photographers in front of the cup's winners (mod_bigmatches.c): which 0 facing right, 1 left. */
const HdPicture *HdGround_Press(int32_t which);

/* mod_nets.c: how far a net (0 top, 1 bottom) is out now, in pixels; where across and how high it was hit. */
float          Nets_Out(int32_t goal, float *x, float *high);

#endif
