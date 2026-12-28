/*
 * mod_screenfx.c -- Screen FX (SuperSWOS, bin/mods/screenfx): the game on an old television. Copyright (C) 2026
 * Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * SCAN LINES alone are OpenSWOS's own (src/crt_effects.c, on either renderer), at three strengths. OLD TV, CURVED TV and
 * BLACK AND WHITE are one shader over the finished window (src/shaders/screenfx.glsl, the GPU presenter's); where there is
 * none (SDL's renderer: the phones', unless they ask for the other) they are what can be done without: the scan lines,
 * the darker edges and the round corners.
 *
 * Asked every frame, so that the MODS page's changes show as they are made. The picture only: nothing here is seen by
 * the match.
 */
#ifdef SWOS_SDL_BUILD

#include "mod_api.h"
#include "crt_effects.h"
#include "gpu_present.h"

#include <string.h>

#define SLUG "screenfx"

extern int32_t Mods_IsOn(const char *id);
extern int32_t Mods_IsRig(void);

enum { FX_NONE = -1, FX_LINES, FX_TV, FX_CURVED, FX_GREY, FX_KINDS };
static const struct { const char *name; GpuScreenFx fx; } kKind[FX_KINDS] = {
    { "scan lines",      { 0 } },
    { "old tv",          { 1, 0.0f,   0.064f, 0.55f, 0.0f, 0.35f, 1.12f, 0.0f } },
    { "curved tv",       { 1, 0.035f, 0.064f, 0.55f, 0.0f, 0.35f, 1.12f, 0.0f } },
    { "black and white", { 1, 0.0f,   0.083f, 0.70f, 0.0f, 0.12f, 0.0f,  0.07f } },
};
static const char *const kLines[3] = { "light", "medium", "strong" };
static const int   kAlone[3] = { 25, 45, 70 };             /* (percent: the lines and nothing else) */
static const float kTv[3] = { 0.20f, 0.32f, 0.50f };
static float s_bend;

/* A frame is about to be shown (platform_sdl.c, either presenter). */
void ScreenFx_Frame(void)
{
    static int32_t was = FX_NONE, wasLines, wasGpu;
    int32_t kind = FX_NONE, lines = 1;
    if (Mods_IsOn(SLUG) && !Mods_IsRig()) {
        const char *e = ModApi_Setting(SLUG, "effect", "old tv"), *l = ModApi_Setting(SLUG, "lines", "medium");
        kind = FX_TV;
        for (int32_t i = 0; i < FX_KINDS; i++)
            kind = strcmp(e, kKind[i].name) == 0 ? i : kind;
        for (int32_t i = 0; i < 3; i++)
            lines = strcmp(l, kLines[i]) == 0 ? i : lines;
    }
    const int32_t gpu = GpuPresent_ScreenFxWorks();
    if (kind == was && lines == wasLines && gpu == wasGpu)
        return;
    was = kind;
    wasLines = lines;
    wasGpu = gpu;
    s_bend = 0.0f;
    if (kind > FX_LINES && gpu) {
        GpuScreenFx fx = kKind[kind].fx;
        const CrtEffectsConfig none = { 0 };
        fx.lines = kTv[lines];
        s_bend = fx.bend;
        GpuPresent_SetScreenFx(&fx);
        CrtEffects_Override(&none);
        return;
    }
    GpuPresent_SetScreenFx(NULL);
    if (kind == FX_NONE) {
        CrtEffects_Override(NULL);      /* (the player's own settings) */
        return;
    }
    CrtEffectsConfig c = { CRT_MASK_SCANLINES, kAlone[lines], 0, 0 };
    if (kind != FX_LINES) {
        c.mask_strength = (int)(kTv[lines] * 100.0f + 0.5f);
        c.vignette = 45;
        c.corners = 45;
    }
    CrtEffects_Override(&c);
}

/* A point of the window, 0..1 over the picture: what is drawn there (the mouse on a bent screen). */
void ScreenFx_Point(float *x, float *y)
{
    const float cx = *x * 2.0f - 1.0f, cy = *y * 2.0f - 1.0f;
    *x = cx * (1.0f + s_bend * cy * cy) * 0.5f + 0.5f;
    *y = cy * (1.0f + s_bend * cx * cx) * 0.5f + 0.5f;
}

const ModDef ModDef_screenfx = { .slug = SLUG };

#endif /* SWOS_SDL_BUILD */
