/*
 * player_skin.c -- the right face for real players (include/player_skin.h).
 *
 * The 1984-85 world draws nearly everybody light with dark hair (John Barnes and Paul Gascoigne too), the other two have
 * a few wrong, and the stars to be that the Living Career adds took a compatriot's face by chance. The mod's
 * faces<world>.txt names them, a line each: name|nation|the face the data has, * for any|the right one[|his position].
 * The data's own face must be the one the line says, so a player whose looks were edited keeps his. With the mod off, or
 * online, everybody is as his record has him.
 */
#include "icons.h"
#include "player_skin.h"
#include "player_hair.h"
#include "game_types.h"

#ifdef SWOS_SDL_BUILD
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

typedef struct {
    uint32_t hash;
    char     name[23];
    uint8_t  nation, to;
    int8_t   from, position;            /* -1: any */
} Line;

static Line   *s_line;
static int32_t s_count, s_world = -1;   /* the world s_line is of */

static uint32_t name_hash(const char *s)
{
    uint32_t h = 2166136261u;
    for (int32_t i = 0; i < 22 && s[i]; i++)
        h = (h ^ (uint8_t)s[i]) * 16777619u;
    return h;
}

static void lines_read(int32_t world)
{
    const char *dir = ModApi_ModDir("livingcareer"), *of = World_Icons() ? "icons" : world == WORLD_8485 ? "8485" : world == WORLD_9697 ? "9697" : "2627";
    char path[1024];
    uint32_t len = 0;
    free(s_line);
    s_line = NULL;
    s_count = 0;
    s_world = world;
    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/faces%s.txt", dir, of);
    char *t = (char *)ModApi_ReadFile(path, &len);
    if (!t)
        return;
    int32_t room = 1;
    for (uint32_t i = 0; i < len; i++)
        room += t[i] == '\n';
    s_line = (Line *)calloc((size_t)room, sizeof *s_line);
    for (uint32_t at = 0; s_line && at < len; at++) {
        char line[96], from[4];
        uint32_t k = 0;
        int nation, to, position = -1;
        for (; at < len && t[at] != '\n'; at++)
            if (k + 1 < sizeof line && t[at] != '\r')
                line[k++] = t[at];
        line[k] = 0;
        Line *l = &s_line[s_count];
        if (sscanf(line, "%22[^|]|%d|%3[^|]|%d|%d", l->name, &nation, from, &to, &position) < 4 || to < 0 || to > 3)
            continue;
        l->hash = name_hash(l->name);
        l->nation = (uint8_t)nation;
        l->from = from[0] == '*' ? -1 : (int8_t)(from[0] - '0');
        l->to = (uint8_t)to;
        l->position = (int8_t)position;
        s_count++;
    }
    free(t);
    fprintf(stderr, "[faces] %d players put right (%s)\n", (int)s_count, of);
}

uint16_t PlayerSkin_Face(const struct PlayerFile *pf)
{
    const uint16_t face = (uint16_t)((pf->positionAndFace & PF_FACE_MASK) >> 3);
    const int32_t world = (int32_t)World_Current();
    if (!Mods_IsOn("livingcareer") || NetplayLobby_IsOpen() || (world == WORLD_9697 && TeamDb_SeasonYear()))
        return face;
    if (PlayerHair_ByHand(pf))              /* (chosen in the team editor) */
        return face;
    if (PlayerHair_Brown(pf))
        return 2;
    if (world != s_world)
        lines_read(world);
    if (s_count == 0)
        return face;
    const uint32_t h = name_hash((const char *)pf->playerName);
    for (int32_t i = 0; i < s_count; i++) {
        const Line *l = &s_line[i];
        if (l->hash == h && l->nation == (uint8_t)pf->nationality && (l->from < 0 || l->from == face) &&
            (l->position < 0 || l->position == (pf->positionAndFace & PF_POSITION_MASK) >> 5) &&
            strncmp(l->name, (const char *)pf->playerName, 22) == 0)
            return l->to;
    }
    return face;
}
#else
uint16_t PlayerSkin_Face(const struct PlayerFile *pf) { return (uint16_t)((pf->positionAndFace & PF_FACE_MASK) >> 3); }
#endif
