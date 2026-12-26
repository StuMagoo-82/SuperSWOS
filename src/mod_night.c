/*
 * mod_night.c -- Night Matches (SuperSWOS, bin/mods/nightmatches): a career's European ties, cup replays and league cup
 * matches are played under the lights. Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The pitch and the stands go dark, with a little moonlight blue in them, and six pools of light come in from the
 * corners and the halfway line where the floodlights would stand (they are not drawn). The players, the ball, the referee and everything
 * written on the screen stay as bright as by day; the players' shadows go dark with the grass under them.
 *
 * How: the frame is 8 bits a pixel. When a frame's sprites are about to be drawn, its pitch is kept (with the camera);
 * when the frame is shown, every pixel that is still the pitch's -- or the pitch's own colour in the sprites' shadow --
 * is painted over in its night colour (the grass a cool, darker green, as the mock-up Stuart chose) times the light of
 * its place, in a fine grain of the pitch's own; every other pixel is left as it is. The light belongs to the pitch,
 * not the screen, so it moves with the pitch as the camera does and never shimmers. The crowd and the boards are
 * drawn over the pitch, animated: they take the night whatever they are.
 *
 * Which matches (the "when" setting): a career's European ties (slot 3, and any continental cup), its league cup (slot
 * 2) and any cup's replay; the league and the main domestic cup by day. Or every match, friendlies too. Drawing only:
 * nothing here is seen by the match, and it draws no random numbers.
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "game_types.h"
#include "gfx.h"
#include "comp_identity.h"
#include "display.h"
#include "play_match_menu.h"
#include "super_pitches.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "nightmatches"

#define WORLD_W 672                     /* the pitch's whole map: 42 x 55 cells of 16 */
#define WORLD_H 880
#define LIGHT_STEP 2                    /* the light map's cell, in world pixels */
#define LW (WORLD_W / LIGHT_STEP)
#define LH (WORLD_H / LIGHT_STEP)
#define SNAPS 3
#define SHADOW_COLOUR 8                 /* what the sprites' shadows are drawn in */                         /* the frames the game draws in turn (two, a third for a replay's) */

extern uint16_t _gameType;
extern DIYCompetitionEx _diyCompetitionStart;
extern uint8_t *_currentCompetitionPtr, *_secondaryCompetitionPtr, *_tertiaryCompetitionPtr,
               *_quaternaryCompetitionPtr, *_diyCompetitionPtr;
extern const uint8_t *Platform_FrameShown(void);
extern uint8_t *Platform_HudLayerBuffer(void);

typedef struct {
    const uint8_t *frame;               /* the buffer it was kept from */
    uint8_t *pix;
    int16_t cx, cy;                     /* the camera then */
    int32_t w, h;
} Snap;

static int32_t s_pending, s_night;
static uint8_t s_light[LH][LW];          /* each place's light, x 180: 0.60 in the dark (108) .. 1.42 under a lamp (255) */
/* SuperSWOS Pitches' ground has mowing, mud and a lighter green, and the light above was lost in them (Stuart, 25 Dec 2026):
 * there the pools are brighter and the dark between them darker. x 140. */
static uint8_t s_own[LH][LW];
#define OWN_ONE 140.0f
static float s_nightPal[256][3];         /* each colour as night has it, before its light */
static int32_t s_lightMade;
static Snap s_snap[SNAPS];
static int32_t s_snapNext;
static uint8_t s_shade[256][256 / 8];    /* [pitch colour][drawn colour]: that colour in shadow */
static uint8_t s_pal[256][3];
static int32_t s_palKnown;
static uint32_t s_colours;               /* up by one when they are read again */
static uint8_t *s_rgba;
static int32_t s_rgbaW, s_rgbaH;
static GfxTexture *s_tex;
static int32_t s_texW, s_texH;

/* ---- which matches ---- */

static int32_t continental(uint8_t id)
{
    return id <= COMPID_uefaCup || id == COMPID_copaLibertadores || (id >= COMPID_uefaTieChampionsLeague && id <= COMPID_contiMain);
}

static int32_t tonight(void)
{
    const char *when = ModApi_Setting(SLUG, "when", "europe and cups");
    if (getenv("SWOS_NIGHT_TEST") || strcmp(when, "every match") == 0)
        return 1;
    if (_gameType != GAME_TYPE_CAREER)
        return 0;
    const uint16_t slot = *(const uint16_t *)&_diyCompetitionStart.base.compSlot;
    const uint8_t *const bySlot[5] = { _currentCompetitionPtr, _secondaryCompetitionPtr, _tertiaryCompetitionPtr,
                                       _quaternaryCompetitionPtr, _diyCompetitionPtr };
    const uint8_t *comp = slot < 5 ? bySlot[slot] : NULL;
    const int32_t cup = _diyCompetitionStart.base.competitionType == 1;
    const int32_t replay = cup && _diyCompetitionStart.bracketScratch.groupSectionFlag != 0;
    fprintf(stderr, "[night] slot %u comp %d type %d replay %d\n", (unsigned)slot, comp ? (int)comp_id(comp) : -1,
            (int)_diyCompetitionStart.base.competitionType, replay);
    const int32_t night = (comp && continental(comp_id(comp))) || slot == 3 || (slot == 2 && cup) || replay;
    if (night)
        fprintf(stderr, "[night] under the lights\n");
    return night;
}

extern uint32_t SuperPitches_Version(void);
int32_t Night_Now(void) { return s_night; }
static void light_make(void);
/* The light of a place on the pitch: about 0.5 in the dark, 1.8 under a lamp. */
float Night_LitAt(int32_t x, int32_t y)
{
    int32_t lx = x / LIGHT_STEP, ly = y / LIGHT_STEP;
    if (!s_lightMade)
        light_make();
    lx = lx < 0 ? 0 : lx >= LW ? LW - 1 : lx;
    ly = ly < 0 ? 0 : ly >= LH ? LH - 1 : ly;
    return (float)s_own[ly][lx] / 140.0f;
}

/* ---- the light ---- */

/* Four floodlights outside the corners: a bright pool near each, a wide soft glow, the dark between. */
static void light_make(void)
{
    /* Six: one beyond each corner flag, one each side at the halfway line -- Stuart's choice of the previews (option B,
     * 21 Dec 2026): the touchlines lit all along, the darkest grass between the boxes and the halfway line. */
    static const float at[6][2] = { { 76, 124 }, { 595, 124 }, { 76, 774 }, { 595, 774 }, { 60, 449 }, { 611, 449 } };
    for (int32_t y = 0; y < LH; y++)
        for (int32_t x = 0; x < LW; x++) {
            const float wx = (float)(x * LIGHT_STEP), wy = (float)(y * LIGHT_STEP);
            float lit = 0.60f, own = 0.46f;
            for (int32_t k = 0; k < 6; k++) {
                const float dx = wx - at[k][0], dy = wy - at[k][1], r2 = dx * dx + dy * dy;
                lit += 0.55f * expf(-r2 / (190.0f * 190.0f)) + 0.12f * expf(-r2 / (400.0f * 400.0f));
                own += 1.20f * expf(-r2 / (165.0f * 165.0f)) + 0.09f * expf(-r2 / (400.0f * 400.0f));
            }
            if (lit > 1.416f)
                lit = 1.416f;
            s_light[y][x] = (uint8_t)(lit * 180.0f + 0.5f);
            if (own > 1.35f)                        /* (no hard edge where a pool is full) */
                own = 1.35f + 0.45f * (1.0f - expf(-(own - 1.35f) / 0.45f));
            s_own[y][x] = (uint8_t)(own * OWN_ONE + 0.5f);
        }
    s_lightMade = 1;
}

/* A colour of our ground under a light: blue in the dark, whiter under a lamp. */
static void own_colour(const uint8_t rgb[3], float lit, float n[3])
{
    float t = (lit - 0.5f) / 1.0f;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    n[0] = rgb[0] * (0.56f + 0.16f * t);
    n[1] = rgb[1] * (0.69f + 0.04f * t);
    n[2] = rgb[2] * (1.02f - 0.12f * t);
}

/* (Big Matches' picture of the pitch) a colour of the pitch as tonight's lights have it there. */
void Night_Light(int32_t x, int32_t y, uint8_t rgb[3])
{
    float n[3];
    int32_t lx = x / LIGHT_STEP, ly = y / LIGHT_STEP;
    if (!s_lightMade)
        light_make();
    lx = lx < 0 ? 0 : lx >= LW ? LW - 1 : lx;
    ly = ly < 0 ? 0 : ly >= LH ? LH - 1 : ly;
    const float lit = (float)s_own[ly][lx] / OWN_ONE;
    if (rgb[0] > 200 && rgb[1] > 200 && rgb[2] > 200)
        n[0] = n[1] = n[2] = 235;
    else {
        own_colour(rgb, lit, n);
        for (int32_t i = 0; i < 3; i++)
            n[i] *= lit;
    }
    for (int32_t i = 0; i < 3; i++)
        rgb[i] = (uint8_t)(n[i] > 255 ? 255 : n[i]);
}

/* A colour as night has it, before its light (the mock-up's: grass a cool, darker green). */
static void night_colour(const uint8_t c[3], float n[3])
{
    const float cr = c[0], cg = c[1], cb = c[2];
    const int32_t yellow = cg > 170 && cr > cg * 0.8f && cb < cg * 0.3f;        /* (our boards', a shirt's in the stand: no grass) */
    if (cg >= cr && cb < cg * 0.5f && cg > 40 && !yellow) {       /* (each stripe as light against the others as by day) */
        const float y = (0.30f * cr + 0.59f * cg + 0.11f * cb) / 126.0f, k = y * sqrtf(y);
        n[0] = 0.75f * 34.0f * k + 0.25f * 0.62f * cr;     /* (a quarter of its own colour: a dry pitch stays a dry one) */
        n[1] = 0.75f * 112.0f * k + 0.25f * 0.66f * cg;
        n[2] = 0.75f * 66.0f * k + 0.25f * 0.78f * cb;
    } else {
        n[0] = cr * 0.62f;
        n[1] = cg * 0.66f;
        n[2] = cb * 0.78f;
    }
}

/* Which drawn colours are a pitch colour in shadow: the same colour, darker (every channel by about one factor). */
static void shade_make(void)
{
    for (int32_t i = 0; i < 256; i++)
        ModApi_PaletteColour((uint8_t)i, &s_pal[i][0], &s_pal[i][1], &s_pal[i][2]);
    memset(s_shade, 0, sizeof s_shade);
    for (int32_t a = 0; a < 256; a++) {
        const int32_t ar = s_pal[a][0], ag = s_pal[a][1], ab = s_pal[a][2], am = ar > ag ? (ar > ab ? ar : ab) : (ag > ab ? ag : ab);
        if (am < 24)
            continue;
        for (int32_t b = 0; b < 256; b++) {
            const int32_t br = s_pal[b][0], bg = s_pal[b][1], bb = s_pal[b][2], bm = br > bg ? (br > bb ? br : bb) : (bg > bb ? bg : bb);
            if (b == a || bm >= am || bm * 100 < am * 30)
                continue;
            const float k = (float)bm / (float)am;
            if (abs(br - (int32_t)(ar * k)) <= 14 && abs(bg - (int32_t)(ag * k)) <= 14 && abs(bb - (int32_t)(ab * k)) <= 14)
                s_shade[a][b >> 3] |= (uint8_t)(1 << (b & 7));
        }
    }
    for (int32_t a = 0; a < 256; a++)
        night_colour(s_pal[a], s_nightPal[a]);
    for (int32_t a = 0; a < 256; a++)                   /* (the game's shadows: colour 8 over whatever is under them) */
        s_shade[a][SHADOW_COLOUR >> 3] |= (uint8_t)(1 << (SHADOW_COLOUR & 7));
    s_palKnown = 1;
    s_colours++;
}

/* ---- the frames ---- */

static void match_over(void)
{
    s_night = s_pending = 0;
    s_palKnown = 0;
    for (int32_t i = 0; i < SNAPS; i++)
        s_snap[i].frame = NULL;
}

static void match_start(void)
{
    match_over();
    s_pending = 1;
    s_night = tonight();          /* (the competition's as it is at kick-off) */
}

/* A frame's pitch, before its sprites (live or a replay's). */
static void keep_pitch(void)
{
    int32_t stride, w, h;
    if (!s_night)
        return;
    uint8_t *fb = ModApi_Frame(&stride);
    if (!fb)
        return;
    ModApi_ScreenSize(&w, &h);
    Snap *s = NULL;
    for (int32_t i = 0; i < SNAPS && !s; i++)
        if (s_snap[i].frame == fb)
            s = &s_snap[i];
    if (!s) {
        s = &s_snap[s_snapNext];
        s_snapNext = (s_snapNext + 1) % SNAPS;
    }
    if (!s->pix || s->w != w || s->h != h) {
        free(s->pix);
        s->pix = (uint8_t *)malloc((size_t)w * (size_t)h);
        s->w = w;
        s->h = h;
        if (!s->pix) {
            s->frame = NULL;
            return;
        }
    }
    for (int32_t y = 0; y < h; y++)
        memcpy(s->pix + (size_t)y * (size_t)w, fb + (size_t)y * (size_t)stride, (size_t)w);
    s->frame = fb;
    ModApi_Camera(&s->cx, &s->cy);
}

static void replay_begin(int32_t first, int32_t fresh)
{
    (void)first;
    (void)fresh;
    keep_pitch();
}

/* The replay's spinning R, drawn into the frame at x, 14: it is the television's, not lit by the ground's lights. */
extern uint16_t _normalReplayRunning;
static int32_t s_markX = -99;
void Night_ReplayMark(int32_t x) { s_markX = x; }

/* This frame's ground is ours to paint, all of it (frame_under): the day's need not be. */
int32_t Night_Paints(const uint8_t *shown)
{
    if (!s_night || !s_lightMade || ModApi_InMenus() || (!ModApi_InMatch() && !ModApi_InReplay()))
        return 0;
    for (int32_t i = 0; i < SNAPS; i++)
        if (s_snap[i].frame == shown && s_snap[i].pix)
            return shown != NULL;
    return 0;
}

/* The shown frame: its pitch painted over as night has it. */
static void frame_under(void)
{
    if (s_pending && ModApi_InMatch()) {
        s_pending = 0;
        if (s_night && !s_lightMade)
            light_make();
    }
    if (!s_night)
        return;
    if (ModApi_InMenus()) {
        match_over();
        return;
    }
    if (!ModApi_InMatch() && !ModApi_InReplay())
        return;
    const uint8_t *shown = Platform_FrameShown();
    const Snap *s = NULL;
    for (int32_t i = 0; i < SNAPS && !s; i++)
        if (s_snap[i].frame == shown && s_snap[i].pix)
            s = &s_snap[i];
    if (!s || !shown)
        return;
    {   /* (the palette fades in at kick-off, and a replay's can differ: the shadows read again when it changes) */
        static uint32_t sig;
        uint32_t now = 0;
        for (int32_t i = 0; i < 256; i += 3) {
            uint8_t r, g, b;
            ModApi_PaletteColour((uint8_t)i, &r, &g, &b);
            now = now * 31u + (uint32_t)(r << 16 | g << 8 | b);
        }
        if (!s_palKnown || now != sig) {
            sig = now;
            shade_make();
        }
    }
    const int32_t w = s->w, h = s->h, stride = FRONTBUFFER_ROW_STRIDE_BYTES;
    if (!s_rgba || s_rgbaW != w || s_rgbaH != h) {
        free(s_rgba);
        s_rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
        s_rgbaW = w;
        s_rgbaH = h;
        if (!s_rgba)
            return;
    }
    /* Each place under its light, worked out once and kept: the lights do not move, and working them out for every pixel of
     * every frame made a night match slow (Stuart, 26 Dec 2026). A place's key: its colour's number and the turn it was
     * made in, a new one when the colours, the ground or the match change. */
    static uint16_t key[WORLD_H][WORLD_W];
    static uint8_t memo[WORLD_H][WORLD_W][3];
    static uint32_t ofGround, ofColours;
    static uint16_t turn;
    if (!turn || ofGround != SuperPitches_Version() || ofColours != s_colours) {
        ofGround = SuperPitches_Version();
        ofColours = s_colours;
        if (++turn > 255) {
            turn = 1;
            memset(key, 0, sizeof key);
        }
    }
    const int32_t replayMark = ModApi_InReplay() && _normalReplayRunning == 0;
    /* (an instant replay shows no names or numbers, and leaves the last ones in their layer: holes the shape of them) */
    const uint8_t *hud = replayMark ? NULL : Platform_HudLayerBuffer();
    for (int32_t y = 0; y < h; y++) {
        const uint8_t *f = shown + (size_t)y * (size_t)stride, *p = s->pix + (size_t)y * (size_t)w;
        const uint8_t *u = hud ? hud + (size_t)y * (size_t)w : NULL;
        uint8_t *o = s_rgba + (size_t)y * (size_t)w * 4;
        int32_t ly = (s->cy + y) / LIGHT_STEP;
        ly = ly < 0 ? 0 : ly >= LH ? LH - 1 : ly;
        for (int32_t x = 0; x < w; x++, o += 4) {
            const uint8_t b = f[x];
            const int32_t wx0 = s->cx + x, wy0 = s->cy + y;
            /* (the crowd, the boards and what stands among them -- drawn over the pitch, animated: the night's whatever they are) */
            const int32_t stands = wy0 < 96 || wy0 > 800 || wx0 < 66 || wx0 > 606;
            const int32_t mark = replayMark && y >= 12 && y < 44 && x >= s_markX - 2 && x < s_markX + 32 && b != p[x];
            const uint8_t a = stands && !mark ? b : p[x];
            const int32_t shadow = !mark && a != b && (s_shade[a][b >> 3] >> (b & 7) & 1);
            const int32_t kept = a == b && wx0 >= 0 && wy0 >= 0 && wx0 < WORLD_W && wy0 < WORLD_H;
            const uint16_t want = (uint16_t)(turn << 8 | a);
            if (kept && key[wy0][wx0] == want && !(u && u[x])) {
                const uint8_t *m = memo[wy0][wx0];
                o[0] = m[0];
                o[1] = m[1];
                o[2] = m[2];
                o[3] = 255;
            } else if ((a == b || shadow) && !(u && u[x])) {
                int32_t lx = (s->cx + x) / LIGHT_STEP;
                lx = lx < 0 ? 0 : lx >= LW ? LW - 1 : lx;
                static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
                const int32_t wx = s->cx + x, wy = s->cy + y;      /* (the grain the pitch's, as the mock-up's: 0.075 steps) */
                const float lit = floorf((float)s_light[ly][lx] * (1.0f / (180.0f * 0.075f)) + (float)bayer[wy & 3][wx & 3] * (1.0f / 16.0f)) * 0.075f;
                const uint8_t *c = s_pal[a];
                if (c[0] > 200 && c[1] > 200 && c[2] > 200 && !shadow && !stands && wx > 70 && wx < 602 && wy > 118 && wy < 780) {     /* (the lines: near white whatever the light) */
                    const float k = 0.82f + 0.18f * (lit < 1.1f ? lit : 1.1f) / 1.1f;
                    o[0] = (uint8_t)(250 * k);
                    o[1] = (uint8_t)(250 * k);
                    o[2] = (uint8_t)(245 * k);
                } else {
                    float k = shadow ? lit * 0.5f : stands ? lit * 0.72f : lit;   /* (the stands: in the dark behind the lights) */
                    const float *n = s_nightPal[a];
                    float own[3];
                    uint8_t rgb[3];
                    if (SuperPitches_At(a, wx, wy, rgb)) {      /* (SuperSWOS Pitches' ground: a little lighter than ours by day) */
                        const float mine = floorf((float)s_own[ly][lx] * (1.0f / (OWN_ONE * 0.03f)) + (float)bayer[wy & 3][wx & 3] * (1.0f / 16.0f)) * 0.03f;
                        k = shadow ? mine * 0.5f : mine;
                        if (!shadow) {                          /* (lit as the pitch is to the boards, then going) */
                            const int32_t across = wx < 55 ? 55 - wx : wx > 626 ? wx - 626 : 0, down = wy < 97 ? 97 - wy : wy > 799 ? wy - 799 : 0;
                            const int32_t past = across > down ? across : down;
                            k = mine * (1.0f - 0.28f * (float)(past < 14 ? past : 14) / 14.0f);
                        }
                        own_colour(rgb, mine, own);
                        n = own;
                    }
                    const float vr = n[0] * k, vg = n[1] * k, vb = n[2] * k;
                    o[0] = (uint8_t)(vr > 255 ? 255 : vr);
                    o[1] = (uint8_t)(vg > 255 ? 255 : vg);
                    o[2] = (uint8_t)(vb > 255 ? 255 : vb);
                }
                o[3] = 255;
                if (kept) {
                    uint8_t *m = memo[wy0][wx0];
                    m[0] = o[0];
                    m[1] = o[1];
                    m[2] = o[2];
                    key[wy0][wx0] = want;
                }
            } else if (u && u[x]) {
                o[0] = o[1] = o[2] = o[3] = 0;
            } else {                    /* (a sprite, as it is: left clear, the day's grass showed round its edges, scaled up) */
                uint8_t orange[3];
                const uint8_t *c = SuperPitches_BallAt(shown, x, y, b, orange) ? orange : s_pal[b];
                o[0] = c[0];
                o[1] = c[1];
                o[2] = c[2];
                o[3] = 255;
            }
        }
    }
    if (!s_tex || s_texW != w || s_texH != h) {
        if (s_tex)
            Gfx_DestroyTexture(s_tex);
        s_tex = Gfx_CreateTexture(w, h, 0);
        s_texW = w;
        s_texH = h;
        if (!s_tex)
            return;
    }
    Gfx_UpdateTexture(s_tex, s_rgba, w * 4);
    const GfxSpace space = Gfx_Space();
    const GfxBlend blend = Gfx_Blend();
    int sw, sh;
    Gfx_SetSpace(GFX_SPACE_PICTURE);
    Gfx_SpaceSize(&sw, &sh);
    const SDL_FRect dst = { 0, 0, (float)w, (float)h };
    Gfx_SetBlend(GFX_BLEND_ALPHA);
    Gfx_DrawTexture(s_tex, NULL, &dst);
    Gfx_SetBlend(blend);
    Gfx_SetSpace(space);
}

const ModDef ModDef_nightmatches = {
    .slug = SLUG,
    .matchStart = match_start,
    .spritesBegin = keep_pitch,
    .replayFrameBegin = replay_begin,
    .frameUnder = frame_under,
};

#endif /* SWOS_SDL_BUILD */
