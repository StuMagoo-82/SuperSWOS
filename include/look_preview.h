/* look_preview.h -- the team editor's big player (src/look_preview.c). SDL only. */
#ifndef LOOK_PREVIEW_H
#define LOOK_PREVIEW_H

#include "game_types.h"

uint32_t LookPreview_Key(const TeamFileEx *team, int32_t player);       /* another number: draw it again */
void     LookPreview_Draw(const TeamFileEx *team, int32_t player, int32_t x, int32_t y, int32_t w, int32_t h);
enum { LOOK_PICTURE_W = 16, LOOK_PICTURE_H = 15 };
int32_t  LookPreview_Picture(const TeamFileEx *team, int32_t player, uint8_t *rgba);     /* 1: drawn */

/* (HD Sprites' line-ups, hd_lineup.c) The match's sheets read; a man facing us as raw pixels, and each raw colour's own. */
struct KitLook;
void    LookPreview_Files(void);
int32_t LookPreview_Raw(const struct KitLook *kit, int32_t look, int32_t skin, uint8_t *raw, uint8_t rgb[17][3]);

#endif
