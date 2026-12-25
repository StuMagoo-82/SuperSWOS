/* super_weather.h -- SuperSWOS Weather's sound (src/super_weather_sound.c) and what it tells the other mods. SDL.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS. */
#ifndef SUPER_WEATHER_H
#define SUPER_WEATHER_H
#include <stdint.h>

/* A clap of thunder: how near, 0..256. */
void    WeatherSound_Thunder(int32_t near);
/* On the audio thread: mixed into `out`, 16-bit stereo; gain 256 full. */
int32_t WeatherSound_Playing(void);
void    WeatherSound_Render(int16_t *out, int32_t frames, int32_t rate, int32_t gain);
/* SuperSWOS Weather is on: the other weather mod leaves the sky to it. */
int32_t SuperWeather_On(void);
#endif
