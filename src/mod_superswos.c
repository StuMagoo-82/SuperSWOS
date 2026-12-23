/*
 * mod_superswos.c -- SuperSWOS's logo on the main menu, by Stu Magoo Games. GPL-3.0-or-later.
 *
 * The logo is set into the menus' true-colour picture (the mod "backgrounds") at the picture's own sharpness, where the
 * game's logo stands, for as long as the main menu is up; the game's logo is hidden behind it. With no picture behind
 * the menus the game's own logo stays.
 */
#include "menu_look.h"
#include "mod_api.h"

#if defined(SWOS_SDL_BUILD)
#include "game_types.h"
#include "menu_system.h"
#include "mods.h"
#include "platform_sdl.h"
#include "display.h"
#include "gfx.h"
#include "../third_party/stb_image/stb_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "superswos"

extern const ModDef ModDef_backgrounds;
extern MenuEntry _menuEntries[];
extern int32_t Menu_IsMainMenu(void);

/* Where it stands in the game's frame: its middle's height and its own, in 1/272 of the screen. */
enum { LOGO_TOP = 8, LOGO_H = 66, SCREEN_H = 272 };

static uint8_t *s_with;                 /* the picture with the logo in it */
static const uint8_t *s_of;             /* made from */
static int32_t s_ofW, s_ofH;

/* `logo` (lw x lh) into `out` (w x h) at x, y, dw x dh: each pixel the mean of those it covers, blended by its alpha. */
static void set_in(uint8_t *out, int32_t w, int32_t h, const uint8_t *logo, int32_t lw, int32_t lh, int32_t x, int32_t y,
                   int32_t dw, int32_t dh)
{
    for (int32_t r = 0; r < dh; r++)
        for (int32_t c = 0; c < dw; c++) {
            if (x + c < 0 || x + c >= w || y + r < 0 || y + r >= h)
                continue;
            int32_t r0 = r * lh / dh, r1 = (r + 1) * lh / dh, c0 = c * lw / dw, c1 = (c + 1) * lw / dw;
            uint32_t sum[4] = { 0, 0, 0, 0 }, n = 0;
            r1 = r1 > r0 ? r1 : r0 + 1;
            c1 = c1 > c0 ? c1 : c0 + 1;
            for (int32_t i = r0; i < r1; i++)
                for (int32_t j = c0; j < c1; j++, n++) {
                    const uint8_t *p = logo + ((size_t)i * lw + j) * 4;
                    for (int32_t k = 0; k < 3; k++)
                        sum[k] += (uint32_t)p[k] * p[3];
                    sum[3] += p[3];
                }
            uint8_t *o = out + ((size_t)(y + r) * w + x + c) * 4;
            for (int32_t k = 0; k < 3; k++)
                o[k] = (uint8_t)((sum[k] + (uint32_t)o[k] * (255u * n - sum[3])) / (255u * n));
        }
}

static const uint8_t *with_logo(const uint8_t *picture, int32_t w, int32_t h)
{
    if (s_with && s_of == picture && s_ofW == w && s_ofH == h)
        return s_with;
    char path[1200];
    int lw = 0, lh = 0, n = 0;
    snprintf(path, sizeof path, "%s/logo_hd.png", ModApi_ModDir(SLUG));
    uint8_t *logo = stbi_load(path, &lw, &lh, &n, 4);
    uint8_t *made = logo ? malloc((size_t)w * h * 4) : NULL;
    if (made) {
        memcpy(made, picture, (size_t)w * h * 4);
        const int32_t dh = h * LOGO_H / SCREEN_H, dw = dh * lw / lh;
        set_in(made, w, h, logo, lw, lh, (w - dw) / 2, h * LOGO_TOP / SCREEN_H, dw, dh);
    }
    stbi_image_free(logo);
    free(s_with);
    s_with = made;
    s_of = picture;
    s_ofW = w;
    s_ofH = h;
    return made;
}

static void draw_begin(void)
{
    static int32_t shown;               /* the logo is in the picture now */
    const uint8_t *picture = NULL;
    int32_t w = 0, h = 0;
    const int32_t main = Menu_IsMainMenu();
    if (!Platform_MenuBackdropOn()) {   /* (none, or another screen's own: the next picture comes without the logo) */
        shown = 0;
        return;
    }
    if (!main && !shown)
        return;
    if (!ModDef_backgrounds.menuBackdrop || !Mods_IsOn("backgrounds") ||
        !ModDef_backgrounds.menuBackdrop(&picture, &w, &h) || !picture)
        return;
    const uint8_t *made = main ? with_logo(picture, w, h) : NULL;
    if (made)
        _menuEntries[0].isInvisible = 1;
    Platform_SetMenuBackdrop(made ? made : picture, w, h);      /* (the same one again costs nothing) */
    shown = made != NULL;
}

/* The MODS screen's SuperSWOS rows in gold (mods_menu.c ModsMenu_GoldRows): every pixel still the box's own, and its frame. */
static void gold_rows(void)
{
    extern int32_t ModsMenu_GoldRows(int16_t (*row)[4], int32_t max, int32_t *colour);
    enum { W = 240, H = 16 };
    static GfxTexture *tex[8];                  /* (one a row: the draws are made together, later) */
    static uint8_t px[H][W][4];
    int16_t row[8][4];
    int32_t colour;
    uint8_t r, g, b;
    if (!ModApi_InMenus() || MenuLook_On())
        return;
    const int32_t n = ModsMenu_GoldRows(row, 8, &colour);
    const uint8_t *fb = n ? Platform_FrameShown() : NULL;
    if (!fb)
        return;
    Platform_PaletteRgb(2, &r, &g, &b);         /* (white as it is now: the menus fade) */
    for (int32_t k = 0; k < n; k++) {
        const int32_t x0 = row[k][0] + _menu_draw_x_offset, y0 = row[k][1], w = row[k][2] < W ? row[k][2] : W, h = row[k][3] < H ? row[k][3] : H;
        if (!tex[k] && !(tex[k] = Gfx_CreateTexture(W, H, 0)))
            return;
        memset(px, 0, sizeof px);
        for (int32_t y = 0; y < h; y++)
            for (int32_t x = 0; x < w; x++) {
                if (x0 + x < 0 || x0 + x >= _screen_width || y0 + y >= _screen_height)
                    continue;
                const uint8_t c = fb[(size_t)(y0 + y) * FRONTBUFFER_ROW_STRIDE_BYTES + (size_t)(x0 + x)];
                const int32_t top = !y || !x, low = y == h - 1 || x == w - 1;
                static const uint8_t kGold[3][3] = { { 176, 130, 30 }, { 240, 200, 96 }, { 104, 74, 14 } };
                if (c != colour && !((top || low) && c != 2))       /* (the text, or the cursor's white frame) */
                    continue;
                const uint8_t *q = kGold[top ? 1 : low ? 2 : 0];
                px[y][x][0] = (uint8_t)(q[0] * r / 255);
                px[y][x][1] = (uint8_t)(q[1] * r / 255);
                px[y][x][2] = (uint8_t)(q[2] * r / 255);
                px[y][x][3] = 255;
            }
        Gfx_UpdateTexture(tex[k], px, W * 4);
        const SDL_FRect dst = { (float)x0, (float)y0, (float)W, (float)H };
        Gfx_SetSpace(GFX_SPACE_PICTURE);
        Gfx_SetBlend(GFX_BLEND_ALPHA);
        Gfx_DrawTexture(tex[k], NULL, &dst);
    }
}

const ModDef ModDef_superswos = {
    .slug = SLUG,
    .menuDrawBegin = draw_begin,
    .frameUnder = gold_rows,
};
#else
const ModDef ModDef_superswos = { .slug = "superswos" };
#endif
