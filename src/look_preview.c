/*
 * look_preview.c -- the team editor's big player (EDIT WORLD, EDIT CUSTOM TEAMS): with the cursor on a player's hair or
 * skin, he stands over the kits as a match shows him, from the front, behind and the side, in his team's first kit.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The pictures are the match's own (grafs/cjcteam1..3.raw: a sheet of 320 x 256 in planes, its first row of players), read
 * when first asked for, with the hair and the shirt put on them as for a match (player_looks.c, player_hair_shapes.c,
 * kit_patterns.c). Display only.
 */
#include "look_preview.h"

#ifdef SWOS_SDL_BUILD
#include "display.h"
#include "hd_art.h"
#include "hd_sprites.h"
#include "kit_art.h"
#include "kit_patterns.h"
#include "kit_variants.h"
#include "menu_system.h"
#include "mod_api.h"
#include "player_hair.h"
#include "player_looks.h"
#include "team_colors.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(LOOK_PICTURE_W == HAIR_FRAME_W && LOOK_PICTURE_H == 15, "look_preview.h");
enum { VIEWS = 3, ROWS = 15, WIDE = HAIR_FRAME_W, FIRST_ENTRY = HAIR_MENU_FIRST + 6, SCALE = 5 };      /* (a menu's free colours: 232..248) */
static const int32_t kFrame[VIEWS] = { 3, 0, 6 };       /* facing us, his back, facing right: 48 columns a set of three */

extern uint16_t _menuPalette[256];
extern int16_t  LoadFileEx(uint8_t *filename, uint8_t *dest, uint32_t *outFileSize);

static uint8_t s_sheet[3][VIEWS][ROWS * WIDE];
static int8_t  s_have[3];

static int32_t sheet_read(int32_t k)
{
    static const char *const kFile[3] = { "grafs/cjcteam1.raw", "grafs/cjcteam2.raw", "grafs/cjcteam3.raw" };
    if (s_have[k])
        return s_have[k] > 0;
    s_have[k] = -1;
    uint8_t *buf = (uint8_t *)calloc(1, 256 * 1024);
    uint32_t size = 0;
    char name[32];
    snprintf(name, sizeof name, "%s", kFile[k]);
    if (buf && LoadFileEx((uint8_t *)name, buf, &size) == 0 && size >= 40 * 4 * 256 && size < 40 * 5 * 256) {
        for (int32_t v = 0; v < VIEWS; v++)
            for (int32_t y = 0; y < ROWS; y++)
                for (int32_t x = 0; x < WIDE; x++) {
                    const int32_t c = kFrame[v] * WIDE + x;
                    uint8_t p = 0;
                    for (int32_t b = 0; b < 4; b++)
                        p |= (uint8_t)((buf[(y * 4 + b) * 40 + c / 8] >> (7 - c % 8) & 1) << b);
                    s_sheet[k][v][y * WIDE + x] = p;
                }
        s_have[k] = 1;
    }
    free(buf);
    return s_have[k] > 0;
}

static int32_t sheet_of(uint8_t type) { return KitPattern_Base(type) == 1 ? 1 : KitPattern_Base(type) == 3 ? 2 : 0; }

static int32_t skin_of(const PlayerFile *pf)
{
    extern uint16_t PlayerSkin_Face(const struct PlayerFile *pf);
    const int32_t face = PlayerSkin_Face(pf);
    return PlayerHair_Brown(pf) ? HAIR_BROWN : face >= 2 ? 2 : face & 1;
}

static int32_t look_of(const PlayerFile *pf)
{
    extern uint16_t PlayerSkin_Face(const struct PlayerFile *pf);
    const int32_t look = PlayerLooks_Of(pf);
    return look == LOOK_NONE && PlayerSkin_Face(pf) == 3 ? LOOK_BLOND : look;
}

/* What the panel is drawn from, as one number. (The sheet is read here, before the menu is drawn: a file's reading goes
 * over the screen.) */
uint32_t LookPreview_Key(const TeamFileEx *team, int32_t player)
{
    const PlayerFile *pf = &team->players[player];
    uint32_t h = 2166136261u;
    const uint8_t *kit = &team->team.prShirtType;
    sheet_read(sheet_of(kit[0]));
    for (int32_t i = 0; i < 5; i++)
        h = (h ^ kit[i]) * 16777619u;
    h = (h ^ (uint32_t)skin_of(pf)) * 16777619u;
    h = (h ^ (uint32_t)look_of(pf)) * 16777619u;
    return (h ^ (uint32_t)player) * 16777619u;
}

static void middle(int32_t x, int32_t w, int32_t y, int32_t colour, const char *t)
{
    ModApi_DrawText(x + (w - ModApi_TextWidth(t, 1)) / 2, y, colour, t, 1);
}

static uint8_t *s_to, s_rgb[HAIR_RAW_SHINE + 1][3];
static void figure(int32_t view, const KitLook *kit, int32_t look, int32_t skin, int32_t x, int32_t y)
{
    const int32_t base = KitPattern_Base(kit->type), file = sheet_of(kit->type);
    uint8_t px[HAIR_FRAME_H * WIDE];
    int32_t shift = 0;
    enum { ROOM = 15 };                                     /* (his hair may be out of the frame) */
    if (!sheet_read(file))
        return;
    if (!s_to)
        HdArt_Before(x - ROOM, y, WIDE * SCALE + 2 * ROOM, ROWS * SCALE);
    memset(px, 0, sizeof px);
    memcpy(px, s_sheet[file][view], sizeof s_sheet[file][view]);
    SpriteGraphics g;
    memset(&g, 0, sizeof g);
    g.sprData = px;
    g.pixWidth = WIDE;
    g.nlines = ROWS;
    g.wquads = 1;
    KitPattern_PaintFrame(&g, kit->type, kFrame[view]);
    PlayerLooks_OnFrame(px, ROWS, kFrame[view], look, skin, &shift);
    uint16_t stripes = TeamColors_MenuEntry(kit->stripes), basic = TeamColors_MenuEntry(kit->basic);
    if (base == 0 && !KitPattern_Ext(kit->type))
        basic = stripes;
    else if (base == 2) {                                   /* (the stripes' sheet has the two the other way round) */
        const uint16_t t = stripes;
        stripes = basic;
        basic = t;
    }
    for (int32_t r = 0; r < ROWS; r++)
        for (int32_t c = 0; c < WIDE; c++) {
            const uint8_t p = px[r * WIDE + c];
            if (!p || p == 8 || p > HAIR_RAW_SHINE)         /* (8: his shadow) */
                continue;
            const uint16_t e = p == 11 ? stripes : p == 10 ? basic : p == 14 ? TeamColors_MenuEntry(kit->shorts)
                             : p == 15 ? TeamColors_MenuEntry(kit->socks) : (uint16_t)(FIRST_ENTRY + p);
            if (r >= 11 && c > 8 && p == 3)                 /* (nor the ball's edge of it) */
                continue;
            if (s_to) {                                     /* (a picture's: LookPreview_Picture) */
                const int32_t at = c - shift;
                if (at < 0 || at >= WIDE)
                    continue;
                uint8_t *q = s_to + (r * WIDE + at) * 4;
                if (e > FIRST_ENTRY && e <= FIRST_ENTRY + HAIR_RAW_SHINE)
                    memcpy(q, s_rgb[p], 3);
                else
                    for (int32_t k = 0; k < 3; k++)
                        q[k] = (uint8_t)((_menuPalette[e] >> (8 - 4 * k) & 15) * 17);
                q[3] = 255;
                continue;
            }
            KitArt_Box((uint8_t)e, x + (c - shift) * SCALE, y + r * SCALE, SCALE, SCALE);
        }
    if (!s_to)
        HdArt_Drawn(&(HdArt){ .what = HDART_FIGURE, .x = x - ROOM, .y = y, .w = WIDE * SCALE + 2 * ROOM, .h = ROWS * SCALE, .kit = *kit, .look = look, .skin = skin, .view = view });
}

/* He faces us, LOOK_PICTURE_W x LOOK_PICTURE_H with alpha: for a picture behind the menus (mod_superswos.c). */
int32_t LookPreview_Picture(const TeamFileEx *team, int32_t player, uint8_t *rgba)
{
    KitLook kit;
    const int32_t look = look_of(&team->players[player]), skin = skin_of(&team->players[player]);
    memset(rgba, 0, ROWS * WIDE * 4);
    if (!sheet_read(sheet_of(team->team.prShirtType)))
        return 0;
    PlayerHair_Rgb(look, skin, s_rgb);
    KitArt_FromTeam(&team->team, 0, &kit);
    s_to = rgba;
    figure(0, &kit, look, skin, 0, 0);
    s_to = NULL;
    return 1;
}

void LookPreview_Files(void)
{
    for (int32_t k = 0; k < 3; k++)
        sheet_read(k);
}

/* The same as it is before its colours, for HD Sprites, which does its own hair: LOOK_PICTURE_W x LOOK_PICTURE_H, and what each
 * raw colour is. */
static int32_t raw_view(const KitLook *kit, int32_t look, int32_t skin, int32_t view, uint8_t *raw, uint8_t rgb[HAIR_RAW_SHINE + 1][3])
{
    const int32_t base = KitPattern_Base(kit->type), file = sheet_of(kit->type);
    SpriteGraphics g;
    int32_t shift = 0;
    uint8_t px[HAIR_FRAME_H * WIDE] = { 0 };
    if (!sheet_read(file))
        return 0;
    memcpy(px, s_sheet[file][view], ROWS * WIDE);
    memset(&g, 0, sizeof g);
    g.sprData = px;
    g.pixWidth = WIDE;
    g.nlines = ROWS;
    g.wquads = 1;
    KitPattern_PaintFrame(&g, kit->type, kFrame[view]);
    if (PlayerHair_Style(look) == HAIR_RECEDING)
        PlayerLooks_OnFrame(px, ROWS, kFrame[view], look, skin, &shift);
    for (int32_t r = 11; r < ROWS; r++)                     /* (nor the ball's edge) */
        for (int32_t c = 9; c < WIDE; c++)
            if (px[r * WIDE + c] == 3)
                px[r * WIDE + c] = 0;
    memcpy(raw, px, ROWS * WIDE);
    PlayerHair_Rgb(look, skin, rgb);
    uint16_t part[4] = { TeamColors_MenuEntry(kit->basic), TeamColors_MenuEntry(kit->stripes), TeamColors_MenuEntry(kit->shorts), TeamColors_MenuEntry(kit->socks) };
    static const uint8_t kRaw[4] = { 10, 11, 14, 15 };
    if (base == 0 && !KitPattern_Ext(kit->type))
        part[0] = part[1];
    else if (base == 2) {                                   /* (the stripes' sheet has the two the other way round) */
        const uint16_t t = part[1];
        part[1] = part[0];
        part[0] = t;
    }
    for (int32_t i = 0; i < 4; i++)
        for (int32_t k = 0; k < 3; k++)
            rgb[kRaw[i]][k] = (uint8_t)((_menuPalette[part[i]] >> (8 - 4 * k) & 15) * 17);
    return 1;
}

int32_t LookPreview_Raw(const KitLook *kit, int32_t look, int32_t skin, uint8_t *raw, uint8_t rgb[HAIR_RAW_SHINE + 1][3]) { return raw_view(kit, look, skin, 0, raw, rgb); }

/* In HD: 0 he faces us, 1 his back, 2 to the right. */
int32_t LookPreview_HdView(const KitLook *kit, int32_t look, int32_t skin, int32_t view, HdPicture *out)
{
    uint8_t raw[ROWS * WIDE], rgb[HAIR_RAW_SHINE + 1][3];
    if (!raw_view(kit, look, skin, view, raw, rgb))
        return 0;
    HdSprites_NextParts(&kit->parts);
    return HdSprites_MakeRaw(out, raw, WIDE, ROWS, kFrame[view], look, kit->type, rgb);
}
int32_t LookPreview_LookOf(const PlayerFile *pf) { return look_of(pf); }
int32_t LookPreview_SkinOf(const PlayerFile *pf) { return skin_of(pf); }

/* A team's player so, in its first kit, in HD (hd_sprites.h). */
int32_t LookPreview_Hd(const TeamFileEx *team, int32_t player, HdPicture *out)
{
    KitLook kit;
    KitArt_FromTeam(&team->team, 0, &kit);
    return LookPreview_HdView(&kit, look_of(&team->players[player]), skin_of(&team->players[player]), 0, out);
}

void LookPreview_Draw(const TeamFileEx *team, int32_t player, int32_t x, int32_t y, int32_t w, int32_t h)
{
    static const char *const kColour[HAIR_COLOURS] = { "BLACK", "BROWN", "FAIR", "BLOND", "WHITE" };
    static const char *const kSkin[HAIR_SKINS] = { "LIGHT", "LIGHT", "DARK", "LIGHT BROWN" };
    const PlayerFile *pf = &team->players[player];
    const int32_t look = look_of(pf), skin = skin_of(pf);
    uint8_t rgb[HAIR_RAW_SHINE + 1][3];
    char t[40];
    const char *name = t;
    KitLook kit;

    PlayerHair_Rgb(look, skin, rgb);
    for (int32_t i = 1; i <= HAIR_RAW_SHINE; i++)
        _menuPalette[FIRST_ENTRY + i] = (uint16_t)(((rgb[i][0] + 8) / 17) << 8 | ((rgb[i][1] + 8) / 17) << 4 | (rgb[i][2] + 8) / 17);
    _menuPalette[FIRST_ENTRY] = 0x223;
    WriteCopperPalette(_menuPalette);

    KitArt_Box(FIRST_ENTRY, x, y, w, h);
    HdArt_Drawn(&(HdArt){ .what = HDART_PANEL, .x = x, .y = y, .w = w, .h = h, .value = FIRST_ENTRY });
    for (int32_t i = 0; i < w; i++) {                       /* (a pale line round it) */
        KitArt_Box(1, x + i, y, 1, 1);
        KitArt_Box(1, x + i, y + h - 1, 1, 1);
    }
    for (int32_t i = 0; i < h; i++) {
        KitArt_Box(1, x, y + i, 1, 1);
        KitArt_Box(1, x + w - 1, y + i, 1, 1);
    }
    snprintf(t, sizeof t, "%.22s", (const char *)pf->playerName);
    for (const char *s; ModApi_TextWidth(name, 1) > w - 6 && (s = strchr(name, ' ')) != NULL; )
        name = s + 1;                                       /* (a long name: its last part) */
    middle(x, w, y + 5, 2, name);
    KitArt_FromTeam(&team->team, 0, &kit);
    const int32_t top = y + 14, half = w / 2;
    figure(0, &kit, look, skin, x + half / 2 - 22, top);
    figure(1, &kit, look, skin, x + half + half / 2 - 22, top);
    figure(2, &kit, look, skin, x + half - 14, top + 55);
    if ((pf->positionAndFace & PF_POSITION_MASK) == 0)                  /* (a goalkeeper's sprites have hair of their own: player_hair.c) */
        middle(x, w, y + h - 27, 1, "KEEPERS: SKIN ONLY");
    const int32_t style = PlayerHair_Style(look), coloured = HAIR_COLOURED(style), keeper = (pf->positionAndFace & PF_POSITION_MASK) == 0;
    const char *colour = kColour[PlayerHair_Colour(look, skin)];
    if (keeper && coloured)
        snprintf(t, sizeof t, "%s, %s", PlayerHair_StyleName(style), colour);
    else
        snprintf(t, sizeof t, look >= LOOK_FAMOUS && !HdSprites_On() ? "%s (HD)" : "HAIR: %s", PlayerHair_StyleName(style));       /* (seen in HD alone) */
    middle(x, w, y + h - (keeper || !coloured ? 18 : 26), 15, t);
    if (!keeper && coloured) {
        snprintf(t, sizeof t, "COLOUR: %s", colour);
        middle(x, w, y + h - 18, 15, t);
    }
    snprintf(t, sizeof t, "SKIN: %s", kSkin[skin]);
    middle(x, w, y + h - 10, 15, t);
}
#endif
