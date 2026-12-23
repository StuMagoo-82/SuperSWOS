/*
 * mod_prices.c -- Period Prices (SuperSWOS, bin/mods/periodprices): each world's money shown as it was in its own time.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The game counts in 1996's money, and goes on doing so: every sum, save and decision is the same with it on or off.
 * What is written on the screens goes through Money_Period (string_utils.c), which asks whether this mod is on: Int2Pounds
 * (balances, bids, the statements), a player's value (teams.c) and the living career's own (living_career.c money()).
 */
#include "mod_hooks.h"

#ifdef SWOS_SDL_BUILD
#include "mod_api.h"
const ModDef ModDef_periodprices = { .slug = "periodprices" };
#endif
