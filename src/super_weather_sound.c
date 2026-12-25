/*
 * super_weather_sound.c -- SuperSWOS Weather's thunder, made here from noise as it is heard: there is no recording.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * What is wanted is set from the game's thread, a word each; the rest belongs to the audio thread.
 */
#ifdef SWOS_SDL_BUILD
#include "super_weather.h"

#include <SDL.h>
#include <math.h>
#include <string.h>

static SDL_atomic_t s_clap;     /* s_clap: a thunderclap to start, how near + 1 */

void WeatherSound_Thunder(int32_t near) { SDL_AtomicSet(&s_clap, near + 1); }

static float s_thunder, s_thunderNear;                  /* seconds into a clap, -1 none */
static int32_t s_rolling;

int32_t WeatherSound_Playing(void)
{
    return SDL_AtomicGet(&s_clap) || s_rolling;
}

static uint32_t s_rnd = 0x1234567u;
static float white(void)
{
    s_rnd ^= s_rnd << 13;
    s_rnd ^= s_rnd >> 17;
    s_rnd ^= s_rnd << 5;
    return (float)(int32_t)s_rnd * (1.0f / 2147483648.0f);
}

/* Thunder's loudness `t` seconds in: a crack when it is near, then rolls, each lower than the one before. */
static float roll(float t, float near)
{
    static const float at[5] = { 0.0f, 0.45f, 1.05f, 1.9f, 3.0f }, big[5] = { 1.0f, 0.75f, 0.85f, 0.5f, 0.35f };
    float v = 0;
    for (int32_t i = 0; i < 5; i++) {
        const float u = t - at[i], rise = 0.03f + (1 - near) * 0.35f;
        if (u > 0)
            v += big[i] * (u < rise ? u / rise : expf(-(u - rise) / 0.75f));
    }
    return v;
}

void WeatherSound_Render(int16_t *out, int32_t frames, int32_t rate, int32_t gain)
{
    static float th[3];
    const float dt = 1.0f / (float)rate, g = (float)gain / 256.0f * 32767.0f;
    const float kTh = 1 - expf(-6.2832f * 95 * dt), kThHigh = 1 - expf(-6.2832f * 900 * dt);
    const int32_t clap = SDL_AtomicSet(&s_clap, 0);
    if (clap) {
        s_thunder = 0;
        s_thunderNear = (float)(clap - 1) / 256.0f;
        s_rolling = 1;
    }
    for (int32_t i = 0; i < frames; i++) {
        float t = 0;
        if (s_rolling) {
            const float n = white();
            th[0] += (n - th[0]) * kTh;
            th[1] += (th[0] - th[1]) * kTh;
            th[2] += (n - th[2]) * kThHigh;
            const float crack = s_thunder < 0.5f ? s_thunderNear * expf(-s_thunder / 0.09f) * th[2] * 0.55f : 0;
            t = (roll(s_thunder, s_thunderNear) * th[1] * 5.2f + crack) * (0.24f + 0.30f * s_thunderNear);
            s_thunder += dt;
            if (s_thunder > 8)
                s_rolling = 0;
        }
        for (int32_t c = 0; c < 2; c++) {
            const float sum = (float)out[i * 2 + c] + t * g;
            out[i * 2 + c] = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
        }
    }
}
#else
typedef int super_weather_sound_is_empty;
#endif
