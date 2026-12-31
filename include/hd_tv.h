/*
 * hd_tv.h -- the TV Graphics in HD (SuperSWOS, src/hd_tv.c; mod_tv.c is what draws with it). Drawing only.
 */
#ifndef SWOS_HD_TV_H
#define SWOS_HD_TV_H

#include <stdint.h>

typedef struct { uint8_t r, g, b; } HdTvRgb;
/* A picture as a list of what is on it, in the game's pixels and parts of them. Zeroed, it is empty. */
typedef struct HdTvList { struct HdTvCmd *cmd; int32_t n, cap; } HdTvList;

enum { HDTV_FLAT, HDTV_GLOSS, HDTV_DOWN };      /* one colour; lit from over it, a line of light along its top; `left` at its top to `right` at its foot */
/* From x0, y0 to x1, y1, `lean` to the right at its top; a colour at its left and one at its right. */
void    HdTv_Block(HdTvList *l, float x0, float y0, float x1, float y1, float lean, HdTvRgb left, HdTvRgb right, uint8_t a, int32_t how);
/* The same, its two sides leaning each its own way. */
void    HdTv_BlockCut(HdTvList *l, float x0, float y0, float x1, float y1, float leanL, float leanR, HdTvRgb left, HdTvRgb right, uint8_t a, int32_t how);
/* A soft shadow under such a block, drawn before it. */
void    HdTv_Shadow(HdTvList *l, float x0, float y0, float x1, float y1, float lean);
/* `s` (Latin-1, 0x80 the euro) `size` tall, its capitals' middle at y; align -1 from x, 0 round it, 1 up to it. */
void    HdTv_Text(HdTvList *l, float x, float y, float size, const char *s, HdTvRgb c, int32_t align);
int32_t HdTv_Has(uint8_t c);            /* there is such a letter */
float   HdTv_TextWidth(float size, const char *s);
/* A side's shirt and shorts, 13 x 15, from x, y: its type (kit_variants.h) and three colours. */
void    HdTv_Kit(HdTvList *l, int32_t side, float x, float y, uint8_t type, HdTvRgb shirt, HdTvRgb second, HdTvRgb shorts);
/* A shirt alone, `size` of that one's, on grass: edged. `which` 0 or 1: at most two in a list. */
void    HdTv_Shirt(HdTvList *l, int32_t which, float x, float y, float size, uint8_t type, HdTvRgb shirt, HdTvRgb second);
/* A line of paint from middle to middle, so thick. */
void    HdTv_Line(HdTvList *l, float x0, float y0, float x1, float y1, float thick, HdTvRgb c);
/* Drawn now over the picture (between the presenter's frame and its present). */
void    HdTv_Show(const HdTvList *l);
/* The same into a picture of our own, `scale` of its pixels to one of the game's: its blocks and its words (0xAABBGGRR). */
void    HdTv_Paint(const HdTvList *l, uint32_t *out, int32_t w, int32_t h, float scale);
/* The same, everything darker: 1 as it is .. 0 black. */
void    HdTv_ShowFaded(const HdTvList *l, float light);

#endif
