/*
 * mod_superpitches.c -- SuperSWOS Pitches (bin/mods/superpitches): the seven grounds with a look of their own. Copyright
 * (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The game's seven grounds are one picture in seven sets of colours. Here each has its own (src/super_ground.c): snow
 * scraped to the boards, mud where they play, sand. Only what is seen: the ground, its bounce and its roll are the
 * match's as ever, and no random number is drawn.
 *
 * How: the frame is 8 bits a pixel. Its pitch is kept before the sprites go on, with the camera; when the frame is given its
 * colours to be shown, every pixel that is still the pitch's grass takes ours for its place in the world, so it scrolls with
 * the pitch, in a replay as well, and is scaled and filtered with the rest of the picture. The lines, the goals, the players
 * and the stands are left as they are. On a winter or a frosty pitch the ball is orange.
 *
 * The pitch is the home club's: its own mowing and bad places all season, worn the more the winter goes on and sown again in
 * the spring, better kept by a big club and in a later world. Its name is on the strip in the stand (src/super_stand.c).
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "display.h"
#include "dos_mode.h"
#include "game_types.h"
#include "gfx.h"
#include "mod_api.h"
#include "mods.h"
#include "super_ground.h"
#include "big_matches.h"
#include "super_pitches.h"
#include "super_stand.h"
#include "super_weather.h"
#include "world.h"
#include "comp_identity.h"
#include "diy_competition.h"
#include "menu_look.h"
#include "play_match_menu.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "superpitches"

extern uint16_t _pitchNumberAndType;
extern uint8_t  _paletteIndices[];
extern uint16_t _gamePalette[];
extern TeamFile *_gameTeam1, *_gameTeam2;
extern uint8_t  _hilFileBuffer[];               /* a replay's teams (its TeamGames from byte 8) when there is no match */
extern TeamGame _topTeamInGame, _bottomTeamInGame;
extern DIYCompetitionEx _diyCompetitionStart;
extern CompetitionSlotBuffer _primaryCompetitionBuf;
extern uint16_t _gameType;
extern uint8_t _gameName[], _gameRound[];
extern const uint8_t *TeamColors_Worn(const TeamGame *team);
extern int32_t Mods_IsRig(void);
extern const uint8_t *Platform_FrameShown(void);
extern int32_t ModApi_SpritePixels(int32_t index, const uint8_t **pix, int32_t *stride, int32_t *w, int32_t *h);
extern int32_t Mods_IsOn(const char *id);

enum { SNAPS = 3, SNAP_BYTES = 1024 * 280, SHADOW = 8, BALL_FIRST = 1065, BALL_LAST = 1068 };

typedef struct {
    const uint8_t *frame;                       /* the buffer it was kept from */
    int16_t cx, cy;                             /* the camera then */
    int32_t w, h;
    int32_t ball, bx, by;                       /* the ball's image and place on it, 0 none */
    uint8_t pix[SNAP_BYTES];
} Snap;
static Snap s_snap[SNAPS];
static int32_t s_snapNext;
static uint8_t s_tone[256];                     /* palette entry -> TONE_* */
static uint32_t s_made;                         /* what g_groundCover is of (0 nothing) */
static int32_t s_ground = -1;
static uint32_t s_version = 1;                  /* up by one whenever a place's colour may be another */
static int32_t s_kickOff;                       /* a match's first frame is to come */

/* ---- which match ---- */

extern int32_t Night_Paints(const uint8_t *shown);      /* (mod_night.c: it paints this frame's ground itself) */

static uint32_t name_sum(const int8_t *name)
{
    uint32_t h = 7;
    for (int32_t i = 0; i < 17 && name[i]; i++)
        h = h * 31 + (uint8_t)name[i];
    return h * 2654435761u;
}
/* (the same whichever team is on top) */
static uint32_t teams_sum(void)
{
    if (ModApi_InMatch() && _gameTeam1 && _gameTeam2)
        return name_sum((const int8_t *)_gameTeam1->teamName) + name_sum((const int8_t *)_gameTeam2->teamName);
    const uint8_t *t = _hilFileBuffer + 8 + offsetof(TeamGame, teamName);
    return name_sum((const int8_t *)t) + name_sum((const int8_t *)t + TEAMGAME_SIZE);
}
uint32_t SuperMatch_Key(void) { return teams_sum() * 31 + (uint32_t)ModApi_PitchType(); }

/* What a match's pitch and stand are of, besides its ground: found as it starts, kept for its replays. */
static GroundSeason s_season;
static StandSign    s_sign;
static void match_known(void);

/* The last matches, a line each, the newest last: "<key> <weather> <snows there> <worn> <sown> <cold> <mown> <whose> <the
 * sign's three colours> <its words, _ for a space>". (Before 1.0 beta 26 a line had the first three alone.) */
enum { KEPT = 64 };
typedef struct { uint32_t key; int32_t weather, snows; GroundSeason season; StandSign sign; } Kept;
static uint32_t packed(const uint8_t c[3]) { return (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]; }
static void unpacked(uint8_t c[3], uint32_t v) { c[0] = (uint8_t)(v >> 16); c[1] = (uint8_t)(v >> 8); c[2] = (uint8_t)v; }
static int32_t kept_read(Kept *k)
{
    int32_t n = 0;
    uint32_t size = 0;
    char *text = (char *)ModApi_LoadFile(SLUG, "last.txt", &size), *next;
    for (char *p = text; p && *p && n < KEPT; p = next) {
        unsigned key, club = 0, band = 0, ink = 0, star = 0;
        int weather, snows, worn = 0, sown = 0, cold = 0, cut = 0;
        char words[STAND_TEXT] = "";
        next = strchr(p, '\n');
        if (next)
            *next++ = 0;
        const int got = sscanf(p, "%x %d %d %d %d %d %d %x %x %x %x %47s", &key, &weather, &snows, &worn, &sown, &cold, &cut, &club, &band, &ink, &star, words);
        if (got < 3)
            break;
        Kept *o = &k[n++];
        memset(o, 0, sizeof *o);
        o->key = key;
        o->weather = weather;
        o->snows = snows;
        if (got >= 8 && cut >= 0)
            o->season = (GroundSeason){ 1, (float)worn / 100, (float)sown / 100, (float)cold / 100, cut, club };
        if (got == 12) {
            for (char *q = words; *q; q++)
                *q = *q == '_' ? ' ' : *q;
            memcpy(o->sign.text, words, sizeof words);
            unpacked(o->sign.band, band);
            unpacked(o->sign.ink, ink);
            unpacked(o->sign.star, star);
        }
    }
    free(text);
    return n;
}
void SuperMatch_Keep(int32_t weather)
{
    enum { LINE = 160 };
    static Kept k[KEPT + 1];
    int32_t at = 0;
    if (Mods_IsRig())
        return;
    match_known();
    char *text = (char *)malloc((KEPT + 1) * LINE);
    if (!text)
        return;
    int32_t n = kept_read(k);
    k[n++] = (Kept){ SuperMatch_Key(), weather, SuperPitches_SnowCountry(), s_season, s_sign };
    for (int32_t i = n > KEPT ? n - KEPT : 0; i < n; i++) {
        const GroundSeason *g = &k[i].season;
        const StandSign *s = &k[i].sign;
        char words[STAND_TEXT];
        for (int32_t j = 0; j < STAND_TEXT; j++)
            words[j] = s->text[j] == ' ' ? '_' : s->text[j];
        at += snprintf(text + at, LINE, "%08x %d %d %d %d %d %d %x %x %x %x %s\n", (unsigned)k[i].key, (int)k[i].weather, (int)k[i].snows,
                       (int)(g->wear * 100 + 0.5f), (int)(g->grow * 100 + 0.5f), (int)(g->cold * 100 + 0.5f), g->on ? (int)g->cut : -1, (unsigned)g->club,
                       (unsigned)packed(s->band), (unsigned)packed(s->ink), (unsigned)packed(s->star), words);
    }
    ModApi_SaveFile(SLUG, "last.txt", text, (uint32_t)at);
    free(text);
}
static const Kept *kept_now(void)
{
    static Kept k[KEPT];
    const uint32_t now = SuperMatch_Key();
    for (int32_t i = kept_read(k) - 1; i >= 0; i--)
        if (k[i].key == now)
            return &k[i];
    return NULL;
}
int32_t SuperMatch_Kept(int32_t *weather, int32_t *snows)
{
    const Kept *k = kept_now();
    if (!k)
        return 0;
    *weather = k->weather;
    *snows = k->snows;
    return 1;
}

/* ---- whose pitch, and how far its season has gone ---- */

/* From August (0) to the end of July: the worst after the new year, sown again in the spring. */
static float along(const float v[13], float month)
{
    month = month < 0 ? 0 : month > 11.99f ? 11.99f : month;
    const int32_t i = (int32_t)month;
    return v[i] + (v[i + 1] - v[i]) * (month - (float)i);
}
static int32_t national(const TeamFile *t) { return t->countryNumber >= 80 && t->countryNumber <= 85; }
static void season_known(void)
{
    static const float kWear[13] = { 0, 0.18f, 0.30f, 0.42f, 0.62f, 0.80f, 0.80f, 0.74f, 0.64f, 0.55f, 0.45f, 0.10f, 0 };
    static const float kGrow[13] = { 0, 0, 0, 0, 0, 0, 0, 0.25f, 0.60f, 0.90f, 1, 1, 0 };
    static const float kCold[13] = { 0, 0.15f, 0.35f, 0.60f, 0.85f, 1, 0.90f, 0.60f, 0.30f, 0.10f, 0, 0, 0 };
    const DIYCompetitionEx *c = &_diyCompetitionStart;
    const int32_t year = World_FirstYear() ? World_FirstYear() : 1996;
    int32_t level = 0;
    memset(&s_season, 0, sizeof s_season);
    if (!_gameTeam1 || !ModApi_SettingInt(SLUG, "wear", 1))
        return;
    const int32_t final = BigMatches_Final();
    const uint32_t club = name_sum(final ? (const int8_t *)_gameName : (const int8_t *)_gameTeam1->teamName) >> 7 & 0xFFFFFF;
    static const int8_t kCut[10] = { CUT_STRIPES, CUT_STRIPES, CUT_STRIPES, CUT_STRIPES, CUT_BANDS, CUT_BANDS, CUT_BANDS, CUT_CHECKS, CUT_CHECKS, CUT_RINGS };
    s_season.on = 1;
    s_season.club = club;
    s_season.cut = final ? CUT_CHECKS : kCut[club % (year < 1990 ? 7 : 10)];
    if (!_gameType) {                           /* (a friendly has no season) */
        const char *how = ModApi_Setting(SLUG, "friendlies", "light");
        s_season.wear = strcmp(how, "bare") == 0 ? 1.0f : strcmp(how, "worn") == 0 ? 0.62f : strcmp(how, "light") == 0 ? 0.28f : 0;
        s_season.cold = s_season.wear * 0.9f;
        return;
    }
    /* eighths of a month from January, a season's second year from 96; a league's own first and last month, where it has them */
    const DIYCompetition *league = _gameType == GAME_TYPE_CAREER ? (const DIYCompetition *)&_primaryCompetitionBuf : &c->base;
    const int32_t phase = c->base.viewRandomPhase % 96, first = league->startMonth, last = league->endMonth + (league->endMonth < first ? 96 : 0);
    const float calendar = (float)((phase + 96 - 56) % 96) / 8;
    float month = calendar;
    if (league->competitionType == 0 && first >= 0 && last - first >= 40 && last - first <= 88)
        month = (float)((phase + 96 - first % 96) % 96) * 9 / (float)(last - first);
    for (int32_t i = 0; i < 16; i++)
        level += (uint8_t)((const TeamFileEx *)_gameTeam1)->players[i].price;
    level /= 16;
    /* a big club's groundsman; and what the years have brought */
    float care = level <= 12 ? 1.25f : level < 20 ? 1.25f - (float)(level - 12) * 0.25f / 8 : level < 32 ? 1.0f - (float)(level - 20) * 0.525f / 12 : 0.475f;
    if (final)
        care = 0.475f;
    care *= year < 1990 ? 1.2f : year < 2010 ? 1.0f : 0.6f;
    const float w = along(kWear, month) * care;
    s_season.wear = w > 1 ? 1 : w;
    s_season.grow = along(kGrow, month);
    s_season.cold = along(kCold, calendar) * (SuperPitches_SnowCountry() ? 1.0f : 0.35f);
    fprintf(stderr, "[super pitches] %.16s: month %.1f of the season, level %d, worn %d, sown %d, cold %d, mown %d (phase %d, %d to %d)\n",
            (const char *)_gameTeam1->teamName, (double)month, (int)level, (int)(s_season.wear * 100), (int)(s_season.grow * 100), (int)(s_season.cold * 100),
            (int)s_season.cut, (int)phase, (int)first, (int)last);
}
static void sign_known(void)
{
    static const uint8_t kCharcoal[3] = { 26, 27, 32 }, kGold[3] = { 255, 214, 60 };
    const char *cup = (const char *)_gameName;
    memset(&s_sign, 0, sizeof s_sign);
    if (!_gameTeam1 || !ModApi_SettingInt(SLUG, "name", 1) || _pitchNumberAndType >> 8 == 5)
        return;
    const int32_t final = BigMatches_Final();
    if (final || (_gameType && national(_gameTeam1) && !strstr(cup, "QUAL"))) {     /* (nobody's home: the competition's own) */
        snprintf(s_sign.text, sizeof s_sign.text, final && !strstr(cup, "FINAL") ? "%.38s FINAL" : "%.44s", cup);
        SuperStand_Colours(&s_sign, kCharcoal, kGold);
        return;
    }
    const TeamGame *g = strncmp((const char *)_topTeamInGame.teamName, (const char *)_gameTeam1->teamName, 16) == 0 ? &_topTeamInGame : &_bottomTeamInGame;
    const uint8_t *kit = TeamColors_Worn(g);
    uint8_t shirt[2][3], other[3];
    if (!kit)
        return;
    MenuLook_SideColours(kit, kit, shirt);
    MenuLook_KitColour(kit[0] ? kit[2] : kit[3], other);
    snprintf(s_sign.text, sizeof s_sign.text, "%.17s", (const char *)_gameTeam1->teamName);
    SuperStand_Colours(&s_sign, shirt[0], other);
}
static int32_t s_known;                         /* this match's found */
static void match_known(void)
{
    if (s_known)
        return;
    s_known = 1;
    season_known();
    sign_known();
}

/* ---- which ground ---- */

static int32_t s_replaySnows = 1;               /* the place of a replay watched afterwards */

int32_t SuperPitches_SnowCountry(void)
{
    static const uint8_t kWarm[] = { CN_ALGERIA, CN_ARGENTINA, CN_AUSTRALIA, CN_BOLIVIA, CN_BRAZIL, CN_CHILE, CN_COLOMBIA, CN_CYPRUS,
        CN_ECUADOR, CN_EL_SALVADOR, CN_GHANA, CN_GREECE, CN_INDIA, CN_ISRAEL, CN_MALTA, CN_MEXICO, CN_NEW_ZEALAND, CN_PARAGUAY,
        CN_PERU, CN_PORTUGAL, CN_SOUTH_AFRICA, CN_SURINAM, CN_TAIWAN, CN_URUGUAY, CN_VENEZUELA, CN_AFRICA, CN_SOUTH_AMERICA, CN_OCEANIA };
    const TeamFile *t = _gameTeam1;
    if (!ModApi_InMatch() || !t)
        return s_replaySnows;
    const uint8_t c = World_FileCountry(t->countryNumber);
    for (uint32_t i = 0; i < sizeof kWarm; i++)
        if (c == kWarm[i])
            return 0;
    return 1;
}

static int32_t ground_now(void)
{
    static const char *const kLook[] = { "winter", "muddy", "wet", "soft", "normal", "dry", "hard" };
    if (!Mods_IsOn(SLUG) || Mods_IsOn("moon") || (_gDosGraphics && Mods_IsOn("pitchmaps")))
        return -1;                              /* (a pitch of another mod's) */
    const char *look = ModApi_Setting(SLUG, "look", "as played");
    for (int32_t i = 0; i < 7; i++)
        if (strcmp(look, kLook[i]) == 0)
            return i;
    const int32_t type = ModApi_PitchType();
    if (type < 0 || type > 6)
        return -1;
    return type == 0 && !SuperPitches_SnowCountry() ? GROUND_FROSTY : type;
}

int32_t SuperPitches_Ground(void) { return ground_now(); }

/* The ground's map, made again when it is another one (the same two teams' the same pitch, in a replay too). */
static void ground_ready(void)
{
    const int32_t before = s_ground;
    s_ground = ground_now();
    if (s_ground != before)
        s_version++;
    if (s_ground < 0)
        return;
    const uint32_t seed = teams_sum() >> 7;
    const int32_t boards = _pitchNumberAndType >> 8 != 5;       /* (none round the training pitch) */
    const uint32_t want = (seed & 0xFFFFFF) << 6 | (uint32_t)boards << 5 | (uint32_t)s_ground << 1 | 1;
    static GroundSeason made;
    if (want != s_made || memcmp(&made, &s_season, sizeof made) != 0) {
        static const uint8_t kTone[9] = { TONE_MID, TONE_DARK, TONE_LIGHT, TONE_LINE, TONE_BRIGHT, TONE_SHADE, TONE_SHADE2, TONE_MID, TONE_LINE2 };
        made = s_season;
        SuperGround_Season(&s_season);
        SuperGround_Make(s_ground, seed & 0xFFFFFF, boards);
        s_made = want;
        s_version++;
        memset(s_tone, 0, sizeof s_tone);
        for (int32_t i = 0; i < 9; i++)
            s_tone[_paletteIndices[i]] = kTone[i];
        if (_gDosGraphics) {                    /* (its pitches have the stand's shadow on them: a lighter one) */
            s_tone[_paletteIndices[5]] = TONE_SHADE2;
            s_tone[_paletteIndices[6]] = TONE_SHADE3;
        }
    }
}

/* ---- the frames ---- */

static Snap *snap_of(const uint8_t *frame)
{
    for (int32_t i = 0; i < SNAPS; i++)
        if (frame && s_snap[i].frame == frame)
            return &s_snap[i];
    return NULL;
}

static int32_t s_signed;                        /* the stand has its sign, or none */
/* A frame's pitch, before its sprites (live or a replay's). */
static void keep_pitch(void)
{
    int32_t stride, w, h;
    const uint8_t *fb = ModApi_Frame(&stride);
    if (s_kickOff && ModApi_InMatch()) {
        s_kickOff = 0;
        if (!SuperWeather_On())                 /* (else it keeps the match, with its weather) */
            SuperMatch_Keep(0);
    }
    if (ModApi_InMatch())
        match_known();
    ground_ready();
    if (!s_signed && s_ground >= 0) {           /* (the pitch is loaded and its crowd dressed) */
        s_signed = 1;
        s_version++;
        fprintf(stderr, "[super pitches] in the stand: %s\n", SuperStand_Make(&s_sign) ? s_sign.text : "nothing");
    }
    ModApi_ScreenSize(&w, &h);
    if (!fb || s_ground < 0 || (size_t)w * (size_t)h > SNAP_BYTES)
        return;
    Snap *s = snap_of(fb);
    if (!s) {
        s = &s_snap[s_snapNext];
        s_snapNext = (s_snapNext + 1) % SNAPS;
    }
    for (int32_t y = 0; y < h; y++)
        memcpy(s->pix + (size_t)y * (size_t)w, fb + (size_t)y * (size_t)stride, (size_t)w);
    s->w = w;
    s->h = h;
    s->ball = 0;
    ModApi_Camera(&s->cx, &s->cy);
    s->frame = fb;
}

static void match_start(void)
{
    s_kickOff = 1;
    s_known = s_signed = 0;
    for (int32_t i = 0; i < SNAPS; i++)
        s_snap[i].frame = NULL;
    s_ground = -1;
}

static void replay_begin(int32_t first, int32_t fresh)
{
    (void)fresh;
    if (first && !ModApi_InMatch()) {
        const Kept *k = kept_now();
        s_replaySnows = k ? k->snows : 1;
        s_season = k ? k->season : (GroundSeason){ 0 };
        s_sign = k ? k->sign : (StandSign){ "" };
        s_signed = 0;
    }
    keep_pitch();
}

static void ball_note(int32_t image, int32_t x, int32_t y)
{
    int32_t stride;
    Snap *s = snap_of(ModApi_Frame(&stride));
    if (s) {
        s->ball = image;
        s->bx = x;
        s->by = y;
    }
}

static int32_t sprite_draw(const Sprite *sprite, const SpriteGraphics *gfx, int16_t *x, int16_t *y)
{
    extern int _menu_draw_x_offset;
    (void)gfx;
    if (!ModApi_InReplay() && ModApi_SpriteKind(sprite) == MODSPRITE_BALL)
        ball_note(sprite->imageIndex, *x + _menu_draw_x_offset, *y);
    return 0;
}

static int32_t replay_draw(uint16_t image, int16_t left, int16_t top, int16_t screenX, int16_t screenY)
{
    (void)left;
    (void)top;
    if (image >= BALL_FIRST && image <= BALL_LAST)
        ball_note(image, screenX, screenY);
    return 0;
}

/* ---- the colours ---- */

/* How far the match's colours have faded in, of 256. */
static int32_t faded(void)
{
    uint8_t r, g, b;
    ModApi_PaletteColour(2, &r, &g, &b);        /* (white) */
    const int32_t full = (_gamePalette[2] >> 4 & 15) * 17;
    return full > 0 && g < full ? g * 256 / full : 256;
}

uint32_t SuperPitches_Version(void) { return s_version; }

/* The ground's colours, each worked out once: a match shows the same places frame after frame, and working them out for
 * every pixel of every frame was most of what a match's picture cost (26 Dec 2026). A place's key is its colour's number
 * and the version it was made in. */
static void ground_colour(uint8_t index, int32_t x, int32_t y, uint8_t rgb[3])
{
    static uint16_t key[GROUND_H][GROUND_W];
    static uint8_t memo[GROUND_H][GROUND_W][3];
    static uint32_t of;
    static uint16_t turn;
    if (x < 0 || y < 0 || x >= GROUND_W || y >= GROUND_H) {
        SuperGround_Colour(s_ground, s_tone[index], x, y, rgb);
        return;
    }
    if (of != s_version) {
        of = s_version;
        if (++turn > 255) {
            turn = 1;
            memset(key, 0, sizeof key);
        }
    }
    const uint16_t want = (uint16_t)(turn << 8 | index);
    uint8_t *m = memo[y][x];
    if (key[y][x] != want) {
        SuperGround_Colour(s_ground, s_tone[index], x, y, m);
        key[y][x] = want;
    }
    rgb[0] = m[0];
    rgb[1] = m[1];
    rgb[2] = m[2];
}

static int32_t colour_at(uint8_t index, int32_t x, int32_t y, int32_t fade, uint8_t rgb[3])
{
    if (s_tone[index])
        ground_colour(index, x, y, rgb);
    else if (!SuperStand_At(index, x, y, rgb))
        return 0;
    for (int32_t i = 0; i < 3 && fade < 256; i++)
        rgb[i] = (uint8_t)(rgb[i] * fade >> 8);
    return 1;
}

int32_t SuperPitches_At(uint8_t index, int32_t x, int32_t y, uint8_t rgb[3])
{
    static uint32_t when;
    static int32_t fade = 256;
    if (s_ground < 0)
        return 0;
    if (ModApi_Ticks() != when) {
        when = ModApi_Ticks();
        fade = faded();
    }
    return colour_at(index, x, y, fade, rgb);
}

int32_t SuperPitches_BallAt(const uint8_t *frame, int32_t x, int32_t y, uint8_t index, uint8_t rgb[3])
{
    const Snap *s = s_ground == GROUND_WINTER || s_ground == GROUND_FROSTY ? snap_of(frame) : NULL;
    const uint8_t *pix;
    int32_t stride, w, h;
    if (!s || !s->ball || x < s->bx || y < s->by || x >= s->bx + 16 || y >= s->by + 16 || !ModApi_SettingInt(SLUG, "orange", 1) ||
        !ModApi_SpritePixels(s->ball, &pix, &stride, &w, &h) || x >= s->bx + w || y >= s->by + h)
        return 0;
    const uint8_t v = pix[(y - s->by) * stride + x - s->bx];
    if (!v || v != index)
        return 0;
    const int32_t light = _gamePalette[v] >> 4 & 15, fade = faded();
    const uint8_t *c = light > 11 ? (const uint8_t[3]){ 255, 146, 36 } : light > 5 ? (const uint8_t[3]){ 230, 102, 16 } : (const uint8_t[3]){ 150, 58, 10 };
    for (int32_t i = 0; i < 3; i++)
        rgb[i] = (uint8_t)(c[i] * fade >> 8);
    return 1;
}

/* On snow the ball is orange (mod_hdsprites.c draws its own). */
int32_t SuperPitches_OrangeBall(void)
{
    return Mods_IsOn(SLUG) && (s_ground == GROUND_WINTER || s_ground == GROUND_FROSTY) && ModApi_SettingInt(SLUG, "orange", 1);
}

/* The shown frame given its colours (platform_sdl.c, an ARGB pixel each): the ground's put in. NULL asks whether there is any to do. */
static int32_t picture_colours(uint32_t *argb, int32_t pitch)
{
    const uint8_t *shown = Platform_FrameShown();
    const Snap *s = snap_of(shown);
    if (!s || s_ground < 0 || Night_Paints(shown) || ModApi_InMenus() || (!ModApi_InMatch() && !ModApi_InReplay()))
        return 0;
    if (!argb)
        return 1;
    const int32_t w = s->w, h = s->h, stride = FRONTBUFFER_ROW_STRIDE_BYTES, fade = faded();
    int32_t signTop, signEnd;
    if (!SuperStand_Rows(&signTop, &signEnd))
        signEnd = signTop;
    for (int32_t y = 0; y < h; y++) {
        const uint8_t *f = shown + (size_t)y * (size_t)stride, *p = s->pix + (size_t)y * (size_t)w;
        uint32_t *o = argb + (size_t)y * (size_t)pitch;
        for (int32_t x = 0; x < w; x++) {
            uint8_t c[3];
            const uint8_t a = p[x], b = f[x];
            if ((!s_tone[a] && (s->cy + y < signTop || s->cy + y >= signEnd)) || (a != b && b != SHADOW) || !colour_at(a, s->cx + x, s->cy + y, fade, c))
                continue;
            if (a != b)                         /* (a player's shadow on it) */
                for (int32_t i = 0; i < 3; i++)
                    c[i] = (uint8_t)(c[i] * 90 >> 8);
            o[x] = 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
        }
    }
    for (int32_t y = s->by; s->ball && y < s->by + 16 && y < h; y++)
        for (int32_t x = s->bx; x < s->bx + 16 && x < w; x++) {
            uint8_t c[3];
            if (x >= 0 && y >= 0 && SuperPitches_BallAt(shown, x, y, shown[(size_t)y * (size_t)stride + (size_t)x], c))
                argb[(size_t)y * (size_t)pitch + (size_t)x] = 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
        }
    return 1;
}

const ModDef ModDef_superpitches = {
    .slug = SLUG,
    .matchStart = match_start,
    .spritesBegin = keep_pitch,
    .spriteDraw = sprite_draw,
    .replayFrameBegin = replay_begin,
    .replaySpriteDraw = replay_draw,
    .pictureColours = picture_colours,
};

#endif /* SWOS_SDL_BUILD */
