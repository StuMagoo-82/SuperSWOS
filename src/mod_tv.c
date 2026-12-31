/*
 * mod_tv.c -- TV Graphics (SuperSWOS, bin/mods/tvgraphics): the match's score, result bar and statistics as a modern
 * broadcast has them: slanted blocks in the two clubs' colours, charcoal round the score, gold trim. Style C of the three
 * Stuart was shown (22 Dec 2026). Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The game goes on deciding what is up and when: the bar is there while its own result sprites are (they are not drawn,
 * spriteDraw), with their scorers; the statistics while the game draws its board (statistics.c DrawStatistics asks
 * TvGraphics_Stats first). The small score is always up, in place of the game's clock and the New scoreboard mod's box.
 * Drawn at the present over the finished picture (gfx.h), in true colours: the frame has only the match's palette.
 *
 * Drawing only: nothing here is seen by the match, and it draws no random numbers.
 */
#include "stoppage.h"
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "mods.h"
#include "game_types.h"
#include "sprite_data.h"
#include "display.h"
#include "gfx.h"
#include "hd_sprites.h"
#include "hd_tv.h"
#include "team_colors.h"
#include "platform_sdl.h"
#include "long_bench.h"
#include "match_step.h"
#include "tv_graphics.h"
#include "swos_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "tvgraphics"

extern FixedPoint _cameraY;
extern Sprite _gridUpperRowExtraSprite, _gridMiddleRowExtraSprite, _gridBottomRowExtraSprite;
extern TeamGame _topTeamInGame, _bottomTeamInGame;
extern TeamGeneralInfo _topTeamData, _bottomTeamData;
extern uint16_t _statsTeam1Goals, _statsTeam2Goals, _team1PenaltyGoals, _team2PenaltyGoals;
extern uint16_t _smallCharsTable[], _bigCharsTable[];
extern uint8_t  _aMATCHSTATS[], _aPossession[], _aGoalAttempts[], _aOnTarget[], _aCornersWon[], _aFoulsConceded[], _aBookings[], _aSendingsOff[];
extern int32_t  ModMatch_SpriteHidden(const Sprite *spr);
extern int32_t  ModMatch_ShootoutStats(void);

typedef struct { uint8_t r, g, b; } Rgb;
static const Rgb kCharcoal = { 36, 37, 42 }, kDark = { 24, 25, 29 }, kGold = { 226, 178, 62 }, kWhite = { 250, 250, 250 }, kInk = { 20, 20, 24 };

typedef struct {
    uint8_t    *px;                     /* the screen's size, RGBA */
    int32_t     w, h, pw, ph;           /* (pw, ph: px's) */
    uint64_t    ms;                     /* drawn last; 0 off */
    GfxTexture *tex;
    int32_t     tw, th, fresh;
    int32_t     hd;                     /* (HD Sprites is on: a list for hd_tv.c, and no pixels) */
    HdTvList    list;
} Layer;
static Layer s_pause;                   /* the pause menu */
static Layer s_hud, s_stats, s_bench;   /* the score and the bar; the statistics; the bench's lists */
static Layer *s_l;                      /* the one being drawn */

int32_t TvGraphics_On(void) { return Mods_IsOn(SLUG); }

/* ---- drawing ---- */

static int32_t layer_begin(Layer *l)
{
    int32_t w, h;
    ModApi_ScreenSize(&w, &h);
    l->hd = HdSprites_On();
    if (l->hd) {
        l->w = w;
        l->h = h;
        l->list.n = 0;
        l->ms = Platform_NowMs();
        s_l = l;
        return 1;
    }
    if (!l->px || l->pw != w || l->ph != h) {
        free(l->px);
        l->px = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
        l->pw = w;
        l->ph = h;
        if (!l->px)
            return 0;
    }
    l->w = w;
    l->h = h;
    memset(l->px, 0, (size_t)w * (size_t)h * 4);
    l->ms = Platform_NowMs();
    l->fresh = 1;
    s_l = l;
    return 1;
}

static void put(int32_t x, int32_t y, Rgb c, uint8_t a)
{
    if (x < 0 || y < 0 || x >= s_l->w || y >= s_l->h)
        return;
    uint8_t *p = s_l->px + ((size_t)y * (size_t)s_l->w + (size_t)x) * 4;
    p[0] = c.r;
    p[1] = c.g;
    p[2] = c.b;
    p[3] = a;
}

/* ---- in HD ---- */

static HdTvRgb fine(Rgb c) { return (HdTvRgb){ c.r, c.g, c.b }; }
static int32_t hd(void) { return s_l->hd; }
static void hd_block(float x0, float y0, float x1, float y1, float lean, Rgb c, uint8_t a, int32_t how) { HdTv_Block(&s_l->list, x0, y0, x1, y1, lean, fine(c), fine(c), a, how); }
/* What is tall enough to be a block has the light on it; lines, marks and the panel behind a menu are one colour. */
static int32_t hd_how(int32_t h) { return h >= 9 && h <= 40 ? HDTV_GLOSS : HDTV_FLAT; }
static float hd_size(int32_t big) { return big ? 11.2f : 9.2f; }
/* A word in the room it has: as large as `size`, or as fits. */
static void hd_fit(float x, float y, float size, const char *s, Rgb c, int32_t align, float room)
{
    const float w = HdTv_TextWidth(size, s);
    HdTv_Text(&s_l->list, x, y, w > room ? size * room / w : size, s, fine(c), align);
}

static void box(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Rgb c, uint8_t a)
{
    if (hd()) {
        hd_block((float)x0, (float)y0, (float)x1, (float)y1, 0, c, a, x1 - x0 < 9 ? HDTV_FLAT : hd_how(y1 - y0));
        return;
    }
    for (int32_t y = y0; y < y1; y++)
        for (int32_t x = x0; x < x1; x++)
            put(x, y, c, a);
}

/* Leaning to the right: its foot from x0 to x1, a pixel over every two lines up. */
static void slant(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Rgb c, uint8_t a)
{
    if (hd()) {
        hd_block((float)x0, (float)y0, (float)x1, (float)y1, (float)(y1 - y0) / 2, c, a, hd_how(y1 - y0));
        return;
    }
    for (int32_t y = y0; y < y1; y++)
        box(x0 + (y1 - y) / 2, y, x1 + (y1 - y) / 2, y + 1, c, a);
}

/* One of the game's sprites, its shadow and one ink. Its width. */
static int32_t sprite_put(int32_t index, int32_t x, int32_t y, Rgb ink, int32_t shadow)
{
    extern int32_t ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);
    const uint8_t *pix;
    int32_t stride, w, h;
    if (!ModApi_SpritePixels(index, &pix, &stride, &w, &h))
        return 0;
    for (int32_t j = 0; j < h; j++)
        for (int32_t i = 0; i < w; i++) {
            const uint8_t v = pix[j * stride + i];
            if (v == 8) {
                if (shadow)
                    put(x + i, y + j, kInk, 255);
            } else if (v)
                put(x + i, y + j, ink, 255);
        }
    return w;
}

static int32_t glyph(uint8_t ch, int32_t big)
{
    const CharsTableHeader *t = (const CharsTableHeader *)(big ? _bigCharsTable : _smallCharsTable);
    return ch > ' ' ? ((const uint16_t *)(t + 1))[ch - ' '] + (uint16_t)t->spriteIndexOffset : -1;
}

static int32_t text(int32_t x, int32_t y, const char *s, Rgb ink, int32_t big, int32_t align, int32_t draw)
{
    extern int32_t ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);
    if (hd()) {
        if (draw)
            HdTv_Text(&s_l->list, (float)x, (float)y + (big ? 3.5f : 2.5f), hd_size(big), s, fine(ink), align);
        return (int32_t)(HdTv_TextWidth(hd_size(big), s) + 0.99f);
    }
    const CharsTableHeader *t = (const CharsTableHeader *)(big ? _bigCharsTable : _smallCharsTable);
    const int32_t shadow = ink.r + ink.g + ink.b > 300;
    int32_t w = 0;
    for (const char *p = s; *p; p++) {
        const uint8_t *pix;
        int32_t stride, gw = 0, gh;
        if (*p == ' ')
            w += t->spaceWidth;
        else if (ModApi_SpritePixels(glyph((uint8_t)*p, big), &pix, &stride, &gw, &gh))
            w += gw + t->charSpacing;
    }
    if (!draw)
        return w;
    x -= align == 0 ? w / 2 : align > 0 ? w : 0;
    for (; *s; s++)
        x += *s == ' ' ? t->spaceWidth : sprite_put(glyph((uint8_t)*s, big), x, y, ink, shadow) + t->charSpacing;
    return w;
}
static int32_t text_w(const char *s, int32_t big) { return text(0, 0, s, kWhite, big, -1, 0); }

/* ---- the two sides ---- */

static Rgb pal(int32_t i)
{
    Rgb c;
    Platform_PaletteRgb(i, &c.r, &c.g, &c.b);
    return c;
}
static int32_t light(Rgb c) { return (c.r * 30 + c.g * 59 + c.b * 11) / 100; }
static int32_t apart(Rgb a, Rgb b) { return abs(a.r - b.r) + abs(a.g - b.g) + abs(a.b - b.b); }
static Rgb ink_on(Rgb c) { return light(c) > 140 ? kDark : kWhite; }

/* A kit's colour as its players in HD wear it. */
static Rgb worn(Rgb c)
{
    uint8_t v[3] = { c.r, c.g, c.b };
    HdSprites_Cloth(v);
    return (Rgb){ v[0], v[1], v[2] };
}

/* The colour a club is known by in this kit: the shirt's, or a white shirt's other one; the second side's another of its
 * own if the two would look alike. */
static void side_picked(Rgb out[2])
{
    for (int32_t s = 0; s < 2; s++) {
        int32_t type = 0, k[3] = { 2, 2, 2 };
        ModApi_MatchKit(s, &type, &k[0], &k[1], &k[2]);
        const Rgb c[3] = { pal(k[0]), pal(k[1]), pal(k[2]) };
        int32_t best = light(c[0]) > 200 && type && light(c[1]) <= 200 ? 1 : 0;
        if (s && apart(out[0], c[best]) < 120) {
            for (int32_t i = 0; i < 3; i++)
                if (apart(out[0], c[i]) > apart(out[0], c[best]))
                    best = i;
            if (apart(out[0], c[best]) < 120) {     /* (all alike: grey, or charcoal beside a light one) */
                const Rgb grey = light(out[0]) > 110 ? (Rgb){ 70, 74, 86 } : (Rgb){ 190, 194, 204 };
                out[s] = grey;
                continue;
            }
        }
        out[s] = c[best];
        if (light(out[s]) < 14)                      /* (black: told apart from the score's block) */
            out[s] = (Rgb){ 8, 8, 10 };
    }
}

static void side_colours(Rgb out[2])
{
    side_picked(out);
    for (int32_t s = 0; s < 2 && hd(); s++)
        out[s] = light(out[s]) < 14 ? (Rgb){ 16, 16, 19 } : worn(out[s]);
}

/* The three letters a scoreboard has. */
static const char *const kCode[][2] = {
    { "MANCHESTER UTD", "MUN" }, { "MANCHESTER UNITED", "MUN" }, { "MANCHESTER CITY", "MCI" }, { "MAN UTD", "MUN" }, { "MAN CITY", "MCI" },
    { "NOTT'M FOREST", "NFO" }, { "NOTTINGHAM F", "NFO" }, { "NOTTS COUNTY", "NCO" }, { "WEST HAM", "WHU" }, { "WEST BROM", "WBA" },
    { "WOLV", "WOL" }, { "SHEFFIELD UNITED", "SHU" }, { "SHEFFIELD UTD", "SHU" }, { "SHEFFIELD WED", "SHW" }, { "ASTON VILLA", "AVL" },
    { "CRYSTAL PALACE", "CRY" }, { "BRIGHTON", "BHA" }, { "BRISTOL CITY", "BRC" }, { "BRISTOL ROVERS", "BRR" }, { "SOUTHAMPTON", "SOU" },
    { "SOUTHEND", "STH" }, { "NORTHAMPTON", "NOR" }, { "NORWICH", "NOR" }, { "NEWCASTLE", "NEW" }, { "QPR", "QPR" }, { "QUEENS PARK", "QPR" },
    { "QUEEN'S PARK", "QPK" }, { "QUEEN OF", "QOS" }, { "HEARTS", "HOM" }, { "DUNDEE U", "DUU" }, { "DUNFERMLINE", "DNF" }, { "ROSS COUNTY", "ROS" },
    { "REAL MADRID", "RMA" }, { "REAL SOCIEDAD", "RSO" }, { "ATLETICO MADRID", "ATM" }, { "ATHLETIC BILBAO", "ATH" }, { "BARCELONA", "FCB" },
    { "BETIS", "BET" }, { "RAYO", "RAY" }, { "RACING", "RAC" }, { "SPORTING GIJON", "SPG" }, { "SPORTING", "SCP" }, { "ESPANYOL", "ESP" },
    { "AC MILAN", "MIL" }, { "INTER", "INT" }, { "HELLAS", "VER" }, { "BAYERN", "BAY" }, { "BOR. DORTMUND", "BVB" }, { "BORUSSIA DORTMUND", "BVB" },
    { "DORTMUND", "BVB" }, { "BOR. M", "BMG" }, { "BORUSSIA M", "BMG" }, { "MONCHENGLADBACH", "BMG" }, { "BAYER LEV", "B04" }, { "VFB STUTTGART", "VFB" },
    { "EINTR", "SGE" }, { "FSV MAINZ", "M05" }, { "WERDER", "SVW" }, { "SCHALKE", "S04" }, { "HAMBURG", "HSV" }, { "VFL BOCHUM", "BOC" },
    { "UNION BERLIN", "FCU" }, { "HERTHA", "BSC" }, { "COLOGNE", "KOE" }, { "PARIS-SG", "PSG" }, { "PARIS SG", "PSG" }, { "PARIS ST", "PSG" },
    { "PARIS FC", "PFC" }, { "SAINT-ET", "STE" }, { "MARSEILLE", "OM " }, { "PSV", "PSV" }, { "AZ ALK", "AZ " }, { "NEC", "NEC" }, { "RKC", "RKC" },
    { "FC PORTO", "POR" }, { "BENFICA", "BEN" }, { "VIT. G", "VIT" }, { "AEK", "AEK" }, { "CSKA", "CSK" }, { "RED STAR", "RST" },
    { "REPUBLIC IR", "IRL" }, { "REPUBLIC OF IR", "IRL" }, { "BOSNIA", "BIH" }, { "N. MACEDONIA", "MKD" }, { "MACEDONIA", "MKD" }, { "FAROE", "FRO" },
    { "LATVIA", "LVA" }, { "LITHUANIA", "LTU" }, { "MONTENEGRO", "MNE" }, { "ROMANIA", "ROU" }, { "NIGERIA", "NGA" }, { "NEW ZEALAND", "NZL" }, { "CHINA", "CHN" },
    { "WEST GERMANY", "FRG" }, { "EAST GERMANY", "GDR" }, { "GERMANY", "GER" }, { "SPAIN", "ESP" }, { "HOLLAND", "NED" }, { "SWITZERLAND", "SUI" },
    { "CROATIA", "CRO" }, { "NORTHERN IRELAND", "NIR" }, { "N. IRELAND", "NIR" }, { "REP. OF IRELAND", "IRL" }, { "IRELAND", "IRL" },
    { "SOVIET", "URS" }, { "SLOVAKIA", "SVK" }, { "SLOVENIA", "SVN" }, { "CZECHOSLOVAKIA", "TCH" }, { "CZECH", "CZE" }, { "SOUTH KOREA", "KOR" },
    { "SOUTH AFRICA", "RSA" }, { "SAUDI", "KSA" }, { "COSTA RICA", "CRC" }, { "IVORY COAST", "CIV" }, { "JAPAN", "JPN" }, { "MEXICO", "MEX" },
    { "MOROCCO", "MAR" }, { "PARAGUAY", "PAR" }, { "URUGUAY", "URU" }, { "UNITED STATES", "USA" }, { "U.S.A", "USA" }, { "ICELAND", "ISL" },
    { "TURKEY", "TUR" }, { "GREECE", "GRE" }, { "DENMARK", "DEN" }, { "AUSTRIA", "AUT" }, { "AUSTRALIA", "AUS" },
};

static void three(const char *name, int32_t other, char out[4])
{
    if (!other)
        for (uint32_t i = 0; i < sizeof kCode / sizeof kCode[0]; i++)
            if (strncmp(name, kCode[i][0], strlen(kCode[i][0])) == 0) {
                snprintf(out, 4, "%s", kCode[i][1]);
                if (out[2] == ' ')
                    out[2] = 0;
                return;
            }
    /* a word that is only FC, AC, SV .. passed over; ST. MIRREN is STM, SAN MARINO SMA; `other`: another for the same letters */
    char word[4][20];
    int32_t n = 0, k = 0;
    memset(word, 0, sizeof word);
    for (const char *p = name; ; p++) {
        const int32_t letter = (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || (uint8_t)*p >= 0xC0;
        if (letter && k < 19)
            word[n][k++] = *p;
        else if (k && *p != '\'') {
            if (++n == 4)
                break;
            k = 0;
        }
        if (!*p)
            break;
    }
    int32_t w = 0;
    if (n > 1 && strlen(word[0]) <= 2 && strcmp(word[0], "ST") != 0)
        w = 1;
    if (w + 1 < n && (other || strcmp(word[w], "ST") == 0 || strcmp(word[w], "SAN") == 0 || strcmp(word[w], "REAL") == 0)) {
        if (strcmp(word[w], "ST") == 0)
            snprintf(out, 4, "ST%c", word[w + 1][0]);
        else
            snprintf(out, 4, "%c%.2s", word[w][0], word[w + 1]);
    } else if (other && strlen(word[w]) > 3)
        snprintf(out, 4, "%.2s%c", word[w], word[w][3]);
    else
        snprintf(out, 4, "%.3s", word[w][0] ? word[w] : name);
}

static const char *team_name(int32_t s)
{
    static char n[2][18];
    snprintf(n[s], sizeof n[s], "%.17s", (const char *)(s ? _bottomTeamInGame.teamName : _topTeamInGame.teamName));
    return n[s];
}

/* The kit, small (mod_draw8.h's shapes), 5 x 7 from x, y. */
static void kit(int32_t s, int32_t x, int32_t y)
{
    static const char *const kKits[4][6] = {
        { "12221", "12221", ".222.", ".333.", ".333.", "" }, { "21112", "21112", ".111.", ".333.", ".333.", "" },
        { "12121", "12121", ".212.", ".333.", ".333.", "" }, { "11111", "12221", ".111.", ".333.", ".333.", "" },
    };
    int32_t type, k[3];
    if (!ModApi_MatchKit(s, &type, &k[0], &k[1], &k[2]))
        return;
    if (hd()) {
        const uint8_t *w = TeamColors_Worn(s ? &_bottomTeamInGame : &_topTeamInGame);
        HdTv_Kit(&s_l->list, s, (float)x - 1.5f, (float)y - 2.5f, w ? w[0] : (uint8_t)type, fine(worn(pal(k[0]))), fine(worn(pal(k[1]))), fine(worn(pal(k[2]))));
        return;
    }
    for (int32_t j = 0; j < 5; j++)
        for (int32_t i = 0; i < 5; i++) {
            const char c = kKits[type & 3][j][i];
            if (c != '.')
                box(x + i * 2, y + j * 2, x + i * 2 + 2, y + j * 2 + 2, pal(k[c - '1']), 255);
        }
}

/* ---- the small score ---- */

enum { TOP_LEFT, TOP_RIGHT, BOTTOM_LEFT, BOTTOM_RIGHT, NONE };
static int32_t corner(void)
{
    const char *c = ModApi_Setting(SLUG, "score", "top-left");
    return !strcmp(c, "top-right") ? TOP_RIGHT : !strcmp(c, "bottom-left") ? BOTTOM_LEFT : !strcmp(c, "bottom-right") ? BOTTOM_RIGHT
         : !strcmp(c, "off") ? NONE : TOP_LEFT;
}

static void score_draw(int32_t left, int32_t right, const Rgb col[2])
{
    enum { H = 14, TIME = 24, TAG = 30 };
    const int32_t at = corner();
    char code[2][4], t[24], g[16], a[24] = "";
    int16_t goals[2], agg[2];
    if (at == NONE)
        return;
    three(team_name(0), 0, code[0]);
    three(team_name(1), 0, code[1]);
    if (!strcmp(code[0], code[1]))
        three(team_name(1), 1, code[1]);
    ModApi_LegScore(goals);
    snprintf(t, sizeof t, "%d'", (int)ModApi_MatchMinute());
    snprintf(g, sizeof g, "%d-%d", goals[0], goals[1]);
    if (ModApi_Aggregate(agg))
        snprintf(a, sizeof a, "AGG %d-%d", agg[0], agg[1]);
    const int32_t gw = text_w(g, 1) + 12 > TAG ? text_w(g, 1) + 12 : TAG, aw = a[0] ? text_w(a, 0) + 12 : 0;
    const int32_t all = TIME + 2 * TAG + gw + aw + 2 + H / 2;
    int32_t x = at == TOP_LEFT || at == BOTTOM_LEFT ? left + 8 : right - 8 - all;
    const int32_t y = at == TOP_LEFT || at == TOP_RIGHT ? 7 : s_l->h - 7 - H, ty = y + 4, mid = H / 4 + 1;
    if (hd())
        HdTv_Shadow(&s_l->list, (float)x, (float)y, (float)(x - H / 2 + all), (float)(y + H + 1), H / 2);
    slant(x, y, x + TIME, y + H, kDark, 245);
    text(x + TIME / 2 + mid - 1, ty, t, kWhite, 0, 0, 1);
    x += TIME;
    slant(x - 2, y, x, y + H, kGold, 255);
    slant(x, y, x + TAG, y + H, col[0], 245);
    text(x + TAG / 2 + mid, ty, code[0], ink_on(col[0]), 0, 0, 1);
    x += TAG;
    slant(x, y, x + gw, y + H, kCharcoal, 245);
    text(x + gw / 2 + mid, ty - 1, g, kGold, 1, 0, 1);
    x += gw;
    slant(x, y, x + TAG, y + H, col[1], 245);
    text(x + TAG / 2 + mid, ty, code[1], ink_on(col[1]), 0, 0, 1);
    x += TAG;
    if (aw) {
        slant(x, y, x + aw, y + H, kDark, 245);
        text(x + aw / 2 + mid, ty, a, kWhite, 0, 0, 1);
        x += aw;
    }
    slant(x, y, x + 2, y + H, kGold, 255);
    if (MatchStep_BenchWaits(1) || MatchStep_BenchWaits(2)) {       /* (the bench is called: at the next stoppage) */
        if (at == TOP_LEFT || at == BOTTOM_LEFT) {
            slant(x + 4, y, x + 38, y + H, kGold, 245);
            text(x + 21 + mid, ty, "BENCH", kDark, 0, 0, 1);
        } else {
            slant(x - all - 36, y, x - all - 2, y + H, kGold, 245);
            text(x - all - 19 + mid, ty, "BENCH", kDark, 0, 0, 1);
        }
    }
    if (Stoppage_ClockPlus()) {         /* (the added minutes, under the clock) */
        const int32_t up = at == BOTTOM_LEFT || at == BOTTOM_RIGHT, py = up ? y - 11 : y + H + 2, px = x - all + (up ? 5 : -1) + (hd() ? 5 : 0);
        char p[8];
        snprintf(p, sizeof p, "+%d", (int)Stoppage_ClockPlus());
        slant(px, py, px + TIME, py + (hd() ? 9 : 10), kGold, 245);
        text(px + TIME / 2 + 1, py + 2, p, kDark, 0, 0, 1);
    }
    box(x - all + H / 2 + 2, y + H, x + 2, y + H + 1, kGold, 255);     /* (a green club stands off the grass by it) */
}

/* ---- the man on the ball ---- */

/* His number in a dark tab and his name in his team's colour, under the score: the game says who and where (game_hud.c
 * SetCurrentPlayerName), its own sprite is not drawn (tv_sprite). */
static struct { int32_t up, side, place, x, y; } s_name;

/* Whose name a sprite is (player_sprites.c, long_bench.c). */
static int32_t name_whose(int32_t image)
{
    enum { NAMES = 0x8D };
    const int32_t extra = image - LB_NAME_SPRITE_BASE;
    if (image >= NAMES && image < NAMES + 2 * LB_GAME_PLACES) {
        s_name.side = (image - NAMES) / LB_GAME_PLACES;
        s_name.place = (image - NAMES) % LB_GAME_PLACES;
        return 1;
    }
    if (extra < 0 || extra >= LB_NAME_SPRITES)
        return 0;
    s_name.side = extra / LB_EXTRA_PLACES;
    s_name.place = LB_GAME_PLACES + extra % LB_EXTRA_PLACES;
    return 1;
}

static void name_draw(int32_t left, int32_t right, const Rgb col[2])
{
    enum { H = 11 };
    extern uint8_t *ExtractSurname(uint8_t *name, uint16_t maxLenAndFlags);
    const PlayerInfo *pi = LongBench_Player(s_name.side ? &_bottomTeamInGame : &_topTeamInGame, (uint16_t)s_name.place);
    char n[8], name[24];
    if (!pi)
        return;
    snprintf(n, sizeof n, "%d", (int)(uint8_t)pi->shirtNumber);
    snprintf(name, sizeof name, "%.22s", (const char *)ExtractSurname((uint8_t *)pi->shortName, 0x400B));
    const Rgb c = col[s_name.side];
    const int32_t tab = text_w(n, 0) + 11, all = tab + 2 + text_w(name, 0) + 12, wide = all + (H + 1) / 2;
    /* (from the left where the game has it at the left: a little in from the score's own foot; else up to the right) */
    const int32_t at_right = s_name.x > (left + right) / 2, up = s_name.y - 6, y = up > s_l->h - H - 8 ? s_l->h - H - 8 : up;
    const int32_t from = s_name.x - 9, x = at_right ? right - 10 - wide : from < left + 8 ? left + 8 : from;
    if (hd()) {
        HdTv_Shadow(&s_l->list, (float)x, (float)y, (float)(x + all), (float)(y + H), H / 2.0f);
        slant(x + tab + 2, y, x + all, y + H, c, 250);
    }
    slant(x, y, x + tab, y + H, kDark, 245);
    slant(x + tab, y, x + tab + 2, y + H, kGold, 255);
    for (int32_t j = 0; j < H && !hd(); j++) {           /* (lighter at its top) */
        const float k = 1.14f - 0.20f * (float)j / H;
        const Rgb b = { (uint8_t)(c.r * k > 255 ? 255 : c.r * k), (uint8_t)(c.g * k > 255 ? 255 : c.g * k), (uint8_t)(c.b * k > 255 ? 255 : c.b * k) };
        box(x + tab + 2 + (H - j) / 2, y + j, x + all + (H - j) / 2, y + j + 1, b, 250);
    }
    text(x + 8, y + 3, n, kGold, 0, -1, 1);
    text(x + tab + 9, y + 3, name, ink_on(c), 0, -1, 1);
}

/* ---- the result bar ---- */

extern uint16_t _dontShowScorers, _secondLeg;
extern uint16_t _team1ScorerSpritesWidths[8], _team2ScorerSpritesWidths[8];

static int32_t bar_up(void) { return _team1NameSprite.visible && !ModMatch_SpriteHidden(&_team1NameSprite); }

static void name_fit(int32_t x, int32_t y, const char *n, Rgb ink, int32_t align, int32_t room)
{
    if (hd()) {
        hd_fit((float)x, (float)y + 4, 14, n, ink, align, (float)room);
        return;
    }
    const int32_t big = text_w(n, 1) <= room;
    text(x, big ? y : y + 1, n, ink, big, align, 1);
}

/* A side's scorers in words, as goal_scored.c writes them into sprites: "LARSSON 23,45(PEN)", on as many lines as they take. */
static int32_t scorer_lines(int32_t s, char out[8][56], int32_t room, int32_t *wide)
{
    extern ScorerInfo _team1Scorers[8], _team2Scorers[8];
    static const char *const kHow[3] = { "", "(PEN)", "(OG)" };
    int32_t n = 0;
    for (const ScorerInfo *c = s ? _team2Scorers : _team1Scorers, *end = c + 8; c < end && c->shirtNum && n < 8; c++) {
        TeamGame *team = (c->shirtNum > 100) == s ? &_topTeamInGame : &_bottomTeamInGame;      /* (over 100: an own goal, one of the others) */
        const char *name = NULL;
        for (int32_t i = 0; i < LB_GAME_PLACES + LB_EXTRA_PLACES && !name; i++) {
            const PlayerInfo *p = LongBench_Player(team, (uint16_t)i);
            if (p && (uint8_t)p->shirtNumber == c->shirtNum % 100)
                name = (const char *)p->shortName;
        }
        if (!name)
            continue;
        if (name[0] && name[1] == '.' && name[2] == ' ')
            name += 3;
        snprintf(out[n], sizeof out[n], "%.16s ", name);
        for (int32_t g = 0; g < c->numGoals && g < 10; g++) {
            const GoalInfo *at = &c->goals[g];
            char t[20], add[4] = "";
            if (at->time[0] > 0 && at->time[0] <= 9)
                snprintf(add, sizeof add, "+%d", at->time[0]);
            snprintf(t, sizeof t, "%d%s%s%s", (at->time[1] - '0') * 100 + (at->time[2] - '0') * 10 + at->time[3] - '0', add,
                     kHow[at->goalType >= 0 && at->goalType < 3 ? at->goalType : 0], g + 1 < c->numGoals ? ", " : "");
            if (strlen(out[n]) + strlen(t) >= sizeof out[n] - 1 || text_w(out[n], 0) + text_w(t, 0) > room) {
                if (n == 7)
                    break;
                out[++n][0] = 0;
            }
            strcat(out[n], t);
        }
        n++;
    }
    for (int32_t i = 0; i < n; i++)
        *wide = text_w(out[i], 0) > *wide ? text_w(out[i], 0) : *wide;
    return n;
}

static void bar_draw(int32_t left, int32_t right, const Rgb col[2])
{
    enum { H = 24, KIT = 24 };
    const Sprite *const scorer[2] = { _team1ScorerSprite, _team2ScorerSprite };
    const uint16_t *const width[2] = { _team1ScorerSpritesWidths, _team2ScorerSpritesWidths };
    const int32_t cx = (left + right) / 2, half = right - left >= 372 ? 176 : (right - left) / 2 - 8;
    const int32_t MIDDLE = _team1GoalsDigit1Sprite.visible || _team2GoalsDigit1Sprite.visible ? 37 : 28;     /* (10 goals) */
    int32_t rows[2] = { 0, 0 }, wide[2] = { 0, 0 };
    static char line[2][8][56];
    for (int32_t s = 0; s < 2 && hd(); s++)
        rows[s] = scorer[s][0].visible && width[s][0] ? scorer_lines(s, line[s], half - 60, &wide[s]) : 0;
    for (int32_t s = 0; s < 2 && !hd(); s++)
        for (int32_t i = 0; i < 8 && scorer[s][i].visible && width[s][i]; i++) {
            rows[s]++;
            if (width[s][i] > wide[s])
                wide[s] = width[s][i];
        }
    const int32_t most = rows[0] > rows[1] ? rows[0] : rows[1], totals = _team1TotalGoalsDigit2Sprite.visible;
    const int32_t ROW = hd() ? 9 : 7;
    int32_t below = most ? most * ROW + 5 : 0;
    if (totals && below < 16)
        below = 16;
    int32_t y = _team1NameSprite.y.s.i - _cameraY.s.i - _team1NameSprite.z.s.i + Hud_PictureShiftY(&_team1NameSprite) - 8;
    if (y > s_l->h - 8 - H - below)
        y = s_l->h - 8 - H - below;
    const int32_t foot = y + H;
    /* the sides, a charcoal end with the kit, then the score over them */
    if (hd())
        HdTv_Shadow(&s_l->list, (float)(cx - half - 6), (float)y, (float)(cx + half), (float)(foot + 1), H / 2);
    slant(cx - half - 6, y, cx - half + KIT, foot, kCharcoal, 245);
    slant(cx - half + KIT - 2, y, cx - half + KIT, foot, kGold, 255);
    slant(cx - half + KIT, y, cx - MIDDLE, foot, col[0], 245);
    slant(cx + MIDDLE - 6, y, cx + half - KIT - 6, foot, col[1], 245);
    slant(cx + half - KIT - 6, y, cx + half, foot, kCharcoal, 245);
    slant(cx + half - KIT - 6, y, cx + half - KIT - 4, foot, kGold, 255);
    box(cx - half - 6, foot, cx + half, foot + 1, kGold, 255);
    kit(0, cx - half + 9, y + 7);
    kit(1, cx + half - 12, y + 7);
    const int32_t room = half - KIT - MIDDLE - 14;
    name_fit(cx - MIDDLE - 8, y + 8, team_name(0), ink_on(col[0]), 1, room);
    name_fit(cx + MIDDLE + 11, y + 8, team_name(1), ink_on(col[1]), -1, room);
    if (hd())
        HdTv_Shadow(&s_l->list, (float)(cx - MIDDLE - 8), (float)(y - 4), (float)(cx + MIDDLE - 4), (float)(foot + 4), H / 2 + 4);
    slant(cx - MIDDLE - 6, y - 4, cx + MIDDLE - 6, foot + 4, kDark, 255);
    slant(cx - MIDDLE - 8, y - 4, cx - MIDDLE - 6, foot + 4, kGold, 255);
    slant(cx + MIDDLE - 6, y - 4, cx + MIDDLE - 4, foot + 4, kGold, 255);
    /* the goals, in the game's own large figures */
    const Sprite *const d[2][2] = { { &_team1GoalsDigit1Sprite, &_team1GoalsDigit2Sprite }, { &_team2GoalsDigit1Sprite, &_team2GoalsDigit2Sprite } };
    const int32_t wide10 = d[0][0]->visible || d[1][0]->visible;
    if (hd()) {                         /* (the first side's figures from SPR_BIG_0, the second's from their own ten) */
        for (int32_t s = 0; s < 2; s++) {
            const int32_t two = d[s][0]->visible, from = s ? 183 : 173;      /* (the ten figures of each side: game_state.c) */
            for (int32_t i = !two; i < 2; i++) {
                const char g[2] = { (char)('0' + (d[s][i]->imageIndex - from) % 10), 0 };
                HdTv_Text(&s_l->list, (float)cx + 1 + (s ? 1.0f : -1.0f) * (two ? 19.5f : wide10 ? 16 : 13.5f) + (two ? i ? 6.5f : -6.5f : 0), (float)y + 12, 25, g, fine(kWhite), 0);
            }
        }
    } else {
    if (d[0][0]->visible)
        sprite_put(d[0][0]->imageIndex, cx - 30, y + 3, kWhite, 1);
    sprite_put(d[0][1]->imageIndex, cx - (wide10 ? 18 : 17), y + 3, kWhite, 1);
    if (d[1][0]->visible)
        sprite_put(d[1][0]->imageIndex, cx + 7, y + 3, kWhite, 1);
    sprite_put(d[1][1]->imageIndex, cx + (d[1][0]->visible ? 19 : wide10 ? 12 : 8), y + 3, kWhite, 1);
    }
    box(cx - 2, y + 11, cx + 4, y + 13, kGold, 255);
    /* the scorers under their sides */
    for (int32_t s = 0; s < 2; s++) {
        if (!rows[s])
            continue;
        const int32_t h = rows[s] * ROW + 5;
        if (s)
            slant(cx + MIDDLE - 8 - h / 2, foot + 1, cx + MIDDLE + wide[1] + 12 - h / 2, foot + h, kDark, 235);
        else
            slant(cx - MIDDLE - wide[0] - 18 - h / 2, foot + 1, cx - MIDDLE - 10 - h / 2, foot + h, kDark, 235);
        for (int32_t i = 0; i < rows[s] && hd(); i++)
            text(s ? cx + MIDDLE + 2 : cx - MIDDLE - 12, foot + 5 + i * ROW, line[s][i], kWhite, 0, s ? -1 : 1, 1);
        for (int32_t i = 0; i < rows[s] && !hd(); i++)
            sprite_put(scorer[s][i].imageIndex, s ? cx + MIDDLE + 2 : cx - MIDDLE - 12 - width[0][i], foot + 3 + i * 7, kWhite, 1);
    }
    if (totals) {                       /* both legs', or the match's under a shoot-out's */
        extern uint16_t _team1TotalGoals, _team2TotalGoals;
        char t[24];
        snprintf(t, sizeof t, "%s%d-%d", _dontShowScorers ? "" : "AGG ", (int)_team1TotalGoals, (int)_team2TotalGoals);
        slant(cx - 36, foot + 4, cx + 24, foot + 16, kDark, 255);
        text(cx - 3, foot + 7, t, kGold, 0, 0, 1);
    }
    const char *title = _resultOnHalftimeSprite.visible ? "HALF TIME" : _resultAfterTheGameSprite.visible ? "FULL TIME"
                      : _dontShowScorers ? "PENALTIES" : NULL;
    if (title) {
        slant(cx - 34, y - 18, cx + 36, y - 5, kGold, 255);
        text(cx + 4, y - 14, title, kDark, 0, 0, 1);
    }
}

/* ---- a name over the match (mod_derby.c) ---- */

static char s_caption[64];
void TvGraphics_Caption(const char *title) { snprintf(s_caption, sizeof s_caption, "%s", title); }

static void caption_draw(int32_t left, int32_t right, const Rgb col[2])
{
    const int32_t cx = (left + right) / 2, y = 44, H = 20, half = text_w(s_caption, 1) / 2 + 14;
    slant(cx - half - 26, y, cx - half - 6, y + H, col[0], 250);
    slant(cx - half - 6, y, cx - half - 3, y + H, kGold, 255);
    slant(cx - half - 3, y, cx + half - 6, y + H, kCharcoal, 245);
    slant(cx + half - 6, y, cx + half - 3, y + H, kGold, 255);
    slant(cx + half - 3, y, cx + half + 17, y + H, col[1], 250);
    box(cx - half - 26, y + H, cx + half + 17, y + H + 1, kGold, 255);
    text(cx, y + 6, s_caption, kWhite, 1, 0, 1);
}

/* ---- two lines of news (living_career.c) ---- */

static char s_notice[2][64];
int32_t TvGraphics_Notice(const char *what, const char *more)
{
    if (!TvGraphics_On() || !HdSprites_On())
        return 0;
    snprintf(s_notice[0], sizeof s_notice[0], "%s", what);
    snprintf(s_notice[1], sizeof s_notice[1], "%s", more);
    return 1;
}

static void notice_draw(int32_t left, int32_t right)
{
    const int32_t cx = (left + right) / 2, y = 32, w = text_w(s_notice[1], 0) / 2 + 14, tag = text_w(s_notice[0], 0) / 2 + 10;
    HdTv_Shadow(&s_l->list, (float)(cx - w - 4), (float)(y + 12), (float)(cx + w - 4), (float)(y + 28), 8);
    slant(cx - w - 4, y + 12, cx + w - 4, y + 28, kCharcoal, 250);
    slant(cx - w - 6, y + 12, cx - w - 3, y + 28, kGold, 255);
    slant(cx - tag - 3, y - 1, cx + tag - 3, y + 11, kGold, 255);
    text(cx, y + 3, s_notice[0], kDark, 0, 0, 1);
    text(cx, y + 18, s_notice[1], kWhite, 0, 0, 1);
}

/* ---- the statistics (statistics.c DrawStatistics: 1 drawn here) ---- */

/* A side's colour as a line on the charcoal: a black one's grey. */
static Rgb share_ink(Rgb c) { return light(c) < 45 ? (Rgb){ (uint8_t)(c.r + 74), (uint8_t)(c.g + 76), (uint8_t)(c.b + 84) } : c; }

int32_t TvGraphics_Stats(void)
{
    if (!TvGraphics_On() || !layer_begin(&s_stats))
        return 0;
    const TeamGeneralInfo *a = &_topTeamData, *b = &_bottomTeamData;
    if (a->inGameTeamPtr != &_topTeamInGame) {
        a = &_bottomTeamData;
        b = &_topTeamData;
    }
    const TeamStatisticsData *p = a->teamStatsPtr, *q = b->teamStatsPtr;
    Rgb col[2];
    int32_t left, right;
    side_colours(col);
    ModApi_HudBox(&left, &right);
    enum { HALF = 146, ROW = 19 };
    const int32_t cx = (left + right) / 2, pens = ModMatch_ShootoutStats();
    int32_t y = (s_l->h - (16 + 23 + 7 * ROW)) / 2;
    if (y < 2)
        y = 2;
    char t[24];
    if (hd()) {                         /* (a panel behind it all: the pitch does not show between the rows) */
        HdTv_Shadow(&s_l->list, (float)(cx - HALF - 2), (float)(y + 18), (float)(cx + HALF + 2), (float)(y + 39 + 7 * ROW), 0);
        hd_block((float)(cx - HALF - 2), (float)(y + 36), (float)(cx + HALF + 2), (float)(y + 40 + 7 * ROW), 0, (Rgb){ 14, 15, 18 }, 235, HDTV_FLAT);
    }
    slant(cx - 68, y, cx + 62, y + 14, kGold, 255);
    text(cx, y + 5, "MATCH STATS", kDark, 0, 0, 1);
    y += 16;
    slant(cx - HALF - 4, y, cx - 24, y + 20, col[0], 250);
    slant(cx + 16, y, cx + HALF - 6, y + 20, col[1], 250);
    slant(cx - 24, y, cx + 16, y + 20, kDark, 255);
    box(cx - HALF - 4, y + 20, cx + HALF - 6, y + 21, kGold, 255);
    name_fit(cx - HALF + 16, y + 6, team_name(0), ink_on(col[0]), -1, HALF - 50);
    name_fit(cx + HALF - 14, y + 6, team_name(1), ink_on(col[1]), 1, HALF - 50);
    snprintf(t, sizeof t, "%d-%d", (int)(pens ? _team1PenaltyGoals : _statsTeam1Goals), (int)(pens ? _team2PenaltyGoals : _statsTeam2Goals));
    if (hd())
        HdTv_Text(&s_l->list, (float)cx + 1, (float)y + 10, 14, t, fine(kGold), 0);
    else
        text(cx + 1, y + 6, t, kGold, 1, 0, 1);
    y += 23;
    const int32_t poss = pens ? 0 : (uint16_t)p->ballPossession + (uint16_t)q->ballPossession;
    const int32_t mine = poss ? (int32_t)((uint32_t)(uint16_t)p->ballPossession * 100u / (uint32_t)poss) : 0;
    const struct { const uint8_t *name; int32_t l, r, best; } row[7] = {
        { _aPossession, mine, poss ? 100 - mine : 0, 1 }, { _aGoalAttempts, (uint16_t)p->goalAttempts, (uint16_t)q->goalAttempts, 1 },
        { _aOnTarget, (uint16_t)p->onTarget, (uint16_t)q->onTarget, 1 }, { _aCornersWon, (uint16_t)p->cornersWon, (uint16_t)q->cornersWon, 1 },
        { _aFoulsConceded, (uint16_t)p->foulsConceded, (uint16_t)q->foulsConceded, 0 },     /* (nothing to be best at) */
        { _aBookings, (uint16_t)p->bookings, (uint16_t)q->bookings, 0 }, { _aSendingsOff, (uint16_t)p->sendingsOff, (uint16_t)q->sendingsOff, 0 },
    };
    for (int32_t i = 0; i < 7; i++, y += ROW) {
        const int32_t l = row[i].best && row[i].l > row[i].r, r = row[i].best && row[i].r > row[i].l;
        box(cx - HALF, y, cx + HALF, y + ROW - 2, kCharcoal, 240);
        box(cx - HALF, y, cx - HALF + 34, y + ROW - 2, l ? col[0] : kDark, 250);
        box(cx + HALF - 34, y, cx + HALF, y + ROW - 2, r ? col[1] : kDark, 250);
        snprintf(t, sizeof t, i ? "%d" : poss ? "%d%%" : "-", (int)row[i].l);
        text(cx - HALF + 17, y + 5, t, l ? ink_on(col[0]) : kWhite, 1, 0, 1);
        snprintf(t, sizeof t, i ? "%d" : poss ? "%d%%" : "-", (int)row[i].r);
        text(cx + HALF - 17, y + 5, t, r ? ink_on(col[1]) : kWhite, 1, 0, 1);
        if (hd()) {                     /* (and the two sides' shares under its name) */
            const float x0 = (float)(cx - HALF + 42), x1 = (float)(cx + HALF - 42), by = (float)y + 13.3f, to = by + 1.6f;
            const int32_t both = row[i].l + row[i].r;
            HdTv_Text(&s_l->list, (float)cx, (float)y + 6.6f, 11.2f, (const char *)row[i].name, fine(kWhite), 0);
            hd_block(x0, by, x1, to, 0, (Rgb){ 14, 15, 18 }, 255, HDTV_FLAT);
            if (both > 0) {
                const float at = x0 + (x1 - x0) * (float)row[i].l / (float)both;
                hd_block(x0, by, at - 0.4f, to, 0, share_ink(col[0]), 255, HDTV_FLAT);
                hd_block(at + 0.4f, by, x1, to, 0, share_ink(col[1]), 255, HDTV_FLAT);
            }
        } else
            text(cx, y + 5, (const char *)row[i].name, kWhite, 1, 0, 1);
    }
    box(cx - HALF, y, cx + HALF, y + 1, kGold, 255);
    return 1;
}

/* ---- the bench: the substitution, the players who swap places, the other side's squad, the formations ---- */

static Rgb blend(Rgb a, Rgb b, int32_t k)      /* k of 256 of b */
{
    return (Rgb){ (uint8_t)(a.r + (b.r - a.r) * k / 256), (uint8_t)(a.g + (b.g - a.g) * k / 256), (uint8_t)(a.b + (b.b - a.b) * k / 256) };
}

static const Rgb kPlace[4] = { { 206, 134, 12 }, { 32, 92, 200 }, { 24, 138, 70 }, { 196, 40, 48 } };   /* G D M A, as mod_menus.c */
static const Rgb kOn = { 24, 138, 70 }, kOff = { 176, 30, 42 };

enum { B_NUM = 18, B_NAME = 106, B_WIDE = 142 };        /* a row: the shirt's number, the name, the place */

static void bench_player(int32_t x, int32_t y, const PlayerInfo *p, const Sprite *s, int32_t h, int32_t marked, int32_t going)
{
    static const char *const kPos[8] = { "G", "RB", "LB", "D", "RW", "LW", "M", "A" };
    static const uint8_t kOf[8] = { 0, 1, 1, 1, 2, 2, 2, 3 };
    extern uint16_t _frameCount;
    const int32_t at = p->position & 7, ty = y + (h - 5) / 2;
    const Rgb c = going ? blend(kPlace[kOf[at]], kDark, 170) : kPlace[kOf[at]], far = blend(c, kDark, 192);
    char t[24];
    const int32_t shown = marked && (_frameCount & 16);     /* (the game blinks his face) */
    box(x, y, x + B_NUM, y + h, shown ? kGold : kDark, 250);
    snprintf(t, sizeof t, "%d", (int)(uint8_t)p->shirtNumber);
    text(x + B_NUM / 2, ty, t, shown ? kDark : kWhite, 0, 0, 1);
    if (hd())
        HdTv_Block(&s_l->list, (float)(x + B_NUM), (float)y, (float)(x + B_NUM + B_NAME + 3), (float)(y + h), 0, fine(c), fine(far), 250, hd_how(h));
    for (int32_t i = 0; i < B_NAME && !hd(); i++)
        box(x + B_NUM + i, y, x + B_NUM + i + 1, y + h, blend(c, far, i * 256 / B_NAME), 250);
    slant(x + B_NUM + B_NAME - 1, y, x + B_WIDE - 5, y + h, c, 250);
    snprintf(t, sizeof t, "%.15s", (const char *)p->shortName);
    if (hd())
        hd_fit((float)(x + B_NUM + 4), (float)ty + 2.5f, 9.2f, t, going ? (Rgb){ 150, 152, 162 } : kWhite, -1, B_NAME - (going ? 32 : 20));
    else
        text(x + B_NUM + 4, ty, t, going ? (Rgb){ 150, 152, 162 } : kWhite, 0, -1, 1);
    if (going)
        text(x + B_NUM + B_NAME - 6, ty, "OFF", (Rgb){ 255, 112, 112 }, 0, 1, 1);
    if (hd())
        hd_fit((float)(x + B_WIDE) - 9.5f, (float)ty + 2.5f, 9.2f, kPos[at], kWhite, 0, 9.4f);
    else
        text(x + B_WIDE - 9, ty, kPos[at], kWhite, 0, 0, 1);
    int32_t m = x + B_NUM + B_NAME - 9;                     /* his marks, from the right */
    const uint8_t hurt = (uint8_t)p->injuriesBitfield;
    if ((s && s->injuryLevel == (int16_t)0xFFFE) || (hurt && (hurt == 0x20 || (hurt >> 5) >= ((_frameCount >> 2) & 7)))) {
        box(m, ty - 1, m + 7, ty + 6, kWhite, 255);
        box(m + 3, ty, m + 4, ty + 5, (Rgb){ 220, 20, 30 }, 255);
        box(m + 1, ty + 2, m + 6, ty + 3, (Rgb){ 220, 20, 30 }, 255);
    }
    if (hurt || (s && s->injuryLevel == (int16_t)0xFFFE))
        m -= 9;
    if (s && s->cards)
        box(m + 1, ty - 1, m + 6, ty + 6, s->cards < 0 ? (Rgb){ 226, 24, 34 } : (Rgb){ 255, 222, 0 }, 255);
}

static void bench_frame(int32_t x, int32_t y, int32_t w, int32_t h, Rgb c)
{
    box(x - 2, y - 1, x + w, y, c, 255);
    box(x - 2, y + h, x + w, y + h + 1, c, 255);
    box(x - 2, y, x - 1, y + h, c, 255);
    box(x + w - 1, y, x + w, y + h, c, 255);
}

static void bench_title(int32_t x, int32_t y, int32_t w, const char *t, Rgb c)
{
    slant(x + 5, y, x + w - 3, y + 14, c, 250);
    slant(x, y, x + 4, y + 14, kGold, 255);
    box(x, y + 14, x + w - 3, y + 15, kGold, 255);
    text(x + w / 2 + 3, y + 5, t, ink_on(c), 0, 0, 1);
}

static void bench_two(int32_t x, int32_t y, const char *k, Rgb c, const PlayerInfo *p, const char *info, const char *none)
{
    box(x, y, x + 26, y + 11, c, 250);
    text(x + 13, y + 3, k, kWhite, 0, 0, 1);
    if (p) {
        bench_player(x + 26, y, p, NULL, 11, 0, 0);
        if (info[0]) {
            const int32_t w = text_w(info, 0);
            slant(x + 26 + B_WIDE - 3, y, x + 26 + B_WIDE + w + 6, y + 11, kDark, 245);
            text(x + 26 + B_WIDE + 4, y + 3, info, kGold, 0, -1, 1);
        }
    } else {
        slant(x + 26, y, x + 26 + B_WIDE - 5, y + 11, kDark, 235);
        text(x + 34, y + 3, none, kWhite, 0, -1, 1);
    }
}

void TvGraphics_Bench(const TvBench *b)
{
    Rgb col[2];
    if (!layer_begin(&s_bench))
        return;
    side_colours(col);
    const Rgb c = col[b->team == &_bottomTeamInGame];
    const int32_t tall = s_l->h >= 250, x = b->x;
    int32_t y = tall ? 28 : 8;
    if (b->what == TVB_FORMATION) {
        enum { W = 84 };
        int32_t step = (s_l->h - 6 - y - 18) / b->names;
        if (step > 12)
            step = 12;
        bench_title(x, y, W, "FORMATION", c);
        y += 18;
        for (int32_t i = 0; i < b->names; i++, y += step) {
            const int32_t sel = i == b->at;
            slant(x, y, x + W - 6, y + step - 1, sel ? kGold : i & 1 ? kCharcoal : kDark, 245);
            text(x + W / 2, y + (step - 6) / 2, b->name[i], sel ? kDark : kWhite, 0, 0, 1);
        }
        return;
    }
    char t[24];
    snprintf(t, sizeof t, "%.17s", (const char *)b->team->teamName);
    const int32_t wide = b->what == TVB_ONE || b->what == TVB_SUBSTITUTION ? 26 + B_WIDE : B_WIDE;
    bench_title(x, y, wide, b->what == TVB_SWAP ? "LINE-UP" : b->what == TVB_SQUAD ? t : b->what == TVB_ONE && !b->on ? "THE BENCH" : "SUBSTITUTION", c);
    if (b->left >= 0 && wide > B_WIDE) {
        snprintf(t, sizeof t, "SUBS LEFT  %d", (int)b->left);
        slant(x + wide + 2, y, x + wide + 68, y + 14, kDark, 250);
        box(x + wide + 2, y + 14, x + wide + 68, y + 15, kGold, 255);
        text(x + wide + 38, y + 5, t, b->left ? kGold : kWhite, 0, 0, 1);
    }
    y += 18;
    if (b->what == TVB_ONE || b->what == TVB_SUBSTITUTION) {
        if (b->on) {
            bench_two(x, y, "ON", kOn, b->on, b->onInfo, "");
            if (b->what == TVB_ONE)
                y += 14;
        }
        if (b->what == TVB_ONE) {       /* those on their way */
            if (b->keeper) {
                static const char kNo[] = "NO SUBS WHILE A KEEPER HAS THE BALL";
                slant(x, y, x + text_w(kNo, 0) + 18, y + 11, kCharcoal, 245);
                text(x + 12, y + 3, kNo, kGold, 0, -1, 1);
                y += 12;
            }
            for (int32_t i = 0; i < b->pairs; i++, y += 12) {
                char n[56];
                snprintf(n, sizeof n, "%.15s  FOR  %.15s", (const char *)b->pair[i][0]->shortName, (const char *)b->pair[i][1]->shortName);
                slant(x, y, x + text_w(n, 0) + 18, y + 11, kCharcoal, 245);
                slant(x, y, x + 3, y + 11, i ? kGold : kOn, 255);
                text(x + 12, y + 3, n, kWhite, 0, -1, 1);
            }
            return;
        }
        bench_two(x, y + 13, "OFF", kOff, b->off, b->offInfo, "CHOOSE A PLAYER");
        y += 29;
    } else if (b->what == TVB_SWAP) {
        slant(x, y, x + B_WIDE - 5, y + 11, b->at ? kGold : kDark, 250);
        text(x + B_WIDE / 2, y + 3, "CHANGE FORMATION", b->at ? kDark : kWhite, 0, 0, 1);
        y += 15;
    }
    int32_t step = b->rows ? (s_l->h - 4 - y) / b->rows : 12;
    if (step > 12)
        step = 12;
    for (int32_t i = 0; i < b->rows; i++)
        bench_player(x, y + i * step, b->row[i].p, b->row[i].s, step - 1, b->row[i].marked, b->row[i].going);
    for (int32_t i = 0; i < b->rows; i++)           /* (over the rows beside them) */
        if (b->row[i].picked || b->row[i].selected)
            bench_frame(x, y + i * step, B_WIDE, step - 1, b->row[i].picked ? kGold : kWhite);
}

/* ---- the pause menu ----
 *
 * P (a pad's START) in a match, offline: RESUME, CONTROLS and AUDIO, as Stuart chose (24 Dec 2026). The match holds as for
 * the game's own pause (game_loop.c key_p_toggle_pause), which stays the pause with this mod off, in replays and online. */

enum { PAUSE_MENU, PAUSE_CONTROLS, PAUSE_AUDIO };
static const Rgb kBlue = { 44, 84, 178 }, kRed = { 150, 34, 48 }, kGreen = { 36, 130, 62 }, kGrey = { 78, 82, 94 };
static int32_t s_boxes;
static int16_t s_box[8][4];             /* what the mouse can take, in the rows' order */

static void plate(int32_t x, int32_t y, int32_t w, int32_t h, Rgb c, const char *t, int32_t chosen)
{
    if (hd()) {
        const float o = (float)h / 3, fx = (float)x, fy = (float)y, to = (float)(x + w), foot = (float)(y + h);
        HdTv_Shadow(&s_l->list, fx, fy, to, foot, o);
        if (chosen)
            hd_block(fx - 1.2f, fy - 1, to + 1.2f, foot + 1, o + 0.6f, kWhite, 255, HDTV_FLAT);
        hd_block(fx, fy, to, foot, o, c, 255, HDTV_GLOSS);
        hd_block(to - 3, fy, to, foot, o, kGold, 255, HDTV_GLOSS);
    }
    for (int32_t j = 0; j < h && !hd(); j++) {
        const int32_t k = 300 - 108 * (j / 4 * 4) / h, o = (h - 1 - j) / 3;
        const Rgb line = { (uint8_t)(c.r * k / 256 > 255 ? 255 : c.r * k / 256), (uint8_t)(c.g * k / 256), (uint8_t)(c.b * k / 256 > 255 ? 255 : c.b * k / 256) };
        const int32_t edge = chosen && (j == 0 || j == h - 1);
        box(x + o, y + j, x + w + o, y + j + 1, edge ? kWhite : line, 255);
        if (!edge)
            box(x + w - 3 + o, y + j, x + w + o, y + j + 1, kGold, 255);
        if (chosen) {
            put(x + o, y + j, kWhite, 255);
            put(x + w - 1 + o, y + j, kWhite, 255);
        }
    }
    text(x + w / 2 + h / 6, y + (h - 6) / 2 + 1, t, kWhite, 0, 0, 1);
}
static void take(int32_t x, int32_t y, int32_t w, int32_t h)
{
    if (s_boxes < 8) {
        const int16_t b[4] = { (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h };
        memcpy(s_box[s_boxes++], b, sizeof b);
    }
}
static void pause_panel(int32_t w, int32_t h, const char *title, int32_t *x, int32_t *y)
{
    *x = (s_pause.w - w) / 2;
    *y = (s_pause.h - h) / 2;
    if (hd())
        HdTv_Shadow(&s_l->list, (float)*x, (float)*y, (float)(*x + w), (float)(*y + h), 0);
    box(*x, *y, *x + w, *y + h, kDark, 226);
    box(*x, *y, *x + w, *y + 1, kGold, 255);
    box(*x, *y + h - 1, *x + w, *y + h, kGold, 255);
    if (hd()) {
        hd_block((float)(*x + 10), (float)(*y + 7), (float)(*x + w - 14), (float)(*y + 22), 5, (Rgb){ 46, 48, 57 }, 255, HDTV_GLOSS);
        hd_block((float)(*x + w - 17), (float)(*y + 7), (float)(*x + w - 14), (float)(*y + 22), 5, kGold, 255, HDTV_GLOSS);
    }
    for (int32_t j = 0; j < 15 && !hd(); j++) {
        box(*x + 10 + (14 - j) / 3, *y + 7 + j, *x + w - 14 + (14 - j) / 3, *y + 8 + j, (Rgb){ 46, 48, 57 }, 255);
        box(*x + w - 17 + (14 - j) / 3, *y + 7 + j, *x + w - 14 + (14 - j) / 3, *y + 8 + j, kGold, 255);
    }
    text(*x + w / 2, *y + 12, title, kGold, 0, 0, 1);
}

static void pause_draw(int32_t page, int32_t row)
{
    extern PlatformInitOptions *g_arcadeOpts;
    int32_t x, y;
    if (!layer_begin(&s_pause))
        return;
    s_boxes = 0;
    if (page == PAUSE_MENU) {
        static const char *const t[3] = { "RESUME", "CONTROLS", "AUDIO" };
        pause_panel(164, 112, "PAUSED", &x, &y);
        for (int32_t i = 0; i < 3; i++) {
            plate(x + 24, y + 31 + i * 21, 112, 15, i ? kBlue : kGreen, t[i], row == i);
            take(x + 24, y + 31 + i * 21, 116, 15);
        }
        text(x + 82, y + 99, "R / TRIANGLE / Y: SEE THE PITCH", (Rgb){ 150, 154, 166 }, 0, 0, 1);
    } else if (page == PAUSE_AUDIO) {
        extern int32_t DosSound_CommentaryState(void);
        const PlatformInitOptions *o = g_arcadeOpts;
        const int32_t master = o ? o->vol_master : 100, crowd = o && o->vol_chants > 0;
        const int32_t talk = DosSound_CommentaryState(), on = talk > 0 && o && o->vol_commentary > 0;
        pause_panel(236, 126, "AUDIO", &x, &y);
        text(x + 16, y + 38, "MASTER VOLUME", row == 0 ? kGold : kWhite, 0, -1, 1);
        for (int32_t i = 0; i < 10; i++)
            slant(x + 118 + i * 8, y + 36, x + 124 + i * 8, y + 45, i * 10 < master ? kGreen : kGrey, 255);
        char p[8];
        snprintf(p, sizeof p, "%d%%", (int)master);
        text(x + 226, y + 38, p, kWhite, 0, 1, 1);
        take(x + 10, y + 33, 216, 14);
        text(x + 16, y + 59, "CROWD", row == 1 ? kGold : kWhite, 0, -1, 1);
        plate(x + 118, y + 55, 46, 13, crowd ? kGreen : kGrey, crowd ? "ON" : "OFF", row == 1);
        take(x + 10, y + 55, 216, 13);
        text(x + 16, y + 78, "COMMENTARY", row == 2 ? kGold : kWhite, 0, -1, 1);
        plate(x + 118, y + 74, talk < 0 ? 96 : 46, 13, on ? kGreen : kGrey, talk < 0 ? "NOT INSTALLED" : on ? "ON" : "OFF", row == 2);
        take(x + 10, y + 74, 216, 13);
        plate(x + 88, y + 101, 60, 14, kRed, "BACK", row == 3);
        take(x + 88, y + 101, 64, 14);
    } else {
        extern void InputSDL_MatchControlName(int family, int what, char *out, int cap);
        static const int16_t cols[4] = { 14, 94, 176, 252 };
        static const char *const head[4] = { "", "PLAYSTATION", "XBOX", "KEYBOARD" };
        static const char *const rows[7][4] = {
            { "MOVE" }, { "KICK" }, { "BENCH" },
            { "REPLAY", "TRIANGLE", "Y", "R" }, { "PAUSE", "OPTIONS", "START", "P" },
            { "MATCH STATS", "SHARE", "BACK", "S" }, { "QUIT MATCH", "HOLD OPTIONS", "HOLD START", "ESC" },
        };
        pause_panel(336, 170, "CONTROLS", &x, &y);
        for (int32_t c = 1; c < 4; c++)
            text(x + cols[c], y + 28, head[c], kGold, 0, -1, 1);
        for (int32_t i = 0; i < 7; i++) {
            const int32_t ry = y + 38 + i * 14;
            box(x + 8, ry, x + 328, ry + 13, i & 1 ? (Rgb){ 38, 40, 47 } : (Rgb){ 52, 55, 65 }, 255);
            text(x + cols[0], ry + 4, rows[i][0], (Rgb){ 176, 180, 190 }, 0, -1, 1);
            for (int32_t c = 1; c < 4; c++) {
                char own[24];
                if (i < 3)
                    InputSDL_MatchControlName(c - 1, i, own, sizeof own);
                text(x + cols[c], ry + 4, i < 3 ? own : rows[i][c], kWhite, 0, -1, 1);
            }
        }
        plate(x + 136, y + 146, 60, 14, kRed, "BACK", 1);
        take(x + 136, y + 146, 64, 14);
    }
}

/* The menu, until he resumes. 0: not this mod's (off, or no picture to draw on). */
int32_t TvPause_Run(void)
{
    extern PlatformInitOptions *g_arcadeOpts;
    extern volatile uint16_t _fire, _currentKey;
    extern int16_t _menuControlsDirection;
    extern void Platform_KeepFrameFresh(void), MenuCheckControls(void), PlayEnqueuedSamples(void), SettingsMenus_VolumesApply(void);
    extern int Platform_VBlank(void);
    extern int32_t InputSDL_BackInMenu(void), MenuMouse_Boxes(const int16_t (*box)[4], int32_t count, int32_t *clicked);
    extern int32_t MenuMouse_BarAt(int32_t x, int32_t w);
    extern uint16_t _quitToDos;
    extern int32_t DosSound_CommentaryNow(int32_t on), DosSound_CommentaryState(void);
    static int32_t s_crowdWas = 100;
    static const int32_t kRows[3] = { 3, 1, 4 };
    int32_t page = PAUSE_MENU, row = 0, hidden = 0, armed = 0, held = -1, since = 0, done = 0, key = 1;
    if (!TvGraphics_On() || !ModApi_InMatch() || ModApi_InReplay() || !g_arcadeOpts)
        return 0;
    PlatformInitOptions *o = g_arcadeOpts;
    while (!done && _quitToDos == 0) {
        if (hidden)
            s_pause.ms = 0;
        else
            pause_draw(page, row);
        Platform_KeepFrameFresh();
        Platform_VBlank();
        MenuCheckControls();
        PlayEnqueuedSamples();
        const uint16_t k = _currentKey, pressed = k != key ? k : 0;     /* (a key once, however long it is down) */
        key = k;
        const int32_t back = InputSDL_BackInMenu();
        int32_t dir = _menuControlsDirection, take_it = 0;
        if (dir != held) {
            held = dir;
            since = 0;
        } else if (++since < 20 || since % 5)
            dir = -1;
        if (!armed) {                   /* (what he was holding as he paused is not for the menu) */
            armed = !_fire && _menuControlsDirection < 0;
            dir = -1;
        } else if (_fire) {
            take_it = armed == 1;
            armed = 2;
        } else
            armed = 1;
        if (hidden) {
            if (pressed || back || take_it || dir >= 0)
                hidden = 0;
            continue;
        }
        if (pressed == 'R' && page == PAUSE_MENU) {
            hidden = 1;
            continue;
        }
        if (pressed == 'P')
            break;
        if (back || pressed == 0x1B) {
            if (page == PAUSE_MENU)
                break;
            row = page == PAUSE_CONTROLS ? 1 : 2;
            page = PAUSE_MENU;
            continue;
        }
        int32_t clicked = 0;
        const int32_t hit = MenuMouse_Boxes((const int16_t (*)[4])s_box, s_boxes, &clicked);
        if (hit >= 0)
            row = hit;
        if (dir == 0)
            row = (row + kRows[page] - 1) % kRows[page];
        else if (dir == 4)
            row = (row + 1) % kRows[page];
        const int32_t side = dir == 2 ? 1 : dir == 6 ? -1 : 0;
        take_it |= clicked;
        if (page == PAUSE_MENU) {
            if (take_it) {
                if (!row)
                    break;
                page = row;
                row = 0;
            }
        } else if (page == PAUSE_CONTROLS) {
            if (take_it) {
                page = PAUSE_MENU;
                row = 1;
            }
        } else if (row == 3) {
            if (take_it) {
                page = PAUSE_MENU;
                row = 2;
            }
        } else if (row == 0) {
            const int32_t was = o->vol_master;
            if (clicked)                /* (a click on the bar: to there) */
                o->vol_master = MenuMouse_BarAt(s_box[0][0] + 108, 80);
            else if (side)
                o->vol_master += side * 10;
            o->vol_master = o->vol_master < 0 ? 0 : o->vol_master > 100 ? 100 : o->vol_master;
            if (o->vol_master != was)
                SettingsMenus_VolumesApply();
        } else if (take_it || side) {
            if (row == 1) {
                if (o->vol_chants > 0) {
                    s_crowdWas = o->vol_chants;
                    o->vol_chants = 0;
                } else
                    o->vol_chants = s_crowdWas;
            } else if (DosSound_CommentaryState() >= 0) {
                const int32_t on = !(DosSound_CommentaryState() > 0 && o->vol_commentary > 0);
                if (on && o->vol_commentary <= 0)
                    o->vol_commentary = 100;
                o->commentary = DosSound_CommentaryNow(on);
            }
            SettingsMenus_VolumesApply();
        }
    }
    s_pause.ms = 0;
    do {                                /* (the button that chose RESUME, let go: no kick) */
        Platform_KeepFrameFresh();
        Platform_VBlank();
        MenuCheckControls();
    } while (_fire && _quitToDos == 0);
    return 1;
}

/* ---- the hooks ---- */

static int32_t tv_sprite(const Sprite *s, const SpriteGraphics *gfx, int16_t *x, int16_t *y)
{
    (void)gfx;
    if (!ModApi_InMatch() || ModApi_InReplay())
        return 0;
    const Sprite *const bar[] = {
        &_resultOnHalftimeSprite, &_resultAfterTheGameSprite, &_team1NameSprite, &_team2NameSprite, &_dashSprite,
        &_team1GoalsDigit1Sprite, &_team1GoalsDigit2Sprite, &_team2GoalsDigit1Sprite, &_team2GoalsDigit2Sprite,
        &_team1TotalGoalsDigit1Sprite, &_team1TotalGoalsDigit2Sprite, &_team2TotalGoalsDigit1Sprite, &_team2TotalGoalsDigit2Sprite,
        &_gridUpperRowLeftSprite, &_gridUpperRowRightSprite, &_gridMiddleRowLeftSprite, &_gridMiddleRowRightSprite,
        &_gridBottomRowLeftSprite, &_gridBottomRowRightSprite, &_gridUpperRowExtraSprite, &_gridMiddleRowExtraSprite, &_gridBottomRowExtraSprite,
    };
    for (uint32_t i = 0; i < sizeof bar / sizeof bar[0]; i++)
        if (s == bar[i])
            return 1;
    if ((s >= _team1ScorerSprite && s < _team1ScorerSprite + 8) || (s >= _team2ScorerSprite && s < _team2ScorerSprite + 8))
        return 1;
    if (corner() != NONE && !ModApi_HudHidden(MODHUD_SCOREBOARD)) {
        const int32_t kind = ModApi_SpriteKind(s);
        if (kind == MODSPRITE_CLOCK)
            return 1;
        if (kind == MODSPRITE_PLAYER_NAME && corner() == TOP_LEFT) {    /* (under the score) */
            extern int _gDosView;
            *y = (int16_t)(*y + 17 + (_gDosView ? 14 : 0) + (Stoppage_ClockPlus() > 0 ? 7 : 0));      /* (and its added time) */
        }
    }
    if (ModApi_SpriteKind(s) == MODSPRITE_PLAYER_NAME && name_whose(s->imageIndex)) {
        s_name.up = 1;
        s_name.x = *x;
        s_name.y = *y;
        return 1;
    }
    return 0;
}

static void tv_drawn(void)
{
    int32_t left, right;
    if (!ModApi_InMatch() || ModApi_InReplay()) {
        s_hud.ms = 0;
        return;
    }
    if (!layer_begin(&s_hud))
        return;
    Rgb col[2];
    ModApi_HudBox(&left, &right);
    if (right <= left || right > s_hud.w) {
        left = 0;
        right = s_hud.w;
    }
    side_colours(col);
    const int32_t up = bar_up();
    if (up)
        bar_draw(left, right, col);
    if (s_caption[0])
        caption_draw(left, right, col);
    s_caption[0] = 0;
    if (s_notice[1][0])
        notice_draw(left, right);
    s_notice[1][0] = 0;
    if (s_name.up)
        name_draw(left, right, col);
    s_name.up = 0;
    if (!ModApi_HudHidden(MODHUD_SCOREBOARD) && !(up && (corner() == BOTTOM_LEFT || corner() == BOTTOM_RIGHT)))
        score_draw(left, right, col);
}

static void tv_kept(void)
{
    if (s_hud.ms)
        s_hud.ms = Platform_NowMs();
    if (s_bench.ms && Platform_NowMs() - s_bench.ms <= 100)
        s_bench.ms = Platform_NowMs();
}

static void layer_present(Layer *l)
{
    if (!l->ms || Platform_NowMs() - l->ms > 100 || (!l->px && !l->hd))
        return;
    if (l->hd) {
        HdTv_Show(&l->list);
        return;
    }
    if (!l->tex || l->tw != l->w || l->th != l->h) {
        if (l->tex)
            Gfx_DestroyTexture(l->tex);
        l->tex = Gfx_CreateTexture(l->w, l->h, 0);
        l->tw = l->w;
        l->th = l->h;
        l->fresh = 1;
        if (!l->tex)
            return;
    }
    if (l->fresh)
        Gfx_UpdateTexture(l->tex, l->px, l->w * 4);
    l->fresh = 0;
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    const SDL_FRect dst = { 0, 0, (float)l->w, (float)l->h };
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    Gfx_DrawTexture(l->tex, NULL, &dst);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

static void tv_present(void)
{
    if (!ModApi_InMatch() || ModApi_InReplay() || light(pal(2)) < 200)      /* (the picture still fading in) */
        return;
    layer_present(&s_hud);
    layer_present(&s_stats);
    layer_present(&s_bench);
    layer_present(&s_pause);
}

const ModDef ModDef_tvgraphics = {
    .slug = SLUG,
    .spriteDraw = tv_sprite,
    .matchDrawn = tv_drawn,
    .frameKept  = tv_kept,
    .frameUnder = tv_present,
};

#endif /* SWOS_SDL_BUILD */
