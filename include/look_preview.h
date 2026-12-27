/* look_preview.h -- the team editor's big player (src/look_preview.c). SDL only. */
#ifndef LOOK_PREVIEW_H
#define LOOK_PREVIEW_H

#include "game_types.h"

uint32_t LookPreview_Key(const TeamFileEx *team, int32_t player);       /* another number: draw it again */
void     LookPreview_Draw(const TeamFileEx *team, int32_t player, int32_t x, int32_t y, int32_t w, int32_t h);

#endif
