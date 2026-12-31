/* kit_patterns.h -- the shirts beyond the original's four (src/kit_patterns.c). SDL only. */
#ifndef KIT_PATTERNS_H
#define KIT_PATTERNS_H

#include <stdint.h>

#include "game_types.h"

enum { KIT_BAND = 1, KIT_CENTRE = 2, KIT_SASH = 4, KIT_HALVES = 5, KIT_CHECKS = 6,      /* (kit_variants.json's numbers) */
       KIT_TRIM = 7, KIT_THIN = 8, KIT_CROSS = 9, KIT_DIAGONAL = 10, KIT_TOPS = 11,      /* (ours: collar and cuffs ... top and bottom) */
       KIT_V = 12, KIT_SASH_BACK = 13 };                                             /* (the sash from his other shoulder: SASH pressed again) */
#define KIT_DESIGNS 15                  /* the original's 4, then these 11 (the two sashes are one) */
enum { KIT_SLEEVE = 1, KIT_CUFF = 2 };  /* KitDesign_Second's `sleeve` */

uint8_t KitDesign_Type(int32_t i);      /* a design's shirt type byte */
int32_t KitDesign_Of(uint8_t type);     /* and the other way */
uint8_t KitDesign_Pressed(uint8_t worn, int32_t i);     /* its button pressed: the design's type; SASH on a sash turns it round */

void    KitPattern_PaintSets(uint16_t first, uint8_t shirtType);
void    KitPattern_PaintLittle(uint16_t sprite, uint8_t shirtType);
void    KitPattern_PaintFrame(SpriteGraphics *g, uint8_t shirtType, int32_t frame);   /* a match's frame, a copy of it */
int32_t KitDesign_Second(uint8_t type, int32_t x, int32_t y, int32_t w, int32_t h, int32_t sleeve);
void    KitDesign_Icon(uint8_t type, int32_t x, int32_t y, uint8_t one, uint8_t two, void (*plot)(int32_t, int32_t, uint8_t));
struct KitParts;
int32_t NewKits_Parts(const char *name, const uint8_t key[5], struct KitParts *out);     /* a dressed team's shorts and socks: 0 none */
void    NewKits_Renamed(const TeamFile *team, const char *name);
void    NewKits_Dress(TeamFileEx *teams, int32_t n);     /* teams as read from their file: the mod newkits */

#endif
