/*
 * save_menu.c -- SuperSWOS's LOAD and SAVE screens, by Stu Magoo Games. GPL-3.0-or-later.
 *
 * The game's own (src/file_io.c) are a list of names. Here a career is shown with its club, its world, its season and when it was
 * saved, the newest first; competitions, tactics and replays have pages of their own, and there is no limit of 45 files. A save of
 * another world opens that world and is loaded there (the game starts again; a phone's at its next start). Saving over another save
 * asks first. A damaged or missing career has the copy its last save left in <saves>/backup (src/swos_io.c swos_file_write).
 * After every match of the career's club: an autosave, one for each world (OPTIONS, LEAGUES: CAREER AUTOSAVE).
 *
 * The menu is JSON only (openswos/saveMenu.json). With the mod superswos off the game's own screens are back.
 */
#include "save_menu.h"
#ifdef SWOS_SDL_BUILD

#include "game_types.h"
#include "menu_load_json.h"
#include "menu_dialog.h"
#include "menu_look.h"
#include "menu_symbols.h"
#include "menu_system.h"
#include "mod_api.h"
#include "mods.h"
#include "platform_sdl.h"
#include "save_filename.h"
#include "save_format_json.h"
#include "swos_io.h"
#include "swos_settings.h"
#include "world.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define MENU "openswos/saveMenu"
enum { kRows = 10, kMax = 512 };
enum { E_TITLE, E_TAB0, E_HEAD0 = E_TAB0 + 4, E_ROW0 = E_HEAD0 + 5, E_UP = E_ROW0 + kRows * 5, E_DOWN, E_NONE, E_LABEL, E_NAME, E_SAVE, E_DELETE, E_BACK, E_SORT, E_COUNT };

#define X4(a, b, c) (0x2E000000u | (uint32_t)(a) << 16 | (uint32_t)(b) << 8 | (uint32_t)(c))
#define CAR X4('C', 'A', 'R')
#define SEA X4('S', 'E', 'A')
#define DIY X4('D', 'I', 'Y')
#define PRE X4('P', 'R', 'E')
#define TAC X4('T', 'A', 'C')
#define HIL X4('H', 'I', 'L')
#define RPL X4('R', 'P', 'L')
#define SRP X4('S', 'R', 'P')

static const struct { uint32_t ext; int32_t page; const char *what; } kKind[] = {
    { CAR, 0, "CAREER" }, { SEA, 1, "SEASON" }, { DIY, 1, "DIY" }, { PRE, 1, "PRESET" }, { TAC, 2, "TACTICS" },
    { HIL, 3, "HIGHLIGHTS" }, { RPL, 3, "REPLAY" }, { SRP, 3, "REPLAY" },
};
enum { kKinds = sizeof kKind / sizeof kKind[0] };

extern uint8_t _selectedFilename[], _competitionFilename[];
extern uintptr_t _extension;
extern uint16_t _allowExtraCharsFlag, _gameType;
extern TeamFileEx _careerTeam;
extern void SetExitMenuFlag(void);
extern uint16_t InputText(uint16_t maxLenPlus1, uint8_t *entry);
extern uint16_t GetTextWidth(uint8_t *s, uint8_t *table);
extern void *_charTables[];
extern int32_t World_Installed(int32_t w);

typedef struct {
    char file[SAVE_LIST_ENTRY + 4];     /* its name in the folder */
    char name[SAVE_LIST_ENTRY + 4];     /* as shown */
    int32_t kind;
    int64_t when, size;
    int32_t read, damaged, backup;      /* (backup: only its copy is there) */
    char world[16], season[12];
    int32_t club;
    TeamFile team;                      /* its name and its shirt's colours alone */
} Save;

static Save    s_all[kMax];
static Save    s_old[kMax];
static int32_t s_oldN;
static int32_t s_allN, s_list[kMax], s_n, s_top, s_page, s_saving, s_deleting, s_chosen, s_at;
static uint32_t s_saveExt;
static char    s_title[48], s_name[128], s_text[kRows][5][SAVE_LIST_ENTRY + 8], s_pending[SAVE_LIST_ENTRY + 4];

int32_t SaveMenu_On(void) { return Mods_IsOn("superswos") != 0; }

/* ---- the files ---- */

static int32_t kind_of(const char *file)
{
    const char *dot = strrchr(file, '.');
    if (!dot || dot == file || strlen(dot) != 4)
        return -1;
    const uint32_t ext = X4(toupper((unsigned char)dot[1]), toupper((unsigned char)dot[2]), toupper((unsigned char)dot[3]));
    for (int32_t i = 0; i < kKinds; i++)
        if (kKind[i].ext == ext)
            return i;
    return -1;
}

static int32_t is_auto(const char *file) { return strncmp(file, "AUTOSAVE ", 9) == 0; }

static void path_of(const Save *s, char *out, size_t cap)
{
    snprintf(out, cap, "%s/%s%s", swos_save_dir(), s->backup ? "backup/" : "", s->file);
}

static int32_t world_of(const Save *s) { return s->world[0] ? World_FromTag(s->world) : (int32_t)WORLD_9697; }

/* "key":<number or "text"> at or after `p` */
static const char *value_of(const char *p, const char *key)
{
    char k[40];
    snprintf(k, sizeof k, "\"%s\":", key);
    p = p ? strstr(p, k) : NULL;
    if (!p)
        return NULL;
    p += strlen(k);
    while (*p == ' ' || *p == '\n')
        p++;
    return p;
}
static void text_of(const char *p, char *out, size_t cap)
{
    size_t n = 0;
    if (p && *p == '"')
        for (p++; *p && *p != '"' && n + 1 < cap; p++)
            out[n++] = *p;
    out[n] = 0;
}

static void season_text(Save *s, int32_t playing)
{
    static const int32_t kFirst[] = { 1996, 2026, 1984 };       /* (world.c's: 96/97, 2026-27, 1984-85) */
    const int32_t w = world_of(s);
    int32_t y = 1900 + playing;
    if (y < 1996)
        y += 100;
    y += (w > 0 && w < 3 ? kFirst[w] : 1996) - 1996;
    snprintf(s->season, sizeof s->season, "%d/%02d", (int)y, (int)((y + 1) % 100));
}

/* What a save says of itself, read once while it stays as it is. */
static void look(Save *s)
{
    char path[1300], *t;
    const uint32_t ext = kKind[s->kind].ext;
    if (s->read)
        return;
    s->read = 1;
    s->damaged = s->club = 0;
    s->world[0] = s->season[0] = 0;
    if (ext != CAR && ext != SEA && ext != DIY && ext != PRE)
        return;
    path_of(s, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f || !(t = malloc((size_t)s->size + 1))) {
        if (f)
            fclose(f);
        s->damaged = 1;
        return;
    }
    size_t n = fread(t, 1, (size_t)s->size, f);
    fclose(f);
    t[n] = 0;
    size_t end = n, at = 0;
    while (end && isspace((unsigned char)t[end - 1]))
        end--;
    while (at < n && isspace((unsigned char)t[at]))
        at++;
    if (t[at] != '{') {                 /* (a .DIY of the PC game's is not ours to read; a career of its is not one we load) */
        s->damaged = ext != DIY;
        free(t);
        return;
    }
    if (!end || t[end - 1] != '}' || strlen(t) != n || !strstr(t, "\"schema_version\"")) {
        s->damaged = 1;
        free(t);
        return;
    }
    text_of(value_of(t, "world"), s->world, sizeof s->world);
    if (ext == CAR || ext == SEA) {
        const char *team = value_of(t, "career_team"), *v = value_of(t, "season_playing");
        if (v)
            season_text(s, atoi(v));
        if (team) {
            char name[17];
            memset(&s->team, 0, sizeof s->team);
            text_of(value_of(team, "team_name"), name, sizeof name);
            snprintf((char *)s->team.teamName, sizeof s->team.teamName, "%s", name);
            static const char *const k[] = { "primary_shirt_type", "primary_stripes_color", "primary_basic_color", "primary_shorts_color" };
            uint8_t *const to[] = { &s->team.prShirtType, &s->team.prStripesColor, &s->team.prBasicColor, &s->team.prShortsColor };
            for (int32_t i = 0; i < 4; i++)
                if ((v = value_of(team, k[i])) != NULL)
                    *to[i] = (uint8_t)atoi(v);
            s->club = name[0] != 0;
        } else if (ext == CAR) {
            s->damaged = 1;
        }
    }
    free(t);
}

static int32_t add_file(const char *file, int32_t backup)
{
    char path[1300];
    struct stat st;
    Save s;
    memset(&s, 0, sizeof s);
    s.kind = kind_of(file);
    if (s.kind < 0 || strlen(file) >= SAVE_FILENAME_BUF(14) || s_allN >= kMax)
        return 0;
    snprintf(s.file, sizeof s.file, "%s", file);
    s.backup = backup;
    path_of(&s, path, sizeof path);
    if (stat(path, &st) != 0 || S_ISDIR(st.st_mode))
        return 0;
    s.when = (int64_t)st.st_mtime;
    s.size = (int64_t)st.st_size;
    snprintf(s.name, sizeof s.name, "%.*s", (int)(strrchr(file, '.') - file), file);
    if (is_auto(file))
        snprintf(s.name, sizeof s.name, "AUTOSAVE");
    for (int32_t i = 0; i < s_oldN; i++)                /* (known from the last time, unchanged) */
        if (s_old[i].read && s_old[i].when == s.when && s_old[i].size == s.size && s_old[i].backup == backup && strcmp(s_old[i].file, file) == 0) {
            s = s_old[i];
            break;
        }
    s_all[s_allN++] = s;
    return 1;
}

static void find_files(void)
{
    char dir[1100];
    memcpy(s_old, s_all, sizeof s_all[0] * (size_t)s_allN);
    s_oldN = s_allN;
    s_allN = 0;
    for (int32_t backup = 0; backup < 2; backup++) {
        const int32_t mains = s_allN;
        snprintf(dir, sizeof dir, "%s%s", swos_save_dir(), backup ? "/backup" : "");
        DIR *d = opendir(dir);
        struct dirent *de;
        while (d && (de = readdir(d)) != NULL) {
            int32_t there = 0;
            for (int32_t i = 0; backup && i < mains && !there; i++)
                there = strcmp(s_all[i].file, de->d_name) == 0;
            if (!there && strncmp(de->d_name, "._", 2) != 0)
                add_file(de->d_name, backup);
        }
        if (d)
            closedir(d);
    }
}

static int32_t by_name(void)
{
    const char *v = ModApi_Setting("superswos", "save_order", "newest");
    return strcmp(v, "name") == 0;
}

static int cmp(const void *pa, const void *pb)
{
    const Save *a = &s_all[*(const int32_t *)pa], *b = &s_all[*(const int32_t *)pb];
    if (!by_name() && a->when != b->when)
        return a->when > b->when ? -1 : 1;
    const int c = strcmp(a->name, b->name);
    return c ? c : strcmp(a->file, b->file);
}

static void make_list(void)
{
    s_n = 0;
    for (int32_t i = 0; i < s_allN; i++) {
        const Save *s = &s_all[i];
        if (s_saving ? kKind[s->kind].ext == s_saveExt && !is_auto(s->file) && !s->backup : kKind[s->kind].page == s_page)
            s_list[s_n++] = i;
    }
    qsort(s_list, (size_t)s_n, sizeof s_list[0], cmp);
    if (s_top > s_n - kRows)
        s_top = s_n - kRows;
    if (s_top < 0)
        s_top = 0;
}

/* ---- the screen ---- */

static MenuEntry *at(int32_t i) { return CalcMenuEntryAddress((uint16_t)i); }
static void put(int32_t i, const char *t) { at(i)->fg = (uintptr_t)t; }
static void show(int32_t i, int32_t on) { at(i)->isInvisible = !on; }
static void nav(int32_t i, int32_t l, int32_t r, int32_t u, int32_t d)
{
    MenuEntry *e = at(i);
    e->leftEntry = (int8_t)l, e->rightEntry = (int8_t)r, e->upEntry = (int8_t)u, e->downEntry = (int8_t)d;
}

/* as much of it as fits */
static void fit(char *s, size_t cap, const char *text, int32_t width)
{
    snprintf(s, cap, "%s", text);
    uint8_t *table = (uint8_t *)_charTables[0];
    if (!table || GetTextWidth((uint8_t *)s, table) <= width)
        return;
    for (int32_t n = (int32_t)strlen(text) - 1; n > 0; n--) {
        snprintf(s, cap, "%.*s...", (int)n, text);
        if (GetTextWidth((uint8_t *)s, table) <= width)
            return;
    }
}

static void when_text(char *out, size_t cap, int64_t when, int32_t hour)
{
    static const char *const kMonth[] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
    const time_t t = (time_t)when, now = time(NULL);
    const struct tm *p = localtime(&t);
    if (!p) {
        snprintf(out, cap, "-");
        return;
    }
    const struct tm a = *p;
    struct tm n = *localtime(&now), y = n;
    y.tm_mday--;
    y.tm_hour = 12;
    mktime(&y);
    char clock[24] = "";
    snprintf(clock, sizeof clock, " %02d:%02d", a.tm_hour % 24, a.tm_min % 60);
    if (a.tm_year == n.tm_year && a.tm_yday == n.tm_yday)
        snprintf(out, cap, "TODAY%s", clock);
    else if (a.tm_year == y.tm_year && a.tm_yday == y.tm_yday)
        snprintf(out, cap, "YESTERDAY%s", hour ? clock : "");
    else if (a.tm_year == n.tm_year)
        snprintf(out, cap, "%d %s%s", a.tm_mday, kMonth[a.tm_mon % 12], clock);
    else
        snprintf(out, cap, "%d %s %d%s", a.tm_mday, kMonth[a.tm_mon % 12], a.tm_year + 1900, hour ? clock : "");
}

static const char *world_name(int32_t w)
{
    return w == WORLD_9697 ? "96/97" : w == WORLD_2627 ? "2026-27" : w == WORLD_8485 ? "1984-85" : w == WORLD_ICONS ? "ICONS" : "?";
}

static void refresh(void)
{
    static const char *const kTab[4] = { "CAREERS", "COMPETITIONS", "TACTICS", "REPLAYS" };
    static const char *const kNone[4] = { "NO CAREERS SAVED YET", "NO COMPETITIONS SAVED YET", "NO TACTICS SAVED YET", "NO REPLAYS SAVED YET" };
    const int32_t page = s_saving ? 9 : s_page, rows = s_saving ? kRows - 1 : kRows;
    const int32_t career = s_saving ? s_saveExt == CAR || s_saveExt == SEA : s_page == 0;
    const int32_t club = career || page == 1, world = career || (s_saving ? s_saveExt == DIY || s_saveExt == PRE : s_page == 1);
    if (s_top > s_n - rows)
        s_top = s_n > rows ? s_n - rows : 0;
    put(E_TITLE, s_deleting ? "DELETE: CHOOSE A SAVE" : s_title);
    for (int32_t i = 0; i < 4; i++) {
        put(E_TAB0 + i, kTab[i]);
        show(E_TAB0 + i, !s_saving);
        at(E_TAB0 + i)->bgColor = i == s_page ? 14 : 9;
    }
    const char *const head[5] = { "NAME", career ? "CLUB" : "KIND", "WORLD", "SEASON", "SAVED" };
    for (int32_t i = 0; i < 5; i++) {
        put(E_HEAD0 + i, head[i]);
        show(E_HEAD0 + i, s_n > 0 && (i == 0 || i == 4 || (i == 1 && !(s_saving && !club)) || (i == 2 && world) || (i == 3 && career)));
        at(E_HEAD0 + i)->stringFlags = (uint16_t)((at(E_HEAD0 + i)->stringFlags & ~STR_COLOR_MASK) | 15);
    }
    for (int32_t r = 0; r < kRows; r++) {
        const int32_t e = E_ROW0 + r * 5, on = r < rows && s_top + r < s_n;
        for (int32_t c = 0; c < 5; c++)
            show(e + c, on);
        if (!on)
            continue;
        Save *s = &s_all[s_list[s_top + r]];
        char t[96];
        look(s);
        snprintf(t, sizeof t, "%s%s", s->name, s->backup ? ": BACKUP" : "");
        fit(s_text[r][0], sizeof s_text[r][0], t, at(e)->dwWidth - 6);
        fit(s_text[r][1], sizeof s_text[r][1], s->club ? (const char *)s->team.teamName : kKind[s->kind].what, at(e + 1)->dwWidth - 6);
        snprintf(s_text[r][2], sizeof s_text[r][2], "%s", world && !s->damaged ? world_name(world_of(s)) : "");
        snprintf(s_text[r][3], sizeof s_text[r][3], "%s", s->season);
        if (s->damaged)
            snprintf(s_text[r][4], sizeof s_text[r][4], "DAMAGED");
        else
            when_text(s_text[r][4], sizeof s_text[r][4], s->when, 0);
        for (int32_t c = 0; c < 5; c++) {
            MenuEntry *m = at(e + c);
            put(e + c, s_text[r][c]);
            m->bgColor = c == 1 ? 13 : c == 0 && !MenuLook_On() ? 7 : 9;
            m->stringFlags = (uint16_t)((m->stringFlags & ~STR_COLOR_MASK) | ((c == 0 && (is_auto(s->file) || s->backup)) || (c == 2 && world_of(s) != World_FromTag(World_Tag())) ? 15 : c == 4 && s->damaged ? 10 : 2));
            if (c == 1 && s->club)
                MenuLook_Club(m, &s->team, 0);
            else
                MenuLook_Plain(m);
        }
    }
    show(E_UP, s_n > rows);
    show(E_DOWN, s_n > rows);
    show(E_NONE, !s_n && !s_saving);
    put(E_NONE, kNone[s_page]);
    show(E_LABEL, s_saving);
    show(E_NAME, s_saving);
    show(E_SAVE, s_saving && s_name[0]);
    put(E_NAME, s_name);
    put(E_SAVE, "SAVE");
    show(E_DELETE, !s_saving && (s_n > 0 || s_deleting));
    put(E_DELETE, s_deleting ? "STOP DELETING" : "DELETE...");
    put(E_BACK, "BACK");
    show(E_SORT, s_n > 1);
    put(E_SORT, by_name() ? "BY NAME" : "NEWEST FIRST");
    /* who is beside whom */
    const int32_t shown = s_n < rows ? s_n : rows, last = shown ? E_ROW0 + (shown - 1) * 5 : 0;
    const int32_t top = s_saving ? -1 : E_TAB0 + s_page, under = s_saving ? E_NAME : E_BACK;
    for (int32_t i = 0; i < 4; i++)
        nav(E_TAB0 + i, i ? E_TAB0 + i - 1 : -1, i < 3 ? E_TAB0 + i + 1 : -1, -1, shown ? E_ROW0 : E_BACK);
    for (int32_t r = 0; r < shown; r++) {
        const int32_t e = E_ROW0 + r * 5, up = r ? e - 5 : top, down = r + 1 < shown ? e + 5 : under;
        for (int32_t c = 0; c < 5; c++)
            nav(e + c, c ? e : -1, s_n > rows ? (r < shown / 2 ? E_UP : E_DOWN) : -1, up, down);
    }
    nav(E_UP, E_ROW0, -1, top, E_DOWN);
    nav(E_DOWN, last, -1, E_UP, under);
    nav(E_NAME, -1, -1, last ? last : -1, s_name[0] ? E_SAVE : E_BACK);
    nav(E_SAVE, -1, -1, E_NAME, E_BACK);
    const int32_t over = s_saving ? (s_name[0] ? E_SAVE : E_NAME) : last ? last : E_TAB0 + s_page;
    const int32_t del = !at(E_DELETE)->isInvisible, sort = !at(E_SORT)->isInvisible;
    nav(E_DELETE, -1, E_BACK, over, -1);
    nav(E_BACK, del ? E_DELETE : -1, sort ? E_SORT : -1, over, -1);
    nav(E_SORT, E_BACK, -1, over, -1);
}

static void saveMenu_OnInit(void)
{
    refresh();
    int32_t e = E_BACK;
    if (s_at >= 0 && s_at < E_COUNT && !at(s_at)->isInvisible)
        e = s_at;
    else if (s_saving)
        e = s_name[0] ? E_SAVE : E_NAME;
    else if (s_n)
        e = E_ROW0;
    else
        e = E_TAB0 + s_page;
    s_at = -1;
    ModApi_MenuSelect(e);
}

static void saveMenu_OnReturn(void) { refresh(); }

static void again(void)                 /* (changed: as it is now, the cursor on something there) */
{
    extern uint8_t _currentMenu[];
    make_list();
    refresh();
    if (((Menu *)_currentMenu)->selectedEntry && ((Menu *)_currentMenu)->selectedEntry->isInvisible)
        ModApi_MenuSelect(s_n ? E_ROW0 : s_saving ? E_NAME : E_TAB0 + s_page);
    DrawMenu();
}

static void describe(char *out, size_t cap, const Save *s)
{
    char when[40];
    when_text(when, sizeof when, s->when, 1);
    if (s->club)
        snprintf(out, cap, "%s, %s, %s, saved %s", (const char *)s->team.teamName, world_name(world_of(s)), s->season, when);
    else
        snprintf(out, cap, "%s, saved %s", kKind[s->kind].what, when);
}

/* ---- choosing ---- */

static void take(const char *file)
{
    snprintf((char *)_selectedFilename, SAVE_FILENAME_BUF(14), "%s", file);
    const int32_t k = kind_of(file);
    _extension = k >= 0 ? kKind[k].ext : 0;
    s_chosen = 1;
}

static int32_t copy_file(const char *from, const char *to)
{
    FILE *f = fopen(from, "rb");
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? malloc((size_t)n) : NULL;
    const int32_t ok = b && fread(b, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    const int32_t put_ = ok && swos_file_write(to, b, (uint32_t)n, NULL) == 0;
    free(b);
    return put_;
}

/* Its copy put in its place (a damaged save, or one that is gone). 1: done. */
static int32_t from_backup(Save *s)
{
    static const char *const yes[] = { "LOAD THE BACKUP", "BACK" }, *const ok[] = { "OK" };
    char text[400], what[160], from[1300], to[1300];
    Save b = *s;
    struct stat st;
    b.backup = 1;
    b.read = 0;
    path_of(&b, from, sizeof from);
    if (stat(from, &st) == 0) {
        b.when = (int64_t)st.st_mtime;
        b.size = (int64_t)st.st_size;
        look(&b);
    } else {
        b.damaged = 1;
    }
    if (b.damaged) {
        snprintf(text, sizeof text, "%s is damaged and cannot be loaded.|There is no backup of it.", s->name);
        MenuDialog_Show("Load game", text, ok, 1, 0);
        return 0;
    }
    describe(what, sizeof what, &b);
    snprintf(text, sizeof text, "%s is %s.|There is a backup of it:|%s.", s->name, s->backup ? "missing" : "damaged", what);
    if (MenuDialog_Show("Load game", text, yes, 2, 0) != 0)
        return 0;
    snprintf(to, sizeof to, "%s/%s", swos_save_dir(), s->file);
    if (!copy_file(from, to)) {
        MenuDialog_Show("Load game", "The backup could not be put back.", ok, 1, 0);
        return 0;
    }
    fprintf(stderr, "[saves] %s: its backup put back\n", s->file);
    *s = b;
    s->backup = 0;
    return 1;
}

static void note_path(char *out, size_t cap) { snprintf(out, cap, "%s/backup/NEXT.TXT", swos_save_dir()); }

/* A save of another world: that world, and it loaded there. */
static void open_world(const Save *s)
{
    extern int32_t Main_CanRelaunch(void), Main_Relaunch(void);
    extern PlatformInitOptions *g_arcadeOpts;
    extern const char *g_arcadeIniPath;
    extern uint16_t _worldOption;
    static const char *const ok[] = { "OK" };
    static char yes[40];
    const char *const buttons[] = { yes, "BACK" };
    const int32_t w = world_of(s), can = Main_CanRelaunch();
    char text[400], path[1300], dir[1300];
    if (w < 0 || !World_Installed(w)) {
        snprintf(text, sizeof text, "%s is a %s save.|That world is not installed, or its mod is off in OPTIONS, MODS.", s->name,
                 w < 0 ? "newer version's" : world_name(w));
        MenuDialog_Show("Load game", text, ok, 1, 0);
        return;
    }
    snprintf(yes, sizeof yes, "OPEN %s%s", w == WORLD_2627 ? "WORLD " : "", world_name(w));
    snprintf(text, sizeof text, "%s|is a save from %s. You are in %s.||%s", s->name, world_name(w), world_name(World_FromTag(World_Tag())),
             can ? "The game will open that world and load it." : "Then close the game and open it again: it will load this save.");
    if (MenuDialog_Show("Load game", text, buttons, 2, 0) != 0)
        return;
    snprintf(dir, sizeof dir, "%s/backup", swos_save_dir());
    swos_make_dir(dir);
    note_path(path, sizeof path);
    snprintf(text, sizeof text, "%s\n%s\n", World_TagOf((WorldId)w), s->file);
    if (swos_file_write(path, (const uint8_t *)text, (uint32_t)strlen(text), NULL) != 0 || !g_arcadeOpts) {
        MenuDialog_Show("Load game", "That could not be done. Change the world on the main menu, then load it there.", ok, 1, 0);
        return;
    }
    _worldOption = (uint16_t)w;
    snprintf(g_arcadeOpts->world, sizeof g_arcadeOpts->world, "%s", World_TagOf((WorldId)w));
    if (g_arcadeIniPath)
        Settings_Save(g_arcadeOpts, g_arcadeIniPath);
    fprintf(stderr, "[saves] %s: of %s, opened there\n", s->file, World_TagOf((WorldId)w));
    if (can && Main_Relaunch())
        return;
    MenuDialog_Show("Load game", "Close the game and open it again:|it will open that world and load this save.", ok, 1, 0);
}

const char *SaveMenu_PendingWorld(void)
{
    static char tag[16];
    char path[1300], line[SAVE_LIST_ENTRY + 8];
    note_path(path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    const int32_t ok = fgets(tag, sizeof tag, f) && fgets(line, sizeof line, f);
    fclose(f);
    remove(path);
    swos_save_commit();
    if (!ok)
        return NULL;
    tag[strcspn(tag, "\r\n")] = 0;
    line[strcspn(line, "\r\n")] = 0;
    if (World_FromTag(tag) < 0 || kind_of(line) < 0 || strchr(line, '/') || strchr(line, '\\'))
        return NULL;
    snprintf(s_pending, sizeof s_pending, "%s", line);
    fprintf(stderr, "[saves] to load: %s, in %s\n", s_pending, tag);
    return tag;
}

static void delete_it(const Save *s)
{
    static const char *const answers[] = { "NO", "YES, DELETE IT" };
    char text[400], what[160], path[1300];
    describe(what, sizeof what, s);
    snprintf(text, sizeof text, "Delete %s?|%s.|It cannot be brought back.", s->name, what);
    if (MenuDialog_Show("Delete a save", text, answers, 2, 0) != 1)
        return;
    snprintf(path, sizeof path, "%s/%s", swos_save_dir(), s->file);
    remove(path);
    snprintf(path, sizeof path, "%s/backup/%s", swos_save_dir(), s->file);
    remove(path);
    swos_save_commit();
    fprintf(stderr, "[saves] %s deleted\n", s->file);
    find_files();
    again();
}

/* Saved under this name: over another's only when told so. (Its own, loaded or saved before, is not asked about.) */
static void save_as(const char *file)
{
    static const char *const answers[] = { "SAVE OVER IT", "NO, ANOTHER NAME" }, *const ok[] = { "OK" };
    char text[400], what[160];
    if (is_auto(file)) {
        MenuDialog_Show(s_title, "AUTOSAVE is the game's own name. Please use another.", ok, 1, 0);
        return;
    }
    if (strcmp(file, (const char *)_competitionFilename) != 0)
        for (int32_t i = 0; i < s_allN; i++) {
            Save *s = &s_all[i];
            if (s->backup || SDL_strcasecmp(s->file, file) != 0)
                continue;
            look(s);
            describe(what, sizeof what, s);
            snprintf(text, sizeof text, "There is already a save called %s:|%s.", s->name, what);
            if (MenuDialog_Show(s_title, text, answers, 2, 1) != 0)
                return;
            file = s->file;
            break;
        }
    take(file);
    SetExitMenuFlag();
}

static void row(int32_t r)
{
    static const char *const ok[] = { "OK" };
    if (s_top + r >= s_n)
        return;
    Save *s = &s_all[s_list[s_top + r]];
    look(s);
    if (s_deleting) {
        delete_it(s);
        return;
    }
    if (s_saving) {
        char file[sizeof s->file];
        snprintf(file, sizeof file, "%s", s->file);
        save_as(file);
        return;
    }
    if (kKind[s->kind].page == 2) {
        MenuDialog_Show("Load game", "Tactics are loaded in EDIT TACTICS.", ok, 1, 0);
        return;
    }
    if (kKind[s->kind].page == 3) {
        MenuDialog_Show("Load game", "Replays and highlights are watched in HIGHLIGHTS.", ok, 1, 0);
        return;
    }
    if ((s->damaged || s->backup) && !from_backup(s))
        return;
    if (kKind[s->kind].ext != DIY || s->world[0]) {
        if (world_of(s) != World_FromTag(World_Tag())) {
            open_world(s);
            return;
        }
    }
    take(s->file);
    SetExitMenuFlag();
}

#define ROW(n) static void saveMenu_row##n##_OnSelect(void) { row(n); }
ROW(0) ROW(1) ROW(2) ROW(3) ROW(4) ROW(5) ROW(6) ROW(7) ROW(8) ROW(9)

static void tab(int32_t i)
{
    if (i == s_page)
        return;
    s_page = i;
    s_top = 0;
    again();
}
static void saveMenu_tab0_OnSelect(void) { tab(0); }
static void saveMenu_tab1_OnSelect(void) { tab(1); }
static void saveMenu_tab2_OnSelect(void) { tab(2); }
static void saveMenu_tab3_OnSelect(void) { tab(3); }
static void saveMenu_up_OnSelect(void)   { s_top--; again(); }
static void saveMenu_down_OnSelect(void) { s_top++; again(); }
static void saveMenu_delete_OnSelect(void) { s_deleting = !s_deleting; again(); }
static void saveMenu_back_OnSelect(void)
{
    if (s_deleting) {
        s_deleting = 0;
        again();
        return;
    }
    SetExitMenuFlag();
}
static void saveMenu_sort_OnSelect(void)
{
    ModApi_SetSetting("superswos", "save_order", by_name() ? "newest" : "name");
    s_top = 0;
    again();
}

static void save_named(void)
{
    char file[SAVE_FILENAME_CHARS + 8];
    const uint32_t x = s_saveExt;
    size_t n = strlen(s_name);
    while (n && s_name[n - 1] == ' ')
        s_name[--n] = 0;
    if (!n)
        return;
    snprintf(file, sizeof file, "%.*s.%c%c%c", SAVE_FILENAME_CHARS, s_name, (int)(x >> 16 & 255), (int)(x >> 8 & 255), (int)(x & 255));
    save_as(file);
}
static void saveMenu_save_OnSelect(void) { save_named(); }
static void saveMenu_name_OnSelect(MenuEntry *e)
{
    char was[sizeof s_name];
    snprintf(was, sizeof was, "%s", s_name);
    _allowExtraCharsFlag = 1;
    const uint16_t no = InputText(SAVE_FILENAME_CHARS + 1, (uint8_t *)e);
    _allowExtraCharsFlag = 0;
    if (no || !s_name[strspn(s_name, " ")]) {
        snprintf(s_name, sizeof s_name, "%s", was);
        again();
        return;
    }
    save_named();
    if (!s_chosen)
        again();
}

/* ---- in and out ---- */

#define HANDLER(fn) { #fn, (void *)fn, SYM_FUNC }
static const MenuSymbol k_handlers[] = {
    HANDLER(saveMenu_OnInit), HANDLER(saveMenu_OnReturn),
    HANDLER(saveMenu_tab0_OnSelect), HANDLER(saveMenu_tab1_OnSelect), HANDLER(saveMenu_tab2_OnSelect), HANDLER(saveMenu_tab3_OnSelect),
    HANDLER(saveMenu_row0_OnSelect), HANDLER(saveMenu_row1_OnSelect), HANDLER(saveMenu_row2_OnSelect), HANDLER(saveMenu_row3_OnSelect),
    HANDLER(saveMenu_row4_OnSelect), HANDLER(saveMenu_row5_OnSelect), HANDLER(saveMenu_row6_OnSelect), HANDLER(saveMenu_row7_OnSelect),
    HANDLER(saveMenu_row8_OnSelect), HANDLER(saveMenu_row9_OnSelect),
    HANDLER(saveMenu_up_OnSelect), HANDLER(saveMenu_down_OnSelect), HANDLER(saveMenu_name_OnSelect), HANDLER(saveMenu_save_OnSelect),
    HANDLER(saveMenu_delete_OnSelect), HANDLER(saveMenu_back_OnSelect), HANDLER(saveMenu_sort_OnSelect),
};

void SaveMenu_Init(void)
{
    static int32_t done;
    if (!done)
        MenuJson_RegisterSymbols(k_handlers, (int)(sizeof k_handlers / sizeof k_handlers[0]));
    done = 1;
}

static int16_t run(void)
{
    SaveMenu_Init();
    uint8_t *menu = MenuJson_Load(MENU);
    s_chosen = s_top = s_deleting = 0;
    s_at = -1;
    _selectedFilename[0] = 0;
    if (!menu) {
        fprintf(stderr, "[saves] cannot show %s\n", MENU);
        return 1;
    }
    find_files();
    make_list();
    ShowMenu(menu);
    return !s_chosen;
}

int16_t SaveMenu_Load(void)
{
    if (s_pending[0]) {
        take(s_pending);
        s_pending[0] = 0;
        return 0;
    }
    s_saving = s_page = 0;
    snprintf(s_title, sizeof s_title, "LOAD GAME");
    return run();
}

int16_t SaveMenu_Save(uint32_t ext, const uint8_t *name, const uint8_t *title)
{
    s_saving = 1;
    s_saveExt = ext;
    snprintf(s_title, sizeof s_title, "%s", (const char *)title);
    snprintf(s_name, sizeof s_name, "%s", (const char *)name);
    if (is_auto(s_name))
        s_name[0] = 0;
    char *dot = strrchr(s_name, '.');
    if (dot)
        *dot = 0;
    if (!s_name[0] && ext == CAR) {     /* (a career without a name yet: its club's, till he types his own) */
        size_t n = 0;
        for (const char *p = (const char *)_careerTeam.team.teamName; *p && n + 1 < sizeof s_name; p++)
            if (isalnum((unsigned char)*p) || *p == ' ' || *p == '-')
                s_name[n++] = *p;
        s_name[n] = 0;
    }
    const int16_t r = run();
    s_saving = 0;
    return r;
}

/* ---- the autosave ---- */

static int32_t s_due;

void SaveMenu_MatchPlayed(void) { s_due = 1; }

void SaveMenu_Loaded(void)
{
    s_due = 0;
    if (SaveMenu_On() && is_auto((const char *)_competitionFilename))
        _competitionFilename[0] = 0;
}

void SaveMenu_MenuFrame(void)
{
    extern uint8_t _currentMenu[];
    extern volatile uint16_t _seasonUpdateInProgress, _gTextInputActive;
    extern uint16_t _careerAutoAdvanceInProgress;
    extern void ContestMenuInit(void), LoadOldCompetitionMenu(void);
    extern int32_t Menu_IsMainMenu(void), CareerAutopilot_Active(void), LivingCareer_Fixtures(void);
    static int32_t frames;
    if (s_pending[0] && Menu_IsMainMenu() && ++frames > 3) {
        frames = 0;
        if (_gameType == 0)
            LoadOldCompetitionMenu();
        s_pending[0] = 0;
        return;
    }
    if (!s_due || _seasonUpdateInProgress || _careerAutoAdvanceInProgress || _gTextInputActive)
        return;
    if (_gameType != 4) {
        s_due = 0;
        return;
    }
    if (((const Menu *)_currentMenu)->onInit != (MenuVoidFn)ContestMenuInit || LivingCareer_Fixtures())
        return;
    s_due = 0;
    if (!SaveMenu_On() || (CareerAutopilot_Active() && !getenv("SWOS_TEST_AUTOSAVE")) || !ModApi_SettingInt("superswos", "autosave", 1))
        return;
    static const char *const kOf[] = { "96-97", "2026-27", "1984-85", "ICONS" };
    const int32_t w = World_FromTag(World_Tag());
    char file[40];
    snprintf(file, sizeof file, "AUTOSAVE %s.CAR", kOf[w >= 0 && w < 4 ? w : 0]);
    const uint32_t from = SDL_GetTicks();
    extern int32_t g_saveUnproved;
    const char *test = getenv("SWOS_TEST_AUTOSAVE");
    g_saveUnproved = !(test && *test == '2');
    const int16_t bad = SaveJson_WriteCareer((uint8_t *)file);
    g_saveUnproved = 0;
    fprintf(stderr, "[saves] %s%s, %u ms\n", file, bad ? ": NOT SAVED" : "", (unsigned)(SDL_GetTicks() - from));
}

#else
int32_t SaveMenu_On(void) { return 0; }
#endif
