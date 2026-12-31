/*
 * mod_crowd.c -- Living Crowd (SuperSWOS, bin/mods/livingcrowd): the supporters follow the match. Copyright (C) 2026
 * Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * They get to their feet as the ball nears the goal at their end and at a near miss; a goal has the end of those who
 * scored leaping and bouncing, out from where it went in, and then sitting down a few at a time, while the other end does
 * not stir. A derby or a cup final: more of them, higher and for longer. Nobody stands in front of the home team's name.
 *
 * The game's own crowd is pairs of tiles, seated and standing; a leap is the standing one moved up, a man or so at a time,
 * with trousers drawn where there was only shirt. Only what is seen: which tile is drawn in a cell of the stands. Its clock
 * is real time and its chances are sums on the cell's number (never Rand()), so a match plays the same with the mod off.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "dos_graphics.h"
#include "dos_mode.h"
#include "game_types.h"
#include "super_stand.h"
#include "team_colors.h"

#include <math.h>
#include <string.h>

#define SLUG "livingcrowd"
enum { COLS = 42, TOP_ROWS = 4, BOTTOM_ROW = 51, CELLS = 2310, STANDS = 8 * COLS, FANS = 24, TRAINING = 5,
       BALL_FIRST = 1065, BALL_LAST = 1068 };

extern uint8_t  _pitchChunkyBuffer[];
extern uint8_t  _paletteIndices[];       /* the ground's colours: its look changes them */
extern uint16_t _fansSidesSwapped, _gameStatePl, _pitchNumberAndType, _pitchType, _gamePalette[];
extern TeamGame _topTeamInGame, _bottomTeamInGame;
extern int32_t  Mods_IsOn(const char *id);
extern int32_t  ModMatch_Quiet(void);
extern int32_t  DerbyDays_Size(void);
extern int32_t  BigMatches_Final(void);

typedef struct { float up; uint32_t glad, sad, gasp; float gaspUp; int32_t gaspFor, column; } End;
static End      s_live[2], s_shown[2];  /* the top stand, the bottom: the match's, and an instant replay's */
static uint32_t s_clock = 1, s_ticks;   /* ms of the match shown (it stops when the match does) */
static int32_t  s_clothMade;            /* the trousers of this match (below) */
static int32_t  s_party;                /* an end that goes on till the match is left: 1 the top, 2 the bottom */
static int32_t  s_final, s_lastGlad;    /* the end of those who scored last */
static int32_t  s_replayBall, s_ballX, s_ballY, s_replayGoal;

static int32_t mod_on(void) { return Mods_IsOn(SLUG); }

/* 0 an ordinary match, 1 a derby, 2 a great one or a final. */
static int32_t occasion(void) { const int32_t d = DerbyDays_Size(); return s_final || d >= 2 ? 2 : d; }

/* Whose supporters an end has: 0 the top team, 1 the bottom (animated_patterns.c). */
static int32_t side_of_end(int32_t bottomEnd) { return bottomEnd ? (_fansSidesSwapped ? 1 : 0) : (_fansSidesSwapped ? 0 : 1); }

static uint32_t mix(uint32_t h)
{
    h *= 2654435761u;
    h ^= h >> 15;
    h *= 0x5bd1e995u;
    return h ^ h >> 13;
}

/* ---- what they have seen ---- */

static void goal(End *ends, int32_t gladEnd, int32_t column)
{
    for (int32_t i = 0; i < 2; i++) {
        ends[i].glad = i == gladEnd ? s_clock : 0;
        ends[i].sad = i == gladEnd ? 0 : s_clock;
        ends[i].gasp = 0;
        ends[i].column = column;
    }
}

static void gasp(End *e, float up, int32_t ms)
{
    e->gasp = s_clock;
    e->gaspUp = up;
    e->gaspFor = ms;
}

/* A near miss, the woodwork, a save (sfx_crowd.c, ball_physics.c: where the crowd is heard). */
void LivingCrowd_Gasp(void)
{
    ModBall b;
    if (!mod_on() || ModMatch_Quiet() || !ModApi_InMatch() || ModApi_InReplay() || !ModApi_Ball(&b))
        return;
    gasp(&s_live[b.y > 449], 0.85f, 900);
}

static void match_event(const ModMatchEvent *e)
{
    ModBall b;
    switch (e->kind) {
    case MODEVENT_GOAL: case MODEVENT_OWN_GOAL: case MODEVENT_PENALTY_GOAL:
        s_lastGlad = side_of_end(1) == e->team;
        goal(s_live, s_lastGlad, ModApi_Ball(&b) ? b.x / 16 : COLS / 2);
        break;
    case MODEVENT_PENALTY:
        for (int32_t i = 0; i < 2; i++)
            gasp(&s_live[i], side_of_end(i) == e->team ? 0.95f : 0.25f, 3500);
        break;
    default:
        break;
    }
}

/* (Pitch Invasion) The end whose team has won it all. */
void LivingCrowd_Party(int32_t bottomEnd)
{
    if (!mod_on())
        return;
    goal(s_live, bottomEnd, COLS / 2);
    s_party = bottomEnd + 1;
}

/* (Angry Fans) A defeat too many: the other end's are the glad ones. */
void LivingCrowd_Angry(int32_t bottomEnd)
{
    if (mod_on())
        goal(s_live, !bottomEnd, COLS / 2);
}

static void match_start(void)
{
    s_party = 0;
    memset(s_live, 0, sizeof s_live);
    memset(s_shown, 0, sizeof s_shown);
    s_final = BigMatches_Final();
    s_clothMade = 0;
}

/* A replay: they follow the ball it shows, and leap when it goes in. */
static void replay_begin(int32_t first, int32_t fresh)
{
    (void)fresh;
    if (first) {
        memset(s_shown, 0, sizeof s_shown);
        s_replayBall = s_replayGoal = 0;
        s_clothMade = 0;
    }
}

static void replay_sprite(uint16_t image, int16_t left, int16_t top)
{
    if (image < BALL_FIRST || image > BALL_LAST)
        return;
    s_replayBall = 1;
    s_ballX = left + 2;
    s_ballY = top + 2;
    /* (the goal just scored: a highlight watched later does not say whose it was) */
    if (!s_replayGoal && ModApi_InMatch() && s_live[s_lastGlad].glad && s_ballX > 300 && s_ballX < 372 && (s_ballY < 122 || s_ballY > 770)) {
        s_replayGoal = 1;
        goal(s_shown, s_lastGlad, s_ballX / 16);
    }
}

/* How many are on their feet: more as the ball nears their goal. */
static void follow(End *ends, int32_t inPlay, int32_t x, int32_t y, float dt)
{
    static const float kCalm[3] = { 0.03f, 0.13f, 0.24f }, kUp[3] = { 0.5f, 0.62f, 0.75f };
    const int32_t o = occasion();
    for (int32_t i = 0; i < 2; i++) {
        const float d = hypotf((float)(x - 336) * 0.8f, (float)(y - (i ? 769 : 129)));
        const float want = kCalm[o] + (inPlay && d < 210 ? kUp[o] * (1 - d / 210) : 0);
        ends[i].up += (want - ends[i].up) * (1 - expf(-dt * (want > ends[i].up ? 3.5f : 1.6f)));
    }
}

static void tick(void)
{
    const uint32_t now = ModApi_Ticks(), ms = now - s_ticks;
    if (!ms)
        return;
    s_ticks = now;
    const uint32_t step = ms > 100 ? 100 : ms;
    s_clock += step;
    if (ModApi_InReplay()) {
        if (s_replayBall)
            follow(s_shown, !s_replayGoal, s_ballX, s_ballY, (float)step / 1000);
        return;
    }
    ModBall b;
    if (ModApi_Ball(&b))
        follow(s_live, _gameStatePl == ST_GAME_IN_PROGRESS, b.x, b.y, (float)step / 1000);
}

/* ---- how they are drawn ---- */

enum { BLACK = 3, DUSK = 8 };

static uint8_t s_colours[256][3];        /* the match's palette, not faded */
static uint8_t s_cloth[8];              /* trousers: its nearest to these */


static int32_t apart(const uint8_t a[3], const uint8_t b[3])
{
    const int32_t r = a[0] - b[0], g = a[1] - b[1], l = a[2] - b[2];
    return r * r + g * g + l * l;
}

static void cloth_make(void)
{
    static const uint8_t kWant[5][3] = { { 48, 66, 116 }, { 66, 66, 74 }, { 150, 122, 88 }, { 108, 106, 110 }, { 104, 66, 34 } };
    static const uint8_t kShare[8] = { 0, 1, 0, 2, 1, 3, 0, 4 };        /* (jeans, black, tan, grey, brown) */
    uint8_t near[5];
    s_clothMade = 1;
    if (_gDosGraphics)
        DosGfx_BuildPalette(_pitchType, &s_colours[0][0]);
    else
        for (int32_t i = 0; i < 256; i++)
            for (int32_t k = 0; k < 3; k++)
                s_colours[i][k] = (uint8_t)((_gamePalette[i] >> (8 - 4 * k) & 15) * 17);
    for (int32_t w = 0; w < 5; w++) {
        int32_t best = 1 << 30;
        for (int32_t i = 1; i < 160; i++) {
            int32_t not = i >= 0x70 && i < 0x80;     /* (the replay's R) */
            for (int32_t g = 0; g < 9; g++)
                not |= _paletteIndices[g] == i;
            const int32_t d = apart(s_colours[i], kWant[w]);
            if (!not && d < best) {
                best = d;
                near[w] = (uint8_t)i;
            }
        }
    }
    for (int32_t i = 0; i < 8; i++)
        s_cloth[i] = near[kShare[i]];
}

/* A man's trousers: never his shirt's colour. */
static uint8_t trousers(uint32_t man, const uint8_t kit[2])
{
    for (uint32_t i = 0; i < 8; i++) {
        const uint8_t c = s_cloth[(man + i) & 7];
        if (apart(s_colours[c], s_colours[kit[0]]) > 5000 && apart(s_colours[c], s_colours[kit[1]]) > 5000)
            return c;
    }
    return BLACK;
}

/* The stand itself showing above the front row's heads (the name's strip, the rail): how many rows of the tile. */
static int32_t strip_rows(int32_t k) { return k >= 5 && k <= 8 ? 6 : k >= 13 && k <= 16 ? 4 : 0; }

/* The standing tile, its left and right halves `l` and `r` pixels off the ground. */
static const uint8_t *standing(int32_t cell, int32_t k, int32_t l, int32_t r)
{
    static uint8_t drawn[STANDS][256];
    const int32_t row = cell / COLS, bottom = row >= BOTTOM_ROW, front = row == TOP_ROWS - 1;
    const uint8_t *up = _pitchChunkyBuffer + (size_t)(k + 1) * 256, *seat = up - 256;
    if (!l && !r && !front)
        return up;
    const TeamGame *team = side_of_end(bottom) ? &_bottomTeamInGame : &_topTeamInGame;
    const uint8_t kit[2] = { (uint8_t)TeamColors_PartEntry(team, 0, (uint16_t)team->prShirtCol, 0),
                             (uint8_t)TeamColors_PartEntry(team, 1, (uint16_t)team->prStripesCol, 0) };
    const uint8_t dark = bottom ? DUSK : BLACK;
    const int32_t strip = strip_rows(k);
    uint8_t *to = drawn[(bottom ? row - BOTTOM_ROW + TOP_ROWS : row) * COLS + cell % COLS], leg[16];

    if (!s_clothMade)
        cloth_make();
    /* the legs, under each stretch of shirt at the tile's foot: a dark line between them */
    for (int32_t x = 0; x < 16;) {
        int32_t n = 0;
        while (x + n < 16 && (up[240 + x + n] == kit[0] || up[240 + x + n] == kit[1]))
            n++;
        if (!n) {
            leg[x++] = 0;
            continue;
        }
        memset(leg + x, trousers(mix((uint32_t)(cell * 16 + x)), kit), (size_t)n);
        if (n >= 3)
            leg[x + n / 2] = dark;
        x += n;
    }
    for (int32_t x = 0; x < 16; x++) {
        const int32_t lift = x < 8 ? l : r;
        for (int32_t y = 0; y < 16; y++) {
            const int32_t from = y + lift;
            uint8_t c = up[(from > 15 ? 15 : from) * 16 + x];
            if (from > 15)
                c = leg[x] ? leg[x] : dark;
            else if (from > 13 && leg[x] && (c == kit[0] || c == kit[1]))
                c = leg[x];
            if (lift && y < strip && ((from < strip && c == seat[from * 16 + x]) || c == dark || c == BLACK))
                c = seat[y * 16 + x];           /* (the strip stays where it is) */
            to[y * 16 + x] = c;
        }
    }
    return to;
}

static const uint8_t *crowd_tile(int32_t cell, const uint8_t *tile)
{
    const int32_t row = cell / COLS, col = cell % COLS, bottom = row >= BOTTOM_ROW;
    if (!tile || cell < 0 || cell >= CELLS || (row >= TOP_ROWS && !bottom) || tile < _pitchChunkyBuffer)
        return tile;
    ptrdiff_t k = (tile - _pitchChunkyBuffer) / 256;
    if (k < 1 || k > FANS || (k >= 9 && k <= 12))   /* (9 to 12: the stairs) */
        return tile;
    k = ((k - 1) & ~1) + 1;
    const uint8_t *seated = _pitchChunkyBuffer + k * 256;
    int32_t from, to;
    if (SuperStand_Rows(&from, &to) && row * 16 < to && row * 16 + 16 > from)
        return seated;                  /* (nobody stands up in front of the name) */

    const End *e = &(ModApi_InReplay() ? s_shown : s_live)[bottom];
    const int32_t o = occasion(), party = s_party && !ModApi_InReplay();
    const uint32_t h = mix((uint32_t)cell * 7919u + 11);
    const float who = (float)(h & 1023) / 1024;
    if (e->glad) {
        static const float kFor[3] = { 4, 5.5f, 7 }, kDown[3] = { 5, 7, 9 }, kHigh[3] = { 3.6f, 4.1f, 4.6f };
        const int32_t rows = bottom ? row - BOTTOM_ROW : TOP_ROWS - 1 - row;
        const float s = (float)(s_clock - e->glad) / 1000 - fabsf((float)(col - e->column)) * 0.022f - (float)rows * 0.05f;
        if (s < 0)
            return who < e->up ? standing(cell, (int32_t)k, 0, 0) : seated;
        if (s < 0.35f) {                /* all of them at once, out from where it went in */
            const int32_t up = (int32_t)(4.5f * sinf(s / 0.35f * 3.14159f));
            return standing(cell, (int32_t)k, up, up);
        }
        if (s < kFor[o] || party) {              /* bouncing, each in his own time; tiring at the end */
            int32_t up[2];
            const float left = kFor[o] - s, puff = left < 1.5f && !party ? left / 1.5f : 1;
            for (int32_t i = 0; i < 2; i++) {
                const uint32_t m = mix((uint32_t)(cell * 2 + i) * 977u + 5);
                const float beat = 0.36f + 0.10f * (float)(m & 255) / 255;
                const float p = fmodf(s + (float)(m >> 8 & 255) / 255 * 0.45f, beat) / beat;
                up[i] = (int32_t)(((m >> 16 & 7) == 0 ? 1.4f : kHigh[o]) * 4 * p * (1 - p) * puff);
            }
            return up[0] + up[1] >= 2 ? standing(cell, (int32_t)k, up[0], up[1]) : seated;
        }
        const float left = 1 - (s - kFor[o]) / kDown[o];
        if (left > 0)                   /* down again, a few at a time */
            return who < 0.75f * left + 0.03f ? standing(cell, (int32_t)k, 0, 0) : seated;
    }
    if (e->sad && (party || s_clock - e->sad < 7000))
        return seated;                  /* the other end: not a man up */
    float up = e->up;
    if (e->gasp && s_clock - e->gasp < (uint32_t)e->gaspFor + 1400) {
        const float over = (float)(int32_t)(s_clock - e->gasp - (uint32_t)e->gaspFor) / 1400;
        const float g = e->gaspUp * (over > 0 ? 1 - over : 1);
        up = g > up ? g : up;
    }
    const uint32_t mood = mix((uint32_t)cell + (s_clock + (h >> 20)) / 1500u * 131u);   /* (now and then one changes his mind) */
    return who * 0.85f + 0.15f * (float)(mood & 255) / 256 < up ? standing(cell, (int32_t)k, 0, 0) : seated;
}

/* ---- the crowd in HD (hd_crowd.c): the same moods, a man at a time ---- */

void LivingCrowd_Tick(void)
{
    if (mod_on())
        tick();
}

/* What a man does: 0 sits, 1 stands, 2 his arms are up; how high he is off the ground. -1: this mod is off. */
int32_t LivingCrowd_Fan(int32_t bottomEnd, int32_t col, int32_t rows, uint32_t h, float *lift)
{
    if (!mod_on())
        return -1;
    const End *e = &(ModApi_InReplay() ? s_shown : s_live)[bottomEnd != 0];
    const int32_t o = occasion(), party = s_party && !ModApi_InReplay();
    const float who = (float)(h & 1023) / 1024, other = (float)(h >> 10 & 1023) / 1024;
    if (e->glad) {
        static const float kFor[3] = { 4, 5.5f, 7 }, kDown[3] = { 5, 7, 9 }, kHigh[3] = { 3.6f, 4.1f, 4.6f };
        const float s = (float)(s_clock - e->glad) / 1000 - fabsf((float)(col - e->column)) * 0.022f - (float)rows * 0.03f - other * 0.12f;
        if (s < 0)
            return who < e->up;
        if (s < 0.35f) {
            *lift = 4.5f * sinf(s / 0.35f * 3.14159f);
            return 2;
        }
        if (s < kFor[o] || party) {
            const float left = kFor[o] - s, puff = left < 1.5f && !party ? left / 1.5f : 1, beat = 0.36f + 0.10f * other;
            const float p = fmodf(s + who * 0.45f, beat) / beat;
            *lift = ((h >> 20 & 7) == 0 ? 1.4f : kHigh[o]) * 4 * p * (1 - p) * puff;
            return (h >> 23 & 3) == 0 ? 1 : 2;
        }
        const float left = 1 - (s - kFor[o]) / kDown[o];
        if (left > 0)
            return who < 0.75f * left + 0.03f ? 1 + (other < 0.3f * left) : 0;
    }
    if (e->sad && (party || s_clock - e->sad < 7000))
        return 0;
    float up = e->up;
    if (e->gasp && s_clock - e->gasp < (uint32_t)e->gaspFor + 1400) {
        const float over = (float)(int32_t)(s_clock - e->gasp - (uint32_t)e->gaspFor) / 1400;
        const float g = e->gaspUp * (over > 0 ? 1 - over : 1);
        up = g > up ? g : up;
    }
    /* (a few are up with a scarf or their arms in the air whatever happens; each for some seconds) */
    const uint32_t song = mix(h + (s_clock + (h >> 18)) / 5200u * 577u), mood = mix(h + (s_clock + (h >> 20)) / 1500u * 131u);
    if ((song & 1023) < 80u + (uint32_t)(up * 110))
        return 2;
    return who * 0.85f + 0.15f * (float)(mood & 255) / 256 < up;
}

static ModPitchTileFn pitch_tiles(void)
{
    extern int32_t PitchMap_Drawn(void);
    if (!mod_on() || !(ModApi_InMatch() || ModApi_InReplay()) || _pitchNumberAndType >> 8 == TRAINING || ModHooks_PitchBare() ||
        PitchMap_Drawn())
        return NULL;                    /* (no stand there, or a map's own) */
    tick();
    return crowd_tile;
}

const ModDef ModDef_livingcrowd = {
    .slug = SLUG,
    .pitchTiles = pitch_tiles,
    .matchStart = match_start,
    .matchEvent = match_event,
    .replayFrameBegin = replay_begin,
    .replaySprite = replay_sprite,
};

#else
typedef int mod_crowd_is_empty;
#endif
