/*
 * player_hair.c -- SuperSWOS's hairstyles and its light brown skin: whose they are, and their colours
 * (include/player_hair.h). The sets themselves are made and drawn with the looks' (player_looks.c).
 *
 * Whose: the mod's looks<world>.txt, a line each: name|nation|skin|hair[|his position] -- skin "brown" or "-"; hair "blond", "shaved",
 * "tail", "long", "blondtail", "blondlong", "white" or "-". What was chosen by hand in the team editor counts over it.
 */
#include "player_hair.h"
#include "game_types.h"

#ifdef SWOS_SDL_BUILD
#include "kit_palette.h"
#include "mod_api.h"
#include "mods.h"
#ifdef SWOS_NETPLAY
#include "netplay_lobby.h"
#else
#define NetplayLobby_IsOpen() 0
#endif
#include "teamdb.h"
#include "world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int32_t PlayerHair_On(void) { return Mods_IsOn("livingcareer") && ModApi_SettingInt("livingcareer", "hair", 1) && !NetplayLobby_IsOpen(); }

int32_t PlayerHair_ListsApply(void)
{
    return PlayerHair_On() && !(World_Current() == WORLD_9697 && TeamDb_SeasonYear());
}

/* ---- the list ---- */

typedef struct {
    uint32_t hash;
    char     name[23];
    uint8_t  nation, brown;
    int8_t   hair, position;             /* (position -1: any) */
} Line;

static Line   *s_line;
static int32_t s_count, s_world = -1;

static uint32_t name_hash(const char *s)
{
    uint32_t h = 2166136261u;
    for (int32_t i = 0; i < 22 && s[i]; i++)
        h = (h ^ (uint8_t)s[i]) * 16777619u;
    return h;
}

static const struct { const char *word; int8_t look; } kWord[] = {
    { "-", LOOK_NONE }, { "blond", LOOK_BLOND }, { "shaved", LOOK_SHAVED }, { "tail", LOOK_TAIL }, { "long", LOOK_LONG },
    { "blondtail", LOOK_BLOND_TAIL }, { "blondlong", LOOK_BLOND_LONG }, { "white", LOOK_WHITE },
};

static void lines_read(int32_t world)
{
    const char *dir = ModApi_ModDir("livingcareer"), *of = world == WORLD_8485 ? "8485" : world == WORLD_9697 ? "9697" : "2627";
    char path[1024];
    uint32_t len = 0;
    int32_t room = 1;
    free(s_line);
    s_line = NULL;
    s_count = 0;
    s_world = world;
    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/looks%s.txt", dir, of);
    char *t = (char *)ModApi_ReadFile(path, &len);
    if (!t)
        return;
    for (uint32_t i = 0; i < len; i++)
        room += t[i] == '\n';
    s_line = (Line *)calloc((size_t)room, sizeof *s_line);
    for (uint32_t at = 0; s_line && at < len; at++) {
        char line[96], skin[12], hair[12];
        uint32_t k = 0;
        int nation, position = -1;
        for (; at < len && t[at] != '\n'; at++)
            if (k + 1 < sizeof line && t[at] != '\r')
                line[k++] = t[at];
        line[k] = 0;
        Line *l = &s_line[s_count];
        if (sscanf(line, "%22[^|]|%d|%11[^|]|%11[^|]|%d", l->name, &nation, skin, hair, &position) < 4)
            continue;
        l->hair = -1;
        for (size_t w = 0; w < sizeof kWord / sizeof kWord[0]; w++)
            if (strcmp(hair, kWord[w].word) == 0)
                l->hair = kWord[w].look;
        if (l->hair < 0)
            continue;
        l->hash = name_hash(l->name);
        l->nation = (uint8_t)nation;
        l->position = (int8_t)position;
        l->brown = strcmp(skin, "brown") == 0;
        s_count++;
    }
    free(t);
    fprintf(stderr, "[looks] %d players with their own hair or skin (%s)\n", (int)s_count, of);
}

int32_t PlayerHair_ByHand(const PlayerFile *pf)
{
    return PlayerHair_On() && PlayerLooks_Room(pf) && ((uint8_t)pf->playerName[22] & HAIR_HAND_BIT);
}

static const Line *listed(const PlayerFile *pf)
{
    if (!pf || !PlayerHair_ListsApply() || PlayerHair_ByHand(pf))
        return NULL;
    if ((int32_t)World_Current() != s_world)
        lines_read((int32_t)World_Current());
    if (!s_count)
        return NULL;
    const uint32_t h = name_hash((const char *)pf->playerName);
    for (int32_t i = 0; i < s_count; i++)
        if (s_line[i].hash == h && s_line[i].nation == (uint8_t)pf->nationality &&
            (s_line[i].position < 0 || s_line[i].position == (pf->positionAndFace & PF_POSITION_MASK) >> 5) &&
            strncmp(s_line[i].name, (const char *)pf->playerName, 22) == 0)
            return &s_line[i];
    return NULL;
}

int32_t PlayerHair_Of(const PlayerFile *pf)
{
    if (!pf || !PlayerHair_On())
        return LOOK_NONE;
    if (PlayerHair_ByHand(pf)) {
        const int32_t h = ((uint8_t)pf->playerName[22] & HAIR_BITS) >> HAIR_SHIFT;
        if (h && LOOK_BLOND - 1 + h < LOOK_ALL)
            return LOOK_BLOND - 1 + h;
    }
    const Line *l = listed(pf);
    return l ? l->hair : LOOK_NONE;
}

int32_t PlayerHair_Brown(const PlayerFile *pf)
{
    if (!pf || !PlayerHair_On())
        return 0;
    if (PlayerHair_ByHand(pf))
        return ((uint8_t)pf->playerName[22] & HAIR_BROWN_BIT) != 0;
    const Line *l = listed(pf);
    return l && l->brown;
}

/* ---- the team editor ---- */

/* What he looks like now, written into his record as chosen by hand (his name has room). */
static void write_down(PlayerFile *pf, int32_t face, int32_t brown, int32_t look)
{
    uint8_t b = HAIR_HAND_BIT;
    if (look >= LOOK_BLOND)
        b |= (uint8_t)((look - LOOK_BLOND + 1) << HAIR_SHIFT);
    else
        b |= PlayerLooks_Bits(look);
    if (brown)
        b |= HAIR_BROWN_BIT;
    pf->playerName[22] = (int8_t)b;
    pf->positionAndFace = (uint8_t)((pf->positionAndFace & (uint8_t)~PF_FACE_MASK) | (uint8_t)(face << PF_FACE_SHIFT));
}

static int32_t face_now(const PlayerFile *pf)
{
    extern uint16_t PlayerSkin_Face(const struct PlayerFile *pf);
    return PlayerSkin_Face(pf);
}

/* Light, light brown, dark; his hair as it was (a fair face's becomes blond, and back). */
void PlayerHair_NextSkin(PlayerFile *pf)
{
    int32_t face = face_now(pf), look = PlayerLooks_Of(pf), brown = PlayerHair_Brown(pf);
    if (face == 3 && look == LOOK_NONE)
        look = LOOK_BLOND;
    if (face < 2) {
        face = 2;
        brown = 1;
    } else if (brown) {
        face = 2;
        brown = 0;
    } else
        face = 0;
    write_down(pf, face, brown, look);
}

/* Dark, fair (a light face's), blond, shaved, a ponytail, long, both blond, white. (Receding stays for who has it.) */
void PlayerHair_NextHair(PlayerFile *pf)
{
    static const int8_t kNext[] = { LOOK_NONE, LOOK_BLOND, LOOK_SHAVED, LOOK_TAIL, LOOK_LONG, LOOK_BLOND_TAIL, LOOK_BLOND_LONG, LOOK_WHITE };
    enum { N = sizeof kNext };
    int32_t face = face_now(pf), look = PlayerLooks_Of(pf), at = 0;
    const int32_t brown = PlayerHair_Brown(pf);
    if (face == 3 && look == LOOK_NONE)
        look = LOOK_BLOND;
    if (face == 3)
        face = 2;
    if (look == LOOK_NONE && face == 0) {
        write_down(pf, 1, brown, LOOK_NONE);
        return;
    }
    for (int32_t i = 0; i < N; i++)
        if (kNext[i] == look)
            at = i;
    at = (at + 1) % N;
    if (face == 1)
        face = 0;
    write_down(pf, face, brown, kNext[at]);
}

/* ---- colours ---- */

static const int16_t kBrownTable[] = { 6, 5, 5, 4, 4, 4, 13, 3, 9, 3, 12, 3, -1 };

void PlayerHair_SkinTable(int32_t skin, uint16_t *table)
{
    extern void ConvertColorTableToSkinColor(uint16_t color, uint16_t *destTable);
    if (skin != HAIR_BROWN) {
        ConvertColorTableToSkinColor((uint16_t)skin, table);
        return;
    }
    for (const int16_t *t = kBrownTable; *t >= 0; t += 2)
        table[t[0]] = (uint16_t)t[1];
}

/* The match palette's own entries for them (kit_palette.c: entries the pitch does without). */
enum { GLINT, BLOND_HIGH, BLOND, BLOND_LOW, STUBBLE, STUBBLE_LOW, STUBBLE_BROWN, STUBBLE_BROWN_LOW, STUBBLE_DARK, STUBBLE_DARK_LOW, COLOURS };
static const uint8_t kRgb[COLOURS][3] = {
    { 56, 44, 40 }, { 240, 206, 118 }, { 224, 180, 84 }, { 176, 126, 50 }, { 190, 92, 36 }, { 146, 66, 24 },
    { 128, 52, 14 }, { 92, 36, 10 }, { 66, 26, 8 }, { 42, 16, 4 },
};

static uint16_t colour(int32_t k, uint16_t instead)
{
    const uint16_t e = KitPalette_Own((uint8_t)k, kRgb[k][0], kRgb[k][1], kRgb[k][2]);
    return e ? e : instead;
}

void PlayerHair_Colours(int32_t style, int32_t skin, uint16_t *table)
{
    if (style == LOOK_BLOND || style == LOOK_BLOND_TAIL || style == LOOK_BLOND_LONG) {
        table[13] = colour(BLOND_HIGH, 15);
        table[9] = colour(BLOND, 15);
        table[12] = colour(BLOND_LOW, 6);
        table[HAIR_RAW_SHINE] = table[13];
    } else if (style == LOOK_SHAVED) {
        const int32_t k = skin < 2 ? STUBBLE : skin == HAIR_BROWN ? STUBBLE_BROWN : STUBBLE_DARK;
        table[13] = table[9] = colour(k, table[5]);
        table[12] = colour(k + 1, table[4]);
        table[HAIR_RAW_SHINE] = table[13];
    } else if (style == LOOK_TAIL || style == LOOK_LONG)
        table[HAIR_RAW_SHINE] = skin == 1 ? table[13] : colour(GLINT, 3);
    else
        table[HAIR_RAW_SHINE] = table[13];
}

void PlayerHair_KeeperTable(const TeamGame *team, uint16_t *table)
{
    if (team && team->players[0].face == 2 && PlayerHair_InMatchBrown(team, &team->players[0]))
        PlayerHair_SkinTable(HAIR_BROWN, table);
}

/* ---- the menus ---- */

static uint8_t menu_colour(int32_t r, int32_t g, int32_t b)
{
    extern uint16_t _menuPalette[];
    int32_t best = 0, least = 1 << 30;
    for (int32_t i = 1; i < 256; i++) {
        const int32_t dr = ((_menuPalette[i] >> 8) & 15) * 17 - r, dg = ((_menuPalette[i] >> 4) & 15) * 17 - g, db = (_menuPalette[i] & 15) * 17 - b;
        const int32_t d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
        if (d < least) {
            least = d;
            best = i;
        }
    }
    if (getenv("SWOS_KIT_PALETTE_DUMP")) fprintf(stderr, "[looks] menu %d,%d,%d -> %d %03X\n", (int)r, (int)g, (int)b, (int)best, _menuPalette[best]);
    return (uint8_t)best;
}

static const uint8_t kMenuSkin[HAIR_SKINS][3][3] = {     /* (as the icons have them; the brown between) */
    { { 255, 119, 17 }, { 170, 68, 0 }, { 102, 34, 17 } }, { { 255, 119, 17 }, { 170, 68, 0 }, { 102, 34, 17 } },
    { { 170, 68, 0 }, { 102, 34, 17 }, { 0, 0, 17 } }, { { 208, 96, 8 }, { 136, 51, 0 }, { 102, 34, 17 } },
};

void PlayerHair_Icon(uint8_t *px, int32_t nl, int32_t style, int32_t skin)
{
    enum { W = 16 };
    uint8_t was[16 * W], hair[16 * W];
    if (nl > 16)
        return;
    memcpy(was, px, (size_t)nl * W);
    /* the face's hair: its top two rows, and the ends of the next two */
    for (int32_t y = 0; y < nl; y++) {
        int32_t lo = W, hi = -1;
        for (int32_t x = 0; x < W; x++)
            if (was[y * W + x] && was[y * W + x] != 8) { if (x < lo) lo = x; if (x > hi) hi = x; }
        for (int32_t x = 0; x < W; x++) {
            const int32_t in = x >= lo && x <= hi;
            hair[y * W + x] = (uint8_t)(in && (y < 2 || (y == 2 && (x < lo + 2 || x > hi - 2)) || (y == 3 && (x == lo || x == hi))));
        }
    }
    const int32_t blond = style == LOOK_BLOND || style == LOOK_BLOND_TAIL || style == LOOK_BLOND_LONG;
    const uint8_t b0 = blond ? menu_colour(234, 190, 50) : 0, b1 = blond ? menu_colour(180, 130, 50) : 0;
    const uint8_t s0 = style == LOOK_SHAVED ? menu_colour(kMenuSkin[skin][1][0] + (kMenuSkin[skin][0][0] - kMenuSkin[skin][1][0]) / 3,
                                                          kMenuSkin[skin][1][1] + (kMenuSkin[skin][0][1] - kMenuSkin[skin][1][1]) / 3, 20) : 0;
    const uint8_t t0 = menu_colour(kMenuSkin[HAIR_BROWN][0][0], kMenuSkin[HAIR_BROWN][0][1], kMenuSkin[HAIR_BROWN][0][2]);
    const uint8_t t1 = menu_colour(kMenuSkin[HAIR_BROWN][1][0], kMenuSkin[HAIR_BROWN][1][1], kMenuSkin[HAIR_BROWN][1][2]);
    for (int32_t i = 0; i < nl * W; i++) {
        if (hair[i]) {
            if (blond)
                px[i] = i / W < 2 && (i % W) < 5 ? b0 : b1;
            else if (s0)
                px[i] = s0;
        } else if (skin == HAIR_BROWN)              /* (from the dark face: 5 its skin, 4 the shade) */
            px[i] = was[i] == 5 ? t0 : was[i] == 4 ? t1 : was[i] == 3 && i / W > 4 ? 4 : was[i];
    }
    const int32_t tail = style == LOOK_TAIL || style == LOOK_BLOND_TAIL, lng = style == LOOK_LONG || style == LOOK_BLOND_LONG;
    if (tail || lng) {
        const uint8_t h = blond ? b1 : was[1 * W + 4];
        for (int32_t y = 2; y < nl; y++) {
            if (lng && y >= 3 && y <= 6)
                px[y * W] = px[y * W + 6] = h;
            if (lng && y >= 4 && y <= 5)
                px[y * W + 1] = y == 5 ? h : px[y * W + 1];
            if (tail && y >= 1 && y <= 5)
                px[y * W + 7] = y == 5 || y >= 2 ? h : px[y * W + 7];
        }
    }
}

void PlayerHair_LittleTable(int32_t style, int32_t brown, uint16_t *table)
{
    if (brown) {
        table[6] = menu_colour(kMenuSkin[HAIR_BROWN][0][0], kMenuSkin[HAIR_BROWN][0][1], kMenuSkin[HAIR_BROWN][0][2]);
        table[5] = menu_colour(kMenuSkin[HAIR_BROWN][1][0], kMenuSkin[HAIR_BROWN][1][1], kMenuSkin[HAIR_BROWN][1][2]);
        table[4] = 4;
    }
    if (style == LOOK_BLOND || style == LOOK_BLOND_TAIL || style == LOOK_BLOND_LONG) {
        table[13] = table[9] = menu_colour(234, 190, 50);
        table[12] = menu_colour(180, 130, 50);
    }
}

uint8_t PlayerHair_MenuSkin(const PlayerFile *pf)
{
    const uint8_t *c = kMenuSkin[PlayerHair_Brown(pf) ? HAIR_BROWN : face_now(pf) >= 2 ? 2 : 0][0];
    /* (the dark face's own icon is lighter than his skin in a match: the swatch as in the match) */
    return face_now(pf) >= 2 && !PlayerHair_Brown(pf) ? menu_colour(102, 34, 17) : menu_colour(c[0], c[1], c[2]);
}
#else
int32_t PlayerHair_On(void) { return 0; }
int32_t PlayerHair_Of(const struct PlayerFile *pf) { (void)pf; return LOOK_NONE; }
int32_t PlayerHair_Brown(const struct PlayerFile *pf) { (void)pf; return 0; }
int32_t PlayerHair_ByHand(const struct PlayerFile *pf) { (void)pf; return 0; }
#endif
