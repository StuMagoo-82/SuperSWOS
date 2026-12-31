/* hd_crowd.h -- HD Sprites' supporters: the crowd in the two stands (src/hd_crowd.c), and the pictures a fan is made of, for those
 * on the pitch too (mod_invasion.c). SDL only. */
#ifndef HD_CROWD_H
#define HD_CROWD_H

#include <stdint.h>

#include "hd_ground.h"
#include "hd_sprites.h"
#include "mod_api.h"

struct GfxTexture;
typedef struct { float r, g, b; } HdRgb;
typedef struct { HdRgb hair, shirt, second, legs, shoes; uint8_t dark; } HdFan;       /* (dark: his skin) */

/* A fan in one of the match's raw frames (w across), in trousers. */
int32_t HdFan_Make(HdPicture *out, const uint8_t *raw, int32_t w, int32_t h, int32_t frame, int32_t look, const HdFan *o);
enum { HD_WAVES = 6 };
/* A scarf held up, waving: 16 x 5. */
int32_t HdFan_Scarf(HdPicture *out, int32_t wave, HdRgb one, HdRgb two);

void           HdCrowd_Raw(void);                       /* the match's sets as they come (ModDef.playerSetsRaw) */
ModPitchTileFn HdCrowd_Tiles(void);                     /* the stands with nobody in them; NULL: the game's own crowd */
void           HdCrowd_Match(void);                     /* another match, or another replay */
void           HdCrowd_Keep(void);                      /* a frame's pitch is drawn, nothing over it yet */
void           HdCrowd_Draw(const uint8_t *shown, const uint8_t *hud, float qx, float qy, float fade, int32_t linear);

void           HdCrowd_Paste(uint32_t *argb, int32_t pitch, const uint8_t *shown);       /* F12 */

/* ---- shared with hd_ground.c: things drawn over the picture, in its pixels ---- */
HdRgb          HdCrowd_Colour(uint8_t index);           /* the match's own palette, whatever fade it is at */
void           HdDraw_Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float tw, float th, const uint8_t rgb[3], uint8_t alpha);
void           HdDraw_Show(struct GfxTexture *tex);     /* all since the last */
void           HdDraw_Cover(float x0, float y0, float x1, float y1);      /* what the game drew there after its pitch goes over it */
HdView         HdCrowd_View(const uint8_t *shown, const uint8_t *hud, float qx, float qy, float fade, int32_t linear);
int32_t        HdCrowd_Ready(void);                     /* the stands are ours */

#endif
