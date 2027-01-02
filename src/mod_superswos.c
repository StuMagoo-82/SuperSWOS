/*
 * mod_superswos.c -- SuperSWOS's logo on the main menu and its board behind the goal, by Stu Magoo Games. GPL-3.0-or-later.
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
#include "hd_sprites.h"
#include "icons.h"
#include "look_preview.h"
#include "update_notice.h"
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
static int32_t s_ofW, s_ofH, s_ofHd;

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

/* ICONS' own: its name under the logo, and six of its great players beside it, as the game draws them, in their countries'
 * strips (Stuart's six). */
extern int DataJson_LoadTeamFileForCountry(int countryNum, unsigned char *teamFileBuf, int maxTeams);
static void icons_in(uint8_t *made, int32_t w, int32_t h)
{
    enum { MEN = 6, BIG = 3, TOP = 24, TAG_TOP = 76, TAG_H = 15 };
    static const int16_t kAt[MEN] = { -168, -131, -94, 94, 131, 168 };
    static uint8_t man[MEN][LOOK_PICTURE_W * LOOK_PICTURE_H * 4];
    static HdPicture fine[MEN];                 /* (and with HD Sprites on) */
    static int32_t made_[2];
    const int32_t hd = HdSprites_On() != 0;
    int32_t men = made_[hd];
    extern int32_t LookPreview_Hd(const TeamFileEx *team, int32_t player, HdPicture *out);
    static const struct { const char *name, *nation; } kWho[MEN] = {
        { "DIEGO MARADONA", "ARGENTINA" }, { "PELE", "BRAZIL" }, { "CARLOS VALDERRAMA", "COLOMBIA" },
        { "ZINEDINE ZIDANE", "FRANCE" }, { "ALAN SHEARER", "ENGLAND" }, { "JIMMY JOHNSTONE", "SCOTLAND" },
    };
    if (!men) {
        uint8_t *buf = (uint8_t *)malloc(2 + 256 * sizeof(TeamFileEx));
        for (int32_t file = 80; buf && file <= 85; file++) {            /* (the national teams' files, for their kits) */
            const int32_t n = DataJson_LoadTeamFileForCountry(file, buf, 256);
            for (int32_t i = 0; i < n; i++) {
                TeamFileEx *t = (TeamFileEx *)(buf + 2) + i;
                for (int32_t k = 0; k < MEN; k++) {
                    IconMan m;
                    if (strncmp((const char *)t->team.teamName, kWho[k].nation, 17) != 0)
                        continue;
                    for (int32_t id = 0, all = Icons_All(); id < all; id++)
                        if (Icons_Man(id, &m) && strncmp((const char *)m.p.playerName, kWho[k].name, 22) == 0) {
                            t->players[0] = m.p;
                            men += hd ? LookPreview_Hd(t, 0, &fine[k]) : LookPreview_Picture(t, 0, man[k]);
                            break;
                        }
                }
            }
        }
        free(buf);
        made_[hd] = men;
        for (int32_t k = 0; hd && k < MEN; k++)             /* (no shadow behind them) */
            for (int32_t j = 0; fine[k].rgba && j < (fine[k].w * HD_FINER + 2) * (fine[k].h * HD_FINER + 2); j++)
                if (fine[k].rgba[j * 4 + 3] != 255)
                    fine[k].rgba[j * 4 + 3] = 0;
        fprintf(stderr, "[icons] beside the logo: %d of %d\n", (int)men, (int)MEN);
    }
    for (int32_t i = 0; men && i < MEN; i++) {          /* (whole blocks, as the game's own pixels: no softening) */
        const float one = (float)h * BIG / SCREEN_H;
        const float x0 = (float)w / 2 + (float)h * kAt[i] / SCREEN_H - one * LOOK_PICTURE_W / 2, y0 = (float)h * TOP / SCREEN_H;
        if (hd) {
            const float cell = one / HD_FINER;
            const int32_t aw = fine[i].w * HD_FINER + 2, ah = fine[i].h * HD_FINER + 2;
            if (fine[i].rgba)
                set_in(made, w, h, fine[i].rgba, aw, ah, (int32_t)(x0 - one * HD_ROOM_X - cell + 0.5f), (int32_t)(y0 - one * HD_ROOM_Y - cell + 0.5f),
                       (int32_t)((float)aw * cell + 0.5f), (int32_t)((float)ah * cell + 0.5f));
            continue;
        }
        for (int32_t y = 0; y < (int32_t)(one * LOOK_PICTURE_H); y++)
            for (int32_t x = 0; x < (int32_t)(one * LOOK_PICTURE_W); x++) {
                const int32_t px = (int32_t)x0 + x, py = (int32_t)y0 + y;
                const uint8_t *p = man[i] + ((int32_t)((float)y / one) * LOOK_PICTURE_W + (int32_t)((float)x / one)) * 4;
                if (p[3] && px >= 0 && px < w && py >= 0 && py < h)
                    memcpy(made + ((size_t)py * w + px) * 4, p, 3);
            }
    }
    char path[1200];
    int lw = 0, lh = 0, n = 0;
    snprintf(path, sizeof path, "%s/icons/tag.png", ModApi_ModDir(SLUG));
    uint8_t *tag = stbi_load(path, &lw, &lh, &n, 4);
    if (tag) {
        const int32_t dh = h * TAG_H / SCREEN_H, dw = dh * lw / lh;
        set_in(made, w, h, tag, lw, lh, (w - dw) / 2, h * TAG_TOP / SCREEN_H, dw, dh);
    }
    stbi_image_free(tag);
}

static const uint8_t *with_logo(const uint8_t *picture, int32_t w, int32_t h)
{
    if (s_with && s_of == picture && s_ofW == w && s_ofH == h && s_ofHd == HdSprites_On())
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
        if (World_Icons())
            icons_in(made, w, h);
    }
    stbi_image_free(logo);
    free(s_with);
    s_with = made;
    s_of = picture;
    s_ofW = w;
    s_ofH = h;
    s_ofHd = HdSprites_On();
    return made;
}

static void draw_begin(void)
{
    static int32_t shown;               /* the logo is in the picture now */
    const uint8_t *picture = NULL;
    int32_t w = 0, h = 0;
    const int32_t main = Menu_IsMainMenu();
    UpdateNotice_Frame();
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

/* ---- the board behind the goal ---- */

/* The game's board there says '96/'97, whatever the season, and now and then rolls round to SWOS and back (adverts.c, the
 * second advert). SuperSWOS has that one; SENSIBLE WORLD OF SOCCER's either side stay. The board is in the pitch's tiles, so
 * the replays, the night and the weather have it as they have the rest. */
enum { BOARD_W = 128, BOARD_H = 6 };
static const char *const kBoard[2][BOARD_H] = {       /* . charcoal, G gold (the palette's yellow), g the darker line, W white, e a cat's eye */
  {
    ".........GGGGGGGGGGGGGGGGGGGGGGGGGGG...WWWW.W..W.WWWW.WWWW.WWWW..GGGG..G...G..GGGG..GGGG.......GGGGGGGGGGGGGGGGGGGGGGGGGGGGG....",
    ".......................................W....W..W.W..W.W....W..W..G.....G...G..G..G..G...........................................",
    ".............gggggggggggggggggggggg....WWWW.W..W.WWWW.WWW..WWW...GGGG..G.G.G..G..G..GGGG......gggggggggggggggggggggg............",
    "..........................................W.W..W.W....W....W.W......G..GG.GG..G..G.....G........................................",
    ".................GGGGGGGGGGGGGGGGG.....WWWW.WWWW.W....WWWW.W..W..GGGG..G...G..GGGG..GGGG.....GGGGGGGGGGGGGGG....................",
    "................................................................................................................................",
  },
  {
    "GGGGGGGGGGGG.GGGGGGG.GGGGGG....G...G.GG.GGGGG.GGG.G....G....G....G....GGGGG....G....G.GGG.G....G....GGGGGGG.GGGGGGG.GGGGGGGGGGGG",
    "GGGGGGGGGGGG...GGG...GGGGGG.GGGGG.GG.GG.GGGGG..G..G.GG.G.GGGG.GG.G.GG.GGGGG.GGGG.GG.G..G..G.GGGG.GGGGGGGGGG...GGG...GGGGGGGGGGGG",
    "GGGGGGGGGGGG.WWW.WWW.GGGGGG....GG.GG.GG.GGGGG.G.G.G....G.G..G.GG.G.GG.GGGGG.G..G....G.G.G.G...GG....GGGGGGG.WWW.WWW.GGGGGGGGGGGG",
    "GGGGGGGGGGGG.WeWWWeW.GGGGGGGGG.GG.GG.GG.GGGGG.GGG.G.GG.G.GG.G.GG.G.GG.GGGGG.GG.G.GG.G.GGG.G.GGGGGGG.GGGGGGG.WeWWWeW.GGGGGGGGGGGG",
    "GGGGGGGGGGGG.WWW.WWW.GGGGGG....GG.GG....GGGGG.GGG.G.GG.G....G....G....GGGGG....G.GG.G.GGG.G....G....GGGGGGG.WWW.WWW.GGGGGGGGGGGG",
    "GGGGGGGGGGGGG.......GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG.......GGGGGGGGGGGGG",
  }
};

static void board_paint(uint8_t *to, int32_t x, int32_t row, int32_t which, const uint8_t colour[5])
{
    for (int32_t i = 0; i < 16; i++) {
        const char c = kBoard[which][row][x + i];
        to[i] = colour[c == 'G' ? 1 : c == 'g' ? 2 : c == 'W' ? 3 : c == 'e' ? 4 : 0];
    }
}

static uint8_t entry_near(int32_t r, int32_t g, int32_t b, int32_t white)       /* (not one of the grass's: SuperSWOS Pitches paints those) */
{
    extern uint8_t _paletteIndices[];
    int32_t best = 3, least = 1 << 30;
    for (int32_t i = 1; i < 256; i++) {
        uint8_t c[3];
        int32_t grass = i == 8;
        for (int32_t k = 0; k < 9; k++)
            grass |= _paletteIndices[k] == i;
        if (grass)
            continue;
        ModApi_PaletteColour((uint8_t)i, &c[0], &c[1], &c[2]);
        const int32_t dr = c[0] * 255 / white - r, dg = c[1] * 255 / white - g, db = c[2] * 255 / white - b, d = dr * dr * 2 + dg * dg * 3 + db * db;
        if (d < least) {
            least = d;
            best = i;
        }
    }
    return (uint8_t)best;
}

/* The plain fence behind the bottom goal: three of them, which stay still -- SuperSWOS either side, Stu Magoo Games in the
 * middle. The fence's tiles are the same ones over and over, so its 30 cells across, two down, are given tiles of their own. A
 * photographer and two policemen stand where the middle one goes: they are moved into the plain fence beside it. */
enum { LOW_ROW = 49, LOW_ROWS = 2, LOW_COL = 7, LOW_COLS = 30, LOW_Y = LOW_ROW * 16, LOW_X = LOW_COL * 16, LOW_W = LOW_COLS * 16, LOW_H = LOW_ROWS * 16,
       FENCE = 800, FENCE_H = 7 };
static uint8_t s_low[LOW_ROWS * LOW_COLS][256];
static const uint8_t *s_lowOf[LOW_ROWS * LOW_COLS];     /* the game's own there */

static uint8_t *low_at(uint8_t *p, int32_t x, int32_t y) { return p + (y - LOW_Y) * LOW_W + x - LOW_X; }
static int32_t grass(uint8_t v)
{
    extern uint8_t _paletteIndices[];
    return v == _paletteIndices[0] || v == _paletteIndices[1] || v == _paletteIndices[2];
}
static void low_boards(const uint8_t colour[5])
{
    extern uint8_t *_s_pitchFullPtrs[];
    static uint8_t was[LOW_H * LOW_W], now[LOW_H * LOW_W];
    enum { CLEAN = 48, HEADS = FENCE - 4 };     /* (how far along the fence there is nobody; the goal's shadow is above) */
    static const int16_t kMove[2][3] = { { 319, 335, 248 }, { 336, 358, 572 } }, kAt[3] = { 112, 272, 432 };
    uint8_t **cell = &_s_pitchFullPtrs[LOW_ROW * 42 + LOW_COL];
    for (int32_t i = 0; i < LOW_ROWS * LOW_COLS; i++) {
        uint8_t **p = &cell[i / LOW_COLS * 42 + i % LOW_COLS];
        if (!*p)
            return;
        if (*p != s_low[i])
            s_lowOf[i] = *p;                    /* (else ours from the last match, the pitch not read again) */
        for (int32_t y = 0; y < 16; y++)
            memcpy(&was[(i / LOW_COLS * 16 + y) * LOW_W + i % LOW_COLS * 16], s_lowOf[i] + y * 16, 16);
    }
    for (int32_t y = FENCE; y < FENCE + FENCE_H; y++)   /* (the game's fence: the same every four across, and no grass) */
        for (int32_t x = 364; x < 412; x++)
            if (*low_at(was, x, y) != *low_at(was, x - 4, y) || grass(*low_at(was, x, y)))
                return;
    memcpy(now, was, sizeof now);
    for (int32_t k = 0; k < 2; k++)
        for (int32_t y = HEADS; y < LOW_Y + LOW_H; y++)
            for (int32_t x = kMove[k][0]; x < kMove[k][1]; x++)
                *low_at(now, x, y) = *low_at(was, x + CLEAN, y);
    for (int32_t k = 0; k < 3; k++)
        for (int32_t i = 0; i < 128; i++) {
            *low_at(now, kAt[k] + i, FENCE) = colour[3];
            for (int32_t y = 0; y < BOARD_H; y++) {
                const char c = kBoard[k == 1][y][i];
                *low_at(now, kAt[k] + i, FENCE + 1 + y) = colour[c == 'G' ? 1 : c == 'g' ? 2 : c == 'W' ? 3 : c == 'e' ? 4 : 0];
            }
        }
    for (int32_t k = 0; k < 2; k++)
        for (int32_t y = HEADS; y < LOW_Y + LOW_H; y++)
            for (int32_t x = kMove[k][0]; x < kMove[k][1]; x++) {
                const uint8_t v = *low_at(was, x, y);
                if (x - kMove[k][0] + kMove[k][2] >= LOW_X + LOW_W)
                    continue;                   /* (past the last of our cells) */
                if (y < FENCE || y > FENCE + 9 ? !grass(v) : v != *low_at(was, x + CLEAN, y))
                    *low_at(now, x - kMove[k][0] + kMove[k][2], y) = v;
            }
    for (int32_t i = 0; i < LOW_ROWS * LOW_COLS; i++) {
        for (int32_t y = 0; y < 16; y++)
            memcpy(s_low[i] + y * 16, &now[(i / LOW_COLS * 16 + y) * LOW_W + i % LOW_COLS * 16], 16);
        cell[i / LOW_COLS * 42 + i % LOW_COLS] = s_low[i];
    }
    fprintf(stderr, "[superswos] the boards behind the bottom goal\n");
}

static int32_t s_board;                         /* a match's first frames: 1 to do */
static void board_start(void) { s_board = 1; }

static void board_make(void)
{
    extern uint8_t *_advert2Pointers[8], *_s_pitchFullPtrs[];
    static uint8_t old[BOARD_H][BOARD_W];       /* the game's: 1 its letters */
    static int32_t known;
    uint8_t white, g, b, colour[5];
    if (!s_board)
        return;
    Platform_PaletteRgb(2, &white, &g, &b);
    if (white < 60)                             /* (still dark) */
        return;
    s_board = 0;
    for (int32_t t = 0; t < 8; t++)
        if (!_advert2Pointers[t])
            return;
    if (!known) {
        for (int32_t y = 0; y < BOARD_H; y++)
            for (int32_t x = 0; x < BOARD_W; x++)
                known += old[y][x] = _advert2Pointers[x / 16][y * 16 + x % 16] == 3;
        if (known < 60 || known > 400) {        /* (another's boards) */
            known = 0;
            return;
        }
    }
    static const uint8_t kInks[5][3] = { { 26, 27, 32 }, { 255, 240, 0 }, { 196, 128, 0 }, { 244, 244, 244 }, { 0, 170, 0 } };
    for (int32_t i = 0; i < 5; i++)
        colour[i] = entry_near(kInks[i][0], kInks[i][1], kInks[i][2], white);
    int32_t boards = 0;
    for (int32_t row = 0; row < 55; row++)
        for (int32_t col = 0; col + 8 <= 42; col++)
            for (int32_t dy = 0; dy + BOARD_H <= 16; dy++) {
                int32_t same = 1;
                for (int32_t t = 0; t < 8 && same; t++) {
                    const uint8_t *tile = _s_pitchFullPtrs[row * 42 + col + t];
                    for (int32_t k = 0; tile && k < 5 * 16 && same; k++)
                        same = (tile[(dy + k / 16) * 16 + k % 16] == 3) == old[k / 16][t * 16 + k % 16];
                    same = same && tile;
                }
                if (!same)
                    continue;
                boards++;
                for (int32_t t = 0; t < 8; t++)
                    for (int32_t y = 0; y < BOARD_H; y++)
                        board_paint(_s_pitchFullPtrs[row * 42 + col + t] + (dy + y) * 16, t * 16, y, 0, colour);
            }
    if (boards)                                 /* (its moving advert with it: board, the other side, board) */
        for (int32_t t = 0; t < 8; t++)
            for (int32_t y = 0; y < 3 * BOARD_H; y++)
                board_paint(_advert2Pointers[t] + y * 16, t * 16, y % BOARD_H, y / BOARD_H == 1, colour);
    low_boards(colour);                         /* (it knows its fence; a rematch's pitch may have ours already) */
    fprintf(stderr, "[superswos] boards: %d (%d %d %d %d)\n", (int)boards, colour[0], colour[1], colour[2], colour[3]);
}

const ModDef ModDef_superswos = {
    .slug = SLUG,
    .init = UpdateNotice_Start,
    .matchStart = board_start,
    .matchFrame = board_make,
    .menuDrawBegin = draw_begin,
    .frameUnder = gold_rows,
};
#else
const ModDef ModDef_superswos = { .slug = "superswos" };
#endif
