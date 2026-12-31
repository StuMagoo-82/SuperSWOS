/*
 * hd_lineup.c -- HD Sprites on the line-ups' screen (menus.c ShowStadiumInit): each little player in finer detail, in his
 * team's kit with his own hair and skin. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The screen's own little players are hidden and these drawn over it: the match's man facing us (look_preview.c), made finer
 * as the match's are (mod_hdsprites.c) and brought down to the size the little ones have. Drawing only.
 */
#include "hd_lineup.h"

#ifdef SWOS_SDL_BUILD

#include "gfx.h"
#include "hd_sprites.h"
#include "kit_parts.h"
#include "long_bench.h"
#include "look_preview.h"
#include "menu_system.h"
#include "mod_api.h"
#include "platform_sdl.h"
#include "player_hair.h"
#include "player_looks.h"
#include "team_colors.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { MEN = 22, ACROSS = 11, TALL = 15 };
extern int            _menu_draw_x_offset;
extern MenuEntry      _menuEntries[];
extern TeamGame       _topTeamInGame, _bottomTeamInGame;
extern const uint8_t *TeamColors_Worn(const TeamGame *team);

static struct { HdPicture pic; int32_t x, y, mid, foot; } s_man[MEN];     /* (x the middle of him, y his feet; mid, foot: in his picture) */
static int32_t s_tall;                          /* the tallest of them, in their pictures' pixels */
static int32_t s_up, s_over, s_sized;           /* the size the texture was made for */

void HdLineUp_Files(void)
{
    if (HdSprites_On())
        LookPreview_Files();
}

static int32_t man_make(HdPicture *out, TeamGame *team, int32_t place)
{
    const PlayerInfo *pi = LongBench_Player(team, (uint16_t)place);
    const uint8_t *worn = TeamColors_Worn(team);
    uint8_t raw[TALL * HAIR_FRAME_W], rgb[HD_COLOURS][3];
    if (!pi || !worn)
        return 0;
    const KitLook kit = { place ? worn[0] : 0, worn[1], worn[2], worn[3], worn[4] };
    const int32_t face = (uint8_t)pi->face2;
    int32_t look = place ? PlayerLooks_InMatch(team, pi) : LOOK_NONE;
    if (look == LOOK_NONE && (face == 3 || pi->blond) && place)
        look = LOOK_BLOND;
    const int32_t skin = PlayerHair_InMatchBrown(team, pi) ? HAIR_BROWN : face >= 2 ? 2 : face & 1;
    if (!LookPreview_Raw(&kit, look, skin, raw, rgb))
        return 0;
    for (int32_t k = 1; k < HD_COLOURS; k++)    /* (black hair, on the dark screen: a little lighter) */
        if ((k == 9 || k == 12 || k == 13 || k == 16) && rgb[k][0] + rgb[k][1] + rgb[k][2] < 130) {
            static const uint8_t kSeen[3] = { 72, 64, 66 };
            memcpy(rgb[k], kSeen, 3);
        }
    if (!place) {                               /* (a keeper's green) */
        static const uint8_t kGreen[3] = { 26, 104, 62 };
        memcpy(rgb[10], kGreen, 3);
        memcpy(rgb[11], kGreen, 3);
    }
    KitParts parts;
    KitParts_Worn(team, &parts);
    if (place)                                  /* (a keeper's are plain) */
        HdSprites_NextParts(&parts);
    return HdSprites_MakeRaw(out, raw, HAIR_FRAME_W, TALL, 3, look, 0, rgb);      /* (0: at this size thin hoops and stripes run into one colour) */
}

void HdLineUp_Begin(void)
{
    TeamGame *team[2] = { &_topTeamInGame, &_bottomTeamInGame };
    static const int32_t kFirst[2] = { 5, 32 };
    s_up = s_over = s_sized = 0;
    if (!HdSprites_On())
        return;
    for (int32_t i = 0; i < MEN; i++) {
        MenuEntry *e = &_menuEntries[kFirst[i / 11] + i % 11];
        HdSprites_Free(&s_man[i].pic);
        if (e->isInvisible || !man_make(&s_man[i].pic, team[i / 11], i % 11))
            continue;
        const HdPicture *p = &s_man[i].pic;
        const int32_t W = p->w * HD_FINER + 2, H = p->h * HD_FINER + 2;
        int32_t box[4] = { W, H, 0, 0 };
        for (int32_t k = 0; k < W * H; k++)
            if (p->rgba[k * 4 + 3] == 255) {
                box[0] = k % W < box[0] ? k % W : box[0];
                box[1] = k / W < box[1] ? k / W : box[1];
                box[2] = k % W > box[2] ? k % W : box[2];
                box[3] = k / W;
            }
        s_man[i].mid = (box[0] + box[2] + 1) / 2;
        s_man[i].foot = box[3] + 1;
        s_tall = s_up && s_tall > box[3] + 1 - box[1] ? s_tall : box[3] + 1 - box[1];
        s_man[i].x = (int16_t)e->x + e->dwWidth / 2 + _menu_draw_x_offset;
        s_man[i].y = (int16_t)e->y + 6;
        e->isInvisible = 1;
        s_up = 1;
    }
}

void HdLineUp_Over(void) { s_over = 1; }

/* Made at the size it is shown at, each pixel the mean of what it covers. */
static void small(int32_t man, uint8_t *to, int32_t pitch, int32_t w, int32_t h, float step)
{
    const HdPicture *p = &s_man[man].pic;
    const int32_t W = p->w * HD_FINER + 2, H = p->h * HD_FINER + 2;
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            float sum[4] = { 0 };
            int32_t n = 0;
            /* (his middle column and his feet stay where they are) */
            const float u = (float)s_man[man].mid + ((float)x - (float)w / 2) * step, v = (float)s_man[man].foot + (float)(y - h) * step;
            for (int32_t j = 0; j < 4; j++)
                for (int32_t i = 0; i < 4; i++, n++) {
                    const int32_t a = (int32_t)floorf(u + ((float)i + 0.5f) / 4 * step), b = (int32_t)floorf(v + ((float)j + 0.5f) / 4 * step);
                    const uint8_t *q = a < 0 || b < 0 || a >= W || b >= H ? NULL : p->rgba + (b * W + a) * 4;
                    if (!q || q[3] != 255)      /* (nor his shadow) */
                        continue;
                    for (int32_t c = 0; c < 3; c++)
                        sum[c] += q[c];
                    sum[3]++;
                }
            uint8_t *o = to + y * pitch + x * 4;
            for (int32_t c = 0; c < 3 && sum[3] > 0; c++)
                o[c] = (uint8_t)(sum[c] / sum[3]);
            o[3] = (uint8_t)(sum[3] * 255 / (float)n);
        }
}

void HdLineUp_Draw(void)
{
    static GfxTexture *tex;
    static int32_t cw, ch;
    uint8_t white, g, b;
    int32_t sw, sh;
    float px, py, pw, ph;
    if (!s_up)
        return;
    Platform_PaletteRgb(2, &white, &g, &b);
    if (ModApi_InMatch() || (s_over && white < 12) || !HdSprites_On()) {
        s_up = 0;
        return;
    }
    ModApi_ScreenSize(&sw, &sh);
    Gfx_PictureRect(&px, &py, &pw, &ph);
    const float scale = pw / (float)sw;
    enum { WIDE = 16, HIGH = 13 };              /* (of the game's pixels) */
    if (s_sized != (int32_t)(scale * 100)) {
        const int32_t w = (int32_t)ceilf(WIDE * scale), h = (int32_t)ceilf(HIGH * scale);
        uint8_t *all = calloc((size_t)(w * ACROSS) * (size_t)(h * 2), 4);
        if (!all)
            return;
        for (int32_t i = 0; i < MEN; i++)
            if (s_man[i].pic.rgba)
                small(i, all + (i / ACROSS * h * w * ACROSS + i % ACROSS * w) * 4, w * ACROSS * 4, w, h, (float)s_tall / (11.6f * scale));
        if (tex && (cw != w || ch != h)) {
            Gfx_DestroyTexture(tex);
            tex = NULL;
        }
        cw = w;
        ch = h;
        if (tex || (tex = Gfx_CreateTexture(w * ACROSS, h * 2, 0)))
            Gfx_UpdateTexture(tex, all, w * ACROSS * 4);
        free(all);
        s_sized = (int32_t)(scale * 100);
    }
    if (!tex)
        return;
    static const uint8_t kCorner[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    GfxVertex v[MEN * 6];
    int32_t nv = 0;
    for (int32_t i = 0; i < MEN; i++) {
        if (!s_man[i].pic.rgba)
            continue;
        const float left = floorf((float)s_man[i].x * scale + 0.5f) - (float)(cw / 2), top = floorf((float)s_man[i].y * scale + 0.5f) - (float)ch;
        for (int32_t k = 0; k < 6; k++) {
            GfxVertex *o = &v[nv++];
            o->position.x = (left + (float)(kCorner[k][0] * cw)) / scale;
            o->position.y = (top + (float)(kCorner[k][1] * ch)) / scale;
            o->color.r = o->color.g = o->color.b = white;
            o->color.a = 255;
            o->tex_coord.x = (float)(i % ACROSS + kCorner[k][0]) / ACROSS;
            o->tex_coord.y = (float)(i / ACROSS + kCorner[k][1]) / 2;
        }
    }
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    if (nv)
        Gfx_Geometry(tex, v, nv, NULL, 0);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

#endif
