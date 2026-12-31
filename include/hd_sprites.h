/*
 * hd_sprites.h -- HD Sprites (SuperSWOS, src/mod_hdsprites.c): the engine's side of it. Drawing only.
 */
#ifndef SWOS_HD_SPRITES_H
#define SWOS_HD_SPRITES_H

#include <stdint.h>

struct SpriteGraphics;

/* A sprite's pixels about to take a team's colours: what each pixel is, kept (a player's frames only). */
void    HdSprites_Raw(int32_t image, const uint8_t *px, int32_t wquads, int32_t lines);
/* What each raw colour (0..16) of it was made: a set whose bigger hair hides some of them. */
void    HdSprites_Own(int32_t image, const uint16_t *table);
/* The two sides' shirt types (kit_variants.h): hoops and stripes are finer in HD. */
void    HdSprites_Shirts(uint8_t one, uint8_t two);
/* and the designs of their shorts and socks (kit_parts.h) */
struct KitParts;
void    HdSprites_Parts(int32_t side, const struct KitParts *p);
/* The same for the next man HdSprites_MakeRaw makes. */
void    HdSprites_NextParts(const struct KitParts *p);
/* A frame's sprites, live or a replay's: before the first, and after the last. */
void    HdSprites_Begin(void);
void    HdSprites_End(void);
/* One about to be drawn at x, y of the frame: 1 when he is shown in HD, and is left out of the frame. */
int32_t HdSprites_Draw(const struct SpriteGraphics *gfx, int32_t x, int32_t y);
/* Round the drawing of a goal (sprites 1091, 1092; any other sprite: nothing happens): the pitch has the same goal under it, so
 * what it covers cannot be seen as a change. End may be called without a Begin. */
void    HdSprites_GoalBegin(int32_t image, int32_t x, int32_t y);
void    HdSprites_GoalEnd(void);
/* The men put back in a picture of the 8-bit frame (F12). NULL: whether there are any. */
int32_t HdSprites_Paste(uint32_t *argb, int32_t pitch);

/* ---- men shown elsewhere: the line-ups (hd_lineup.c), the cup won (mod_bigmatches.c), the fans on the pitch (mod_invasion.c) ---- */

/* A picture in HD: w x h of the game's pixels, HD_FINER times finer each way, in a clear edge one wide: (w * 4 + 2) x (h * 4 + 2),
 * R G B A. A man's has HD_ROOM_X blocks of room at each side of his frame and HD_ROOM_Y over it. Freed by HdSprites_Free. */
enum { HD_FINER = 4, HD_ROOM_X = 3, HD_ROOM_Y = 3, HD_WIDEST = 22, HD_TALLEST = 27, HD_COLOURS = 17 };
typedef struct { uint8_t *rgba; uint8_t w, h; } HdPicture;

int32_t HdSprites_On(void);
/* A kit's colour as the players in HD wear it: the game's bright ones softer. */
void    HdSprites_Cloth(uint8_t rgb[3]);
/* From a raw frame (w across), which of the 101 it is, a LOOK_*, his shirt type (0 as the frame has it) and each raw colour's
 * own. */
int32_t HdSprites_MakeRaw(HdPicture *out, const uint8_t *raw, int32_t w, int32_t h, int32_t frame, int32_t look, uint8_t shirt, const uint8_t rgb[HD_COLOURS][3]);
/* One of the match's own sprites as it is now. noBall: a throw-in's, without the ball. */
int32_t HdSprites_MakeImage(HdPicture *out, int32_t image, int32_t noBall);
/* Between Begin and End, in the order things are drawn: at x, y of the frame (at most HD_WIDEST x HD_TALLEST). It is kept by
 * the caller. 0: no room, or not on. */
int32_t HdSprites_Put(const HdPicture *p, int32_t x, int32_t y);
void    HdSprites_Free(HdPicture *p);

#endif
