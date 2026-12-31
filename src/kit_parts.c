/*
 * kit_parts.c -- the designs of a kit's shorts and socks (kit_parts.h): where they are kept, and whose a kit's are.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * Asked in turn: the team in the editor; the manager's own club (uniform_menu.c, in his save); a custom team; what EDIT WORLD
 * has (world_edit.c, in a career those it began with). A match's side in a kit chosen for it comes before them all. The game's
 * own custom teams go in a file of ours, one line a kit: its team's name, the kit, the parts.
 */
#include "kit_parts.h"

#include "kit_patterns.h"
#include "kit_variants.h"

#include <string.h>

#ifdef SWOS_SDL_BUILD
#include "mod_api.h"
#include "team_colors.h"
#include "uniform.h"
#include "world_edit.h"

#include <stdio.h>
#include <stdlib.h>

#define SLUG "newkits"
#define FILE_NAME "customparts.txt"

typedef struct { char name[18]; uint8_t key[KIT_KEY], kept; KitParts parts; } Entry;    /* (kept: in the file) */
enum { ENTRIES = 256 };
static Entry   s_entry[ENTRIES];
static int32_t s_entries, s_read;
static struct { int32_t on; char name[18]; uint8_t key[KIT_KEY]; KitParts parts; } s_match[2];
static struct { const TeamFile *team; KitParts now[2], was[2]; } s_edit;

extern const uint8_t *TeamColors_Worn(const TeamGame *team);

void KitParts_Key(uint8_t type, uint8_t stripes, uint8_t basic, uint8_t shorts, uint8_t socks, uint8_t key[KIT_KEY])
{
    key[0] = (uint8_t)(KitPattern_Base(type) | KitPattern_Ext(type) << 4);
    key[1] = KitColour_Normal(stripes);
    key[2] = key[0] ? KitColour_Normal(basic) : 0xFF;
    key[3] = KitColour_Normal(shorts);
    key[4] = KitColour_Normal(socks);
}

int32_t KitParts_Any(const KitParts *p) { return p->shorts || p->socks; }

void KitParts_Tidy(KitParts *p)
{
    p->shorts = p->shorts < PARTS_DESIGNS ? p->shorts : 0;
    p->socks = p->socks < PARTS_DESIGNS ? p->socks : 0;
    p->shorts2 = KitColour_Normal(p->shorts2);
    p->socks2 = KitColour_Normal(p->socks2);
}

static void name_of(const void *from, char out[18])
{
    memset(out, 0, 18);
    snprintf(out, 18, "%.17s", (const char *)from);
    for (int32_t n = (int32_t)strlen(out); n > 0 && out[n - 1] == ' '; )
        out[--n] = 0;
}

static void key_of(const TeamFile *t, int32_t second, uint8_t key[KIT_KEY])
{
    if (second)
        KitParts_Key(t->secShirtType, t->secStripesColor, t->secBasicColor, t->secShortsColor, t->secSocksColor, key);
    else
        KitParts_Key(t->prShirtType, t->prStripesColor, t->prBasicColor, t->prShortsColor, t->prSocksColor, key);
}

/* ---- the custom teams' ---- */

static void put(const char *name, const uint8_t key[KIT_KEY], const KitParts *p, int32_t kept)
{
    int32_t i = 0;
    while (i < s_entries && (strcmp(s_entry[i].name, name) != 0 || memcmp(s_entry[i].key, key, KIT_KEY) != 0))
        i++;
    if (i == ENTRIES)
        return;
    if (i == s_entries)
        s_entries++;
    memset(&s_entry[i], 0, sizeof s_entry[i]);
    memcpy(s_entry[i].name, name, 18);
    memcpy(s_entry[i].key, key, KIT_KEY);
    s_entry[i].parts = *p;
    s_entry[i].kept = (uint8_t)kept;
}

static void drop(const char *name)
{
    for (int32_t i = s_entries - 1; i >= 0; i--)
        if (strcmp(s_entry[i].name, name) == 0)
            s_entry[i] = s_entry[--s_entries];
}

static void file_read(void)
{
    if (s_read)
        return;
    s_read = 1;
    uint32_t len = 0;
    char *t = (char *)ModApi_LoadFile(SLUG, FILE_NAME, &len);
    for (uint32_t at = 0; t && at < len;) {
        char line[80], name[18] = { 0 };
        uint32_t n = 0;
        for (; at < len && t[at] != '\n'; at++)
            if (n + 1 < sizeof line && t[at] != '\r')
                line[n++] = t[at];
        at++;
        line[n] = 0;
        unsigned b[KIT_KEY + 4];
        if (n < 21 || line[18] != '|' || sscanf(line + 19, "%2x%2x%2x%2x%2x%2x%2x%2x%2x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &b[6], &b[7], &b[8]) != KIT_KEY + 4)
            continue;
        for (n = 0; n < 17; n++)                /* (a name, spaces after it) */
            name[n] = line[n];
        while (n > 0 && name[n - 1] == ' ')
            name[--n] = 0;
        uint8_t key[KIT_KEY];
        for (n = 0; n < KIT_KEY; n++)
            key[n] = (uint8_t)b[n];
        KitParts p = { (uint8_t)b[5], (uint8_t)b[6], (uint8_t)b[7], (uint8_t)b[8] };
        KitParts_Tidy(&p);
        put(name, key, &p, 1);
    }
    free(t);
}

static void file_write(void)
{
    static char t[ENTRIES * 48 + 2];
    int32_t n = 0;
    t[0] = 0;
    for (int32_t i = 0; i < s_entries; i++) {
        const Entry *e = &s_entry[i];
        if (e->kept && KitParts_Any(&e->parts))
            n += snprintf(t + n, sizeof t - (size_t)n, "%-18.17s|%02x%02x%02x%02x%02x%02x%02x%02x%02x\n", e->name, e->key[0], e->key[1], e->key[2], e->key[3], e->key[4],
                          e->parts.shorts, e->parts.shorts2, e->parts.socks, e->parts.socks2);
    }
    if (ModApi_SaveFile(SLUG, FILE_NAME, n ? t : "\n", n ? (uint32_t)n : 1) != 0)
        ModApi_ShowError("THE SHORTS AND SOCKS COULD NOT BE SAVED.");
}

void KitParts_Put(const TeamFile *team, int32_t second, const KitParts *p)
{
    char name[18];
    uint8_t key[KIT_KEY];
    file_read();
    name_of(team->teamName, name);
    key_of(team, second, key);
    put(name, key, p, 0);
}

void KitParts_Forget(const TeamFile *team)
{
    char name[18];
    name_of(team->teamName, name);
    drop(name);
}

/* ---- whose a kit's are ---- */

static void find(const char *name, const uint8_t key[KIT_KEY], KitParts *out)
{
    memset(out, 0, sizeof *out);
    if (Uniform_OwnParts(name, key, out))
        return;
    file_read();
    for (int32_t i = 0; i < s_entries; i++)
        if (strcmp(s_entry[i].name, name) == 0 && memcmp(s_entry[i].key, key, KIT_KEY) == 0) {
            *out = s_entry[i].parts;
            return;
        }
    if (!WorldEdit_Parts(name, key, out))
        NewKits_Parts(name, key, out);
}

void KitParts_Default(const TeamFile *team, int32_t second, KitParts *out)
{
    char name[18];
    uint8_t key[KIT_KEY];
    memset(out, 0, sizeof *out);
    name_of(team->teamName, name);
    key_of(team, second, key);
    NewKits_Parts(name, key, out);
}

void KitParts_Of(const TeamFile *team, int32_t second, KitParts *out)
{
    char name[18];
    uint8_t key[KIT_KEY];
    if (s_edit.team && team == s_edit.team) {
        *out = s_edit.now[second != 0];
        return;
    }
    name_of(team->teamName, name);
    key_of(team, second, key);
    find(name, key, out);
}

void KitParts_Match(int32_t side, const TeamFile *team, const KitLook *look)
{
    memset(&s_match[side], 0, sizeof s_match[side]);
    if (!look)
        return;
    s_match[side].on = 1;
    name_of(team->teamName, s_match[side].name);
    KitParts_Key(look->type, look->stripes, look->basic, look->shorts, look->socks, s_match[side].key);
    s_match[side].parts = look->parts;
}

void KitParts_Worn(const TeamGame *team, KitParts *out)
{
    const uint8_t *w = TeamColors_Worn(team);           /* type, stripes, basic, shorts, socks */
    char name[18];
    uint8_t key[KIT_KEY];
    memset(out, 0, sizeof *out);
    if (!w)
        return;
    name_of(team->teamName, name);
    KitParts_Key(w[0], w[1], w[2], w[3], w[4], key);
    for (int32_t i = 0; i < 2; i++)
        if (s_match[i].on && strcmp(s_match[i].name, name) == 0 && memcmp(s_match[i].key, key, KIT_KEY) == 0) {
            *out = s_match[i].parts;
            return;
        }
    find(name, key, out);
}

/* ---- the team editor ---- */

void KitParts_EditBegin(const TeamFile *edited)
{
    s_edit.team = NULL;
    KitParts_Of(edited, 0, &s_edit.was[0]);
    KitParts_Of(edited, 1, &s_edit.was[1]);
    memcpy(s_edit.now, s_edit.was, sizeof s_edit.now);
    s_edit.team = edited;
}
KitParts *KitParts_Edit(int32_t second) { return s_edit.team ? &s_edit.now[second != 0] : NULL; }
void KitParts_EditSet(const KitParts two[2]) { memcpy(s_edit.now, two, sizeof s_edit.now); }
void KitParts_EditUndo(void) { memcpy(s_edit.now, s_edit.was, sizeof s_edit.now); }
void KitParts_EditEnd(void) { s_edit.team = NULL; }

int32_t KitParts_EditOK(int32_t file)
{
    if (!s_edit.team)
        return 0;
    const TeamFile *t = s_edit.team;
    char name[18];
    uint8_t key[2][KIT_KEY];
    KitParts was[2];
    file_read();
    name_of(t->teamName, name);
    s_edit.team = NULL;                 /* (as others find them) */
    for (int32_t k = 0; k < 2; k++) {
        key_of(t, k, key[k]);
        find(name, key[k], &was[k]);
    }
    s_edit.team = t;
    const int32_t changed = memcmp(s_edit.now, s_edit.was, sizeof s_edit.now) != 0, moved = memcmp(was, s_edit.now, sizeof was) != 0;
    if (changed || moved) {
        drop(name);
        for (int32_t k = 1; k >= 0; k--)        /* (two kits alike: the first's) */
            put(name, key[k], &s_edit.now[k], file);
        if (file)
            file_write();
    }
    return changed;
}

#else
void    KitParts_Key(uint8_t type, uint8_t stripes, uint8_t basic, uint8_t shorts, uint8_t socks, uint8_t key[KIT_KEY]) { key[0] = type; key[1] = stripes; key[2] = basic; key[3] = shorts; key[4] = socks; }
int32_t KitParts_Any(const KitParts *p) { return p->shorts || p->socks; }
void    KitParts_Tidy(KitParts *p) { (void)p; }
void    KitParts_Of(const TeamFile *team, int32_t second, KitParts *out) { (void)team; (void)second; memset(out, 0, sizeof *out); }
void    KitParts_Worn(const TeamGame *team, KitParts *out) { (void)team; memset(out, 0, sizeof *out); }
#endif
