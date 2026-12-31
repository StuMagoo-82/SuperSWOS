/*
 * settings_menus.c -- SWOS 2020's OPTIONS screens, ported (SDL builds):
 *
 *   SETTINGS (openswos/settingsMenu)   SWOS 2020's OPTIONS buttons: CONTROLS, VIDEO, AUDIO,
 *                                      GAMEPLAY -- opened from OPTIONS' SETTINGS row
 *   a page (openswos/settingsPage)     one of those four screens, as rows of OUR settings
 *                                      (SWOS 2020's controlOptions.mnu, videoOptions.mnu,
 *                                      audioOptions.mnu, gameplayOptions in options.mnu):
 *                                      fire or right changes a value, left changes it back
 *   CONTROLLER SETUP                   SWOS 2020's joypadConfig.mnu, imported as it is
 *   (openswos/joypadConfigMenu)        (scripts/import_swos2020_menus.py): a pad's name, GUID,
 *                                      buttons, axes, power and raw stick, its FIRE and BENCH
 *                                      buttons and its four stick cut-offs with the box
 *
 * and F6, SWOS 2020's quick save from the menus (controls.cpp:2202), and the menu cursor's
 * flashing (SWOS 2020's --flashing-menu-cursor).
 *
 * Every row is a setting the game already has in SWOS.ini: it changes now where the game can
 * (the window, the volumes, the sounds, the controls), and says "from the next start" where it
 * cannot. The settings themselves are where they always were -- the controls in input_sdl.c,
 * the volumes in audio_sdl.c, the replay viewer in replay_v2.c -- this file only shows and
 * changes them and saves SWOS.ini at once, as every row of OPTIONS does. Nothing here changes
 * a match: online, each game's controls only decide what its own input words say.
 *
 * Menus JSON-only (docs/MENUS.md section 10), flagged dos_redraw so onDraw runs every frame.
 */
#ifdef SWOS_SDL_BUILD

#include "touch_controls.h"
#include "kit_variants.h"
#include "menu_load_json.h"
#include "menu_symbols.h"
#include "menu_system.h"
#include "platform_sdl.h"
#include "swos_settings.h"
#include "translations.h"
#include "dos_mode.h"
#include "dos_sound.h"
#include "dos_music.h"
#include "tweaks.h"            /* STRONGER KEEPERS: [tweaks] stronger_goalkeeper_ai */
#include "project_identity.h"  /* MENU LOOK: PROJECT_MENU_LOOK_AMIGA */
#include "pixel_filter.h"      /* DISPLAY OPTIONS (launcher options, agent B) */
#include "mod_api.h"           /* ... its mods' settings */
#include "mods.h"
#include "team_colors.h"       /* (its self-test) */
#include "match_setup.h"
#include "dos_graphics.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#define SETTINGS_MENU_NAME   "openswos/settingsMenu"
#define SETTINGS_PAGE_NAME   "openswos/settingsPage"
#define JOYPAD_CONFIG_NAME   "openswos/joypadConfigMenu"

extern PlatformInitOptions *g_arcadeOpts;
extern const char *g_arcadeIniPath;

extern void      MenuCheckControls(void);
extern void      CallDrawMenuItem(MenuEntry *entry);
extern void      SetExitMenuFlag(void);
extern volatile uint16_t _shortFire;
extern volatile uint16_t _fire;
extern uint16_t  _controlMask;
extern uint8_t   _currentMenu[];

/* input_sdl.c */
extern void        InputSDL_CaptureKey(int on);
extern int32_t     InputSDL_CapturedKey(void);
extern void        InputSDL_ClearKeyState(void);
extern const char *InputSDL_PlayerPref(int p);
extern void        InputSDL_SetPlayerPref(int p, const char *pref);
extern int         InputSDL_PlayerDevice(int p);
extern int         InputSDL_DeviceOpen(int d);
extern int         InputSDL_MaxDevices(void);
extern void        InputSDL_DeviceLabel(int d, char *out, int cap);
extern void        InputSDL_DevicePref(int d, char *out, int cap);
extern void        InputSDL_DeviceInfo(int d, char guid[33], int *id, int *buttons, int *axes, const char **power,
                                       int *rawX, int *rawY, int dirs[4]);
extern int         InputSDL_PadButton(int d, int bench);
extern void        InputSDL_PadButtonName(int d, int bench, int b, char *out, int cap);
extern int         InputSDL_SetPadButton(int d, int bench, int b);
extern int         InputSDL_PadCut(int d, int k);
extern void        InputSDL_SetPadCut(int d, int k, int pct);
extern int         InputSDL_PadStick(int d);
extern void        InputSDL_SetPadStick(int d, int bits);
extern void        InputSDL_PadStickTurn(int d, int *x, int *y);
extern int         InputSDL_StickDeadzonePercent(void);
extern void        InputSDL_SetStickDeadzone(int percent);
extern void        InputSDL_PadPressBegin(void);
extern int         InputSDL_AnyPadButtonHeld(void);
extern void        InputSDL_PostFrame(void);
extern int         InputSDL_PadPressPoll(int only, int *dev, int *button);
extern void        InputSDL_GivePlayerDevice(int p, int d);
extern int         InputSDL_AutoDetect(void);
extern void        InputSDL_SetAutoDetect(int on);
extern int         InputSDL_ShouldersOff(void);
extern void        InputSDL_SetShouldersOff(int on);
extern int         InputSDL_CallBench(int player);
extern void        InputSDL_SetCallBench(int player, int mode);
extern void        InputSDL_StoreConfig(PlatformInitOptions *o);
extern int         InputSDL_TakeQuickSave(void);

static MenuEntry *entry_at(int32_t ordinal)
{
    return CalcMenuEntryAddress((uint16_t)ordinal);
}

/* The game's letters are capitals. */
static void upper(char *out, int32_t size, const char *in)
{
    int32_t i;
    for (i = 0; i < size - 1 && in[i]; i++)
        out[i] = (char)((in[i] >= 'a' && in[i] <= 'z') ? in[i] - 32 : in[i]);
    out[i] = '\0';
}

/* SWOS.ini at once, like every row of OPTIONS. */
static void save(void)
{
    if (!g_arcadeOpts)
        return;
    InputSDL_StoreConfig(g_arcadeOpts);
    if (g_arcadeIniPath)
        Settings_Save(g_arcadeOpts, g_arcadeIniPath);
}

static const char *on_off(int on) { return on ? "ON" : "OFF"; }

/* A choice stepped by `dir` (+1 / -1) through `n`, wrapping. */
static int32_t step(int32_t at, int32_t dir, int32_t n)
{
    return ((at + dir) % n + n) % n;
}

/* ===================================================================== the menu look */

/* SWOS 2020's flashing menu cursor (setFlashingMenuCursorVariables): its mode 1 is the frame in
 * one colour, not flashing. Ours: [video] menu_cursor flashing (the game's own) | steady. The
 * cursor's colours are _kColorTableShine (DrawSelectedMenuItemFrame), so steady is the table at
 * its first colour throughout. */
static uint16_t s_shineDefault[8];
static int32_t  s_shineSaved;
static int32_t  s_cursorSteady;

void MenuLook_SetCursor(int steady)
{
    extern uint16_t _kColorTableShine[8];
    int32_t i;
    if (!s_shineSaved) {
        memcpy(s_shineDefault, _kColorTableShine, sizeof s_shineDefault);
        s_shineSaved = 1;
    }
    s_cursorSteady = steady != 0;
    for (i = 0; i < 8; i++)
        _kColorTableShine[i] = s_cursorSteady ? s_shineDefault[0] : s_shineDefault[i];
}

/* ===================================================================== a page of rows */

typedef struct {
    const char *label;
    void (*show)(char *out, int32_t cap);
    void (*change)(int32_t dir);            /* +1: fire or right, -1: left */
    uint16_t    labelColor;                 /* its label's background, kLabel* (0: the page's grey) */
} Row;

/* A label's background (settingsPage.json's labels are grey, 7): CONTROLS tells player 1's rows
 * from player 2's by colour as well as by name. */
enum { kLabelGrey = 7, kLabelPlayer1 = 10, kLabelPlayer2 = 11 };

typedef struct {
    const char *title;
    const Row  *rows;
    int32_t     count;
} Page;

enum { kRows = 12, kValueLen = 32 };
enum {                                      /* settingsPage.json's entries */
    Page_header,
    Page_label0,                            /* label<i> = label0 + 2i, value<i> = label0 + 2i + 1 */
    Page_note = Page_label0 + 2 * kRows,
    Page_exit,
    Page_kNumEntries
};

static const Page *s_page;
static char s_values[kRows][kValueLen];
static char s_note[96];

static void note(const char *text)
{
    snprintf(s_note, sizeof s_note, "%s", text);
}

static void later(void)
{
    note("FROM THE NEXT START");
}

static void page_refresh(void)
{
    int32_t i;
    if (!s_page)
        return;
    entry_at(Page_header)->fg = (uintptr_t)s_page->title;
    for (i = 0; i < kRows; i++) {
        MenuEntry *label = entry_at(Page_label0 + 2 * i), *value = entry_at(Page_label0 + 2 * i + 1);
        label->isInvisible = value->isInvisible = i >= s_page->count;
        if (i >= s_page->count)
            continue;
        s_page->rows[i].show(s_values[i], kValueLen);
        label->fg = (uintptr_t)s_page->rows[i].label;
        label->bgColor = s_page->rows[i].labelColor ? s_page->rows[i].labelColor : kLabelGrey;
        value->fg = (uintptr_t)s_values[i];
    }
    entry_at(Page_note)->fg = (uintptr_t)s_note;
}

static void nav(int32_t ordinal, int32_t up, int32_t down)
{
    MenuEntry *e = entry_at(ordinal);
    e->upEntry = (int8_t)up;
    e->downEntry = (int8_t)down;
    e->directionUp = e->directionDown = -1;
}

static void settingsPage_OnInit(void)
{
    int32_t i, n = s_page ? s_page->count : 0;
    for (i = 0; i < n; i++) {
        const int32_t value = Page_label0 + 2 * i + 1;
        nav(value, i ? value - 2 : -1, i + 1 < n ? value + 2 : Page_exit);
    }
    nav(Page_exit, n ? Page_label0 + 2 * n - 1 : -1, -1);
    page_refresh();
}

static void settingsPage_OnDraw(void) { page_refresh(); }

static void page_row(int32_t i)
{
    int32_t dir = (_controlMask & 0x40) ? -1 : 1;      /* (0x40 left, 0x80 right, 0x20 fire) */
    if (!s_page || i >= s_page->count)
        return;
    note("");
    s_page->rows[i].change(dir);
    page_refresh();
}

static void settingsPage_row0_OnSelect(void)  { page_row(0); }
static void settingsPage_row1_OnSelect(void)  { page_row(1); }
static void settingsPage_row2_OnSelect(void)  { page_row(2); }
static void settingsPage_row3_OnSelect(void)  { page_row(3); }
static void settingsPage_row4_OnSelect(void)  { page_row(4); }
static void settingsPage_row5_OnSelect(void)  { page_row(5); }
static void settingsPage_row6_OnSelect(void)  { page_row(6); }
static void settingsPage_row7_OnSelect(void)  { page_row(7); }
static void settingsPage_row8_OnSelect(void)  { page_row(8); }
static void settingsPage_row9_OnSelect(void)  { page_row(9); }
static void settingsPage_row10_OnSelect(void) { page_row(10); }
static void settingsPage_row11_OnSelect(void) { page_row(11); }
static void settingsPage_exit_OnSelect(void)  { SetExitMenuFlag(); }

/* Draw the note now, over its own background: for the prompts that wait inside a row. */
static void note_now(const char *text)
{
    MenuEntry *n = entry_at(Page_note);
    note(text);
    n->fg = (uintptr_t)s_note;
    DrawMenuItemBackgroundMasked(n->x, n->y, n->dwWidth, n->dwHeight);
    CallDrawMenuItem(n);
}

/* After a prompt answered from a pad: the button let go, and its press no menu's. */
/* After a press a row took for itself (a button set, a pad chosen): wait until it is let go --
 * every button of every pad, not only what reads as fire now (a button just made BENCH no longer
 * does, but it was fire when it went down) -- then forget it, so its release is not a fire on the
 * same row that asks for a button again. At most ~3 s. */
static void release_wait(void)
{
    /* Real time, with SDL's input brought up to date: a menu read alone runs no frame (the
     * pads' state and the registers stay what they were), so the loop used to end at once with
     * the button still down -- and the row asked again. The events stay queued for the menus. */
    const Uint32 until = SDL_GetTicks() + 3000;
    for (;;) {
        const Uint8 *keys;
        SDL_PumpEvents();
        keys = SDL_GetKeyboardState(NULL);
        if (!InputSDL_AnyPadButtonHeld() && !keys[SDL_SCANCODE_RETURN] && !keys[SDL_SCANCODE_LCTRL] &&
            !keys[SDL_SCANCODE_RCTRL] && !keys[SDL_SCANCODE_SPACE])
            break;
        if (SDL_TICKS_PASSED(SDL_GetTicks(), until))
            break;
        SDL_Delay(10);
    }
    /* Everything up now: the registers the menus read made to say so too (the input step, as a
     * frame runs it), then read twice -- so the game's own press/release tracking sees no press,
     * and no release of the old one either, that would count as a tap. */
    InputSDL_ClearKeyState();
    InputSDL_PostFrame();
    MenuCheckControls();
    MenuCheckControls();
    _fire = 0;
    _shortFire = 0;
    _controlMask = 0;
}

/* ===================================================================== CONTROLS */

static int32_t s_setupDev = -1;     /* CONTROLLER SETUP's pad */

static void control_show(int32_t p, char *out, int32_t cap)
{
    const char *pref = InputSDL_PlayerPref(p);
    const int d = InputSDL_PlayerDevice(p);
    char name[64];
    if (d >= 0)
        InputSDL_DeviceLabel(d, name, sizeof name);
    if (!pref[0]) {
        if (d >= 0) {
            char line[80];
            snprintf(line, sizeof line, "AUTO: %s", name);
            upper(out, cap, line);
        } else
            snprintf(out, (size_t)cap, "%s", p ? "AUTO: NO PAD" : "AUTO: KEYBOARD");
    } else if (!SDL_strcasecmp(pref, "keyboard") || !SDL_strcasecmp(pref, "none"))
        upper(out, cap, pref);
    else if (d >= 0)
        upper(out, cap, name);
    else
        snprintf(out, (size_t)cap, "NOT CONNECTED");
}

/* PLAYER n: AUTO -> KEYBOARD (player 1) / NONE (player 2) -> each pad -> AUTO (SWOS 2020's list
 * of controls, pl1SelectControls / pl2SelectControls). */
static void control_change(int32_t p, int32_t dir)
{
    char opts[2 + 8][48];
    int32_t n = 0, at = 0, i, d;
    const char *cur = InputSDL_PlayerPref(p);

    snprintf(opts[n++], sizeof opts[0], "%s", "");
    snprintf(opts[n++], sizeof opts[0], "%s", p ? "none" : "keyboard");
    for (d = 0; d < InputSDL_MaxDevices() && n < (int32_t)(sizeof opts / sizeof opts[0]); d++)
        if (InputSDL_DeviceOpen(d))
            InputSDL_DevicePref(d, opts[n++], (int)sizeof opts[0]);
    for (i = 0; i < n; i++)
        if (!SDL_strcasecmp(opts[i], cur))
            at = i;
    at = step(at, dir, n);
    InputSDL_SetPlayerPref(p, opts[at]);
    save();
}

static void select_show(char *out, int32_t cap) { snprintf(out, (size_t)cap, "PRESS FIRE"); }

/* SELECT JOYPAD (SWOS 2020's selectJoypadWithButtonPress): the next pad a button is pressed on
 * is this player's. ESC leaves it as it was. */
static void select_joypad(int32_t p)
{
    int dev = -1, button = -1, found = 0, any = 0;
    char line[96];
    for (int d = 0; d < InputSDL_MaxDevices(); d++)
        any |= InputSDL_DeviceOpen(d);
    if (!any) {
        note("NO JOYPAD IS CONNECTED");
        return;
    }
    snprintf(line, sizeof line, "PRESS A BUTTON ON PLAYER %d'S PAD   ESC: LEAVE IT", (int)p + 1);
    note_now(line);
    InputSDL_PadPressBegin();
    InputSDL_CaptureKey(1);
    for (;;) {
        MenuCheckControls();
        extern uint16_t _quitToDos;         /* (the window closed: no more waiting) */
        if (InputSDL_CapturedKey() == SDL_SCANCODE_ESCAPE || _quitToDos)
            break;
        if (InputSDL_CapturedKey() != SDL_SCANCODE_UNKNOWN)
            InputSDL_CaptureKey(1);         /* (another key: still waiting) */
        if (InputSDL_PadPressPoll(-1, &dev, &button)) {
            found = 1;
            break;
        }
        CallDrawMenuItem(entry_at(Page_note));
    }
    InputSDL_CaptureKey(0);
    if (found) {
        char name[64];
        InputSDL_GivePlayerDevice(p, dev);
        InputSDL_DeviceLabel(dev, name, sizeof name);
        snprintf(line, sizeof line, "%s SELECTED", name);
        upper(s_note, sizeof s_note, line);
        save();
    } else
        note("");
    release_wait();
}

static void setup_show(int32_t p, char *out, int32_t cap)
{
    snprintf(out, (size_t)cap, "%s", InputSDL_PlayerDevice(p) >= 0 ? "BUTTONS, STICK" : "NO PAD");
}

static void joypad_setup(int32_t p)
{
    uint8_t *menu;
    s_setupDev = InputSDL_PlayerDevice(p);
    if (s_setupDev < 0) {
        note(p ? "PLAYER 2 HAS NO PAD" : "PLAYER 1 PLAYS WITH THE KEYBOARD ALONE");
        return;
    }
    menu = MenuJson_Load(JOYPAD_CONFIG_NAME);
    if (!menu) {
        fprintf(stderr, "[settings] cannot show %s\n", JOYPAD_CONFIG_NAME);
        return;
    }
    ShowMenu(menu);
}

static void p1_show(char *o, int32_t c)       { control_show(0, o, c); }
static void p2_show(char *o, int32_t c)       { control_show(1, o, c); }
static void p1_change(int32_t dir)            { control_change(0, dir); }
static void p2_change(int32_t dir)            { control_change(1, dir); }
static void p1_select(int32_t dir)            { (void)dir; select_joypad(0); }
static void p2_select(int32_t dir)            { (void)dir; select_joypad(1); }
static void p1_setup_show(char *o, int32_t c) { setup_show(0, o, c); }
static void p2_setup_show(char *o, int32_t c) { setup_show(1, o, c); }
static void p1_setup(int32_t dir)             { (void)dir; joypad_setup(0); }
static void p2_setup(int32_t dir)             { (void)dir; joypad_setup(1); }

static void keys_show(char *o, int32_t c)     { snprintf(o, (size_t)c, "REDEFINE"); }
static void keys_change(int32_t dir)
{
    extern void ControlsMenu_Show(void);    /* the keyboard's keys (src/controls_menu.c) */
    (void)dir;
    ControlsMenu_Show();
}

static void autodetect_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(InputSDL_AutoDetect())); }
static void autodetect_change(int32_t dir)
{
    (void)dir;
    InputSDL_SetAutoDetect(!InputSDL_AutoDetect());
    note(InputSDL_AutoDetect() ? "A PAD PLUGGED IN GOES TO A FREE PLAYER" : "A PAD PLUGGED IN WAITS FOR SELECT JOYPAD");
    save();
}

static void shoulders_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(InputSDL_ShouldersOff())); }
static void shoulders_change(int32_t dir)
{
    (void)dir;
    InputSDL_SetShouldersOff(!InputSDL_ShouldersOff());
    note(InputSDL_ShouldersOff() ? "SHOULDERS AND STICK CLICKS ARE NO FIRE OR BENCH"
                                 : "SHOULDERS CAN BE FIRE OR BENCH");
    save();
}

/* CALL BENCH, each player's own: how he calls his bench in every match he plays, offline and
 * online, in any gameplay style -- the second fire button and three taps (the PC's way), the taps
 * alone (the Amiga's) or the button alone. Online the lobby takes it to the match setup. */
static void bench_show_for(int player, char *o, int32_t c)
{
    static const char *const k[3] = { "BUTTON OR TAPS", "TAPS ONLY", "BUTTON ONLY" };
    snprintf(o, (size_t)c, "%s", k[InputSDL_CallBench(player)]);
}
static void bench_change_for(int player, int32_t dir)
{
    static const char *const k[3] = { "THE 2ND FIRE BUTTON OR THREE TAPS", "THREE TAPS, AS ON THE AMIGA",
                                      "THE 2ND FIRE BUTTON ALONE" };
    const int mode = (int)step(InputSDL_CallBench(player), dir, 3);
    InputSDL_SetCallBench(player, mode);
    note(k[mode]);
    save();
}
static void bench1_show(char *o, int32_t c) { bench_show_for(1, o, c); }
static void bench1_change(int32_t dir)      { bench_change_for(1, dir); }
static void bench2_show(char *o, int32_t c) { bench_show_for(2, o, c); }
static void bench2_change(int32_t dir)      { bench_change_for(2, dir); }

static void deadzone_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%d%%", InputSDL_StickDeadzonePercent()); }
static void deadzone_change(int32_t dir)
{
    int v = InputSDL_StickDeadzonePercent() + 5 * dir;
    v = v < 5 ? 90 : v > 90 ? 5 : v;
    InputSDL_SetStickDeadzone(v);
    if (g_arcadeOpts)
        g_arcadeOpts->stick_deadzone = v;
    note("HOW FAR A STICK MUST GO BEFORE IT COUNTS");
    save();
}

/* MOUSE POINTER: [input] mouse_cursor (src/mouse_cursors.c; launcher options, agent A). */
static void pointer_show(char *o, int32_t c)
{
    extern int32_t MouseCursors_Style(void);
    static const char *const k[3] = { "SYSTEM", "WORKBENCH 2.04", "WORKBENCH 1.X" };
    snprintf(o, (size_t)c, "%s", k[MouseCursors_Style()]);
}
static void pointer_change(int32_t dir)
{
    extern int32_t MouseCursors_Style(void);
    extern void MouseCursors_Apply(int32_t style);
    MouseCursors_Apply(step(MouseCursors_Style(), dir, 3));
    if (g_arcadeOpts)
        g_arcadeOpts->mouse_cursor = MouseCursors_Style();
    note("THE MOUSE POINTER IN THE MENUS");
    save();
}

#ifdef SWOS_MOBILE_BUILD
static void touch_show(char *o, int32_t c)
{
    static const char *const k[3] = { "AUTO", "ALWAYS", "NEVER" };
    snprintf(o, (size_t)c, "%s", k[TouchControls_Mode()]);
}
static void touch_change(int32_t dir)
{
    const int32_t mode = step(TouchControls_Mode(), dir, 3);
    TouchControls_SetMode(mode);
    if (g_arcadeOpts)
        g_arcadeOpts->touch_controls = mode;
    note(mode == TOUCH_CONTROLS_NEVER  ? "OFF: FOR A HANDHELD WITH ITS OWN CONTROLS"
       : mode == TOUCH_CONTROLS_ALWAYS ? "ON SCREEN WHATEVER CONTROLLER IS USED"
                                       : "HIDDEN WHEN A CONTROLLER IS CONNECTED");
    save();
}
#endif

static const Row k_controlRows[] = {
    { "PLAYER 1",                 p1_show,         p1_change,     kLabelPlayer1 },
    { "P1 SELECT JOYPAD",         select_show,     p1_select,     kLabelPlayer1 },
    { "P1 CONTROLLER SETUP",      p1_setup_show,   p1_setup,      kLabelPlayer1 },
    { "P1 CALL BENCH",            bench1_show,     bench1_change, kLabelPlayer1 },
    { "PLAYER 2",                 p2_show,         p2_change,     kLabelPlayer2 },
    { "P2 SELECT JOYPAD",         select_show,     p2_select,     kLabelPlayer2 },
    { "P2 CONTROLLER SETUP",      p2_setup_show,   p2_setup,      kLabelPlayer2 },
    { "P2 CALL BENCH",            bench2_show,     bench2_change, kLabelPlayer2 },
#ifdef SWOS_MOBILE_BUILD                /* (a phone's: the keys are on DISPLAY, in the mouse pointer's place) */
    { "ON-SCREEN CONTROLS",       touch_show,      touch_change },
#else
    { "KEYBOARD KEYS",            keys_show,       keys_change },
#endif
    { "AUTO-DETECT JOYPADS",      autodetect_show, autodetect_change },
    { "DISABLE SHOULDER BUTTONS", shoulders_show,  shoulders_change },
    { "STICK DEAD ZONE",          deadzone_show,   deadzone_change },
};
static const Page k_controlsPage = { "CONTROLS", k_controlRows, (int32_t)(sizeof k_controlRows / sizeof k_controlRows[0]) };
_Static_assert(sizeof k_controlRows / sizeof k_controlRows[0] <= kRows, "a settings page holds kRows rows at most");

/* ===================================================================== VIDEO */

static PlatformInitOptions s_none;      /* (no options published: nothing to show, nothing kept) */
static PlatformInitOptions *O(void) { return g_arcadeOpts ? g_arcadeOpts : &s_none; }

static void winmode_show(char *o, int32_t c)
{
    static const char *const k[3] = { "WINDOWED", "FULLSCREEN", "EXCLUSIVE FULLSCREEN" };
    snprintf(o, (size_t)c, "%s", k[Platform_GetFullscreenMode()]);
}
static void winmode_change(int32_t dir)
{
    const PlatformFullscreenMode m = (PlatformFullscreenMode)step((int32_t)Platform_GetFullscreenMode(), dir, 3);
    Platform_SetFullscreenMode(m);
    O()->fullscreen = m;
    save();
}

static void scale_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%dX", Platform_GetWindowScale()); }
static void scale_change(int32_t dir)
{
    const int s = 1 + step(Platform_GetWindowScale() - 1, dir, 4);
    Platform_SetWindowScale(s);
    O()->win_scale = s;
    if (Platform_GetFullscreenMode() != PLATFORM_FULLSCREEN_NONE)
        note("THE WINDOW'S SIZE, WHEN IT IS ONE");
    save();
}

static void vsync_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(O()->vsync)); }
static void vsync_change(int32_t dir) { (void)dir; O()->vsync = !O()->vsync; later(); save(); }

static void wide_show(char *o, int32_t c)
{
    static const char *const k[3] = { "OFF", "ON", "STRETCH" };
    snprintf(o, (size_t)c, "%s", k[O()->widescreen >= 0 && O()->widescreen <= 2 ? O()->widescreen : 0]);
}
static void wide_change(int32_t dir) { O()->widescreen = step(O()->widescreen, dir, 3); later(); save(); }

static void scroll_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(O()->subpixel_scroll)); }
static void scroll_change(int32_t dir) { (void)dir; O()->subpixel_scroll = !O()->subpixel_scroll; later(); save(); }

static void scaling_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->scaling_smooth ? "SMOOTH" : "SHARP"); }
static void scaling_change(int32_t dir) { (void)dir; O()->scaling_smooth = !O()->scaling_smooth; later(); save(); }

static void monitor_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%d", O()->screen + 1); }
static void monitor_change(int32_t dir)
{
    int n = SDL_GetNumVideoDisplays();
    O()->screen = step(O()->screen, dir, n > 0 ? n : 1);
    later();
    save();
}

static void renderer_show(char *o, int32_t c)
{
    static const char *const k[3] = { "SOFTWARE", "GPU", "SDL" };
    snprintf(o, (size_t)c, "%s", k[O()->renderer >= 0 && O()->renderer <= 2 ? O()->renderer : 1]);
}
static void renderer_change(int32_t dir) { O()->renderer = (PlatformRendererMode)step((int32_t)O()->renderer, dir, 3); later(); save(); }

static void cursor_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", s_cursorSteady ? "STEADY" : "FLASHING"); }
static void cursor_change(int32_t dir)
{
    (void)dir;
    MenuLook_SetCursor(!s_cursorSteady);
    O()->menu_cursor = s_cursorSteady;
    save();
}

/* ---- launcher options (agent A): the SWOS United Launcher's, in the game ---- */

/* RESOLUTION: [video] resolution -- the render's SHAPE (swos_settings.c), auto (the display's) or
 * one of the common shapes; a hand-written WxH shows as it is and steps to AUTO. */
static const struct { const char *name; int w, h; } k_shapes[] = {
    { "AUTO", 0, 0 }, { "4:3", 1440, 1080 }, { "16:10", 1920, 1200 }, { "16:9", 1920, 1080 },
    { "21:9", 2560, 1080 }, { "32:9", 3840, 1080 },
};
enum { kShapes = (int)(sizeof k_shapes / sizeof k_shapes[0]) };

static int32_t shape_index(void)
{
    for (int32_t i = 0; i < kShapes; i++)
        if (O()->res_w == k_shapes[i].w && O()->res_h == k_shapes[i].h)
            return i;
    if (O()->res_w <= 0 || O()->res_h <= 0)
        return 0;
    return -1;
}

static void res_show(char *o, int32_t c)
{
    const int32_t i = shape_index();
    if (i >= 0)
        snprintf(o, (size_t)c, "%s", k_shapes[i].name);
    else
        snprintf(o, (size_t)c, "%dX%d", O()->res_w, O()->res_h);
}
static void res_change(int32_t dir)
{
    extern int Video_ResolutionChanged(const PlatformInitOptions *o, int dw, int dh);
    int32_t i = shape_index();
    int dw = 16, dh = 9;
    i = i < 0 ? 0 : step(i, dir, kShapes);
    O()->res_w = k_shapes[i].w;
    O()->res_h = k_shapes[i].h;
    if (O()->res_w > 0) {
        dw = O()->res_w;
        dh = O()->res_h;
    } else {
        SDL_DisplayMode dm;
        SDL_Window *w = SDL_GetKeyboardFocus();        /* (the game's window: it has the keys) */
        const int d = w ? SDL_GetWindowDisplayIndex(w) : O()->screen;
        if (SDL_GetDesktopDisplayMode(d >= 0 ? d : 0, &dm) == 0 && dm.h > 0) {
            dw = dm.w;
            dh = dm.h;
        }
    }
    if (Video_ResolutionChanged(O(), dw, dh))
        note(i ? "THE PICTURE'S SHAPE: MORE PITCH WHEN WIDER" : "THE DISPLAY'S OWN SHAPE");
    else
        note("THE PICTURE'S SHAPE, WITH WIDESCREEN ON");
    save();
}

/* AUTO CENTERING: [video] auto_centering (platform_sdl.c Platform_SetAutoCentering). */
static void centre_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(O()->auto_centering)); }
static void centre_change(int32_t dir)
{
    extern void Platform_SetAutoCentering(int on);
    (void)dir;
    O()->auto_centering = !O()->auto_centering;
    Platform_SetAutoCentering(O()->auto_centering);
    note("THE WINDOW KEPT IN THE MIDDLE OF ITS DISPLAY");
    save();
}

/* SHOW FPS: [video] show_fps (src/fps_overlay.c). */
static void fps_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(O()->show_fps)); }
static void fps_change(int32_t dir)
{
    extern void FpsOverlay_Set(int32_t on);
    (void)dir;
    O()->show_fps = !O()->show_fps;
    FpsOverlay_Set(O()->show_fps);
    note("THE FRAMES SHOWN A SECOND, TOP RIGHT");
    save();
}


/* ===================================================================== AUDIO */

extern uint16_t _menuMusic;
extern int _gNoAmigaSound;

static void volumes_apply(void)
{
    extern void AudioSDL_SetKindVolumes(int music, int chants, int commentary, int effects);
    extern void AudioSDL_SetMasterPercent(int percent);
    PlatformInitOptions *o = O();
    AudioSDL_SetMasterPercent(o->vol_master);
    AudioSDL_SetKindVolumes(o->vol_music, o->vol_chants, o->vol_commentary, o->vol_effects);
    save();
}

void SettingsMenus_VolumesApply(void) { volumes_apply(); }       /* (the pause menu's: mod_tv.c) */

static void vol_show(int v, char *o, int32_t c) { snprintf(o, (size_t)c, "%d%%", v); }
static void vol_change(int *v, int32_t dir)
{
    *v += 10 * dir;
    *v = *v < 0 ? 100 : *v > 100 ? 0 : *v;
    volumes_apply();
}
static void vola_show(char *o, int32_t c) { vol_show(O()->vol_master, o, c); }
static void vola_change(int32_t d) { vol_change(&O()->vol_master, d); }
static void volm_show(char *o, int32_t c) { vol_show(O()->vol_music, o, c); }
static void volc_show(char *o, int32_t c) { vol_show(O()->vol_chants, o, c); }
static void volt_show(char *o, int32_t c) { vol_show(O()->vol_commentary, o, c); }
static void vole_show(char *o, int32_t c) { vol_show(O()->vol_effects, o, c); }
static void volm_change(int32_t d) { vol_change(&O()->vol_music, d); }
static void volc_change(int32_t d) { vol_change(&O()->vol_chants, d); }
static void volt_change(int32_t d) { vol_change(&O()->vol_commentary, d); }
static void vole_change(int32_t d) { vol_change(&O()->vol_effects, d); }

static void menumusic_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(_menuMusic)); }
static void menumusic_change(int32_t dir)
{
    extern void ChangeMenuMusic(MenuEntry *entry);      /* OPTIONS' row: the music, and [options] */
    (void)dir;
    ChangeMenuMusic(entry_at(Page_note));
}

/* The menus' music again, in the style chosen: StopMusic, then the menu's song. */
static void music_restart(void)
{
    extern void StopMusic(void);
    extern void TryPlayMusic(void);
    if (!_menuMusic)
        return;
    StopMusic();
    TryPlayMusic();
}

static void sound_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", DosSound_Style() ? "PC" : "AMIGA"); }
static void sound_change(int32_t dir)
{
    (void)dir;
    if (_gNoAmigaSound) {
        note("NO AMIGA SOUND: THE SETUP MADE NONE");
        return;
    }
    DosSound_SetStyle(!DosSound_Style());
    O()->sound_style = DosSound_Style();
    save();
}

static void music_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", DosMusic_Style() ? "PC" : "AMIGA"); }
static void music_change(int32_t dir)
{
    (void)dir;
    if (_gNoAmigaSound) {
        note("NO AMIGA MUSIC: THE SETUP MADE NONE");
        return;
    }
    DosMusic_SetStyle(!DosMusic_Style());
    O()->music_style = DosMusic_Style();
    music_restart();
    save();
}

static void pcmusic_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", DosMusic_MenuRecording() ? "MP3" : "MIDI"); }
static void pcmusic_change(int32_t dir)
{
    (void)dir;
    DosMusic_SetMenuRecording(!DosMusic_MenuRecording());
    O()->menu_recording = DosMusic_MenuRecording();
    if (DosMusic_Style())
        music_restart();
    else
        note("WITH MUSIC: PC");
    save();
}

static void pctitle_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", DosMusic_TitleMidi() ? "MIDI" : "MP3"); }
static void pctitle_change(int32_t dir)
{
    (void)dir;
    DosMusic_SetTitleMidi(!DosMusic_TitleMidi());
    O()->title_midi = DosMusic_TitleMidi();
    note(DosMusic_Style() ? "FROM THE NEXT START" : "WITH MUSIC: PC; FROM THE NEXT START");
    save();
}

static void commentary_show(char *o, int32_t c)
{
    static const char *const k[3] = { "OFF", "ON", "AUTO" };
    snprintf(o, (size_t)c, "%s", k[O()->commentary >= 0 && O()->commentary <= 2 ? O()->commentary : 2]);
}
static void commentary_change(int32_t dir)
{
    O()->commentary = step(O()->commentary, dir, 3);
    DosSound_SetCommentary(O()->commentary);
    note(O()->commentary == 2 ? "AUTO: WITH THE PC SOUND" : "THE PC GAME'S COMMENTARY");
    save();
}

static void mono_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->audio_mono ? "MONO" : "STEREO"); }
static void mono_change(int32_t dir) { (void)dir; O()->audio_mono = !O()->audio_mono; later(); save(); }

static const Row k_audioRows[] = {
    { "MASTER VOLUME",          vola_show,       vola_change },
    { "MUSIC VOLUME",           volm_show,       volm_change },
    { "CROWD CHANTS VOLUME",    volc_show,       volc_change },
    { "COMMENTARY VOLUME",      volt_show,       volt_change },
    { "BALL AND WHISTLE",       vole_show,       vole_change },
    { "MENU MUSIC",             menumusic_show,  menumusic_change },
    { "MATCH SOUNDS",           sound_show,      sound_change },
    { "MUSIC",                  music_show,      music_change },
    { "PC MENU MUSIC",          pcmusic_show,    pcmusic_change },
    { "PC TITLE MUSIC",         pctitle_show,    pctitle_change },
    { "COMMENTARY",             commentary_show, commentary_change },
    { "OUTPUT",                 mono_show,       mono_change },
};
static const Page k_audioPage = { "SOUND", k_audioRows, (int32_t)(sizeof k_audioRows / sizeof k_audioRows[0]) };
_Static_assert(sizeof k_audioRows / sizeof k_audioRows[0] <= kRows, "a settings page holds kRows rows at most");

/* ===================================================================== GAMEPLAY */

static void style_show(char *o, int32_t c)
{
    static const char *const k[GAMEPLAY_STYLES] = { "AMIGA", "PC DOS", "XBOX", "AMIGA 60", "MOON" };
    snprintf(o, (size_t)c, "%s", k[_gGameplayStyle >= 0 && _gGameplayStyle < GAMEPLAY_STYLES ? _gGameplayStyle : 0]);
}
static void style_change(int32_t dir)
{
    extern void GameplayStyle_Set(int style, int persist);  /* OPTIONS' GAMEPLAY row (menus.c) */
    GameplayStyle_Set(step(_gGameplayStyle, dir, GAMEPLAY_STYLES), 1);
}

static void viewer_apply(void)
{
    extern void ReplayV2_ViewerConfigure(int32_t overlay, int32_t halfSpeed);
    ReplayV2_ViewerConfigure(O()->replay_frame_overlay, O()->replay_half_speed);
    save();
}

static void autosave_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(O()->replay_auto_save)); }
static void autosave_change(int32_t dir)
{
    (void)dir;
    O()->replay_auto_save = !O()->replay_auto_save;
    note(O()->replay_auto_save ? "A DATED COPY OF EVERY MATCH, FROM THE NEXT START"
                               : "LATEST.SRP ONLY, FROM THE NEXT START");
    save();
}

static void hlspeed_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->replay_half_speed ? "HALF" : "NORMAL"); }
static void hlspeed_change(int32_t dir) { (void)dir; O()->replay_half_speed = !O()->replay_half_speed; viewer_apply(); }

static void overlay_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(O()->replay_frame_overlay)); }
static void overlay_change(int32_t dir) { (void)dir; O()->replay_frame_overlay = !O()->replay_frame_overlay; viewer_apply(); }

/* ---- launcher options (agent A): the SWOS United Launcher's, in the game ---- */

#if SWOS_TWEAK_STRONGER_GK
/* SWOS 2020's --stronger-goalkeeper-ai: [tweaks] stronger_goalkeeper_ai (include/tweaks.h). Off
 * line only: online and in the rigs the original's keepers play whatever this says. */
static void keepers_show(char *o, int32_t c)
{
    snprintf(o, (size_t)c, "%s", (O()->tweaks & TWEAK_STRONGER_GOALKEEPER_AI) ? "STRONGER" :
             (O()->tweaks & TWEAK_STRONG_GOALKEEPERS) ? "STRONG" : "ORIGINAL");
}
static void keepers_change(int32_t dir)
{
    const int32_t was = (O()->tweaks & TWEAK_STRONGER_GOALKEEPER_AI) ? 2 : (O()->tweaks & TWEAK_STRONG_GOALKEEPERS) ? 1 : 0;
    const int32_t now = step(was, dir, 3);
    O()->tweaks &= ~(uint32_t)(TWEAK_STRONGER_GOALKEEPER_AI | TWEAK_STRONG_GOALKEEPERS);
    O()->tweaks |= now == 2 ? TWEAK_STRONGER_GOALKEEPER_AI : now == 1 ? TWEAK_STRONG_GOALKEEPERS : 0;
    Tweaks_Set(O()->tweaks);
    note(_gGameplayStyle == GAMEPLAY_DOS || _gGameplayStyle == GAMEPLAY_XBOX
         ? "THE AMIGA STYLES' KEEPERS; OFF LINE ONLY" : now == 2 ? "THEY REACH A STEP FURTHER; OFF LINE ONLY" : now == 1 ? "THEY REACH HALF A STEP FURTHER; OFF LINE ONLY" : "THE ORIGINAL GAME'S");
    save();
}
#endif

/* ARTWORK: [graphics] style amiga | dos | 2020 -- what the pitch, HUD and menus are drawn from
 * (main.c reads it before anything is loaded: from the next start). */
static int32_t art_index(void)
{
    if (!O()->dos_graphics)
        return 0;
    return strcmp(O()->dos_dir, "grafs_2020") == 0 ? 2 : 1;
}
static void art_show(char *o, int32_t c)
{
    static const char *const k[3] = { "AMIGA", "PC DOS", "SWOS 2020" };
    snprintf(o, (size_t)c, "%s", k[art_index()]);
}
static void art_change(int32_t dir)
{
    extern int swos_data_exists(const char *rel);
    const int32_t i = step(art_index(), dir, 3);
    O()->dos_graphics = i != 0;
    if (i)
        snprintf(O()->dos_dir, sizeof O()->dos_dir, "%s", i == 2 ? "grafs_2020" : "grafs_dos");
    if (i == 2 && !swos_data_exists("grafs_2020/pitch1.dat"))
        note("NO SWOS 2020 PITCHES: THE PC GAME'S; NEXT START");
    else
        later();
    save();
}

/* MENU LOOK: [mod.dosmenus] look amiga | pc -- the PC menu shading mod's (src/mod_dosmenus.c, which
 * follows it at once; F5 still flips it for the run). */
static void look_show(char *o, int32_t c)
{
    extern const char *ModApi_Setting(const char *slug, const char *key, const char *fallback);
    const char *v = ModApi_Setting("dosmenus", "look", PROJECT_MENU_LOOK_AMIGA ? "amiga" : "pc");
    snprintf(o, (size_t)c, "%s", strcmp(v, "pc") == 0 ? "PC DOS" : "AMIGA");
}
static void look_change(int32_t dir)
{
    extern const char *ModApi_Setting(const char *slug, const char *key, const char *fallback);
    extern int32_t ModApi_SetSetting(const char *slug, const char *key, const char *value);
    extern int32_t Mods_IsOn(const char *slug);
    extern int swos_data_exists(const char *rel);
    const char *v = ModApi_Setting("dosmenus", "look", PROJECT_MENU_LOOK_AMIGA ? "amiga" : "pc");
    (void)dir;
    ModApi_SetSetting("dosmenus", "look", strcmp(v, "pc") == 0 ? "amiga" : "pc");
    if (!Mods_IsOn("dosmenus"))
        note("THE PC MENU SHADING MOD IS OFF: OPTIONS, MODS");
    else if (!swos_data_exists("grafs_dos/FILL.256"))
        note("PC DOS NEEDS THE PC GAME'S DATA");
    else
        note("F5 SWITCHES IT TOO, FOR THIS RUN");
}

/* CPU TACTICS: [gameplay] cpu_tactics (src/tactics_expert.c). Off line only. */
static void tactics_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->cpu_tactics ? "EXPERT" : "NORMAL"); }
static void tactics_change(int32_t dir)
{
    extern void TacticsExpert_Set(int32_t expert);
    (void)dir;
    O()->cpu_tactics = !O()->cpu_tactics;
    TacticsExpert_Set(O()->cpu_tactics);
    note(O()->cpu_tactics ? "SWOS 2020'S IMPROVED FORMATIONS; OFF LINE ONLY" : "THE GAME'S OWN FORMATIONS");
    save();
}

/* START-UP: [general] skip_intro, skip_image_reels, no_load_pause (SWOS 2020's --no-intro,
 * --no-image-reels, --no-load-pause). */
static void intro_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->skip_intro ? "SKIP" : "PLAY"); }
static void intro_change(int32_t dir) { (void)dir; O()->skip_intro = !O()->skip_intro; later(); save(); }

static void reels_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->skip_image_reels ? "TITLE ONLY" : "ALL"); }
static void reels_change(int32_t dir)
{
    (void)dir;
    O()->skip_image_reels = !O()->skip_image_reels;
    note(O()->skip_image_reels ? "THE TITLE AND ITS TUNE ALONE; NEXT START" : "EVERY PICTURE; NEXT START");
    save();
}

static void loadpause_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->no_load_pause ? "OFF" : "ON"); }
static void loadpause_change(int32_t dir)
{
    extern int _gNoLoadPause;
    (void)dir;
    O()->no_load_pause = !O()->no_load_pause;
    _gNoLoadPause = O()->no_load_pause;
    note(O()->no_load_pause ? "THE STADIUM SCREEN GOES AT ONCE; OFF LINE ONLY" : "THE STADIUM SCREEN'S 3 SECONDS");
    save();
}


/* ===================================================================== DISPLAY OPTIONS
 * (launcher options, agent B; docs/RENDERING.md "DISPLAY OPTIONS") The SWOS United Launcher's look
 * options -- SWOS 2020's command-line flags -- in the game: the menus' opacity, the pixel filter,
 * the improved pitch palette ([video] in SWOS.ini, Platform_SetDisplayOptions:
 * at once), and the result display's and the scoreboard's settings, which are their mods'
 * ([mod.display2020], [mod.scoreboard]: OPTIONS -> MODS turns the mods on). All drawing only. */

static void display_apply(void)
{
    Platform_SetDisplayOptions(O());
    save();
}

static void opacity_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%d%%", O()->menu_opacity); }
static void opacity_change(int32_t dir)
{
    O()->menu_opacity = (int)step(O()->menu_opacity / 10, dir, 11) * 10;
    note("THE MENUS' BUTTONS OVER THE BACKDROP");
    display_apply();
}

static void filter_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", PixelFilter_Label(O()->pixel_filter)); }
static void filter_change(int32_t dir)
{
    O()->pixel_filter = (int)step(O()->pixel_filter, dir, PIXEL_FILTER_COUNT);
    note(O()->renderer == PLATFORM_RENDERER_ACCEL ? "NOT WITH A SHADER PRESET (RETRO TV)" : "THE GPU RENDERER ONLY");
    display_apply();
}

/* SWOS 2020's GK/REF CLASH KITS ([graphics] clash_kits, clash_kits.c): the keepers and the referee
 * in a colour that stands out against a dark kit. Taken at the next match's sprites. */
static void clashkits_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->clash_kits ? "ON" : "OFF"); }
/* Which kits are too alike ([graphics] kit_colours, kit_variants.h): EXTENDED judges by how alike the
 * colours look (CIEDE2000), ORIGINAL by the original's tables. */
static void kitcols_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->kit_colours ? "EXTENDED" : "ORIGINAL"); }
static void kitcols_change(int32_t dir)
{
    (void)dir;
    O()->kit_colours = !O()->kit_colours;
    KitVariants_SetRule(O()->kit_colours ? KIT_RULE_EXTENDED : KIT_RULE_ORIGINAL);
    note("WHICH KITS CLASH, FROM THE NEXT MATCH");
    save();
}

static void clashkits_change(int32_t dir)
{
    extern int32_t g_clashKits;
    (void)dir;
    O()->clash_kits = !O()->clash_kits;
    g_clashKits = O()->clash_kits;
    note("KEEPERS AND REFEREE, FROM THE NEXT MATCH");
    save();
}

static void pitchpal_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->improved_pitch_palette ? "IMPROVED" : "ORIGINAL"); }
static void pitchpal_change(int32_t dir)
{
    (void)dir;
    O()->improved_pitch_palette = !O()->improved_pitch_palette;
    note("WET AND SOFT PITCHES, FROM THE NEXT MATCH");
    display_apply();
}

/* A mod's setting, cycled through its choices (`choices` NULL: off / on). */
static void mod_setting_show(const char *slug, const char *key, const char *fallback, char *o, int32_t c)
{
    if (!Mods_IsOn(slug)) {
        snprintf(o, (size_t)c, "MOD OFF");
        return;
    }
    upper(o, c, ModApi_Setting(slug, key, fallback));
}
static void mod_setting_change(const char *slug, const char *key, const char *fallback,
                               const char *const *choices, int32_t n, int32_t dir)
{
    static const char *const k_onOff[2] = { "off", "on" };
    const char *now = ModApi_Setting(slug, key, fallback);
    int32_t at = 0;
    if (!choices) {
        choices = k_onOff;
        n = 2;
    }
    for (int32_t i = 0; i < n; i++)
        if (SDL_strcasecmp(now, choices[i]) == 0)
            at = i;
    ModApi_SetSetting(slug, key, choices[step(at, dir, n)]);
    note(Mods_IsOn(slug) ? "" : "TURN THE MOD ON IN OPTIONS, MODS");
}

static const char *const k_bands[3] = { "smooth", "game", "off" };
static const char *const k_corners[4] = { "top-left", "top-right", "bottom-left", "bottom-right" };
static void reskits_show(char *o, int32_t c)  { mod_setting_show("display2020", "kits", "on", o, c); }
static void reskits_change(int32_t d)         { mod_setting_change("display2020", "kits", "on", NULL, 0, d); }
static void resband_show(char *o, int32_t c)  { mod_setting_show("display2020", "band", "smooth", o, c); }
static void resband_change(int32_t d)         { mod_setting_change("display2020", "band", "smooth", k_bands, 3, d); }
static void board_show(char *o, int32_t c)    { mod_setting_show("scoreboard", "corner", "top-left", o, c); }
static void board_change(int32_t d)           { mod_setting_change("scoreboard", "corner", "top-left", k_corners, 4, d); }


/* ===================================================================== RULES
 * The tweaks that change the original's rules (include/tweaks.h): the contest fix and SWOS 2020's
 * league rules, ON by default; the stronger keepers and the CPU's tactics (launcher options).
 * Every one is OFF LINE ONLY: an online match, and the test rigs, play the original. */

#if SWOS_TWEAK_FIXES
static void tweak_flip(uint32_t bit)
{
    O()->tweaks ^= bit;
    Tweaks_Set(O()->tweaks);
    save();
}
static void contest_show(char *o, int32_t c)
{
    snprintf(o, (size_t)c, "%s", (O()->tweaks & TWEAK_CONTEST_OWN_RATINGS) ? "FIXED" : "ORIGINAL");
}
static void contest_change(int32_t dir)
{
    (void)dir;
    tweak_flip(TWEAK_CONTEST_OWN_RATINGS);
    note((O()->tweaks & TWEAK_CONTEST_OWN_RATINGS) ? "EACH SIDE RATED BY ITS MAN AT THE BALL; OFF LINE ONLY"
                                                    : "THE ORIGINAL RATES ONE SIDE BY A TEAM-MATE");
}
static void league_tweak(uint32_t bit, const char *on, const char *off)
{
    extern void TeamDb_ApplyLeagueTweaks(void);
    tweak_flip(bit);
    TeamDb_ApplyLeagueTweaks();
    note((O()->tweaks & bit) ? on : off);
}
static void lfix_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", (O()->tweaks & TWEAK_LEAGUE_CRASH_FIXES) ? "ON" : "OFF"); }
static void lfix_change(int32_t dir)
{
    (void)dir;
    league_tweak(TWEAK_LEAGUE_CRASH_FIXES, "LEAGUES FITTED TO THEIR TEAMS: NEW CAREERS", "THE ORIGINAL'S: NEW CAREERS");
}
static void lrules_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", (O()->tweaks & TWEAK_LEAGUE_RULES_2020) ? "SWOS 2020" : "ORIGINAL"); }
static void lrules_change(int32_t dir)
{
    (void)dir;
    league_tweak(TWEAK_LEAGUE_RULES_2020, "GREECE, ISRAEL, ITALY, SCOTLAND: NEW CAREERS", "THE ORIGINAL'S: NEW CAREERS");
}
static void points_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", (O()->tweaks & TWEAK_THREE_POINTS) ? "3" : "ORIGINAL"); }
static void points_change(int32_t dir)
{
    (void)dir;
    league_tweak(TWEAK_THREE_POINTS, "3 POINTS FOR A WIN: NEW CAREERS", "THE ORIGINAL'S: NEW CAREERS");
}
static void subs_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", (O()->tweaks & TWEAK_FIVE_SUBSTITUTES) ? "5 FROM 5" : "ORIGINAL"); }
static void subs_change(int32_t dir)
{
    (void)dir;
    league_tweak(TWEAK_FIVE_SUBSTITUTES, "5 SUBSTITUTES FROM 5: NEW CAREERS", "THE ORIGINAL'S: NEW CAREERS");
}
#endif

static void exact_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", O()->career_exact_continuation ? "ON" : "OFF"); }
static void exact_change(int32_t dir)
{
    extern void SaveJson_SetExactContinuation(int32_t on);
    (void)dir;
    O()->career_exact_continuation = !O()->career_exact_continuation;
    SaveJson_SetExactContinuation(O()->career_exact_continuation);
    save();
    note(O()->career_exact_continuation ? "A LOADED CAREER PLAYS ON EXACTLY AS IT WOULD HAVE"
                                        : "THE ORIGINAL'S: A LOADED CAREER PLAYS ON DIFFERENTLY");
}


/* ===================================================================== OPTIONS' own (menus.c, kept by options_keep) */

extern uint16_t _gameLength, _pitchType, _autoReplays, _autoSaveHighlights, _allPlayerTeamsEqual;
extern void Options_Keep(void);
extern const char _aFriendlyDiyGam[], _aFixPitchType[], _aAutoReplays[], _aAllPlayerTeams[], _aAutoSaveHighli[];
extern const char _a3Mins[], _a5Mins[], _a7Mins[], _a10Mins[];
extern const char _aSeasonal[], _aRandom[], _aFrozen[], _aMuddy[], _aWet[], _aSoft[], _aNormal[], _aDry[], _aHard[];

static void words(char *o, int32_t c, const char *own)      /* (the game's words, in the language chosen) */
{
    const char *t = tr_ptr(own);
    snprintf(o, (size_t)c, "%s", t ? t : own);
}

static void length_show(char *o, int32_t c)
{
    static const char *const k[4] = { _a3Mins, _a5Mins, _a7Mins, _a10Mins };
    words(o, c, k[_gameLength & 3]);
}
static void length_change(int32_t dir) { _gameLength = (uint16_t)step(_gameLength, dir, 4); note("CAREER MATCHES ARE ALWAYS 3 MINUTES"); Options_Keep(); }

static void pitch_show(char *o, int32_t c)
{
    static const char *const k[9] = { _aSeasonal, _aRandom, _aFrozen, _aMuddy, _aWet, _aSoft, _aNormal, _aDry, _aHard };
    words(o, c, k[step((int16_t)_pitchType + 2, 0, 9)]);
}
static void pitch_change(int32_t dir) { _pitchType = (uint16_t)(step((int16_t)_pitchType + 2, dir, 9) - 2); Options_Keep(); }

static void equal_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(_allPlayerTeamsEqual)); }
static void equal_change(int32_t dir) { (void)dir; _allPlayerTeamsEqual ^= 1; Options_Keep(); }
static void replays_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(_autoReplays)); }
static void replays_change(int32_t dir) { (void)dir; _autoReplays ^= 1; Options_Keep(); }
static void keephl_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(_autoSaveHighlights)); }
static void keephl_change(int32_t dir) { (void)dir; _autoSaveHighlights ^= 1; Options_Keep(); }

/* ===================================================================== the pages, by subject (SuperSWOS) */

static const Row k_matchRows[] = {
    { _aFriendlyDiyGam,          length_show,   length_change },
    { _aFixPitchType,            pitch_show,    pitch_change },
    { "GAME STYLE",              style_show,    style_change },
#if SWOS_TWEAK_STRONGER_GK
    { "GOALKEEPERS",             keepers_show,  keepers_change },
#endif
    { "CPU TACTICS",             tactics_show,  tactics_change },
#if SWOS_TWEAK_FIXES
    { "BALL CONTEST",            contest_show,  contest_change },
    { "SUBSTITUTES",             subs_show,     subs_change },
#endif
    { _aAllPlayerTeams,          equal_show,    equal_change },
    { "PRE-MATCH PAUSE",         loadpause_show, loadpause_change },
};
_Static_assert(sizeof k_matchRows / sizeof k_matchRows[0] <= kRows, "match: settingsPage.json's rows");
static const Page k_matchPage = { "MATCH", k_matchRows, (int32_t)(sizeof k_matchRows / sizeof k_matchRows[0]) };

static const Row k_replayRows[] = {
    { _aAutoReplays,             replays_show,  replays_change },
    { _aAutoSaveHighli,          keephl_show,   keephl_change },
    { "AUTO SAVE REPLAYS",       autosave_show, autosave_change },
    { "HIGHLIGHT DEFAULT SPEED", hlspeed_show,  hlspeed_change },
};
_Static_assert(sizeof k_replayRows / sizeof k_replayRows[0] <= kRows, "replay: settingsPage.json's rows");
static const Page k_replayPage = { "REPLAYS", k_replayRows, (int32_t)(sizeof k_replayRows / sizeof k_replayRows[0]) };

/* An autosave after every match of a career, one for each world (save_menu.c): the superswos mod's setting. */
static void caresave_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", ModApi_SettingInt("superswos", "autosave", 1) ? "AFTER EVERY MATCH" : "OFF"); }
static void caresave_change(int32_t dir)
{
    (void)dir;
    ModApi_SetSetting("superswos", "autosave", ModApi_SettingInt("superswos", "autosave", 1) ? "off" : "on");
}

static const Row k_leagueRows[] = {
    { "CAREER AUTOSAVE",         caresave_show, caresave_change },
#if SWOS_TWEAK_FIXES
    { "LEAGUE RULES",            lrules_show,   lrules_change },
    { "POINTS FOR A WIN",        points_show,   points_change },
    { "LEAGUE CRASH FIXES",      lfix_show,     lfix_change },
#endif
    { "CAREER EXACT LOADS",      exact_show,    exact_change },
};
_Static_assert(sizeof k_leagueRows / sizeof k_leagueRows[0] <= kRows, "league: settingsPage.json's rows");
static const Page k_leaguePage = { "LEAGUES AND CAREERS", k_leagueRows, (int32_t)(sizeof k_leagueRows / sizeof k_leagueRows[0]) };

static const Row k_screenRows[] = {
    { "WINDOW MODE",        winmode_show,  winmode_change },
    { "WINDOW SCALE",       scale_show,    scale_change },
    { "RESOLUTION",         res_show,      res_change },
    { "WIDESCREEN",         wide_show,     wide_change },
    { "MONITOR",            monitor_show,  monitor_change },
    { "AUTO CENTERING",     centre_show,   centre_change },
    { "SCALING",            scaling_show,  scaling_change },
    { "SMOOTH SCROLLING",   scroll_show,   scroll_change },
    { "VSYNC",              vsync_show,    vsync_change },
    { "RENDERER",           renderer_show, renderer_change },
    { "SHOW FPS",           fps_show,      fps_change },
    { "FRAME INFO OVERLAY",      overlay_show,  overlay_change },
};
_Static_assert(sizeof k_screenRows / sizeof k_screenRows[0] <= kRows, "screen: settingsPage.json's rows");
static const Page k_screenPage = { "SCREEN", k_screenRows, (int32_t)(sizeof k_screenRows / sizeof k_screenRows[0]) };

static const Row k_graphicsRows[] = {
    { "ARTWORK",                 art_show,      art_change },
    { "KIT COLOURS",        kitcols_show,  kitcols_change },
    { "GK/REF CLASH KITS",  clashkits_show, clashkits_change },
    { "PITCH PALETTE",      pitchpal_show, pitchpal_change },
    { "SCOREBOARD",         board_show,    board_change },
    { "KITS ON THE RESULT", reskits_show,  reskits_change },
    { "RESULT BAND",        resband_show,  resband_change },
    { "PIXEL FILTER",       filter_show,   filter_change },
};
_Static_assert(sizeof k_graphicsRows / sizeof k_graphicsRows[0] <= kRows, "graphics: settingsPage.json's rows");
static const Page k_graphicsPage = { "GRAPHICS", k_graphicsRows, (int32_t)(sizeof k_graphicsRows / sizeof k_graphicsRows[0]) };

/* The line on the main menu when there is a newer SuperSWOS (update_notice.c): the superswos mod's setting, which has no page. */
static void newer_show(char *o, int32_t c) { snprintf(o, (size_t)c, "%s", on_off(ModApi_SettingInt("superswos", "updates", 1))); }
static void newer_change(int32_t dir)
{
    (void)dir;
    ModApi_SetSetting("superswos", "updates", ModApi_SettingInt("superswos", "updates", 1) ? "off" : "on");
    later();
}

static const Row k_menusRows[] = {
    { "MENU LOOK",               look_show,     look_change },
    { "MENU OPACITY",       opacity_show,  opacity_change },
    { "MENU CURSOR",        cursor_show,   cursor_change },
#ifdef SWOS_MOBILE_BUILD
    { "KEYBOARD KEYS",            keys_show,       keys_change },
#else
    { "MOUSE POINTER",      pointer_show,  pointer_change },     /* (from CONTROLS: it has CALL BENCH twice) */
#endif
    { "SKIP INTRO",              intro_show,    intro_change },
    { "INTRO PICTURES",          reels_show,    reels_change },
    { "NEW VERSION NOTICE",     newer_show,    newer_change },
};
_Static_assert(sizeof k_menusRows / sizeof k_menusRows[0] <= kRows, "menus: settingsPage.json's rows");
static const Page k_menusPage = { "MENUS", k_menusRows, (int32_t)(sizeof k_menusRows / sizeof k_menusRows[0]) };

/* ===================================================================== OPTIONS (the hub) */

static void page_show(const Page *page)
{
    uint8_t *menu = MenuJson_Load(SETTINGS_PAGE_NAME);
    if (!menu) {
        fprintf(stderr, "[settings] cannot show %s\n", SETTINGS_PAGE_NAME);
        return;
    }
    s_page = page;
    note("FIRE OR RIGHT CHANGES A SETTING, LEFT GOES BACK");
    ShowMenu(menu);
}

enum { Hub_header, Hub_help, Hub_first, Hub_mods = Hub_first + 3, Hub_world, Hub_subjects, Hub_language = Hub_subjects + 8, Hub_restart, Hub_setup, Hub_exit };

enum { HUB_LIT = 5, HUB_DARK = 7 };
static int32_t s_hubModsOn;
static char s_hubMods[24], s_hubWorld[40], s_hubLanguage[40];

/* What the button under the cursor holds. */
static const char *hub_help(void)
{
    static const char *const k[] = {
        "THE LOOK OF THE GAME: AS IT WAS IN THE NINETIES", "THE LOOK OF THE GAME: TV STYLE, ORIGINAL PLAYERS", "THE LOOK OF THE GAME: TV STYLE, ALL IN FINER DETAIL",
        "NEW KITS, HAIR, WEATHER AND ALL THE OTHERS", "THE TEAMS AND PLAYERS YOU PLAY WITH",
        "GAME LENGTH, PITCH TYPE, GOALKEEPERS, SUBSTITUTES", "REPLAYS AND HIGHLIGHTS", "LEAGUE RULES, POINTS FOR A WIN, CAREER AUTOSAVE",
        "JOYPADS, KEYS, CALLING THE BENCH", "VOLUMES, MUSIC, COMMENTARY", "FULL SCREEN, WIDESCREEN, RESOLUTION",
        "KITS, PITCH COLOURS, SCOREBOARD", "MENU LOOK, POINTER, SKIP INTRO",
        "THE LANGUAGE OF THE MENUS", "START THE GAME AGAIN", "INSTALL WORLDS AND GAME DATA",
    };
    const Menu *menu = (const Menu *)_currentMenu;
    for (int32_t i = 0; i < (int32_t)(sizeof k / sizeof k[0]); i++)
        if (menu->selectedEntry == entry_at(Hub_first + i))
            return k[i];
    return "";
}

static void hub_up_down(int32_t ordinal, int32_t up, int32_t down)
{
    entry_at(ordinal)->upEntry = (int8_t)up;
    entry_at(ordinal)->downEntry = (int8_t)down;
}

static void hub_refresh(void)
{
    extern uint16_t _languageOption;
    extern const char _aOptions[], _aLanguageOption[], _aModsOption[];
    extern const char *World_ButtonLabel(void);
    static const char *const kLanguages[] = { "ENGLISH", "DEUTSCH", "FRANCAIS", "ESPANOL", "ITALIANO", "NEDERLANDS" };
    char word[24];
    entry_at(Hub_header)->fg = (uintptr_t)_aOptions;
    words(word, sizeof word, _aModsOption);
    if (s_hubModsOn)
        snprintf(s_hubMods, sizeof s_hubMods, "%.10s: %d ON", word, (int)s_hubModsOn);
    else
        snprintf(s_hubMods, sizeof s_hubMods, "%s", word);
    snprintf(s_hubWorld, sizeof s_hubWorld, "%s", World_ButtonLabel());
    words(word, sizeof word, _aLanguageOption);
    snprintf(s_hubLanguage, sizeof s_hubLanguage, "%.12s: %s", word, kLanguages[_languageOption < 6 ? _languageOption : 0]);
    {   /* the look that is on is lit, the others dark (none: a mix of his own, made in MODS) */
        extern int32_t ModsMenu_Look(void);
        const int32_t look = ModsMenu_Look();
        for (int32_t i = 0; i < 3; i++)
            entry_at(Hub_first + i)->bgColor = i == look ? HUB_LIT : HUB_DARK;
    }
    entry_at(Hub_mods)->fg = (uintptr_t)s_hubMods;
    entry_at(Hub_world)->fg = (uintptr_t)s_hubWorld;
    entry_at(Hub_language)->fg = (uintptr_t)s_hubLanguage;
    entry_at(Hub_help)->fg = (uintptr_t)hub_help();
}

static void settingsMenu_OnInit(void)
{
    extern int32_t Main_CanRelaunch(void), AssetsCheck_FindSetup(char *out, uint32_t cap);
    char path[1024];
    const int32_t setup = AssetsCheck_FindSetup(path, (uint32_t)sizeof path), again = Main_CanRelaunch();
    entry_at(Hub_setup)->isInvisible = !setup;          /* (only when OpenSWOS Setup is beside the game) */
    entry_at(Hub_restart)->isInvisible = !again;        /* (a phone or a browser cannot) */
    if (!again) {
        entry_at(Hub_language)->rightEntry = -1;
        hub_up_down(Hub_language - 1, Hub_language - 3, setup ? Hub_setup : Hub_exit);
    }
    hub_up_down(Hub_language, Hub_language - 2, setup ? Hub_setup : Hub_exit);
    if (again)
        hub_up_down(Hub_restart, Hub_language - 1, setup ? Hub_setup : Hub_exit);
    entry_at(Hub_exit)->upEntry = (int8_t)(setup ? Hub_setup : Hub_language);
    extern int32_t ModsMenu_CountOn(void);
    s_hubModsOn = ModsMenu_CountOn();
#if !SWOS_WORLDS
    entry_at(Hub_world)->isInvisible = 1;
#endif
    hub_refresh();
}
static void settingsMenu_OnDraw(void) { hub_refresh(); }
static void hub_look(int32_t look)
{
    extern void ModsMenu_SetLook(int32_t look);
    extern int32_t ModsMenu_CountOn(void);
    ModsMenu_SetLook(look);
    s_hubModsOn = ModsMenu_CountOn();
    hub_refresh();
}
static void settingsMenu_lookOriginal_OnSelect(void) { hub_look(0); }
static void settingsMenu_lookSuper_OnSelect(void)    { hub_look(1); }
static void settingsMenu_lookHd_OnSelect(void)       { hub_look(2); }
static void settingsMenu_match_OnSelect(void)    { page_show(&k_matchPage); }
static void settingsMenu_replays_OnSelect(void)  { page_show(&k_replayPage); }
static void settingsMenu_leagues_OnSelect(void)  { page_show(&k_leaguePage); }
static void settingsMenu_controls_OnSelect(void) { page_show(&k_controlsPage); }
static void settingsMenu_sound_OnSelect(void)    { page_show(&k_audioPage); }
static void settingsMenu_screen_OnSelect(void)   { page_show(&k_screenPage); }
static void settingsMenu_graphics_OnSelect(void) { page_show(&k_graphicsPage); }
static void settingsMenu_menus_OnSelect(void)    { page_show(&k_menusPage); }
static void settingsMenu_mods_OnSelect(void)     { extern void ModsMenu_Show(void); ModsMenu_Show(); }
static void settingsMenu_world_OnSelect(void)    { extern void ChangeWorld(MenuEntry *entry); ChangeWorld(entry_at(Hub_world)); }
static void settingsMenu_language_OnSelect(void) { extern void ChangeLanguage(MenuEntry *entry); ChangeLanguage(entry_at(Hub_language)); }
static void settingsMenu_restart_OnSelect(void)  { extern int32_t Options_Restart(const char *title, const char *why); Options_Restart("Restart game", NULL); }
static void settingsMenu_setup_OnSelect(void)    { extern void LaunchSetupSelected(void); LaunchSetupSelected(); }
static void settingsMenu_exit_OnSelect(void)     { SetExitMenuFlag(); }

/* ===================================================================== CONTROLLER SETUP */

enum {                                      /* joypadConfigMenu.json's entries */
    Jpc_header = 0,
    Jpc_name = 15, Jpc_guid, Jpc_id, Jpc_numButtons, Jpc_numAxes, Jpc_powerLevel, Jpc_rawX, Jpc_rawY,
    Jpc_fireButton, Jpc_benchButton, Jpc_deadZoneXPos, Jpc_deadZoneYPos, Jpc_deadZoneXNeg, Jpc_deadZoneYNeg,
    Jpc_decYNeg, Jpc_yNegPercentage, Jpc_incYNeg,
    Jpc_decYPos, Jpc_yPosPercentage, Jpc_incYPos,
    Jpc_incXNeg, Jpc_xNegPercentage, Jpc_decXNeg,
    Jpc_incXPos, Jpc_xPosPercentage, Jpc_decXPos,
    Jpc_exit,
    Jpc_stickAxesLabel, Jpc_stickAxes,      /* OpenSWOS's: STICK (GitHub issue 28) */
    Jpc_kNumEntries
};
/* joypadConfig.mnu's exports: the cut-off box. */
enum { kBoxX1 = 160, kBoxY1 = 60, kBoxX2 = 280, kBoxY2 = 166 };
/* InputSDL_PadCut's k: x+, x-, y+, y- */
enum { CUT_XP, CUT_XN, CUT_YP, CUT_YN };

static char s_jpcName[64], s_jpcGuid[40], s_jpcHeader[48];
static char s_jpcNum[5][16];            /* id, buttons, axes, raw x, raw y */
static const char *s_jpcPower = "";
static char s_jpcButtons[2][24], s_jpcCut[4][12], s_jpcPct[4][8];
static const char *s_jpcStick = "";
/* STICK's values, by InputSDL_PadStick's bits (1 flip X, 2 flip Y, 4 swap -- the swap first). */
static const char *const k_stickNames[8] = {
    "NORMAL", "FLIP L/R", "FLIP U/D", "FLIP ALL", "SWAP", "SWAP+L/R", "SWAP+U/D", "SWAP+ALL",
};
static int  s_jpcDirs[4];               /* up, down, left, right: what the stick reads */

static int cut_pct(int k)
{
    const int c = InputSDL_PadCut(s_setupDev, k);
    return c ? c : InputSDL_StickDeadzonePercent();
}

static void jpc_values(void)
{
    char guid[33];
    int id, buttons, axes, rawX, rawY, k;
    if (!InputSDL_DeviceOpen(s_setupDev))
        return;
    InputSDL_DeviceInfo(s_setupDev, guid, &id, &buttons, &axes, &s_jpcPower, &rawX, &rawY, s_jpcDirs);
    {
        char label[64];
        InputSDL_DeviceLabel(s_setupDev, label, sizeof label);
        upper(s_jpcName, sizeof s_jpcName, label);
    }
    upper(s_jpcGuid, sizeof s_jpcGuid, guid);
    snprintf(s_jpcNum[0], sizeof s_jpcNum[0], "%d", id);
    snprintf(s_jpcNum[1], sizeof s_jpcNum[1], "%d", buttons);
    snprintf(s_jpcNum[2], sizeof s_jpcNum[2], "%d", axes);
    snprintf(s_jpcNum[3], sizeof s_jpcNum[3], "%d", rawX);
    snprintf(s_jpcNum[4], sizeof s_jpcNum[4], "%d", rawY);
    for (k = 0; k < 2; k++) {
        char nm[24];
        InputSDL_PadButtonName(s_setupDev, k, InputSDL_PadButton(s_setupDev, k), nm, sizeof nm);
        upper(s_jpcButtons[k], sizeof s_jpcButtons[k], nm);
    }
    s_jpcStick = k_stickNames[InputSDL_PadStick(s_setupDev) & 7];
    for (k = 0; k < 4; k++) {
        const int pct = cut_pct(k);
        /* SWOS 2020 shows each cut-off as the axis value it is, and its percent in the box. */
        snprintf(s_jpcCut[k], sizeof s_jpcCut[k], "%d", (k == CUT_XN || k == CUT_YN ? -1 : 1) * 32767 * pct / 100);
        snprintf(s_jpcPct[k], sizeof s_jpcPct[k], "%d%%", pct);
    }
}

static void jpc_texts(void)
{
    static const int32_t cutEntry[4] = { Jpc_deadZoneXPos, Jpc_deadZoneXNeg, Jpc_deadZoneYPos, Jpc_deadZoneYNeg };
    static const int32_t pctEntry[4] = { Jpc_xPosPercentage, Jpc_xNegPercentage, Jpc_yPosPercentage, Jpc_yNegPercentage };
    int32_t k;
    entry_at(Jpc_header)->fg = (uintptr_t)(s_jpcHeader[0] ? s_jpcHeader : "CONTROLLER SETUP");
    entry_at(Jpc_name)->fg = (uintptr_t)s_jpcName;
    entry_at(Jpc_guid)->fg = (uintptr_t)s_jpcGuid;
    entry_at(Jpc_id)->fg = (uintptr_t)s_jpcNum[0];
    entry_at(Jpc_numButtons)->fg = (uintptr_t)s_jpcNum[1];
    entry_at(Jpc_numAxes)->fg = (uintptr_t)s_jpcNum[2];
    entry_at(Jpc_powerLevel)->fg = (uintptr_t)s_jpcPower;
    entry_at(Jpc_rawX)->fg = (uintptr_t)s_jpcNum[3];
    entry_at(Jpc_rawY)->fg = (uintptr_t)s_jpcNum[4];
    entry_at(Jpc_fireButton)->fg = (uintptr_t)s_jpcButtons[0];
    entry_at(Jpc_benchButton)->fg = (uintptr_t)s_jpcButtons[1];
    entry_at(Jpc_stickAxes)->fg = (uintptr_t)s_jpcStick;
    for (k = 0; k < 4; k++) {
        entry_at(cutEntry[k])->fg = (uintptr_t)s_jpcCut[k];
        entry_at(pctEntry[k])->fg = (uintptr_t)s_jpcPct[k];
    }
}

/* The box (SWOS 2020's drawDeadZoneBox): the stick's whole travel, its cut-offs as the inner
 * rectangle, and each quarter lit while the stick is in it -- outside the cut-offs (it counts)
 * or inside (it does not). In the menu's own colours: 14 green, 10 red, 13 / 3 blue, 1 the frame. */
static void fill(int x1, int y1, int x2, int y2, int colour)
{
    if (x2 > x1 && y2 > y1)
        DrawMenuItemBackground((uint16_t)colour, (uint16_t)x1, (uint16_t)y1, (uint16_t)(x2 - x1), (uint16_t)(y2 - y1));
}

static void jpc_box(void)
{
    const int cx = kBoxX1 + (kBoxX2 - kBoxX1 + 1) / 2, cy = kBoxY1 + (kBoxY2 - kBoxY1 + 1) / 2;
    const int up = s_jpcDirs[0], down = s_jpcDirs[1], left = s_jpcDirs[2], right = s_jpcDirs[3];
    const int any = up || down || left || right;
    const int x1 = cx - (cx - kBoxX1) * cut_pct(CUT_XN) / 100, x2 = cx + (kBoxX2 - cx) * cut_pct(CUT_XP) / 100;
    const int y1 = cy - (cy - kBoxY1) * cut_pct(CUT_YN) / 100, y2 = cy + (kBoxY2 - cy) * cut_pct(CUT_YP) / 100;
    int rawX = 0, rawY = 0;
    sscanf(s_jpcNum[3], "%d", &rawX);
    sscanf(s_jpcNum[4], "%d", &rawY);
    InputSDL_PadStickTurn(s_setupDev, &rawX, &rawY);     /* (where the game has it: STICK applied) */
    /* the quarters: lit green where the stick reads a direction, red where it sits in the cut-off */
    fill(kBoxX1, kBoxY1, cx, cy, (up || left) ? 14 : 13);
    fill(cx, kBoxY1, kBoxX2, cy, (up || right) ? 14 : 13);
    fill(kBoxX1, cy, cx, kBoxY2, (down || left) ? 14 : 13);
    fill(cx, cy, kBoxX2, kBoxY2, (down || right) ? 14 : 13);
    fill(x1, y1, x2, y2, !any && (rawX || rawY) ? 10 : 3);
    /* the frame and the cross */
    fill(kBoxX1, kBoxY1, kBoxX2 + 1, kBoxY1 + 1, 1);
    fill(kBoxX1, kBoxY2, kBoxX2 + 1, kBoxY2 + 1, 1);
    fill(kBoxX1, kBoxY1, kBoxX1 + 1, kBoxY2 + 1, 1);
    fill(kBoxX2, kBoxY1, kBoxX2 + 1, kBoxY2 + 1, 1);
    fill(cx, kBoxY1, cx + 1, kBoxY2, 1);
    fill(kBoxX1, cy, kBoxX2, cy + 1, 1);
    /* where the stick is */
    {
        const int px = cx + (int)((int64_t)rawX * (kBoxX2 - cx) / 32768);
        const int py = cy + (int)((int64_t)rawY * (kBoxY2 - cy) / 32768);
        fill(px - 1, py - 1, px + 2, py + 2, 2);
    }
}

static void joypadConfig_joypadConfigMenuOnInit(void)
{
    jpc_values();
    jpc_texts();
}

static void joypadConfig_joypadConfigMenuOnDraw(void)
{
    if (!InputSDL_DeviceOpen(s_setupDev)) {     /* (unplugged: SWOS 2020 leaves too) */
        SetExitMenuFlag();
        return;
    }
    jpc_values();
    jpc_texts();
    jpc_box();
}

/* FIRE / BENCH (SWOS 2020's selectButton): the next button pressed on this pad. ESC leaves it,
 * BACKSPACE gives back the default. */
static void jpc_select(int bench)
{
    int dev = -1, button = -1, done = 0;
    MenuEntry *h = entry_at(Jpc_header);
    snprintf(s_jpcHeader, sizeof s_jpcHeader, "PRESS THE %s BUTTON", bench ? "BENCH" : "FIRE");
    h->fg = (uintptr_t)s_jpcHeader;
    CallDrawMenuItem(h);
    InputSDL_PadPressBegin();
    InputSDL_CaptureKey(1);
    while (!done) {
        const int32_t key = InputSDL_CapturedKey();
        MenuCheckControls();
        extern uint16_t _quitToDos;
        if (!InputSDL_DeviceOpen(s_setupDev) || _quitToDos)     /* (_quitToDos: the window closed) */
            break;
        if (key == SDL_SCANCODE_ESCAPE)
            break;
        if (key == SDL_SCANCODE_BACKSPACE || key == SDL_SCANCODE_DELETE) {
            InputSDL_SetPadButton(s_setupDev, bench, -1);
            done = 1;
        } else if (key != SDL_SCANCODE_UNKNOWN)
            InputSDL_CaptureKey(1);
        if (!done && InputSDL_PadPressPoll(s_setupDev, &dev, &button)) {
            if (InputSDL_SetPadButton(s_setupDev, bench, button) != 0) {
                snprintf(s_jpcHeader, sizeof s_jpcHeader, "NOT THAT ONE: AGAIN");
                CallDrawMenuItem(h);
                continue;
            }
            done = 1;
        }
        CallDrawMenuItem(h);
    }
    InputSDL_CaptureKey(0);
    s_jpcHeader[0] = '\0';
    release_wait();
    save();
}

static void joypadConfig_selectFireButton(void)  { jpc_select(0); }
static void joypadConfig_selectBenchButton(void) { jpc_select(1); }

/* A cut-off by `by` percent (the +/- boxes: 1; fire on the value: 5, round from 95 to 5). */
static void jpc_cut(int k, int by)
{
    int v = cut_pct(k) + by;
    if (by == 5 && v > 95)
        v = 5;
    v = v < 5 ? 5 : v > 95 ? 95 : v;
    InputSDL_SetPadCut(s_setupDev, k, v);
    save();
}

/* STICK: fire steps through the eight (NORMAL, the flips, then the same swapped). */
static void joypadConfig_selectStickAxes(void)
{
    InputSDL_SetPadStick(s_setupDev, (InputSDL_PadStick(s_setupDev) + 1) & 7);
    save();
}

static void joypadConfig_enterDeadZoneXPos(void) { jpc_cut(CUT_XP, 5); }
static void joypadConfig_enterDeadZoneXNeg(void) { jpc_cut(CUT_XN, 5); }
static void joypadConfig_enterDeadZoneYPos(void) { jpc_cut(CUT_YP, 5); }
static void joypadConfig_enterDeadZoneYNeg(void) { jpc_cut(CUT_YN, 5); }
static void joypadConfig_increaseXPos(void)      { jpc_cut(CUT_XP, 1); }
static void joypadConfig_decreaseXPos(void)      { jpc_cut(CUT_XP, -1); }
static void joypadConfig_increaseXNeg(void)      { jpc_cut(CUT_XN, 1); }
static void joypadConfig_decreaseXNeg(void)      { jpc_cut(CUT_XN, -1); }
static void joypadConfig_increaseYPos(void)      { jpc_cut(CUT_YP, 1); }
static void joypadConfig_decreaseYPos(void)      { jpc_cut(CUT_YP, -1); }
static void joypadConfig_increaseYNeg(void)      { jpc_cut(CUT_YN, 1); }
static void joypadConfig_decreaseYNeg(void)      { jpc_cut(CUT_YN, -1); }

/* ===================================================================== F6: quick save */

/* SWOS 2020's F6 (controls.cpp:2202): in a menu, with a game in progress, the SAVE of the main
 * menu without going back to it. SWOS 2020 does not offer it on the main menu (which has SAVE),
 * in a continue/abort question, or on PLAY MATCH once the match is played; here, neither on
 * PLAY MATCH at all (a fixture half set up), nor during the season's turn, a text field, a
 * dialog, or --career-golden's run. */
void SettingsMenus_MenuFrame(void)
{
    extern uint16_t _gameType;
    extern uint16_t _seasonUpdateInProgress;
    extern volatile uint16_t _gTextInputActive;
    extern uint8_t _saveFileTitle[];
    extern int32_t Menu_IsMainMenu(void);
    extern void PlayMatchMenuInit(void);
    extern void QuickSave_FromMenu(void);
    extern int32_t CareerAutopilot_Active(void);
    static int32_t s_busy;
    const Menu *menu = (const Menu *)_currentMenu;

    if (!InputSDL_TakeQuickSave() || s_busy)
        return;
    if (_gameType == 0 || !_saveFileTitle[0] || Menu_IsMainMenu() || _seasonUpdateInProgress ||
        _gTextInputActive || (menu && menu->onInit == (MenuVoidFn)PlayMatchMenuInit) || CareerAutopilot_Active()) {
        fprintf(stderr, "[quicksave] F6: not here\n");
        return;
    }
    fprintf(stderr, "[quicksave] F6: %s\n", (const char *)_saveFileTitle);
    s_busy = 1;
    QuickSave_FromMenu();
    s_busy = 0;
    _shortFire = 0;                 /* (the dialog's last press is not this menu's) */
    InputSDL_ClearKeyState();
}

/* ===================================================================== registration */

#define HANDLER(fn) { #fn, (void *)fn, SYM_FUNC }

static const MenuSymbol k_handlers[] = {
    HANDLER(settingsMenu_OnInit),
    HANDLER(settingsMenu_OnDraw),
    HANDLER(settingsMenu_lookOriginal_OnSelect),
    HANDLER(settingsMenu_lookSuper_OnSelect),
    HANDLER(settingsMenu_lookHd_OnSelect),
    HANDLER(settingsMenu_match_OnSelect),
    HANDLER(settingsMenu_replays_OnSelect),
    HANDLER(settingsMenu_leagues_OnSelect),
    HANDLER(settingsMenu_controls_OnSelect),
    HANDLER(settingsMenu_sound_OnSelect),
    HANDLER(settingsMenu_screen_OnSelect),
    HANDLER(settingsMenu_graphics_OnSelect),
    HANDLER(settingsMenu_menus_OnSelect),
    HANDLER(settingsMenu_mods_OnSelect),
    HANDLER(settingsMenu_world_OnSelect),
    HANDLER(settingsMenu_language_OnSelect),
    HANDLER(settingsMenu_restart_OnSelect),
    HANDLER(settingsMenu_setup_OnSelect),
    HANDLER(settingsMenu_exit_OnSelect),
    HANDLER(settingsPage_OnInit),
    HANDLER(settingsPage_OnDraw),
    HANDLER(settingsPage_row0_OnSelect),
    HANDLER(settingsPage_row1_OnSelect),
    HANDLER(settingsPage_row2_OnSelect),
    HANDLER(settingsPage_row3_OnSelect),
    HANDLER(settingsPage_row4_OnSelect),
    HANDLER(settingsPage_row5_OnSelect),
    HANDLER(settingsPage_row6_OnSelect),
    HANDLER(settingsPage_row7_OnSelect),
    HANDLER(settingsPage_row8_OnSelect),
    HANDLER(settingsPage_row9_OnSelect),
    HANDLER(settingsPage_row10_OnSelect),
    HANDLER(settingsPage_row11_OnSelect),
    HANDLER(settingsPage_exit_OnSelect),
    HANDLER(joypadConfig_joypadConfigMenuOnInit),
    HANDLER(joypadConfig_joypadConfigMenuOnDraw),
    HANDLER(joypadConfig_selectFireButton),
    HANDLER(joypadConfig_selectBenchButton),
    HANDLER(joypadConfig_selectStickAxes),
    HANDLER(joypadConfig_enterDeadZoneXPos),
    HANDLER(joypadConfig_enterDeadZoneXNeg),
    HANDLER(joypadConfig_enterDeadZoneYPos),
    HANDLER(joypadConfig_enterDeadZoneYNeg),
    HANDLER(joypadConfig_increaseXPos),
    HANDLER(joypadConfig_decreaseXPos),
    HANDLER(joypadConfig_increaseXNeg),
    HANDLER(joypadConfig_decreaseXNeg),
    HANDLER(joypadConfig_increaseYPos),
    HANDLER(joypadConfig_decreaseYPos),
    HANDLER(joypadConfig_increaseYNeg),
    HANDLER(joypadConfig_decreaseYNeg),
};

#undef HANDLER

void SettingsMenus_Init(void)
{
    static int32_t registered;
    if (registered)
        return;
    registered = 1;
    MenuJson_RegisterSymbols(k_handlers, (int)(sizeof k_handlers / sizeof k_handlers[0]));
}

/* OPTIONS (menus.c OptionsMenuSelected). */
void SettingsMenus_Show(void)
{
    uint8_t *menu;
    SettingsMenus_Init();
    menu = MenuJson_Load(SETTINGS_MENU_NAME);
    if (!menu) {
        fprintf(stderr, "[settings] cannot show %s\n", SETTINGS_MENU_NAME);
        return;
    }
    ShowMenu(menu);
}

/* DISPLAY OPTIONS, checked without a window (launcher options, agent B): the pixel filters'
 * answers and the improved pitch palette's green, each set and back. */
static int DisplayOptions_SelfTest(void)
{
    int fails = PixelFilter_SelfTest();
    {
        uint8_t was[768], now[768];
        for (int type = 0; type < 7; type++) {
            _gImprovedPitchPalette = 0;
            DosGfx_BuildPalette(type, was);
            _gImprovedPitchPalette = 1;
            DosGfx_BuildPalette(type, now);
            _gImprovedPitchPalette = 0;
            const int differ = memcmp(was, now, sizeof was) != 0;
            const int want = type == 2 || type == 3;            /* wet, soft */
            if (differ != want || (want && !(now[9 * 3 + 1] > was[9 * 3 + 1]))) {
                fails++;
                fprintf(stderr, "[settings-selftest] FAIL: improved pitch palette, pitch type %d (entry 9 green %d -> %d)\n",
                        type, was[9 * 3 + 1], now[9 * 3 + 1]);
            }
        }
    }
    return fails;
}

/* --settings-menus-selftest: every page's rows shown and changed both ways and back, with no
 * window or device, and the three menus loaded. Returns the number of failures. */
int SettingsMenus_SelfTest(void)
{
    static const Page *const pages[] = { &k_matchPage, &k_replayPage, &k_leaguePage, &k_controlsPage,
                                         &k_audioPage, &k_screenPage, &k_graphicsPage, &k_menusPage };
    int fails = 0;
    SettingsMenus_Init();
    for (size_t p = 0; p < sizeof pages / sizeof pages[0]; p++) {
        if (pages[p]->count > kRows) {
            fprintf(stderr, "[settings-selftest] FAIL: %s has %d rows, the page %d\n",
                    pages[p]->title, (int)pages[p]->count, kRows);
            fails++;
        }
        for (int32_t i = 0; i < pages[p]->count; i++) {
            char v[kValueLen];
            pages[p]->rows[i].show(v, kValueLen);
            if (!v[0] || strlen(v) > 21) {
                fprintf(stderr, "[settings-selftest] FAIL: %s / %s shows \"%s\"\n", pages[p]->title, pages[p]->rows[i].label, v);
                fails++;
            }
        }
    }
    {   /* the menu cursor: steady is one colour, flashing the table as it was */
        extern uint16_t _kColorTableShine[8];
        uint16_t was[8];
        memcpy(was, _kColorTableShine, sizeof was);
        MenuLook_SetCursor(1);
        for (int i = 1; i < 8; i++)
            if (_kColorTableShine[i] != _kColorTableShine[0]) { fails++; fprintf(stderr, "[settings-selftest] FAIL: steady cursor flashes\n"); break; }
        MenuLook_SetCursor(0);
        if (memcmp(was, _kColorTableShine, sizeof was)) { fails++; fprintf(stderr, "[settings-selftest] FAIL: flashing cursor not restored\n"); }
    }
    fails += DisplayOptions_SelfTest();     /* (launcher options, agent B) */
    {   /* the three menus load (their entry count is checked by --menu-selftest) */
        static const char *const names[] = { SETTINGS_MENU_NAME, SETTINGS_PAGE_NAME, JOYPAD_CONFIG_NAME };
        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
            if (!MenuJson_Load(names[i])) { fails++; fprintf(stderr, "[settings-selftest] FAIL: %s does not load\n", names[i]); }
    }
    fprintf(stderr, "[settings-selftest] %s\n", fails ? "FAILED" : "ok");
    return fails;
}

#endif /* SWOS_SDL_BUILD */

#ifndef SWOS_SDL_BUILD
typedef int settings_menus_amiga_has_none;     /* (ISO C: a translation unit is not empty) */
#endif
